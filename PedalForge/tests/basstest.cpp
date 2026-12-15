// Bass pedal: a guitar line comes out an octave (or two) down, at a matched level; chords follow the lowest note.
#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>
const int SR = 48000;
static float midiHz (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12.0)); }
struct Pluck
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.997f; uint32_t rng = 1;
    float hp = 0, hpc = 0;
    float gain = 1.0f, fade = 1.0f;   // fade < 1: the note is let go (the fretting hand mutes it)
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
        gain *= fade;
        if (hpc > 0) { hp += (y - hp) * hpc; return (y - hp) * 2.0f * gain; }
        return y * gain;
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

// a sequence: each event replucks the strings it lists (the rest are damped), params can change mid-way
struct Ev { double t; std::vector<int> notes; };
struct Change { double t; int param; float value; };
static std::vector<float> renderSeq (const std::vector<Ev>& evs, double secs, const std::vector<std::pair<int, float>>& params,
                                     const std::vector<Change>& changes = {})
{
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pBsOn] = 1;
    for (auto& [p, v] : params) e->params[p] = v;
    e->prepare (SR, 256);
    std::vector<Pluck> strings;   // a new pluck for each note; the old ones are damped (no jump in the input)
    strings.reserve (evs.size() * 6 + 6);
    size_t next = 0, nextChange = 0;
    std::vector<float> out;
    for (int i = 0; i < (int) (SR * secs); i += 256)
    {
        while (nextChange < changes.size() && changes[nextChange].t * SR <= i) { e->params[changes[nextChange].param] = changes[nextChange].value; ++nextChange; }
        float L[256], R[256];
        for (int j = 0; j < 256; ++j)
        {
            while (next < evs.size() && evs[next].t * SR <= i + j)
            {
                for (auto& s : strings) s.fade = std::exp (-1.0f / (0.015f * SR));   // let go: gone in ~70 ms
                for (size_t k = 0; k < evs[next].notes.size(); ++k)
                {
                    strings.emplace_back();
                    strings.back().pluck (midiHz (evs[next].notes[k]), 31 + (uint32_t) (k + 7 * next));
                    strings.back().damp = 0.9995f;
                }
                ++next;
            }
            float x = 0; for (auto& s : strings) if (! s.buf.empty()) x += s.tick();
            L[j] = R[j] = x * 0.15f;
        }
        e->process (L, R, 256, 120);
        for (int j = 0; j < 256; ++j) out.push_back (0.5f * (L[j] + R[j]));
    }
    return out;
}
// clicks and aliasing: the bass voice ends in a 4th-order low-pass (Tone), so anything left above 3 kHz is a
// click or alias. Peak above 3 kHz against the overall RMS (dB).
static double clickDb (const std::vector<float>& y)
{
    pedal::Svf a, b; a.set (3000, 0.54f, SR); b.set (3000, 1.31f, SR);
    double pk = 0, s = 0; float lp, bp, hp, h;
    for (size_t i = 0; i < y.size(); ++i) { a.process (y[i], lp, bp, hp); b.process (hp, lp, bp, h); if (i > 4800) pk = std::max (pk, (double) std::abs (h)); s += (double) y[i] * y[i]; }
    return 20 * std::log10 (pk / std::sqrt (s / (double) y.size() + 1e-30) + 1e-12);
}
static std::vector<float> slice (const std::vector<float>& y, double from, double to)
{
    return std::vector<float> (y.begin() + (long) (from * SR), y.begin() + (long) (to * SR));
}

// --render DIR: before/after audio for listening (16-bit stereo WAV)
static void writeWav (const std::string& path, const std::vector<float>& x)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) x.size(), bytes = n * 4;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 (SR); u32 (SR * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (float v : x) { const int16_t s = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f); std::fwrite (&s, 2, 1, f); std::fwrite (&s, 2, 1, f); }
    std::fclose (f);
}
static int renders (const std::string& dir)
{
    // a riff: picked notes with some ghosting in the timing and dynamics, then a strummed progression
    std::vector<Ev> riff;
    const int notes[] { 40, 40, 52, 40, 43, 45, 47, 50, 45, 45, 57, 45, 48, 47, 45, 43, 40, 40, 52, 40, 55, 52, 50, 47 };
    for (int k = 0; k < 24; ++k) riff.push_back ({ 0.2 * k + ((k * 37) % 7) * 0.003, { notes[k] } });
    const std::vector<std::vector<int>> prog { { 40, 47, 52, 55, 59, 64 }, { 48, 52, 55, 60, 64 }, { 43, 47, 50, 55, 59, 67 }, { 50, 57, 62, 66 } };
    std::vector<Ev> chords;
    for (int bar = 0; bar < 2; ++bar) for (size_t k = 0; k < prog.size(); ++k) chords.push_back ({ bar * 4.0 + k, prog[k] });
    struct R { const char* name; const std::vector<Ev>* evs; double secs; std::vector<std::pair<int, float>> p; };
    const std::vector<R> list {
        { "01_riff_guitar_dry",          &riff,   5.2, { { pedal::pBsOn, 0.0f } } },
        { "02_riff_bass_-1oct",          &riff,   5.2, {} },
        { "03_riff_bass_-1oct_+guitar",  &riff,   5.2, { { pedal::pBsDry, 0.8f } } },
        { "04_riff_bass_-2oct",          &riff,   5.2, { { pedal::pBsOctave, 1.0f } } },
        { "05_riff_bass_bright_squash",  &riff,   5.2, { { pedal::pBsTone, 2500.0f }, { pedal::pBsSquash, 0.9f }, { pedal::pBsSub, 0.6f } } },
        { "06_chords_guitar_dry",        &chords, 8.5, { { pedal::pBsOn, 0.0f } } },
        { "07_chords_bass_only",         &chords, 8.5, { { pedal::pBsPlaying, 1.0f } } },
        { "08_chords_bass_+guitar",      &chords, 8.5, { { pedal::pBsPlaying, 1.0f }, { pedal::pBsDry, 0.8f } } },
    };
    for (auto& r : list)
    {
        auto y = renderSeq (*r.evs, r.secs, r.p);
        for (auto& v : y) v *= 2.0f;   // the test guitar is quiet (-25 dBFS): bring it up for listening, same for all
        writeWav (dir + "/" + r.name + ".wav", y);
        std::printf ("%s\n", r.name);
    }
    return 0;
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

int main (int argc, char** argv)
{
    if (argc > 2 && std::string (argv[1]) == "--render") return renders (argv[2]);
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
        // a bass line, picked note by note: every note an octave (or two) down, no clicks between notes
        const int mel[] { 40, 43, 45, 47, 50, 52, 55, 57, 59, 57, 55, 52, 50, 47, 45, 43, 40, 45, 52, 57 };
        std::vector<Ev> line; for (int k = 0; k < 20; ++k) line.push_back ({ 0.3 * k, { mel[k] } });
        for (int oc = 0; oc < 2; ++oc)
        {
            const auto y = renderSeq (line, 6.3, { { pedal::pBsOctave, (float) oc } });
            int right = 0;
            for (int k = 0; k < 20; ++k)
            {
                const double want = midiHz (mel[k]) * (oc ? 0.25 : 0.5);
                // the shifted note itself must sound (the old fault: it cancelled, and only its octave, the note
                // played, was left): the strongest peak near it on the right pitch, and at most 10 dB under its octave
                const auto seg = slice (y, 0.3 * k + 0.08, 0.3 * k + 0.3);
                const double got = peakHz (seg, want * 0.8, want * 1.2);
                const double fund = band (seg, got), oct = band (seg, peakHz (seg, want * 1.8, want * 2.2));
                if (std::abs (got - want) < want * 0.03 && fund > 0.1 * oct) ++right;
                else std::printf ("      note %d: %.1f Hz (want %.1f), %.1f dB under its octave\n", mel[k], got, want, 10 * std::log10 (oct / fund));
            }
            char what[96]; std::snprintf (what, sizeof what, "%s line: notes on the right pitch (of 20)", oc ? "-2 Oct" : "-1 Oct");
            check (right == 20, what, right);
            std::snprintf (what, sizeof what, "%s line: clicks/aliasing above 3 kHz (dB)", oc ? "-2 Oct" : "-1 Oct");
            check (clickDb (y) < -45.0, what, clickDb (y));
        }
        // everything up: bright tone, full sub, full squash, +12 dB, high notes too (up to E5)
        std::vector<Ev> hi; for (int k = 0; k < 12; ++k) hi.push_back ({ 0.25 * k, { 52 + 2 * k } });
        const auto y = renderSeq (hi, 3.3, { { pedal::pBsTone, 4000.0f }, { pedal::pBsSub, 1.0f }, { pedal::pBsSquash, 1.0f },
                                             { pedal::pBsLevel, 12.0f } });
        bool finite = true; float peak = 0; for (float v : y) { finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        check (finite && peak < 4.0f, "extreme settings: finite, peak below 4", peak);
        check (clickDb (y) < -30.0, "extreme settings: clicks/aliasing above 3 kHz (dB)", clickDb (y));
        // switching Octave and Playing while notes ring
        const auto z = renderSeq (line, 6.3, {}, { { 1.1, pedal::pBsOctave, 1 }, { 2.2, pedal::pBsPlaying, 1 }, { 3.3, pedal::pBsOctave, 0 },
                                                   { 4.4, pedal::pBsPlaying, 0 } });
        check (clickDb (z) < -40.0, "switching Octave / Playing: clicks (dB)", clickDb (z));
    }
    {
        // a chord progression: the bass follows the lowest string of each chord
        const std::vector<std::vector<int>> prog { { 40, 47, 52, 55, 59, 64 }, { 48, 52, 55, 60, 64 }, { 43, 47, 50, 55, 59, 67 },
                                                   { 50, 57, 62, 66 }, { 45, 52, 57, 60, 64 }, { 41, 48, 53, 57, 60, 65 } };
        std::vector<Ev> evs; for (size_t k = 0; k < prog.size(); ++k) evs.push_back ({ (double) k, prog[k] });
        const auto y = renderSeq (evs, (double) prog.size() + 0.3, { { pedal::pBsPlaying, 1.0f } });
        int right = 0;
        for (size_t k = 0; k < prog.size(); ++k)
        {
            const double want = midiHz (prog[k][0]) * 0.5;
            if (std::abs (peakHz (slice (y, k + 0.2, k + 1.0), 25, 180) - want) < want * 0.03) ++right;
        }
        check (right == (int) prog.size(), "chords: Em C G D Am F -> bass on the lowest string (of 6)", right);
        check (clickDb (y) < -45.0, "chords: clicks/aliasing above 3 kHz (dB)", clickDb (y));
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
