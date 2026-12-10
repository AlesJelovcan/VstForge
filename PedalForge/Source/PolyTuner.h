#pragma once
// Strum tuner (Polytune style): strum all strings and see which ones are off, or play one string for a
// precise single-note reading. Runs on the UI thread on the ~8 kHz copy of the input that the engine records
// (TunerFeed), so the audio thread does no analysis. Plain C++ (no JUCE) so it can be tested standalone.
//
// Strum: a 1 s window, zero-padded FFT, and for every string the peaks near its expected partials, refined by
//        interpolation. Partials that coincide with another string's partials (the low E's 4th harmonic is
//        the high E) are only used when the string has no clean ones.
// Single: YIN on the last ~0.3 s. In Auto mode a clearly single note switches to this reading, so plucking
//        one string never shows ghost readings on strings that share its harmonics.
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace tuner
{
struct Tuning { const char* name; int count; int notes[8]; };   // MIDI notes, lowest string first

inline const Tuning kTunings[] {
    { "Standard (E A D G B E)",          6, { 40, 45, 50, 55, 59, 64 } },
    { "Eb Standard (half step down)",    6, { 39, 44, 49, 54, 58, 63 } },
    { "Drop D",                          6, { 38, 45, 50, 55, 59, 64 } },
    { "D Standard",                      6, { 38, 43, 48, 53, 57, 62 } },
    { "Drop C#",                         6, { 37, 44, 49, 54, 58, 63 } },
    { "C# Standard",                     6, { 37, 42, 47, 52, 56, 61 } },
    { "Drop C",                          6, { 36, 43, 48, 53, 57, 62 } },
    { "C Standard",                      6, { 36, 41, 46, 51, 55, 60 } },
    { "Drop B",                          6, { 35, 42, 47, 52, 56, 61 } },
    { "B Standard (baritone)",           6, { 35, 40, 45, 50, 54, 59 } },
    { "Drop A",                          6, { 33, 40, 45, 50, 54, 59 } },
    { "A Standard",                      6, { 33, 38, 43, 48, 52, 57 } },
    { "Open G",                          6, { 38, 43, 50, 55, 59, 62 } },
    { "Open D",                          6, { 38, 45, 50, 54, 57, 62 } },
    { "Open E",                          6, { 40, 47, 52, 56, 59, 64 } },
    { "DADGAD",                          6, { 38, 45, 50, 55, 57, 62 } },
    { "7-string Standard (B)",           7, { 35, 40, 45, 50, 55, 59, 64 } },
    { "7-string Drop A",                 7, { 33, 40, 45, 50, 55, 59, 64 } },
    { "7-string A Standard",             7, { 33, 38, 43, 48, 53, 57, 62 } },
    { "8-string Standard (F#)",          8, { 30, 35, 40, 45, 50, 55, 59, 64 } },
    { "8-string Drop E",                 8, { 28, 35, 40, 45, 50, 55, 59, 64 } },
    { "Bass 4 (E A D G)",                4, { 28, 33, 38, 43 } },
    { "Bass 5 (B E A D G)",              5, { 23, 28, 33, 38, 43 } },
};
inline constexpr int kNumTunings = (int) (sizeof (kTunings) / sizeof (kTunings[0]));

inline double noteHz (double midi, double a4) { return a4 * std::pow (2.0, (midi - 69.0) / 12.0); }
inline double centsBetween (double hz, double refHz) { return 1200.0 * std::log2 (hz / refHz); }

enum Mode { kAuto = 0, kStrum = 1, kSingle = 2 };

struct StringReading
{
    bool heard = false;
    float cents = 0;        // deviation from the string's target note
    bool farLow = false, farHigh = false;   // more than about a semitone off: only the direction is known
};

struct Reading
{
    bool single = false;            // the single-note reading below is the one to show
    int numStrings = 0;
    StringReading strings[8];
    // single note
    bool noteHeard = false;
    double hz = 0;
    int note = -1;                  // nearest note (MIDI)
    float noteCents = 0;            // deviation from that note
    int string = -1;                // the string of the tuning it belongs to (-1 = none near)
    float stringCents = 0;          // deviation from that string's target
};

class Analyzer
{
public:
    // x: the newest samples of the decimated input (at least strumLength(rate) of them), rate in Hz
    static int strumLength (double rate) { return (int) std::min (8192.0, std::round (rate * 1.0)); }

    Reading analyse (const float* x, int n, double rate, const int* notes, int count, double a4, Mode mode)
    {
        Reading r;
        r.numStrings = std::clamp (count, 0, 8);
        if (n < 512 || rate <= 0) return r;
        // a short-window single-note analysis decides Auto, and gives the precise reading for one string
        // low-passed copy for YIN: the upper partials of low (wound) strings are stretched out of tune and would
        // blur the period, while the fundamental and the first few partials are what YIN needs
        const int ys = std::min (n, (int) (rate * 0.3));
        lowpassed.assign (x + (n - ys), x + n);
        {
            const double w0 = 2.0 * 3.14159265358979 * 700.0 / rate, al = std::sin (w0) / (2.0 * 0.7071), c = std::cos (w0);
            const double b0 = (1 - c) / 2 / (1 + al), b1 = (1 - c) / (1 + al), a1 = -2 * c / (1 + al), a2 = (1 - al) / (1 + al);
            for (int pass = 0; pass < 2; ++pass)
            {
                double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                for (auto& v : lowpassed)
                {
                    const double y = b0 * v + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
                    x2 = x1; x1 = v; y2 = y1; y1 = y; v = (float) y;
                }
            }
        }
        const auto one = yin (lowpassed.data(), ys, rate);
        r.single = mode == kSingle || (mode == kAuto && one.clarity < 0.12 && one.hz > 0);
        if (one.hz > 0 && (mode == kSingle ? one.clarity < 0.35 : one.clarity < 0.12))
        {
            r.noteHeard = true;
            spectrum (x, n, rate);
            r.hz = refineSingle (one.hz, rate);
            const double midi = 69.0 + 12.0 * std::log2 (r.hz / a4);
            r.note = (int) std::lround (midi);
            r.noteCents = (float) (100.0 * (midi - r.note));
            double best = 1e9;
            for (int s = 0; s < r.numStrings; ++s)
            {
                const double d = std::abs (midi - notes[s]);
                if (d < best && d < 1.5) { best = d; r.string = s; r.stringCents = (float) (100.0 * (midi - notes[s])); }
            }
        }
        if (r.single) return r;
        strum (x, n, rate, notes, r.numStrings, a4, r);   // (recomputes the spectrum: cheap, and keeps this simple)
        return r;
    }

private:
    // ------------------------------------------------------------------ strum (all strings at once)
    static constexpr int kFft = 16384;
    std::vector<std::complex<float>> buf;
    std::vector<float> mag, win, tmp, lowpassed;

    struct Peak { bool found = false, edgeLow = false, edgeHigh = false; double hz = 0; float level = -1e9f; };
    double binHz = 1.0;
    int specLen = 0;
    float floorLog = 0;

    // Hann-windowed, zero-padded spectrum of the newest second; noise floor = median level 25 Hz..1.5 kHz
    void spectrum (const float* x, int n, double rate)
    {
        const int len = std::min (n, strumLength (rate));
        if ((int) win.size() != len)
        {
            win.resize ((size_t) len);
            for (int i = 0; i < len; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) (len - 1));
        }
        buf.assign (kFft, {});
        const float* src = x + (n - len);
        double mean = 0; for (int i = 0; i < len; ++i) mean += src[i]; mean /= len;
        for (int i = 0; i < len; ++i) buf[(size_t) i] = { (float) (src[i] - mean) * win[(size_t) i], 0.0f };
        fft (buf);
        mag.resize (kFft / 2);
        for (int k = 0; k < kFft / 2; ++k) mag[(size_t) k] = std::log (std::abs (buf[(size_t) k]) + 1e-9f);
        binHz = rate / kFft;
        specLen = len;
        const int k0 = std::max (2, (int) (25.0 / binHz)), k1 = std::min (kFft / 2 - 2, (int) (1500.0 / binHz));
        tmp.assign (mag.begin() + k0, mag.begin() + k1);
        std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
        floorLog = tmp[tmp.size() / 2];
    }

    // the strongest peak within +-widthCents of target, refined by parabolic interpolation of the log magnitude
    Peak findPeak (double target, double widthCents) const
    {
        Peak p;
        const double lo = target * std::pow (2.0, -widthCents / 1200.0), hi = target * std::pow (2.0, widthCents / 1200.0);
        const int a = std::max (2, (int) std::floor (lo / binHz)), b = std::min (kFft / 2 - 3, (int) std::ceil (hi / binHz));
        if (b <= a) return p;
        int best = a;
        for (int k = a; k <= b; ++k) if (mag[(size_t) k] > mag[(size_t) best]) best = k;
        const float y0 = mag[(size_t) best - 1], y1 = mag[(size_t) best], y2 = mag[(size_t) best + 1];
        if (y1 < y0 || y1 < y2) { p.edgeLow = best == a; p.edgeHigh = best == b; p.level = y1; return p; }
        const float den = y0 - 2.0f * y1 + y2;
        const float d = den < 0.0f ? std::clamp (0.5f * (y0 - y2) / den, -0.5f, 0.5f) : 0.0f;
        p.found = true;
        p.hz = (best + d) * binHz;
        p.level = y1 - 0.25f * (y0 - y2) * d;
        p.edgeLow = best == a; p.edgeHigh = best == b;
        return p;
    }

    // a single note: YIN finds it, the spectrum's partials pin it down (YIN alone is ~1-2 cents at 8 kHz)
    double refineSingle (double hz, double rate) const
    {
        double wsum = 0, csum = 0;
        for (int h = 1; h <= 4; ++h)
        {
            if (h * hz > rate * 0.4) break;
            const auto pk = findPeak (h * hz, 35.0);
            if (! pk.found || pk.edgeLow || pk.edgeHigh || pk.level < floorLog + 2.5f) continue;
            const double w = std::exp ((double) pk.level) * h;
            csum += w * centsBetween (pk.hz / h, hz);
            wsum += w;
        }
        return wsum > 0 ? hz * std::pow (2.0, csum / wsum / 1200.0) : hz;
    }

    void strum (const float* x, int n, double rate, const int* notes, int count, double a4, Reading& r)
    {
        spectrum (x, n, rate);
        const int len = specLen;

        // which partials of each string don't sit on another string's partials (within 1.5 semitones)
        auto clean = [&] (int s, int h)
        {
            const double f = h * noteHz (notes[s], a4);
            for (int t = 0; t < count; ++t)
            {
                if (t == s) continue;
                for (int g = 1; g <= 6; ++g)
                    if (std::abs (centsBetween (f, g * noteHz (notes[t], a4))) < 150.0) return false;
            }
            return true;
        };

        // pass 1: strings with partials of their own (no other string's partial near them)
        struct Est { double cents = 0; float level = -1e9f; bool any = false, farLow = false, farHigh = false; };
        Est est[8];
        const float heardFloor = floorLog + 2.5f;   // ~22 dB above the noise floor
        for (int s = 0; s < count; ++s)
        {
            const double f0 = noteHz (notes[s], a4);
            double wsum = 0, csum = 0;
            for (int h = 1; h <= 3; ++h)
            {
                if (h * f0 > rate * 0.4) break;
                const auto pk = findPeak (h * f0, 110.0);
                if (h == 1) { est[s].farLow = pk.edgeLow; est[s].farHigh = pk.edgeHigh; est[s].level = pk.level; }
                if (! clean (s, h) || ! pk.found || pk.edgeLow || pk.edgeHigh || pk.level < heardFloor) continue;
                // higher partials pin the pitch down more precisely, but stretch a little (string stiffness)
                const double w = std::exp ((double) pk.level) * (h == 1 ? 1.0 : h == 2 ? 1.5 : 1.2);
                csum += w * centsBetween (pk.hz / h, f0);
                wsum += w;
                est[s].level = std::max (est[s].level, pk.level);
            }
            if (wsum > 0) { est[s].any = true; est[s].cents = csum / wsum; }
        }
        // pass 2, low to high: the rest share their fundamental with other strings' partials. Those partials'
        // positions are known now, so all the peaks there are fitted together (see fitShared).
        for (int s = 0; s < count; ++s)
        {
            if (est[s].any) continue;
            const double f0 = noteHz (notes[s], a4);
            const double lo = f0 * std::pow (2.0, -115.0 / 1200.0), hi = f0 * std::pow (2.0, 115.0 / 1200.0);
            std::vector<double> others;
            for (int t = 0; t < count; ++t)
                if (t != s && est[t].any)
                    for (int g = 1; g <= 6; ++g)
                    {
                        const double f = g * noteHz (notes[t] + est[t].cents / 100.0, a4);
                        if (f > lo - 6.0 && f < hi + 6.0) others.push_back (f);
                    }
            double hz = 0; float level = -1e9f;
            if (fitShared (f0, others, rate, len, hz, level) && level > heardFloor)
            {
                est[s].any = true;
                est[s].cents = centsBetween (hz, f0);
                est[s].level = level;
                est[s].farLow = est[s].cents < -100.0; est[s].farHigh = est[s].cents > 100.0;
            }
        }
        float loudest = -1e9f;
        for (int s = 0; s < count; ++s) if (est[s].any) loudest = std::max (loudest, est[s].level);
        for (int s = 0; s < count; ++s)
        {
            auto& out = r.strings[s];
            // heard: a clear peak, not drowned out by much louder strings (-34 dB)
            if (est[s].any && est[s].level > loudest - 3.9f && ! est[s].farLow && ! est[s].farHigh)
            {
                out.heard = true;
                out.cents = (float) std::clamp (est[s].cents, -99.0, 99.0);
            }
            else if (est[s].level > heardFloor + 0.5f && est[s].level > loudest - 2.5f && (est[s].farLow || est[s].farHigh))
            {
                out.heard = true;   // loud, but more than a semitone away: show which way
                out.farLow = est[s].farLow; out.farHigh = est[s].farHigh;
            }
        }
    }

    // Spectrum of one windowed complex sinusoid at 'hz', seen at FFT bin k (Hann window of length L, zero-padded):
    // the window's transform, built from three Dirichlet kernels.
    static std::complex<double> kernel (int k, double hz, double rate, int L)
    {
        const double w = 2.0 * 3.14159265358979 * ((double) k / kFft - hz / rate);
        const double th = 2.0 * 3.14159265358979 / (L - 1);
        auto D = [L] (double x)
        {
            const double sh = std::sin (0.5 * x);
            const double mag = std::abs (sh) < 1e-12 ? (double) L : std::sin (0.5 * x * L) / sh;
            return std::polar (mag, -0.5 * x * (L - 1));
        };
        return 0.5 * D (w) - 0.25 * D (w - th) - 0.25 * D (w + th);
    }

    // Fits sinusoids at the known frequencies 'others' plus one unknown near 'nominal' (within about a semitone)
    // to the complex spectrum there, by least squares; returns the unknown's frequency and level (log magnitude,
    // like the peak levels). Two partials a few cents apart can't be told apart by eye in a 1 s window, but with
    // the other one's position known, the remaining one still can.
    bool fitShared (double nominal, const std::vector<double>& others, double rate, int L, double& hzOut, float& levelOut)
    {
        double fLo = nominal * std::pow (2.0, -115.0 / 1200.0), fHi = nominal * std::pow (2.0, 115.0 / 1200.0);
        for (double f : others) { fLo = std::min (fLo, f); fHi = std::max (fHi, f); }
        const int k0 = std::max (1, (int) std::floor ((fLo - 4.0) / binHz)), k1 = std::min (kFft / 2 - 1, (int) std::ceil ((fHi + 4.0) / binHz));
        const int nb = k1 - k0 + 1, K = (int) others.size() + 1;
        if (nb < 4 || K > 12) return false;
        std::vector<std::complex<double>> M ((size_t) (nb * K)), X ((size_t) nb);
        double xx = 0;
        for (int i = 0; i < nb; ++i) { X[(size_t) i] = std::complex<double> (buf[(size_t) (k0 + i)]); xx += std::norm (X[(size_t) i]); }
        for (int j = 1; j < K; ++j)
            for (int i = 0; i < nb; ++i) M[(size_t) (i * K + j)] = kernel (k0 + i, others[(size_t) j - 1], rate, L);

        std::vector<std::complex<double>> A ((size_t) (K * K)), b ((size_t) K), a ((size_t) K);
        auto residual = [&] (double hz, bool keep)
        {
            for (int i = 0; i < nb; ++i) M[(size_t) (i * K)] = kernel (k0 + i, hz, rate, L);
            for (int r = 0; r < K; ++r)
            {
                b[(size_t) r] = 0;
                for (int i = 0; i < nb; ++i) b[(size_t) r] += std::conj (M[(size_t) (i * K + r)]) * X[(size_t) i];
                for (int c = 0; c < K; ++c)
                {
                    std::complex<double> v = 0;
                    for (int i = 0; i < nb; ++i) v += std::conj (M[(size_t) (i * K + r)]) * M[(size_t) (i * K + c)];
                    A[(size_t) (r * K + c)] = v;
                }
            }
            double tr = 0; for (int r = 0; r < K; ++r) tr += A[(size_t) (r * K + r)].real();
            for (int r = 0; r < K; ++r) A[(size_t) (r * K + r)] += 1e-6 * tr / K;   // keeps coinciding partials stable
            // Gaussian elimination (K is tiny)
            for (int c = 0; c < K; ++c)
            {
                int piv = c;
                for (int r = c + 1; r < K; ++r) if (std::abs (A[(size_t) (r * K + c)]) > std::abs (A[(size_t) (piv * K + c)])) piv = r;
                if (piv != c) { for (int q = 0; q < K; ++q) std::swap (A[(size_t) (c * K + q)], A[(size_t) (piv * K + q)]); std::swap (b[(size_t) c], b[(size_t) piv]); }
                const auto d = A[(size_t) (c * K + c)];
                if (std::abs (d) < 1e-30) return xx;
                for (int r = c + 1; r < K; ++r)
                {
                    const auto f = A[(size_t) (r * K + c)] / d;
                    for (int q = c; q < K; ++q) A[(size_t) (r * K + q)] -= f * A[(size_t) (c * K + q)];
                    b[(size_t) r] -= f * b[(size_t) c];
                }
            }
            for (int r = K - 1; r >= 0; --r)
            {
                auto v = b[(size_t) r];
                for (int q = r + 1; q < K; ++q) v -= A[(size_t) (r * K + q)] * a[(size_t) q];
                a[(size_t) r] = v / A[(size_t) (r * K + r)];
            }
            double res = 0;
            for (int i = 0; i < nb; ++i)
            {
                std::complex<double> m = 0;
                for (int j = 0; j < K; ++j) m += M[(size_t) (i * K + j)] * a[(size_t) j];
                res += std::norm (X[(size_t) i] - m);
            }
            if (keep) levelOut = (float) std::log (std::abs (a[0]) * 0.5 * L + 1e-9);
            return res;
        };
        // coarse: 1-cent steps over +-110 cents, then golden section around the best
        double best = nominal, bestRes = 1e300;
        for (int c = -110; c <= 110; ++c)
        {
            const double hz = nominal * std::pow (2.0, c / 1200.0);
            const double r = residual (hz, false);
            if (r < bestRes) { bestRes = r; best = hz; }
        }
        double lo = best * std::pow (2.0, -1.0 / 1200.0), hi = best * std::pow (2.0, 1.0 / 1200.0);
        const double gr = 0.6180339887;
        double x1 = hi - gr * (hi - lo), x2 = lo + gr * (hi - lo), r1 = residual (x1, false), r2 = residual (x2, false);
        for (int it = 0; it < 24; ++it)
        {
            if (r1 < r2) { hi = x2; x2 = x1; r2 = r1; x1 = hi - gr * (hi - lo); r1 = residual (x1, false); }
            else         { lo = x1; x1 = x2; r1 = r2; x2 = lo + gr * (hi - lo); r2 = residual (x2, false); }
        }
        hzOut = 0.5 * (lo + hi);
        residual (hzOut, true);
        return xx > 0;
    }

    static void fft (std::vector<std::complex<float>>& a)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * 3.14159265358979 / (double) len;
            const std::complex<float> wl ((float) std::cos (ang), (float) std::sin (ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<float> w (1.0f, 0.0f);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v; a[i + k + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
    }

    // ------------------------------------------------------------------ single note (YIN)
    struct Yin { double hz = 0, clarity = 1; };
    std::vector<float> diff;
    Yin yin (const float* x, int n, double rate)
    {
        Yin out;
        const int maxTau = std::min (n / 2 - 2, (int) (rate / 27.0));    // down to ~27 Hz (bass B0 is 31 Hz)
        const int minTau = std::max (2, (int) (rate / 1400.0));
        const int w = n - maxTau - 1;
        if (maxTau <= minTau || w < 64) return out;
        double energy = 0; for (int i = 0; i < n; ++i) energy += (double) x[i] * x[i];
        if (energy / n < 1e-8) return out;                                // silence
        diff.assign ((size_t) maxTau + 2, 0.0f);
        diff[0] = 1.0f;
        double run = 0;
        for (int tau = 1; tau <= maxTau + 1; ++tau)
        {
            double s = 0;
            for (int i = 0; i < w; ++i) { const double v = x[i] - x[i + tau]; s += v * v; }
            run += s;
            diff[(size_t) tau] = (float) (run > 0 ? s * tau / run : 1.0);    // cumulative mean normalised difference
        }
        int tau = -1;
        for (int t = minTau; t <= maxTau; ++t)
            if (diff[(size_t) t] < 0.15f)
            {
                while (t + 1 <= maxTau && diff[(size_t) t + 1] < diff[(size_t) t]) ++t;
                tau = t; break;
            }
        if (tau < 0)   // no clear dip: the best one tells how unclear it is
        {
            tau = minTau;
            for (int t = minTau; t <= maxTau; ++t) if (diff[(size_t) t] < diff[(size_t) tau]) tau = t;
        }
        const float y0 = diff[(size_t) tau - 1], y1 = diff[(size_t) tau], y2 = diff[(size_t) tau + 1];
        const float den = y0 - 2.0f * y1 + y2;
        const double frac = den > 0.0f ? std::clamp (0.5f * (y0 - y2) / den, -0.5f, 0.5f) : 0.0;
        out.clarity = y1;
        out.hz = rate / (tau + frac);
        return out;
    }
};
} // namespace tuner
