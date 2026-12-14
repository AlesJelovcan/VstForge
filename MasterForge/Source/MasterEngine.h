#pragma once
// MasterForge DSP: EQ -> 3-band dynamics + width -> saturation/air -> limiter, plus loudness meters.
// Plain C++, no JUCE. Real-time safe: prepare() allocates, process() never does (no locks, no logging).
// Latency is constant at a given sample rate (saturation oversampling + limiter look-ahead), whatever is switched
// on, so the host can compensate it once.
#include "MasterParams.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mf
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// ---------------------------------------------------------------- biquad (RBJ cookbook)
struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

namespace design
{
    struct W { double cw, sw; };
    inline W w0 (double f, double fs) { const double w = 2.0 * kPi * std::clamp (f, 1.0, fs * 0.49) / fs; return { std::cos (w), std::sin (w) }; }
    inline Coefs norm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    inline Coefs lowpass (double f, double q, double fs)
    {
        auto [c, s] = w0 (f, fs); const double al = s / (2 * q);
        return norm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    inline Coefs highpass (double f, double q, double fs)
    {
        auto [c, s] = w0 (f, fs); const double al = s / (2 * q);
        return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    inline Coefs allpass (double f, double q, double fs)
    {
        auto [c, s] = w0 (f, fs); const double al = s / (2 * q);
        return norm (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
    }
    inline Coefs peak (double f, double db, double q, double fs)
    {
        auto [c, s] = w0 (f, fs); const double A = std::pow (10.0, db / 40.0), al = s / (2 * q);
        return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    inline Coefs lowShelf (double f, double db, double fs)
    {
        auto [c, s] = w0 (f, fs); const double A = std::pow (10.0, db / 40.0), al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
        return norm (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                     (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    inline Coefs highShelf (double f, double db, double fs)
    {
        auto [c, s] = w0 (f, fs); const double A = std::pow (10.0, db / 40.0), al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
        return norm (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                     (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
    // |H| at f, for drawing the EQ curve
    inline double magnitude (const Coefs& k, double f, double fs)
    {
        const double w = 2.0 * kPi * f / fs, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = -(k.b1 * s1 + k.b2 * s2);
        const double dr = 1 + k.a1 * c1 + k.a2 * c2, di = -(k.a1 * s1 + k.a2 * s2);
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    }
}

// stereo biquad, transposed direct form II in double (low cut at 10 Hz stays clean)
struct Biquad
{
    Coefs c;
    double z1[2] {}, z2[2] {};
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    inline float process (float xf, int ch)
    {
        const double x = xf, y = c.b0 * x + z1[ch];
        z1[ch] = c.b1 * x - c.a1 * y + z2[ch];
        z2[ch] = c.b2 * x - c.a2 * y;
        return (float) y;
    }
};

// ---------------------------------------------------------------- state-variable filter (trapezoidal, Simper)
// Used for everything that moves: unlike a direct-form biquad it stays clean while its frequency or gain change.
// Its response equals the RBJ cookbook filter of the same type (bilinear transform of the same analog prototype).
struct SvfCoefs
{
    double g = 0.1, k = 1.4142, m0 = 0, m1 = 0, m2 = 1;
    double a1 = 0, a2 = 0, a3 = 0;
    void finish() { a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    // |H| at f, for drawing
    double magnitude (double f, double fs) const
    {
        const double W = std::tan (kPi * std::min (f, fs * 0.4999) / fs) / g;
        const double dr = 1 - W * W, di = k * W, den = dr * dr + di * di;
        // m1 * jW / D + m2 / D, with 1/D = (dr - j di) / den
        const double br = (W * di) / den, bi = (W * dr) / den;   // jW / D
        const double lr = dr / den, li = -di / den;              // 1 / D
        const double hr = m0 + m1 * br + m2 * lr, hi = m1 * bi + m2 * li;
        return std::sqrt (hr * hr + hi * hi);
    }
};

namespace svf
{
    inline double warp (double f, double fs) { return std::tan (kPi * std::clamp (f, 1.0, fs * 0.49) / fs); }
    inline SvfCoefs make (double g, double k, double m0, double m1, double m2) { SvfCoefs c { g, k, m0, m1, m2 }; c.finish(); return c; }
    inline SvfCoefs lowpass (double f, double q, double fs)  { return make (warp (f, fs), 1 / q, 0, 0, 1); }
    inline SvfCoefs highpass (double f, double q, double fs) { return make (warp (f, fs), 1 / q, 1, -1 / q, -1); }
    inline SvfCoefs allpass (double f, double q, double fs)  { return make (warp (f, fs), 1 / q, 1, -2 / q, 0); }
    inline SvfCoefs bell (double f, double db, double q, double fs)
    {
        const double A = std::pow (10.0, db / 40.0), k = 1 / (q * A);
        return make (warp (f, fs), k, 1, k * (A * A - 1), 0);
    }
    inline SvfCoefs lowShelf (double f, double db, double fs)
    {
        const double A = std::pow (10.0, db / 40.0), k = std::sqrt (2.0);
        return make (warp (f, fs) / std::sqrt (A), k, 1, k * (A - 1), A * A - 1);
    }
    inline SvfCoefs highShelf (double f, double db, double fs)
    {
        const double A = std::pow (10.0, db / 40.0), k = std::sqrt (2.0);
        return make (warp (f, fs) * std::sqrt (A), k, A * A, k * (1 - A) * A, 1 - A * A);
    }
}

struct Svf
{
    SvfCoefs c;
    double ic1[2] {}, ic2[2] {};
    void reset() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; }
    inline float process (float x, int ch)
    {
        const double v0 = x, v3 = v0 - ic2[ch];
        const double v1 = c.a1 * ic1[ch] + c.a2 * v3;
        const double v2 = ic2[ch] + c.a2 * ic1[ch] + c.a3 * v3;
        ic1[ch] = 2 * v1 - ic1[ch];
        ic2[ch] = 2 * v2 - ic2[ch];
        return (float) (c.m0 * v0 + c.m1 * v1 + c.m2 * v2);
    }
};

// ---------------------------------------------------------------- the EQ (shared with the editor's curve)
struct EqCoefs { SvfCoefs cut1, cut2, ls, b1, b2, hs; };

inline EqCoefs eqCoefs (const float* v, double fs)
{
    // low cut: 4th-order Butterworth
    return { svf::highpass (v[pLowCut], 0.5412, fs), svf::highpass (v[pLowCut], 1.3066, fs),
             svf::lowShelf (v[pLsFreq], v[pLsGain], fs),
             svf::bell (v[pB1Freq], v[pB1Gain], v[pB1Q], fs),
             svf::bell (v[pB2Freq], v[pB2Gain], v[pB2Q], fs),
             svf::highShelf (v[pHsFreq], v[pHsGain], fs) };
}

inline double eqResponseDb (const Settings& s, double f, double fs)
{
    const auto e = eqCoefs (s.data(), fs);
    double m = 1;
    for (auto* k : { &e.cut1, &e.cut2, &e.ls, &e.b1, &e.b2, &e.hs })
        m *= k->magnitude (f, fs);
    return 20.0 * std::log10 (std::max (m, 1.0e-9));
}

// ---------------------------------------------------------------- 3-band Linkwitz-Riley split (sums to an all-pass)
struct Crossover3
{
    Svf lp1a, lp1b, hp1a, hp1b, lp2a, lp2b, hp2a, hp2b, ap2;
    void set (double f1, double f2, double fs)
    {
        const double q = std::sqrt (0.5);
        lp1a.c = lp1b.c = svf::lowpass (f1, q, fs);
        hp1a.c = hp1b.c = svf::highpass (f1, q, fs);
        lp2a.c = lp2b.c = svf::lowpass (f2, q, fs);
        hp2a.c = hp2b.c = svf::highpass (f2, q, fs);
        ap2.c = svf::allpass (f2, q, fs);   // keeps the low band in phase with mid + high
    }
    void reset() { for (auto* b : { &lp1a, &lp1b, &hp1a, &hp1b, &lp2a, &lp2b, &hp2a, &hp2b, &ap2 }) b->reset(); }
    inline void split (float x, int ch, float& lo, float& mid, float& hi)
    {
        lo = ap2.process (lp1b.process (lp1a.process (x, ch), ch), ch);
        const float rest = hp1b.process (hp1a.process (x, ch), ch);
        mid = lp2b.process (lp2a.process (rest, ch), ch);
        hi = hp2b.process (hp2a.process (rest, ch), ch);
    }
};

// ---------------------------------------------------------------- one band of the compressor (stereo-linked)
struct BandComp
{
    double msq = 0, envDb = -120;
    void reset() { msq = 0; envDb = -120; }
    // returns the gain reduction in dB (<= 0)
    inline float process (float l, float r, float thr, float ratio, double aRms, double aAtt, double aRel)
    {
        msq += (std::max (l * l, r * r) - msq) * aRms;
        const double lvl = 10.0 * std::log10 (msq * 2.0 + 1.0e-12);   // x2: a sine reads its peak level
        envDb = lvl > envDb ? lvl + (envDb - lvl) * aAtt : lvl + (envDb - lvl) * aRel;
        const double knee = 6.0, over = envDb - thr, slope = 1.0 / ratio - 1.0;
        if (2.0 * over <= -knee) return 0.0f;
        if (2.0 * over < knee)   return (float) (slope * (over + knee / 2) * (over + knee / 2) / (2 * knee));
        return (float) (slope * over);
    }
};

// ---------------------------------------------------------------- 4x oversampling: two linear-phase half-band stages
// A half-band FIR (cut-off at a quarter of the higher rate) has every other tap zero. Up and down through one stage
// delays by `centre` samples of the lower rate.
template <int kTaps>
struct HalfBandStage
{
    static constexpr int kCentre = (kTaps - 1) / 2;
    static constexpr int kHist = 256;   // ring size (power of two, > kTaps)
    static_assert (kTaps < kHist / 2, "ring too small");
    double h[(size_t) kTaps] {};
    int nz[2][(size_t) kTaps] {}, nzCount[2] {};   // non-zero taps by parity
    double xh[2][kHist] {}; int xp[2] {};   // lower-rate input history
    double vh[2][kHist] {}; int vp[2] {};   // higher-rate history for the down filter

    explicit HalfBandStage (double beta)
    {
        auto bessel0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int n = 0; n < kTaps; ++n)
        {
            const int mi = n - kCentre;
            const double m = mi, sinc = mi == 0 ? 0.5 : std::sin (kPi * m * 0.5) / (kPi * m);
            const double r = m / (kCentre + 1.0);
            h[n] = (mi != 0 && (mi & 1) == 0) ? 0.0 : sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel0 (beta);
            if (mi == 0 || (mi & 1) != 0) nz[n & 1][nzCount[n & 1]++] = n;
        }
    }
    void reset() { for (int c = 0; c < 2; ++c) { std::fill (xh[c], xh[c] + kHist, 0.0); std::fill (vh[c], vh[c] + kHist, 0.0); xp[c] = vp[c] = 0; } }

    // one lower-rate sample in, two higher-rate samples out (gain 2 makes up for the zero-stuffing)
    inline void up (float x, int ch, float& y0, float& y1)
    {
        xp[ch] = (xp[ch] + kHist - 1) & (kHist - 1);
        xh[ch][xp[ch]] = x;
        for (int q = 0; q < 2; ++q)
        {
            double acc = 0;
            for (int i = 0; i < nzCount[q]; ++i)
            {
                const int k = nz[q][i];   // k - q is even: it reads input (k - q) / 2 samples back
                acc += h[k] * xh[ch][(xp[ch] + (k - q) / 2) & (kHist - 1)];
            }
            (q == 0 ? y0 : y1) = (float) (2.0 * acc);
        }
    }
    // two higher-rate samples in, one out: keeps the phase that lines up with the input samples
    inline float down (float a, float b, int ch)
    {
        auto push = [&] (double v) { vp[ch] = (vp[ch] + kHist - 1) & (kHist - 1); vh[ch][vp[ch]] = v; };
        push (a);
        double acc = 0;
        for (int q = 0; q < 2; ++q)
            for (int i = 0; i < nzCount[q]; ++i)
                acc += h[nz[q][i]] * vh[ch][(vp[ch] + nz[q][i]) & (kHist - 1)];
        push (b);
        return (float) acc;
    }
};

// stage 1 (1x <-> 2x): flat to 20 kHz at 44.1 kHz. Stage 2 (2x <-> 4x) has a wide transition, so it is short.
// Images and aliases below about -90 dB. Delay: 63 + 16 / 2 = 71 samples at the base rate.
struct Oversampler4x
{
    static constexpr int kDelay = 63 + 8;
    HalfBandStage<127> s1 { 9.5 };
    HalfBandStage<33> s2 { 9.5 };
    void reset() { s1.reset(); s2.reset(); }
    inline void up (float x, int ch, float* y)   // y[4]
    {
        float a, b;
        s1.up (x, ch, a, b);
        s2.up (a, ch, y[0], y[1]);
        s2.up (b, ch, y[2], y[3]);
    }
    inline float down (const float* y, int ch)
    {
        const float a = s2.down (y[0], y[1], ch), b = s2.down (y[2], y[3], ch);
        return s1.down (a, b, ch);
    }
};

// ---------------------------------------------------------------- 8x interpolation, to find peaks between samples
struct TruePeak
{
    static constexpr int kTaps = 48, kDelay = kTaps / 2;   // the estimate is for the sample kDelay back
    static constexpr int kPhases = 7;   // points between two samples
    double k[kPhases][kTaps] {};
    float hist[2][kTaps] {};
    TruePeak()
    {
        constexpr int c = kDelay - 1;   // index of the centre sample in hist
        for (int p = 1; p <= kPhases; ++p)
        {
            double sum = 0;
            for (int j = 0; j < kTaps; ++j)
            {
                const double d = p / (kPhases + 1.0) - (j - c);
                const double sinc = std::abs (d) < 1e-9 ? 1.0 : std::sin (kPi * d) / (kPi * d);
                const double r = d / (kDelay + 0.5), w = std::abs (r) < 1 ? 0.5 + 0.5 * std::cos (kPi * r) : 0.0;
                k[p - 1][j] = sinc * w; sum += sinc * w;
            }
            for (int j = 0; j < kTaps; ++j) k[p - 1][j] /= sum;
        }
    }
    void reset() { std::fill (&hist[0][0], &hist[0][0] + 2 * kTaps, 0.0f); }
    // push one sample; returns the largest |value| around the sample kDelay back (the sample + 7 points after it)
    inline float push (float x, int ch, bool interpolate)
    {
        auto* h = hist[ch];
        for (int j = 0; j < kTaps - 1; ++j) h[j] = h[j + 1];   // h[kTaps-1] = newest
        h[kTaps - 1] = x;
        float m = std::abs (h[kDelay - 1]);
        if (interpolate)
            for (int p = 0; p < kPhases; ++p)
            {
                double acc = 0;
                for (int j = 0; j < kTaps; ++j) acc += k[p][j] * h[j];
                m = std::max (m, (float) std::abs (acc));
            }
        return m;
    }
};

// ---------------------------------------------------------------- loudness (ITU-R BS.1770 / EBU R128)
class Loudness
{
public:
    void prepare (double fs)
    {
        // K-weighting for any sample rate (same derivation as libebur128)
        double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        double a0 = 1 + K / Q + K * K;
        pre.c = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                  2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        f0 = 38.13547087602444; Q = 0.5003270373238773; K = std::tan (kPi * f0 / fs);
        a0 = 1 + K / Q + K * K;
        rlb.c = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        hop = std::max (1, (int) std::lround (fs * 0.1));
        reset();
    }
    void reset()
    {
        pre.reset(); rlb.reset();
        acc = 0; cnt = 0; nBlocks = 0; head = 0;
        std::fill (std::begin (blocks), std::end (blocks), 0.0);
        std::fill (std::begin (histCount), std::end (histCount), 0u);
        std::fill (std::begin (histEnergy), std::end (histEnergy), 0.0);
        momentary = shortTerm = integrated = -100.0f;
    }
    inline void push (float l, float r)
    {
        const double a = pre.process (l, 0), b = pre.process (r, 1);
        const double x = rlb.process ((float) a, 0), y = rlb.process ((float) b, 1);
        acc += x * x + y * y;
        if (++cnt >= hop) endBlock();
    }
    float momentary = -100.0f, shortTerm = -100.0f, integrated = -100.0f;   // LUFS

private:
    static constexpr int kBins = 750;   // -70 .. +5 LUFS in 0.1 steps
    static double toLufs (double e) { return -0.691 + 10.0 * std::log10 (e + 1e-20); }
    void endBlock()
    {
        blocks[head] = acc / cnt; head = (head + 1) % 30; acc = 0; cnt = 0;
        nBlocks = std::min (nBlocks + 1, 30);
        auto meanOf = [this] (int n)
        {
            double s = 0; const int m = std::min (n, nBlocks);
            for (int i = 1; i <= m; ++i) s += blocks[(head - i + 30) % 30];
            return m > 0 ? s / m : 0.0;
        };
        const double eM = meanOf (4);
        momentary = (float) toLufs (eM);
        shortTerm = (float) toLufs (meanOf (30));
        if (nBlocks >= 4 && momentary > -70.0f)   // gating blocks: 400 ms, 75 % overlap
        {
            const int bin = std::clamp ((int) ((momentary + 70.0f) * 10.0f), 0, kBins - 1);
            ++histCount[bin]; histEnergy[bin] += eM;
        }
        double sum = 0; uint64_t n = 0;
        for (int i = 0; i < kBins; ++i) { sum += histEnergy[i]; n += histCount[i]; }
        if (n == 0) { integrated = -100.0f; return; }
        const double gate = toLufs (sum / (double) n) - 10.0;   // relative gate
        sum = 0; n = 0;
        for (int i = std::clamp ((int) ((gate + 70.0) * 10.0), 0, kBins); i < kBins; ++i) { sum += histEnergy[i]; n += histCount[i]; }
        integrated = n ? (float) toLufs (sum / (double) n) : -100.0f;
    }
    Biquad pre, rlb;
    double acc = 0; int cnt = 0, hop = 4800;
    double blocks[30] {}; int head = 0, nBlocks = 0;
    uint32_t histCount[kBins] {}; double histEnergy[kBins] {};
};

// ---------------------------------------------------------------- spectrum feed (audio -> UI, lock-free)
class SpectrumFeed
{
public:
    static constexpr int kRing = 1 << 14;
    inline void push (float l, float r)
    {
        const uint32_t w = written.load (std::memory_order_relaxed);
        ring[w & (kRing - 1)].store (0.5f * (l + r), std::memory_order_relaxed);
        written.store (w + 1, std::memory_order_release);
    }
    bool latest (float* out, int n) const   // UI thread: the newest n samples
    {
        const uint32_t w = written.load (std::memory_order_acquire);
        if (n > kRing / 2 || w < (uint32_t) n) return false;
        for (int i = 0; i < n; ++i) out[i] = ring[(w - (uint32_t) n + (uint32_t) i) & (kRing - 1)].load (std::memory_order_relaxed);
        return true;
    }
private:
    std::atomic<uint32_t> written { 0 };
    std::atomic<float> ring[kRing] {};
};

// meters the editor reads (written by the audio thread)
struct Meters
{
    std::atomic<float> inPeak { 0 }, outPeakL { 0 }, outPeakR { 0 };      // max since the UI last took them
    std::atomic<float> truePeakMax { 0 };                                // held until reset
    std::atomic<float> momentary { -100 }, shortTerm { -100 }, integrated { -100 }, inShortTerm { -100 };
    std::atomic<float> correlation { 1 };
    std::atomic<float> bandGr[3] { {0}, {0}, {0} }, limGr { 0 };         // dB, <= 0 (deepest since the UI took them)
    static void raise (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); }
    static void lower (std::atomic<float>& a, float v) { if (v < a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); }
};

// ---------------------------------------------------------------- the engine
class Engine
{
public:
    Engine() = default;

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = sampleRate;
        look = std::max (8, (int) std::lround (fs * 0.0015));
        // the gain is held kGuard samples either side of each peak, so it is flat where the waveform between
        // samples is rebuilt: otherwise the gain's own movement pushes true peaks over the ceiling
        limDelay = look - 1 + TruePeak::kDelay + kGuard;
        totalLatency = Oversampler4x::kDelay + limDelay;
        limReq.assign ((size_t) (look + 2 * kGuard), 1.0f);
        limBox.assign ((size_t) look, 1.0f);
        for (auto& d : limAudio) d.assign ((size_t) limDelay, 0.0f);   // ring length = delay
        for (auto& d : satDry)   d.assign ((size_t) Oversampler4x::kDelay, 0.0f);
        for (auto& d : dryAll)   d.assign ((size_t) totalLatency, 0.0f);
        corrA = 1.0 - std::exp (-1.0 / (0.3 * fs));
        outLoud.prepare (fs); inLoud.prepare (fs);
        hasTarget = false;
        reset();
    }

    void reset()
    {
        for (auto* b : { &cut1, &cut2, &ls, &b1, &b2, &hs, &sideHp1, &sideHp2, &airHp1, &airHp2 }) b->reset();
        xo.reset();
        for (auto& c : comp) c.reset();
        os.reset();
        for (auto& t : tpLim) t.reset();
        tpOut.reset();
        std::fill (limReq.begin(), limReq.end(), 1.0f);
        std::fill (limBox.begin(), limBox.end(), 1.0f);
        boxSum = (double) look; reqPos = boxPos = 0; gsPrev = 1.0f;
        for (auto& d : limAudio) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& d : satDry)   std::fill (d.begin(), d.end(), 0.0f);
        for (auto& d : dryAll)   std::fill (d.begin(), d.end(), 0.0f);
        limPos = satPos = dryPos = 0;
        cLR = cLL = cRR = 0;
        matchDb = 0;
        outLoud.reset(); inLoud.reset();
    }

    int latency() const { return totalLatency; }

    // audio thread, before process(): the new parameter values
    void setSettings (const Settings& s)
    {
        target = s;
        if (! hasTarget) { cur = prev = s; snapFades(); hasTarget = true; updateCoefs (true); }
    }

    // stereo in place (pass the same buffer twice for mono)
    void process (float* L, float* R, int n)
    {
        for (int start = 0; start < n; start += kSub)
        {
            const int len = std::min (kSub, n - start);
            smooth (len);
            for (int i = start; i < start + len; ++i)
                processSample (L[i], R[i]);
        }
        if (resetLoudness.exchange (false)) { outLoud.reset(); inLoud.reset(); meters.truePeakMax.store (0); }
        meters.momentary.store (outLoud.momentary);
        meters.shortTerm.store (outLoud.shortTerm);
        meters.integrated.store (outLoud.integrated);
        meters.inShortTerm.store (inLoud.shortTerm);
        const double den = std::sqrt (cLL * cRR);
        meters.correlation.store (den > 1e-10 ? (float) (cLR / den) : 1.0f);
    }

    Meters meters;
    SpectrumFeed inFeed, outFeed;
    std::atomic<bool> resetLoudness { false };

private:
    static constexpr int kSub = 32;   // parameters are smoothed and filters redesigned every 32 samples
    static constexpr int kGuard = 8;

    // ---- parameter smoothing
    void snapFades()
    {
        for (int m = 0; m < kMods; ++m) fade[m] = onValue (m);
        for (int b = 0; b < 3; ++b) soloG[b] = soloTarget (b);
        monoFade = cur[pMonoBass] >= 20.0f ? 1.0f : 0.0f;
        gIn = dbToGain (cur[pInGain]); gOut = dbToGain (cur[pOutGain]); gLim = dbToGain (cur[pLimGain]);
        satK = satKFrom = 0.25f * std::pow (24.0f, cur[pDrive]);
        compareFade = cur[pCompare] > 0.5f ? 1.0f : 0.0f;
    }
    enum { mEq, mMb, mImg, mSat, mLim, kMods };
    float onValue (int m) const
    {
        static const int ids[kMods] { pEqOn, pMbOn, pImgOn, pSatOn, pLimOn };
        return target[(size_t) ids[m]] > 0.5f ? 1.0f : 0.0f;
    }
    float soloTarget (int b) const { const int s = (int) std::lround (target[pSolo]); return s == 0 || s == b + 1 ? 1.0f : 0.0f; }

    void smooth (int len)
    {
        const float k = 1.0f - std::exp (-(float) len / (0.03f * (float) fs));
        prev = cur;   // values at the start of this sub-block: per-sample values glide from prev to cur
        for (int i = 0; i < kNumParams; ++i)
            if (kSpecs[i].kind == kFloat)
                cur[(size_t) i] += (target[(size_t) i] - cur[(size_t) i]) * k;
            else
                cur[(size_t) i] = target[(size_t) i];
        updateCoefs (false);
        // switches fade over ~15 ms; per-sample ramps are computed from these
        const float step = (float) len / (0.015f * (float) fs);
        auto ramp = [step] (float& v, float t) { v = t > v ? std::min (t, v + step) : std::max (t, v - step); };
        for (int m = 0; m < kMods; ++m) { fadeFrom[m] = fade[m]; ramp (fade[m], onValue (m)); }
        for (int b = 0; b < 3; ++b) { soloFrom[b] = soloG[b]; ramp (soloG[b], soloTarget (b)); }
        monoFrom = monoFade; ramp (monoFade, cur[pMonoBass] >= 20.0f ? 1.0f : 0.0f);
        compareFrom = compareFade; ramp (compareFade, cur[pCompare] > 0.5f ? 1.0f : 0.0f);
        gInFrom = gIn; gIn = dbToGain (cur[pInGain]);
        gOutFrom = gOut; gOut = dbToGain (cur[pOutGain]);
        gLimFrom = gLim; gLim = dbToGain (cur[pLimGain]);
        subLen = len; subPos = 0;

        aAtt = std::exp (-1.0 / (0.001 * cur[pMbAttack] * fs));
        aRel = std::exp (-1.0 / (0.001 * cur[pMbRelease] * fs));
        aRms = 1.0 - std::exp (-1.0 / (0.005 * fs));
        limRel = 1.0f - (float) std::exp (-1.0 / (0.001 * cur[pLimRelease] * fs));
        ceilLin = dbToGain (cur[pCeiling]);
        satKFrom = satK; satK = 0.25f * std::pow (24.0f, cur[pDrive]);
    }

    void updateCoefs (bool force)
    {
        auto changed = [&] (std::initializer_list<int> ids)
        {
            bool c = force;
            for (int id : ids) if (std::abs (cur[(size_t) id] - used[(size_t) id]) > 1e-4f * (1.0f + std::abs (used[(size_t) id]))) c = true;
            if (c) for (int id : ids) used[(size_t) id] = cur[(size_t) id];
            return c;
        };
        if (changed ({ pLowCut, pLsFreq, pLsGain, pB1Freq, pB1Gain, pB1Q, pB2Freq, pB2Gain, pB2Q, pHsFreq, pHsGain }))
        {
            const auto e = eqCoefs (cur.data(), fs);
            const SvfCoefs* to[6] { &e.cut1, &e.cut2, &e.ls, &e.b1, &e.b2, &e.hs };
            for (int i = 0; i < 6; ++i) { eqFrom[i] = force ? *to[i] : eqTo[i]; eqTo[i] = *to[i]; }
            eqGlide = ! force;
        }
        else if (eqGlide)
        {
            for (int i = 0; i < 6; ++i) eqFrom[i] = eqTo[i];
            eqGlide = false;
        }
        if (changed ({ pXLow, pXHigh }))
            xo.set (cur[pXLow], std::max (cur[pXHigh], cur[pXLow] * 1.5f), fs);
        if (changed ({ pMonoBass }))
            sideHp1.c = sideHp2.c = svf::highpass (std::max (20.0f, cur[pMonoBass]), std::sqrt (0.5), fs);
        if (changed ({ pAirFreq }))
            airHp1.c = airHp2.c = svf::highpass (cur[pAirFreq], std::sqrt (0.5), fs * 4.0);   // runs oversampled
    }

    static inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
    inline float pv (int id, float t) const { return lerp (prev[(size_t) id], cur[(size_t) id], t); }

    inline void processSample (float& L, float& R)
    {
        const float t = (float) (++subPos) / (float) subLen;
        float f[kMods];
        for (int m = 0; m < kMods; ++m) f[m] = lerp (fadeFrom[m], fade[m], t);

        const float inL = L, inR = R;
        Meters::raise (meters.inPeak, std::max (std::abs (inL), std::abs (inR)));
        inLoud.push (inL, inR);
        inFeed.push (inL, inR);

        const float gi = lerp (gInFrom, gIn, t);
        float l = inL * gi, r = inR * gi;

        // 1. EQ (while a setting moves, its filters glide sample by sample: big gain moves stay smooth)
        {
            float el = l, er = r;
            Svf* eq[6] { &cut1, &cut2, &ls, &b1, &b2, &hs };
            for (int i = 0; i < 6; ++i)
            {
                if (eqGlide)
                {
                    auto& c = eq[i]->c; const auto& a = eqFrom[i]; const auto& b = eqTo[i];
                    c.g = a.g + (b.g - a.g) * t; c.k = a.k + (b.k - a.k) * t;
                    c.m0 = a.m0 + (b.m0 - a.m0) * t; c.m1 = a.m1 + (b.m1 - a.m1) * t; c.m2 = a.m2 + (b.m2 - a.m2) * t;
                    c.finish();
                }
                else if (subPos == 1) eq[i]->c = eqTo[i];
                el = eq[i]->process (el, 0); er = eq[i]->process (er, 1);
            }
            l = lerp (l, el, f[mEq]); r = lerp (r, er, f[mEq]);
        }

        // 2+3. three bands: dynamics, then width per band (one split serves both)
        {
            float bl[3], br[3];
            xo.split (l, 0, bl[0], bl[1], bl[2]);
            xo.split (r, 1, br[0], br[1], br[2]);
            l = r = 0;
            static const int thrId[3] { pThrLow, pThrMid, pThrHigh }, ratioId[3] { pRatioLow, pRatioMid, pRatioHigh },
                             gainId[3] { pGainLow, pGainMid, pGainHigh }, widthId[3] { pWidthLow, pWidthMid, pWidthHigh };
            for (int b = 0; b < 3; ++b)
            {
                const float gr = comp[b].process (bl[b], br[b], pv (thrId[b], t), pv (ratioId[b], t), aRms, aAtt, aRel);
                Meters::lower (meters.bandGr[b], gr * f[mMb]);
                const float g = lerp (1.0f, dbToGain (gr + pv (gainId[b], t)), f[mMb]);
                float m = 0.5f * (bl[b] + br[b]) * g, s = 0.5f * (bl[b] - br[b]) * g;
                s *= lerp (1.0f, pv (widthId[b], t), f[mImg]);
                const float solo = lerp (soloFrom[b], soloG[b], t);
                l += (m + s) * solo; r += (m - s) * solo;
            }
            // mono bass: no stereo below the chosen frequency
            const float mono = lerp (monoFrom, monoFade, t) * f[mImg];
            const float m = 0.5f * (l + r), s = 0.5f * (l - r);
            const float sh = sideHp2.process (sideHp1.process (s, 0), 0);
            const float s2 = lerp (s, sh, mono);
            l = m + s2; r = m - s2;
        }

        // 4. saturation + air, 4x oversampled (always runs, so its delay never changes)
        {
            const float k = lerp (satKFrom, satK, t), mix = pv (pSatMix, t), air = pv (pAirAmount, t);
            float o[2] { l, r };
            for (int ch = 0; ch < 2; ++ch)
            {
                float u[4];
                os.up (o[ch], ch, u);
                for (auto& x : u)
                {
                    const float sat = std::tanh (k * x) / k;   // unity gain for quiet signals, rounds off peaks
                    const float h = airHp2.process (airHp1.process (x, ch), ch);
                    x = lerp (x, sat, mix) + air * std::tanh (4.0f * h) * 0.25f;   // air lifts the top, softly saturated
                }
                const float wet = os.down (u, ch);
                auto& d = satDry[(size_t) ch];
                const float dry = d[(size_t) satPos];
                d[(size_t) satPos] = o[ch];
                o[ch] = lerp (dry, wet, f[mSat]);
            }
            satPos = (satPos + 1) % (int) satDry[0].size();
            l = o[0]; r = o[1];
        }

        // 5. limiter: look-ahead, stereo-linked, optional true-peak detection
        {
            const float gp = lerp (gLimFrom, gLim, t);
            const float pl = l * gp, pr = r * gp;
            const bool tp = cur[pTruePeak] > 0.5f;
            const float det = std::max (tpLim[0].push (pl, 0, tp), tpLim[1].push (pr, 1, tp));
            limReq[(size_t) reqPos] = det > ceilLin ? ceilLin / det : 1.0f;
            reqPos = (reqPos + 1) % (int) limReq.size();
            float hold = 1.0f;
            for (float v : limReq) hold = std::min (hold, v);
            const float gs = hold < gsPrev ? hold : gsPrev + (hold - gsPrev) * limRel;
            gsPrev = gs;
            boxSum += gs - limBox[(size_t) boxPos];
            limBox[(size_t) boxPos] = gs;
            boxPos = (boxPos + 1) % look;
            if (boxPos == 0) { boxSum = 0; for (float v : limBox) boxSum += v; }   // no drift
            const float g = (float) (boxSum / look);

            const int sz = (int) limAudio[0].size();
            const float dl = limAudio[0][(size_t) limPos], dr = limAudio[1][(size_t) limPos];
            limAudio[0][(size_t) limPos] = l; limAudio[1][(size_t) limPos] = r;   // dry (unpushed) for the bypass
            limPos = (limPos + 1) % sz;
            float ll = std::clamp (dl * lerp (gLimFrom, gLim, t) * g, -ceilLin, ceilLin);
            float lr = std::clamp (dr * lerp (gLimFrom, gLim, t) * g, -ceilLin, ceilLin);
            Meters::lower (meters.limGr, gainToDb (g) * f[mLim]);
            l = lerp (dl, ll, f[mLim]); r = lerp (dr, lr, f[mLim]);
        }

        const float go = lerp (gOutFrom, gOut, t);
        l *= go; r *= go;

        // meters always show the processed sound
        outLoud.push (l, r);
        outFeed.push (l, r);
        Meters::raise (meters.outPeakL, std::abs (l));
        Meters::raise (meters.outPeakR, std::abs (r));
        Meters::raise (meters.truePeakMax, tpOut.push (l, 0, true));
        cLR += (l * r - cLR) * corrA; cLL += (l * l - cLL) * corrA; cRR += (r * r - cRR) * corrA;

        // compare: the untouched input at the same loudness as the result
        auto& dL = dryAll[0]; auto& dR = dryAll[1];
        const float rawL = dL[(size_t) dryPos], rawR = dR[(size_t) dryPos];
        dL[(size_t) dryPos] = inL; dR[(size_t) dryPos] = inR;
        dryPos = (dryPos + 1) % (int) dL.size();
        const float cmp = lerp (compareFrom, compareFade, t);
        if (cmp > 0.0f)
        {
            if (inLoud.shortTerm > -60.0f && outLoud.shortTerm > -60.0f)
                matchDb += (std::clamp (outLoud.shortTerm - inLoud.shortTerm, -24.0f, 24.0f) - matchDb) * 0.0005f;
            const float mg = dbToGain (matchDb);
            l = lerp (l, rawL * mg, cmp); r = lerp (r, rawR * mg, cmp);
        }
        L = l; R = r;
    }

    double fs = 48000.0;
    Settings target {}, cur {}, prev {}, used {};
    bool hasTarget = false;
    float fade[kMods] {}, fadeFrom[kMods] {}, soloG[3] { 1, 1, 1 }, soloFrom[3] { 1, 1, 1 };
    float monoFade = 0, monoFrom = 0, compareFade = 0, compareFrom = 0;
    float gIn = 1, gInFrom = 1, gOut = 1, gOutFrom = 1, gLim = 1, gLimFrom = 1;
    int subLen = 1, subPos = 0;

    Svf cut1, cut2, ls, b1, b2, hs, sideHp1, sideHp2, airHp1, airHp2;
    SvfCoefs eqFrom[6], eqTo[6];
    bool eqGlide = false;
    Crossover3 xo;
    BandComp comp[3];
    double aAtt = 0.99, aRel = 0.999, aRms = 0.01;

    Oversampler4x os;
    float satK = 1.0f, satKFrom = 1.0f;
    std::vector<float> satDry[2]; int satPos = 0;

    TruePeak tpLim[2], tpOut;
    int look = 72, limDelay = 75, totalLatency = 138;
    std::vector<float> limReq, limBox, limAudio[2];
    int reqPos = 0, boxPos = 0, limPos = 0;
    double boxSum = 72;
    float gsPrev = 1, limRel = 0.001f, ceilLin = 0.89f;

    std::vector<float> dryAll[2]; int dryPos = 0;
    Loudness outLoud, inLoud;
    double cLR = 0, cLL = 0, cRR = 0, corrA = 1e-4;
    float matchDb = 0;
};
} // namespace mf
