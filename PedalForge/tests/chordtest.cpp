// Harmonizer, Playing: Chords. A strummed chord in, every note must come out moved by its own interval
// in the scale (a 3rd above C is E, above E is G, above G is B), not the whole chord by one interval.
#include "../Source/PedalEngine.h"
#include <complex>
#include <cstdio>
#include <vector>
using namespace pedal;
const int SR = 48000;
static float midiHz (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12.0)); }

struct Pluck   // Karplus-Strong string with fractional-delay tuning (as in htest.cpp)
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.9985f; uint32_t rng = 1;
    void pluck (double hz, uint32_t seed)
    {
        const double total = SR / hz - 0.5;
        len = (size_t) std::floor (total - 0.1); const double frac = total - (double) len;
        c = (float) ((1.0 - frac) / (1.0 + frac));
        buf.assign (len, 0.0f); pos = 0; rng = seed | 1u;
        float lp = 0;
        for (auto& v : buf) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; lp += ((float) (int32_t) rng / 2147483648.0f - lp) * 0.5f; v = lp; }
    }
    float tick()
    {
        const float y = buf[pos], nxt = buf[(pos + 1) % len];
        const float avg = damp * 0.5f * (y + nxt);
        const float ap = c * avg + apx - c * apy; apx = avg; apy = ap;
        buf[pos] = ap; pos = (pos + 1) % len;
        return y;
    }
};

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> w = std::polar (1.0, -2.0 * 3.141592653589793 / (double) len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> wn = 1; for (size_t j = 0; j < len / 2; ++j) { auto u = a[i + j], v = a[i + j + len / 2] * wn; a[i + j] = u + v; a[i + j + len / 2] = u - v; wn *= w; } }
    }
}

static int failures = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-62s %8.1f\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++failures; }

// strums the chord through the Harmonizer (wet only, one voice) and returns the level (dB) at each frequency asked
static std::vector<double> run (std::vector<int> chord, int key, int mode, int interval, std::vector<double> probesHz, bool chordsMode = true)
{
    std::vector<float> p ((size_t) kNumParams);
    defaultParams (p.data());
    p[pHmOn] = 1; p[pHmKey] = (float) key; p[pHmMode] = (float) mode; p[pHmV1] = (float) interval; p[pHmV2] = 0;
    p[pHmV1Level] = 1; p[pHmV1Pan] = 0; p[pHmDry] = 0; p[pHmDetune] = 0; p[pHmPlaying] = chordsMode ? 1.0f : 0.0f;
    Context c; c.sr = SR; c.p = p.data();
    auto h = std::make_unique<Harmonizer>();
    h->prepare (SR);
    std::vector<Pluck> strings (chord.size());
    for (size_t s = 0; s < chord.size(); ++s) strings[s].pluck (midiHz (chord[s]), 11u + (uint32_t) s * 7u);
    const int total = SR * 2, block = 256;
    std::vector<float> out;
    std::vector<float> L (block), R (block);
    for (int done = 0; done < total; done += block)
    {
        for (int i = 0; i < block; ++i)
        {
            float x = 0; for (auto& s : strings) x += s.tick() * 0.18f;
            L[(size_t) i] = R[(size_t) i] = x;
        }
        h->process (L.data(), R.data(), block, c);
        for (int i = 0; i < block; ++i) out.push_back (0.5f * (L[(size_t) i] + R[(size_t) i]));
    }
    // spectrum of 0.4 .. 1.4 s, Hann, zero padded
    const size_t NF = 1 << 17, start = (size_t) (0.4 * SR), len = (size_t) SR;
    std::vector<std::complex<double>> a (NF);
    for (size_t i = 0; i < len; ++i) a[i] = out[start + i] * (0.5 - 0.5 * std::cos (2 * 3.141592653589793 * (double) i / (double) len));
    fft (a);
    double maxMag = 1e-12;
    for (size_t k = 1; k < NF / 2; ++k) maxMag = std::max (maxMag, std::abs (a[k]));
    std::vector<double> db;
    for (double f : probesHz)
    {
        double m = 0; const size_t k0 = (size_t) (f * 0.985 * NF / SR), k1 = (size_t) (f * 1.015 * NF / SR);
        for (size_t k = k0; k <= k1; ++k) m = std::max (m, std::abs (a[k]));
        db.push_back (20 * std::log10 (m / maxMag + 1e-12));
    }
    return db;
}

int main()
{
    const int third = 9;   // "+3rd" in INTERVALS
    {
        // C major chord C3 E3 G3 C4 (open C, x3201x) in C major, +3rd: E3 G3 B3 E4. Shifting it all by +4 would give G#3.
        auto d = run ({ 48, 52, 55, 60 }, 0, 0, third, { midiHz (52), midiHz (55), midiHz (59), midiHz (64), midiHz (56), midiHz (48) });
        const double weakest = std::min ({ d[0], d[1], d[2], d[3] });
        check (weakest > -20, "C major, +3rd: E3 G3 B3 E4 all there (weakest, dB)", weakest);
        check (d[4] < weakest - 10, "  no G#3 (what one interval for the chord would give, dB)", d[4]);
        check (d[5] < weakest - 10, "  the played C3 is gone from the harmony (dB)", d[5]);
    }
    {
        // open A minor as played on a guitar (x02210: A2 E3 A3 C4 E4) in A minor, +3rd: C3 G3 C4 E4 G4.
        // One fixed interval (+3) would put C4 on D#4. (Notes closer than ~3 semitones below C3 can't be told
        // apart in the 85 ms the harmony looks at; guitar voicings keep the low notes a 4th or 5th apart.)
        auto d = run ({ 45, 52, 57, 60, 64 }, 9, 5, third, { midiHz (48), midiHz (55), midiHz (60), midiHz (64), midiHz (67), midiHz (63) });
        const double weakest = std::min ({ d[0], d[1], d[2], d[3], d[4] });
        check (weakest > -20, "open A minor, +3rd: C3 G3 C4 E4 G4 all there (weakest, dB)", weakest);
        check (d[5] < weakest - 10, "  no D#4 (what one interval for the chord would give, dB)", d[5]);
    }
    {
        // a single note still works in Chords mode: A3 +3rd in A minor = C4
        auto d = run ({ 57 }, 9, 5, third, { midiHz (60), midiHz (61) });
        check (d[0] > -6 && d[1] < d[0] - 15, "single A3 in Chords mode -> C4 (dB, C#4 far below)", d[0]);
    }
    std::printf (failures ? "\n%d FAILED\n" : "\nchord harmony ok\n", failures);
    return failures ? 1 : 0;
}
