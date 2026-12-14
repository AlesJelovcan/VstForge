// Writes a short demo of every sound (a chord, then a little melody over it) as raw float stereo, 48 kHz.
// tests/run.sh --render converts them to WAV when ffmpeg is installed.
#include "../Source/SynthEngine.h"
#include "../Source/Packs.h"
#include <cstdio>
#include <string>
#include <vector>

using namespace synth;

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const float sr = 48000.0f;
    struct Ev { float t; int note; float vel; };   // vel 0 = note off
    const std::vector<Ev> score {
        { 0.0f, 48, 0.7f }, { 0.0f, 55, 0.6f }, { 0.0f, 64, 0.6f },
        { 0.5f, 72, 0.8f }, { 1.0f, 72, 0.0f }, { 1.0f, 74, 0.7f }, { 1.5f, 74, 0.0f },
        { 1.5f, 76, 0.85f }, { 2.5f, 76, 0.0f }, { 2.5f, 79, 0.75f },
        { 3.5f, 48, 0.0f }, { 3.5f, 55, 0.0f }, { 3.5f, 64, 0.0f }, { 3.5f, 79, 0.0f },
    };
    for (const auto& ref : allSounds())
    {
        const auto& s = *ref.sound;
        Engine e;
        e.model = s.model;
        for (int k = 0; k < kNumKnobs; ++k) e.knobs[s.model][k] = s.knobs[k];
        e.attack = s.attack; e.release = s.release; e.space = s.space; e.trimDb = s.trimDb;
        e.prepare (sr);

        const int total = (int) (sr * 6);
        std::vector<float> L ((size_t) total), R ((size_t) total), out;
        size_t next = 0;
        float peak = 0.0f;
        for (int pos = 0; pos < total; pos += 256)
        {
            while (next < score.size() && score[next].t * sr <= (float) pos)
            {
                const auto& ev = score[next++];
                if (ev.vel > 0.0f) e.noteOn (ev.note, ev.vel); else e.noteOff (ev.note);
            }
            const int n = std::min (256, total - pos);
            e.render (L.data() + pos, R.data() + pos, n);
        }
        out.reserve ((size_t) total * 2);
        for (int i = 0; i < total; ++i)
        {
            out.push_back (L[(size_t) i]); out.push_back (R[(size_t) i]);
            peak = std::max (peak, std::max (std::fabs (L[(size_t) i]), std::fabs (R[(size_t) i])));
        }
        std::string file = dir + "/" + s.name + ".raw";
        for (auto& ch : file) if (ch == ' ') ch = '_';
        if (FILE* f = std::fopen (file.c_str(), "wb"))
        {
            std::fwrite (out.data(), sizeof (float), out.size(), f);
            std::fclose (f);
        }
        std::printf ("  %-20s peak %.2f\n", s.name, peak);
    }
    return 0;
}
