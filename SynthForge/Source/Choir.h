#pragma once
// Choir: three singers per note. Each singer is a glottal pulse (a softened saw) with breath noise,
// its own slow pitch drift and vibrato. The singers are summed per side and shaped by four formant
// filters, which make the vowel: the Vowel knob morphs Ooh > Oh > Aah > Eh > Ee.
#include "Models.h"

namespace synth
{
struct ChoirVoice
{
    static constexpr int kSingers = 3;
    static constexpr int kFormants = 4;
    static constexpr int kVowels = 5;
    // frequency (Hz), bandwidth (Hz), level (dB) of the formants, for an average adult voice
    struct Vowel { float f[kFormants], bw[kFormants], db[kFormants]; };
    static constexpr Vowel kTable[kVowels] {
        { { 330, 700, 2700, 3300 }, { 70, 90, 120, 130 }, { 0, -16, -35, -40 } },   // Ooh
        { { 450, 800, 2830, 3300 }, { 80, 90, 120, 130 }, { 0,  -9, -24, -28 } },   // Oh
        { { 750, 1200, 2600, 3300 }, { 90, 100, 120, 130 }, { 0,  -6, -18, -22 } },  // Aah
        { { 450, 1900, 2550, 3300 }, { 70, 100, 120, 130 }, { 0, -14, -14, -20 } },  // Eh
        { { 300, 2250, 2950, 3500 }, { 60, 100, 120, 130 }, { 0, -20, -24, -28 } },  // Ee
    };

    SawOsc src[kSingers];
    OnePole tilt[kSingers];
    float detune[kSingers] {}, pan[kSingers] {}, drift[kSingers] {}, vibPhase[kSingers] {}, vibRate[kSingers] {};
    Svf formL[kFormants], formR[kFormants];
    float f0 = 261.6f, note = 60.0f, velocity = 0.8f, age = 0.0f;
    Rng rng;

    void start (const NoteStart& s)
    {
        rng.seed (s.seed);
        note = (float) s.note;
        f0 = noteToHz (note);
        velocity = s.velocity;
        age = 0.0f;
        static const float spread[kSingers] { -1.0f, 0.1f, 0.9f };
        static const float place[kSingers] { -0.7f, 0.1f, 0.7f };
        for (int i = 0; i < kSingers; ++i)
        {
            detune[i] = spread[i] + 0.2f * rng.bipolar();
            pan[i] = place[i];
            drift[i] = 0.0f;
            src[i].phase = rng.unipolar();
            vibPhase[i] = rng.unipolar();
            vibRate[i] = 4.6f + rng.unipolar();
            tilt[i].z = 0.0f;
        }
        for (int f = 0; f < kFormants; ++f) { formL[f].reset(); formR[f].reset(); }
    }

    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        const float* k = c.knobs;
        const float sr = c.sr;
        const float blockSec = (float) n / sr;
        age += blockSec;

        // ---- vowel: morph between neighbours in the table
        const float pos = clamp01 (k[0]) * (float) (kVowels - 1);
        const int v0 = std::min ((int) pos, kVowels - 2);
        const float t = pos - (float) v0;
        const float shift = std::exp2 ((note - 60.0f) / 12.0f * 0.12f);   // higher voices, slightly higher formants
        // measured trims so every vowel sings at the same loudness (open vowels fall between harmonics)
        static const float trimDb[kVowels] { -1.0f, -0.5f, 4.0f, 0.5f, -1.5f };
        const float trim = dbToGain (lerp (trimDb[v0], trimDb[v0 + 1], t));
        float fgain[kFormants];
        for (int f = 0; f < kFormants; ++f)
        {
            const auto& a = kTable[v0];
            const auto& b = kTable[v0 + 1];
            float freq = lerp (a.f[f], b.f[f], t) * shift;
            if (f == 0) freq = std::max (freq, f0 * 1.1f);   // singers open up the first formant on high notes
            const float bw = lerp (a.bw[f], b.bw[f], t) * shift * 2.2f;   // many singers blur the formants: wider bands
            const float q = freq / bw;
            formL[f].set (freq, q, sr);
            formR[f].set (freq * 1.01f, q, sr);
            fgain[f] = dbToGain (lerp (a.db[f], b.db[f], t)) / q * trim;   // band-pass peak is q: normalise it
        }

        // ---- singers
        const float spreadCents = lerp (2.0f, 22.0f, k[2]);
        const float vibFade = clamp01 ((age - 0.1f) / 0.4f);
        const float vibCents = (k[3] * 30.0f + c.mod * 30.0f) * vibFade;
        const float tiltHz = lerp (700.0f, 5000.0f, k[4]);
        float gl[kSingers], gr[kSingers];
        for (int i = 0; i < kSingers; ++i)
        {
            drift[i] += (rng.bipolar() - drift[i]) * 0.02f;   // slow wander, nobody holds a pitch perfectly
            vibPhase[i] += vibRate[i] * blockSec;
            if (vibPhase[i] >= 1.0f) vibPhase[i] -= 1.0f;
            const float cents = detune[i] * spreadCents + drift[i] * spreadCents * 0.5f
                              + vibCents * std::sin (kTwoPi * vibPhase[i]);
            src[i].setFreq (f0 * c.pitchMul * std::exp2 (cents / 1200.0f), sr);
            tilt[i].set (tiltHz, sr);
            const float p = clamp01 ((pan[i] * k[5] + 1.0f) * 0.5f);
            gl[i] = std::cos (p * kPi * 0.5f);
            gr[i] = std::sin (p * kPi * 0.5f);
        }
        const float breath = k[1] * 0.6f;
        const float norm = (0.45f + 0.55f * velocity) * 0.25f;

        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int s = 0; s < kSingers; ++s)
            {
                const float x = tilt[s].lowpass (src[s].tick()) + rng.bipolar() * breath;
                l += x * gl[s];
                r += x * gr[s];
            }
            float ol = 0.0f, orr = 0.0f;
            for (int f = 0; f < kFormants; ++f)
            {
                formL[f].tick (l);
                formR[f].tick (r);
                ol += formL[f].bp * fgain[f];
                orr += formR[f].bp * fgain[f];
            }
            L[i] = ol * norm;
            R[i] = orr * norm;
        }
        return true;
    }
};
} // namespace synth
