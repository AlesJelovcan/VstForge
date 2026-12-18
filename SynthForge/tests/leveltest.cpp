// Every sound in every pack should play at about the same loudness, so switching sounds never jumps.
// Plays a C chord (C3 C4 E4 G4, velocity 0.8) for 2 s, dry (a bass plays one note at a time: C3 alone), and measures RMS after an 80 Hz high-pass
// (a rough stand-in for how loud it sounds). Fails when a sound is more than 1.5 dB off the target.
//   ./bin/leveltest            check
//   ./bin/leveltest --suggest  print the trim each sound needs (paste into Packs.h)
#include "../Source/SynthEngine.h"
#include "../Source/Packs.h"
#include <cstdio>
#include <cstring>
#include <vector>

using namespace synth;
constexpr float kTargetDb = -23.0f;

static float loudness (const Sound& s, bool withTrim)
{
    const float sr = 48000.0f;
    Engine e;
    e.model = s.model;
    for (int k = 0; k < kNumKnobs; ++k) e.knobs[s.model][k] = s.knobs[k];
    e.attack = s.attack; e.release = s.release; e.space = 0.0f;
    e.trimDb = withTrim ? s.trimDb : 0.0f;
    e.prepare (sr);
    if (s.model == kBass) e.noteOn (48, 0.8f);
    else for (int n : { 48, 60, 64, 67 }) e.noteOn (n, 0.8f);

    const int total = (int) (sr * 2);
    std::vector<float> L ((size_t) total), R ((size_t) total);
    for (int pos = 0; pos < total; pos += 512)
        e.render (L.data() + pos, R.data() + pos, std::min (512, total - pos));
    OnePole hl, hr; hl.set (80.0f, sr); hr.set (80.0f, sr);
    double sum = 0;
    for (int i = 0; i < total; ++i)
    {
        const float l = hl.highpass (L[(size_t) i]), r = hr.highpass (R[(size_t) i]);
        sum += 0.5 * (l * l + r * r);
    }
    return 10.0f * (float) std::log10 (sum / total + 1e-20);
}

int main (int argc, char** argv)
{
    const bool suggest = argc > 1 && std::strcmp (argv[1], "--suggest") == 0;
    int bad = 0;
    for (const auto& ref : allSounds())
    {
        const auto& s = *ref.sound;
        if (s.model == kSampler)
        {
            std::printf ("  %-20s (your own samples: levelled when they load)\n", s.name);
            continue;
        }
        if (suggest)
        {
            const float raw = loudness (s, false);
            std::printf ("%-20s trim %+.1f\n", s.name, kTargetDb - raw);
            continue;
        }
        const float db = loudness (s, true);
        const bool ok = std::fabs (db - kTargetDb) <= 1.5f;
        bad += ok ? 0 : 1;
        std::printf ("  %-20s %6.1f dB %s\n", s.name, db, ok ? "" : " <- off target, run --suggest");
    }
    if (! suggest)
        std::printf (bad ? "%d sounds off target\n" : "all sounds level\n", bad);
    return bad ? 1 : 0;
}
