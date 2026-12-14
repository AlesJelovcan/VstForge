#pragma once
// Beat generator (Grooves page): common drum patterns per style, turned into a groove of any length with fills every N
// bars, variation (extra kicks, ghost notes, open hats, hat rolls, jazz comping), swing and a choice of cymbal.
// Deterministic: the same settings and seed always give the same hits, so the preview is exactly what is dragged.
// Plain C++ (no JUCE); times are in quarter notes (beats), 4/4, notes are General MIDI drums (PercForge's pad notes).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace beatgen
{
// General MIDI drum notes
enum Note { kKick = 36, kSide = 37, kSnare = 38, kRim = 40, kFloorLow = 41, kHat = 42, kFloor = 43, kPedal = 44, kTomMid = 45,
            kOpenHat = 46, kTomHi = 48, kCrash = 49, kRide = 51, kChina = 52, kBell = 53, kCowbell = 56, kCrash2 = 57 };
constexpr int kCym = -1;   // a line played on "the cymbal": the style's own, or the one chosen in the settings

struct Line { int note; const char* steps; };   // one char per step: X accent, x normal, o soft, g ghost, . rest
struct Style
{
    const char* name;
    const char* group;
    int steps;          // per bar: 16 = sixteenths, 12 = eighth-note triplets
    int bpm;            // a typical tempo (used when the song has none)
    int cymbal;         // the style's own cymbal note for kCym lines
    std::vector<Line> lines;   // a line may hold several bars (its length / steps)
    float swing = 0.0f;        // default swing
    bool ghosts = false;       // variation adds snare ghost notes
    bool rolls = false;        // variation adds hi-hat rolls (trap)
    bool comp = false;         // variation adds jazz comping (snare / kick on triplet partials)
    bool fixedKick = false;    // variation leaves the kick alone (blasts, double kick)
    bool metal = false;        // fills keep a double kick under them
};

inline const std::vector<Style>& styles()
{
    static const std::vector<Style> s {
        // ---- Rock
        { "Rock 8ths", "Rock", 16, 110, kHat,
          { { kKick, "x.......x.x....." }, { kSnare, "....X.......X..." }, { kCym, "x.o.x.o.x.o.x.o." } } },
        { "Rock: driving 16ths", "Rock", 16, 120, kHat,
          { { kKick, "x.x.....x.x....." }, { kSnare, "....X.......X..." }, { kCym, "xoxoxoxoxoxoxoxo" } } },
        { "Rock: half-time", "Rock", 16, 140, kHat,
          { { kKick, "x.........x....." }, { kSnare, "........X......." }, { kCym, "x.o.x.o.x.o.x.o." } } },
        { "Rock: ballad on the ride", "Rock", 16, 72, kRide,
          { { kKick, "x.......x.x....." }, { kSnare, "....X.......X..." }, { kCym, "x...x...x...x..." } } },
        { "Rock: tom groove", "Rock", 16, 105, kFloor,
          { { kKick, "x.......x......." }, { kSnare, "....X.......X..." }, { kCym, "x.o.x.o.x.o.x.o." } } },
        // ---- Pop / Dance
        { "Four on the floor", "Pop / Dance", 16, 124, kHat,
          { { kKick, "x...x...x...x..." }, { kSnare, "....X.......X..." }, { kCym, "x.o.x.o.x.o.x.o." } } },
        { "Disco", "Pop / Dance", 16, 118, kHat,
          { { kKick, "x...x...x...x..." }, { kSnare, "....X.......X..." }, { kCym, "o...o...o...o..." },
            { kOpenHat, "..x...x...x...x." } } },
        { "Pop: syncopated", "Pop / Dance", 16, 100, kHat,
          { { kKick, "x......x..x....." }, { kSnare, "....X.......X..." }, { kCym, "x.o.x.o.x.o.x.o." } } },
        // ---- Funk / Soul
        { "Funk 16ths", "Funk / Soul", 16, 98, kHat,
          { { kKick, "x.....x...x..x.." }, { kSnare, "....X..g.g..X..g" }, { kCym, "xoxoxoxoxoxoxoxo" } }, 0.0f, true },
        { "Funk: two-bar", "Funk / Soul", 16, 95, kHat,
          { { kKick, "x.x....x..x.....x.....x..x.x...." }, { kSnare, "....X..g.g..X...g...X..g....X.g." },
            { kCym, "xoxoxoxoxoxoxoxo" } }, 0.0f, true },
        { "Neo-soul (swung 16ths)", "Funk / Soul", 16, 82, kHat,
          { { kKick, "x......x..x....." }, { kSnare, "....X..g....X..g" }, { kCym, "x.oox.oox.oox.oo" } }, 0.55f, true },
        // ---- Shuffle / Jazz (eighth-note triplets)
        { "Shuffle", "Shuffle / Jazz", 12, 120, kHat,
          { { kKick, "x.....x....." }, { kSnare, "...X.....X.." }, { kCym, "x.ox.ox.ox.o" } } },
        { "Half-time shuffle", "Shuffle / Jazz", 12, 85, kHat,
          { { kKick, "x.......x.x." }, { kSnare, ".g.g.gX.g.g." }, { kCym, "x.ox.ox.ox.o" } }, 0.0f, true },
        { "Jazz swing", "Shuffle / Jazz", 12, 140, kRide,
          { { kKick, "g..g..g..g.." }, { kPedal, "...x.....x.." }, { kCym, "x..x.ox..x.o" } }, 0.0f, false, false, true },
        { "Blues: slow 12/8", "Shuffle / Jazz", 12, 60, kRide,
          { { kKick, "x.....x....." }, { kSnare, "...X.....X.." }, { kCym, "xooxooxooxoo" } } },
        // ---- Latin / Reggae
        { "Bossa nova", "Latin / Reggae", 16, 130, kHat,
          { { kKick, "x..xx..xx..xx..x" }, { kSide, "x..x..x...x..x....x..x...x..x..." }, { kCym, "o.o.o.o.o.o.o.o." } } },
        { "Reggae one drop", "Latin / Reggae", 12, 75, kHat,
          { { kKick, "......x....." }, { kSide, "......x....." }, { kCym, "x.ox.ox.ox.o" } } },
        { "Samba", "Latin / Reggae", 16, 100, kHat,
          { { kKick, "x..xx..xx..xx..x" }, { kSnare, "g.gxg.gxg.gxg.gx" }, { kCym, "o.o.o.o.o.o.o.o." } } },
        // ---- Hip hop
        { "Boom bap", "Hip hop", 16, 90, kHat,
          { { kKick, "x......x..x....." }, { kSnare, "....X.......X..." }, { kCym, "x.o.x.o.x.o.x.o." } }, 0.4f, true },
        { "Trap", "Hip hop", 16, 140, kHat,
          { { kKick, "x......x..x....x" }, { kSnare, "........X......." }, { kCym, "x.o.x.o.x.o.x.o." } }, 0.0f, false, true },
        // ---- Punk
        { "Punk 8ths", "Punk", 16, 180, kRide,
          { { kKick, "x.x...x.x.x...x." }, { kSnare, "....X.......X..." }, { kCym, "x.x.x.x.x.x.x.x." } } },
        { "D-beat", "Punk", 16, 170, kCrash,
          { { kKick, "x.x..x..x.x..x.." }, { kSnare, "....X.......X..." }, { kCym, "x.x.x.x.x.x.x.x." } } },
        { "Skank / polka", "Punk", 16, 200, kRide,
          { { kKick, "x...x...x...x..." }, { kSnare, "..X...X...X...X." }, { kCym, "x...x...x...x..." } } },
        // ---- Metal
        { "Metal: double kick", "Metal", 16, 160, kCrash,
          { { kKick, "xoxoxoxoxoxoxoxo" }, { kSnare, "....X.......X..." }, { kCym, "x...x...x...x..." } },
          0.0f, false, false, false, true, true },
        { "Metal: gallop", "Metal", 16, 170, kRide,
          { { kKick, "x.xxx.xxx.xxx.xx" }, { kSnare, "....X.......X..." }, { kCym, "x.x.x.x.x.x.x.x." } },
          0.0f, false, false, false, true, true },
        { "Thrash", "Metal", 16, 200, kCrash,
          { { kKick, "x.x.x.x.x.x.x.x." }, { kSnare, "....X.......X..." }, { kCym, "x...x...x...x..." } },
          0.0f, false, false, false, true, true },
        { "Blast beat: traditional", "Metal", 16, 190, kRide,
          { { kKick, "x.x.x.x.x.x.x.x." }, { kSnare, ".x.x.x.x.x.x.x.x" }, { kCym, "x.x.x.x.x.x.x.x." } },
          0.0f, false, false, false, true, true },
        { "Blast beat: hammer", "Metal", 16, 190, kRide,
          { { kKick, "x.x.x.x.x.x.x.x." }, { kSnare, "x.x.x.x.x.x.x.x." }, { kCym, "x.x.x.x.x.x.x.x." } },
          0.0f, false, false, false, true, true },
        { "Blast beat: bomb", "Metal", 16, 180, kCrash,
          { { kKick, "xxxxxxxxxxxxxxxx" }, { kSnare, "x.x.x.x.x.x.x.x." }, { kCym, "x.x.x.x.x.x.x.x." } },
          0.0f, false, false, false, true, true },
        { "Blast beat: euro (cymbal with snare)", "Metal", 16, 190, kRide,
          { { kKick, "x.x.x.x.x.x.x.x." }, { kSnare, ".x.x.x.x.x.x.x.x" }, { kCym, ".x.x.x.x.x.x.x.x" } },
          0.0f, false, false, false, true, true },
        { "Metal: breakdown", "Metal", 16, 130, kChina,
          { { kKick, "x..x..x...x.x..." }, { kSnare, "........X......." }, { kCym, "x...x...x...x..." } },
          0.0f, false, false, false, true, true },
        { "Djent: syncopated", "Metal", 16, 120, kChina,
          { { kKick, "x..x..x..x...x.." }, { kSnare, "........X......." }, { kCym, "x...x...x...x..." } },
          0.0f, false, false, false, true, true },
    };
    return s;
}

// the cymbal choice in the settings (0 = the style's own)
inline const char* cymbalName (int c)
{
    static const char* n[] { "Style's own", "Closed hi-hat", "Open hi-hat", "Ride", "Ride bell", "Crash", "China" };
    return n[std::clamp (c, 0, 6)];
}
constexpr int kNumCymbals = 7;
inline int cymbalNote (int c, int styleCymbal)
{
    static const int n[] { 0, kHat, kOpenHat, kRide, kBell, kCrash, kChina };
    return c <= 0 || c >= kNumCymbals ? styleCymbal : n[c];
}

struct Settings
{
    int style = 0;
    int bars = 4;
    int fillEvery = 4;      // 0 = no fills
    int fillLength = 1;     // 0 = one beat, 1 = two beats, 2 = whole bar
    float variation = 0.3f; // 0 = the plain pattern every bar
    float swing = -1.0f;    // < 0 = the style's own
    int cymbal = 0;
    bool crashStart = true;
    uint32_t seed = 1;
};

struct Hit { double beat; int note; float vel; };

class Rng
{
public:
    explicit Rng (uint32_t s) : state (s * 2654435761u + 0x9e3779b9u) { if (state == 0) state = 1; next(); }
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float uniform() { return (float) (next() & 0xffffff) / (float) 0x1000000; }
    bool chance (float p) { return uniform() < p; }
    int below (int n) { return n <= 0 ? 0 : (int) (next() % (uint32_t) n); }
private:
    uint32_t state;
};

inline float velocityOf (char c)
{
    switch (c)
    {
        case 'X': return 118.0f / 127.0f;
        case 'x': return 96.0f / 127.0f;
        case 'o': return 70.0f / 127.0f;
        case 'g': return 38.0f / 127.0f;
        default:  return 0.0f;
    }
}

// The groove: hits sorted by time, all inside 0 .. bars * 4 beats
inline std::vector<Hit> generate (const Settings& set)
{
    const auto& all = styles();
    const Style& st = all[(size_t) std::clamp (set.style, 0, (int) all.size() - 1)];
    const int steps = st.steps;
    const double stepBeats = 4.0 / steps;
    const int bars = std::clamp (set.bars, 1, 256);
    const float var = std::clamp (set.variation, 0.0f, 1.0f);
    const float swing = std::clamp (set.swing < 0.0f ? st.swing : set.swing, 0.0f, 1.0f);
    const int cym = cymbalNote (set.cymbal, st.cymbal);
    const bool cymIsHat = cym == kHat;

    struct StepHit { int step; int note; float vel; double sub; };   // sub: fraction of a step (rolls)
    std::vector<Hit> out;
    bool crashNext = set.crashStart;
    int crashAlt = 0;

    for (int bar = 0; bar < bars; ++bar)
    {
        Rng rng (set.seed * 7919u + (uint32_t) bar * 104729u + (uint32_t) set.style * 31u);
        std::vector<StepHit> h;
        auto has = [&h] (int step, int note) { for (auto& x : h) if (x.step == step && x.note == note && x.sub == 0.0) return true; return false; };
        auto remove = [&h] (int step, int note) { h.erase (std::remove_if (h.begin(), h.end(), [&] (const StepHit& x) { return x.step == step && x.note == note; }), h.end()); };

        // 1. the pattern (lines longer than a bar cycle through their bars)
        for (const auto& ln : st.lines)
        {
            const int len = (int) std::strlen (ln.steps);
            const int lineBars = std::max (1, len / steps);
            const int b = bar % lineBars;
            for (int s = 0; s < steps; ++s)
            {
                const int i = b * steps + s;
                const float v = i < len ? velocityOf (ln.steps[i]) : 0.0f;
                if (v > 0.0f) h.push_back ({ s, ln.note == kCym ? cym : ln.note, v, 0.0 });
            }
        }
        // 2. variation
        if (var > 0.0f)
        {
            const int beat = steps / 4;
            if (! st.fixedKick)
            {
                for (int s = 1; s < steps; ++s)
                    if (! has (s, kKick) && ! has (s, kSnare) && rng.chance (var * 0.07f))
                        h.push_back ({ s, kKick, (s % beat == 0 ? 90.0f : 76.0f) / 127.0f, 0.0 });
                for (int s = 1; s < steps; ++s)
                    if (has (s, kKick) && s % (beat * 2) != 0 && rng.chance (var * 0.08f))
                        remove (s, kKick);
            }
            if (st.ghosts || (var > 0.6f && ! st.metal && ! st.comp))
                for (int s = 1; s < steps; ++s)
                    if (! has (s, kSnare) && ! has (s - 1, kSnare) && rng.chance (var * (st.ghosts ? 0.22f : 0.05f)))
                        h.push_back ({ s, kSnare, (30.0f + 14.0f * rng.uniform()) / 127.0f, 0.0 });
            if (cymIsHat && rng.chance (var * 0.45f))
            {
                const int at = steps == 12 ? steps - 1 : steps - 2;   // the bar's last offbeat opens
                if (has (at, kHat)) { remove (at, kHat); h.push_back ({ at, kOpenHat, 90.0f / 127.0f, 0.0 }); }
            }
            if (st.rolls)
                for (int b = 0; b < 4; ++b)
                    if (rng.chance (var * 0.45f))
                    {
                        // a 32nd or triplet roll on one sixteenth of this beat
                        const int s = b * beat + rng.below (beat);
                        const int n = rng.chance (0.5f) ? 2 : 3;
                        remove (s, cym);
                        for (int k = 0; k < n; ++k)
                            h.push_back ({ s, cym, (60.0f + 30.0f * (float) k / (float) n) / 127.0f, (double) k / n });
                    }
            if (st.comp)
                for (int s = 0; s < steps; ++s)
                    if (s % 3 != 0 && rng.chance (var * 0.12f))
                        h.push_back ({ s, rng.chance (0.75f) ? kSnare : kKick, (40.0f + 40.0f * rng.uniform()) / 127.0f, 0.0 });
            if (st.metal && cym != kChina && rng.chance (var * 0.25f))
                for (auto& x : h) if (x.note == cym && x.step % (steps / 2) == 0) x.note = kChina;   // a china on the halves
        }
        // 3. fill at the end of every fillEvery-th bar
        const bool fill = set.fillEvery > 0 && (bar + 1) % set.fillEvery == 0;
        if (fill)
        {
            const int beat = steps / 4;
            const int len = set.fillLength <= 0 ? beat : set.fillLength == 1 ? 2 * beat : steps;
            const int from = steps - len;
            h.erase (std::remove_if (h.begin(), h.end(), [&] (const StepHit& x) { return x.step >= from && (x.note != kKick || ! st.metal); }), h.end());
            const int kind = rng.below (st.metal ? 4 : 5);
            const int toms[] { kSnare, kTomHi, kTomMid, kFloor };
            for (int i = 0; i < len; ++i)
            {
                const int s = from + i;
                const float ramp = (float) i / (float) std::max (1, len - 1);
                const float v = (78.0f + 40.0f * ramp) / 127.0f;
                switch (kind)
                {
                    case 0:   // down the toms
                        h.push_back ({ s, toms[std::min (3, i * 4 / len)], v, 0.0 });
                        break;
                    case 1:   // snare roll, a tom at the end
                        h.push_back ({ s, i >= len - 2 ? kFloor : kSnare, (52.0f + 66.0f * ramp) / 127.0f, 0.0 });
                        break;
                    case 2:   // eighths, toms high to low (triplets in 12)
                        if (steps == 12 || i % 2 == 0) h.push_back ({ s, toms[1 + std::min (2, i * 3 / len)], v, 0.0 });
                        break;
                    case 3:   // accents: kick + crash / snare hits on dotted eighths (snare in between)
                        if (i % 3 == 0) { h.push_back ({ s, kKick, v, 0.0 }); h.push_back ({ s, i == 0 ? kSnare : kCrash, v, 0.0 }); }
                        else if (i % 3 == 2 && ! st.metal) h.push_back ({ s, kSnare, 0.45f, 0.0 });
                        break;
                    default:  // doubles: snare snare tom tom...
                        h.push_back ({ s, (i / 2) % 2 == 0 ? kSnare : toms[1 + (i / 4) % 3], v, 0.0 });
                        break;
                }
                if (st.metal && ! has (s, kKick)) h.push_back ({ s, kKick, 0.7f, 0.0 });                 // double kick under it
                else if (! st.metal && kind != 3 && i % beat == 0 && rng.chance (0.6f)) h.push_back ({ s, kKick, 0.7f, 0.0 });
            }
        }
        // 4. a crash on the first beat (song start, after a fill)
        if (crashNext)
        {
            for (int n : { kHat, kOpenHat, kRide, kBell }) remove (0, n);
            if (! has (0, kCrash) && ! has (0, kCrash2) && ! has (0, kChina))
                h.push_back ({ 0, crashAlt++ % 2 == 0 ? kCrash : kCrash2, 110.0f / 127.0f, 0.0 });
            if (! has (0, kKick)) h.push_back ({ 0, kKick, 100.0f / 127.0f, 0.0 });
        }
        crashNext = fill;

        // 5. to beats, with swing on the off sixteenths
        for (const auto& x : h)
        {
            double t = (x.step + x.sub) * stepBeats;
            if (steps == 16 && x.step % 2 == 1 && x.sub == 0.0) t += swing * stepBeats / 3.0;
            out.push_back ({ bar * 4.0 + t, x.note, std::clamp (x.vel, 1.0f / 127.0f, 1.0f) });
        }
    }
    std::stable_sort (out.begin(), out.end(), [] (const Hit& a, const Hit& b) { return a.beat < b.beat; });
    return out;
}

// a file name for the groove: "PercForge Rock 8ths 4 bars 17"
inline std::string describe (const Settings& s)
{
    const auto& st = styles()[(size_t) std::clamp (s.style, 0, (int) styles().size() - 1)];
    return std::string (st.name) + " " + std::to_string (s.bars) + (s.bars == 1 ? " bar " : " bars ") + std::to_string (s.seed);
}
} // namespace beatgen
