#pragma once
// Multi-hit takes: one recording with many strikes of a single drum, cut into one slice per hit,
// each with a velocity from how hard it was struck. Plain C++ (no JUCE); runs on the message thread
// when a take is imported, never on the audio thread.

#include <algorithm>
#include <cmath>
#include <vector>

namespace perc::multihit
{
struct Settings
{
    float riseDb    = 9.0f;    // how sharply the level must jump to count as a new hit
    float gateDb    = 45.0f;   // hits quieter than this below the loudest one are ignored (bleed, noise)
    float minGapMs  = 60.0f;   // two hits closer than this are one hit (flams, bounces)
    float tailDb    = 50.0f;   // a hit ends this far below its own peak (or at the next hit)
    float maxHitSec = 6.0f;
    int   minVelocity = 15;    // the softest hit of the take gets this velocity, the hardest 127
};

struct Hit
{
    int start = 0, end = 0;    // samples, end exclusive
    float peakDb = 0.0f;       // peak of the first 50 ms
    float energyDb = 0.0f;     // RMS of the first 50 ms: how hard the drum was struck
    int velocity = 0;
};

inline float toDb (float a) { return 20.0f * std::log10 (a + 1e-9f); }

// Finds the hits. Two onset tests: a plain level jump, and a jump in a pre-emphasised copy
// (first difference) so a soft hit still shows up on top of a louder hit's low ringing tail.
inline std::vector<Hit> detect (const float* x, int n, double sampleRate, const Settings& s = {})
{
    std::vector<Hit> hits;
    if (x == nullptr || n < 64 || sampleRate <= 0.0)
        return hits;

    const double sr = sampleRate;
    const int hop = std::max (32, (int) std::lround (sr * 0.0025));
    const int frames = n / hop;
    if (frames < 4)
        return hits;

    std::vector<float> db ((size_t) frames), od ((size_t) frames);
    for (int i = 0; i < frames; ++i)
    {
        float m = 0.0f, e = 0.0f;
        for (int j = i * hop, end = j + hop; j < end; ++j)
        {
            m = std::max (m, std::abs (x[j]));
            if (j > 0) e = std::max (e, std::abs (x[j] - 0.95f * x[j - 1]));
        }
        db[(size_t) i] = toDb (m);
        od[(size_t) i] = toDb (e);
    }

    std::vector<float> sorted (db);
    std::sort (sorted.begin(), sorted.end());
    const float floorDb = sorted[(size_t) (frames / 10)];
    const float maxDb = sorted.back();
    const float gate = std::max (floorDb + 6.0f, maxDb - s.gateDb);
    const int look = std::max (2, (int) std::lround (0.012 * sr / hop));
    const int gapFrames = std::max (1, (int) std::lround (s.minGapMs * 0.001 * sr / hop));
    const int recentFrames = (int) std::lround (0.05 * sr / hop);

    std::vector<int> onsets;
    int last = -1000000;
    for (int i = 1; i < frames; ++i)
    {
        if (db[(size_t) i] < gate || i - last < gapFrames)
            continue;
        float mn = 1e9f, mo = 1e9f;
        for (int k = std::max (0, i - look); k < i; ++k)
        {
            mn = std::min (mn, db[(size_t) k]);
            mo = std::min (mo, od[(size_t) k]);
        }
        const float rise = db[(size_t) i] - mn;
        // a plain level jump must also end up louder than the last 50 ms: ringing drums beat
        // (two decaying tones cancel and come back), which looks like a jump but never gets louder
        // (a soft hit on a loud tail is found by its click instead: new high-frequency energy)
        float ahead = db[(size_t) i], recent = -1e9f, odAhead = od[(size_t) i], odRecent = -1e9f;
        for (int k = i; k < std::min (frames, i + look); ++k)
        {
            ahead = std::max (ahead, db[(size_t) k]);
            odAhead = std::max (odAhead, od[(size_t) k]);
        }
        for (int k = std::max (0, i - recentFrames); k < std::max (0, i - look); ++k)
        {
            recent = std::max (recent, db[(size_t) k]);
            odRecent = std::max (odRecent, od[(size_t) k]);
        }
        const bool jump = rise >= s.riseDb && ahead >= recent + 1.0f;
        const bool transient = od[(size_t) i] - mo >= s.riseDb + 6.0f && rise >= 2.5f && odAhead >= odRecent + 3.0f;
        if (jump || transient)
        {
            onsets.push_back (i);
            last = i;
        }
    }

    // exact start: find the peak near the onset, then walk back to where the attack rises out of
    // whatever was there before (silence, or the previous hit's tail)
    struct Raw { int start, peakIdx; float peak; };
    std::vector<Raw> raw;
    int prevPeak = -1;
    for (int f : onsets)
    {
        // level of whatever rings before the hit (frame peaks, so low tones' zero crossings don't fool it)
        float before = -200.0f;
        for (int k = std::max (0, f - look); k < f - 1; ++k)
            before = std::max (before, db[(size_t) k]);
        const float background = std::pow (10.0f, before / 20.0f);
        const int s0 = std::max (prevPeak + 1, (f - look) * hop);
        const int s1 = std::min (n, (f + 1) * hop + (int) (0.015 * sr));
        float pk = 0.0f;
        int pi = s0;
        for (int j = s0; j < s1; ++j)
            if (std::abs (x[j]) > pk) { pk = std::abs (x[j]); pi = j; }

        int st = pi;
        const int limit = std::max ({ prevPeak + 1, pi - (int) (0.03 * sr), (f - look) * hop });
        const float th = std::max (pk * 0.04f, background * 1.25f);
        while (st - 16 > limit)
        {
            float m = 0.0f;
            for (int j = st - 16; j < st; ++j) m = std::max (m, std::abs (x[j]));
            if (m < th) break;
            st -= 16;
        }
        st = std::min (st, f * hop);   // never later than where the jump was seen: don't clip the attack
        st = std::max (prevPeak + 1, st - (int) (0.0015 * sr));   // a hair early
        raw.push_back ({ st, pi, pk });
        prevPeak = pi;
    }

    // end: the level stays under (own peak - tail) for 30 ms, or the next hit starts
    const int need = std::max (1, (int) std::lround (0.03 * sr / hop));
    const int attack = (int) (0.05 * sr);
    for (size_t q = 0; q < raw.size(); ++q)
    {
        const auto& r = raw[q];
        const int next = q + 1 < raw.size() ? raw[q + 1].start : n;
        const float th = std::max (floorDb + 4.0f, toDb (r.peak) - s.tailDb);
        const int maxFrame = std::min (frames, std::min (next, r.start + (int) (s.maxHitSec * sr)) / hop);
        int end = -1, below = 0, f = r.peakIdx / hop;
        for (; f < maxFrame; ++f)
        {
            if (db[(size_t) f] < th)
            {
                if (++below >= need) { end = (f - need + 1) * hop; break; }
            }
            else below = 0;
        }
        if (end < 0)
            end = std::min (next, maxFrame * hop);
        end = std::clamp (end, std::min (next, r.start + (int) (0.02 * sr)), next);

        Hit h;
        h.start = r.start;
        h.end = end;
        float pk = 0.0f;
        double ss = 0.0;
        const int e = std::min (end, r.start + attack);
        for (int j = r.start; j < e; ++j)
        {
            pk = std::max (pk, std::abs (x[j]));
            ss += (double) x[j] * x[j];
        }
        h.peakDb = toDb (pk);
        h.energyDb = 10.0f * (float) std::log10 (ss / std::max (1, e - r.start) + 1e-12);
        if (h.end - h.start > 16)
            hits.push_back (h);
    }

    // velocity follows loudness (dB) from the softest to the hardest hit of this take
    if (! hits.empty())
    {
        float lo = hits[0].energyDb, hi = lo;
        for (const auto& h : hits) { lo = std::min (lo, h.energyDb); hi = std::max (hi, h.energyDb); }
        for (auto& h : hits)
        {
            const float t = hi > lo + 0.01f ? (h.energyDb - lo) / (hi - lo) : 1.0f;
            h.velocity = std::clamp ((int) std::lround ((float) s.minVelocity + t * (127.0f - (float) s.minVelocity)), 1, 127);
        }
    }
    return hits;
}

// Loudness range of a take in dB, used to fine-tune playback gain between recorded velocities
inline float spanDb (const std::vector<Hit>& hits)
{
    if (hits.empty()) return 0.0f;
    float lo = hits[0].peakDb, hi = lo;
    for (const auto& h : hits) { lo = std::min (lo, h.peakDb); hi = std::max (hi, h.peakDb); }
    return std::max (6.0f, hi - lo);
}
} // namespace perc::multihit
