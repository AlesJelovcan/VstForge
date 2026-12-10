// The flexible board: text form, edits, layout/drop targets, and the engine with pedal slots:
// several pedals of one type, nested splits, latency alignment inside nested paths, slot mode == old mode,
// and layout changes while audio runs.
#include "../Source/PedalEngine.h"
#include "../Source/BoardLayout.h"
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>
using namespace pedal;
const int SR = 48000;
static int fails = 0;
static void check (bool ok, const char* what) { printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; }

struct GainHost : LoopHost   // a "plugin" with 64 samples latency that passes audio through x0.5
{
    std::vector<float> bl = std::vector<float> (64, 0.0f), br = bl; size_t pos = 0;
    bool processLoop (float* L, float* R, int n) override
    { for (int i = 0; i < n; ++i) { const float l = L[i] * 0.5f, r = R[i] * 0.5f; L[i] = bl[pos]; R[i] = br[pos]; bl[pos] = l; br[pos] = r; pos = (pos + 1) % 64; } return true; }
    int loopLatency() override { return 64; }
};

static Engine::Types types (std::initializer_list<std::pair<int, int>> slotType)
{
    Engine::Types t; t.fill (-1);
    for (auto [s, ty] : slotType) t[(size_t) s] = ty;
    return t;
}
// slot values from real values (pedal-table indices), the rest at defaults
static void setSlot (Engine& e, int slot, int type, bool on, std::initializer_list<std::pair<int, float>> vals = {})
{
    e.slotVals[slot][0] = on ? 1.0f : 0.0f;
    const auto& tk = typeKnobs()[(size_t) type];
    for (int k = 0; k < tk.count; ++k) e.slotVals[slot][k + 1] = toNorm (kParams[tk.param[k]], kParams[tk.param[k]].def);
    for (auto [p, v] : vals) e.slotVals[slot][knobOf (type, p) + 1] = toNorm (kParams[p], v);
}
static void run (Engine& e, std::vector<float>& L, std::vector<float>& R)
{ for (size_t i = 0; i + 256 <= L.size(); i += 256) e.process (&L[i], &R[i], 256, 120); }
static float maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{ float d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); return d; }

int main()
{
    // ---- every knob's curve centre lies inside its range (else the knob's values are NaN in the host)
    {
        int bad = 0;
        for (const auto& s : pedal::kParams)
            if (s.kind == pedal::kFloat && s.centre > 0.0f && ! (s.centre > s.min && s.centre < s.max)) ++bad;
        check (bad == 0, "knob curve centres inside their ranges");
        const auto& f = pedal::kParams[pedal::pSpFreq];
        check (std::abs (pedal::fromNorm (f, pedal::toNorm (f, 300.0f)) - 300.0f) < 0.1f, "crossover value survives normalising");
    }
    // ---- text form
    {
        const auto c = board::parse ("0 3 [1: 4 [2: 5 | 6] | 7] 2");
        check (board::format (c) == "0 3 [1: 4 [2: 5 | 6] | 7] 2", "board text round trip (nested)");
        check (board::format (board::parse ("[0: | ] 1")) == "[0: |] 1", "empty paths survive");
        check (board::format (board::parse ("1 1 2 [0: 3 | 3] [0: 4 | 5] 99")) == "1 2 [0: 3 |] 4 5", "duplicates and junk are dropped");
        check (board::depth (c) == 2, "depth");
    }
    // ---- edits
    {
        auto c = board::parse ("0 [1: 2 | 3] 4");
        board::ChainPath p; int idx = -1;
        check (board::locate (c, 3, -1, p, idx) && p.size() == 1 && p[0].index == 1 && p[0].side == 1 && idx == 0, "locate a pedal in path B");
        // move pedal 0 into path A at the end
        board::moveNode (c, {}, 0, { { 1, 0 } }, 1);
        check (board::format (c) == "[1: 2 0 | 3] 4", "move into a path (indices corrected)");
        // a split can't go into itself
        check (! board::moveNode (c, {}, 0, { { 0, 1 } }, 0), "a split can't be moved into its own path");
        board::dissolveSplit (c, 1);
        check (board::format (c) == "2 0 3 4", "removing a split keeps its pedals in line");
        check (board::freeSlot (c) == 1 && board::freeSplit (c) == 0, "free slot / split");
    }
    // ---- layout: every pedal visible, drop targets find the right chain
    {
        board::Layout L;
        const auto c = board::parse ("0 [1: 2 | 3 [2: 4 | 5]] 6");
        L.compute (c, 1200, 500);
        bool allVisible = true;
        for (int s : { 0, 2, 3, 4, 5, 6 }) allVisible &= L.visible[(size_t) s];
        check (allVisible && L.rows == 3 && L.splits.size() == 2, "layout: 3 rows, 2 splits, all pedals placed");
        const auto& t4 = L.tile[4];
        const auto d = L.dropAt (t4.x + 1.0f, t4.y + t4.h * 0.5f);   // left edge of pedal 4: before it, in split 2's path A
        check (d.valid() && d.index == 0 && d.path.size() == 2 && d.path[1].side == 0 && d.path[0].side == 1, "drop target inside a nested path");
        const auto s = L.dropAt (L.tile[0].r() + 2.0f, L.strip.y + 10.0f);
        check (s.valid() && s.newSplit && s.index == 1, "drop on the strip makes a new split after pedal 0");
        L.compute (board::parse ("0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23"), 1000, 400);
        check (L.width > 1000.0f && L.unit >= 78.0f, "24 pedals: the board scrolls instead of shrinking the pedals");
    }

    std::vector<float> sig (SR);
    for (int i = 0; i < SR; ++i) sig[(size_t) i] = 0.3f * std::sin (2 * kPi * 220.0f * i / SR) + 0.2f * std::sin (2 * kPi * 3100.0f * i / SR);

    // ---- slot mode gives the same sound as the old one-of-each mode
    {
        auto a = std::make_unique<Engine>(), b = std::make_unique<Engine>();
        for (int m = 0; m < kNumModules; ++m) a->params[kOnParam[m]] = 0;
        a->params[pChorusOn] = 1; a->params[pDelayOn] = 1; a->params[pDlTime] = 260; a->params[pReverbOn] = 1; a->params[pRvMode] = 4;
        Engine::Order o {}; o[0] = mChorus; o[1] = mDelay; o[2] = mReverb;
        for (int k = 3, m = 0; m < kNumModules; ++m) if (m != mChorus && m != mDelay && m != mReverb) o[(size_t) k++] = m;
        a->setOrder (o);
        b->slotMode = true;
        b->setBoard (board::parse ("5 2 9"), types ({ { 5, mChorus }, { 2, mDelay }, { 9, mReverb } }));
        setSlot (*b, 5, mChorus, true); setSlot (*b, 2, mDelay, true, { { pDlTime, 260 } }); setSlot (*b, 9, mReverb, true, { { pRvMode, 4 } });
        a->prepare (SR, 256); b->prepare (SR, 256);
        auto L1 = sig, R1 = sig, L2 = sig, R2 = sig; run (*a, L1, R1); run (*b, L2, R2);
        const float d = std::max (maxDiff (L1, L2), maxDiff (R1, R2));
        printf ("      difference %.2e\n", d);
        check (d < 1e-5f, "slot mode == one-of-each mode (chorus, delay 260 ms, hall)");
    }
    // ---- two delays with different times: echoes of both
    {
        auto e = std::make_unique<Engine>(); e->slotMode = true;
        e->setBoard (board::parse ("0 1"), types ({ { 0, mDelay }, { 1, mDelay } }));
        setSlot (*e, 0, mDelay, true, { { pDlTime, 100 }, { pDlFeedback, 0 }, { pDlMix, 0.5f }, { pDlMod, 0 }, { pDlMode, 0 }, { pDlStereo, 0 } });
        setSlot (*e, 1, mDelay, true, { { pDlTime, 300 }, { pDlFeedback, 0 }, { pDlMix, 0.5f }, { pDlMod, 0 }, { pDlMode, 0 }, { pDlStereo, 0 } });
        e->prepare (SR, 256);
        std::vector<float> L (SR, 0.0f), R (SR, 0.0f); L[1000] = R[1000] = 1.0f; run (*e, L, R);
        auto at = [&] (int ms) { float m = 0; for (int i = 1000 + ms * 48 - 60; i < 1000 + ms * 48 + 60; ++i) m = std::max (m, std::abs (L[(size_t) i])); return m; };
        printf ("      echo levels: 100 ms %.3f, 300 ms %.3f, 400 ms %.3f, 200 ms %.3f\n", at (100), at (300), at (400), at (200));
        check (at (100) > 0.1f && at (300) > 0.1f && at (400) > 0.05f && at (200) < 0.02f, "two delays in series: 100, 300 and 100+300 ms echoes");
    }
    // ---- nested splits with empty paths are transparent
    {
        auto e = std::make_unique<Engine>(); e->slotMode = true;
        for (auto& sp : e->splitVals) for (int k = 0; k < kSplitParams; ++k) sp[k] = kParams[kSplitFirst + k].def;
        e->setBoard (board::parse ("[0: [1: | ] | [2: | 0]]"), types ({ { 0, mChorus } }));
        setSlot (*e, 0, mChorus, false);
        e->prepare (SR, 256);
        auto L = sig, R = sig; run (*e, L, R);
        check (maxDiff (L, sig) < 1e-5f, "nested Y splits with dry paths: unity");
    }
    // ---- a plugin with latency deep inside a nested path: everything lines up, reported latency is right
    {
        auto e = std::make_unique<Engine>(); e->slotMode = true;
        GainHost h; e->setLoopHost (3, &h);
        for (auto& sp : e->splitVals) for (int k = 0; k < kSplitParams; ++k) sp[k] = kParams[kSplitFirst + k].def;
        e->setBoard (board::parse ("[0: [1: 3 | ] | ]"), types ({ { 3, mLoop } }));
        setSlot (*e, 3, mLoop, true);
        e->prepare (SR, 256);
        std::vector<float> L (SR, 0.0f), R (SR, 0.0f); L[1000] = R[1000] = 1.0f; run (*e, L, R);
        int peaks = 0, at = -1; for (int i = 0; i < SR; ++i) if (std::abs (L[(size_t) i]) > 0.05f) { ++peaks; at = i; }
        // inner merge: (0.5 + 1) / 2 = 0.75, outer: (0.75 + 1) / 2 = 0.875
        printf ("      impulse at %d (expected %d), value %.4f (expected 0.875), peaks %d\n", at, 1064, at >= 0 ? L[(size_t) at] : 0.0f, peaks);
        check (e->latency() == 64 && peaks == 1 && at == 1064 && std::abs (L[(size_t) at] - 0.875f) < 1e-3f, "latency aligned through nested splits");
    }
    // ---- the layout changes while audio runs (no crash, no lock): a thread keeps editing the board
    {
        auto e = std::make_unique<Engine>(); e->slotMode = true;
        for (int s = 0; s < kMaxSlots; ++s) setSlot (*e, s, s % 2 ? mChorus : mDelay, true);
        e->setBoard (board::parse ("0 1"), types ({ { 0, mDelay }, { 1, mChorus } }));
        e->prepare (SR, 128);
        std::atomic<bool> stop { false };
        std::atomic<int> edits { 0 };
        std::thread ui ([&]
        {
            const char* boards[] { "0 1 2 3", "[0: 1 | 2] 3 [1: 4 | 5 6]", "6 5 4", "[2: [3: 0 | 1] | 2 3] 4 5 6 7 8 9", "" };
            while (! stop.load())
            {
                const auto c = board::parse (boards[edits % 5]);
                Engine::Types t; t.fill (-1);
                for (int s : board::slotsIn (c)) t[(size_t) s] = (s + edits) % 3 == 0 ? mReverb : s % 2 ? mChorus : mDelay;
                e->setBoard (c, t);
                ++edits;
                std::this_thread::sleep_for (std::chrono::microseconds (300));
            }
        });
        std::vector<float> L (128), R (128);
        bool finite = true;
        int blocks = 0;
        for (int b = 0; b < 400000 && (edits < 300 || b < 4000); ++b, ++blocks)
        {
            for (int i = 0; i < 128; ++i) L[(size_t) i] = R[(size_t) i] = sig[(size_t) ((b * 128 + i) % SR)];
            e->process (L.data(), R.data(), 128, 120);
            for (float v : L) finite &= std::isfinite (v);
        }
        stop = true; ui.join();
        printf ("      %d board edits during %d blocks\n", edits.load(), blocks);
        check (finite && edits >= 300, "board edits while audio runs");
    }
    printf (fails ? "%d FAILED\n" : "all board tests passed\n", fails);
    return fails;
}
