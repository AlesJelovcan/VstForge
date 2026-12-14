#pragma once
// Small DSP building blocks shared by the instrument models. Plain C++, real-time safe (no allocation).
#include <cmath>
#include <cstdint>
#include <algorithm>
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
 #include <xmmintrin.h>
#endif

namespace synth
{
// Decaying envelopes and filters reach denormal numbers, which are ~10x slower on most CPUs.
// Flush them to zero for the duration of a render call (hosts usually do this too; this makes it certain).
struct ScopedFlushDenormals
{
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
    unsigned int saved = _mm_getcsr();
    ScopedFlushDenormals() { _mm_setcsr (saved | 0x8040); }   // FTZ + DAZ
    ~ScopedFlushDenormals() { _mm_setcsr (saved); }
#elif defined(__aarch64__)
    uint64_t saved = 0;
    ScopedFlushDenormals()
    {
        asm volatile ("mrs %0, fpcr" : "=r"(saved));
        asm volatile ("msr fpcr, %0" :: "r"(saved | (1ull << 24)));
    }
    ~ScopedFlushDenormals() { asm volatile ("msr fpcr, %0" :: "r"(saved)); }
#endif
};

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float noteToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01 (float x) { return std::clamp (x, 0.0f, 1.0f); }
// per-sample multiplier that falls by 60 dB in `seconds`
inline float t60Coef (float seconds, float sr) { return std::exp (-6.9077553f / std::max (1.0e-4f, seconds * sr)); }

// xorshift: cheap, deterministic noise per voice
struct Rng
{
    uint32_t s = 0x9e3779b9u;
    void seed (uint32_t v) { s = v ? v : 0x9e3779b9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bipolar() { return (float) (int32_t) next() * (1.0f / 2147483648.0f); }
    float unipolar() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
};

// Sine by rotating a unit vector: one complex multiply per sample instead of a sin() call.
// Frequency can change per block (setFreq); the radius is re-normalised per block against drift.
struct SineOsc
{
    float c = 1.0f, s = 0.0f, cw = 1.0f, sw = 0.0f;
    void reset (float phase = 0.0f) { c = std::cos (phase); s = std::sin (phase); }
    void setFreq (float hz, float sr)
    {
        const float w = kTwoPi * std::min (hz, 0.49f * sr) / sr;
        cw = std::cos (w); sw = std::sin (w);
        const float r = 1.0f / std::sqrt (c * c + s * s);
        c *= r; s *= r;
    }
    float tick()
    {
        const float nc = c * cw - s * sw;
        s = c * sw + s * cw;
        c = nc;
        return s;
    }
};

// Band-limited sawtooth (polyBLEP), -1..1
struct SawOsc
{
    float phase = 0.0f, inc = 0.0f;
    void setFreq (float hz, float sr) { inc = std::min (hz / sr, 0.45f); }
    static float blep (float t, float dt)
    {
        if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    float tick()
    {
        const float out = 2.0f * phase - 1.0f - blep (phase, inc);
        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;
        return out;
    }
};

// Topology-preserving state-variable filter (Simper). One instance gives low, band and high outputs.
struct Svf
{
    float g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
    float lp = 0.0f, bp = 0.0f, hp = 0.0f;
    void set (float hz, float q, float sr)
    {
        g = std::tan (kPi * std::clamp (hz, 10.0f, 0.45f * sr) / sr);
        k = 1.0f / std::max (0.1f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0.0f; }
    void tick (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct OnePole
{
    float a = 0.0f, z = 0.0f;
    void set (float hz, float sr) { a = std::exp (-kTwoPi * std::min (hz, 0.45f * sr) / sr); }
    float lowpass (float x) { z = x + a * (z - x); return z; }
    float highpass (float x) { return x - lowpass (x); }
};

// Smooths a control value per block so knob moves don't zipper
struct Smoothed
{
    float v = 0.0f;
    float next (float target, float amount = 0.2f) { v += (target - v) * amount; return v; }
};
} // namespace synth
