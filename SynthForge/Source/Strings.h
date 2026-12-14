#pragma once
// Strings: a section rather than one player. Each note is five slightly detuned bowed "players" (band-limited
// saws) spread across the stereo field, each with its own vibrato that fades in after the note starts,
// plus bow noise and an optional octave-below layer (cellos). One low-pass per side sets the brightness.
#include "Models.h"

namespace synth
{
struct StringsVoice
{
    static constexpr int kPlayers = 5;
    static constexpr int kLow = 2;   // octave-below players

    SawOsc saw[kPlayers + kLow];
    float baseFreq[kPlayers + kLow] {}, detune[kPlayers + kLow] {}, pan[kPlayers + kLow] {};
    float vibPhase[kPlayers + kLow] {}, vibRate[kPlayers + kLow] {};
    Svf filterL, filterR, bowL, bowR;
    Smoothed cutoffS;
    float f0 = 261.6f, velocity = 0.8f, age = 0.0f, bowEnv = 0.0f, bowDecay = 0.0f;
    Rng rng;

    void start (const NoteStart& s)
    {
        rng.seed (s.seed);
        f0 = noteToHz ((float) s.note);
        velocity = s.velocity;
        age = 0.0f;
        static const float spread[kPlayers] { -1.0f, -0.45f, 0.1f, 0.55f, 0.95f };
        static const float place[kPlayers] { -0.8f, 0.3f, -0.25f, 0.75f, 0.0f };
        for (int i = 0; i < kPlayers + kLow; ++i)
        {
            const bool low = i >= kPlayers;
            baseFreq[i] = low ? f0 * 0.5f : f0;
            detune[i] = low ? (i == kPlayers ? -0.4f : 0.5f) : spread[i];
            detune[i] += 0.15f * rng.bipolar();
            pan[i] = low ? (i == kPlayers ? -0.3f : 0.3f) : place[i];
            saw[i].phase = rng.unipolar();
            vibPhase[i] = rng.unipolar();
            vibRate[i] = 4.8f + 1.0f * rng.unipolar();
        }
        filterL.reset(); filterR.reset(); bowL.reset(); bowR.reset();
        cutoffS.v = cutoffFor (s.knobs[0]);
        bowEnv = 1.0f;
        bowDecay = t60Coef (0.5f, s.sr);
    }

    float cutoffFor (float bright) const
    {
        return std::min (18000.0f, f0 * lerp (2.5f, 14.0f, bright) * (0.6f + 0.6f * velocity) + 400.0f);
    }

    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        const float* k = c.knobs;
        const float sr = c.sr;
        const float spreadCents = lerp (1.0f, 18.0f, k[1]);
        const float vibFade = clamp01 ((age - 0.15f) / 0.5f);   // players settle in before they vibrate
        const float vibCents = (k[2] * 22.0f + c.mod * 30.0f) * vibFade;
        const float width = k[5];
        const float lowLevel = k[4];
        const float blockSec = (float) n / sr;
        age += blockSec;

        float gl[kPlayers + kLow], gr[kPlayers + kLow];
        for (int i = 0; i < kPlayers + kLow; ++i)
        {
            vibPhase[i] += vibRate[i] * blockSec;
            if (vibPhase[i] >= 1.0f) vibPhase[i] -= 1.0f;
            const float cents = detune[i] * spreadCents + vibCents * std::sin (kTwoPi * vibPhase[i]);
            saw[i].setFreq (baseFreq[i] * c.pitchMul * std::exp2 (cents / 1200.0f), sr);
            const float p = clamp01 ((pan[i] * width + 1.0f) * 0.5f);
            const float lvl = i >= kPlayers ? lowLevel * 0.8f : 1.0f;
            gl[i] = std::cos (p * kPi * 0.5f) * lvl;
            gr[i] = std::sin (p * kPi * 0.5f) * lvl;
        }

        const float cutoff = cutoffS.next (cutoffFor (k[0]), 0.3f);
        filterL.set (cutoff, 0.8f, sr);
        filterR.set (cutoff * 1.03f, 0.8f, sr);
        bowL.set (std::min (cutoff * 0.8f, 9000.0f), 1.5f, sr);
        bowR.set (std::min (cutoff * 0.9f, 9000.0f), 1.5f, sr);
        const float bowAmt = k[3] * 0.5f;
        const float norm = (0.4f + 0.6f * velocity) * 0.05f;

        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int p = 0; p < kPlayers + kLow; ++p)
            {
                const float x = saw[p].tick();
                l += x * gl[p];
                r += x * gr[p];
            }
            // bow noise: a scrape at the start that settles to a little rosin under the tone
            const float bow = bowAmt * (0.25f + 0.75f * bowEnv);
            bowEnv *= bowDecay;
            bowL.tick (rng.bipolar() * bow);
            bowR.tick (rng.bipolar() * bow);
            filterL.tick (l * norm);
            filterR.tick (r * norm);
            L[i] = filterL.lp + bowL.bp * 0.25f;
            R[i] = filterR.lp + bowR.bp * 0.25f;
        }
        return true;
    }
};
} // namespace synth
