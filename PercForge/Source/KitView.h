#pragma once
// The 32 pads drawn as a drum kit you can play with the mouse. Pad numbers follow the kits (Sounds.h):
//   0 kick, 1 snare, 2 rimshot (near rim), 3 cross-stick (far rim), 4 hi-hat closed (middle), 19 half-open (ring),
//   6 open (edge), 5 hi-hat pedal (heel), 20 foot splash (toe), 7/8 toms + 16/17 their rims, 9 floor tom + 18 rim,
//   30 floor tom 2 + 31 rim, 10/11 crashes + 21/22 their chokes (right-click), 24 crash 3, 12 ride bow, 13 bell,
//   23 edge, 14 china, 15 splash, 25 splash 2, 26 stack, 27 cowbell, 28 tambourine, 29 kick 2 (left pedal).
// Hitting nearer the middle of a drum or cymbal plays harder, like a real head.
// Everything is drawn on a fixed 1180 x 650 "stage" scaled to the component. The kit itself is rendered once
// into an image (per size); hits, selection, hover and names are drawn over it every frame.

#include <juce_gui_basics/juce_gui_basics.h>
#include "DrumEngine.h"

class DrumKitView : public juce::Component
{
public:
    std::function<void (int pad, float velocity01)> onHit;

    void setPadInfo (int pad, const juce::String& name, const juce::String& note, bool samples)
    {
        auto& p = info[(size_t) pad];
        if (p.name == name && p.note == note && p.samples == samples)
            return;
        p = { name, note, samples };
        repaint();
    }
    void setSelected (int pad)  { if (pad != selected) { selected = pad; repaint(); } }
    void setLearning (int pad)  { if (pad != learning) { learning = pad; repaint(); } }
    void flash (int pad)        { flashLevel[(size_t) pad] = 1.0f; repaint(); }

    // called by the editor's timer (30 Hz): lets flashes fade
    void tick()
    {
        bool any = false;
        for (auto& f : flashLevel)
            if (f > 0.0f) { f = juce::jmax (0.0f, f - 0.12f); any = true; }
        if (any) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! cache.isValid() || std::abs (px - cacheScale) > 0.01f)
            renderCache (px);
        g.drawImage (cache, getLocalBounds().toFloat());
        {
            juce::Graphics::ScopedSaveState s (g);
            g.addTransform (toScreen);
            drawOverlays (g);
        }
        drawLabels (g);
    }

    void resized() override
    {
        const float sc = juce::jmin ((float) getWidth() / kStageW, (float) getHeight() / kStageH);
        const float ox = ((float) getWidth() - kStageW * sc) * 0.5f, oy = ((float) getHeight() - kStageH * sc) * 0.5f;
        scale = sc;
        toScreen = juce::AffineTransform::translation (-kStageX, 0.0f).scaled (sc).translated (ox, oy);
        toStage = toScreen.inverted();
        cache = {};
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto h = hitTest (e.position, e.mods.isPopupMenu());
        if (h.pad >= 0 && onHit)
            onHit (h.pad, h.velocity);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int pad = hitTest (e.position, e.mods.isPopupMenu()).pad;
        if (pad != hover) { hover = pad; repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { if (hover >= 0) { hover = -1; repaint(); } }

private:
    static constexpr float kStageX = -30.0f, kStageW = 1180.0f, kStageH = 650.0f, kPi = 3.14159265f;
    enum Kind { Drum, Snare, Kick, Cymbal, China, Stack, Ride, Hat, Cowbell, Tambourine, HatPedal, KickPedal };
    struct Piece { Kind kind; float cx, cy, rx, ry, h; int pad, pad2 = -1, pad3 = -1; };

    // back to front
    const std::vector<Piece> pieces {
        { Cymbal,     70.0f, 128.0f,  52.0f, 10.0f,   0.0f, 25 },            // splash 2
        { Cymbal,    235.0f, 100.0f, 120.0f, 23.0f,   0.0f, 10, 21 },        // crash 1 (+ choke)
        { Cymbal,    420.0f,  55.0f,  56.0f, 11.0f,   0.0f, 15 },            // splash
        { Stack,     515.0f,  40.0f,  50.0f, 12.0f,   0.0f, 26 },            // stack
        { China,     642.0f,  56.0f,  74.0f, 14.0f,   0.0f, 14 },            // china
        { Cymbal,    790.0f,  92.0f, 116.0f, 22.0f,   0.0f, 11, 22 },        // crash 2 (+ choke)
        { Cymbal,   1035.0f, 122.0f, 100.0f, 20.0f,   0.0f, 24 },            // crash 3
        { Ride,      905.0f, 214.0f, 140.0f, 26.0f,   0.0f, 12, 13, 23 },    // ride: bow, bell, edge
        { Kick,      500.0f, 425.0f, 165.0f, 165.0f,  0.0f, 0 },
        { Cowbell,   500.0f, 142.0f,  30.0f, 34.0f,   0.0f, 27 },
        { Drum,      398.0f, 205.0f,  84.0f, 31.0f,  72.0f, 7, 16 },         // tom 1 + rim
        { Drum,      602.0f, 205.0f,  92.0f, 34.0f,  80.0f, 8, 17 },         // tom 2 + rim
        { Snare,     205.0f, 362.0f, 110.0f, 39.0f,  52.0f, 1, 2, 3 },       // snare, rimshot, cross-stick
        { Drum,      790.0f, 355.0f, 118.0f, 43.0f, 150.0f, 9, 18 },         // floor tom + rim
        { Drum,     1018.0f, 400.0f, 102.0f, 39.0f, 140.0f, 30, 31 },        // floor tom 2 + rim
        { Tambourine,1088.0f, 286.0f,  40.0f, 14.0f,   0.0f, 28 },
        { Hat,        62.0f, 236.0f,  82.0f, 15.0f,   0.0f, 4, 19, 6 },     // closed, half-open, open
        { HatPedal,   62.0f, 612.0f,  30.0f, 26.0f,   0.0f, 5, 20 },        // heel = pedal, toe = foot splash
        { KickPedal, 452.0f, 614.0f,  24.0f, 24.0f,   0.0f, 29 },           // left pedal: kick 2
        { KickPedal, 548.0f, 614.0f,  24.0f, 24.0f,   0.0f, 0 },            // right pedal: kick
    };

    struct Info { juce::String name, note; bool samples = false; };
    std::array<Info, perc::kNumPads> info;
    std::array<float, perc::kNumPads> flashLevel {};
    int selected = 0, learning = -1, hover = -1;
    float scale = 1.0f, cacheScale = 0.0f;
    juce::AffineTransform toScreen, toStage;
    juce::Image cache;

    const juce::Colour accent { 0xffff8a3d }, blood { 0xffd6455d }, teal { 0xff4fd1c5 };

    // ================================================================== hit testing
    struct Hit { int pad = -1; float velocity = 0.0f; };

    static float radial (float d) { return (1.0f + 126.0f * std::pow (1.0f - juce::jlimit (0.0f, 1.0f, d), 0.7f)) / 127.0f; }
    static float norm (const Piece& p, juce::Point<float> s) { return std::hypot ((s.x - p.cx) / p.rx, (s.y - p.cy) / p.ry); }
    static bool inShell (const Piece& p, juce::Point<float> s)
    {
        return std::abs (s.x - p.cx) <= p.rx && s.y >= p.cy && s.y <= p.cy + p.h + p.ry * 0.8f;
    }

    Hit hitTest (juce::Point<float> screen, bool alt) const
    {
        const auto s = screen.transformedBy (toStage);
        for (auto it = pieces.rbegin(); it != pieces.rend(); ++it)
        {
            const auto& p = *it;
            const float d = norm (p, s);
            switch (p.kind)
            {
                case KickPedal:
                    if (std::abs (s.x - p.cx) <= p.rx && std::abs (s.y - p.cy) <= p.ry) return { p.pad, 0.85f };
                    break;
                case HatPedal:
                    if (std::abs (s.x - p.cx) <= p.rx && std::abs (s.y - p.cy) <= p.ry)
                        return s.y < p.cy - p.ry * 0.25f ? Hit { p.pad2, 0.8f } : Hit { p.pad, 0.75f };
                    break;
                case Hat:
                    if (d <= 1.08f || (std::abs (s.x - p.cx) <= p.rx && s.y >= p.cy && s.y <= p.cy + 22.0f))
                        return { d < 0.4f ? p.pad : d < 0.72f ? p.pad2 : p.pad3, radial (d) };
                    break;
                case Kick:
                    if (d <= 1.0f) return { p.pad, radial (d) };
                    break;
                case Snare:
                    if (d <= 1.12f)
                    {
                        if (d < 0.82f) return { p.pad, radial (d / 0.82f) };
                        return s.y < p.cy ? Hit { p.pad3, 0.75f } : Hit { p.pad2, 0.95f };
                    }
                    if (inShell (p, s)) return { p.pad, 0.55f };
                    break;
                case Drum:
                    if (d < 0.86f) return { p.pad, radial (d / 0.86f) };
                    if (d <= 1.12f) return { p.pad2, 0.9f };
                    if (inShell (p, s)) return { p.pad, 0.55f };
                    break;
                case Ride:
                    if (d <= 0.22f) return { p.pad2, radial (d / 0.22f) };
                    if (d <= 0.8f)  return { p.pad, radial (d) };
                    if (d <= 1.06f) return { p.pad3, 0.9f };
                    break;
                case Cymbal:
                case China:
                case Stack:
                    if (d <= 1.08f || (p.kind == Stack && std::abs (s.x - p.cx) <= p.rx && std::abs (s.y - p.cy - 6.0f) <= p.ry + 8.0f))
                        return alt && p.pad2 >= 0 ? Hit { p.pad2, 0.6f } : Hit { p.pad, radial (d) };
                    break;
                case Cowbell:
                case Tambourine:
                    if (std::abs (s.x - p.cx) <= p.rx * 1.2f && std::abs (s.y - p.cy) <= p.ry * 1.3f) return { p.pad, 0.85f };
                    break;
            }
        }
        return {};
    }

    // ================================================================== static kit, drawn once per size
    void renderCache (float px)
    {
        cacheScale = px;
        const int w = juce::jmax (1, juce::roundToInt ((float) getWidth() * px)), h = juce::jmax (1, juce::roundToInt ((float) getHeight() * px));
        cache = juce::Image (juce::Image::ARGB, w, h, true);
        juce::Graphics g (cache);
        g.addTransform (juce::AffineTransform::scale (px));
        g.addTransform (toScreen);
        drawKit (g);
    }

    // ---- materials ----
    static juce::ColourGradient lacquer (float x1, float x2, float y, juce::Colour base)
    {
        juce::ColourGradient grad (base.darker (0.75f), x1, y, base.darker (0.85f), x2, y, false);
        grad.addColour (0.18, base.darker (0.2f));
        grad.addColour (0.33, base.brighter (0.35f));
        grad.addColour (0.37, juce::Colours::white.withAlpha (0.85f).overlaidWith (base.brighter (0.6f).withAlpha (0.4f)));
        grad.addColour (0.42, base.brighter (0.15f));
        grad.addColour (0.7, base);
        grad.addColour (0.9, base.darker (0.45f));
        return grad;
    }
    static juce::ColourGradient chromeGrad (float x1, float x2, float y)
    {
        juce::ColourGradient grad (juce::Colour (0xff4b5058), x1, y, juce::Colour (0xff3a3e45), x2, y, false);
        grad.addColour (0.2, juce::Colour (0xffd9dde2));
        grad.addColour (0.34, juce::Colours::white);
        grad.addColour (0.5, juce::Colour (0xff8f959d));
        grad.addColour (0.75, juce::Colour (0xffc7ccd2));
        return grad;
    }
    static void chromeLine (juce::Graphics& g, float x1, float y1, float x2, float y2, float w)
    {
        g.setColour (juce::Colour (0xff2a2d32));
        g.drawLine (x1, y1, x2, y2, w + 1.5f);
        g.setColour (juce::Colour (0xff9ba1a9));
        g.drawLine (x1, y1, x2, y2, w);
        const juce::Point<float> n = juce::Point<float> (y2 - y1, x1 - x2) / juce::jmax (1.0f, std::hypot (x2 - x1, y2 - y1)) * (w * 0.22f);
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawLine (x1 - n.x, y1 - n.y, x2 - n.x, y2 - n.y, w * 0.3f);
    }
    static void shadow (juce::Graphics& g, float cx, float y, float rx)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), cx, y, juce::Colours::transparentBlack, cx + rx, y, true));
        g.fillEllipse (cx - rx, y - rx * 0.12f, rx * 2.0f, rx * 0.24f);
    }
    static void tripod (juce::Graphics& g, float x, float top)
    {
        chromeLine (g, x, top, x, 560.0f, 6.0f);
        chromeLine (g, x, 548.0f, x, 592.0f, 4.0f);   // lower tube
        g.setColour (juce::Colour (0xff22252a));
        g.fillRoundedRectangle (x - 5.0f, 540.0f, 10.0f, 12.0f, 2.0f);   // height clamp
        for (float dx : { -42.0f, 42.0f, 0.0f })
        {
            chromeLine (g, x, 556.0f, x + dx, dx == 0.0f ? 588.0f : 598.0f, 4.0f);
            g.setColour (juce::Colours::black);
            g.fillEllipse (x + dx - 5.0f, (dx == 0.0f ? 588.0f : 598.0f) - 3.0f, 10.0f, 6.0f);   // rubber feet
        }
    }

    void drawKit (juce::Graphics& g) const
    {
        // the room floor and a rug under the kit
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x66000000), 545.0f, 615.0f, juce::Colours::transparentBlack, 545.0f + 640.0f, 615.0f, true));
        g.fillEllipse (-60.0f, 560.0f, 1210.0f, 92.0f);
        g.setColour (juce::Colour (0xff3b1d1d).withAlpha (0.75f));
        g.fillEllipse (80.0f, 575.0f, 900.0f, 64.0f);
        g.setColour (juce::Colour (0xff5a2b26).withAlpha (0.6f));
        g.drawEllipse (96.0f, 580.0f, 868.0f, 54.0f, 3.0f);

        // stands behind everything
        tripod (g, 235.0f, 104.0f);
        tripod (g, 70.0f, 132.0f);
        chromeLine (g, 420.0f, 57.0f, 330.0f, 140.0f, 4.0f); tripod (g, 330.0f, 140.0f);   // splash boom
        chromeLine (g, 515.0f, 46.0f, 515.0f, 128.0f, 4.0f);                              // stack on the cowbell post
        chromeLine (g, 642.0f, 58.0f, 700.0f, 160.0f, 4.0f);                              // china boom
        chromeLine (g, 790.0f, 94.0f, 700.0f, 300.0f, 5.0f);                              // crash 2 boom
        chromeLine (g, 1035.0f, 124.0f, 1110.0f, 220.0f, 4.0f); tripod (g, 1110.0f, 220.0f);
        chromeLine (g, 905.0f, 216.0f, 960.0f, 240.0f, 5.0f); tripod (g, 960.0f, 240.0f);
        tripod (g, 62.0f, 240.0f);
        chromeLine (g, 1088.0f, 290.0f, 1110.0f, 330.0f, 3.0f);                           // tambourine clamp

        for (const auto& p : pieces)
            drawPiece (g, p);
    }

    void drawPiece (juce::Graphics& g, const Piece& p) const
    {
        switch (p.kind)
        {
            case Kick:       drawKick (g, p); break;
            case Drum:       drawDrum (g, p, juce::Colour (0xff9c1f17), false); break;
            case Snare:      drawDrum (g, p, juce::Colour (0xff9aa0a8), true); break;
            case Cymbal:     drawCymbal (g, p, juce::Colour (0xffd9a73a)); break;
            case Ride:       drawCymbal (g, p, juce::Colour (0xffbf8b2c)); break;
            case China:      drawCymbal (g, p, juce::Colour (0xffc98f3a)); break;
            case Stack:
            {
                Piece low = p; low.cy += 9.0f; low.rx *= 1.04f;
                drawCymbal (g, low, juce::Colour (0xffb07a2a));
                drawCymbal (g, p, juce::Colour (0xffd2a040));
                break;
            }
            case Hat:
            {
                Piece low = p; low.cy += 10.0f;
                chromeLine (g, p.cx, p.cy - 18.0f, p.cx, p.cy + 12.0f, 3.0f);   // clutch rod
                drawCymbal (g, low, juce::Colour (0xffb98a30));
                drawCymbal (g, p, juce::Colour (0xffdcae45));
                break;
            }
            case Cowbell:    drawCowbell (g, p); break;
            case Tambourine: drawTambourine (g, p); break;
            case HatPedal:
            case KickPedal:  drawPedal (g, p); break;
        }
    }

    void drawDrum (juce::Graphics& g, const Piece& p, juce::Colour finish, bool metal) const
    {
        const float cx = p.cx, cy = p.cy, rx = p.rx, ry = p.ry, h = p.h;
        shadow (g, cx, cy + h + ry + 4.0f, rx * 1.1f);
        if (h < 100.0f && ! metal)   // rack tom: arm down to the mount on the kick
        {
            chromeLine (g, cx, cy + h * 0.6f, 500.0f, 262.0f, 6.0f);
            g.setColour (juce::Colour (0xff22252a));
            g.fillRoundedRectangle (cx - 7.0f, cy + h * 0.5f, 14.0f, 12.0f, 3.0f);
        }
        if (h > 100.0f)   // floor tom legs
            for (float f : { -0.85f, 0.85f })
                chromeLine (g, cx + f * rx, cy + h * 0.25f, cx + f * rx * 1.12f, cy + h + ry + 30.0f, 4.0f);
        if (metal)        // snare stand basket
        {
            chromeLine (g, cx, cy + h + ry, cx, 560.0f, 5.0f);
            for (float dx : { -45.0f, 45.0f }) chromeLine (g, cx, 556.0f, cx + dx, 598.0f, 4.0f);
            chromeLine (g, cx - rx * 0.7f, cy + h + ry * 0.4f, cx, cy + h + ry + 14.0f, 3.0f);
            chromeLine (g, cx + rx * 0.7f, cy + h + ry * 0.4f, cx, cy + h + ry + 14.0f, 3.0f);
        }

        // shell: lacquered wood (or polished metal for the snare) with a specular band
        juce::Path shell;
        shell.startNewSubPath (cx - rx, cy);
        shell.lineTo (cx - rx, cy + h);
        shell.addCentredArc (cx, cy + h, rx, ry, 0.0f, -kPi * 0.5f, -kPi * 1.5f);
        shell.lineTo (cx + rx, cy);
        shell.closeSubPath();
        g.setGradientFill (metal ? chromeGrad (cx - rx, cx + rx, cy) : lacquer (cx - rx, cx + rx, cy, finish));
        g.fillPath (shell);
        if (! metal)   // sparkle of the wrap, very faint
        {
            juce::Random rnd ((juce::int64) (cx * 13.0f));
            for (int i = 0; i < (int) (rx * h / 60.0f); ++i)
            {
                const float fx = rnd.nextFloat() * 2.0f - 1.0f, x = cx + fx * rx * 0.95f;
                const float y = cy + rnd.nextFloat() * (h + ry * std::sqrt (1.0f - fx * fx));
                g.setColour (juce::Colours::white.withAlpha (0.05f + 0.15f * rnd.nextFloat()));
                g.fillEllipse (x, y, 1.6f, 1.6f);
            }
        }
        // bottom hoop
        juce::Path bottom;
        bottom.addCentredArc (cx, cy + h, rx, ry, 0.0f, kPi * 0.5f, kPi * 1.5f, true);
        g.setGradientFill (chromeGrad (cx - rx, cx + rx, cy));
        g.strokePath (bottom, juce::PathStrokeType (6.0f));

        // lugs with tension rods up to the top hoop
        const int lugs = rx > 100.0f ? 6 : 5;
        for (int i = 0; i < lugs; ++i)
        {
            const float f = -0.84f + 1.68f * (float) i / (float) (lugs - 1);
            const float x = cx + f * rx, front = ry * std::sqrt (1.0f - f * f);
            const float top = cy + front + 4.0f, lugY = cy + front + juce::jmax (10.0f, h * 0.22f), lugH = juce::jmax (12.0f, h * 0.36f);
            const float lw = 7.0f * (1.0f - 0.35f * std::abs (f));
            chromeLine (g, x, top, x, lugY, 1.6f);
            g.setGradientFill (chromeGrad (x - lw, x + lw, lugY));
            g.fillRoundedRectangle (x - lw * 0.5f, lugY, lw, lugH, lw * 0.45f);
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.drawRoundedRectangle (x - lw * 0.5f, lugY, lw, lugH, lw * 0.45f, 0.6f);
            if (h > 100.0f)   // floor toms have a second row
            {
                g.setGradientFill (chromeGrad (x - lw, x + lw, lugY));
                g.fillRoundedRectangle (x - lw * 0.5f, cy + h * 0.62f + front * 0.5f, lw, lugH * 0.8f, lw * 0.45f);
            }
        }
        if (metal)   // snare throw-off
        {
            g.setColour (juce::Colour (0xff1d1f23));
            g.fillRoundedRectangle (cx + rx * 0.55f, cy + h * 0.25f + ry * 0.4f, 16.0f, 9.0f, 2.0f);
        }

        // coated head with its collar and the top hoop
        juce::ColourGradient head (juce::Colour (0xfffbfaf6), cx - rx * 0.25f, cy - ry * 0.35f, juce::Colour (0xffd2ccbd), cx + rx, cy + ry, true);
        g.setGradientFill (head);
        g.fillEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
        g.setColour (juce::Colour (0x22000000));
        g.drawEllipse (cx - rx * 0.9f, cy - ry * 0.9f, rx * 1.8f, ry * 1.8f, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        juce::Path glint;
        glint.addCentredArc (cx, cy, rx * 0.7f, ry * 0.62f, 0.0f, -1.9f, -0.9f, true);
        g.strokePath (glint, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, cx, cy - ry, juce::Colour (0xff5d636b), cx, cy + ry, false));
        g.drawEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, 6.5f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (cx - rx + 3.5f, cy - ry + 3.0f, rx * 2.0f - 7.0f, ry * 2.0f - 6.0f, 1.0f);
        // tension rod heads on the top hoop
        for (int i = 0; i < lugs + 2; ++i)
        {
            const float a = kPi * 2.0f * (float) i / (float) (lugs + 2) + 0.3f;
            const float x = cx + std::cos (a) * rx, y = cy + std::sin (a) * ry;
            g.setColour (juce::Colour (0xff3a3e44));
            g.fillEllipse (x - 2.5f, y - 2.0f, 5.0f, 4.0f);
        }
    }

    void drawKick (juce::Graphics& g, const Piece& p) const
    {
        const float cx = p.cx, cy = p.cy, r = p.rx;
        shadow (g, cx, cy + r + 6.0f, r * 1.15f);
        // spurs
        chromeLine (g, cx - r * 0.85f, cy + r * 0.2f, cx - r * 1.05f, cy + r + 16.0f, 4.0f);
        chromeLine (g, cx + r * 0.85f, cy + r * 0.2f, cx + r * 1.05f, cy + r + 16.0f, 4.0f);
        // the shell seen past the hoop, then a wooden hoop with a lacquer inlay
        g.setGradientFill (lacquer (cx - r, cx + r, cy, juce::Colour (0xff9c1f17)));
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colour (0xff17130f));
        g.drawEllipse (cx - r + 6.0f, cy - r + 6.0f, (r - 6.0f) * 2.0f, (r - 6.0f) * 2.0f, 12.0f);
        g.setColour (juce::Colour (0xffc2362c));
        g.drawEllipse (cx - r + 6.0f, cy - r + 6.0f, (r - 6.0f) * 2.0f, (r - 6.0f) * 2.0f, 3.0f);
        // claws around the hoop
        for (int i = 0; i < 10; ++i)
        {
            const float a = kPi * 2.0f * (float) i / 10.0f + 0.31f;
            const auto o = juce::Point<float> (cx + std::cos (a) * (r - 1.0f), cy + std::sin (a) * (r - 1.0f));
            const auto in = juce::Point<float> (cx + std::cos (a) * (r - 13.0f), cy + std::sin (a) * (r - 13.0f));
            chromeLine (g, o.x, o.y, in.x, in.y, 4.0f);
        }
        // resonant head: black, with a logo ring and a port hole
        const float hr = r - 14.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3b40), cx - hr * 0.35f, cy - hr * 0.45f, juce::Colour (0xff0b0b0d), cx + hr, cy + hr, true));
        g.fillEllipse (cx - hr, cy - hr, hr * 2.0f, hr * 2.0f);
        g.setColour (juce::Colour (0xffcf3a2f));
        g.drawEllipse (cx - hr * 0.6f, cy - hr * 0.6f, hr * 1.2f, hr * 1.2f, 6.0f);
        g.setColour (juce::Colour (0xffe9e4d8));
        g.setFont (juce::Font (juce::FontOptions (36.0f, juce::Font::bold)));
        g.drawText ("PercForge", juce::Rectangle<float> (cx - 120.0f, cy - 6.0f, 240.0f, 46.0f), juce::Justification::centred);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillEllipse (cx - hr * 0.75f, cy - hr * 0.85f, hr * 1.1f, hr * 0.7f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), cx + 92.0f, cy + 92.0f, juce::Colour (0xff2a2a2e), cx + 110.0f, cy + 110.0f, true));
        g.fillEllipse (cx + 74.0f, cy + 74.0f, 36.0f, 36.0f);
        g.setColour (juce::Colour (0xff9ba1a9));
        g.drawEllipse (cx + 74.0f, cy + 74.0f, 36.0f, 36.0f, 2.0f);
    }

    void drawCymbal (juce::Graphics& g, const Piece& p, juce::Colour bronze) const
    {
        const float cx = p.cx, cy = p.cy, rx = p.rx, ry = p.ry;
        // underside rim, so the cymbal has thickness
        g.setColour (bronze.darker (0.9f));
        g.fillEllipse (cx - rx, cy - ry + 2.5f, rx * 2.0f, ry * 2.0f);
        juce::ColourGradient top (bronze.brighter (0.75f), cx - rx * 0.25f, cy - ry * 0.6f, bronze.darker (0.35f), cx + rx, cy + ry, true);
        top.addColour (0.45, bronze);
        g.setGradientFill (top);
        g.fillEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
        // lathing: fine tonal grooves
        for (float k = 0.24f; k < 0.99f; k += 0.045f)
        {
            g.setColour ((int) (k * 100.0f) % 2 ? juce::Colours::white.withAlpha (0.10f) : juce::Colours::black.withAlpha (0.09f));
            g.drawEllipse (cx - rx * k, cy - ry * k, rx * 2.0f * k, ry * 2.0f * k, 0.8f);
        }
        // light sweeping across the grooves
        for (auto [a, alpha] : { std::pair<float, float> { -2.2f, 0.32f }, std::pair<float, float> { 0.95f, 0.16f } })
        {
            juce::Path sheen;
            sheen.addPieSegment (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, a - 0.35f, a + 0.35f, 0.25f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (alpha), cx, cy, juce::Colours::white.withAlpha (0.0f), cx + rx, cy, true));
            g.fillPath (sheen);
        }
        if (p.kind == China)   // upturned edge
        {
            g.setColour (bronze.darker (0.6f));
            g.drawEllipse (cx - rx + 2.0f, cy - ry + 1.0f, rx * 2.0f - 4.0f, ry * 2.0f - 2.0f, 4.0f);
        }
        g.setColour (bronze.darker (0.7f));
        g.drawEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, 1.0f);
        // bell, nut and felt
        const float bk = p.kind == Ride ? 0.22f : 0.17f, bw = rx * bk, bh = ry * 0.85f;
        g.setGradientFill (juce::ColourGradient (bronze.brighter (0.9f), cx - bw * 0.3f, cy - bh, bronze.darker (0.3f), cx + bw, cy + bh * 0.2f, true));
        g.fillEllipse (cx - bw, cy - bh * 0.85f, bw * 2.0f, bh * 1.2f);
        g.setColour (bronze.darker (0.6f));
        g.drawEllipse (cx - bw, cy - bh * 0.85f, bw * 2.0f, bh * 1.2f, 0.8f);
        g.setColour (juce::Colour (0xff8e1d1d));
        g.fillRoundedRectangle (cx - 4.0f, cy - bh * 0.9f - 6.0f, 8.0f, 5.0f, 1.5f);   // felt
        g.setColour (juce::Colour (0xff2a2d32));
        g.fillRoundedRectangle (cx - 3.0f, cy - bh * 0.9f - 11.0f, 6.0f, 5.0f, 1.0f);  // wing nut
    }

    void drawCowbell (juce::Graphics& g, const Piece& p) const
    {
        const float cx = p.cx, cy = p.cy;
        chromeLine (g, cx, cy + 24.0f, cx, cy + 112.0f, 4.0f);   // post down to the kick
        juce::Path bell;
        bell.startNewSubPath (cx - 15.0f, cy - 30.0f);
        bell.lineTo (cx + 15.0f, cy - 30.0f);
        bell.lineTo (cx + 26.0f, cy + 26.0f);
        bell.lineTo (cx - 26.0f, cy + 26.0f);
        bell.closeSubPath();
        juce::ColourGradient grad (juce::Colour (0xff22252a), cx - 26.0f, cy, juce::Colour (0xff1a1c20), cx + 26.0f, cy, false);
        grad.addColour (0.35, juce::Colour (0xff8d939b));
        grad.addColour (0.5, juce::Colour (0xff4a4f57));
        g.setGradientFill (grad);
        g.fillPath (bell);
        g.setColour (juce::Colour (0xff0c0d0f));
        g.fillEllipse (cx - 26.0f, cy + 20.0f, 52.0f, 12.0f);
        g.setColour (juce::Colours::black);
        g.strokePath (bell, juce::PathStrokeType (1.2f));
    }

    void drawTambourine (juce::Graphics& g, const Piece& p) const
    {
        const float cx = p.cx, cy = p.cy, rx = p.rx, ry = p.ry;
        g.setColour (juce::Colour (0xff6b4a2b));
        g.fillEllipse (cx - rx, cy - ry + 6.0f, rx * 2.0f, ry * 2.0f);
        g.setColour (juce::Colour (0xffc9a06a));
        g.drawEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, 7.0f);
        for (int i = 0; i < 6; ++i)   // jingles
        {
            const float a = kPi * 2.0f * (float) i / 6.0f + 0.4f;
            const float x = cx + std::cos (a) * rx, y = cy + std::sin (a) * ry;
            g.setGradientFill (chromeGrad (x - 6.0f, x + 6.0f, y));
            g.fillEllipse (x - 6.0f, y - 3.0f, 12.0f, 6.0f);
        }
    }

    void drawPedal (juce::Graphics& g, const Piece& p) const
    {
        const float cx = p.cx, cy = p.cy, rx = p.rx, ry = p.ry;
        if (p.kind == KickPedal)   // beater up to the batter side of the kick
            chromeLine (g, cx, cy - ry, cx + (cx < 500.0f ? 6.0f : -6.0f), cy - ry - 16.0f, 3.0f);
        else                       // hi-hat pull rod
            chromeLine (g, cx, cy - ry, cx, 250.0f, 2.5f);
        juce::Path foot;
        foot.startNewSubPath (cx - rx * 0.7f, cy - ry);
        foot.lineTo (cx + rx * 0.7f, cy - ry);
        foot.lineTo (cx + rx, cy + ry);
        foot.lineTo (cx - rx, cy + ry);
        foot.closeSubPath();
        g.setGradientFill (chromeGrad (cx - rx, cx + rx, cy));
        g.fillPath (foot);
        g.setColour (juce::Colour (0xff1b1d21));
        g.fillRect (cx - rx, cy + ry - 8.0f, rx * 2.0f, 8.0f);   // heel
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.strokePath (foot, juce::PathStrokeType (1.2f));
        for (float y = cy - ry + 6.0f; y < cy + ry - 10.0f; y += 6.0f)   // grip lines
        {
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.drawHorizontalLine ((int) y, cx - rx * 0.6f, cx + rx * 0.6f);
        }
    }

    // ================================================================== zones (stage paths)
    static juce::Path band (float cx, float cy, float rxOut, float ryOut, float rxIn, float ryIn, float a1, float a2)
    {
        juce::Path p;
        p.addCentredArc (cx, cy, rxOut, ryOut, 0.0f, a1, a2, true);
        p.addCentredArc (cx, cy, rxIn, ryIn, 0.0f, a2, a1, false);
        p.closeSubPath();
        return p;
    }

    // the area that plays this pad (used for hit flashes and outlines)
    juce::Path zone (int pad) const
    {
        for (const auto& p : pieces)
        {
            const float cx = p.cx, cy = p.cy, rx = p.rx, ry = p.ry, tau = kPi * 2.0f;
            juce::Path z;
            auto ell = [&] (float k) { z.addEllipse (cx - rx * k, cy - ry * k, rx * 2.0f * k, ry * 2.0f * k); return z; };
            switch (p.kind)
            {
                case Snare:
                    if (pad == p.pad)  return ell (0.82f);
                    if (pad == p.pad2) return band (cx, cy, rx * 1.1f, ry * 1.12f, rx * 0.84f, ry * 0.84f, kPi * 0.5f, kPi * 1.5f);
                    if (pad == p.pad3) return band (cx, cy, rx * 1.1f, ry * 1.12f, rx * 0.84f, ry * 0.84f, -kPi * 0.5f, kPi * 0.5f);
                    break;
                case Drum:
                    if (pad == p.pad)  return ell (0.86f);
                    if (pad == p.pad2) return band (cx, cy, rx * 1.1f, ry * 1.12f, rx * 0.88f, ry * 0.88f, 0.0f, tau);
                    break;
                case Hat:
                    if (pad == p.pad)  return ell (0.4f);
                    if (pad == p.pad2) return band (cx, cy, rx * 0.72f, ry * 0.72f, rx * 0.4f, ry * 0.4f, 0.0f, tau);
                    if (pad == p.pad3) return band (cx, cy, rx * 1.05f, ry * 1.05f, rx * 0.72f, ry * 0.72f, 0.0f, tau);
                    break;
                case Ride:
                    if (pad == p.pad2) return ell (0.22f);
                    if (pad == p.pad)  return band (cx, cy, rx * 0.8f, ry * 0.8f, rx * 0.22f, ry * 0.22f, 0.0f, tau);
                    if (pad == p.pad3) return band (cx, cy, rx * 1.05f, ry * 1.05f, rx * 0.8f, ry * 0.8f, 0.0f, tau);
                    break;
                case HatPedal:
                    if (pad == p.pad2) { z.addRectangle (cx - rx, cy - ry, rx * 2.0f, ry * 0.75f); return z; }
                    if (pad == p.pad)  { z.addRectangle (cx - rx, cy - ry * 0.25f, rx * 2.0f, ry * 1.25f); return z; }
                    break;
                case KickPedal:
                    if (pad == p.pad && p.pad != 0) { z.addRectangle (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f); return z; }
                    break;
                case Cowbell:
                case Tambourine:
                    if (pad == p.pad) { z.addRectangle (cx - rx * 1.2f, cy - ry * 1.2f, rx * 2.4f, ry * 2.4f); return z; }
                    break;
                case Kick:
                case Cymbal:
                case China:
                case Stack:
                    if (pad == p.pad || pad == p.pad2) return ell (1.0f);
                    break;
            }
        }
        return {};
    }

    void outline (juce::Graphics& g, int pad, juce::Colour c, float width) const
    {
        auto z = zone (pad);
        if (z.isEmpty()) return;
        juce::Path dashed;
        const float dashes[] { 12.0f, 8.0f };
        juce::PathStrokeType (width).createDashedStroke (dashed, z, dashes, 2);
        g.setColour (c);
        g.fillPath (dashed);
    }

    void drawOverlays (juce::Graphics& g) const
    {
        for (int pad = 0; pad < perc::kNumPads; ++pad)
            if (const float fl = flashLevel[(size_t) pad]; fl > 0.0f)
            {
                const auto z = zone (pad);
                g.setColour (juce::Colours::white.withAlpha (0.55f * fl));
                g.fillPath (z);
                g.setColour (teal.withAlpha (0.8f * fl));
                g.strokePath (z, juce::PathStrokeType (3.0f));
            }
        if (hover >= 0) outline (g, hover, juce::Colours::white.withAlpha (0.6f), 3.0f);
        if (learning >= 0) outline (g, learning, blood, 5.0f);
        else if (selected >= 0) outline (g, selected, accent, 4.0f);
    }

    // ================================================================== labels (screen pixels, so they stay readable)
    void drawLabels (juce::Graphics& g) const
    {
        const float fs = juce::jlimit (10.0f, 14.0f, 13.0f * scale / 0.5f);
        for (const auto& p : pieces)
        {
            if (p.kind == HatPedal || p.kind == KickPedal) continue;
            const bool onHead = p.kind == Drum || p.kind == Snare || p.kind == Kick;
            const float ly = p.kind == Kick ? p.cy - 72.0f : onHead ? p.cy : p.cy - p.ry - 12.0f;
            const auto c = juce::Point<float> (p.cx, ly).transformedBy (toScreen);
            const float w = juce::jmax (60.0f, juce::jmin (150.0f, p.rx * 2.2f * scale));
            label (g, info[(size_t) p.pad], { c.x - w * 0.5f, c.y - fs, w, fs * 2.0f }, fs,
                   onHead && p.kind != Kick ? juce::Colour (0xff2b2521) : juce::Colours::white, ! onHead || p.kind == Kick);
        }
        // the pad under the mouse, spelled out (also the rims, chokes, bell, hi-hat and pedal zones)
        if (hover < 0)
            return;
        auto r = getLocalBounds().toFloat().removeFromTop (fs + 8.0f).reduced (4.0f, 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        r = r.withWidth (juce::jmin (r.getWidth(), 300.0f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (fs)));
        const auto& i = info[(size_t) hover];
        const auto text = i.name + "  " + i.note + (i.samples ? "  (your samples)" : "");
        g.drawFittedText (text, r.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    void label (juce::Graphics& g, const Info& i, juce::Rectangle<float> r, float fs, juce::Colour ink, bool shadowed) const
    {
        g.setFont (juce::Font (juce::FontOptions (fs, juce::Font::bold)));
        if (shadowed)
        {
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawFittedText (i.name, r.translated (1.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
        g.setColour (ink);
        g.drawFittedText (i.name, r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        if (i.samples)
        {
            g.setColour (teal);
            g.fillEllipse (r.getRight() - 6.0f, r.getY() + 2.0f, 6.0f, 6.0f);
        }
    }
};
