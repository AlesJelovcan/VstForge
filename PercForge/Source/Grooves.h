#pragma once
// Grooves: MIDI files from a folder of yours, listed, previewed on the kit, and dragged into the DAW.
// GrooveSeq / GroovePlayer are plain C++ (the player runs on the audio thread: no allocation, no locks);
// loadGroove() (GroovesView.h) reads a .mid file with JUCE on the message thread.

#include <atomic>
#include <vector>
#include <algorithm>
#include <cmath>

namespace perc
{
struct GrooveSeq
{
    struct Event { double time; int note; float velocity; };
    std::vector<Event> events;   // note-ons, sorted by time (seconds)
    double length = 0.0;         // seconds, whole bars
    double bpm = 120.0;
    int bars = 0;
};

class GroovePlayer
{
public:
    struct Hit { int offset; int note; float velocity; };

    // message thread
    void play (const GrooveSeq* seq) { pending.store (seq); startRequest.store (true); }
    void stop()                      { stopRequest.store (true); }
    void setLoop (bool on)           { loop.store (on); }
    const GrooveSeq* nowPlaying() const { return acked.load(); }   // what the audio thread uses (nullptr = stopped)
    double position() const          { return shownPos.load(); }
    const GrooveSeq* requested() const { return startRequest.load() ? pending.load() : nullptr; }

    // audio thread: the groove's notes that fall in the next n samples
    int collect (double sr, int n, Hit* out, int maxHits)
    {
        if (stopRequest.exchange (false)) { cur = nullptr; acked.store (nullptr); }
        if (startRequest.exchange (false)) { cur = pending.load(); t = 0.0; idx = 0; acked.store (cur); }
        if (cur == nullptr || cur->length <= 0.0)
            return 0;
        int count = 0;
        double start = t;
        const double dur = n / sr;
        int offset = 0;
        while (true)
        {
            const double end = std::min (start + (dur - offset / sr), cur->length);
            while (idx < cur->events.size() && cur->events[idx].time < end)
            {
                const auto& e = cur->events[idx++];
                if (e.time >= start && count < maxHits)
                    out[count++] = { std::clamp (offset + (int) ((e.time - start) * sr), 0, n - 1), e.note, e.velocity };
            }
            const int used = offset + (int) std::lround ((end - start) * sr);
            if (end < cur->length || used >= n)
            {
                t = end;
                break;
            }
            // reached the end of the groove inside this block
            if (! loop.load()) { cur = nullptr; acked.store (nullptr); break; }
            offset = used;
            start = 0.0;
            idx = 0;
            t = 0.0;
        }
        shownPos.store (cur != nullptr ? t : 0.0);
        return count;
    }

private:
    std::atomic<const GrooveSeq*> pending { nullptr }, acked { nullptr };
    std::atomic<bool> startRequest { false }, stopRequest { false }, loop { true };
    std::atomic<double> shownPos { 0.0 };
    const GrooveSeq* cur = nullptr;
    double t = 0.0;
    size_t idx = 0;
};
} // namespace perc

