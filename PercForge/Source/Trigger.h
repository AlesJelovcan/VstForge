#pragma once
// Drum replacement: finds the hits in a recorded drum track (the plugin's Trigger input) and plays a pad on each,
// with a velocity from how hard it was hit. Plain C++, real-time safe (no allocation after prepare).
// A hit starts where the level jumps above the threshold and well above its recent level (so a second hit is found
// while the first still rings, and the ring itself is not); its loudness is the peak over the next ~2 ms. Then the lane
// waits the retrigger time before it can fire again.

#include <algorithm>
#include <atomic>
#include <cmath>

namespace perc
{
struct TriggerParams
{
    int pad = -1;              // -1 = lane off
    float threshDb = -24.0f;   // quieter than this is never a hit
    float retrigMs = 30.0f;    // no new hit this soon after one (stops a snare's buzz or a flam's ring firing twice)
    float dynamics = 1.0f;     // 0 = every hit the same velocity, 1 = velocity follows how hard it was hit
};

class TriggerLane
{
public:
    struct Hit { int offset; float velocity; };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        slowAtt = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));    // recent level: rises in ~4 ms ...
        slowRel = 1.0f - std::exp (-1.0f / (0.060f * (float) sr));    // ... and falls in ~60 ms
        scanLen = std::max (8, (int) (0.002 * sr));
        maxBack = std::min (kHist - 1, (int) (0.003 * sr));
        quietRun = std::max (4, (int) (0.0005 * sr));
        reset();
    }
    void reset() { slow = 0.0f; scanning = -1; sinceHit = 1 << 30; peak = 0.0f; std::fill (hist, hist + kHist, 0.0f); hp = 0; }

    // Finds the hits in one block. Returns how many were written to out (max = its size).
    int process (const float* x, int n, const TriggerParams& p, Hit* out, int max)
    {
        int count = 0;
        const float thresh = std::pow (10.0f, p.threshDb / 20.0f);
        const int retrig = (int) (p.retrigMs * 0.001f * (float) sr);
        float blockPeak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::abs (x[i]);
            blockPeak = std::max (blockPeak, a);
            hist[hp] = a;
            hp = (hp + 1) % kHist;
            if (scanning >= 0)
            {
                // measuring the hit just found: its peak decides the velocity
                peak = std::max (peak, a);
                if (++scanning >= scanLen)
                {
                    if (count < max)
                        out[count++] = { std::max (0, onsetOffset), velocityFor (peak, thresh, p) };
                    scanning = -1;
                }
            }
            else if (p.pad >= 0 && sinceHit >= retrig && a > thresh && a > 1.6f * slow + 1e-6f)
            {
                scanning = 0;
                peak = a;
                // The threshold is crossed a little after the hit really starts: walk back to where it was still
                // quiet for half a millisecond (at most 3 ms back)
                int back = 0, quiet = 0;
                while (back < maxBack && quiet < quietRun)
                {
                    ++back;
                    quiet = hist[(hp - 1 - back + 2 * kHist) % kHist] < 0.1f * thresh ? quiet + 1 : 0;
                }
                onsetOffset = i - (back - quiet);   // where it starts in this block (< 0 = in an earlier one)
                sinceHit = 0;
            }
            slow += (a - slow) * (a > slow ? slowAtt : slowRel);
            if (sinceHit < (1 << 30)) ++sinceHit;
        }
        if (scanning >= 0) onsetOffset -= n;   // still measuring: the hit started this many samples back
        level.store (std::max (blockPeak, level.load (std::memory_order_relaxed) * 0.7f), std::memory_order_relaxed);
        return count;
    }

    std::atomic<float> level { 0.0f };   // input peak for the meter (falls back slowly)

private:
    float velocityFor (float pk, float thresh, const TriggerParams& p) const
    {
        // 24 dB above the threshold = full velocity; just above it = soft
        const float db = 20.0f * std::log10 (std::max (pk, 1e-9f) / thresh);
        const float v = std::clamp (0.15f + 0.85f * db / 24.0f, 0.05f, 1.0f);
        return 0.8f + (v - 0.8f) * std::clamp (p.dynamics, 0.0f, 1.0f);
    }

    double sr = 48000.0;
    float slowAtt = 0.0f, slowRel = 0.0f, slow = 0.0f, peak = 0.0f;
    int scanLen = 96, scanning = -1, onsetOffset = 0, sinceHit = 1 << 30, maxBack = 144, quietRun = 24;
    static constexpr int kHist = 512;   // recent |input|, for finding where a hit started
    float hist[kHist] {};
    int hp = 0;
};
} // namespace perc
