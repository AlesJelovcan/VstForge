// Pedal faces: every control of every pedal type is on the pedal once, inside it, and controls don't overlap.
#include "../Source/PedalFace.h"
#include <cstdio>

int main()
{
    int bad = 0;
    for (int t = 0; t < pedal::kNumModules; ++t)
        for (int sw = 0; sw < face::kNumSwitches; ++sw)
            for (float h : { 252.0f, 200.0f, 290.0f })
            {
                const float w = h / face::kDesignH * face::kUnitW * face::widthUnits (t) - 4.0f;
                const auto f = face::layout (t, w, h, (face::Switch) sw);
                // every knob of the type (and nothing else), once
                const auto& tk = pedal::typeKnobs()[(size_t) t];
                if ((int) f.controls.size() != tk.count)
                { std::printf ("type %d switch %d: %d controls, type has %d\n", t, sw, (int) f.controls.size(), tk.count); ++bad; }
                for (int k = 0; k < tk.count; ++k)
                {
                    int n = 0;
                    for (const auto& c : f.controls) n += c.param == tk.param[k];
                    if (n != 1) { std::printf ("type %d: param %s shown %d times\n", t, pedal::kParams[tk.param[k]].id, n); ++bad; }
                }
                for (size_t i = 0; i < f.controls.size(); ++i)
                {
                    const auto& a = f.controls[i];
                    const face::Box ba = a.kind == face::kTreadle ? a.area : face::Box { a.x - a.r, a.y - a.r, 2 * a.r, 2 * a.r };
                    if (ba.x < 0 || ba.y < f.display.b() || ba.r() > w || ba.b() > h)
                    { std::printf ("type %d switch %d h %.0f: %s outside the pedal\n", t, sw, h, pedal::kParams[a.param].id); ++bad; }
                    if (sw != face::kPad && ba.b() > f.sw.b() + 2.0f && a.kind != face::kTreadle && ba.x < f.sw.r() && ba.r() > f.sw.x)
                    { std::printf ("type %d switch %d: %s on the switch\n", t, sw, pedal::kParams[a.param].id); ++bad; }
                    if (sw == face::kPad && ba.b() > f.sw.y)
                    { std::printf ("type %d h %.0f: %s on the pad\n", t, h, pedal::kParams[a.param].id); ++bad; }
                    for (size_t j = i + 1; j < f.controls.size(); ++j)
                    {
                        const auto& b = f.controls[j];
                        if (a.kind == face::kTreadle || b.kind == face::kTreadle) continue;
                        const float dx = a.x - b.x, dy = a.y - b.y, need = a.r + b.r + 4.0f;
                        if (dx * dx + dy * dy < need * need)
                        { std::printf ("type %d switch %d h %.0f: %s overlaps %s\n", t, sw, h, pedal::kParams[a.param].id, pedal::kParams[b.param].id); ++bad; }
                    }
                }
            }
    for (int t = 0; t < pedal::kNumModules; ++t)
        std::printf ("  %-8s %2d controls, %.1f wide\n", pedal::kModules[t].shortName, pedal::typeKnobs()[(size_t) t].count, face::widthUnits (t));
    if (bad) { std::printf ("%d problems\n", bad); return 1; }
    std::printf ("faces ok\n");
    return 0;
}
