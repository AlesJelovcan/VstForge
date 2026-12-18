#pragma once
// Choir: six singers per note. Each singer is a glottal pulse (a softened saw, brighter when sung louder) with breath
// that puffs with each vocal-cord cycle, its own slow pitch drift, small cycle-to-cycle wobble (jitter), vibrato that
// comes in late and at its own speed, and its own way into the note: a few ms early or late, sliding up from slightly
// flat, with a breathy start. The singers are summed per side (two half-sections with slightly different voices) and
// shaped by four formant filters, which make the vowel: the Vowel knob morphs Ooh > Oh > Aah > Eh > Ee. Each note
// starts from a neutral, closed mouth and opens into its vowel over the first ~80 ms.
#include "Models.h"

namespace synth
{
struct ChoirVoice
{
    static constexpr int kSingers = 6;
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
    float delay[kSingers] {}, scoop[kSingers] {}, vibDelay[kSingers] {}, jit[kSingers] {}, amp[kSingers] {};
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
        static const float spread[kSingers] { -1.0f, 0.1f, 0.9f, -0.5f, 0.6f, -0.1f };
        static const float place[kSingers] { -0.9f, -0.55f, -0.2f, 0.2f, 0.55f, 0.9f };
        for (int i = 0; i < kSingers; ++i)
        {
            detune[i] = spread[i] + 0.25f * rng.bipolar();
            pan[i] = place[i];
            drift[i] = 0.0f;
            src[i].phase = rng.unipolar();
            vibPhase[i] = rng.unipolar();
            vibRate[i] = 4.4f + 1.3f * rng.unipolar();
            vibDelay[i] = 0.15f + 0.35f * rng.unipolar();
            delay[i] = 0.035f * rng.unipolar();               // nobody comes in exactly together
            scoop[i] = -(15.0f + 45.0f * rng.unipolar());      // ... and most slide up into the pitch
            jit[i] = 0.0f;
            amp[i] = 0.0f;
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

        // ---- vowel: morph between neighbours in the table; the note opens into it from a neutral, closed mouth
        const float open = clamp01 (age / 0.08f);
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
            static const float neutral[kFormants] { 350.0f, 1100.0f, 2500.0f, 3300.0f };   // a closed "mm" / schwa
            float freq = lerp (neutral[f], lerp (a.f[f], b.f[f], t), 0.35f + 0.65f * open) * shift;
            if (f == 0) freq = std::max (freq, f0 * 1.1f);   // singers open up the first formant on high notes
            const float bw = lerp (a.bw[f], b.bw[f], t) * shift * 2.2f;   // many singers blur the formants: wider bands
            const float q = freq / bw;
            formL[f].set (freq * 0.985f, q, sr);   // two half-sections with slightly different voices
            formR[f].set (freq * 1.02f, q, sr);
            fgain[f] = dbToGain (lerp (a.db[f], b.db[f], t)) / q * trim;   // band-pass peak is q: normalise it
        }

        // ---- singers
        const float spreadCents = lerp (2.0f, 22.0f, k[2]);
        const float vibDepth = k[3] * 30.0f + c.mod * 30.0f;
        // louder singing = brighter voice (more of the upper harmonics)
        const float tiltHz = lerp (700.0f, 5000.0f, k[4]) * (0.7f + 0.6f * velocity);
        float gl[kSingers], gr[kSingers], start[kSingers];
        for (int i = 0; i < kSingers; ++i)
        {
            drift[i] += (rng.bipolar() - drift[i]) * 0.02f;   // slow wander, nobody holds a pitch perfectly
            jit[i] = 0.6f * jit[i] + 0.4f * rng.bipolar();    // small, fast cycle-to-cycle wobble (jitter)
            vibPhase[i] += vibRate[i] * (1.0f + 0.05f * drift[i]) * blockSec;
            if (vibPhase[i] >= 1.0f) vibPhase[i] -= 1.0f;
            const float sung = age - delay[i];
            const float vibFade = clamp01 ((sung - vibDelay[i]) / 0.5f);
            const float scoopNow = scoop[i] * std::exp (-std::max (0.0f, sung) / 0.06f);
            const float cents = detune[i] * spreadCents + drift[i] * spreadCents * 0.5f + jit[i] * 4.0f + scoopNow
                              + vibDepth * vibFade * std::sin (kTwoPi * vibPhase[i]);
            src[i].setFreq (f0 * c.pitchMul * std::exp2 (cents / 1200.0f), sr);
            tilt[i].set (tiltHz, sr);
            const float p = clamp01 ((pan[i] * k[5] + 1.0f) * 0.5f);
            gl[i] = std::cos (p * kPi * 0.5f);
            gr[i] = std::sin (p * kPi * 0.5f);
            start[i] = amp[i];
            amp[i] = sung <= 0.0f ? 0.0f : std::min (1.0f, amp[i] + blockSec / 0.06f) * (1.0f + 0.03f * rng.bipolar());
        }
        const float breath = k[1] * 0.6f;
        const float norm = (0.45f + 0.55f * velocity) * 0.25f * 0.7071f;   // twice the singers of before: same level
        const float onsetBreath = 0.25f * (1.0f - open);   // an "h" at the start of each note

        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            const float ramp = (float) i / (float) n;
            for (int s = 0; s < kSingers; ++s)
            {
                // breath puffs while the vocal cords are open (the first part of each cycle)
                const float puff = src[s].phase < 0.55f ? 1.0f : 0.35f;
                const float a = start[s] + (amp[s] - start[s]) * ramp;
                const float x = (tilt[s].lowpass (src[s].tick()) + rng.bipolar() * (breath * puff + onsetBreath)) * a;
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
