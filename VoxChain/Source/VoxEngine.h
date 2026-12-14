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
    bool monoInput = true;   // fold the input to the middle first (a mic often arrives on one side only)
    float hpf = 80;

    bool tuneOn = false;
    float tuneSpeed = 25, tuneAmount = 1;   // ms to reach the note (0 = robotic), 0..1
    int tuneFollow = 0;   // notes to tune to: 0 = key & scale, 1 = the other track's melody, 2 = its chords
    // tuneKey / tuneScale: the harmony's key and scale are used (one key for both)

    bool compOn = true;
    int compStyle = 0;   // Clean | Smooth | Punchy
    float compThresh = -18, compRatio = 4, compAttack = 5, compRelease = 120, compMakeup = 4;
    float compLevel = 0, compMix = 1;   // leveler amount 0..1 (0 = off), parallel mix 0..1

    float satDrive = 0;   // 0..1, 0 = off
    int satStyle = 0;     // Tape | Tube

    bool eqOn = true;
    float eqMud = 0, eqMudFreq = 300, eqPresence = 0, eqPresFreq = 3000, eqAir = 0;   // dB, Hz

    bool eqFirst = false;      // EQ before the compressor (normally after)
    bool deessOn = true, deessListen = false, deessFirst = false;   // de-ess before the compressor
    float deessThresh = -30, deessFreq = 6500, deessRange = 10;   // dB, Hz, dB

    bool harmOn = false;
    int harmKey = 0, harmScale = 0;      // PedalForge's lists: C..B, Major (Ionian)..Chromatic (fixed)
    int harmV1 = 9, harmV2 = 0;          // interval choices: Off|-Oct|...|+3rd|...  (9 = +3rd, 0 = Off)
    float harmV1Level = 0.6f, harmV2Level = 0.5f, harmWidth = 0.6f, harmGlide = 30;   // glide in ms

    float dblAmount = 0, dblWidth = 0.8f;   // doubler: 0 = off

    bool delayOn = true;
    float delayMs = 250, delayFeedback = 0.3f, delayTone = 5000, delayMix = 0.15f;
    bool delayIntoReverb = true;   // echoes go through the reverb; off = delay and reverb side by side

    bool reverbOn = true;
    int reverbType = 0;   // Plate | Room | Hall | Chamber
    float reverbSize = 0.6f, reverbDamping = 0.5f, reverbWidth = 1, reverbMix = 0.2f, reverbPredelay = 20;

    float outputDb = 0;
};

// Written by the audio thread, read (and cleared) by the editor's meters.
struct Meters
{
    std::atomic<float> in { 0 }, out { 0 }, compGr { 0 }, levelGr { 0 }, deessGr { 0 };   // gain reduction in dB
    std::atomic<float> tuneSung { -1 }, tuneTarget { -1 };   // MIDI pitch heard / note it is tuned to (-1 = none)
    std::atomic<int> followMask { 0 };   // notes heard on the other track (bit 0 = C .. bit 11 = B), 0 = none

    static void raise (std::atomic<float>& m, float v) { if (v > m.load (std::memory_order_relaxed)) m.store (v, std::memory_order_relaxed); }
    static float take (std::atomic<float>& m) { return m.exchange (0.0f, std::memory_order_relaxed); }
};

// Listens to another track (the sidechain) and says which notes it plays, as a set of note names (bit 0 = C).
// Melody: one note, from a pitch tracker (a guide vocal, a lead line). Chords: a bank of semitone filters
// from C2 to B5; the strongest notes win, after taking out the overtones of the notes below them.
// Holds the last notes through silence, so a chord keeps counting while the singer goes on.
class Follower
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        tracker.prepare (sr);
        dec = std::max (1, (int) std::lround (sr / 12000.0));
        const double dsr = sr / dec;
        aa[0].lowPass (2500.0, 0.54, sr); aa[1].lowPass (2500.0, 1.31, sr);
        for (int k = 0; k < kNotes; ++k)
        {
            const double f = 440.0 * std::pow (2.0, (kLow + k - 69) / 12.0);
            const double w = kTwoPiD * f / dsr, al = std::sin (w) / (2.0 * 34.0);   // Q 34: a semitone apart = -12 dB
            bp[k].set (al, 0.0, -al, 1.0 + al, -2.0 * std::cos (w), 1.0 - al);
        }
        envK = 1.0f - (float) std::exp (-1.0 / (0.08 * dsr));
        hop = (int) (0.02 * dsr);
        reset();
    }
    void reset()
    {
        tracker.reset();
        aa[0].reset(); aa[1].reset();
        for (auto& b : bp) b.reset();
        std::fill (std::begin (env), std::end (env), 0.0f);
        decCount = hopCount = 0; mask = candidate = 0; candidateCount = 0;
    }
    // mode 1 = melody, 2 = chords. Returns the current note set (0 = nothing heard yet).
    int process (const float* L, const float* R, int n, int mode)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
            if (mode == 1)
            {
                if (tracker.push (x) && tracker.voiced && tracker.period > 8.0f)
                    mask = 1 << (((int) std::lround (tracker.midiExact) % 12 + 12) % 12);
                continue;
            }
            const float y = aa[1].process (aa[0].process (x, 0), 0);
            if (++decCount < dec) continue;
            decCount = 0;
            for (int k = 0; k < kNotes; ++k)
            {
                const float b = bp[k].process (bp[k].process (y, 0), 1);
                env[k] += (b * b - env[k]) * envK;
            }
            if (++hopCount >= hop) { hopCount = 0; analyse(); }
        }
        return mask;
    }
private:
    static constexpr int kLow = 36, kNotes = 48;
    void analyse()
    {
        float chroma[12] {}, top = 0.0f, total = 0.0f;
        for (int k = 0; k < kNotes; ++k)
        {
            float e = env[k];
            if (k >= 12) e -= 0.5f * env[k - 12];   // octave overtone of the note below
            if (k >= 19) e -= 0.3f * env[k - 19];   // its fifth overtone
            if (e > 0.0f) chroma[(kLow + k) % 12] += std::sqrt (e);
            total += env[k];
        }
        if (total < 1.0e-7f) return;   // silence: keep the notes we had
        for (float v : chroma) top = std::max (top, v);
        int found = 0;
        for (int pick = 0; pick < 4; ++pick)
        {
            int best = -1;
            for (int pc = 0; pc < 12; ++pc)
                if (! (found & (1 << pc)) && chroma[pc] >= 0.45f * top && (best < 0 || chroma[pc] > chroma[best])) best = pc;
            if (best < 0) break;
            found |= 1 << best;
        }
        // a new chord counts once it has been heard twice in a row (40 ms): passing notes don't flicker it
        if (found == candidate) { if (++candidateCount >= 2) mask = found; }
        else { candidate = found; candidateCount = 1; }
    }

    double sr = 48000;
    pedal::PitchTracker tracker;
    Biquad aa[2], bp[kNotes];
    float env[kNotes] {}, envK = 0.01f;
    int dec = 4, decCount = 0, hop = 240, hopCount = 0, mask = 0, candidate = 0, candidateCount = 0;
};

class Engine
{
public:
    Meters meters;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dblLine.prepare ((int) (sr * 0.05));
        delayL.prepare ((int) (sr * 2.1) + 8);
        delayR.prepare ((int) (sr * 2.1) + 8);
        reverb.prepare (sr);
        harm.prepare (sr);
        harm.keepFormants = true;   // a sung harmony keeps the singer's vowel (no chipmunk)
        tracker.prepare (sr); shiftL.prepare (sr); shiftR.prepare (sr);
        follower.prepare (sr);
        for (auto* b : { &dryL, &dryR, &wetL, &wetR }) b->assign (kChunk, 0.0f);
        pedal::defaultParams (rv);
        pedal::defaultParams (hm);
        reset();
    }

    void reset()
    {
        hpf.reset(); lastHpf = -1; envL = envR = 0;
        tuneWasOn = false; follower.reset(); followMode = 0;
        compEnv = compRms = lvRms = compSlow = lvEnv = lvSlow = 0; compMixS = -1;
        for (auto* b : { &mud, &pres, &air }) { b->reset(); b->ready = false; }
        mudF = presF = airF = -1;
        satOn = false; satDriveS = -1;
        harm.reset(); harmWasOn = false;
        dblOn = false; dblAmountS = dblWidthS = -1;
        dsSplit.reset(); dsDetect.reset(); dsFreq = -1; dsEnv = 0;
        delayL.clear(); delayR.clear(); fbLp[0] = fbLp[1] = 0;
        delaySamples = dFb = dMix = -1;
        reverb.reset(); reverbWasOn = true;
        outGain = makeupGain = -1;
    }

    // L and R are both valid (a mono host channel is copied into R by the caller).
    // sideL / sideR: the other track to follow (sidechain), or null; sideR may be null for a mono sidechain.
    void process (float* L, float* R, int n, const Params& p, const float* sideL = nullptr, const float* sideR = nullptr)
    {
        if (p.monoInput) foldToMono (L, R, n);

        float inPeak = 0;
        for (int i = 0; i < n; ++i) inPeak = std::max (inPeak, std::max (std::abs (L[i]), std::abs (R[i])));
        Meters::raise (meters.in, inPeak);

        lowCut (L, R, n, p);
        follow (sideL, sideR, n, p);
        if (p.tuneOn) tune (L, R, n, p);
        else if (tuneWasOn) { tuneWasOn = false; meters.tuneSung.store (-1); meters.tuneTarget.store (-1); }
        if (p.deessOn && p.deessFirst) deess (L, R, n, p);
        if (p.eqOn && p.eqFirst) eq (L, R, n, p);
        if (p.compOn && p.compLevel > 0.001f) level (L, R, n, p.compLevel);
        if (p.compOn) compress (L, R, n, p); else makeupGain = compMixS = -1;
        if (p.satDrive > 0.001f) warmth (L, R, n, p); else satOn = false;
        if (p.eqOn && ! p.eqFirst) eq (L, R, n, p);
        if (p.deessOn && ! p.deessFirst) deess (L, R, n, p);
        if (p.harmOn) harmony (L, R, n, p); else harmWasOn = false;
        if (p.dblAmount > 0.001f) doubler (L, R, n, p); else dblOn = false;
        if (p.delayIntoReverb || ! p.delayOn || ! p.reverbOn)
        {
            if (p.delayOn) delay (L, R, n, p); else delaySamples = -1;
            reverbStage (L, R, n, p);
        }
        else
            delayBesideReverb (L, R, n, p);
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

    // A voice is one source: put it in the middle. Level-matched whichever way it arrives: L = R gives back the
    // same signal, a mic on one side only is copied to both sides at its own level (no 6 dB drop).
    void foldToMono (float* L, float* R, int n)
    {
        const float k = 1.0f - std::exp (-1.0f / (0.3f * (float) sr));   // ~300 ms: follows phrases, not waveforms
        for (int i = 0; i < n; ++i)
        {
            envL += (std::abs (L[i]) - envL) * k;
            envR += (std::abs (R[i]) - envR) * k;
            const float g = std::max (envL, envR) / (envL + envR + 1.0e-9f);   // 0.5 (both) .. 1 (one side)
            const float m = (L[i] + R[i]) * std::max (0.5f, g);
            L[i] = R[i] = m;
        }
    }

    void lowCut (float* L, float* R, int n, const Params& p)
    {
        if (std::abs (p.hpf - lastHpf) > 0.01f) { hpf.highPass (p.hpf, 0.707, sr); lastHpf = p.hpf; }
        for (int i = 0; i < n; ++i) { L[i] = hpf.process (L[i], 0); R[i] = hpf.process (R[i], 1); }
    }

    // the other track's notes (Tune: Follow). Starts fresh whenever the mode changes.
    void follow (const float* sideL, const float* sideR, int n, const Params& p)
    {
        const int mode = (p.tuneOn && sideL != nullptr) ? std::clamp (p.tuneFollow, 0, 2) : 0;
        if (mode != followMode) { follower.reset(); followMode = mode; followNotes = 0; }
        if (mode > 0) followNotes = follower.process (sideL, sideR, n, mode);
        meters.followMask.store (mode > 0 ? followNotes : 0, std::memory_order_relaxed);
    }

    // nearest note of a set of note names (bit 0 = C) to a sung pitch
    static float nearestInSet (float midi, int notes)
    {
        float best = midi, dist = 1.0e9f;
        const float base = 12.0f * std::floor (midi / 12.0f);
        for (int o = -1; o <= 1; ++o)
            for (int pc = 0; pc < 12; ++pc)
                if (notes & (1 << pc))
                {
                    const float c = base + (float) pc + 12.0f * (float) o;
                    if (std::abs (c - midi) < dist) { dist = std::abs (c - midi); best = c; }
                }
        return best;
    }

    // nearest note of the scale to a sung pitch (fractional MIDI). Chromatic = nearest semitone.
    static float nearestNote (float midi, int key, int scale)
    {
        if (scale >= 12) return std::round (midi);
        const auto& sc = pedal::kScales[std::clamp (scale, 0, 11)];
        const float base = (float) key + 12.0f * std::floor ((midi - (float) key) / 12.0f);
        float best = midi, dist = 1.0e9f;
        for (int o = -1; o <= 1; ++o)
            for (int i = 0; i < sc.size; ++i)
            {
                const float c = base + (float) sc.notes[i] + 12.0f * (float) o;
                if (std::abs (c - midi) < dist) { dist = std::abs (c - midi); best = c; }
            }
        return best;
    }

    // Tune (pitch correction): the tracker hears the sung pitch, the nearest note of the key/scale is the goal,
    // and the voice is shifted by the difference. Speed = how fast it gets there (0 = instant: the robotic
    // "hard tune" sound). The shifter's grains are two periods long, so its two taps stay in phase on a sung
    // note and it adds only a few milliseconds of delay.
    void tune (float* L, float* R, int n, const Params& p)
    {
        if (! tuneWasOn)
        {
            tuneWasOn = true; tracker.reset(); shiftL.reset(); shiftR.reset();
            tuneSemis = tuneGoal = 0; tuneTargetNote = -1; tuneGrain = 400; tuneVoiced = false;
        }
        const float k = p.tuneSpeed < 0.5f ? 1.0f : 1.0f - std::exp (-1.0f / (p.tuneSpeed * 0.001f * (float) sr));
        const float back = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));   // no clear pitch: ease back to as sung
        for (int i = 0; i < n; ++i)
        {
            const float mid = 0.5f * (L[i] + R[i]);
            if (tracker.push (mid))
            {
                tuneVoiced = tracker.voiced;
                if (tuneVoiced && tracker.period > 8.0f)
                {
                    const float sung = tracker.midiExact;
                    // following another track: its notes; until it has played any, the key and scale
                    const float want = followMode > 0 && followNotes != 0 ? nearestInSet (sung, followNotes)
                                                                         : nearestNote (sung, p.harmKey, p.harmScale);
                    // hysteresis: stay on the current note unless the new one is clearly closer
                    const bool targetGone = followMode > 0 && followNotes != 0 && tuneTargetNote >= 0
                                            && ! (followNotes & (1 << (((int) std::lround (tuneTargetNote)) % 12)));
                    if (tuneTargetNote < 0 || targetGone || std::abs (sung - tuneTargetNote) > std::abs (sung - want) + 0.15f)
                        tuneTargetNote = want;
                    tuneGoal = (tuneTargetNote - sung) * p.tuneAmount;
                    tuneGrain = 2.0f * tracker.period;
                    meters.tuneSung.store (sung, std::memory_order_relaxed);
                    meters.tuneTarget.store (tuneTargetNote, std::memory_order_relaxed);
                }
                else
                {
                    tuneGoal = 0; tuneTargetNote = -1;
                    meters.tuneSung.store (-1, std::memory_order_relaxed);
                }
            }
            tuneSemis += (tuneGoal - tuneSemis) * (tuneVoiced ? k : back);
            const float ratio = std::exp2 (tuneSemis / 12.0f);
            shiftL.push (L[i]); shiftR.push (R[i]);
            L[i] = shiftL.read (ratio, tuneGrain);
            R[i] = shiftR.read (ratio, tuneGrain);
        }
    }

    // gain computer in dB: Threshold / Ratio with a soft knee of W dB (W = 0: hard knee). Returns <= 0.
    static float curve (float xDb, float thr, float ratio, float W)
    {
        const float over = xDb - thr, slope = 1.0f / std::max (1.0f, ratio) - 1.0f;
        if (2.0f * over <= -W) return 0.0f;
        if (2.0f * over < W) { const float t = over + 0.5f * W; return slope * t * t / (2.0f * W); }
        return slope * over;
    }

    // Leveler (one knob, like an opto "peak reduction"): slow, smooth, evens out whole phrases before the
    // compressor catches the peaks. Gain is made up automatically for a vocal around -20 dB RMS, so turning
    // it up changes the dynamics, not the loudness.
    void level (float* L, float* R, int n, float amount)
    {
        const float thr = -14.0f - 26.0f * amount, W = 12.0f, ratio = 3.0f;
        const float makeup = -curve (-20.0f, thr, ratio, W);
        const float at = ballistic (10.0f, sr), rl = ballistic (80.0f, sr);
        const float slowAt = ballistic (40.0f, sr), slowRl = ballistic (1200.0f, sr);
        const float rmsK = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));   // 20 ms average
        float maxGr = 0;
        for (int i = 0; i < n; ++i)
        {
            lvRms += (0.5f * (L[i] * L[i] + R[i] * R[i]) - lvRms) * rmsK;
            lvEnv = lvRms + (lvRms > lvEnv ? at : rl) * (lvEnv - lvRms);
            const float gr = curve (10.0f * std::log10 (std::max (lvEnv, 1.0e-12f)), thr, ratio, W);
            lvSlow = gr + (gr < lvSlow ? slowAt : slowRl) * (lvSlow - gr);
            const float g = 0.5f * (gr + lvSlow);   // two-stage release: half comes back fast, half slowly
            maxGr = std::max (maxGr, -g);
            const float m = dbToGain (g + makeup);
            L[i] *= m; R[i] *= m;
        }
        Meters::raise (meters.levelGr, maxGr);
    }

    // Styles: Clean = peak detector + hard knee (the old juce::dsp::Compressor sound),
    // Smooth = RMS, wide soft knee, two-stage release (opto-like, gentle on vocals),
    // Punchy = fast peak detector, small knee, quicker release (FET-like, grabs and lets go).
    // Both channels share one gain, so the voice doesn't wander in the stereo image.
    // Mix blends the uncompressed signal back in (parallel compression); Makeup applies to the compressed part.
    void compress (float* L, float* R, int n, const Params& p)
    {
        const int style = std::clamp (p.compStyle, 0, 2);
        const float atMs = p.compAttack * (style == 2 ? 0.25f : 1.0f), rlMs = p.compRelease * (style == 2 ? 0.7f : 1.0f);
        const float at = ballistic (atMs, sr), rl = ballistic (rlMs, sr);
        const float slowAt = ballistic (atMs * 4.0f, sr), slowRl = ballistic (rlMs * 5.0f, sr);
        const float W = style == 0 ? 0.0f : (style == 1 ? 10.0f : 2.0f);
        const float rmsK = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));   // 10 ms average
        const Ramp mk (makeupGain, dbToGain (p.compMakeup), n), mx (compMixS, p.compMix, n);
        float maxGr = 0;
        for (int i = 0; i < n; ++i)
        {
            float xDb;
            if (style == 1)
            {
                compRms += ((L[i] * L[i] + R[i] * R[i]) - compRms) * rmsK;   // L²+R²: a sine reads at its peak level
                compEnv = compRms + (compRms > compEnv ? at : rl) * (compEnv - compRms);
                xDb = 10.0f * std::log10 (std::max (compEnv, 1.0e-12f));
            }
            else
            {
                const float x = std::max (std::abs (L[i]), std::abs (R[i]));
                compEnv = x + (x > compEnv ? at : rl) * (compEnv - x);
                xDb = gainToDb (compEnv);
            }
            float gr = curve (xDb, p.compThresh, p.compRatio, W);
            if (style == 1)
            {
                compSlow = gr + (gr < compSlow ? slowAt : slowRl) * (compSlow - gr);
                gr = 0.5f * (gr + compSlow);
            }
            maxGr = std::max (maxGr, -gr);
            const float m = mx.at (i), wet = mk.at (i) * dbToGain (gr) * m + (1.0f - m);
            L[i] *= wet; R[i] *= wet;
        }
        Meters::raise (meters.compGr, maxGr);
    }

    // Warmth: Tape = symmetric soft saturation (odd harmonics) with a slight top roll-off as it's pushed;
    // Tube = biased, so it adds even harmonics (the "thicker" one). Up to 18 dB of drive, divided back out,
    // so quiet parts keep their level and only the loud parts get rounded. Antiderivative anti-aliasing
    // keeps the hiss of "s" sounds from folding back as grit (costs half a sample of delay, no lookahead).
    static double logCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453; }
    static double shape (double u, double b)     { return std::tanh (u + b) - std::tanh (b); }
    static double shapeInt (double u, double b)  { return logCosh (u + b) - std::tanh (b) * u; }

    void warmth (float* L, float* R, int n, const Params& p)
    {
        if (! satOn) { satOn = true; satU[0] = satU[1] = 0; satLp[0] = satLp[1] = 0; satDc[0] = satDc[1] = 0; }
        const bool tube = p.satStyle == 1;
        const double b = tube ? 0.35 : 0.0, slope0 = 1.0 - std::tanh (b) * std::tanh (b);
        const Ramp dr (satDriveS, dbToGain (18.0f * p.satDrive), n);
        const float lpc = 1.0f - std::exp (-kTwoPi * (20000.0f - 8000.0f * p.satDrive) / (float) sr);
        const float dcc = 1.0f - std::exp (-kTwoPi * 10.0f / (float) sr);
        float* io[2] { L, R };
        for (int i = 0; i < n; ++i)
        {
            const double g = dr.at (i);
            for (int ch = 0; ch < 2; ++ch)
            {
                const double u = g * io[ch][i], u1 = satU[ch];
                const double y = std::abs (u - u1) > 1.0e-5 ? (shapeInt (u, b) - shapeInt (u1, b)) / (u - u1)
                                                            : shape (0.5 * (u + u1), b);
                satU[ch] = u;
                float v = (float) (y / (g * slope0));
                if (tube) { satDc[ch] += (v - satDc[ch]) * dcc; v -= satDc[ch]; }
                else      { satLp[ch] += (v - satLp[ch]) * lpc; v = satLp[ch]; }
                io[ch][i] = v;
            }
        }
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

    // Harmony: PedalForge's harmonizer. It follows the sung note and adds up to two voices that stay in the
    // chosen key and scale, one left and one right (Width), or a single one in the middle. The lead passes unchanged.
    void harmony (float* L, float* R, int n, const Params& p)
    {
        if (! harmWasOn) { harm.reset(); harmWasOn = true; }
        using namespace pedal;
        hm[pHmKey] = (float) std::clamp (p.harmKey, 0, 11);
        hm[pHmMode] = (float) std::clamp (p.harmScale, 0, 12);
        hm[pHmV1] = (float) std::clamp (p.harmV1, 0, 17);
        hm[pHmV2] = (float) std::clamp (p.harmV2, 0, 17);
        hm[pHmV1Level] = p.harmV1Level;
        hm[pHmV2Level] = p.harmV2Level;
        // two voices sit apart (Width); a single voice sits in the middle, so it's never in one ear only
        const bool both = p.harmV1 != 0 && p.harmV2 != 0;
        hm[pHmV1Pan] = both ? -p.harmWidth : 0.0f;
        hm[pHmV2Pan] = both ? p.harmWidth : 0.0f;
        hm[pHmDry] = 1.0f;
        hm[pHmDetune] = 5.0f;     // a few cents apart: sounds sung, not cloned
        hm[pHmOnset] = 0.0f;      // slide into the harmony note
        hm[pHmGlide] = p.harmGlide;
        pedal::Context c;
        c.sr = sr; c.p = hm;
        harm.process (L, R, n, c);
    }

    // Doubler: two extra "takes" of the voice, each a little late (17 / 26 ms) and drifting slowly in time,
    // which also bends their pitch by a few cents, like a singer who never sings it exactly the same way twice.
    // They sit left and right (Width), slightly darker and without the lowest lows, so the lead stays in front.
    // The total level is kept the same: the more double, the less of the dry centre.
    void doubler (float* L, float* R, int n, const Params& p)
    {
        if (! dblOn)
        {
            dblOn = true; dblLine.clear(); dblLp[0] = dblLp[1] = dblHp[0] = dblHp[1] = 0;
            dblMod[0].init (0x2545F491u); dblMod[1].init (0x9E3779B9u);
        }
        const Ramp am (dblAmountS, p.dblAmount, n), wd (dblWidthS, p.dblWidth, n);
        const float k = (float) sr * 0.001f, inc0 = 0.83f / (float) sr, inc1 = 1.07f / (float) sr;
        const float lpc = 1.0f - std::exp (-kTwoPi * 7500.0f / (float) sr), hpc = 1.0f - std::exp (-kTwoPi * 160.0f / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            const float a = am.at (i), w = wd.at (i);
            dblLine.push (0.5f * (L[i] + R[i]));
            float v[2] { dblLine.read ((17.0f + 1.6f * dblMod[0].next (inc0)) * k),
                         dblLine.read ((26.0f + 1.9f * dblMod[1].next (inc1)) * k) };
            for (int j = 0; j < 2; ++j)
            {
                dblLp[j] += (v[j] - dblLp[j]) * lpc;
                dblHp[j] += (dblLp[j] - dblHp[j]) * hpc;
                v[j] = dblLp[j] - dblHp[j];
            }
            // constant-power pan: voice 0 towards the left, voice 1 towards the right; Width 0 = both centred
            const float ang = (1.0f - w) * 0.25f * kPi, near = std::cos (ang), far = std::sin (ang);
            const float gv = 0.8f * a, norm = 1.0f / std::sqrt (1.0f + gv * gv);
            L[i] = (L[i] + gv * (v[0] * near + v[1] * far)) * norm;
            R[i] = (R[i] + gv * (v[1] * near + v[0] * far)) * norm;
        }
    }

    // Delay and reverb side by side: both hear the same voice, the echoes stay out of the reverb (clearer).
    // out = delay's output + what the reverb adds (its output minus its input), in chunks of the scratch size.
    void delayBesideReverb (float* L, float* R, int n, const Params& p)
    {
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            float* l = L + start; float* r = R + start;
            std::copy (l, l + m, dryL.begin()); std::copy (r, r + m, dryR.begin());
            std::copy (l, l + m, wetL.begin()); std::copy (r, r + m, wetR.begin());
            reverbStage (wetL.data(), wetR.data(), m, p);
            delay (l, r, m, p);
            for (int i = 0; i < m; ++i)
            {
                l[i] += wetL[(size_t) i] - dryL[(size_t) i];
                r[i] += wetR[(size_t) i] - dryR[(size_t) i];
            }
        }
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

    static constexpr int kChunk = 512;
    double sr = 48000;
    float envL = 0, envR = 0;
    Follower follower; int followMode = 0, followNotes = 0;
    std::vector<float> dryL, dryR, wetL, wetR;   // scratch for delay beside reverb
    pedal::PitchTracker tracker; pedal::Shifter shiftL, shiftR;
    bool tuneWasOn = false, tuneVoiced = false;
    float tuneSemis = 0, tuneGoal = 0, tuneTargetNote = -1, tuneGrain = 400;
    Biquad hpf; float lastHpf = -1;
    float compEnv = 0, compRms = 0, lvRms = 0, compSlow = 0, makeupGain = -1, compMixS = -1, lvEnv = 0, lvSlow = 0;
    bool satOn = false; double satU[2] {}; float satLp[2] {}, satDc[2] {}, satDriveS = -1;
    Biquad mud, pres, air;
    float mudG = 0, mudF = -1, presG = 0, presF = -1, airG = 0, airF = -1;
    Biquad dsSplit, dsDetect; float dsFreq = -1, dsEnv = 0;
    pedal::Harmonizer harm; float hm[pedal::kNumParams] {}; bool harmWasOn = false;
    bool dblOn = false; pedal::DelayLine dblLine; pedal::SmoothRandom dblMod[2];
    float dblLp[2] {}, dblHp[2] {}, dblAmountS = -1, dblWidthS = -1;
    pedal::DelayLine delayL, delayR;
    float fbLp[2] {}, delaySamples = -1, dFb = -1, dMix = -1;
    pedal::Reverb reverb;
    float rv[pedal::kNumParams] {};
    bool reverbWasOn = true;
    float outGain = -1;
};
}
