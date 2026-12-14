// MasterForge engine tests: plain g++, no JUCE.  MasterForge/tests/run.sh
#include "../Source/MasterEngine.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
#include <string>

// count allocations, to prove process() never allocates
static std::atomic<long> gAllocs { 0 };
void* operator new (std::size_t n) { ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str());
    if (! ok) ++failures;
}

struct Rig
{
    std::unique_ptr<mf::Engine> e = std::make_unique<mf::Engine>();
    mf::Settings s = mf::defaults();
    double fs;
    explicit Rig (double rate = 48000.0) : fs (rate) { e->prepare (fs, 512); }
    // runs the buffers through in 512-sample blocks
    void run (std::vector<float>& L, std::vector<float>& R)
    {
        for (size_t i = 0; i < L.size(); i += 512)
        {
            const int n = (int) std::min<size_t> (512, L.size() - i);
            e->setSettings (s);
            e->process (L.data() + i, R.data() + i, n);
        }
    }
};

static std::vector<float> sine (double f, double amp, double secs, double fs)
{
    std::vector<float> v ((size_t) (secs * fs));
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (amp * std::sin (2 * mf::kPi * f * (double) i / fs));
    return v;
}
static std::vector<float> noise (double amp, double secs, double fs, unsigned seed)
{
    std::mt19937 rng (seed); std::normal_distribution<float> d (0.0f, 1.0f);
    std::vector<float> v ((size_t) (secs * fs));
    for (auto& x : v) x = (float) amp * d (rng);
    return v;
}
static double rmsDb (const std::vector<float>& v, size_t from)
{
    double s = 0; for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
    return 10 * std::log10 (s / (double) (v.size() - from) + 1e-30);
}
static float peakOf (const std::vector<float>& v, size_t from)
{
    float m = 0; for (size_t i = from; i < v.size(); ++i) m = std::max (m, std::abs (v[i])); return m;
}
// true peak by 16x band-limited interpolation (a much longer kernel than the engine uses)
static float truePeak (const std::vector<float>& v, size_t from)
{
    float m = peakOf (v, from);
    for (size_t i = from + 32; i + 32 < v.size(); ++i)
        for (int p = 1; p < 16; ++p)
        {
            double acc = 0;
            for (int j = -31; j <= 32; ++j)
            {
                const double d = p / 16.0 - j, w = 0.5 + 0.5 * std::cos (mf::kPi * d / 33.0);
                acc += v[i + (size_t) j] * std::sin (mf::kPi * d) / (mf::kPi * d) * w;
            }
            m = std::max (m, (float) std::abs (acc));
        }
    return m;
}

static void testNeutral()
{
    std::puts ("== neutral settings change nothing (level)");
    for (int satOn = 0; satOn < 2; ++satOn)
        for (double f : { 40.0, 200.0, 1000.0, 5000.0, 12000.0, 18000.0 })
        {
            Rig r;
            r.s[mf::pSatOn] = (float) satOn; r.s[mf::pDrive] = 0; r.s[mf::pSatMix] = 0;
            auto L = sine (f, 0.1, 1.5, r.fs), R = L;
            r.run (L, R);
            const double d = rmsDb (L, 24000) - rmsDb (sine (f, 0.1, 1.5, r.fs), 24000);
            char msg[128]; std::snprintf (msg, sizeof msg, "%s %6.0f Hz: %+.3f dB", satOn ? "sat path" : "default ", f, d);
            check (std::abs (d) < (f > 15000 ? 0.25 : 0.1), msg);
        }
}

static void testLatency()
{
    std::puts ("== latency is what the engine reports");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Rig r (fs);
        r.s[mf::pSatOn] = 1; r.s[mf::pDrive] = 0; r.s[mf::pSatMix] = 0;   // through the oversampler as well
        const auto in = noise (0.05, 1.0, fs, 1);
        auto L = in, R = in;
        r.run (L, R);
        int best = 0; double bestC = 0;
        for (int lag = 0; lag < 600; ++lag)
        {
            double c = 0;
            for (size_t i = 20000; i < 40000; ++i) c += (double) L[i] * in[i - (size_t) lag];
            if (c > bestC) { bestC = c; best = lag; }
        }
        char msg[128]; std::snprintf (msg, sizeof msg, "%.0f Hz: reported %d, measured %d", fs, r.e->latency(), best);
        check (best == r.e->latency(), msg);
    }
}

static void testLimiter()
{
    std::puts ("== limiter holds the ceiling");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int tp = 0; tp < 2; ++tp)
          for (int bright = 0; bright < 2; ++bright)
        {
            Rig r (fs);
            r.s[mf::pLimGain] = 12; r.s[mf::pCeiling] = -1; r.s[mf::pTruePeak] = (float) tp; r.s[mf::pLimRelease] = 20;
            auto L = noise (0.25, 3.0, fs, 2), R = noise (0.25, 3.0, fs, 3);
            if (bright == 0)   // music has far less energy near the top than white noise: tilt it down
                for (auto* v : { &L, &R }) { float z = 0; for (auto& x : *v) { z += (x - z) * 0.3f; x = z * 2.0f; } }
            // plus a few sharp transients
            for (size_t i = 10000; i < L.size(); i += 17000) { L[i] = 0.99f; R[i + 1] = -0.99f; }
            r.run (L, R);
            const float ceil = mf::dbToGain (-1.0f);
            const size_t from = (size_t) (0.1 * fs);
            const float pk = std::max (peakOf (L, from), peakOf (R, from));
            const float tpk = std::max (truePeak (L, from), truePeak (R, from));
            char msg[160]; std::snprintf (msg, sizeof msg, "%.0f Hz, %s noise, true peak %s: sample peak %.2f dB, true peak %.2f dB, GR meter %.1f dB",
                                          fs, bright ? "white" : "dark ", tp ? "on " : "off", mf::gainToDb (pk), mf::gainToDb (tpk), r.e->meters.limGr.load());
            check (pk <= ceil * 1.0001f && (! tp || tpk <= mf::dbToGain (bright ? -0.7f : -0.85f)) && r.e->meters.limGr.load() < -3, msg);
        }
}

static void testLoudness()
{
    std::puts ("== loudness meter (EBU Tech 3341 cases)");
    const double fs = 48000;
    {
        mf::Loudness m; m.prepare (fs);
        const auto s = sine (1000, mf::dbToGain (-23), 20, fs);
        for (float x : s) m.push (x, x);
        char msg[128]; std::snprintf (msg, sizeof msg, "1 kHz -23 dBFS: M %.2f  S %.2f  I %.2f LUFS", m.momentary, m.shortTerm, m.integrated);
        check (std::abs (m.integrated + 23) < 0.1 && std::abs (m.momentary + 23) < 0.1 && std::abs (m.shortTerm + 23) < 0.1, msg);
    }
    {
        mf::Loudness m; m.prepare (fs);
        for (auto [db, secs] : { std::pair<double, double> { -36, 10 }, { -23, 60 }, { -36, 10 } })
            for (float x : sine (1000, mf::dbToGain ((float) db), secs, fs)) m.push (x, x);
        char msg[128]; std::snprintf (msg, sizeof msg, "-36 / -23 / -36 dBFS (relative gate): I %.2f LUFS", m.integrated);
        check (std::abs (m.integrated + 23) < 0.1, msg);
    }
    {
        mf::Loudness m; m.prepare (44100);
        for (float x : sine (1000, mf::dbToGain (-23), 10, 44100)) m.push (x, x);
        char msg[128]; std::snprintf (msg, sizeof msg, "44.1 kHz: I %.2f LUFS", m.integrated);
        check (std::abs (m.integrated + 23) < 0.1, msg);
    }
}

static void testDynamics()
{
    std::puts ("== multiband dynamics");
    Rig r;
    for (int id : { mf::pThrLow, mf::pThrMid, mf::pThrHigh }) r.s[(size_t) id] = -30;
    for (int id : { mf::pRatioLow, mf::pRatioMid, mf::pRatioHigh }) r.s[(size_t) id] = 4;
    auto L = sine (1000, 0.3, 2, r.fs), R = L;
    r.run (L, R);
    const double d = rmsDb (L, 48000) - rmsDb (sine (1000, 0.3, 2, r.fs), 48000);
    char msg[128]; std::snprintf (msg, sizeof msg, "-10 dBFS sine, thr -30, 4:1: %.1f dB (expect about -15), mid GR meter %.1f",
                                  d, r.e->meters.bandGr[1].load());
    check (d < -12 && d > -18 && r.e->meters.bandGr[1].load() < -10, msg);

    Rig q; q.s[mf::pRatioMid] = 1; q.s[mf::pGainMid] = 6;
    auto A = sine (1000, 0.05, 1, q.fs), B = A;
    q.run (A, B);
    std::snprintf (msg, sizeof msg, "mid makeup +6: %+.2f dB", rmsDb (A, 24000) - rmsDb (sine (1000, 0.05, 1, q.fs), 24000));
    check (std::abs (rmsDb (A, 24000) - rmsDb (sine (1000, 0.05, 1, q.fs), 24000) - 6) < 0.3, msg);

    Rig o; o.s[mf::pSolo] = 3;   // high band only
    auto C = sine (100, 0.1, 1, o.fs), D = C;
    o.run (C, D);
    std::snprintf (msg, sizeof msg, "solo high band removes 100 Hz: %.1f dB", rmsDb (C, 24000) - rmsDb (sine (100, 0.1, 1, o.fs), 24000));
    check (rmsDb (C, 24000) - rmsDb (sine (100, 0.1, 1, o.fs), 24000) < -40, msg);
}

static void testWidth()
{
    std::puts ("== stereo width");
    {
        Rig r; for (int id : { mf::pWidthLow, mf::pWidthMid, mf::pWidthHigh }) r.s[(size_t) id] = 0;
        auto L = noise (0.1, 1, r.fs, 4), R = noise (0.1, 1, r.fs, 5);
        r.run (L, R);
        float diff = 0; for (size_t i = 10000; i < L.size(); ++i) diff = std::max (diff, std::abs (L[i] - R[i]));
        char msg[128]; std::snprintf (msg, sizeof msg, "width 0 makes it mono: max L-R %.2e", diff);
        check (diff < 1e-4f, msg);
    }
    {
        Rig r; r.s[mf::pMonoBass] = 150;
        auto lo = sine (50, 0.1, 1.5, r.fs), hi = sine (2000, 0.1, 1.5, r.fs);
        auto L = lo, R = lo; for (auto& x : R) x = -x;   // pure side
        r.run (L, R);
        auto L2 = hi, R2 = hi; for (auto& x : R2) x = -x;
        Rig r2; r2.s[mf::pMonoBass] = 150; r2.run (L2, R2);
        const double dLo = rmsDb (L, 36000) - rmsDb (lo, 36000), dHi = rmsDb (L2, 36000) - rmsDb (hi, 36000);
        char msg[128]; std::snprintf (msg, sizeof msg, "mono bass 150 Hz: side at 50 Hz %.1f dB, at 2 kHz %+.2f dB", dLo, dHi);
        check (dLo < -15 && std::abs (dHi) < 0.3, msg);
    }
}

static void testSaturation()
{
    std::puts ("== saturation");
    Rig r; r.s[mf::pSatOn] = 1; r.s[mf::pDrive] = 1; r.s[mf::pSatMix] = 1; r.s[mf::pLimOn] = 0;
    auto L = sine (100, 0.01, 1, r.fs), R = L;
    r.run (L, R);
    char msg[128]; std::snprintf (msg, sizeof msg, "quiet signal keeps its level: %+.2f dB", rmsDb (L, 24000) - rmsDb (sine (100, 0.01, 1, r.fs), 24000));
    check (std::abs (rmsDb (L, 24000) - rmsDb (sine (100, 0.01, 1, r.fs), 24000)) < 0.3, msg);

    Rig h; h.s = r.s;
    auto A = sine (1000, 0.5, 1, h.fs), B = A;
    h.run (A, B);
    // 3rd harmonic level by correlation
    double c = 0, s = 0, f = 0;
    for (size_t i = 24000; i < A.size(); ++i)
    {
        c += A[i] * std::cos (2 * mf::kPi * 3000 * (double) i / h.fs); s += A[i] * std::sin (2 * mf::kPi * 3000 * (double) i / h.fs);
        f += A[i] * std::sin (2 * mf::kPi * 1000 * (double) (i - (size_t) h.e->latency()) / h.fs);
    }
    const double h3 = 20 * std::log10 (std::sqrt (c * c + s * s) / std::abs (f));
    std::snprintf (msg, sizeof msg, "full drive adds harmonics: 3rd at %.1f dB", h3);
    check (h3 > -30, msg);
}

static void testCompare()
{
    std::puts ("== compare at matched loudness");
    Rig r; r.s[mf::pLimGain] = 8;
    auto L = noise (0.1, 8, r.fs, 6), R = noise (0.1, 8, r.fs, 7);
    auto L2 = L, R2 = R;
    r.run (L, R);
    Rig c; c.s = r.s; c.s[mf::pCompare] = 1;
    c.run (L2, R2);
    const double proc = rmsDb (L, 300000), cmp = rmsDb (L2, 300000);
    char msg[128]; std::snprintf (msg, sizeof msg, "processed %.2f dB, original at matched level %.2f dB", proc, cmp);
    check (std::abs (proc - cmp) < 1.0, msg);
}

static void testSafety()
{
    std::puts ("== real-time safety and extreme settings");
    Rig r;
    std::mt19937 rng (9);
    std::vector<float> L (512), R (512);
    const long before = gAllocs.load();
    bool finite = true;
    float maxOut = 0;
    for (int block = 0; block < 4000; ++block)
    {
        if (block % 50 == 0)   // random settings, including all the extremes
            for (int i = 0; i < mf::kNumParams; ++i)
            {
                const auto& sp = mf::kSpecs[i];
                const int pick = (int) (rng() % 3);
                float v = pick == 0 ? sp.min : pick == 1 ? sp.max : sp.min + (sp.max - sp.min) * (float) (rng() % 1000) / 1000.0f;
                if (sp.kind != mf::kFloat) v = std::round (v);
                r.s[(size_t) i] = v;
            }
        r.s[mf::pCompare] = 0;
        for (int i = 0; i < 512; ++i) { L[(size_t) i] = (float) ((int) (rng() % 2001) - 1000) / 400.0f; R[(size_t) i] = L[(size_t) i] * 0.3f; }
        r.e->setSettings (r.s);
        r.e->process (L.data(), R.data(), 512);
        for (int i = 0; i < 512; ++i)
        {
            finite &= std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]);
            if (r.s[mf::pLimOn] > 0.5f && block % 50 > 25) maxOut = std::max (maxOut, std::abs (L[(size_t) i]) / mf::dbToGain (r.s[mf::pOutGain]));
        }
    }
    const long allocs = gAllocs.load() - before;
    check (allocs == 0, "process() never allocates (" + std::to_string (allocs) + " allocations)");
    check (finite, "output always finite (loud input, random extreme settings)");
    char msg[128]; std::snprintf (msg, sizeof msg, "limiter on: never above 0 dBFS (max %.2f dB)", mf::gainToDb (maxOut));
    check (maxOut <= 1.002f, msg);
}

static void testPresets()
{
    std::puts ("== presets");
    bool idsOk = true;
    for (auto& p : mf::presets())
        for (auto& [id, v] : p.values)
        {
            const int i = mf::findParam (id);
            if (i < 0 || v < mf::kSpecs[i].min || v > mf::kSpecs[i].max) { idsOk = false; std::printf ("    bad: %s %s=%g\n", p.name, id, v); }
        }
    check (idsOk, "every preset value is a real parameter, in range");
    for (int i = 0; i < (int) mf::presets().size(); ++i)
    {
        Rig r; r.s = mf::presetSettings (i);
        auto L = noise (0.08, 4, r.fs, 10), R = noise (0.08, 4, r.fs, 11);
        r.run (L, R);
        const float pk = std::max (peakOf (L, 4800), peakOf (R, 4800));
        char msg[160]; std::snprintf (msg, sizeof msg, "%-16s peak %.2f dB, loudness %.1f LUFS (short-term)",
                                      mf::presets()[(size_t) i].name, mf::gainToDb (pk), r.e->meters.shortTerm.load());
        check (std::isfinite (pk) && pk <= mf::dbToGain (r.s[mf::pCeiling]) * 1.0001f, msg);
    }
}

int main()
{
    testNeutral();
    testLatency();
    testLimiter();
    testLoudness();
    testDynamics();
    testWidth();
    testSaturation();
    testCompare();
    testSafety();
    testPresets();
    std::printf (failures ? "%d FAILED\n" : "ALL OK\n", failures);
    return failures ? 1 : 0;
}
