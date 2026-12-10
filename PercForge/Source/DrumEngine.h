#pragma once
// PercForge drum engine: plain C++ (no JUCE dependency) so it can be tested on its own.
// Every pad runs the same "percussive shaper", so any pad can become a kick, snare, hat,
// cymbal, sub boom, bell, scrape, swell, scream or glitch just by turning knobs.
//
// Per voice:  tone osc (pitch sweep + FM + shape)  ┐
//             noise/metal/grain -> 2-pole bandpass ├─ mix -> LFO amp -> swell -> resonator
//             click                                ┘     -> fold -> drive -> crush -> pan
// Global:     dark FDN reverb ("Space") fed by each pad's send.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>

namespace perc
{
constexpr int kNumPads = 16;
constexpr int kVoicesPerPad = 4;
constexpr int kMaxModes = 32;
constexpr float kBodyGain = 0.5f;
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

struct PadParams
{
    int   note          = 36;
    // Tone
    float pitch         = 60.0f;   // Hz (also tunes metal oscillators)
    float pitchEnv      = 24.0f;   // semitones; positive = falls to pitch, negative = rises to pitch
    float pitchDecay    = 40.0f;   // ms
    float shape         = 0.0f;    // sine -> squashed square
    float fmRatio       = 1.5f;    // modulator / carrier frequency
    float fmAmount      = 0.0f;
    float fmDecay       = 200.0f;  // ms
    float toneLevel     = 1.0f;
    float toneDecay     = 300.0f;  // ms to -60 dB
    // Noise
    float noiseLevel    = 0.0f;
    float noiseDecay    = 100.0f;
    float metal         = 0.0f;    // white noise -> metallic oscillators
    float grain         = 0.0f;    // continuous -> sparse crackle
    float filterFreq    = 5000.0f;
    float filterQ       = 0.8f;
    float filterEnv     = 0.0f;    // octaves of filter sweep (+ = starts brighter)
    float filterEnvTime = 100.0f;  // ms
    // Motion
    float lfoRate       = 5.0f;    // Hz
    float lfoPitch      = 0.0f;    // semitones
    float lfoAmp        = 0.0f;    // tremolo depth
    float lfoFilter     = 0.0f;    // octaves
    int   repeats       = 0;       // re-hits after the first (flam, clap, heartbeat, rattle)
    float repeatGap     = 30.0f;   // ms
    float chaos         = 0.0f;    // random variation per hit
    // Resonator
    float resPitch      = 200.0f;  // Hz
    float resFeedback   = 0.6f;
    float resMix        = 0.0f;
    // Character
    float click         = 0.0f;
    float attack        = 0.0f;    // ms, swell-in (decays wait until the swell finishes)
    float drive         = 0.2f;
    float fold          = 0.0f;    // wavefolder
    float crush         = 0.0f;
    // Output
    float level         = 0.0f;    // dB
    float pan           = 0.0f;
    float space         = 0.0f;    // reverb send
    float velSens       = 0.7f;
    int   choke         = 0;
    // Your own samples
    float sampleLevel   = 1.0f;
    float synthLevel    = 1.0f;    // blend: turn to 0 for pure sample
    float sampleTune    = 0.0f;    // semitones
    float sampleStart   = 0.0f;    // 0..0.9 of the file
    float sampleLength  = 10000.0f;// ms fade-out (max = play whole file)
    int   reverse       = 0;
    // Acoustic body (modal physical model)
    float bodyLevel     = 0.0f;
    int   material      = 0;       // 0 membrane (drum head), 1 wood/bar, 2 plate (cymbal), 3 bell
    float bodyTune      = 100.0f;  // Hz, fundamental
    float bodyDecay     = 400.0f;  // ms, of the fundamental
    float bodyDamp      = 0.6f;    // higher partials die faster
    float strike        = 0.3f;    // 0 = centre (round, boomy) .. 1 = edge (bright, overtone-rich)
    float hardness      = 0.5f;    // soft mallet / brush .. hard stick
    float wires         = 0.0f;    // snare wires buzzing with the head
    float pedal         = 0.0f;    // how much the hi-hat pedal (CC4) shortens this pad
    float velTone       = 0.5f;    // how much harder hits get brighter and bend up
};

inline const char* materialName (int m)
{
    static const char* n[4] { "Drum Head", "Wood", "Cymbal", "Bell" };
    return n[std::clamp (m, 0, 3)];
}

// Mode frequency ratios for each material
struct ModeTable { int count; float ratio[kMaxModes]; bool central[kMaxModes]; };
inline const ModeTable& modeTable (int material)
{
    static const ModeTable membrane { 16,
        { 1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.600f, 3.652f, 4.060f, 4.154f, 4.601f, 4.832f, 4.903f, 5.131f },
        { true, false, false, true, false, false, false, false, true, false, false, false, false, false, true, false } };
    static const ModeTable wood { 7,
        { 1.0f, 2.756f, 3.93f, 5.404f, 8.933f, 13.344f, 18.64f }, { true, true, true, true, true, true, true } };
    static const ModeTable bell { 12,
        { 0.5f, 1.0f, 1.183f, 1.506f, 2.0f, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f, 6.796f, 8.215f },
        { true, true, true, true, true, true, true, true, true, true, true, true } };
    static const ModeTable plate = []
    {
        ModeTable t { kMaxModes, {}, {} };
        uint32_t h = 0x2545F491u;
        for (int i = 0; i < kMaxModes; ++i)
        {
            h ^= h << 13; h ^= h >> 17; h ^= h << 5;
            const float jitter = 1.0f + 0.09f * ((float) (h & 0xffff) / 65535.0f - 0.5f);
            t.ratio[i] = std::exp (std::log (52.0f) * (float) i / (float) (kMaxModes - 1)) * jitter;
            t.central[i] = true;
        }
        t.ratio[0] = 1.0f;
        return t;
    }();
    switch (material)
    {
        case 1:  return wood;
        case 2:  return plate;
        case 3:  return bell;
        default: return membrane;
    }
}

// A loaded audio file (mono-summed), owned outside the audio thread
struct Sample
{
    std::vector<float> data;
    double sampleRate = 44100.0;
};

// Expression buckets, chosen by velocity: Ghost, Soft, Hard, Accent
constexpr int kNumBuckets = 4;
inline const char* bucketName (int b)
{
    static const char* n[kNumBuckets] { "Ghost", "Soft", "Hard", "Accent" };
    return n[b];
}
inline int bucketForVelocity (float vel01)
{
    const int v = (int) std::lround (vel01 * 127.0f);
    return v <= 40 ? 0 : v <= 80 ? 1 : v <= 110 ? 2 : 3;
}

struct SampleSet
{
    std::array<std::vector<std::shared_ptr<const Sample>>, kNumBuckets> buckets;
    bool empty() const
    {
        for (auto& b : buckets) if (! b.empty()) return false;
        return true;
    }
};

inline float decayCoef (float ms, double sr)
{
    const double samples = std::max (1.0, (double) ms * 0.001 * sr);
    return (float) std::exp (std::log (0.001) / samples); // -60 dB after 'ms'
}

class Voice
{
public:
    bool active = false;

    void trigger (const PadParams& p, float velocity, double sampleRate, uint32_t seed, const Sample* smp = nullptr, float pedalClosed = 0.0f)
    {
        sr = sampleRate;
        invSr = (float) (1.0 / sampleRate);
        rng = seed | 1u;
        prm = p;
        active = true;
        choking = false;
        chokeGain = 1.0f;
        phase = modPhase = lfoPhase = 0.0f;
        for (auto& m : metalPhase) m = 0.0f;
        ic1 = ic2 = jc1 = jc2 = 0.0f;
        crushCount = 0;
        held = 0.0f;
        coefCountdown = 0;
        std::fill (resBuf.begin(), resBuf.end(), 0.0f);
        resWrite = 0;
        resLp = resPeak = 0.0f;

        // --- chaos: random variation per hit ---
        const float c = p.chaos;
        chaosSemis   = c * 5.0f * bipolar();
        chaosFilter  = std::exp2 (c * 1.2f * bipolar());
        chaosDecay   = 1.0f + c * 0.45f * bipolar();
        chaosLevel   = 1.0f - c * 0.35f * uniform();
        const float chaosRes = std::exp2 (c * 0.4f * bipolar());
        // hi-hat pedal: closing the pedal shortens every decay of this pad
        chaosDecay *= 1.0f - std::clamp (pedalClosed * p.pedal, 0.0f, 1.0f) * 0.93f;

        baseHz   = p.pitch * std::exp2 (chaosSemis / 12.0f);
        pAmt     = p.pitchEnv;
        pCoef    = decayCoef (p.pitchDecay * chaosDecay, sr);
        fmIndex  = p.fmAmount * 6.0f;
        fmRatio  = p.fmRatio;
        fmCoef   = decayCoef (p.fmDecay * chaosDecay, sr);
        toneLvl  = p.toneLevel;
        toneCoef = decayCoef (p.toneDecay * chaosDecay, sr);

        noiseLvl  = p.noiseLevel;
        noiseCoef = decayCoef (p.noiseDecay * chaosDecay, sr);
        grainDensity = 1.0f - p.grain * 0.997f;
        grainGain = std::min (6.0f, 1.0f / std::sqrt (grainDensity));
        fEnvAmt   = p.filterEnv;
        fEnvCoef  = decayCoef (p.filterEnvTime, sr);

        clickLvl  = p.click;
        clickCoef = decayCoef (6.0f, sr);

        static const float ratios[6] { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
        for (int i = 0; i < 6; ++i)
            metalInc[i] = ratios[i] * (baseHz / 400.0f) * invSr;

        lfoInc = p.lfoRate * invSr;
        lfoOn  = p.lfoPitch > 0.0f || p.lfoAmp > 0.0f || p.lfoFilter > 0.0f;

        resDelay = std::clamp ((float) sr / (p.resPitch * chaosRes), 2.0f, (float) (kResBuf - 4));
        resFb    = std::clamp (p.resFeedback, 0.0f, 0.985f);
        resNorm  = std::sqrt (1.0f - resFb * 0.97f);

        swellInc  = p.attack < 0.05f ? 1.0f : invSr / (p.attack * 0.001f);
        swell     = swellInc >= 1.0f ? 1.0f : 0.0f;
        swellDone = swell >= 1.0f;

        shapeK    = 0.01f + p.shape * 10.0f;
        shapeNorm = 1.0f / std::tanh (shapeK);
        foldGain  = 1.5f + p.fold * 6.0f;
        driveGain = 1.0f + p.drive * 8.0f;
        driveNorm = 1.0f / std::tanh (driveGain);
        crushOn     = p.crush > 0.001f;
        crushHold   = 1 + (int) (p.crush * p.crush * 24.0f);
        crushLevels = std::pow (2.0f, 16.0f - p.crush * 13.0f);

        const float vel = std::clamp (velocity, 0.0f, 1.0f);
        velBright = std::exp2 ((vel - 1.0f) * p.velSens * 1.5f);  // softer hits are darker
        const float velGain = (1.0f - p.velSens) + p.velSens * std::pow (vel, 1.5f);
        const float gain = velGain * chaosLevel * std::pow (10.0f, p.level / 20.0f);
        const float angle = (std::clamp (p.pan, -1.0f, 1.0f) + 1.0f) * kPi * 0.25f;
        gainL = gain * std::cos (angle) * 1.41421356f;
        gainR = gain * std::sin (angle) * 1.41421356f;
        sendAmt = p.space;

        sample = (smp != nullptr && ! smp->data.empty()) ? smp : nullptr;
        if (sample != nullptr)
        {
            sampleInc = (float) (sample->sampleRate / sr) * std::exp2 ((p.sampleTune + chaosSemis) / 12.0f);
            sampleCoef = p.sampleLength >= 9990.0f ? 1.0f : decayCoef (p.sampleLength * chaosDecay, sr);
        }
        synthLvl = p.synthLevel;

        // --- acoustic body: modal resonators excited by a stick/mallet burst ---
        numModes = 0;
        bodyLvl = p.bodyLevel;
        bodyPeak = 0.0f;
        wireFollow = 0.0f;
        wireHp = 0.0f; wirePrev = 0.0f;
        if (bodyLvl > 0.0f)
        {
            const auto& tab = modeTable (p.material);
            const float tune = p.bodyTune * std::exp2 (chaosSemis / 12.0f);
            float norm = 0.0f;
            for (int m = 0; m < tab.count; ++m)
            {
                const float f = tune * tab.ratio[m];
                if (f >= 0.42f * (float) sr) continue;
                // strike position: centre favours the fundamental and the round (central) modes
                float tilt = std::pow ((float) m + 1.0f, -(1.5f - p.strike * 1.35f));
                if (p.material == 2)
                {
                    // cymbals: energy sits in the upper partials; edge hits push it higher and wider
                    const float centre = std::log (5.0f + p.strike * 14.0f);
                    const float d = (std::log (tab.ratio[m]) - centre) / 0.95f;
                    tilt = std::exp (-0.5f * d * d) + (m == 0 ? 0.12f : 0.0f);
                }
                const float centralGain = tab.central[m] ? 1.0f : 0.08f + p.strike * 0.92f;
                const float amp = tilt * centralGain * (1.0f + 0.12f * bipolar());   // every hit slightly different
                const float decayMs = p.bodyDecay * chaosDecay * std::pow (tab.ratio[m], -p.bodyDamp * 1.4f);
                const int k = numModes++;
                modeF[k] = f;
                modeR[k] = std::exp (std::log (0.001f) / std::max (8.0f, decayMs * 0.001f * (float) sr));
                const float w = kTwoPi * f * invSr;
                modeA1[k] = 2.0f * modeR[k] * std::cos (w);
                modeA2[k] = modeR[k] * modeR[k];
                modeB[k] = amp * std::sin (w);
                modeY1[k] = modeY2[k] = 0.0f;
                norm += amp * amp;
            }
            bodyNorm = norm > 0.0f ? 1.0f / std::sqrt (norm) : 1.0f;

            // velocity -> tone: harder = brighter exciter + tension pitch bend
            const float toneVel = std::exp2 ((vel - 1.0f) * p.velTone * 2.5f);
            const float hard = std::clamp (p.hardness, 0.0f, 1.0f);
            const float soft = 1.0f - hard;
            excLen   = std::max (1, (int) ((0.05f + soft * soft * 5.0f) * 0.001f * (float) sr));   // contact time
            const float excCut = std::min (0.45f * (float) sr, 350.0f * std::exp2 (hard * 5.6f) * toneVel);
            excCoef  = 1.0f - std::exp (-kTwoPi * excCut * invSr);
            excGain  = 1.0f;
            excNoise = 0.02f + 0.06f * hard;
            tension  = p.velTone * vel * vel * 1.2f;   // semitones
            tensionCoef = decayCoef (60.0f, sr);
            wireGain = p.wires * (0.6f + 0.6f * toneVel);
        }

        repeatsLeft = p.repeats;
        repeatGain  = 1.0f;
        repeatCounter = nextGap();
        restartEnvelopes();

        samplesLeft = (int) (20.0 * sr); // hard safety cap
    }

    void choke() { choking = true; }

    void render (float* L, float* R, float* sendL, float* sendR, int n)
    {
        const float chokeCoef = decayCoef (15.0f, sr);
        for (int i = 0; i < n && active; ++i)
        {
            // --- repeats ---
            if (repeatsLeft > 0 && --repeatCounter <= 0)
            {
                restartEnvelopes();
                --repeatsLeft;
                repeatGain *= 0.82f * (1.0f - prm.chaos * 0.3f * uniform());
                repeatCounter = nextGap();
            }

            // --- LFO ---
            float lfo = 0.0f;
            if (lfoOn)
            {
                lfo = std::sin (kTwoPi * lfoPhase);
                lfoPhase += lfoInc;
                if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
            }

            // --- tone: pitch sweep + phase-modulation FM + shaper ---
            float tone = 0.0f;
            if (toneLvl > 0.0f)
            {
                const float semis = pAmt * pEnv + lfo * prm.lfoPitch;
                const float f = baseHz * std::exp2 (semis / 12.0f);
                phase += f * invSr;
                if (phase >= 1.0f) phase -= std::floor (phase);
                float pm = 0.0f;
                if (fmIndex > 0.0f)
                {
                    modPhase += f * fmRatio * invSr;
                    if (modPhase >= 1.0f) modPhase -= std::floor (modPhase);
                    pm = fmIndex * fmEnv * std::sin (kTwoPi * modPhase) / kTwoPi;
                }
                const float s = std::sin (kTwoPi * (phase + pm));
                tone = std::tanh (shapeK * s) * shapeNorm;
            }
            pEnv *= pCoef;

            // --- noise source: white / crackle / metal ---
            const float white = nextNoise();
            float src = white;
            if (grainDensity < 0.999f)
                src = uniform() < grainDensity ? white * grainGain : 0.0f;
            if (prm.metal > 0.0f)
            {
                float metalSum = 0.0f;
                for (int m = 0; m < 6; ++m)
                {
                    metalPhase[m] += metalInc[m];
                    if (metalPhase[m] >= 1.0f) metalPhase[m] -= 1.0f;
                    metalSum += metalPhase[m] < 0.5f ? 1.0f : -1.0f;
                }
                src = (1.0f - prm.metal) * src + prm.metal * metalSum * (1.0f / 6.0f);
            }

            // --- 2-pole bandpass (x2) with envelope + LFO sweep ---
            float filtered = 0.0f;
            if (noiseLvl > 0.0f)
            {
                if (--coefCountdown <= 0)
                {
                    float fc = prm.filterFreq * chaosFilter * velBright
                             * std::exp2 (fEnvAmt * fEnv + lfo * prm.lfoFilter);
                    fc = std::clamp (fc, 20.0f, 0.45f * (float) sr);
                    const float g = std::tan (kPi * fc * invSr);
                    k  = 1.0f / std::max (0.1f, prm.filterQ);
                    a1 = 1.0f / (1.0f + g * (g + k));
                    a2 = g * a1;
                    a3 = g * a2;
                    coefCountdown = 16;
                }
                const float v3 = src - ic2;
                const float v1 = a1 * ic1 + a2 * v3;
                const float v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0f * v1 - ic1;
                ic2 = 2.0f * v2 - ic2;
                const float w0 = v1 * k;
                const float w3 = w0 - jc2;
                const float w1 = a1 * jc1 + a2 * w3;
                const float w2 = jc2 + a2 * jc1 + a3 * w3;
                jc1 = 2.0f * w1 - jc1;
                jc2 = 2.0f * w2 - jc2;
                filtered = w1 * k * 2.0f;
            }

            const float smp = nextSample (lfo);

            // --- acoustic body ---
            float body = 0.0f;
            if (numModes > 0)
            {
                float e = 0.0f;
                if (excPos < excLen)
                {
                    // contact pulse: half-sine with unit area (longer = softer stick/mallet),
                    // plus a little high-passed texture so no two hits are identical
                    const float ph = ((float) excPos + 0.5f) / (float) excLen;
                    const float pulse = std::sin (kPi * ph) * kPi / (2.0f * (float) excLen);
                    const float tex = (white - excPrevWhite) * excNoise * (1.0f - ph);
                    excPrevWhite = white;
                    e = (pulse + tex) * excGain;
                    ++excPos;
                }
                excLp1 += (e - excLp1) * excCoef;
                excLp2 += (excLp1 - excLp2) * excCoef;
                const float ex = excLp2 * repeatGain;

                if (--modeCountdown <= 0)
                {
                    const float semis = pAmt * pEnv * 0.5f + tension * tEnv;
                    if (std::abs (semis - lastModeSemis) > 0.005f)
                    {
                        const float mul = std::exp2 (semis / 12.0f);
                        for (int m = 0; m < numModes; ++m)
                        {
                            const float w = std::min (kPi * 0.9f, kTwoPi * modeF[m] * mul * invSr);
                            modeA1[m] = 2.0f * modeR[m] * std::cos (w);
                        }
                        lastModeSemis = semis;
                    }
                    modeCountdown = 32;
                }
                tEnv *= tensionCoef;

                for (int m = 0; m < numModes; ++m)
                {
                    const float y = modeB[m] * ex + modeA1[m] * modeY1[m] - modeA2[m] * modeY2[m];
                    modeY2[m] = modeY1[m];
                    modeY1[m] = y;
                    body += y;
                }
                body *= bodyNorm * kBodyGain;
                bodyPeak = std::max (std::abs (body), bodyPeak * 0.9995f);

                // snare wires: high noise whose loudness follows the head's motion
                if (wireGain > 0.0f)
                {
                    const float a = std::abs (body);
                    wireFollow += (a - wireFollow) * (a > wireFollow ? 0.08f : 0.0012f);
                    wireHp = 0.82f * (wireHp + white - wirePrev);
                    wirePrev = white;
                    body += wireHp * wireFollow * wireGain * 1.2f;
                }
            }
            float x = ((tone * toneAmp * toneLvl + filtered * noiseEnv * noiseLvl + body * bodyLvl) * synthLvl
                       + smp * sampleEnv * prm.sampleLevel) * repeatGain
                    + white * clickEnv * clickLvl * synthLvl;

            // --- envelopes (amp decays wait for the swell to finish) ---
            clickEnv *= clickCoef;
            if (swellDone)
            {
                toneAmp  *= toneCoef;
                noiseEnv *= noiseCoef;
                fmEnv    *= fmCoef;
                fEnv     *= fEnvCoef;
                sampleEnv *= sampleCoef;
            }
            else
            {
                swell += swellInc;
                if (swell >= 1.0f) { swell = 1.0f; swellDone = true; }
                x *= swell * swell * swell;
            }

            if (lfoOn && prm.lfoAmp > 0.0f)
                x *= 1.0f - prm.lfoAmp * 0.5f * (1.0f - lfo);

            // --- resonator (tuned comb with damping) ---
            if (prm.resMix > 0.0f)
            {
                float rp = (float) resWrite - resDelay;
                if (rp < 0.0f) rp += (float) kResBuf;
                const int i0 = (int) rp;
                const float fr = rp - (float) i0;
                const int i1 = (i0 + 1) & (kResBuf - 1);
                const float d = resBuf[(size_t) i0] * (1.0f - fr) + resBuf[(size_t) i1] * fr;
                resLp += (d - resLp) * 0.55f;
                const float y = x + resFb * resLp;
                resBuf[(size_t) resWrite] = y;
                resWrite = (resWrite + 1) & (kResBuf - 1);
                resPeak = std::max (std::abs (y), resPeak * 0.9995f);
                x = x * (1.0f - prm.resMix) + y * prm.resMix * resNorm;
            }

            // --- wavefolder, drive, crush ---
            if (prm.fold > 0.0f)
                x = x * (1.0f - prm.fold) + prm.fold * std::sin (x * foldGain);
            x = std::tanh (x * driveGain) * driveNorm;
            if (crushOn)
            {
                if (crushCount-- <= 0)
                {
                    held = std::round (x * crushLevels) / crushLevels;
                    crushCount = crushHold - 1;
                }
                x = held;
            }

            if (choking)
                chokeGain *= chokeCoef;
            const float out = x * chokeGain;
            const float l = out * gainL, r = out * gainR;
            L[i] += l;
            R[i] += r;
            if (sendAmt > 0.0f)
            {
                sendL[i] += l * sendAmt;
                sendR[i] += r * sendAmt;
            }

            const bool sampleSilent = sample == nullptr || ! samplePlaying || sampleEnv < 1e-4f;
            const bool bodySilent = numModes == 0 || (excPos >= excLen && bodyPeak < 1e-4f);
            const bool silent = swellDone && repeatsLeft == 0 && sampleSilent && bodySilent
                             && toneAmp * toneLvl * synthLvl < 1e-4f
                             && noiseEnv * noiseLvl * synthLvl < 1e-4f
                             && clickEnv * clickLvl * synthLvl < 1e-4f
                             && (prm.resMix <= 0.0f || resPeak < 1e-4f);
            if (silent || chokeGain < 1e-4f || --samplesLeft <= 0)
                active = false;
        }
    }

private:
    static constexpr int kResBuf = 8192; // power of two; enough for 30 Hz at 192 kHz

    void restartEnvelopes()
    {
        toneAmp = noiseEnv = clickEnv = pEnv = fmEnv = fEnv = 1.0f;
        excPos = 0;
        excLp1 = excLp2 = 0.0f;
        tEnv = 1.0f;
        if (sample != nullptr)
        {
            const double len = (double) sample->data.size();
            const double start = std::clamp ((double) prm.sampleStart, 0.0, 0.95) * len;
            samplePos = prm.reverse ? len - 1.0 - start : start;
            sampleEnv = 1.0f;
            samplePlaying = true;
        }
    }

    float nextSample (float lfo)
    {
        if (sample == nullptr || ! samplePlaying)
            return 0.0f;
        const auto& d = sample->data;
        const int n = (int) d.size();
        const int i0 = (int) samplePos;
        if (i0 < 0 || i0 >= n - 1)
        {
            samplePlaying = false;
            return 0.0f;
        }
        const float fr = (float) (samplePos - (double) i0);
        const float v = d[(size_t) i0] + (d[(size_t) i0 + 1] - d[(size_t) i0]) * fr;
        float inc = sampleInc;
        if (lfoOn && prm.lfoPitch > 0.0f)
            inc *= std::exp2 (lfo * prm.lfoPitch / 12.0f);
        samplePos += prm.reverse ? -(double) inc : (double) inc;
        return v;
    }

    int nextGap()
    {
        const float jitter = 1.0f + prm.chaos * 0.6f * bipolar();
        return std::max (1, (int) (prm.repeatGap * jitter * 0.001f * (float) sr));
    }

    float nextNoise()
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (int32_t) rng * (1.0f / 2147483648.0f);
    }
    float uniform()  { return 0.5f + 0.5f * nextNoise(); }
    float bipolar()  { return nextNoise(); }

    PadParams prm;
    double sr = 44100.0;
    float invSr = 1.0f / 44100.0f;
    uint32_t rng = 1;
    bool choking = false, crushOn = false, lfoOn = false, swellDone = true;
    float chokeGain = 1.0f;
    float chaosSemis = 0, chaosFilter = 1, chaosDecay = 1, chaosLevel = 1;
    float baseHz = 60, pAmt = 0, pEnv = 0, pCoef = 0;
    float phase = 0, modPhase = 0, fmIndex = 0, fmRatio = 1, fmEnv = 0, fmCoef = 0;
    float toneLvl = 0, toneAmp = 0, toneCoef = 0;
    float noiseLvl = 0, noiseEnv = 0, noiseCoef = 0;
    float grainDensity = 1, grainGain = 1;
    float fEnvAmt = 0, fEnv = 0, fEnvCoef = 0, velBright = 1;
    float clickLvl = 0, clickEnv = 0, clickCoef = 0;
    float metalPhase[6] {}, metalInc[6] {};
    float lfoPhase = 0, lfoInc = 0;
    float ic1 = 0, ic2 = 0, jc1 = 0, jc2 = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    int coefCountdown = 0;
    std::array<float, kResBuf> resBuf {};
    int resWrite = 0;
    float resDelay = 100, resFb = 0, resNorm = 1, resLp = 0, resPeak = 0;
    float swell = 1, swellInc = 1;
    float shapeK = 0.01f, shapeNorm = 1, foldGain = 1, driveGain = 1, driveNorm = 1;
    int crushHold = 1, crushCount = 0;
    float crushLevels = 65536, held = 0;
    float gainL = 1, gainR = 1, sendAmt = 0;
    int repeatsLeft = 0, repeatCounter = 0;
    float repeatGain = 1;
    int samplesLeft = 0;
    const Sample* sample = nullptr;
    double samplePos = 0.0;
    float sampleInc = 1.0f, sampleEnv = 1.0f, sampleCoef = 1.0f, synthLvl = 1.0f;
    bool samplePlaying = false;

    // acoustic body
    int numModes = 0, modeCountdown = 0;
    float modeF[kMaxModes] {}, modeR[kMaxModes] {}, modeA1[kMaxModes] {}, modeA2[kMaxModes] {}, modeB[kMaxModes] {};
    float modeY1[kMaxModes] {}, modeY2[kMaxModes] {};
    float bodyLvl = 0, bodyNorm = 1, bodyPeak = 0, lastModeSemis = 0;
    int excPos = 0, excLen = 1;
    float excCoef = 1, excGain = 1, excNoise = 0.05f, excPrevWhite = 0, excLp1 = 0, excLp2 = 0;
    float tension = 0, tEnv = 0, tensionCoef = 0;
    float wireGain = 0, wireFollow = 0, wireHp = 0, wirePrev = 0;
};

// Dark 8-line feedback delay network reverb
class SpaceReverb
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < N; ++i)
        {
            const int maxLen = (int) (kBase[i] * 2.1 * sr / 48000.0) + 8;
            buf[i].assign ((size_t) maxLen, 0.0f);
            pos[i] = 0;
            lp[i] = 0.0f;
        }
        setParams (size, dark);
    }

    void setParams (float newSize, float newDark)
    {
        size = newSize;
        dark = newDark;
        const float rt60 = 0.5f + size * size * 11.5f;   // 0.5 s .. 12 s
        for (int i = 0; i < N; ++i)
        {
            len[i] = std::clamp ((int) (kBase[i] * (0.45 + size * 1.6) * sr / 48000.0), 16, (int) buf[i].size() - 2);
            g[i] = std::pow (10.0f, -3.0f * (float) len[i] / (rt60 * (float) sr));
        }
        damp = 0.15f + dark * 0.8f;
    }

    // Adds the wet signal (times level) to L/R
    void process (const float* inL, const float* inR, float* L, float* R, int n, float level)
    {
        for (int s = 0; s < n; ++s)
        {
            const float in = (inL[s] + inR[s]) * 0.5f;
            float y[N];
            for (int i = 0; i < N; ++i)
            {
                const int sz = (int) buf[i].size();
                int rp = pos[i] - len[i];
                if (rp < 0) rp += sz;
                lp[i] += (buf[i][(size_t) rp] - lp[i]) * (1.0f - damp);
                y[i] = lp[i];
            }
            // fast Hadamard mix
            float m[N];
            for (int i = 0; i < N; ++i) m[i] = y[i];
            for (int h = 1; h < N; h *= 2)
                for (int i = 0; i < N; i += h * 2)
                    for (int j = i; j < i + h; ++j)
                    {
                        const float a = m[j], b = m[j + h];
                        m[j] = a + b;
                        m[j + h] = a - b;
                    }
            for (int i = 0; i < N; ++i)
            {
                const int sz = (int) buf[i].size();
                buf[i][(size_t) pos[i]] = in + m[i] * 0.35355339f * g[i];
                if (++pos[i] >= sz) pos[i] = 0;
            }
            L[s] += (y[0] - y[2] + y[4] - y[6]) * 0.5f * level;
            R[s] += (y[1] - y[3] + y[5] - y[7]) * 0.5f * level;
        }
    }

private:
    static constexpr int N = 8;
    static constexpr double kBase[N] { 1031, 1327, 1523, 1871, 2053, 2311, 2683, 2971 };
    std::vector<float> buf[N];
    int pos[N] {}, len[N] {};
    float g[N] {}, lp[N] {};
    float damp = 0.5f, size = 0.5f, dark = 0.5f;
    double sr = 48000.0;
};

class Engine
{
public:
    std::array<PadParams, kNumPads> pads;
    std::array<std::atomic<int>, kNumPads> hitCounter {};
    // Published by the plugin (message thread); read on the audio thread
    std::array<std::atomic<const SampleSet*>, kNumPads> sampleSets {};
    float spaceSize = 0.5f, spaceDark = 0.5f, spaceLevel = 0.5f;
    float hatPedal = 0.0f;   // 0 = pedal up (open) .. 1 = pedal down (closed), from MIDI CC4

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& pv : voices)
            for (auto& v : pv)
                v.active = false;
        reverb.prepare (sampleRate);
    }

    void noteOn (int note, float velocity)
    {
        for (int p = 0; p < kNumPads; ++p)
            if (pads[(size_t) p].note == note)
                triggerPad (p, velocity);
    }

    void triggerPad (int p, float velocity)
    {
        const auto& prm = pads[(size_t) p];
        if (prm.choke > 0)
            for (int o = 0; o < kNumPads; ++o)
                if (o != p && pads[(size_t) o].choke == prm.choke)
                    for (auto& v : voices[(size_t) o])
                        if (v.active) v.choke();

        auto& pv = voices[(size_t) p];
        auto& slot = nextVoice[(size_t) p];
        if (prm.bodyLevel > 0.0f)
        {
            // acoustic: hits ring on and overlap like a real drum; only the oldest is faded
            auto& oldest = pv[(size_t) ((slot + 1) % kVoicesPerPad)];
            if (oldest.active) oldest.choke();
        }
        else
        {
            for (auto& v : pv)
                if (v.active) v.choke();   // electronic: fade the previous hit
        }
        pv[(size_t) slot].trigger (prm, velocity, sr, seed += 0x9E3779B9u, pickSample (p, velocity), hatPedal);
        slot = (slot + 1) % kVoicesPerPad;
        hitCounter[(size_t) p].fetch_add (1);
    }

    // Adds into L/R (caller clears them)
    void render (float* L, float* R, int n)
    {
        if (std::abs (spaceSize - lastSize) > 1e-6f || std::abs (spaceDark - lastDark) > 1e-6f)
        {
            reverb.setParams (spaceSize, spaceDark);
            lastSize = spaceSize;
            lastDark = spaceDark;
        }
        while (n > 0)
        {
            const int c = std::min (n, kChunk);
            std::fill (sendL, sendL + c, 0.0f);
            std::fill (sendR, sendR + c, 0.0f);
            for (auto& pv : voices)
                for (auto& v : pv)
                    if (v.active)
                        v.render (L, R, sendL, sendR, c);
            reverb.process (sendL, sendR, L, R, c, spaceLevel * 0.6f);
            L += c; R += c; n -= c;
        }
    }

private:
    // Velocity picks the bucket (falls back to the nearest bucket that has sounds);
    // within a bucket, rotate randomly without repeating the same file twice in a row.
    const Sample* pickSample (int p, float velocity)
    {
        const SampleSet* set = sampleSets[(size_t) p].load();
        if (set == nullptr)
            return nullptr;
        const int want = bucketForVelocity (velocity);
        for (int dist = 0; dist < kNumBuckets; ++dist)
            for (int b : { want - dist, want + dist })
            {
                if (b < 0 || b >= kNumBuckets) continue;
                const auto& bucket = set->buckets[(size_t) b];
                if (bucket.empty()) continue;
                const int count = (int) bucket.size();
                seed = seed * 1664525u + 1013904223u;
                int idx = (int) ((seed >> 8) % (uint32_t) count);
                auto& last = lastPick[(size_t) p][(size_t) b];
                if (count > 1 && idx == last) idx = (idx + 1) % count;
                last = idx;
                return bucket[(size_t) idx].get();
            }
        return nullptr;
    }
    std::array<std::array<int, kNumBuckets>, kNumPads> lastPick {};

    static constexpr int kChunk = 256;
    double sr = 44100.0;
    uint32_t seed = 12345;
    std::array<std::array<Voice, kVoicesPerPad>, kNumPads> voices;
    std::array<int, kNumPads> nextVoice {};
    SpaceReverb reverb;
    float lastSize = -1.0f, lastDark = -1.0f;
    float sendL[kChunk] {}, sendR[kChunk] {};
};
} // namespace perc
