// Bass pedal: a guitar line comes out an octave (or two) down, at a matched level; chords follow the lowest note.
#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
#include <vector>
const int SR = 48000;
static float midiHz (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12.0)); }
struct Pluck
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.997f; uint32_t rng = 1;
    float hp = 0, hpc = 0;
    void pluck (double hz, uint32_t seed, float weakFund = 0.0f)
    {
        const double total = SR / hz + 0.5;              // the average of this and the newer sample takes half a sample off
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



static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %-52s %.2f\n", ok ? "  ok " : "FAIL ", what, v); if (! ok) ++fails; }

// render guitar (one pluck per note, or several strings at once) through the Bass pedal only
static std::vector<float> render (const std::vector<int>& notes, int octave, int playing, std::vector<float>* inOut = nullptr)
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pBsOn] = 1; e->params[pedal::pBsOctave] = (float) octave; e->params[pedal::pBsPlaying] = (float) playing;
    e->prepare (SR, 256);
    std::vector<Pluck> strings (notes.size());
    for (size_t k = 0; k < notes.size(); ++k) { strings[k].pluck (midiHz (notes[k]), 31 + (uint32_t) k); strings[k].damp = 0.9997f; }
    std::vector<float> out;
    for (int i = 0; i < SR * 2; i += 256)
    {
        float L[256], R[256];
        for (int j = 0; j < 256; ++j)
        {
            float x = 0; for (auto& s : strings) x += s.tick();
            L[j] = R[j] = x * 0.3f / std::sqrt ((float) notes.size());
            if (inOut) inOut->push_back (L[j]);
        }
        e->process (L, R, 256, 120);
        for (int j = 0; j < 256; ++j) out.push_back (0.5f * (L[j] + R[j]));
    }
    return out;
}
static double band (const std::vector<float>& x, double hz)   // energy at hz over the second half
{
    double re = 0, im = 0;
    for (size_t i = x.size() / 4; i < x.size(); ++i) { re += x[i] * std::cos (2 * M_PI * hz * i / SR); im += x[i] * std::sin (2 * M_PI * hz * i / SR); }
    return re * re + im * im;
}
static double peakHz (const std::vector<float>& x, double lo, double hi)
{
    double best = 0, at = 0;
    for (double f = lo; f <= hi; f += 0.25) { const double e = band (x, f); if (e > best) { best = e; at = f; } }
    return at;
}
static double rmsDb (const std::vector<float>& x)
{
    double s = 0; for (size_t i = x.size() / 4; i < x.size(); ++i) s += (double) x[i] * x[i];
    return 10 * std::log10 (s / (double) (x.size() - x.size() / 4) + 1e-30);
}

// two parts in a row (a chord or note change after 1 s); knob = Bass knob value
static std::vector<float> render2 (const std::vector<int>& a, const std::vector<int>& b, int playing, float bassKnob = 0.8f, float subKnob = 0.3f)
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pBsOn] = 1; e->params[pedal::pBsPlaying] = (float) playing; e->params[pedal::pBsBass] = bassKnob; e->params[pedal::pBsSub] = subKnob;
    e->prepare (SR, 256);
    std::vector<Pluck> strings;
    auto strum = [&] (const std::vector<int>& notes)
    {
        strings.assign (notes.size(), {});
        for (size_t k = 0; k < notes.size(); ++k) { strings[k].pluck (midiHz (notes[k]), 77 + (uint32_t) k); strings[k].damp = 0.9997f; }
    };
    strum (a);
    std::vector<float> out;
    for (int i = 0; i < SR * 2; i += 256)
    {
        if (i == SR - SR % 256) strum (b);
        float L[256], R[256];
        for (int j = 0; j < 256; ++j)
        {
            float x = 0; for (auto& s : strings) x += s.tick();
            L[j] = R[j] = x * 0.3f / std::sqrt ((float) strings.size());
        }
        e->process (L, R, 256, 120);
        for (int j = 0; j < 256; ++j) out.push_back (0.5f * (L[j] + R[j]));
    }
    return out;
}
// the first time after 'from' (s) that 'hz' is the strongest of the candidates, over 50 ms windows
static double switchTime (const std::vector<float>& x, double from, double hz, std::vector<double> others)
{
    const int W = SR / 20;
    for (int s0 = (int) (from * SR); s0 + W < (int) x.size(); s0 += SR / 200)
    {
        auto e = [&] (double f) { double re = 0, im = 0; for (int i = 0; i < W; ++i) { re += x[s0 + i] * std::cos (2 * M_PI * f * i / SR); im += x[s0 + i] * std::sin (2 * M_PI * f * i / SR); } return re * re + im * im; };
        const double mine = e (hz); bool best = true;
        for (double o : others) best &= mine > e (o);
        if (best) return (s0 + W / 2) / (double) SR - from;
    }
    return 9;
}

int main()
{
    for (int note : { 40, 45, 50, 57 })   // E2, A2, D3, A3
    {
        const double f = midiHz (note);
        std::vector<float> in;
        const auto out = render ({ note }, 0, 0, &in);
        const double hz = peakHz (out, f * 0.4, f * 1.1);
        char what[96]; std::snprintf (what, sizeof what, "-1 Oct: %.1f Hz played comes out at (want %.1f)", f, f / 2);
        check (std::abs (hz - f / 2) < f * 0.01, what, hz);
        std::snprintf (what, sizeof what, "-1 Oct: level vs the guitar, note %d (dB)", note);
        const double d = rmsDb (out) - rmsDb (in);
        check (std::abs (d) < 3.0, what, d);
        bool finite = true; for (float v : out) finite &= std::isfinite (v);
        check (finite, "output finite", 1);
    }
    {
        const double f = midiHz (45);
        const auto out = render ({ 45 }, 1, 0);
        check (std::abs (peakHz (out, f * 0.2, f * 0.6) - f / 4) < 1.0, "-2 Oct: A2 comes out two octaves down (Hz)", peakHz (out, f * 0.2, f * 0.6));
    }
    {
        // an open E major chord: the bass should sit on E1 (41.2 Hz), not on the upper strings
        std::vector<float> in;
        const auto out = render ({ 40, 47, 52, 56, 59, 64 }, 0, 1, &in);
        const double hz = peakHz (out, 30, 140);
        check (std::abs (hz - 41.2) < 1.5, "chords: E major strum -> bass on E1 (Hz)", hz);
        check (std::abs (rmsDb (out) - rmsDb (in)) < 3.0, "chords: level vs the guitar (dB)", rmsDb (out) - rmsDb (in));
    }
    {
        // more shapes: the bass follows the lowest string, an octave down
        struct { const char* name; std::vector<int> notes; int root; } shapes[] {
            { "open A",       { 45, 52, 57, 61, 64 },     45 },
            { "open G",       { 43, 47, 50, 55, 59, 67 }, 43 },
            { "open D",       { 50, 57, 62, 66 },         50 },
            { "A5 power",     { 45, 52, 57 },             45 },
            { "E5 power low", { 40, 47, 52 },             40 },
        };
        for (auto& sh : shapes)
        {
            std::vector<float> in;
            const auto out = render (sh.notes, 0, 1, &in);
            const double want = midiHz (sh.root) / 2;
            const double hz = peakHz (out, 30, 140);
            char what[96]; std::snprintf (what, sizeof what, "chords: %s -> bass on %.1f Hz", sh.name, want);
            check (std::abs (hz - want) < want * 0.02, what, hz);
            std::snprintf (what, sizeof what, "chords: %s level vs the guitar (dB)", sh.name);
            check (std::abs (rmsDb (out) - rmsDb (in)) < 3.0, what, rmsDb (out) - rmsDb (in));
        }
    }
    {
        const auto out = render2 ({ 40, 47, 52, 56, 59, 64 }, { 45, 52, 57, 61, 64 }, 1);   // E chord, then A chord
        const double t = switchTime (out, 1.0, 55.0, { 41.2 });
        check (t < 0.25, "chords: E -> A change, bass on A1 after (s)", t);
        const auto line = render2 ({ 40 }, { 45 }, 0);                                          // E2, then A2
        const double t2 = switchTime (line, 1.0, 55.0, { 41.2 });
        check (t2 < 0.1, "notes: E2 -> A2, bass on A1 after (s)", t2);
        std::vector<float> in;
        const auto full = render ({ 40, 47, 52, 56, 59, 64 }, 0, 1, &in);
        const auto quiet = render2 ({ 40, 47, 52, 56, 59, 64 }, { 40, 47, 52, 56, 59, 64 }, 1, 0.2f, 0.075f);
        std::vector<float> tail (quiet.begin() + SR, quiet.end());
        check (rmsDb (tail) < rmsDb (full) - 9.0, "chords: Bass + Sub at a quarter: quieter (dB)", rmsDb (tail) - rmsDb (full));
    }
    std::printf (fails ? "bass FAILED\n" : "bass ok\n");
    return fails ? 1 : 0;
}
