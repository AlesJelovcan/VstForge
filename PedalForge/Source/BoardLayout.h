#pragma once
// Pedalboard geometry, Helix style:
//
//   IN ─ [pre] [pre] ─┬─ [A] [A] [A] ─┬─ [post] ─ OUT        row 1: main line + Path A
//                   SPLIT            MERGE
//                     └─ [B] [B] ─────┘                       row 2: Path B
//
// Pure C++ (no JUCE) so it can be unit-tested and drawn in a test harness.
// With no parallel paths there's one row of pedals, plus a thin "drop here for Path B" strip under it.
#include "PedalParams.h"
#include <algorithm>
#include <array>
#include <vector>

namespace board
{
struct Rect { float x = 0, y = 0, w = 0, h = 0; float cx() const { return x + w * 0.5f; } float r() const { return x + w; } float b() const { return y + h; }
              bool contains (float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
struct Pt { float x, y; };

// what signal a cable carries (for the mono/stereo look)
enum Source { kSrcIn = -10, kSrcSplitA, kSrcSplitB, kSrcMerge };   // otherwise: a module id (its output)

struct Cable { std::vector<Pt> pts; int source; };

struct Drop
{
    int lane = -1, index = 0;
    int splitAt = -1;         // dropping into the empty Path B strip: main pedals before this index go Pre, the rest Post
    Rect marker;              // where to draw the insert marker
};

using Lists = std::array<std::vector<int>, 4>;   // pedals per lane (Pre, A, B, Post), in chain order

class Layout
{
public:
    Rect tile[pedal::kNumModules] {};
    bool visible[pedal::kNumModules] {};
    Rect split, merge, rowA, rowB, area;
    bool parallel = false;
    float cableYA = 0, cableYB = 0;
    std::vector<Cable> cables;
    Lists lists;

    // dragged = pedal being dragged (left out of the layout so the others close the gap), -1 = none
    void compute (const Lists& l, Rect board, int dragged = -1)
    {
        lists = l;
        area = board;
        for (auto& v : lists) v.erase (std::remove (v.begin(), v.end(), dragged), v.end());
        parallel = ! l[pedal::kLaneA].empty() || ! l[pedal::kLaneB].empty();   // keep the paths while dragging out of them
        std::fill (std::begin (visible), std::end (visible), false);

        const float margin = 44.0f;
        const float x0 = board.x + margin, usable = board.w - 2.0f * margin;
        const float gap = 10.0f;
        const float hA = parallel ? (board.h - gap) * 0.5f : (board.h - gap) * 0.76f;
        rowA = { x0, board.y, usable, hA };
        rowB = { x0, board.y + hA + gap, usable, board.h - hA - gap };

        const auto& pre = lists[pedal::kLanePre];
        const auto& pa = lists[pedal::kLaneA];
        const auto& pb = lists[pedal::kLaneB];
        const auto& post = lists[pedal::kLanePost];
        const int mid = parallel ? std::max ({ (int) pa.size(), (int) pb.size(), 1 }) : 0;
        const float blockUnits = parallel ? 0.55f : 0.0f;   // split and merge blocks are narrower than pedals
        const float units = (float) (pre.size() + post.size() + (size_t) mid) + 2.0f * blockUnits;
        float u = usable / std::max (1.0f, units);
        u = std::min (u, hA * 0.44f);                         // keep the pedal shape
        float x = x0 + (usable - u * units) * 0.5f;             // centre the whole board
        cableYA = rowA.y + hA * 0.36f;
        cableYB = rowB.y + rowB.h * (parallel ? 0.36f : 0.5f);

        auto place = [&] (int m, float px, const Rect& row) { tile[m] = { px + 2.0f, row.y, u - 4.0f, row.h }; visible[m] = true; };
        for (int m : pre) { place (m, x, rowA); x += u; }
        if (parallel)
        {
            split = { x, rowA.y, u * blockUnits, rowB.b() - rowA.y };
            x += u * blockUnits;
            const float midX = x;
            for (size_t i = 0; i < pa.size(); ++i) place (pa[i], midX + (float) i * u, rowA);
            for (size_t i = 0; i < pb.size(); ++i) place (pb[i], midX + (float) i * u, rowB);
            x += u * (float) mid;
            merge = { x, rowA.y, u * blockUnits, rowB.b() - rowA.y };
            x += u * blockUnits;
        }
        else split = merge = {};
        for (int m : post) { place (m, x, rowA); x += u; }
        unit = u;
        buildCables();
    }

    // where a pedal dropped at (px, py) would go
    Drop dropAt (float px, float py) const
    {
        Drop d;
        auto countBefore = [&] (const std::vector<int>& v) { int n = 0; for (int m : v) if (tile[m].cx() < px) ++n; return n; };
        auto markerBefore = [&] (const std::vector<int>& v, int idx, const Rect& row, float fallbackX)
        {
            const float mx = idx < (int) v.size() ? tile[v[(size_t) idx]].x - 2.0f
                           : v.empty() ? fallbackX : tile[v.back()].r() + 2.0f;
            return Rect { mx - 3.0f, row.y + 6.0f, 6.0f, row.h - 12.0f };
        };
        if (py >= rowB.y - 5.0f)   // lower row: Path B
        {
            d.lane = pedal::kLaneB;
            if (parallel)
            {
                d.index = countBefore (lists[pedal::kLaneB]);
                d.marker = markerBefore (lists[pedal::kLaneB], d.index, rowB, split.r() + 4.0f);
            }
            else
            {
                // create the paths here: pedals left of the drop point stay before the split, the rest go after the merge
                d.splitAt = countBefore (lists[pedal::kLanePre]) + 0;
                d.marker = { px - 30.0f, rowB.y + 4.0f, 60.0f, rowB.h - 8.0f };
            }
            return d;
        }
        if (parallel && px >= split.cx() && px < merge.cx())
        {
            d.lane = pedal::kLaneA;
            d.index = countBefore (lists[pedal::kLaneA]);
            d.marker = markerBefore (lists[pedal::kLaneA], d.index, rowA, split.r() + 4.0f);
        }
        else if (parallel && px >= merge.cx())
        {
            d.lane = pedal::kLanePost;
            d.index = countBefore (lists[pedal::kLanePost]);
            d.marker = markerBefore (lists[pedal::kLanePost], d.index, rowA, merge.r() + 4.0f);
        }
        else
        {
            d.lane = pedal::kLanePre;
            d.index = countBefore (lists[pedal::kLanePre]);
            d.marker = markerBefore (lists[pedal::kLanePre], d.index, rowA, rowA.x + 4.0f);
        }
        return d;
    }

    float unit = 0;

private:
    void buildCables()
    {
        cables.clear();
        auto jackIn  = [&] (int m, float y) { return Pt { tile[m].x + 4.0f, y }; };
        auto jackOut = [&] (int m, float y) { return Pt { tile[m].r() - 4.0f, y }; };
        auto add = [&] (std::vector<Pt> p, int src) { cables.push_back ({ std::move (p), src }); };

        Pt cur { area.x + 14.0f, cableYA };
        int src = kSrcIn;
        auto chain = [&] (const std::vector<int>& v, float y)
        {
            for (int m : v) { add ({ cur, jackIn (m, y) }, src); cur = jackOut (m, y); src = m; }
        };
        chain (lists[pedal::kLanePre], cableYA);
        if (parallel)
        {
            const Pt sIn { split.x + 3.0f, cableYA };
            add ({ cur, sIn }, src);
            const Pt sOutA { split.r() - 3.0f, cableYA }, sOutB { split.cx(), cableYB };
            const Pt mInA { merge.x + 3.0f, cableYA }, mInB { merge.cx(), cableYB };
            // path A
            cur = sOutA; src = kSrcSplitA;
            chain (lists[pedal::kLaneA], cableYA);
            add ({ cur, mInA }, src);
            // path B: down from the split, along the lower row, up into the merge
            cur = sOutB; src = kSrcSplitB;
            if (! lists[pedal::kLaneB].empty())
            {
                const int first = lists[pedal::kLaneB].front();
                add ({ sOutB, jackIn (first, cableYB) }, src);
                cur = jackOut (first, cableYB); src = first;
                for (size_t i = 1; i < lists[pedal::kLaneB].size(); ++i)
                {
                    const int m = lists[pedal::kLaneB][i];
                    add ({ cur, jackIn (m, cableYB) }, src);
                    cur = jackOut (m, cableYB); src = m;
                }
            }
            add ({ cur, mInB }, src);
            cur = { merge.r() - 3.0f, cableYA }; src = kSrcMerge;
        }
        chain (lists[pedal::kLanePost], cableYA);
        add ({ cur, { area.r() - 14.0f, cableYA } }, src);
    }
};
} // namespace board
