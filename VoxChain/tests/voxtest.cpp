// VoxChain engine tests: plain g++, no JUCE. Run with tests/run.sh.
#include "VoxEngine.h"
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* what, double value)
{
    std::printf ("%s %-48s %.3f\n", ok ? "  ok " : "FAIL ", what, value);
    if (! ok) ++failures;
}

constexpr double kSr = 48000;

// everything that colours the sound switched off: what's left should be the input
static vox::Params plain()
{
    vox::Params p;
    p.monoInput = false; p.tuneOn = false; p.hpf = 20; p.compOn = false; p.eqOn = false; p.deessOn = false; p.harmOn = false; p.delayOn = false; p.reverbOn = false;
    return p;
}

struct Signal { std::vector<float> l, r; };
static Signal sine (float hz, float amp, double seconds)
{
    Signal s; const int n = (int) (seconds * kSr);
    s.l.resize ((size_t) n); s.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) s.l[(size_t) i] = s.r[(size_t) i] = amp * (float) std::sin (vox::kTwoPiD * hz * i / kSr);
    return s;
}
static void run (vox::Engine& e, Signal& s, const vox::Params& p, int block = 256)
{
    for (size_t i = 0; i < s.l.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, s.l.size() - i);
        e.process (s.l.data() + i, s.r.data() + i, n, p);
    }
}
static double rmsDb (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0; for (size_t i = from; i < to; ++i) sum += (double) x[i] * x[i];
    return 10.0 * std::log10 (std::max (1e-20, sum / (double) (to - from)));
}
// level of the k-th harmonic of hz relative to the fundamental (dB)
static double harmonicDb (const std::vector<float>& x, float hz, int k)
{
    auto amp = [&] (double f)
    {
        double re = 0, im = 0; const size_t a = x.size() / 2;
        for (size_t i = a; i < x.size(); ++i) { re += x[i] * std::cos (vox::kTwoPiD * f * i / kSr); im += x[i] * std::sin (vox::kTwoPiD * f * i / kSr); }
        return std::sqrt (re * re + im * im);
    };
    return 20.0 * std::log10 (std::max (1e-12, amp (hz * k) / amp (hz)));
}
static bool finite (const Signal& s)
{
    for (size_t i = 0; i < s.l.size(); ++i) if (! std::isfinite (s.l[i]) || ! std::isfinite (s.r[i])) return false;
    return true;
}
static double levelChange (const vox::Params& p, float hz, float amp)
{
    vox::Engine e; e.prepare (kSr);
    auto s = sine (hz, amp, 1.0); const auto in = s.l;
    run (e, s, p);
    const size_t a = s.l.size() / 2, b = s.l.size();
    return rmsDb (s.l, a, b) - rmsDb (in, a, b);
}

int main()
{
    std::printf ("VoxChain engine\n");

    check (std::abs (levelChange (plain(), 1000, 0.3f)) < 0.05, "all off: level unchanged (dB)", levelChange (plain(), 1000, 0.3f));
    {
        auto p = plain(); p.hpf = 200;
        const double lo = levelChange (p, 50, 0.3f), hi = levelChange (p, 2000, 0.3f);
        check (lo < -20, "low cut 200 Hz removes 50 Hz (dB)", lo);
        check (std::abs (hi) < 0.1, "low cut 200 Hz keeps 2 kHz (dB)", hi);
    }
    {
        // 4:1 above -18 dB: a -6 dB peak sine comes out near -15 dB peak (+ makeup 0)
        auto p = plain(); p.compOn = true; p.compThresh = -18; p.compRatio = 4; p.compMakeup = 0;
        p.compAttack = 5; p.compRelease = 120;
        const double d = levelChange (p, 1000, 0.5f);
        check (std::abs (d + 9.0) < 1.5, "compressor 4:1 static curve (dB change, want -9)", d);
        p.compMakeup = 6;
        const double d2 = levelChange (p, 1000, 0.5f) - d;
        check (std::abs (d2 - 6.0) < 0.1, "makeup gain adds 6 dB", d2);
    }
    for (int style = 0; style < 3; ++style)
    {
        auto p = plain(); p.compOn = true; p.compStyle = style; p.compThresh = -18; p.compRatio = 4; p.compMakeup = 0;
        const double d = levelChange (p, 1000, 0.5f), below = levelChange (p, 1000, 0.03f);
        char what[80];
        std::snprintf (what, sizeof what, "comp style %d: -6 dB sine compressed (want ~-9)", style);
        check (d < -6.5 && d > -10.5, what, d);
        std::snprintf (what, sizeof what, "comp style %d: -30 dB sine untouched", style);
        check (std::abs (below) < 0.3, what, below);
        p.compMix = 0;
        std::snprintf (what, sizeof what, "comp style %d: Mix 0 = dry", style);
        check (std::abs (levelChange (p, 1000, 0.5f)) < 0.01, what, levelChange (p, 1000, 0.5f));
    }
    {
        auto p = plain(); p.compOn = true; p.compRatio = 1; p.compMakeup = 0; p.compLevel = 0.6f;
        const float a = (float) std::sqrt (2.0) * 0.1f;   // -20 dB RMS sine: auto makeup keeps it level
        const double ref = levelChange (p, 500, a), loud = levelChange (p, 500, a * 4.0f), soft = levelChange (p, 500, a * 0.25f);
        check (std::abs (ref) < 1.0, "leveler: -20 dB RMS keeps its level", ref);
        check (loud < ref - 3.0 && soft > ref + 1.0, "leveler: loud down, soft up", loud - soft);
    }
    for (int style = 0; style < 2; ++style)
    {
        auto p = plain(); p.satStyle = style; p.satDrive = 0.7f;
        const double quiet = levelChange (p, 400, 0.01f), loud = levelChange (p, 400, 0.5f);
        char what[80];
        std::snprintf (what, sizeof what, "warmth %s: quiet level kept (dB)", style ? "tube" : "tape");
        check (std::abs (quiet) < 0.3, what, quiet);
        std::snprintf (what, sizeof what, "warmth %s: loud gets rounded, not dropped (dB)", style ? "tube" : "tape");
        check (loud < -0.5 && loud > -8, what, loud);
        vox::Engine e; e.prepare (kSr);
        auto s = sine (400, 0.5f, 1.0); run (e, s, p);
        const double h2 = harmonicDb (s.l, 400, 2), h3 = harmonicDb (s.l, 400, 3);
        std::snprintf (what, sizeof what, "warmth %s: %s harmonics (h2 - h3 dB)", style ? "tube" : "tape", style ? "even" : "odd");
        check (style ? h2 > -40 && h2 > h3 - 10 : h2 < -60 && h3 > -40, what, h2 - h3);
    }
    {
        auto p = plain(); p.eqOn = true;
        check (std::abs (levelChange (p, 1000, 0.3f)) < 0.01, "EQ on, all flat: unchanged (dB)", levelChange (p, 1000, 0.3f));
        p.eqMud = -6; p.eqMudFreq = 300;
        const double m = levelChange (p, 300, 0.3f), m2 = levelChange (p, 3000, 0.3f);
        check (std::abs (m + 6) < 0.2, "Mud -6 dB at 300 Hz", m);
        check (std::abs (m2) < 0.3, "Mud leaves 3 kHz alone", m2);
        p.eqMud = 0; p.eqPresence = 4; p.eqPresFreq = 3000;
        const double pr = levelChange (p, 3000, 0.3f);
        check (std::abs (pr - 4) < 0.2, "Presence +4 dB at 3 kHz", pr);
        p.eqPresence = 0; p.eqAir = 6;
        const double a1 = levelChange (p, 16000, 0.3f), a2 = levelChange (p, 500, 0.3f);
        check (a1 > 5 && a1 < 6.5, "Air +6 dB shelf lifts 16 kHz", a1);
        check (std::abs (a2) < 0.2, "Air leaves 500 Hz alone", a2);
    }
    {
        auto p = plain(); p.deessOn = true; p.deessThresh = -30; p.deessFreq = 6500; p.deessRange = 10;
        const double quiet = levelChange (p, 7000, 0.01f);   // -43 dB peak: under the threshold
        const double loud = levelChange (p, 8000, 0.3f);     // loud "s"
        const double voice = levelChange (p, 400, 0.5f);     // loud low note: not an "s"
        check (std::abs (quiet) < 0.1, "de-esser: quiet highs untouched (dB)", quiet);
        check (loud < -6 && loud > -10.5, "de-esser: loud 8 kHz turned down (dB)", loud);
        check (std::abs (voice) < 0.1, "de-esser: loud 400 Hz untouched (dB)", voice);
        p.deessRange = 3;
        const double capped = levelChange (p, 8000, 0.3f);
        check (capped > -3.6, "de-esser: Range caps the reduction (dB)", capped);   // split phase: ~0.4 dB over
    }
    {
        // tune: a voice-like tone 40 cents sharp of A3 comes out on A3; an in-tune note keeps its level
        auto voice = [] (double hz, int n)
        {
            Signal s; s.l.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                double v = 0; for (int h = 1; h <= 5; ++h) v += std::sin (vox::kTwoPiD * hz * h * i / kSr) / h;
                s.l[(size_t) i] = 0.25f * (float) v;
            }
            s.r = s.l; return s;
        };
        auto peakHz = [] (const std::vector<float>& x, double lo, double hi)
        {
            double best = 0, bestHz = 0;
            for (double f = lo; f <= hi; f += 0.5)
            {
                double re = 0, im = 0;
                for (size_t i = 48000; i < x.size(); ++i) { re += x[i] * std::cos (vox::kTwoPiD * f * i / kSr); im += x[i] * std::sin (vox::kTwoPiD * f * i / kSr); }
                if (re * re + im * im > best) { best = re * re + im * im; bestHz = f; }
            }
            return bestHz;
        };
        auto p = plain(); p.tuneOn = true; p.tuneSpeed = 0; p.tuneAmount = 1; p.harmKey = 0; p.harmScale = 0;
        {
            vox::Engine e; e.prepare (kSr);
            auto s = voice (220.0 * std::pow (2.0, 0.4 / 12.0), 96000);
            run (e, s, p);
            const double hz = peakHz (s.l, 210, 235);
            check (finite (s) && std::abs (hz - 220.0) < 1.5, "tune: 40 cents sharp A3 corrected to 220 Hz", hz);
        }
        {
            vox::Engine e; e.prepare (kSr);
            auto s = voice (220.0 * std::pow (2.0, -0.3 / 12.0), 96000);
            p.tuneAmount = 0.5f;
            run (e, s, p);
            const double hz = peakHz (s.l, 210, 235), want = 220.0 * std::pow (2.0, -0.15 / 12.0);
            check (std::abs (hz - want) < 1.5, "tune: Amount 50% corrects half way (Hz)", hz);
        }
        {
            p.tuneAmount = 1;
            vox::Engine e; e.prepare (kSr);
            auto s = voice (220.0, 96000); const auto in = s.l;
            run (e, s, p);
            const double d = rmsDb (s.l, 48000, 96000) - rmsDb (in, 48000, 96000);
            check (std::abs (d) < 1.0, "tune: an in-tune note keeps its level (dB)", d);
        }
    }
    {
        // tune: a note sung with vibrato around A3 makes the correction swing from down to up and back many
        // times; the output must stay smooth (no clicks). Clicks show up as spikes in the third difference.
        auto clickDb = [] (const std::vector<float>& x)
        {
            double peak = 0, sum = 0;
            for (size_t i = 24000; i < x.size(); ++i)
            {
                const double d3 = x[i] - 3.0 * x[i - 1] + 3.0 * x[i - 2] - x[i - 3];
                peak = std::max (peak, std::abs (d3)); sum += (double) x[i] * x[i];
            }
            return 20.0 * std::log10 (peak / std::sqrt (sum / (double) (x.size() - 24000)));
        };
        Signal s; const int n = 144000; s.l.resize ((size_t) n);
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const double hz = 220.0 * std::pow (2.0, 0.35 / 12.0 * std::sin (vox::kTwoPiD * 5.0 * i / kSr));
            ph += vox::kTwoPiD * hz / kSr;
            double v = 0; for (int h = 1; h <= 5; ++h) v += std::sin (ph * h) / h;
            s.l[(size_t) i] = 0.25f * (float) v;
        }
        s.r = s.l; const double before = clickDb (s.l);
        for (float speed : { 0.0f, 20.0f })
        {
            auto t = s;
            auto p = plain(); p.tuneOn = true; p.tuneSpeed = speed; p.harmKey = 0; p.harmScale = 0;
            vox::Engine e; e.prepare (kSr);
            run (e, t, p);
            const double d = clickDb (t.l) - before;
            check (d < 6.0, speed < 1 ? "tune: no clicks on vibrato, hard (dB over input)" : "tune: no clicks on vibrato, Speed 20 (dB over input)", d);
        }
    }
    {
        // formants: a buzz at 150 Hz through a vowel-like resonance at 900 Hz, shifted up a fifth. The plain
        // shifter drags the resonance up with the pitch (chipmunk); the PSOLA one keeps it where it was.
        const int n = 96000;
        std::vector<float> in ((size_t) n);
        { double y1 = 0, y2 = 0; const double w0 = vox::kTwoPiD * 900.0 / kSr, rr = 0.97;
          for (int i = 0; i < n; ++i)
          {
              const double x = (i % 320 == 0) ? 1.0 : 0.0;   // 150 Hz pulses
              const double y = x + 2.0 * rr * std::cos (w0) * y1 - rr * rr * y2;
              y2 = y1; y1 = y; in[(size_t) i] = 0.05f * (float) y;
          } }
        auto spectrum = [&] (const std::vector<float>& x, double f)
        {
            double re = 0, im = 0;
            for (size_t i = 48000; i < x.size(); ++i) { re += x[i] * std::cos (vox::kTwoPiD * f * i / kSr); im += x[i] * std::sin (vox::kTwoPiD * f * i / kSr); }
            return re * re + im * im;
        };
        auto centroid = [&] (const std::vector<float>& x, double f0)   // over the harmonics of f0
        {
            double s = 0, sw = 0;
            for (double f = f0; f < 3000; f += f0) { const double e = spectrum (x, f); s += e; sw += e * f; }
            return sw / s;
        };
        const double ratio = 1.5, cIn = centroid (in, 150);
        pedal::Shifter plainSh; plainSh.prepare (kSr);
        pedal::PsolaShifter ps; ps.prepare (kSr);
        std::vector<float> a ((size_t) n), b ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            plainSh.push (in[(size_t) i]); ps.push (in[(size_t) i]);
            a[(size_t) i] = plainSh.read ((float) ratio, 640.0f);
            b[(size_t) i] = ps.read ((float) ratio, 320.0f);
        }
        const double cA = centroid (a, 225) / cIn, cB = centroid (b, 225) / cIn;
        check (cA > 1.3, "formants: the plain shifter moves the vowel (x)", cA);
        check (std::abs (cB - 1.0) < 0.12, "formants: PSOLA keeps the vowel where it was (x)", cB);
        check (spectrum (b, 225) > 30.0 * spectrum (b, 150), "formants: PSOLA pitch is a fifth up (225 Hz)", 10.0 * std::log10 (spectrum (b, 225) / spectrum (b, 150)));
        check (std::abs (rmsDb (b, 48000, (size_t) n) - rmsDb (in, 48000, (size_t) n)) < 2.0, "formants: PSOLA keeps the level (dB)", rmsDb (b, 48000, (size_t) n) - rmsDb (in, 48000, (size_t) n));
    }
    {
        // Follow: a voice sung at A3 follows the other track. Chords C-E-G: the nearest chord note is G3.
        // Melody: a guide singing D4, the voice sung at 320 Hz is pulled to D4 (293.7 Hz).
        auto tone = [] (double hz, int n, float amp)
        {
            std::vector<float> x ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                double v = 0; for (int h = 1; h <= 5; ++h) v += std::sin (vox::kTwoPiD * hz * h * i / kSr) / h;
                x[(size_t) i] = amp * (float) v;
            }
            return x;
        };
        auto peakHz = [] (const std::vector<float>& x, double lo, double hi)
        {
            double best = 0, bestHz = 0;
            for (double f = lo; f <= hi; f += 0.5)
            {
                double re = 0, im = 0;
                for (size_t i = x.size() / 2; i < x.size(); ++i) { re += x[i] * std::cos (vox::kTwoPiD * f * i / kSr); im += x[i] * std::sin (vox::kTwoPiD * f * i / kSr); }
                if (re * re + im * im > best) { best = re * re + im * im; bestHz = f; }
            }
            return bestHz;
        };
        const int n = 96000;
        auto followRun = [&] (double sungHz, const std::vector<float>& side, int mode, int& maskOut)
        {
            auto p = plain(); p.tuneOn = true; p.tuneSpeed = 0; p.tuneFollow = mode; p.harmKey = 0; p.harmScale = 0;
            vox::Engine e; e.prepare (kSr);
            Signal s; s.l = tone (sungHz, n, 0.25f); s.r = s.l;
            for (int i = 0; i < n; i += 256)
            {
                const int m = std::min (256, n - i);
                e.process (s.l.data() + i, s.r.data() + i, m, p, side.data() + i, nullptr);
            }
            maskOut = e.meters.followMask.load();
            return s.l;
        };
        std::vector<float> chord ((size_t) n, 0.0f);
        for (double hz : { 130.81, 164.81, 196.0 })
        {
            const auto t = tone (hz, n, 0.1f);
            for (int i = 0; i < n; ++i) chord[(size_t) i] += t[(size_t) i];
        }
        int mask = 0;
        auto out = followRun (220.0, chord, 2, mask);
        check (mask == ((1 << 0) | (1 << 4) | (1 << 7)), "follow chords: hears C, E and G (note set)", mask);
        const double hzC = peakHz (out, 185, 235);
        check (std::abs (hzC - 196.0) < 1.5, "follow chords: A3 tuned to G3 (196 Hz)", hzC);
        out = followRun (320.0, tone (293.66, n, 0.2f), 1, mask);
        check (mask == (1 << 2), "follow melody: hears D (note set)", mask);
        const double hzM = peakHz (out, 280, 330);
        check (std::abs (hzM - 293.66) < 1.5, "follow melody: 320 Hz tuned to D4 (293.7 Hz)", hzM);
        out = followRun (229.0, std::vector<float> ((size_t) n, 0.0f), 2, mask);   // nothing played: key and scale
        check (std::abs (peakHz (out, 210, 240) - 220.0) < 1.5, "follow: silent track falls back to the key (220 Hz)", peakHz (out, 210, 240));
    }
    {
        // delay beside reverb = delay alone + what the reverb alone adds
        auto base = plain(); base.delayOn = true; base.reverbOn = true; base.delayMix = 0.4f; base.reverbMix = 0.4f;
        auto render = [&] (vox::Params p)
        {
            vox::Engine e; e.prepare (kSr);
            Signal s; s.l.assign (48000, 0.0f); for (int i = 0; i < 2400; ++i) s.l[(size_t) i] = 0.3f * (float) std::sin (0.05 * i);
            s.r = s.l; run (e, s, p); return s;
        };
        auto par = base; par.delayIntoReverb = false;
        auto dOnly = base; dOnly.reverbOn = false;
        auto rOnly = base; rOnly.delayOn = false;
        const auto a = render (par), d = render (dOnly), r = render (rOnly), x = render (plain());
        double err = 0, ref = 0;
        for (size_t i = 0; i < a.l.size(); ++i)
        {
            const double want = d.l[i] + r.l[i] - x.l[i];
            err += (a.l[i] - want) * (a.l[i] - want); ref += want * want;
        }
        check (10.0 * std::log10 (err / ref + 1e-30) < -60.0, "delay beside reverb: = delay + reverb parts (err dB)", 10.0 * std::log10 (err / ref + 1e-30));
        const auto s = render (base);
        double diff = 0; for (size_t i = 0; i < a.l.size(); ++i) diff += std::abs (a.l[i] - s.l[i]);
        check (diff > 1.0, "delay beside reverb: differs from delay into reverb", diff);
    }
    {
        // order switches: with EQ / de-ess first, the sound changes, and stays finite
        auto p = plain(); p.compOn = true; p.compThresh = -30; p.eqOn = true; p.eqPresence = 8; p.deessOn = true; p.deessThresh = -40;
        auto q = p; q.eqFirst = true; q.deessFirst = true;
        const double a = levelChange (p, 3000, 0.3f), b = levelChange (q, 3000, 0.3f);
        check (std::isfinite (b) && std::abs (a - b) > 0.5, "order: EQ and de-ess before comp sound different (dB)", a - b);
    }
    {
        // harmony: an A sung in C major with Voice 1 = +3rd should add a C (a diatonic third, not a C#)
        auto p = plain(); p.harmOn = true; p.harmKey = 0; p.harmScale = 0; p.harmV1 = 9; p.harmV2 = 0;
        vox::Engine e; e.prepare (kSr);
        Signal s; const int n = 96000; s.l.resize (n);
        for (int i = 0; i < n; ++i)   // a voice-like tone: fundamental + a few harmonics
        {
            double v = 0; for (int h = 1; h <= 5; ++h) v += std::sin (vox::kTwoPiD * 220.0 * h * i / kSr) / h;
            s.l[(size_t) i] = 0.25f * (float) v;
        }
        s.r = s.l;
        run (e, s, p);
        auto bandDb = [&] (double f)
        {
            double re = 0, im = 0;
            for (size_t i = 48000; i < s.l.size(); ++i) { re += s.l[i] * std::cos (vox::kTwoPiD * f * i / kSr); im += s.l[i] * std::sin (vox::kTwoPiD * f * i / kSr); }
            return 20.0 * std::log10 (1e-12 + std::sqrt (re * re + im * im));
        };
        const double lead = bandDb (220.0), cNat = bandDb (261.63), cSharp = bandDb (277.18);
        check (finite (s) && cNat > lead - 20, "harmony: C added above an A in C major (dB vs lead)", cNat - lead);
        check (cNat > cSharp + 10, "harmony: stays in key (C louder than C#, dB)", cNat - cSharp);
        double l = 0, r = 0;   // one voice only: as loud on the right as on the left
        for (size_t i = 48000; i < s.l.size(); ++i) { l += (double) s.l[i] * s.l[i]; r += (double) s.r[i] * s.r[i]; }
        check (std::abs (10.0 * std::log10 (l / r)) < 0.5, "harmony: a single voice sits in the middle (L/R dB)", 10.0 * std::log10 (l / r));
    }
    {
        // mono voice: a mic on the left only comes out on both sides at its own level; centred stays as is
        auto p = plain(); p.monoInput = true;
        vox::Engine e; e.prepare (kSr);
        auto s = sine (440, 0.3f, 1.0); std::fill (s.r.begin(), s.r.end(), 0.0f); const auto in = s.l;
        run (e, s, p);
        const double l = rmsDb (s.l, 24000, 48000) - rmsDb (in, 24000, 48000), r = rmsDb (s.r, 24000, 48000) - rmsDb (in, 24000, 48000);
        check (std::abs (l) < 0.3 && std::abs (r) < 0.3, "mono voice: left-only mic reaches both sides (dB)", r);
        check (std::abs (levelChange (p, 440, 0.3f)) < 0.05, "mono voice: centred input unchanged (dB)", levelChange (p, 440, 0.3f));
    }
    {
        // doubler on band-limited noise: level kept, and the two sides become different (wider)
        auto p = plain(); p.dblAmount = 1; p.dblWidth = 1;
        vox::Engine e; e.prepare (kSr);
        Signal s; s.l.resize (96000); uint32_t r = 7;
        float lp = 0;
        for (auto& v : s.l) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; lp += ((float) (int32_t) r / 2147483648.0f * 0.3f - lp) * 0.2f; v = lp; }
        s.r = s.l; const auto in = s.l;
        run (e, s, p);
        const double d = rmsDb (s.l, 48000, 96000) - rmsDb (in, 48000, 96000);
        check (std::abs (d) < 1.5, "doubler: level kept (dB)", d);
        double lr = 0, ll = 0, rr = 0;
        for (size_t i = 48000; i < 96000; ++i) { lr += s.l[i] * s.r[i]; ll += s.l[i] * s.l[i]; rr += s.r[i] * s.r[i]; }
        const double corr = lr / std::sqrt (ll * rr);
        check (corr < 0.9 && corr > 0.2, "doubler: wider but still centred (L/R correlation)", corr);
    }
    {
        auto p = plain(); p.delayOn = true; p.delayMs = 100; p.delayFeedback = 0; p.delayMix = 0.5f;
        vox::Engine e; e.prepare (kSr);
        Signal s; s.l.assign (9600, 0.0f); s.r = s.l; s.l[0] = s.r[0] = 1.0f;
        run (e, s, p);
        const float echo = s.l[4800];
        check (std::abs (echo - 0.5f * (1.0f - std::exp (-vox::kTwoPi * 5000.0f / 48000.0f))) < 0.05f,
               "delay: one echo after 100 ms", echo);
    }
    for (int type = 0; type < 4; ++type)
    {
        auto p = plain(); p.reverbOn = true; p.reverbType = type;
        vox::Engine e; e.prepare (kSr);
        auto s = sine (440, 0.3f, 0.5); s.l.resize (s.l.size() + 48000, 0.0f); s.r.resize (s.l.size(), 0.0f);
        run (e, s, p);
        const double tail = rmsDb (s.l, 24000 + 4800, 24000 + 9600);
        char what[64]; std::snprintf (what, sizeof what, "reverb type %d leaves a tail (dB)", type);
        check (finite (s) && tail > -50 && tail < -6, what, tail);
    }
    {
        vox::Params p;   // defaults: everything on
        vox::Engine e; e.prepare (kSr);
        auto s = sine (220, 0.9f, 2.0);
        run (e, s, p, 61);
        check (finite (s), "defaults, odd block size: output finite", 1);
        check (e.meters.in.load() > 0.8f && e.meters.compGr.load() > 1.0f, "meters see input and gain reduction", e.meters.compGr.load());
    }

    std::printf (failures ? "%d FAILED\n" : "voxtest ok\n", failures);
    return failures ? 1 : 0;
}
