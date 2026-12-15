#pragma once
// Humanize: live, non-destructive timing and velocity variation of the drum MIDI (what reaper/PercForge_Humanizer.jsfx
// did, now inside PercForge). Notes can land early as well as late: the processor reports the lookahead as latency, the
// host sends the MIDI that much earlier, and every hit is delayed by lookahead +/- its humanizing.
// Plain C++, real-time safe (fixed queue, no allocation).

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace perc
{
struct HumanizeParams
{
    float timingMs = 6.0f;      // random timing spread
    float feelMs = 0.0f;        // - rushes, + lays back (everything)
    float snareMs = 3.0f;       // snare drag (+) or push (-)
    float hatsMs = 0.0f;        // hats + ride drag / push
    float kickTight = 0.6f;     // 1 = kick locked to the grid
    float velPct = 8.0f;        // random velocity
    float driftPct = 5.0f;      // slow energy changes
    float strengthPct = 100.0f; // all hits harder / softer
    float repeatPct = 6.0f;     // fast repeats of the same drum come out softer
    float lookMs = 25.0f;       // lookahead (reported as latency)
};

enum class HumanRole { other, kick, snare, hats };

class Humanizer
{
public:
    struct Event { int offset; int type; int note; float value; };   // type 0 = note-on (value = velocity 0..1), 1 = hi-hat pedal (0..1)

    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset()
    {
        count = 0;
        pos = 0;
        drift = 0.0f;
        lastHit.fill (-1000000000);
    }
    bool hasPending() const { return count > 0; }

    // an incoming event at 'offset' in the current block
    void add (const Event& e, HumanRole role, const HumanizeParams& p)
    {
        const double ms = sr / 1000.0;
        const auto look = (int64_t) std::floor (p.lookMs * ms);
        const int64_t now = pos + e.offset;
        if (e.type != 0)
        {
            push (now + look, e);   // pedal moves keep their place relative to the grid
            return;
        }
        float rnd = gauss() * p.timingMs;
        if (role == HumanRole::kick) rnd *= 1.0f - p.kickTight;
        float off = p.feelMs + rnd;
        if (role == HumanRole::snare) off += p.snareMs;
        if (role == HumanRole::hats)  off += p.hatsMs;
        const int64_t d = std::max<int64_t> (0, (int64_t) std::floor ((double) look + off * ms));

        drift += (uniform() * 2.0f - 1.0f) * 0.12f;
        drift *= 0.97f;
        float v = e.value * p.strengthPct / 100.0f;
        v *= 1.0f + drift * p.driftPct / 100.0f * 3.0f + gauss() * p.velPct / 100.0f;
        auto& last = lastHit[(size_t) (e.note & 127)];
        if (now - last < (int64_t) (0.12 * sr)) v *= 1.0f - p.repeatPct / 100.0f;   // quick double hits come out softer
        last = now;
        Event out = e;
        out.value = std::clamp (v, 1.0f / 127.0f, 1.0f);
        push (now + d, out);
    }

    // the events due in this block (offsets in it, earliest first); then the block is over
    int collect (int numSamples, Event* out, int maxOut)
    {
        const int64_t end = pos + numSamples;
        int n = 0;
        for (int i = 0; i < count;)
        {
            if (queue[(size_t) i].time < end && n < maxOut)
            {
                out[n] = queue[(size_t) i].e;
                out[n].offset = (int) std::clamp<int64_t> (queue[(size_t) i].time - pos, 0, numSamples - 1);
                ++n;
                queue[(size_t) i] = queue[(size_t) --count];
            }
            else
                ++i;
        }
        std::sort (out, out + n, [] (const Event& a, const Event& b) { return a.offset < b.offset; });
        pos = end;
        return n;
    }

private:
    struct Queued { int64_t time; Event e; };
    void push (int64_t t, const Event& e)
    {
        if (count < (int) queue.size())
            queue[(size_t) count++] = { t, e };
    }
    float uniform()
    {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float) (seed & 0xffffff) / (float) 0x1000000;
    }
    float gauss() { return (uniform() + uniform() + uniform() - 1.5f) * 1.15f; }   // roughly normal, std ~0.57

    double sr = 48000.0;
    std::array<Queued, 2048> queue {};
    int count = 0;
    int64_t pos = 0;
    float drift = 0.0f;
    uint32_t seed = 0x9e3779b9u;
    std::array<int64_t, 128> lastHit {};
};
} // namespace perc
