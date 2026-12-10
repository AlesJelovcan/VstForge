// Strum tuner: synthetic plucked strings (Karplus-Strong with exact fractional tuning), each detuned by a known
// amount, strummed together and fed through the engine's tuner feed. Every string must read within 2 cents,
// in standard, drop and 8-string tunings. A single plucked string must give a single-note reading.
#include "../Source/PedalEngine.h"
#include "../Source/PolyTuner.h"
#include <cstdio>
#include <memory>
#include <vector>

static int fails = 0;
static void check (bool ok, const char* what) { printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; }

struct Pluck
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.9985f; uint32_t rng = 1;
    void pluck (double hz, double sr, uint32_t seed)
    {
        const double total = sr / hz + 0.5;              // averaging with the newer neighbour shortens the loop by half a sample
        len = (size_t) std::floor (total - 0.1); const double frac = total - (double) len;
        c = (float) ((1.0 - frac) / (1.0 + frac));
        buf.assign (len, 0.0f); pos = 0; rng = seed | 1u; apx = apy = 0;
        float lp = 0;
        for (auto& v : buf) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; lp += ((float) (int32_t) rng / 2147483648.0f - lp) * 0.6f; v = lp; }
    }
    float tick()
    {
        const float y = buf[pos], nxt = buf[(pos + 1) % len];
        const float avg = damp * 0.5f * (y + nxt);
        const float ap = c * avg + apx - c * apy; apx = avg; apy = ap;
        buf[pos] = ap;
        pos = (pos + 1) % len;
        return y;
    }
};

// strums (or plucks) the given strings, returns the reading after 'seconds'
static tuner::Reading play (const tuner::Tuning& t, const double* detune, const bool* playIt, double sr, double seconds, tuner::Mode mode)
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->tunerListen = true;
    e->prepare (sr, 256);
    std::vector<Pluck> s ((size_t) t.count);
    for (int k = 0; k < t.count; ++k)
        s[(size_t) k].pluck (tuner::noteHz (t.notes[k] + detune[k] / 100.0, 440.0), sr, 11u + (uint32_t) k * 7919u);
    const int total = (int) (seconds * sr);
    std::vector<float> L (256), R (256);
    for (int i = 0; i < total; i += 256)
    {
        for (int j = 0; j < 256; ++j)
        {
            float x = 0;
            for (int k = 0; k < t.count; ++k)
                if (playIt[k] && i + j >= k * (int) (0.015 * sr)) x += s[(size_t) k].tick() * 0.2f;   // a 15 ms strum
            L[(size_t) j] = R[(size_t) j] = x;
        }
        e->process (L.data(), R.data(), 256, 120.0);
    }
    const double rate = e->tunerFeed.rate;
    std::vector<float> x ((size_t) tuner::Analyzer::strumLength (rate));
    e->tunerFeed.latest (x.data(), (int) x.size());
    tuner::Analyzer a;
    return a.analyse (x.data(), (int) x.size(), rate, t.notes, t.count, 440.0, mode);
}

int main()
{
    const double detune[8] { -12, 7, 0, -25, 18, -4, 30, -9 };
    const bool all[8] { true, true, true, true, true, true, true, true };
    for (int ti : { 0, 6, 10, 19, 20 })   // standard, drop C, drop A, 8-string F#, 8-string drop E
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto& t = tuner::kTunings[ti];
            const auto r = play (t, detune, all, sr, 1.4, tuner::kAuto);
            float worst = 0; int heard = 0;
            printf ("      %-26s %5.0f Hz:", t.name, sr);
            for (int k = 0; k < t.count; ++k)
            {
                const auto& s = r.strings[k];
                if (s.heard) { ++heard; worst = std::max (worst, std::abs (s.cents - (float) detune[k])); }
                printf (s.heard ? " %+6.1f" : "   ----", s.cents);
            }
            printf ("  (worst error %.2f ct)\n", worst);
            char what[128]; snprintf (what, sizeof what, "strum %s @ %.0f: all %d strings heard, within 2 cents", t.name, sr, t.count);
            check (! r.single && heard == t.count && worst < 2.0f, what);
        }

    // one string plucked: a single-note reading on the right string, no ghost strum readings
    {
        const auto& t = tuner::kTunings[0];
        for (int k = 0; k < 6; ++k)
        {
            bool one[8] {}; one[k] = true;
            const auto r = play (t, detune, one, 48000.0, 1.2, tuner::kAuto);
            printf ("      single string %d: heard=%d single=%d string=%d cents %+.2f (expected %+.0f) note %d\n",
                    k, r.noteHeard, r.single, r.string, r.stringCents, detune[k], r.note);
            char what[96]; snprintf (what, sizeof what, "single string %d recognised, within 2 cents", k);
            check (r.single && r.string == k && std::abs (r.stringCents - (float) detune[k]) < 2.0f, what);
        }
    }
    // the lowest strings of an 8-string (E1 = 41 Hz, F#1 = 46 Hz) and a 5-string bass (B0 = 31 Hz), plucked alone
    for (int ti : { 20, 19, 22 })
    {
        const auto& t = tuner::kTunings[ti];
        bool one[8] {}; one[0] = true;
        const auto r = play (t, detune, one, 48000.0, 1.3, tuner::kAuto);
        printf ("      %s, lowest string: heard=%d single=%d hz=%.2f string=%d cents %+.2f (expected %+.0f)\n", t.name, r.noteHeard, r.single, r.hz, r.string, r.stringCents, detune[0]);
        char what[128]; snprintf (what, sizeof what, "%s: lowest string alone, within 1 cent", t.name);
        check (r.single && r.string == 0 && std::abs (r.stringCents - (float) detune[0]) < 1.0f, what);
    }
    // silence: nothing heard
    {
        const bool none[8] {};
        const auto r = play (tuner::kTunings[0], detune, none, 48000.0, 1.2, tuner::kAuto);
        int heard = 0; for (int k = 0; k < 6; ++k) heard += r.strings[k].heard;
        check (heard == 0 && ! r.noteHeard, "silence: no readings");
    }
    // the tuner mutes the output (and the plugin output fades back in afterwards)
    {
        auto e = std::make_unique<pedal::Engine>();
        for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
        e->prepare (48000.0, 256);
        e->tunerMute = true;
        std::vector<float> L (256, 0.5f), R (256, 0.5f);
        for (int i = 0; i < 40; ++i) { std::fill (L.begin(), L.end(), 0.5f); std::fill (R.begin(), R.end(), 0.5f); e->process (L.data(), R.data(), 256, 120); }
        const float muted = std::abs (L[255]);
        e->tunerMute = false;
        for (int i = 0; i < 40; ++i) { std::fill (L.begin(), L.end(), 0.5f); std::fill (R.begin(), R.end(), 0.5f); e->process (L.data(), R.data(), 256, 120); }
        printf ("      muted %.6f, after %.4f\n", muted, L[255]);
        check (muted < 1e-4f && std::abs (L[255] - 0.5f) < 1e-3f, "tuner mutes and unmutes");
    }
    printf (fails ? "%d FAILED\n" : "all tuner tests passed\n", fails);
    return fails;
}
