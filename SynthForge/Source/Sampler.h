#pragma once
// Your Samples: plays the user's own recordings (a choir, a voice, anything), loaded from a folder of audio files.
// Plain C++: the processor reads the files (JUCE) into RawSamples; build() turns them into a SampleSet the engine plays.
//
// Mapping, without any setup file:
//  - a note name in the file name sets the note it was recorded at ("Aah_C4.wav", "choir F#3 soft.wav";
//    middle C = C4 = MIDI 60), or a MIDI number ("aah_60.wav"); without either, the sample sits at C4;
//  - each sample covers the keys halfway to its neighbours;
//  - several files at the same note are velocity layers, ordered by how loud they are (soft keys play the quiet one);
//  - loop points stored in a WAV file are used; otherwise the Loop knob loops the middle of the sample with a
//    crossfade, so long notes keep sounding (0 = play the sample once).
// The whole set is levelled once on loading, so it plays at about the loudness of the other instruments.

#include "Models.h"
#include <cctype>
#include <memory>
#include <string>
#include <vector>

namespace synth
{
struct RawSample
{
    std::string name;            // the file name, for the note
    std::vector<float> l, r;     // r empty = mono
    double sampleRate = 48000.0;
    int loopStart = -1, loopEnd = -1;
};

struct SampleZone
{
    int root = 60, lo = 0, hi = 127;
    float loudness = 0.0f;       // RMS of the first second, for ordering velocity layers
    std::vector<float> l, r;     // r == l for mono files (copied, so playback needs no branches)
    double sampleRate = 48000.0;
    int loopStart = -1, loopEnd = -1;
    int length() const { return (int) l.size(); }
};

struct SampleSet
{
    std::vector<SampleZone> zones;   // sorted by root, then loudness
    std::string name;                // folder name, for the screen

    const SampleZone* find (int note, float velocity) const
    {
        const SampleZone* layers[16];
        int count = 0;
        for (const auto& z : zones)
            if (note >= z.lo && note <= z.hi && count < 16) layers[count++] = &z;
        if (count == 0) return nullptr;
        return layers[std::min (count - 1, (int) (clamp01 (velocity) * (float) count))];
    }

    // The note in a file name: "C4", "F#3", "Bb2", "c-1" (middle C = C4 = 60), else a number 0..127, else -1
    static int noteFromName (const std::string& file)
    {
        std::string n = file;
        if (const auto dot = n.find_last_of ('.'); dot != std::string::npos) n = n.substr (0, dot);
        auto isAlpha = [] (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
        auto isDigit = [] (char c) { return c >= '0' && c <= '9'; };
        static const int semis[7] { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        for (size_t i = 0; i < n.size(); ++i)
        {
            const char c = (char) std::toupper ((unsigned char) n[i]);
            if (c < 'A' || c > 'G' || (i > 0 && isAlpha (n[i - 1]))) continue;
            size_t j = i + 1;
            int semi = semis[c - 'A'];
            if (j < n.size() && (n[j] == '#' || n[j] == 's')) { ++semi; ++j; }
            else if (j < n.size() && n[j] == 'b') { --semi; ++j; }
            bool neg = false;
            if (j < n.size() && n[j] == '-') { neg = true; ++j; }
            if (j >= n.size() || ! isDigit (n[j])) continue;
            int oct = n[j] - '0';
            ++j;
            if (j < n.size() && (isDigit (n[j]) || isAlpha (n[j]))) continue;   // "C45", "Cab1x": not a note
            if (neg) oct = -oct;
            const int note = (oct + 1) * 12 + semi;
            if (note >= 0 && note <= 127) return note;
        }
        // a plain MIDI number between separators
        for (size_t i = 0; i < n.size(); ++i)
        {
            if (! isDigit (n[i]) || (i > 0 && (isDigit (n[i - 1]) || isAlpha (n[i - 1])))) continue;
            size_t j = i;
            int v = 0;
            while (j < n.size() && isDigit (n[j]) && j - i < 4) v = v * 10 + (n[j++] - '0');
            if ((j >= n.size() || ! isAlpha (n[j])) && j - i >= 2 && v <= 127) return v;
        }
        return -1;
    }

    static std::shared_ptr<SampleSet> build (std::vector<RawSample>& raw, const std::string& name)
    {
        auto set = std::make_shared<SampleSet>();
        set->name = name;
        for (auto& r : raw)
        {
            if (r.l.size() < 64) continue;
            SampleZone z;
            const int note = noteFromName (r.name);
            z.root = note >= 0 ? note : 60;
            z.l = std::move (r.l);
            z.r = r.r.size() == z.l.size() ? std::move (r.r) : z.l;
            z.sampleRate = r.sampleRate;
            if (r.loopStart >= 0 && r.loopEnd > r.loopStart + 32 && r.loopEnd <= z.length())
            { z.loopStart = r.loopStart; z.loopEnd = r.loopEnd; }
            double sum = 0;
            const int n = std::min (z.length(), (int) z.sampleRate);
            for (int i = 0; i < n; ++i) sum += 0.5 * ((double) z.l[(size_t) i] * z.l[(size_t) i] + (double) z.r[(size_t) i] * z.r[(size_t) i]);
            z.loudness = (float) std::sqrt (sum / std::max (1, n));
            set->zones.push_back (std::move (z));
        }
        auto& zs = set->zones;
        std::sort (zs.begin(), zs.end(), [] (const SampleZone& a, const SampleZone& b)
                   { return a.root != b.root ? a.root < b.root : a.loudness < b.loudness; });
        // keys: halfway to the neighbouring notes
        std::vector<int> roots;
        for (const auto& z : zs) if (roots.empty() || roots.back() != z.root) roots.push_back (z.root);
        for (auto& z : zs)
        {
            const auto it = std::find (roots.begin(), roots.end(), z.root);
            const size_t k = (size_t) (it - roots.begin());
            z.lo = k == 0 ? 0 : (roots[k - 1] + z.root) / 2 + 1;
            z.hi = k + 1 == roots.size() ? 127 : (z.root + roots[k + 1]) / 2;
        }
        // level the set: its loudest layers at about -24 dB RMS per note (a chord then sits with the other
        // instruments), the layers keep their differences
        float loudest = 0.0f;
        for (const auto& z : zs) loudest = std::max (loudest, z.loudness);
        if (loudest > 1e-6f)
        {
            const float g = std::clamp (0.063f / loudest, 0.05f, 30.0f);
            for (auto& z : zs)
            {
                for (auto& v : z.l) v *= g;
                for (auto& v : z.r) v *= g;
                z.loudness *= g;
            }
        }
        return set;
    }
};

struct SamplerVoice
{
    static constexpr int kHeads = 3;   // the sample, and two ensemble copies a little out of tune and time

    const SampleZone* zone = nullptr;
    double pos[kHeads] {};
    float detune[kHeads] {}, pan[kHeads] {};
    float note = 60.0f, velocity = 0.8f, age = 0.0f, vibPhase = 0.0f;
    int loopA = 0, loopB = 0;
    bool loops = false;
    Svf toneL, toneR;
    Rng rng;

    void start (const NoteStart& s)
    {
        rng.seed (s.seed);
        note = (float) s.note;
        velocity = s.velocity;
        age = 0.0f;
        zone = s.samples != nullptr ? s.samples->find (s.note, s.velocity) : nullptr;
        toneL.reset(); toneR.reset();
        vibPhase = rng.unipolar();
        if (zone == nullptr) return;
        // Start: skip into the sample (past a breath or a slow attack)
        const double skip = s.knobs[2] * std::min (0.5 * zone->length(), 0.5 * zone->sampleRate);
        static const float spread[kHeads] { 0.0f, -1.0f, 1.0f };
        static const float place[kHeads] { 0.0f, -0.8f, 0.8f };
        for (int h = 0; h < kHeads; ++h)
        {
            detune[h] = spread[h] * (0.7f + 0.3f * rng.unipolar());
            pan[h] = place[h];
            pos[h] = skip + (h == 0 ? 0.0 : (0.008 + 0.017 * rng.unipolar()) * zone->sampleRate);
        }
        // the loop: the file's own, or the middle of the sample
        if (zone->loopStart >= 0) { loopA = zone->loopStart; loopB = zone->loopEnd; }
        else { loopA = (int) (zone->length() * 0.35); loopB = (int) (zone->length() * 0.9); }
        loops = loopB - loopA > 256;
    }

    static float cubic (const std::vector<float>& d, double p)
    {
        const int i = (int) p;
        const float t = (float) (p - i);
        const int n = (int) d.size();
        auto at = [&] (int k) { return d[(size_t) std::clamp (k, 0, n - 1)]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    bool render (float* L, float* R, int n, const BlockCtx& c)
    {
        if (zone == nullptr) { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); return false; }
        const float* k = c.knobs;
        const float sr = c.sr;
        age += (float) n / sr;
        vibPhase += 5.2f * (float) n / sr;
        if (vibPhase >= 1.0f) vibPhase -= 1.0f;
        const float vib = (k[4] * 30.0f + c.mod * 30.0f) * clamp01 ((age - 0.2f) / 0.5f) * std::sin (kTwoPi * vibPhase);
        const float ens = k[3];
        const float cut = std::min (400.0f * std::exp2 (k[0] * 5.6f), 0.45f * sr);
        toneL.set (cut, 0.7f, sr);
        toneR.set (cut, 0.7f, sr);
        const bool loopOn = loops && k[1] > 0.01f && loopA >= 64;
        const double span = loopB - loopA;
        const double xf = std::min ((double) loopA, std::max (64.0, (double) k[1] * std::min (0.5 * span, 0.25 * zone->sampleRate)));
        const float gainV = 0.35f + 0.65f * velocity;
        float gl[kHeads], gr[kHeads];
        double step[kHeads];
        for (int h = 0; h < kHeads; ++h)
        {
            const float cents = vib + detune[h] * ens * 14.0f;
            step[h] = std::exp2 ((note - (float) zone->root) / 12.0f + cents / 1200.0f) * c.pitchMul * zone->sampleRate / sr;
            const float lvl = h == 0 ? 1.0f : ens * 0.8f;
            const float p = clamp01 ((pan[h] * k[5] + 1.0f) * 0.5f);
            gl[h] = std::cos (p * kPi * 0.5f) * lvl * gainV;
            gr[h] = std::sin (p * kPi * 0.5f) * lvl * gainV;
        }
        const double end = zone->length() - 2;
        bool alive = false;
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int h = 0; h < kHeads; ++h)
            {
                if (h > 0 && ens <= 0.001f) continue;
                double& p = pos[h];
                if (! loopOn && p >= end) continue;
                float sl = cubic (zone->l, p), sr2 = cubic (zone->r, p);
                if (loopOn && p >= loopB - xf)
                {
                    // crossfade into the loop start before jumping there, so the loop doesn't click
                    const float t = (float) ((p - (loopB - xf)) / xf);
                    const float a = std::sqrt (1.0f - std::min (1.0f, t)), b = std::sqrt (std::min (1.0f, t));
                    sl = sl * a + cubic (zone->l, p - span) * b;
                    sr2 = sr2 * a + cubic (zone->r, p - span) * b;
                }
                l += sl * gl[h]; r += sr2 * gr[h];
                p += step[h];
                if (loopOn && p >= loopB) p -= span;
                alive = true;
            }
            toneL.tick (l); toneR.tick (r);
            L[i] = toneL.lp; R[i] = toneR.lp;
        }
        return alive;
    }
};
} // namespace synth
