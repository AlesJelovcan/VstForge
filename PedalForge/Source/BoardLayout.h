#pragma once
// Pedalboard geometry, Helix style, for any tree of splits:
//
//   IN ─ [p] [p] ─┬─ [A] [A] ──────────┬─ [p] ─ OUT       a split's path A continues on its own row,
//               SPLIT                MERGE                 path B goes on the row(s) below it.
//                 └─ [B] ─┬─ [B] ─┬─────┘                  Paths can hold splits again.
//                       SPLIT   MERGE
//                         └─ [B] ─┘
//   ┌ - - - - - - - - - - - - - - - - - - - - - - - ┐
//     drop a pedal here: a new split, pedal on path B         the strip under the board
//   └ - - - - - - - - - - - - - - - - - - - - - - - ┘
//
// Pure C++ (no JUCE) so it can be unit-tested. Rows have a minimum height and pedals a minimum width: a big
// board gets bigger than the window and the editor scrolls it.
#include "BoardModel.h"
#include <algorithm>
#include <vector>

namespace board
{
struct Rect { float x = 0, y = 0, w = 0, h = 0; float cx() const { return x + w * 0.5f; } float r() const { return x + w; } float b() const { return y + h; }
              bool contains (float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
struct Pt { float x, y; };

// what signal a cable carries (for the mono/stereo look): a slot number (that pedal's output), or one of these
inline constexpr int kSrcIn = -1;
inline int srcSplitA (int j) { return -100 - 3 * j; }
inline int srcSplitB (int j) { return -101 - 3 * j; }
inline int srcMerge (int j)  { return -102 - 3 * j; }

struct Cable { Pt a, b; int source; };

struct SplitGeom
{
    int id = -1;
    Rect split, merge;            // the two junction blocks (each as tall as all the rows the split spans)
    float yA = 0, yB = 0;         // cable heights of path A and path B
    float innerX0 = 0, innerX1 = 0;
    bool emptyA = false, emptyB = false;
};

// a chain's drop area: a row band and the x range it owns (inner chains own the space between split and merge)
struct ChainBox
{
    ChainPath path;
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    std::vector<float> nodeMid;   // centre of each node, for "insert before"
    std::vector<float> gapX;      // where the insert marker goes for index 0..n
};

struct Drop
{
    ChainPath path;
    int index = -1;
    bool newSplit = false;        // dropped on the strip: a new split at 'index' of the main chain, pedal on path B
    Rect marker;
    bool valid() const { return index >= 0; }
};

class Layout
{
public:
    static constexpr float kBlock = 0.5f;       // split/merge blocks, in pedal widths
    static constexpr float kEmpty = 0.8f;       // an empty path still takes this much room (to drop into)
    static constexpr float kMargin = 46.0f, kPad = 8.0f, kGap = 10.0f, kStrip = 44.0f;

    // each slot's width in pedal widths (big pedals with many controls are wider); set before compute
    std::vector<float> slotWidth = std::vector<float> (pedal::kMaxSlots, 1.0f);
    std::vector<Rect> tile = std::vector<Rect> (pedal::kMaxSlots);
    std::vector<bool> visible = std::vector<bool> (pedal::kMaxSlots, false);
    std::vector<SplitGeom> splits;
    std::vector<Cable> cables;
    std::vector<ChainBox> boxes;
    Rect strip;
    Chain chain;                     // what was laid out (the dragged pedal or split left out)
    float width = 0, height = 0;     // content size (at least the view size)
    float rowH = 0, unit = 0, cableY0 = 0;
    int rows = 1;
    int lastSource = kSrcIn;         // what reaches OUT

    // dragSlot / dragSplit: the node being dragged, left out so the others close the gap (-1 = none)
    void compute (const Chain& full, float viewW, float viewH, int dragSlot = -1, int dragSplit = -1)
    {
        chain = full;
        if (dragSlot >= 0 || dragSplit >= 0)
        {
            ChainPath p; int idx = -1; Node n;
            if (locate (chain, dragSlot, dragSplit, p, idx)) takeNode (chain, p, idx, n);
        }
        std::fill (visible.begin(), visible.end(), false);
        splits.clear(); cables.clear(); boxes.clear();

        rows = rowsOf (chain);
        const float units = std::max (1.0f, widthOf (chain));
        rowH = std::clamp ((viewH - 2.0f * kPad - kStrip - kGap * (float) rows) / (float) rows, 150.0f, 290.0f);
        unit = std::clamp (rowH * 0.46f, 78.0f, std::max (78.0f, (viewW - 2.0f * kMargin) / units));
        unit = std::min (unit, rowH * 0.46f);
        width = std::max (viewW, units * unit + 2.0f * kMargin);
        height = std::max (viewH, 2.0f * kPad + (float) rows * rowH + (float) rows * kGap + kStrip);
        cableY0 = cableY (0);

        const float x0 = kMargin + (width - 2.0f * kMargin - units * unit) * 0.5f;
        Pt cur { 14.0f, cableY0 };
        int src = kSrcIn;
        ChainBox mainBox;
        mainBox.x0 = 0; mainBox.x1 = width;
        place (chain, {}, 0, x0, cur, src, mainBox);
        cables.push_back ({ cur, { width - 14.0f, cableY0 }, src });
        lastSource = src;
        strip = { kMargin, rowY (rows), width - 2.0f * kMargin, kStrip };
    }

    Drop dropAt (float px, float py) const
    {
        Drop d;
        if (strip.contains (px, py + 4.0f))
        {
            d.newSplit = true;
            d.index = 0;
            for (const auto& b : boxes)
                if (b.path.empty())
                    for (float m : b.nodeMid) if (m < px) ++d.index;
            d.marker = { px - 30.0f, strip.y + 4.0f, 60.0f, strip.h - 8.0f };
            return d;
        }
        const ChainBox* best = nullptr;
        for (const auto& b : boxes)
            if (py >= b.y0 - 5.0f && py < b.y1 + 5.0f && px >= b.x0 && px <= b.x1)
                if (best == nullptr || b.x1 - b.x0 < best->x1 - best->x0) best = &b;
        if (best == nullptr) return d;
        d.path = best->path;
        d.index = 0;
        for (float m : best->nodeMid) if (m < px) ++d.index;
        const float gx = best->gapX[(size_t) d.index];
        d.marker = { gx - 3.0f, best->y0 + 6.0f, 6.0f, best->y1 - best->y0 - 12.0f };
        return d;
    }

    float rowY (int r) const { return kPad + (float) r * (rowH + kGap); }
    float cableY (int r) const { return rowY (r) + rowH * 0.36f; }

private:
    static int rowsOf (const Chain& c)
    {
        int r = 1;
        for (const auto& n : c) if (n.isSplit()) r = std::max (r, rowsOf (n.a) + rowsOf (n.b));
        return r;
    }
    float widthOf (const Chain& c) const
    {
        float w = 0;
        for (const auto& n : c) w += n.isSplit() ? 2.0f * kBlock + std::max ({ widthOf (n.a), widthOf (n.b), kEmpty }) : slotWidth[(size_t) n.slot];
        return w;
    }

    // lays a chain out on row r from x; cur/src = the cable end and signal coming in, updated to what leaves
    float place (const Chain& c, const ChainPath& path, int r, float x, Pt& cur, int& src, ChainBox box)
    {
        const float y = cableY (r);
        box.path = path;
        box.y0 = rowY (r); box.y1 = box.y0 + rowH;
        std::vector<float> nodeX0, nodeX1;
        for (int i = 0; i < (int) c.size(); ++i)
        {
            const auto& n = c[(size_t) i];
            if (! n.isSplit())
            {
                const float w = unit * slotWidth[(size_t) n.slot];
                const Rect t { x + 2.0f, rowY (r), w - 4.0f, rowH };
                tile[(size_t) n.slot] = t; visible[(size_t) n.slot] = true;
                cables.push_back ({ cur, { t.x + 4.0f, y }, src });
                cur = { t.r() - 4.0f, y }; src = n.slot;
                nodeX0.push_back (x); nodeX1.push_back (x + w);
                x += w;
                continue;
            }
            SplitGeom g;
            g.id = n.split;
            const int ra = rowsOf (n.a), rb = rowsOf (n.b);
            const float spanH = rowY (r + ra + rb - 1) + rowH - rowY (r);
            const float bw = kBlock * unit;
            g.split = { x, rowY (r), bw, spanH };
            cables.push_back ({ cur, { g.split.x + 3.0f, y }, src });
            nodeX0.push_back (x);
            x += bw;
            const float inner = std::max ({ widthOf (n.a), widthOf (n.b), kEmpty }) * unit;
            g.innerX0 = x; g.innerX1 = x + inner;
            g.yA = y; g.yB = cableY (r + ra);
            g.emptyA = n.a.empty(); g.emptyB = n.b.empty();

            ChainBox inBox; inBox.x0 = x; inBox.x1 = x + inner;
            auto sub = path; sub.push_back ({ i, 0 });
            Pt ca { g.split.r() - 3.0f, y }; int sa = srcSplitA (n.split);
            place (n.a, sub, r, x, ca, sa, inBox);
            sub.back().side = 1;
            Pt cb { g.split.cx(), g.yB }; int sb = srcSplitB (n.split);
            place (n.b, sub, r + ra, x, cb, sb, inBox);

            x += inner;
            g.merge = { x, rowY (r), bw, spanH };
            cables.push_back ({ ca, { g.merge.x + 3.0f, y }, sa });
            cables.push_back ({ cb, { g.merge.cx(), g.yB }, sb });
            x += bw;
            cur = { g.merge.r() - 3.0f, y }; src = srcMerge (n.split);
            nodeX1.push_back (x);
            splits.push_back (g);
        }
        for (size_t i = 0; i < nodeX0.size(); ++i) box.nodeMid.push_back (0.5f * (nodeX0[i] + nodeX1[i]));
        // insert positions: between nodes, or at the ends (an empty chain: its middle)
        if (nodeX0.empty()) box.gapX.push_back (0.5f * (box.x0 + box.x1));
        else
        {
            box.gapX.push_back (nodeX0.front());
            for (size_t i = 1; i < nodeX0.size(); ++i) box.gapX.push_back (0.5f * (nodeX1[i - 1] + nodeX0[i]));
            box.gapX.push_back (nodeX1.back());
        }
        boxes.push_back (box);
        return x;
    }
};
} // namespace board
