// Snapshot footswitches: which MIDI message selects which snapshot
#include "../Source/Snapshots.h"
#include <cstdio>

static int fails = 0;
static void expect (int got, int want, const char* what)
{
    if (got != want) { std::printf ("FAIL %s: got %d, want %d\n", what, got, want); ++fails; }
}

int main()
{
    using namespace snap;
    MidiMap m;
    expect (m.match (kCC, 64, 127), -1, "nothing assigned");

    // one CC per footswitch: press (127) and release (0) both select it
    m.code[0] = pack (kCC, 20, 127);
    m.code[1] = pack (kCC, 21, 127);
    expect (m.match (kCC, 20, 127), 0, "cc 20 press");
    expect (m.match (kCC, 20, 0), 0, "cc 20 release / toggle");
    expect (m.match (kCC, 21, 64), 1, "cc 21 any value");
    expect (m.match (kCC, 22, 127), -1, "unassigned cc");
    expect (m.match (kNote, 20, 100), -1, "note with a cc's number");

    // one CC number for several buttons, told apart by the value
    m.code[2] = pack (kCC, 30, 1);
    m.code[3] = pack (kCC, 30, 2);
    expect (m.match (kCC, 30, 1), 2, "shared cc value 1");
    expect (m.match (kCC, 30, 2), 3, "shared cc value 2");
    expect (m.match (kCC, 30, 5), -1, "shared cc, unknown value");
    expect (m.shared (2) ? 1 : 0, 1, "shared flag");
    expect (m.shared (0) ? 1 : 0, 0, "not shared");

    // notes: any velocity
    m.code[7] = pack (kNote, 60, 100);
    expect (m.match (kNote, 60, 1), 7, "note any velocity");
    expect (m.match (kNote, 61, 100), -1, "other note");

    // packing round trip
    const int c = pack (kCC, 127, 127);
    expect (kindOf (c), kCC, "kind"); expect (numOf (c), 127, "num"); expect (valueOf (c), 127, "value");
    expect (pack (kNone, 5, 5), 0, "none packs to 0");

    if (fails == 0) std::printf ("snapshot midi ok\n");
    return fails == 0 ? 0 : 1;
}
