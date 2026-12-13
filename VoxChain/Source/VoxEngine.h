#pragma once
// VoxChain DSP engine: plain C++ (no JUCE) so it can be tested standalone (tests/voxtest.cpp).
// Real-time safe: process() never allocates or locks. Zero latency: nothing looks ahead.
// The reverb is PedalForge's (PedalEngine.h), driven through its parameter table.
#include "PedalEngine.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace vox
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;
constexpr double kTwoPiD = 6.283185307179586;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
// JUCE's ballistics constant, so the compressor's Attack/Release feel the same as before
inline float ballistic (float ms, double sr) { return ms < 0.001f ? 0.0f : std::exp (-kTwoPi * 1000.0f / ((float) sr * ms)); }

// RBJ cookbook biquad, transposed direct form II, one per channel
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};
    bool ready = false;   // coefficients set at least once

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    float process (float x, int ch)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
    void set (double b0_, double b1_, double b2_, double a0, double a1_, double a2_)
    {
        b0 = (float) (b0_ / a0); b1 = (float) (b1_ / a0); b2 = (float) (b2_ / a0);
        a1 = (float) (a1_ / a0); a2 = (float) (a2_ / a0);
    }
    void highPass (double f, double q, double sr)
    {
        const double w = kTwoPiD * std::clamp (f, 10.0, 0.45 * sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowPass (double f, double q, double sr)
    {
        const double w = kTwoPiD * std::clamp (f, 10.0, 0.45 * sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double f, double q, double db, double sr)
    {
        const double A = std::pow (10.0, db / 40.0), w = kTwoPiD * std::clamp (f, 10.0, 0.45 * sr) / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void highShelf (double f, double db, double sr)   // shelf slope 1
    {
        const double A = std::pow (10.0, db / 40.0), w = kTwoPiD * std::clamp (f, 10.0, 0.45 * sr) / sr;
        const double c = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
             (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
    }
};

struct Params
{
    float hpf = 80;

    bool compOn = true;
    float compThresh = -18, compRatio = 4, compAttack = 5, compRelease = 120, compMakeup = 4;

    bool eqOn = true;
    float eqMud = 0, eqMudFreq = 300, eqPresence = 0, eqPresFreq = 3000, eqAir = 0;   // dB, Hz

    bool deessOn = true, deessListen = false;
    float deessThresh = -30, deessFreq = 6500, deessRange = 10;   // dB, Hz, dB

    bool delayOn = true;
    float delayMs = 250, delayFeedback = 0.3f, delayTone = 5000, delayMix = 0.15f;

    bool reverbOn = true;
    int reverbType = 0;   // Plate | Room | Hall | Chamber
    float reverbSize = 0.6f, reverbDamping = 0.5f, reverbWidth = 1, reverbMix = 0.2f, reverbPredelay = 20;

    float outputDb = 0;
};

// Written by the audio thread, read (and cleared) by the editor's meters.
struct Meters
{
    std::atomic<float> in { 0 }, out { 0 }, compGr { 0 }, deessGr { 0 };

    static void raise (std::atomic<float>& m, float v) { if (v > m.load (std::memory_order_relaxed)) m.store (v, std::memory_order_relaxed); }
    static float take (std::atomic<float>& m) { return m.exchange (0.0f, std::memory_order_relaxed); }
};

class Engine
{
public:
    Meters meters;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        delayL.prepare ((int) (sr * 2.1) + 8);
        delayR.prepare ((int) (sr * 2.1) + 8);
        reverb.prepare (sr);
        pedal::defaultParams (rv);
        reset();
    }

    void reset()
    {
        hpf.reset(); lastHpf = -1;
        compEnv = 0;
        for (auto* b : { &mud, &pres, &air }) { b->reset(); b->ready = false; }
        mudF = presF = airF = -1;
        dsSplit.reset(); dsDetect.reset(); dsFreq = -1; dsEnv = 0;
        delayL.clear(); delayR.clear(); fbLp[0] = fbLp[1] = 0;
        delaySamples = dFb = dMix = -1;
        reverb.reset(); reverbWasOn = true;
        outGain = makeupGain = -1;
    }

    // L and R are both valid (a mono host channel is copied into R by the caller)
    void process (float* L, float* R, int n, const Params& p)
    {
        float inPeak = 0;
        for (int i = 0; i < n; ++i) inPeak = std::max (inPeak, std::max (std::abs (L[i]), std::abs (R[i])));
        Meters::raise (meters.in, inPeak);

        lowCut (L, R, n, p);
        if (p.compOn) compress (L, R, n, p); else makeupGain = -1;
        if (p.eqOn) eq (L, R, n, p);
        if (p.deessOn) deess (L, R, n, p);
        if (p.delayOn) delay (L, R, n, p); else delaySamples = -1;
        reverbStage (L, R, n, p);
        output (L, R, n, p);
    }

private:
    // per-block parameter glide: a short ramp from the last block's value, so knob moves never click
    struct Ramp
    {
        float from, step;
        Ramp (float& state, float target, int n)
        {
            if (state < 0) state = target;
            from = state; step = (target - state) / (float) std::max (1, n);
            state = target;
        }
        float at (int i) const { return from + step * (float) (i + 1); }
    };

    void lowCut (float* L, float* R, int n, const Params& p)
    {
        if (std::abs (p.hpf - lastHpf) > 0.01f) { hpf.highPass (p.hpf, 0.707, sr); lastHpf = p.hpf; }
        for (int i = 0; i < n; ++i) { L[i] = hpf.process (L[i], 0); R[i] = hpf.process (R[i], 1); }
    }

    // Peak detector + hard knee, like the juce::dsp::Compressor it replaces; both channels share one gain
    // so the voice doesn't wander in the stereo image.
    void compress (float* L, float* R, int n, const Params& p)
    {
        const float at = ballistic (p.compAttack, sr), rl = ballistic (p.compRelease, sr);
        const float thr = dbToGain (p.compThresh), slope = 1.0f / std::max (1.0f, p.compRatio) - 1.0f;
        const Ramp mk (makeupGain, dbToGain (p.compMakeup), n);
        float maxGr = 0;
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (L[i]), std::abs (R[i]));
            compEnv = x + (x > compEnv ? at : rl) * (compEnv - x);
            const float g = compEnv > thr ? std::pow (compEnv / thr, slope) : 1.0f;
            maxGr = std::max (maxGr, 1.0f - g);
            const float m = mk.at (i) * g;
            L[i] *= m; R[i] *= m;
        }
        Meters::raise (meters.compGr, -gainToDb (1.0f - maxGr));
    }

    // Mud (bell), Presence (bell), Air (high shelf at 10 kHz). Coefficients follow the knobs through a short
    // per-block glide; a band at 0 dB is skipped.
    void eq (float* L, float* R, int n, const Params& p)
    {
        struct Band { Biquad& f; float& gain; float& freq; float wantGain, wantFreq; int kind; };
        Band bands[3] { { mud, mudG, mudF, p.eqMud, p.eqMudFreq, 0 },
                        { pres, presG, presF, p.eqPresence, p.eqPresFreq, 1 },
                        { air, airG, airF, p.eqAir, 10000.0f, 2 } };
        const float k = 1.0f - std::exp (-(float) n / (0.03f * (float) sr));   // ~30 ms
        for (auto& b : bands)
        {
            if (b.freq < 0) { b.gain = b.wantGain; b.freq = b.wantFreq; }
            const float g = b.gain + (b.wantGain - b.gain) * k;
            const float f = b.freq * std::pow (b.wantFreq / b.freq, k);
            const bool moved = std::abs (g - b.gain) > 1.0e-4f || std::abs (f - b.freq) > 1.0e-3f || ! b.f.ready;
            b.gain = std::abs (g - b.wantGain) < 1.0e-3f ? b.wantGain : g;
            b.freq = std::abs (f - b.wantFreq) < 1.0e-2f ? b.wantFreq : f;
            if (moved)
            {
                if (b.kind == 0)      b.f.peak (b.freq, 1.0, b.gain, sr);
                else if (b.kind == 1) b.f.peak (b.freq, 0.9, b.gain, sr);
                else                  b.f.highShelf (b.freq, b.gain, sr);
                b.f.ready = true;
            }
            if (std::abs (b.gain) < 1.0e-3f) { b.f.reset(); continue; }
            for (int i = 0; i < n; ++i) { L[i] = b.f.process (L[i], 0); R[i] = b.f.process (R[i], 1); }
        }
    }

    // Split-band de-esser: only the highs above Freq are turned down, and only while the "s" sounds in that
    // band cross Threshold, by up to Range dB. The split is low-pass + (input - low-pass), so with no reduction
    // the two halves add back to exactly the input. Listen plays just the band it is watching.
    void deess (float* L, float* R, int n, const Params& p)
    {
        if (std::abs (p.deessFreq - dsFreq) > 0.5f)
        {
            dsFreq = p.deessFreq;
            dsSplit.lowPass (dsFreq, 0.707, sr);
            dsDetect.highPass (dsFreq * 0.8, 0.707, sr);   // listen a little below the split: catches the whole "s"
        }
        const float at = ballistic (0.3f, sr), rl = ballistic (60.0f, sr);
        float maxGr = 0;
        for (int i = 0; i < n; ++i)
        {
            const float side = std::abs (dsDetect.process (0.5f * (L[i] + R[i]), 0));
            dsEnv = side + (side > dsEnv ? at : rl) * (dsEnv - side);
            const float over = gainToDb (dsEnv) - p.deessThresh;
            const float grDb = std::clamp (over * 0.75f, 0.0f, p.deessRange);
            maxGr = std::max (maxGr, grDb);
            const float g = dbToGain (-grDb);
            const float lowL = dsSplit.process (L[i], 0), lowR = dsSplit.process (R[i], 1);
            if (p.deessListen) { L[i] -= lowL; R[i] -= lowR; }
            else { L[i] = lowL + (L[i] - lowL) * g; R[i] = lowR + (R[i] - lowR) * g; }
        }
        Meters::raise (meters.deessGr, maxGr);
    }

    void delay (float* L, float* R, int n, const Params& p)
    {
        const float target = std::clamp (p.delayMs * 0.001f * (float) sr, 1.0f, (float) sr * 2.0f);
        if (delaySamples < 0) delaySamples = target;
        const float glide = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));   // settles in ~80 ms
        const float a = std::exp (-kTwoPi * p.delayTone / (float) sr);
        const Ramp fb (dFb, p.delayFeedback, n), mx (dMix, p.delayMix, n);
        for (int i = 0; i < n; ++i)
        {
            delaySamples += (target - delaySamples) * glide;
            const float f = fb.at (i), m = mx.at (i);
            float wl = delayL.read (delaySamples), wr = delayR.read (delaySamples);
            wl = (1.0f - a) * wl + a * fbLp[0]; fbLp[0] = wl;   // each repeat a little darker
            wr = (1.0f - a) * wr + a * fbLp[1]; fbLp[1] = wr;
            delayL.push (L[i] + wl * f);
            delayR.push (R[i] + wr * f);
            L[i] += wl * m; R[i] += wr * m;
        }
    }

    void reverbStage (float* L, float* R, int n, const Params& p)
    {
        if (! p.reverbOn) { reverbWasOn = false; return; }
        if (! reverbWasOn) { reverb.reset(); reverbWasOn = true; }   // no stale tail when switched back on

        static const int modes[4] { 1, 2, 4, 3 };   // PedalForge rvMode: Plate, Room, Hall, Chamber
        rv[pedal::pRvMode]     = (float) modes[std::clamp (p.reverbType, 0, 3)];
        rv[pedal::pRvSize]     = p.reverbSize;
        rv[pedal::pRvDecay]    = 0.15f + 0.6f * p.reverbSize;   // one Size knob: bigger room, longer tail
        rv[pedal::pRvTone]     = 1.0f - p.reverbDamping;
        rv[pedal::pRvWidth]    = p.reverbWidth;
        rv[pedal::pRvMix]      = p.reverbMix;
        rv[pedal::pRvPredelay] = p.reverbPredelay;
        rv[pedal::pRvLowCut]   = 180.0f;   // keeps the tail from muddying the voice
        pedal::Context c;
        c.sr = sr; c.p = rv;
        reverb.process (L, R, n, c);
    }

    void output (float* L, float* R, int n, const Params& p)
    {
        const Ramp g (outGain, dbToGain (p.outputDb), n);
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            L[i] *= g.at (i); R[i] *= g.at (i);
            peak = std::max (peak, std::max (std::abs (L[i]), std::abs (R[i])));
        }
        Meters::raise (meters.out, peak);
    }

    double sr = 48000;
    Biquad hpf; float lastHpf = -1;
    float compEnv = 0, makeupGain = -1;
    Biquad mud, pres, air;
    float mudG = 0, mudF = -1, presG = 0, presF = -1, airG = 0, airF = -1;
    Biquad dsSplit, dsDetect; float dsFreq = -1, dsEnv = 0;
    pedal::DelayLine delayL, delayR;
    float fbLp[2] {}, delaySamples = -1, dFb = -1, dMix = -1;
    pedal::Reverb reverb;
    float rv[pedal::kNumParams] {};
    bool reverbWasOn = true;
    float outGain = -1;
};
}
