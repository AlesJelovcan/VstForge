// MasterForge listening + measurement renders:  MasterForge/tests/run.sh --render [your_mix.wav]
//  1. every preset applied to a mix (yours, or a generated test song) -> renders/<n>_<preset>.wav, loudness table
//  2. clicks: knobs jumping and switches flipping while audio plays, measured as a burst of top-end energy
//  3. aliasing: hard-driven saturation on high tones, energy that isn't a harmonic of the tone
#include "../Source/MasterEngine.h"
#include <complex>
#include <functional>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <string>

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str());
    if (! ok) ++failures;
}

// ---------------------------------------------------------------- WAV in/out
struct Audio { std::vector<float> L, R; double fs = 48000; };

static bool readWav (const char* path, Audio& a)
{
    FILE* f = std::fopen (path, "rb");
    if (! f) return false;
    std::vector<unsigned char> d;
    unsigned char buf[65536]; size_t n;
    while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) d.insert (d.end(), buf, buf + n);
    std::fclose (f);
    auto u16 = [&] (size_t p) { return (unsigned) d[p] | (unsigned) d[p + 1] << 8; };
    auto u32 = [&] (size_t p) { return u16 (p) | u16 (p + 2) << 16; };
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) || std::memcmp (d.data() + 8, "WAVE", 4)) return false;
    unsigned fmt = 0, ch = 0, bits = 0; size_t p = 12;
    while (p + 8 <= d.size())
    {
        const size_t len = u32 (p + 4);
        if (! std::memcmp (d.data() + p, "fmt ", 4)) { fmt = u16 (p + 8); ch = u16 (p + 10); a.fs = u32 (p + 12); bits = u16 (p + 22);
                                                       if (fmt == 0xFFFE) fmt = u16 (p + 32); }
        if (! std::memcmp (d.data() + p, "data", 4))
        {
            const size_t bps = bits / 8, frames = std::min (len, d.size() - p - 8) / (bps * ch);
            a.L.resize (frames); a.R.resize (frames);
            for (size_t i = 0; i < frames; ++i)
                for (unsigned c = 0; c < std::min (ch, 2u); ++c)
                {
                    const unsigned char* s = d.data() + p + 8 + (i * ch + c) * bps;
                    float v = 0;
                    if (fmt == 3 && bits == 32) std::memcpy (&v, s, 4);
                    else if (bits == 16) v = (float) (int16_t) (s[0] | s[1] << 8) / 32768.0f;
                    else if (bits == 24) v = (float) ((int32_t) ((unsigned) s[0] << 8 | (unsigned) s[1] << 16 | (unsigned) s[2] << 24) >> 8) / 8388608.0f;
                    else if (bits == 32) v = (float) ((double) (int32_t) ((unsigned) s[0] | (unsigned) s[1] << 8 | (unsigned) s[2] << 16 | (unsigned) s[3] << 24) / 2147483648.0);
                    (c == 0 ? a.L : a.R)[i] = v;
                }
            if (ch == 1) a.R = a.L;
            return frames > 0;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

static void writeWav (const std::string& path, const Audio& a)   // 24-bit
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) a.L.size(), bytes = n * 6, sr = (uint32_t) a.fs;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 (sr); u32 (sr * 6); u16 (6); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (uint32_t i = 0; i < n; ++i)
        for (float s : { a.L[i], a.R[i] })
        {
            const int32_t v = (int32_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 8388607.0f);
            const unsigned char b[3] { (unsigned char) v, (unsigned char) (v >> 8), (unsigned char) (v >> 16) };
            std::fwrite (b, 1, 3, f);
        }
    std::fclose (f);
}

// ---------------------------------------------------------------- a generated, unmastered test song (12 s, 120 bpm)
static Audio makeSong (double fs)
{
    Audio a; a.fs = fs;
    const size_t n = (size_t) (12 * fs);
    a.L.assign (n, 0); a.R.assign (n, 0);
    std::mt19937 rng (7); std::uniform_real_distribution<float> u (-1, 1);
    const double beat = 0.5 * fs;
    auto add = [&] (size_t at, float l, float r) { if (at < n) { a.L[at] += l; a.R[at] += r; } };
    const int bassNotes[4] { 33, 33, 29, 31 };            // A, A, F, G (MIDI)
    const int chords[4][3] { { 57, 60, 64 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
    auto hz = [] (int m) { return 440.0 * std::pow (2.0, (m - 69) / 12.0); };
    for (int b = 0; b < 24; ++b)
    {
        const size_t t0 = (size_t) (b * beat);
        // kick on every beat: pitch drop + click
        for (size_t i = 0; i < (size_t) (0.35 * fs); ++i)
        {
            const double t = i / fs, f = 50 + 110 * std::exp (-t * 30), ph = 2 * mf::kPi * (50 * t + 110 * (1 - std::exp (-t * 30)) / 30);
            (void) f;
            const float v = (float) (0.55 * std::sin (ph) * std::exp (-t * 9) + (i < 40 ? 0.2 * u (rng) : 0));
            add (t0 + i, v, v);
        }
        // snare on 2 and 4
        if (b % 2 == 1)
        {
            float lp = 0;
            for (size_t i = 0; i < (size_t) (0.25 * fs); ++i)
            {
                const double t = i / fs; lp += (u (rng) - lp) * 0.5f;
                const float v = (float) (0.28 * lp * std::exp (-t * 18) + 0.22 * std::sin (2 * mf::kPi * 185 * t) * std::exp (-t * 30));
                add (t0 + i, v * 0.9f, v);
            }
        }
        // hi-hats on eighths, a little to the right
        for (int e = 0; e < 2; ++e)
        {
            float prev = 0;
            for (size_t i = 0; i < (size_t) (0.06 * fs); ++i)
            {
                const float w = u (rng), hp = w - prev; prev = w;
                const float v = (float) (0.06 * hp * std::exp (-(double) i / fs * 70));
                add (t0 + (size_t) (e * beat / 2) + i, v * 0.6f, v);
            }
        }
    }
    // bass (filtered saw) and a wide chord pad (detuned saws left/right)
    double bph = 0, pph[3][2] {}; float blp = 0, plp[2] {};
    for (size_t i = 0; i < n; ++i)
    {
        const int bar = (int) (i / (4 * beat)) % 4;
        const double inBeat = std::fmod ((double) i, beat / 2) / fs;
        bph += hz (bassNotes[bar]) / fs; bph -= std::floor (bph);
        blp += ((float) (2 * bph - 1) - blp) * 0.03f;
        const float bass = blp * 0.35f * (float) std::exp (-inBeat * 4);
        float pad[2] {};
        for (int k = 0; k < 3; ++k)
            for (int c = 0; c < 2; ++c)
            {
                pph[k][c] += hz (chords[bar][k]) * (c ? 1.004 : 0.996) / fs; pph[k][c] -= std::floor (pph[k][c]);
                pad[c] += (float) (2 * pph[k][c] - 1);
            }
        for (int c = 0; c < 2; ++c) plp[c] += (pad[c] - plp[c]) * 0.08f;
        a.L[i] += bass + plp[0] * 0.05f;
        a.R[i] += bass + plp[1] * 0.05f;
    }
    return a;
}

// ---------------------------------------------------------------- helpers
static Audio process (const Audio& in, const std::function<void (mf::Settings&, size_t)>& automate, mf::Settings s, int block = 256)
{
    auto e = std::make_unique<mf::Engine>();
    e->prepare (in.fs, block);
    Audio out = in;
    for (size_t i = 0; i < out.L.size(); i += (size_t) block)
    {
        const int len = (int) std::min<size_t> ((size_t) block, out.L.size() - i);
        if (automate) automate (s, i);
        e->setSettings (s);
        e->process (out.L.data() + i, out.R.data() + i, len);
    }
    return out;
}

static double lufsOf (const Audio& a)
{
    mf::Loudness m; m.prepare (a.fs);
    for (size_t i = 0; i < a.L.size(); ++i) m.push (a.L[i], a.R[i]);
    return m.integrated;
}

// in-place radix-2 FFT
static void fft (std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2 * mf::kPi / (double) len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> wn (1);
            for (size_t k = 0; k < len / 2; ++k, wn *= w)
            {
                const auto a = x[i + k], b = x[i + k + len / 2] * wn;
                x[i + k] = a + b; x[i + k + len / 2] = a - b;
            }
        }
    }
}

// top-end bursts: energy above ~12 kHz in 1 ms windows (4th-order high-pass), loudest window in dBFS
static double clickMeter (const std::vector<float>& v, double fs, size_t from)
{
    mf::Biquad a, b;
    a.c = mf::design::highpass (12000, 0.5412, fs); b.c = mf::design::highpass (12000, 1.3066, fs);
    const size_t w = (size_t) (0.001 * fs);
    double acc = 0, worst = 0; size_t k = 0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const float y = b.process (a.process (v[i], 0), 0);
        if (i < from) continue;
        acc += (double) y * y;
        if (++k == w) { worst = std::max (worst, acc / (double) w); acc = 0; k = 0; }
    }
    return 10 * std::log10 (worst + 1e-30);
}

// ---------------------------------------------------------------- 1. presets on a mix
static void renderPresets (const Audio& mix, const std::string& dir)
{
    std::puts ("== presets on the mix (renders in tests/renders)");
    writeWav (dir + "/00_original.wav", mix);
    std::printf ("  %-16s %8s %9s\n", "", "LUFS", "peak dB");
    auto peak = [] (const Audio& a) { float m = 0; for (size_t i = 0; i < a.L.size(); ++i) m = std::max ({ m, std::abs (a.L[i]), std::abs (a.R[i]) }); return mf::gainToDb (m); };
    std::printf ("  %-16s %8.1f %9.2f\n", "original", lufsOf (mix), peak (mix));
    for (int p = 0; p < (int) mf::presets().size(); ++p)
    {
        const auto out = process (mix, nullptr, mf::presetSettings (p));
        std::string name = mf::presets()[(size_t) p].name;
        for (auto& c : name) if (! std::isalnum ((unsigned char) c)) c = '_';
        char file[256]; std::snprintf (file, sizeof file, "%s/%02d_%s.wav", dir.c_str(), p + 1, name.c_str());
        writeWav (file, out);
        std::printf ("  %-16s %8.1f %9.2f\n", mf::presets()[(size_t) p].name, lufsOf (out), peak (out));
    }
}

// ---------------------------------------------------------------- 2. clicks
static void testClicks (const Audio& mix)
{
    std::puts ("== clicks while knobs jump and switches flip (loudest 1 ms burst above 12 kHz)");
    const double fs = 48000;
    // a low tone has no top end of its own, so any click shows up clearly
    Audio tone; tone.fs = fs;
    tone.L.resize ((size_t) (6 * fs));
    for (size_t i = 0; i < tone.L.size(); ++i) tone.L[i] = (float) (0.1 * std::sin (2 * mf::kPi * 110 * (double) i / fs));
    tone.R = tone.L;
    for (size_t i = 0; i < tone.R.size(); ++i) tone.R[i] *= 0.7f;   // some stereo, so width does something

    auto base = mf::defaults();
    base[mf::pSatOn] = 0;
    const double quiet = clickMeter (process (tone, nullptr, base).L, fs, (size_t) fs);
    std::printf ("  still settings (reference): %.1f dBFS\n", quiet);

    struct Case { const char* what; int id; float a, b; };
    const Case cases[] {
        { "EQ on/off",         mf::pEqOn,      0, 1 },   { "dynamics on/off", mf::pMbOn, 0, 1 },
        { "width on/off",      mf::pImgOn,     0, 1 },   { "saturation on/off", mf::pSatOn, 0, 1 },
        { "limiter on/off",    mf::pLimOn,     0, 1 },   { "true peak on/off", mf::pTruePeak, 0, 1 },
        { "compare on/off",    mf::pCompare,   0, 1 },   { "solo band",       mf::pSolo, 0, 2 },
        { "low cut 10-300 Hz", mf::pLowCut,   10, 300 }, { "low shelf +-12 dB", mf::pLsGain, -12, 12 },
        { "bell 1 freq",       mf::pB1Freq,   60, 2000 },{ "bell 1 gain",     mf::pB1Gain, -12, 12 },
        { "high shelf +-12",   mf::pHsGain,  -12, 12 },  { "crossover low",   mf::pXLow, 60, 1000 },
        { "low threshold",     mf::pThrLow,  -40, 0 },   { "low makeup",      mf::pGainLow, -6, 12 },
        { "low width 0-2",     mf::pWidthLow,  0, 2 },   { "mono bass 0-300", mf::pMonoBass, 0, 300 },
        { "drive 0-100 %",     mf::pDrive,     0, 1 },   { "air 0-100 %",     mf::pAirAmount, 0, 1 },
        { "limiter push 0-18", mf::pLimGain,   0, 18 },  { "ceiling -6..0",   mf::pCeiling, -6, 0 },
        { "input -24..+24",    mf::pInGain,  -24, 24 },  { "output -24..0",   mf::pOutGain, -24, 0 },
    };
    for (auto& c : cases)
    {
        auto s = base;
        if (c.id == mf::pDrive || c.id == mf::pAirAmount) { s[mf::pSatOn] = 1; s[mf::pSatMix] = 1; }
        if (c.id == mf::pThrLow || c.id == mf::pGainLow) s[mf::pRatioLow] = 4;
        // jump every 0.4 s, from the first second on
        const auto out = process (tone, [&] (mf::Settings& st, size_t i)
        {
            st[(size_t) c.id] = (i < (size_t) fs || (i / (size_t) (0.4 * fs)) % 2 == 0) ? c.a : c.b;
        }, s);
        const double worst = clickMeter (out.L, fs, (size_t) fs);
        // the same moves on a still reference with the end setting (saturation and EQ add real top end of their own)
        auto still = s; still[(size_t) c.id] = c.b;
        const double ref = std::max (quiet, clickMeter (process (tone, nullptr, still).L, fs, (size_t) fs));
        char msg[160]; std::snprintf (msg, sizeof msg, "%-18s %6.1f dBFS (still: %6.1f)", c.what, worst, ref);
        check (worst < std::max (-70.0, ref + 12.0), msg);
    }
    // switching presets on real music
    const auto out = process (mix, [&] (mf::Settings& st, size_t i)
    {
        st = mf::presetSettings ((int) (i / (size_t) (0.5 * mix.fs)) % (int) mf::presets().size());
    }, base);
    double stillWorst = -200;
    for (int p = 0; p < (int) mf::presets().size(); ++p)
        stillWorst = std::max (stillWorst, clickMeter (process (mix, nullptr, mf::presetSettings (p)).L, mix.fs, (size_t) mix.fs));
    const double sw = clickMeter (out.L, mix.fs, (size_t) mix.fs);
    char msg[160]; std::snprintf (msg, sizeof msg, "preset switching every 0.5 s on music: %.1f dBFS (loudest preset held still: %.1f)", sw, stillWorst);
    check (sw < stillWorst + 3.0, msg);
}

// ---------------------------------------------------------------- 3. aliasing
static double worstAlias (double f0, double fs, float drive, bool oversampled)
{
    const size_t N = 1 << 16;
    std::vector<std::complex<double>> x (N);
    std::vector<float> L ((size_t) (fs * 0.5) + N), R;
    for (size_t i = 0; i < L.size(); ++i) L[i] = (float) (0.5 * std::sin (2 * mf::kPi * f0 * (double) i / fs));
    if (oversampled)
    {
        Audio a; a.fs = fs; a.L = L; a.R = L;
        auto s = mf::defaults();
        s[mf::pSatOn] = 1; s[mf::pDrive] = drive; s[mf::pSatMix] = 1; s[mf::pLimOn] = 0; s[mf::pEqOn] = 0;
        L = process (a, nullptr, s).L;
    }
    else   // the same curve without oversampling, for comparison
    {
        const float k = 0.25f * std::pow (24.0f, drive);
        for (auto& v : L) v = std::tanh (k * v) / k;
    }
    const size_t off = L.size() - N;
    for (size_t i = 0; i < N; ++i)
    {
        const double ph = 2 * mf::kPi * (double) i / (double) N;   // Blackman-Harris: leakage below -92 dB
        const double w = 0.35875 - 0.48829 * std::cos (ph) + 0.14128 * std::cos (2 * ph) - 0.01168 * std::cos (3 * ph);
        x[i] = L[off + i] * w;
    }
    fft (x);
    // fundamental level, then the loudest bin that is not near a harmonic (folded or not)
    const double binHz = fs / (double) N;
    auto mag = [&] (size_t k) { return std::abs (x[k]); };
    double fund = 0;
    for (size_t k = (size_t) (f0 / binHz) - 6; k <= (size_t) (f0 / binHz) + 6; ++k) fund = std::max (fund, mag (k));
    double worst = 0;
    for (size_t k = (size_t) (20 / binHz); k < (size_t) (20000 / binHz) && k < N / 2; ++k)
    {
        const double f = k * binHz, h = f / f0;
        if (std::abs (h - std::round (h)) * f0 < 10 * binHz) continue;   // a real harmonic
        worst = std::max (worst, mag (k));
    }
    return 20 * std::log10 (worst / fund + 1e-12);
}

static void testAliasing()
{
    std::puts ("== aliasing from saturation (loudest non-harmonic tone under 20 kHz, relative to the tone)");
    for (double fs : { 44100.0, 48000.0 })
        for (double f0 : { 2500.0, 5000.0, 7500.0, 11000.0 })
            for (float drive : { 0.5f, 1.0f })
            {
                const double os = worstAlias (f0, fs, drive, true), raw = worstAlias (f0, fs, drive, false);
                char msg[160]; std::snprintf (msg, sizeof msg, "%5.1f kHz rate, %5.0f Hz tone, drive %3.0f %%: %6.1f dB   (without oversampling %6.1f dB)",
                                              fs / 1000, f0, drive * 100, os, raw);
                // a gentle drive must stay clean; a full drive on loud high tones is a hard clip: there it only has to be far better than no oversampling
                check (drive < 0.75f || f0 < 6000 ? os < -70.0 : os < raw - 20.0, msg);
            }
}

int main (int argc, char** argv)
{
    Audio mix;
    if (argc > 1 && readWav (argv[1], mix)) std::printf ("mix: %s (%.1f s, %.0f Hz)\n", argv[1], mix.L.size() / mix.fs, mix.fs);
    else { mix = makeSong (48000); std::puts ("mix: generated test song (pass a .wav to use your own)"); }
    renderPresets (mix, "renders");
    testClicks (mix);
    testAliasing();
    std::printf (failures ? "%d FAILED\n" : "ALL OK\n", failures);
    return failures ? 1 : 0;
}
