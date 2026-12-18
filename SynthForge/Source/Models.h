#pragma once
// The instrument models (sound engines) and what every model gets from the voice each block.
// ModelId numbers are saved in sessions and presets: append new models at the END only.
#include "Dsp.h"

namespace synth
{
constexpr int kNumKnobs = 6;   // per-model knobs; host params m1..m6, their names follow the model

enum ModelId : int
{
    kPiano = 0,
    kOrgan,
    kStrings,
    kChoir,
    kBass,
    kPad,
    kSampler,
    kNumModels
};

struct ModelInfo
{
    const char* name;
    const char* knobs[kNumKnobs];
    float defaults[kNumKnobs];
};

inline const ModelInfo kModels[kNumModels] {
    { "Piano",   { "Hardness", "Tone", "Decay", "Detune", "Hammer", "Width" },
                 { 0.5f, 0.6f, 0.5f, 0.15f, 0.35f, 0.6f } },
    { "Organ",   { "Low", "Body", "Top", "Percussion", "Drive", "Rotor" },
                 { 0.5f, 0.9f, 0.3f, 0.0f, 0.15f, 0.4f } },
    { "Strings", { "Brightness", "Ensemble", "Vibrato", "Bow", "Octave", "Width" },
                 { 0.5f, 0.5f, 0.35f, 0.3f, 0.2f, 0.7f } },
    { "Choir",   { "Vowel", "Breath", "Ensemble", "Vibrato", "Brightness", "Width" },
                 { 0.5f, 0.25f, 0.6f, 0.35f, 0.5f, 0.7f } },
    // Glide above 0 = one note at a time, sliding between them
    { "Bass",    { "Tone", "Envelope", "Decay", "Sub", "Drive", "Glide" },
                 { 0.35f, 0.25f, 0.4f, 0.3f, 0.2f, 0.0f } },
    { "Pad",     { "Brightness", "Motion", "Detune", "Air", "Sweep", "Width" },
                 { 0.45f, 0.4f, 0.45f, 0.2f, 0.4f, 0.8f } },
    // your own recordings (Sampler.h): Loop 0 = play once; Start skips into the sample; Ensemble adds two copies
    { "Your Samples", { "Tone", "Loop", "Start", "Ensemble", "Vibrato", "Width" },
                 { 1.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.7f } },
};

struct SampleSet;   // Sampler.h

struct NoteStart
{
    int note = 60;
    float velocity = 0.8f;   // 0..1
    float sr = 48000.0f;
    uint32_t seed = 1;
    const float* knobs = nullptr;   // kNumKnobs values, 0..1
    const SampleSet* samples = nullptr;   // the loaded samples (Your Samples), or none
};

struct BlockCtx
{
    float sr = 48000.0f;
    float pitchMul = 1.0f;   // pitch bend as a frequency ratio
    float mod = 0.0f;        // mod wheel 0..1
    const float* knobs = nullptr;
};
} // namespace synth
