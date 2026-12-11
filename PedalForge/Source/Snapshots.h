#pragma once
// Snapshots: 8 footswitches, each recalls how the pedals on the board are set. This part is the MIDI assignment
// of the footswitches, plain C++ so the audio thread can match incoming MIDI without locks (and tests can run it).

#include <array>
#include <atomic>
#include <cstddef>

namespace snap
{
inline constexpr int kCount = 8;
enum Kind { kNone = 0, kCC = 1, kNote = 2 };

// One footswitch's MIDI assignment in a single int (0 = none), so the audio thread reads it from an atomic
inline int pack (int kind, int num, int val) { return kind == kNone ? 0 : (kind << 16) | ((num & 127) << 8) | (val & 127); }
inline int kindOf (int c)  { return c >> 16; }
inline int numOf (int c)   { return (c >> 8) & 127; }
inline int valueOf (int c) { return c & 127; }

struct MidiMap
{
    std::array<std::atomic<int>, kCount> code {};

    // Which snapshot an incoming CC / note-on selects, or -1.
    // A CC number used by one footswitch only matches whatever value it sends (switches send 127 on press and
    // 0 on release, or toggle between the two). Controllers that send one CC number for several buttons (with a
    // different value each) are told apart by the value learned for each.
    int match (int kind, int num, int val) const
    {
        int first = -1, hits = 0;
        for (int i = 0; i < kCount; ++i)
        {
            const int c = code[(std::size_t) i].load (std::memory_order_relaxed);
            if (c == 0 || kindOf (c) != kind || numOf (c) != num) continue;
            if (kind == kCC && valueOf (c) == val) return i;
            if (first < 0) first = i;
            ++hits;
        }
        if (kind == kNote) return first;
        return hits == 1 ? first : -1;
    }

    // true if another footswitch uses the same CC number (then the value matters, and is worth showing)
    bool shared (int index) const
    {
        const int c = code[(std::size_t) index].load();
        if (kindOf (c) != kCC) return false;
        for (int i = 0; i < kCount; ++i)
        {
            const int o = code[(std::size_t) i].load();
            if (i != index && kindOf (o) == kCC && numOf (o) == numOf (c)) return true;
        }
        return false;
    }
};
} // namespace snap
