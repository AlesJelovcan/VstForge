#pragma once
// The pedalboard as a tree: a chain is a list of nodes, a node is a pedal (a slot number) or a split whose two
// paths are chains again, so splits can sit inside paths. Plain C++ (no JUCE): shared by the engine, the
// plugin and the tests.
//
// Saved as text:  "0 3 [1: 4 5 | 7] 2"  = slot 0, slot 3, split 1 (path A: slots 4 5, path B: slot 7), slot 2.
#include "PedalParams.h"
#include <array>
#include <sstream>
#include <string>
#include <vector>

namespace board
{
struct Node
{
    int slot = -1;                     // a pedal, or...
    int split = -1;                    // ...a split (then a and b are its two paths)
    std::vector<Node> a, b;
    bool isSplit() const { return split >= 0; }
    static Node pedal (int s) { Node n; n.slot = s; return n; }
};
using Chain = std::vector<Node>;

// Where a chain sits in the tree: from the main chain, follow (index of a split node, path 0 = A / 1 = B).
struct Step { int index = 0, side = 0; bool operator== (const Step& o) const { return index == o.index && side == o.side; } };
using ChainPath = std::vector<Step>;

inline Chain* chainAt (Chain& root, const ChainPath& p)
{
    Chain* c = &root;
    for (const auto& s : p)
    {
        if (s.index < 0 || s.index >= (int) c->size() || ! (*c)[(size_t) s.index].isSplit()) return nullptr;
        auto& n = (*c)[(size_t) s.index];
        c = s.side == 0 ? &n.a : &n.b;
    }
    return c;
}
inline const Chain* chainAt (const Chain& root, const ChainPath& p) { return chainAt (const_cast<Chain&> (root), p); }

// ---- text form
inline void format (const Chain& c, std::ostringstream& o)
{
    bool first = true;
    for (const auto& n : c)
    {
        if (! first) o << ' ';
        first = false;
        if (n.isSplit())
        {
            o << '[' << n.split << ':';
            if (! n.a.empty()) { o << ' '; format (n.a, o); }
            o << " |";
            if (! n.b.empty()) { o << ' '; format (n.b, o); }
            o << ']';
        }
        else o << n.slot;
    }
}
inline std::string format (const Chain& c) { std::ostringstream o; format (c, o); return o.str(); }

namespace detail
{
    struct Parser
    {
        const std::string& s; size_t i = 0;
        std::array<bool, pedal::kMaxSlots> usedSlot {};
        std::array<bool, pedal::kMaxSplits> usedSplit {};
        void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == ',')) ++i; }
        bool number (int& v)
        {
            ws();
            if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
            v = 0;
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') v = v * 10 + (s[i++] - '0');
            return true;
        }
        Chain chain (int depth)
        {
            Chain c;
            for (;;)
            {
                ws();
                if (i >= s.size() || s[i] == '|' || s[i] == ']') return c;
                if (s[i] == '[')
                {
                    ++i;
                    int id = -1;
                    Node n;
                    if (! number (id)) { skipBlock(); continue; }
                    ws(); if (i < s.size() && s[i] == ':') ++i;
                    n.a = chain (depth + 1);
                    ws(); if (i < s.size() && s[i] == '|') ++i;
                    n.b = chain (depth + 1);
                    ws(); if (i < s.size() && s[i] == ']') ++i;
                    if (id >= 0 && id < pedal::kMaxSplits && ! usedSplit[(size_t) id] && depth < 6)
                    {
                        usedSplit[(size_t) id] = true;
                        n.split = id;
                        c.push_back (std::move (n));
                    }
                    else   // invalid split: keep its pedals in line
                    {
                        for (auto& x : n.a) c.push_back (std::move (x));
                        for (auto& x : n.b) c.push_back (std::move (x));
                    }
                    continue;
                }
                int v = -1;
                if (! number (v)) { ++i; continue; }
                if (v >= 0 && v < pedal::kMaxSlots && ! usedSlot[(size_t) v])
                {
                    usedSlot[(size_t) v] = true;
                    c.push_back (Node::pedal (v));
                }
            }
        }
        void skipBlock() { int d = 1; while (i < s.size() && d > 0) { if (s[i] == '[') ++d; if (s[i] == ']') --d; ++i; } }
    };
}
inline Chain parse (const std::string& text)
{
    detail::Parser p { text };
    Chain c = p.chain (0);
    // stray separators at the top level: parse whatever follows them too
    while (p.i < text.size()) { ++p.i; auto more = p.chain (0); for (auto& n : more) c.push_back (std::move (n)); }
    return c;
}

// ---- queries
inline void collect (const Chain& c, std::vector<int>& slots, std::vector<int>& splits)
{
    for (const auto& n : c)
    {
        if (n.isSplit()) { splits.push_back (n.split); collect (n.a, slots, splits); collect (n.b, slots, splits); }
        else slots.push_back (n.slot);
    }
}
inline std::vector<int> slotsIn (const Chain& c) { std::vector<int> s, j; collect (c, s, j); return s; }
inline std::vector<int> splitsIn (const Chain& c) { std::vector<int> s, j; collect (c, s, j); return j; }

// finds a pedal (slot >= 0) or a split (split >= 0): the chain it is in and its index there
inline bool locate (const Chain& c, int slot, int split, ChainPath& path, int& index)
{
    for (int i = 0; i < (int) c.size(); ++i)
    {
        const auto& n = c[(size_t) i];
        if ((slot >= 0 && ! n.isSplit() && n.slot == slot) || (split >= 0 && n.split == split)) { index = i; return true; }
        if (n.isSplit())
            for (int side = 0; side < 2; ++side)
            {
                path.push_back ({ i, side });
                if (locate (side == 0 ? n.a : n.b, slot, split, path, index)) return true;
                path.pop_back();
            }
    }
    return false;
}

inline int freeSlot (const Chain& c)
{
    const auto used = slotsIn (c);
    for (int s = 0; s < pedal::kMaxSlots; ++s)
        if (std::find (used.begin(), used.end(), s) == used.end()) return s;
    return -1;
}
inline int freeSplit (const Chain& c)
{
    const auto used = splitsIn (c);
    for (int s = 0; s < pedal::kMaxSplits; ++s)
        if (std::find (used.begin(), used.end(), s) == used.end()) return s;
    return -1;
}

// ---- edits (return false and leave the board unchanged when the target doesn't exist)
inline bool takeNode (Chain& root, const ChainPath& path, int index, Node& out)
{
    Chain* c = chainAt (root, path);
    if (c == nullptr || index < 0 || index >= (int) c->size()) return false;
    out = std::move ((*c)[(size_t) index]);
    c->erase (c->begin() + index);
    return true;
}
inline bool insertNode (Chain& root, const ChainPath& path, int index, Node n)
{
    Chain* c = chainAt (root, path);
    if (c == nullptr) return false;
    index = std::clamp (index, 0, (int) c->size());
    c->insert (c->begin() + index, std::move (n));
    return true;
}

// Moving a node changes indices in the chain it leaves: a drop target given before the move is corrected here.
// Returns false if the target lies inside the node being moved (a split can't go into its own paths).
inline bool moveNode (Chain& root, const ChainPath& fromPath, int fromIndex, ChainPath toPath, int toIndex)
{
    // inside itself?
    if (toPath.size() > fromPath.size() && std::equal (fromPath.begin(), fromPath.end(), toPath.begin())
        && toPath[fromPath.size()].index == fromIndex)
        return false;
    Node n;
    if (! takeNode (root, fromPath, fromIndex, n)) return false;
    // the target chain is the same chain, or lies after the removed node inside it: shift
    if (toPath == fromPath && toIndex > fromIndex) --toIndex;
    else if (toPath.size() > fromPath.size() && std::equal (fromPath.begin(), fromPath.end(), toPath.begin())
             && toPath[fromPath.size()].index > fromIndex)
        --toPath[fromPath.size()].index;
    return insertNode (root, toPath, toIndex, std::move (n));
}

// removing a split keeps its pedals: path A then path B go in its place
inline bool dissolveSplit (Chain& root, int split)
{
    ChainPath p; int idx = -1;
    if (! locate (root, -1, split, p, idx)) return false;
    Chain* c = chainAt (root, p);
    Node n = std::move ((*c)[(size_t) idx]);
    c->erase (c->begin() + idx);
    Chain inner;
    for (auto& x : n.a) inner.push_back (std::move (x));
    for (auto& x : n.b) inner.push_back (std::move (x));
    c->insert (c->begin() + idx, std::make_move_iterator (inner.begin()), std::make_move_iterator (inner.end()));
    return true;
}

inline bool removeSlot (Chain& root, int slot)
{
    ChainPath p; int idx = -1;
    if (! locate (root, slot, -1, p, idx)) return false;
    Node n;
    return takeNode (root, p, idx, n);
}

// how deep the deepest split sits (0 = no splits)
inline int depth (const Chain& c)
{
    int d = 0;
    for (const auto& n : c)
        if (n.isSplit()) d = std::max (d, 1 + std::max (depth (n.a), depth (n.b)));
    return d;
}
} // namespace board
