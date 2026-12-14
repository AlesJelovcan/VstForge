#pragma once
// Organ: tonewheel drawbar organ. Each note is nine sine "drawbars" (16' to 1'), plus a decaying
// percussion tone and a key click. Not velocity sensitive, like the real thing.
// The drive and the rotating speaker work on the whole organ sound (OrganBus), not per note.
#include "Models.h"

namespace synth
{
struct OrganVoice
{
    static constexpr int kBars = 9;
    // footages 16', 5 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1' as multiples of the note
    static constexpr float kRatio[kBars] { 0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f };

    SineOsc osc[kBars];
    float freq[kBars] {};
    Smoothed level[kBars];
    SineOsc percOsc;
    float percFreq = 0.0f, percEnv = 0.0f, percDecay = 0.0f;
    float clickEnv = 0.0f, clickDecay = 0.0f;
    OnePole clickHp;
    Rng rng;

    // drawbar registration from the three knobs: Low (16', 5 1/3'), Body (8', 4'), Top (the rest)
    static void registration (const float* k, float* out)
    {
        static const float top[5] { 0.8f, 0.7f, 0.45f, 0.4f, 0.55f };
        out[0] = k[0]; out[1] = 0.7f * k[0];
        out[2] = k[1]; out[3] = 0.8f * k[1];
        for (int i = 0; i < 5; ++i) out[4 + i] = top[i] * k[2];
    }

    void start (const NoteStart& s)
    {
        rng.seed (s.seed);
        const float f0 = noteToHz ((float) s.note);
        float lv[kBars];
        registration (s.knobs, lv);
        for (int b = 0; b < kBars; ++b)
        {
            float f = f0 * kRatio[b];
            // the tonewheels run out at both ends: those bars fold back by an octave
            while (f > 5900.0f) f *= 0.5f;
            while (f < 32.0f) f *= 2.0f;
            freq[b] = f;
            osc[b].reset (kTwoPi * rng.unipolar());   // wheels spin freely, so phases are random
            level[b].v = lv[b];
        }
        percFreq = f0 * 2.0f;
        percOsc.reset();
        percEnv = s.knobs[3];
        percDecay = t60Coef (0.9f, s.sr);
        clickEnv = 0.12f;
        clickDecay = t60Coef (0.006f, s.sr);
        clickHp.set (1500.0f, s.sr);
        clickHp.z = 0.0f;
    }

    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        float target[kBars], lv[kBars];
        registration (c.knobs, target);
        float energy = 0.0f;
        for (int b = 0; b < kBars; ++b)
        {
            lv[b] = level[b].next (target[b], 0.3f);
            energy += lv[b] * lv[b];
            osc[b].setFreq (freq[b] * c.pitchMul, c.sr);
        }
        percOsc.setFreq (percFreq * c.pitchMul, c.sr);
        // more drawbars do get louder, but only gently
        const float norm = 0.32f / std::sqrt (0.35f + energy);

        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int b = 0; b < kBars; ++b)
                x += osc[b].tick() * lv[b];
            x = x * norm + percOsc.tick() * percEnv * 0.3f;
            percEnv *= percDecay;
            x += clickHp.highpass (rng.bipolar() * clickEnv);
            clickEnv *= clickDecay;
            L[i] = R[i] = x * 0.2f;   // brings the organ in line with the other models before the drive
        }
        return true;   // sustains until the key is released
    }
};

// Drive + rotating speaker for the summed organ voices
class OrganBus
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        split.set (800.0f, sr);
        hpL.set (800.0f, sr);
        hpR.set (800.0f, sr);
        for (auto& v : delay) v = 0.0f;
        pos = 0;
    }

    // k = the organ's knobs (Drive = k[4], Rotor = k[5]); mod wheel up = fast rotor
    void process (float* L, float* R, int n, const float* k, float mod)
    {
        // ---- drive: level stays about the same while the sound gets grittier
        const float drive = k[4];
        if (drive > 0.02f)
        {
            const float pre = 1.0f + 14.0f * drive * drive;
            const float comp = 0.1f / std::tanh (0.1f * pre);   // unity at a typical playing level
            for (int i = 0; i < n; ++i)
            {
                L[i] = std::tanh (L[i] * pre) * comp;
                R[i] = std::tanh (R[i] * pre) * comp;
            }
        }

        // ---- rotor: off at 0, slow up to 60 %, fast above (or with the mod wheel)
        const float rotor = k[5];
        const bool on = rotor > 0.02f;
        const bool fast = rotor >= 0.6f || mod > 0.5f;
        const float hornTarget = fast ? 6.75f : 0.83f;
        const float drumTarget = fast ? 5.8f : 0.7f;
        // the horn speeds up quickly, the heavy drum takes seconds: that lag is the sound
        const float blockSec = (float) n / sr;
        hornRate += (hornTarget - hornRate) * std::min (1.0f, blockSec / 0.7f);
        drumRate += (drumTarget - drumRate) * std::min (1.0f, blockSec / 3.0f);
        const float mixTarget = on ? 1.0f : 0.0f;

        const float maxDelay = 0.0022f * sr;
        for (int i = 0; i < n; ++i)
        {
            mix += (mixTarget - mix) * 0.0005f;
            if (mix < 1.0e-4f && ! on)
                continue;

            const float dry = 0.5f * (L[i] + R[i]);
            delay[pos] = dry;

            hornPhase += hornRate / sr; if (hornPhase >= 1.0f) hornPhase -= 1.0f;
            drumPhase += drumRate / sr; if (drumPhase >= 1.0f) drumPhase -= 1.0f;
            const float hs = std::sin (kTwoPi * hornPhase), hc = std::cos (kTwoPi * hornPhase);
            const float ds = std::sin (kTwoPi * drumPhase), dc = std::cos (kTwoPi * drumPhase);

            // horn: pitch wobble (Doppler) + loudness; two mics 90 degrees apart give the stereo swirl
            const float hornL = read (maxDelay * (0.55f + 0.3f * hs)) * (1.0f + 0.45f * hs);
            const float hornR = read (maxDelay * (0.55f + 0.3f * hc)) * (1.0f + 0.45f * hc);
            const float hl = hornL - hpL.lowpass (hornL);
            const float hr = hornR - hpR.lowpass (hornR);
            // drum: mostly loudness
            const float low = split.lowpass (dry);
            const float dl = low * (1.0f + 0.25f * ds);
            const float dr = low * (1.0f + 0.25f * dc);

            L[i] = lerp (L[i], hl + dl, mix);
            R[i] = lerp (R[i], hr + dr, mix);
            pos = (pos + 1) & (kDelay - 1);
        }
    }

private:
    float read (float d)
    {
        const float rp = (float) pos - d + (float) kDelay;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const float a = delay[i0 & (kDelay - 1)], b = delay[(i0 + 1) & (kDelay - 1)];
        return a + (b - a) * fr;
    }

    static constexpr int kDelay = 2048;   // power of two; enough for 2.2 ms at 192 kHz
    float delay[kDelay] {};
    int pos = 0;
    float sr = 48000.0f, hornRate = 0.83f, drumRate = 0.7f, hornPhase = 0.0f, drumPhase = 0.25f, mix = 0.0f;
    OnePole split, hpL, hpR;
};
} // namespace synth
