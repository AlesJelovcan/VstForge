// Slicer, Step Filter and Arpeggiator: in time with the song (host beat position) and doing what they say.
#include "../Source/PedalEngine.h"
#include <cstdio>
#include <vector>
using namespace pedal;
const int SR = 48000;
static int failures = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-64s %9.3f\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++failures; }

// runs one module on a mono signal in 256-sample blocks; ppq0 < 0: no song position
template <class M>
static std::vector<float> run (std::vector<float> x, std::vector<float> p, double bpm, double ppq0)
{
    M m; m.prepare (SR);
    Context c; c.sr = SR; c.bpm = bpm; c.p = p.data();
    std::vector<float> L = x, R = x;
    for (size_t i = 0; i < x.size(); i += 256)
    {
        const int n = (int) std::min<size_t> (256, x.size() - i);
        c.ppq = ppq0 < 0 ? -1.0 : ppq0 + (double) i * bpm / 60.0 / SR;
        m.process (&L[i], &R[i], n, c);
    }
    return L;
}
static double rms (const std::vector<float>& y, double t0, double t1)
{
    double s = 0; size_t a = (size_t) (t0 * SR), b = std::min (y.size(), (size_t) (t1 * SR));
    for (size_t i = a; i < b; ++i) s += (double) y[i] * y[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
static double pitch (const std::vector<float>& y, double t0, double t1)   // from rising zero crossings
{
    size_t a = (size_t) (t0 * SR), b = (size_t) (t1 * SR);
    std::vector<double> cr;
    for (size_t i = a + 1; i < b; ++i)
        if (y[i - 1] < 0 && y[i] >= 0) cr.push_back ((double) i - 1 + y[i - 1] / (y[i - 1] - y[i]));
    if (cr.size() < 3) return 0;
    return (double) (cr.size() - 1) * SR / (cr.back() - cr.front());
}

int main()
{
    std::vector<float> P ((size_t) kNumParams);
    std::vector<float> sine ((size_t) SR * 3);
    for (size_t i = 0; i < sine.size(); ++i) sine[i] = 0.5f * std::sin (6.2831853f * 220.0f * (float) i / SR);

    // ---- slicer: pattern 8ths at 1/16, 120 bpm -> 125 ms steps: on, off, on, off...
    defaultParams (P.data());
    P[pSlPattern] = 0; P[pSlRate] = 3; P[pSlGate] = 1.0f; P[pSlSmooth] = 1.0f; P[pSlDepth] = 1.0f;
    {
        auto y = run<Slicer> (sine, P, 120.0, 0.0);
        const double on = rms (y, 0.02, 0.11), off = rms (y, 0.145, 0.235);
        check (on > 0.3 && off < 0.01, "slicer 8ths: step 1 open, step 2 closed (closed rms)", off);
        // started half a step later in the song: the grid follows the song, not the plugin's start
        auto z = run<Slicer> (sine, P, 120.0, 0.125);
        check (rms (z, 0.02, 0.05) > 0.3 && rms (z, 0.08, 0.11) < 0.01, "slicer locks to the song position (ppq)", rms (z, 0.08, 0.11));
        // swing pushes every second 16th later: with Length 0.5, step 2 (0.125 s) opens at 0.1875 s instead
        P[pSlPattern] = 1; P[pSlGate] = 0.5f; P[pSlSwing] = 0.5f;
        auto w = run<Slicer> (sine, P, 120.0, 0.0);
        P[pSlSwing] = 0.0f;
        auto w0 = run<Slicer> (sine, P, 120.0, 0.0);
        check (rms (w0, 0.135, 0.17) > 0.3 && rms (w, 0.135, 0.17) < 0.01, "slicer swing moves the 2nd 16th later", rms (w, 0.135, 0.17));
        P[pSlGate] = 1.0f;
        // ping-pong: step 1 left, step 2 right
        P[pSlPattern] = 1; P[pSlStereo] = 1.0f;
        Slicer m; m.prepare (SR);
        Context c; c.sr = SR; c.bpm = 120; c.p = P.data(); c.ppq = 0;
        std::vector<float> L (sine.begin(), sine.begin() + SR / 2), R = L;
        for (size_t i = 0; i < L.size(); i += 256) { c.ppq = (double) i * 2.0 / SR; m.process (&L[i], &R[i], (int) std::min<size_t> (256, L.size() - i), c); }
        check (rms (L, 0.02, 0.11) > 0.3 && rms (R, 0.02, 0.11) < 0.01 && rms (R, 0.145, 0.235) > 0.3, "slicer ping-pong: left, then right", rms (R, 0.02, 0.11));
    }

    // ---- arpeggiator: A3 (220 Hz), Major, Up, 1/4 at 120 bpm: A, C#, E, A (0.5 s each), wet only
    defaultParams (P.data());
    P[pArChord] = 0; P[pArPattern] = 0; P[pArRate] = 0; P[pArRange] = 0; P[pArGate] = 1.0f; P[pArDry] = 0; P[pArLevel] = 1;
    {
        auto y = run<Arpeggiator> (sine, P, 120.0, 0.0);
        const double want[4] { 220.0, 277.18, 329.63, 440.0 };
        double worst = 0;
        for (int k = 0; k < 4; ++k)
            worst = std::max (worst, std::abs (1200.0 * std::log2 (pitch (y, k * 0.5 + 0.1, k * 0.5 + 0.45) / want[k])));
        check (worst < 15.0, "arp Major Up: A C# E A, one per beat (worst error, cents)", worst);
        P[pArPattern] = 1;   // down: A(oct) E C# A
        auto d = run<Arpeggiator> (sine, P, 120.0, 0.0);
        check (std::abs (1200.0 * std::log2 (pitch (d, 0.1, 0.45) / 440.0)) < 15.0, "arp Down starts on the top note", pitch (d, 0.1, 0.45));
        // In key (A minor): triad over A = A C E
        P[pArPattern] = 0; P[pArChord] = 8; P[pArKey] = 9; P[pArScale] = 5;
        auto k = run<Arpeggiator> (sine, P, 120.0, 0.0);
        const double c4 = pitch (k, 2.6, 2.95);   // the 2nd note of the second round, once the note is known
        check (std::abs (1200.0 * std::log2 (c4 / 261.63)) < 15.0, "arp In key, A minor: the 3rd over A is C", c4);
    }

    // ---- step filter: pattern Up -> darker at the start of the bar than at its end
    defaultParams (P.data());
    P[pSfPattern] = 0; P[pSfRate] = 3; P[pSfGlide] = 0; P[pSfMix] = 1; P[pSfReso] = 0.2f; P[pSfDrive] = 0;
    {
        std::vector<float> noise ((size_t) SR * 2);
        uint32_t r = 7;
        for (auto& v : noise) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; v = (float) (int32_t) r * 2e-10f; }
        auto y = run<StepFilter> (noise, P, 120.0, 0.0);
        const double early = rms (y, 0.02, 0.12), late = rms (y, 1.89, 1.99);
        check (late > early * 2.0, "step filter Up opens over the bar (late/early level)", late / early);
    }
    std::printf (failures ? "\n%d FAILED\n" : "\nrhythm pedals ok\n", failures);
    return failures ? 1 : 0;
}
