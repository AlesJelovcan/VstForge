#pragma once
// Piano: additive model of struck strings.
// Each note is two slightly detuned strings, each a set of stretched (inharmonic) partials whose strength
// depends on where the hammer hits and how hard; every partial dies away in two stages (the quick "prompt"
// sound, then the long aftersound), the high ones faster, the low notes slower. A short noise burst is the hammer.
#include "Models.h"

namespace synth
{
struct PianoVoice
{
    static constexpr int kPartials = 16;
    static constexpr int kStrings = 2;

    SineOsc osc[kStrings][kPartials];
    float freq[kStrings][kPartials] {};
    float amp[kPartials] {}, e1[kPartials] {}, e2[kPartials] {}, d1[kPartials] {}, d2[kPartials] {};
    int numPartials = 0;
    float gainL = 0.7f, gainR = 0.7f, velocity = 0.8f;
    float hammerEnv = 0.0f, hammerDecay = 0.0f;
    Svf hammerFilter;
    OnePole toneL, toneR;
    Rng rng;

    void start (const NoteStart& s)
    {
        const float* k = s.knobs;
        const float sr = s.sr, v = s.velocity;
        velocity = v;
        rng.seed (s.seed);

        const float f0 = noteToHz ((float) s.note);
        const float B = std::min (0.02f, 0.00012f * std::exp2 (((float) s.note - 21.0f) / 17.0f));   // string stiffness
        const float roll = lerp (2.4f, 1.0f, clamp01 (0.55f * k[0] + 0.6f * v - 0.1f));            // harder = brighter
        const float strikePos = 1.0f / 7.5f;
        const float detuneCents = lerp (0.2f, 22.0f, k[3] * k[3]);

        float T = std::clamp (18.0f * std::exp2 (-((float) s.note - 21.0f) / 15.0f), 0.6f, 22.0f);
        T *= std::exp2 ((k[2] - 0.5f) * 2.5f);

        numPartials = 0;
        float energy = 0.0f;
        for (int p = 0; p < kPartials; ++p)
        {
            const float n = (float) (p + 1);
            const float fn = n * f0 * std::sqrt (1.0f + B * n * n);
            if (fn * std::exp2 (detuneCents / 1200.0f) > 0.45f * sr)
                break;
            amp[p] = (0.35f + 0.65f * std::fabs (std::sin (kPi * n * strikePos))) / std::pow (n, roll);
            energy += amp[p] * amp[p];

            const float Tn = T / (1.0f + 0.35f * (n - 1.0f) + 0.02f * (n - 1.0f) * (n - 1.0f));
            e1[p] = 0.6f; d1[p] = t60Coef (Tn * 0.2f, sr);   // prompt sound
            e2[p] = 0.4f; d2[p] = t60Coef (Tn, sr);          // aftersound

            freq[0][p] = fn * (1.0f + 0.0004f * rng.bipolar());
            freq[1][p] = fn * std::exp2 (detuneCents / 1200.0f) * (1.0f + 0.0004f * rng.bipolar());
            for (int st = 0; st < kStrings; ++st)
                osc[st][p].reset (kTwoPi * rng.unipolar());
            ++numPartials;
        }
        const float norm = (0.08f + 0.92f * std::pow (v, 1.7f)) / std::sqrt (std::max (1.0e-6f, energy)) * 0.5f;
        for (int p = 0; p < numPartials; ++p)
            amp[p] *= norm;

        // low notes left, high notes right, like sitting at the keyboard
        const float pan = std::clamp (((float) s.note - 64.0f) / 40.0f, -1.0f, 1.0f) * 0.8f * k[5];
        gainL = std::cos ((pan + 1.0f) * kPi * 0.25f);
        gainR = std::sin ((pan + 1.0f) * kPi * 0.25f);

        hammerEnv = k[4] * v * 0.5f;
        hammerDecay = t60Coef (0.035f, sr);
        hammerFilter.reset();
        hammerFilter.set (std::clamp (f0 * 3.0f, 300.0f, 5000.0f), 1.2f, sr);
        toneL.z = toneR.z = 0.0f;
    }

    // writes n samples into L/R (n <= 64); returns false once the note has died away
    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        const float* k = c.knobs;
        const float cutoff = lerp (1500.0f, 16000.0f, k[1]) * (0.5f + 0.7f * velocity);
        toneL.set (cutoff, c.sr);
        toneR.set (cutoff * 1.08f, c.sr);   // a hair of stereo difference

        float a[64] {}, b[64] {};
        float loudest = 0.0f;
        for (int p = 0; p < numPartials; ++p)
        {
            auto& o1 = osc[0][p];
            auto& o2 = osc[1][p];
            o1.setFreq (freq[0][p] * c.pitchMul, c.sr);
            o2.setFreq (freq[1][p] * c.pitchMul, c.sr);
            float x1 = e1[p], x2 = e2[p];
            const float g = amp[p], k1 = d1[p], k2 = d2[p];
            for (int i = 0; i < n; ++i)
            {
                const float e = (x1 + x2) * g;
                a[i] += o1.tick() * e;
                b[i] += o2.tick() * e;
                x1 *= k1; x2 *= k2;
            }
            e1[p] = x1; e2[p] = x2;
            loudest = std::max (loudest, (x1 + x2) * g);
        }

        for (int i = 0; i < n; ++i)
        {
            hammerFilter.tick (rng.bipolar() * hammerEnv);
            hammerEnv *= hammerDecay;
            const float h = hammerFilter.bp;
            // the two strings spread a little across the stereo field
            L[i] = toneL.lowpass ((a[i] * 0.6f + b[i] * 0.4f + h)) * gainL;
            R[i] = toneR.lowpass ((a[i] * 0.4f + b[i] * 0.6f + h)) * gainR;
        }
        return loudest > 2.0e-5f || hammerEnv > 1.0e-5f;
    }
};
} // namespace synth
