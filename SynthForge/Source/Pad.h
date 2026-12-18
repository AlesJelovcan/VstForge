#pragma once
// Pad: a warm, slowly moving synth pad.
// Each note is six detuned band-limited saws (three per side) and a pulse whose width drifts (the difference of two
// saws whose distance moves), through one low-pass per side. Sweep opens the filter slowly after the note starts,
// Motion lets the cutoff and the pulse width wander (each note at its own slow rate), Air adds breathy noise on top,
// Width spreads the saws across the stereo field.
#include "Models.h"

namespace synth
{
struct PadVoice
{
    static constexpr int kSaws = 6;

    SawOsc saw[kSaws];
    SawOsc pulseA, pulseB;
    float detune[kSaws] {}, pan[kSaws] {};
    Svf filterL, filterR, airL, airR;
    float f0 = 261.6f, velocity = 0.8f, age = 0.0f, lfoPhase = 0.0f, lfoRate = 0.2f, lfo2Phase = 0.0f;
    Rng rng;

    void start (const NoteStart& s)
    {
        rng.seed (s.seed);
        f0 = noteToHz ((float) s.note);
        velocity = s.velocity;
        age = 0.0f;
        static const float spread[kSaws] { -1.0f, -0.35f, 0.3f, -0.7f, 0.05f, 0.85f };
        static const float place[kSaws] { -1.0f, -0.6f, -0.2f, 0.2f, 0.6f, 1.0f };
        for (int i = 0; i < kSaws; ++i)
        {
            detune[i] = spread[i] + 0.12f * rng.bipolar();
            pan[i] = place[i];
            saw[i].phase = rng.unipolar();
        }
        pulseA.phase = rng.unipolar();
        pulseB.phase = pulseA.phase + 0.5f;
        lfoPhase = rng.unipolar();
        lfo2Phase = rng.unipolar();
        lfoRate = 0.08f + 0.22f * rng.unipolar();
        filterL.reset(); filterR.reset(); airL.reset(); airR.reset();
    }

    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        const float* k = c.knobs;
        const float sr = c.sr;
        const float blockSec = (float) n / sr;
        age += blockSec;
        lfoPhase += lfoRate * blockSec;          if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        lfo2Phase += lfoRate * 1.37f * blockSec; if (lfo2Phase >= 1.0f) lfo2Phase -= 1.0f;
        const float lfo = std::sin (kTwoPi * lfoPhase), lfo2 = std::sin (kTwoPi * lfo2Phase);

        const float cents = lerp (2.0f, 28.0f, k[2]);
        for (int i = 0; i < kSaws; ++i)
            saw[i].setFreq (f0 * c.pitchMul * std::exp2 (detune[i] * cents / 1200.0f), sr);
        // the pulse's width wanders with Motion: move the second saw against the first
        const float motion = k[1] + 0.5f * c.mod;
        pulseA.setFreq (f0 * c.pitchMul, sr);
        pulseB.setFreq (f0 * c.pitchMul, sr);
        pulseB.phase = pulseA.phase + 0.5f + 0.35f * motion * lfo2;
        pulseB.phase -= std::floor (pulseB.phase);

        // Sweep: the filter opens over a few seconds after the note starts
        const float sweepSec = lerp (0.05f, 6.0f, k[4] * k[4]);
        const float open = clamp01 (age / sweepSec);
        const float bright = k[0];
        float cutoff = f0 * lerp (1.5f, 18.0f, bright * bright) * (0.25f + 0.75f * open * open) + 250.0f;
        cutoff *= std::exp2 (motion * 1.2f * lfo);
        cutoff = std::clamp (cutoff, 80.0f, 16000.0f);
        filterL.set (cutoff, 0.9f, sr);
        filterR.set (cutoff * 1.04f, 0.9f, sr);
        airL.set (lerp (5000.0f, 9000.0f, bright), 0.7f, sr);
        airR.set (lerp (5200.0f, 9300.0f, bright), 0.7f, sr);

        const float width = k[5];
        float gl[kSaws], gr[kSaws];
        for (int i = 0; i < kSaws; ++i)
        {
            const float p = clamp01 ((pan[i] * width + 1.0f) * 0.5f);
            gl[i] = std::cos (p * kPi * 0.5f);
            gr[i] = std::sin (p * kPi * 0.5f);
        }
        const float air = k[3] * k[3] * 0.6f;
        const float lvl = 0.2f * (0.55f + 0.45f * velocity);
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int s = 0; s < kSaws; ++s)
            {
                const float x = saw[s].tick();
                l += x * gl[s]; r += x * gr[s];
            }
            const float pulse = (pulseA.tick() - pulseB.tick()) * 0.5f;
            l += pulse; r += pulse;
            filterL.tick (l);
            filterR.tick (r);
            airL.tick (rng.bipolar());
            airR.tick (rng.bipolar());
            L[i] = (filterL.lp + airL.bp * air) * lvl;
            R[i] = (filterR.lp + airR.bp * air) * lvl;
        }
        return true;   // the shared envelope ends the note
    }
};
} // namespace synth
