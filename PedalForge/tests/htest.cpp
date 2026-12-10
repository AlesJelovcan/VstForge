// Harmonizer problem reproduction: low notes, stability, onset behaviour
#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <string>
#include <functional>
const int SR = 48000;
static float midiHz (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12.0)); }

// plucked string with fractional-delay tuning (accurate pitch) and optional pickup high-pass (weak fundamental)
struct Pluck
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.997f; uint32_t rng = 1;
    float hp = 0, hpc = 0;
    void pluck (double hz, uint32_t seed, float weakFund = 0.0f)
    {
        const double total = SR / hz - 0.5;              // averaging filter adds half a sample
        len = (size_t) std::floor (total - 0.1); const double frac = total - (double) len;   // allpass covers 0.1..1.1
        c = (float) ((1.0 - frac) / (1.0 + frac));
        buf.assign (len, 0.0f); pos = 0; rng = seed | 1u; apx = apy = 0;
        float lp = 0;
        for (auto& v : buf) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; lp += ((float) (int32_t) rng / 2147483648.0f - lp) * 0.5f; v = lp; }
        hpc = weakFund > 0 ? 1.0f - std::exp (-2 * 3.14159f * 180.0f / SR) : 0.0f;
    }
    float tick()
    {
        const float y = buf[pos], nxt = buf[(pos + 1) % len];
        const float avg = damp * 0.5f * (y + nxt);
        const float ap = c * avg + apx - c * apy; apx = avg; apy = ap;   // fractional-delay tuning
        buf[pos] = ap;
        pos = (pos + 1) % len;
        if (hpc > 0) { hp += (y - hp) * hpc; return (y - hp) * 2.0f; }
        return y;
    }
};

static void lowRange (bool weak)
{
    printf ("%s\n", weak ? "LOW NOTES, thin tone (weak fundamental):" : "LOW NOTES, normal tone:");
    for (int note = 28; note <= 52; note += 3)
    {
        pedal::PitchTracker tr; tr.prepare (SR);
        Pluck p; p.pluck (midiHz (note), 100 + note, weak ? 1.0f : 0.0f); p.damp = 0.999f;
        int frames = 0, right = 0, firstRight = -1, flips = 0, last = -1;
        for (int i = 0; i < SR * 3 / 2; ++i)
            if (tr.push (p.tick() * 0.3f) && tr.voiced)
            {
                ++frames; if (tr.note == note) { ++right; if (firstRight < 0) firstRight = i; }
                if (last >= 0 && tr.note != last) ++flips;
                last = tr.note;
            }
        printf ("  note %2d (%5.1f Hz): correct %3d%% of frames, first correct at %4.0f ms, note flips %d\n",
                note, midiHz (note), frames ? 100 * right / frames : 0, firstRight < 0 ? -1.0 : firstRight * 1000.0 / SR, flips);
    }
}

// sustained harmonic tone with optional vibrato / bend
static int countChanges (std::function<double (double)> pitchAt, double seconds)
{
    pedal::PitchTracker tr; tr.prepare (SR);
    double ph[8] {};
    int changes = 0, last = -1;
    for (int i = 0; i < (int) (seconds * SR); ++i)
    {
        const double t = (double) i / SR, f = midiHz (pitchAt (t));
        float x = 0;
        for (int h = 0; h < 8; ++h) { ph[h] += f * (h + 1) / SR; x += (float) (std::sin (2 * M_PI * ph[h]) / (h + 1)); }
        if (tr.push (x * 0.2f) && tr.voiced) { if (last >= 0 && tr.note != last) ++changes; last = tr.note; }
    }
    return changes;
}

// pitch of x[at .. at+20ms] searched between lo and hi (MIDI), 0.1 semitone steps; -1 if quiet or no clear period
static float pitchNear (const std::vector<float>& x, int at, float lo, float hi)
{
    const int W = SR / 50;
    double e = 0; for (int i = 0; i < W; ++i) e += x[(size_t) (at + i)] * x[(size_t) (at + i)];
    if (std::sqrt (e / W) < 0.003) return -1.0f;
    float best = -1, bestD = 1e9f;
    for (float m = lo; m <= hi; m += 0.1f)
    {
        const double T = SR / midiHz (m);
        const int t0 = (int) T; const double fr = T - t0;
        double d = 0;
        for (int i = 0; i < W; ++i)
        {
            const double y = x[(size_t) (at + i + t0)] * (1 - fr) + x[(size_t) (at + i + t0 + 1)] * fr;
            d += (x[(size_t) (at + i)] - y) * (x[(size_t) (at + i)] - y);
        }
        d /= 2 * e;
        if (d < bestD) { bestD = (float) d; best = m; }
    }
    return bestD < 0.3f ? best : -1.0f;
}

// voice-only output of the harmonizer around note onsets
struct OnsetResult { int silentMs, settleMs; };
static OnsetResult onsets (int onset)
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pHmOn] = 1; e->params[pedal::pHmKey] = 4; e->params[pedal::pHmMode] = 5;
    e->params[pedal::pHmV1] = 9; e->params[pedal::pHmV1Level] = 1; e->params[pedal::pHmV1Pan] = 0;
    e->params[pedal::pHmV2] = 0; e->params[pedal::pHmDry] = 0; e->params[pedal::pHmDetune] = 0;
    e->params[pedal::pHmOnset] = (float) onset; e->params[pedal::pHmGlide] = 40;
    e->prepare (SR, 64);
    // legato line: new pluck every 250 ms while the previous still rings (like alternate picking)
    const int notes[] { 52, 55, 57, 59, 62, 59, 57, 55, 52, 47, 45, 43 };
    std::vector<float> out, in;
    Pluck p;
    for (int k = 0; k < 12; ++k)
    {
        Pluck np; np.pluck (midiHz (notes[k]), 500 + k); np.damp = 0.998f; p = np;
        for (int i = 0; i < SR / 4; i += 64)
        {
            float L[64], R[64];
            for (int j = 0; j < 64; ++j) { L[j] = R[j] = p.tick() * 0.3f; in.push_back (L[j]); }
            e->process (L, R, 64, 120);
            for (int j = 0; j < 64; ++j) out.push_back (L[j]);
        }
    }
    // judge each 250 ms segment: pitch of the voice output frame by frame
    int wrongMs = 0, earlyLoud = 0, gapMs = 0, onTargetMs = 0;
    for (int k = 0; k < 12; ++k)
    {
        const int expect = notes[k] + pedal::harmonySemitones (notes[k], 4, 5, 9);
        pedal::PitchTracker tr; tr.prepare (SR);
        const int start = k * SR / 4;
        // energy in the first 25 ms vs the steady part
        double e0 = 0, e1 = 0;
        for (int i = 0; i < SR / 40; ++i) e0 += out[(size_t) (start + i)] * out[(size_t) (start + i)];
        for (int i = SR / 10; i < SR / 10 + SR / 40; ++i) e1 += out[(size_t) (start + i)] * out[(size_t) (start + i)];
        if (e0 > 0.3 * e1) ++earlyLoud;
        // gap: time within the first 100 ms that the voice is quiet (2 ms frames below a quarter of the steady level)
        const double steady = std::sqrt (e1 / (SR / 40));
        for (int f = 0; f < 50; ++f)
        {
            double fe = 0;
            for (int i = 0; i < SR / 500; ++i) { const float x = out[(size_t) (start + f * SR / 500 + i)]; fe += x * x; }
            if (std::sqrt (fe / (SR / 500)) < 0.25 * steady) gapMs += 2;
        }
        // when the voice settles on the harmony: first 5 ms step from which the pitch stays within 0.3 semitones
        int settle = -1;
        for (int t = 0; t + SR / 50 + 400 < SR / 4; t += SR / 200)
        {
            const float pm = pitchNear (out, start + t, (float) expect - 6.0f, (float) expect + 6.0f);
            const bool ok = pm > 0 && std::abs (pm - (float) expect) < 0.3f;
            if (ok && settle < 0) settle = t * 1000 / SR;
            if (! ok) settle = -1;
        }
        int wrong = 0, firstOn = -1;
        for (int i = start; i < start + SR / 4 && i < (int) out.size(); ++i)
            if (tr.push (out[(size_t) i]) && tr.voiced)
            {
                if (std::abs (tr.midiExact - expect) > 0.6f)
                {
                    ++wrong;
                    if (wrong <= 2 && onset == 1) printf ("    note %d: voice heard at %.2f (want %d) at %d ms\n", notes[k], tr.midiExact, expect, (i - start) * 1000 / SR);
                }
                else if (firstOn < 0) firstOn = (i - start) * 1000 / SR;
            }
        wrongMs += wrong * 8;
        onTargetMs += settle < 0 ? 250 : settle;
        (void) firstOn;
    }
    printf ("ONSETS %s (12 picked notes, voice only):\n"
            "  voice silent in the first 100 ms: avg %d ms   voice settled on the harmony after: avg %d ms   "
            "off the harmony (incl. glides): ~%d ms total\n",
            onset == 0 ? "Slide" : "Silent until found", gapMs / 12, onTargetMs / 12, wrongMs);
    (void) earlyLoud;
    return { gapMs / 12, onTargetMs / 12 };
}



// how fast a fresh note is recognised, across the guitar's range
static int detectionSpeed()   // returns the slowest time (ms) for notes from C4 up
{
    printf ("DETECTION (first correct reading after the pick):\n ");
    int worst = 0;
    for (int note = 40; note <= 76; note += 4)
    {
        pedal::PitchTracker tr; tr.prepare (SR);
        Pluck p; p.pluck (midiHz (note), 300 + note); p.damp = 0.998f;
        int first = -1;
        for (int i = 0; i < SR / 2 && first < 0; ++i)
            if (tr.push (p.tick() * 0.3f) && tr.haveNote && tr.note == note) first = i;
        printf (" %d:%dms", note, first < 0 ? -1 : first * 1000 / SR);
        if (note >= 60) worst = std::max (worst, first < 0 ? 9999 : first * 1000 / SR);
    }
    printf ("\n");
    return worst;
}

// one note after silence (Slide): the voice should start on the played note and end on the harmony
static bool afterPause()   // true: starts on the played note and ends on the harmony
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pHmOn] = 1; e->params[pedal::pHmKey] = 4; e->params[pedal::pHmMode] = 5;
    e->params[pedal::pHmV1] = 9; e->params[pedal::pHmV1Level] = 1; e->params[pedal::pHmV1Pan] = 0;
    e->params[pedal::pHmV2] = 0; e->params[pedal::pHmDry] = 0; e->params[pedal::pHmDetune] = 0;
    e->params[pedal::pHmOnset] = 0; e->params[pedal::pHmGlide] = 150;
    e->prepare (SR, 64);
    std::vector<float> out;
    for (int rep = 0; rep < 2; ++rep)   // second note after a pause of 0.5 s
    {
        Pluck p; p.pluck (midiHz (rep == 0 ? 52 : 59), 900 + rep); p.damp = 0.998f;
        for (int i = 0; i < SR / 2; i += 64)
        {
            float L[64], R[64];
            for (int j = 0; j < 64; ++j) L[j] = R[j] = p.tick() * 0.3f;
            e->process (L, R, 64, 120);
            out.insert (out.end(), L, L + 64);
        }
        for (int i = 0; i < SR / 2; i += 64) { float L[64] {}, R[64] {}; e->process (L, R, 64, 120); }
    }
    pedal::PitchTracker tr; tr.prepare (SR);
    const int start = SR / 2;   // the second note (B3 -> its harmony D4 in E minor)
    printf ("AFTER A PAUSE (Slide, glide 150 ms), voice pitch over time:");
    for (int t = 0; t <= SR * 3 / 10; t += SR / 50)
    {
        const float pm = pitchNear (out, start + t, 55.0f, 66.0f);
        printf (" %d:%s", t * 1000 / SR, pm < 0 ? "-" : std::to_string (pm).substr (0, 4).c_str());
    }
    const int want = 59 + pedal::harmonySemitones (59, 4, 5, 9);
    printf ("\n  (played 59, harmony %d)\n", want);
    const float first = pitchNear (out, start + SR / 50, 55.0f, 66.0f), last = pitchNear (out, start + SR * 3 / 10, 55.0f, 66.0f);
    return std::abs (first - 59.0f) < 0.6f && std::abs (last - (float) want) < 0.3f;
}

int main()
{
    lowRange (false);
    lowRange (true);
    printf ("STABILITY (note changes the tracker reports):\n");
    printf ("  steady E3 with vibrato +/-35 cents, 3 s: %d changes (ideal 0)\n", countChanges ([] (double t) { return 52 + 0.35 * std::sin (2 * M_PI * 5.5 * t); }, 3.0));
    printf ("  slow bend E3 -> F#3 over 0.6 s then hold: %d changes (ideal 2)\n", countChanges ([] (double t) { return 52 + 2.0 * std::min (1.0, t / 0.6); }, 2.0));
    printf ("  low B1 with wide vibrato +/-45 cents: %d changes (ideal 0)\n", countChanges ([] (double t) { return 35 + 0.45 * std::sin (2 * M_PI * 6 * t); }, 3.0));
    int fails = 0;
    auto check = [&fails] (bool ok, const char* what) { printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; };
    check (detectionSpeed() <= 25, "notes from C4 up are found within 25 ms");
    const auto wait = onsets (1), slide = onsets (0);
    const bool pause = afterPause();
    check (slide.silentMs <= 3, "Slide: no silent gap at the pick");
    check (slide.settleMs <= 100, "Slide: reaches the harmony within 100 ms on average");
    check (wait.silentMs >= 15, "Silent until found: stays quiet until the note is known");
    check (pause, "Slide after a pause: starts on the played note, ends on the harmony");
    printf (fails ? "%d harmonizer checks FAILED\n" : "all harmonizer checks passed\n", fails);
    return fails;
}
