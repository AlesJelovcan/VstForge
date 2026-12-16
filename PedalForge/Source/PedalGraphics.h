#pragma once
// PedalForge drawing: 3D stomp boxes, knobs, footswitches, cables.
// Prototyped in a browser canvas first; every call here mirrors that prototype.
#include <juce_gui_basics/juce_gui_basics.h>

namespace gfx
{
using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Path;
using juce::PathStrokeType;
using juce::Point;
using juce::Rectangle;

inline juce::Font font (float size, bool bold = false, bool mono = false)
{
    auto o = juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain);
    if (mono) o = o.withName (juce::Font::getDefaultMonospacedFontName());
    return juce::Font (o);
}

// knob: value arc, drop shadow, shaded body, highlight, pointer. Angles: 0 = 12 o'clock, clockwise.
inline void drawKnob (Graphics& g, float cx, float cy, float rad, float value01, bool active)
{
    juce::Graphics::ScopedSaveState state (g);
    if (! active) g.setOpacity (0.35f);
    const float a0 = -0.75f * juce::MathConstants<float>::pi, a1 = 0.75f * juce::MathConstants<float>::pi;
    const float av = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, value01);
    const PathStrokeType arcStroke (juce::jmax (1.8f, rad * 0.17f), PathStrokeType::curved, PathStrokeType::rounded);
    const float ar = rad + juce::jmax (3.0f, rad * 0.27f);

    Path track; track.addCentredArc (cx, cy, ar, ar, 0.0f, a0, a1, true);
    g.setColour (Colours::black.withAlpha (0.45f * (active ? 1.0f : 0.35f)));
    g.strokePath (track, arcStroke);
    Path val; val.addCentredArc (cx, cy, ar, ar, 0.0f, a0, av, true);
    g.setColour (Colours::white.withAlpha (0.92f * (active ? 1.0f : 0.35f)));
    g.strokePath (val, arcStroke);

    g.setColour (Colours::black.withAlpha (0.5f * (active ? 1.0f : 0.35f)));
    g.fillEllipse (cx + 1.0f - rad * 1.03f, cy + rad * 0.17f - rad * 1.03f, rad * 2.06f, rad * 2.06f);

    ColourGradient body (Colour (0xff6a6a6a), cx - rad * 0.35f, cy - rad * 0.45f,
                         Colour (0xff0c0c0c), cx - rad * 0.35f + rad * 1.5f, cy - rad * 0.45f, true);
    body.addColour (0.55, Colour (0xff262626));
    g.setGradientFill (body);
    g.fillEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, 1.0f);

    g.setColour (Colours::white.withAlpha (0.18f));
    g.fillEllipse (cx - rad * 0.75f, cy - rad * 0.67f, rad * 0.9f, rad * 0.5f);

    const float s = std::sin (av), c = std::cos (av);
    g.setColour (Colour (0xfffafafa));
    g.drawLine (cx + s * rad * 0.2f, cy - c * rad * 0.2f, cx + s * rad * 0.85f, cy - c * rad * 0.85f, juce::jmax (1.6f, rad * 0.15f));
}

inline void drawScrew (Graphics& g, float x, float y, float angle)
{
    ColourGradient sg (Colour (0xfff2f2f2), x - 1.0f, y - 1.0f, Colour (0xff6b6b6b), x + 2.2f, y + 2.2f, true);
    g.setGradientFill (sg);
    g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawLine (x - std::cos (angle) * 2.2f, y - std::sin (angle) * 2.2f, x + std::cos (angle) * 2.2f, y + std::sin (angle) * 2.2f, 1.0f);
}

inline void drawLed (Graphics& g, float cx, float cy, bool on)
{
    if (on)
    {
        ColourGradient glow (Colour (0xffff3c28).withAlpha (0.65f), cx, cy, Colour (0xffff3c28).withAlpha (0.0f), cx + 14.0f, cy, true);
        g.setGradientFill (glow);
        g.fillEllipse (cx - 14.0f, cy - 14.0f, 28.0f, 28.0f);
    }
    ColourGradient lg (on ? Colour (0xffffd2c8) : Colour (0xff6a2420), cx - 1.2f, cy - 1.2f,
                       on ? Colour (0xffa3120a) : Colour (0xff260807), cx + 4.0f, cy + 4.0f, true);
    if (on) lg.addColour (0.5, Colour (0xffff3b30));
    g.setGradientFill (lg);
    g.fillEllipse (cx - 4.2f, cy - 4.2f, 8.4f, 8.4f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawEllipse (cx - 4.2f, cy - 4.2f, 8.4f, 8.4f, 1.0f);
}

inline void drawDisplay (Graphics& g, Rectangle<float> r, const juce::String& text, bool on)
{
    g.setColour (Colour (0xff0b0d10));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setColour (on ? Colour (0xffffbf5a) : Colour (0xff5a4a30));
    g.setFont (font (juce::jmin (10.0f, r.getHeight() * 0.62f), true, true));
    g.drawFittedText (text, r.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
}

// The FX Loop's screen: the hosted plugin's signal path as blocks, IN -> AMP -> IR -> OUT, one row per chain.
struct LoopBlock { juce::String kind, name; };
using LoopChain = std::vector<LoopBlock>;

inline void drawLoopScreen (Graphics& g, Rectangle<float> r, const juce::String& head,
                            const std::vector<LoopChain>& chains, const juce::String& emptyText, bool on, float sy)
{
    const Colour amber = on ? Colour (0xffffbf5a) : Colour (0xff6a5230);
    g.setColour (Colour (0xff0b0d10));
    g.fillRoundedRectangle (r, 4.0f * sy);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r, 4.0f * sy, 1.0f);
    g.setColour (amber.withAlpha (0.035f));   // faint lines, like a backlit LCD
    for (float y = r.getY() + 2.0f; y < r.getBottom() - 2.0f; y += 2.0f * sy)
        g.drawHorizontalLine ((int) y, r.getX() + 2.0f, r.getRight() - 2.0f);

    auto in = r.reduced (6.0f * sy, 4.0f * sy);
    g.setFont (font (8.0f * sy, true, true));
    g.setColour (amber);
    g.drawFittedText (head, in.removeFromTop (10.0f * sy).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    in.removeFromTop (3.0f * sy);
    if (chains.empty())
    {
        g.setColour (amber.withAlpha (0.5f));
        g.setFont (font (9.0f * sy, true, true));
        g.drawFittedText (emptyText, in.toNearestInt(), juce::Justification::centred, 2, 0.8f);
        return;
    }

    auto arrow = [&] (float x0, float x1, float y)
    {
        g.setColour (amber.withAlpha (0.8f));
        g.drawLine (x0, y, x1 - 3.0f * sy, y, 1.0f);
        Path p;
        p.addTriangle (x1, y, x1 - 4.0f * sy, y - 2.5f * sy, x1 - 4.0f * sy, y + 2.5f * sy);
        g.fillPath (p);
    };
    const float lab = 14.0f * sy;
    g.setFont (font (7.0f * sy, true, true));
    g.setColour (amber.withAlpha (0.7f));
    g.drawText ("IN", Rectangle<float> (in.getX(), in.getCentreY() - 5.0f * sy, lab, 10.0f * sy), juce::Justification::centredLeft);
    g.drawText ("OUT", Rectangle<float> (in.getRight() - lab - 4.0f * sy, in.getCentreY() - 5.0f * sy, lab + 4.0f * sy, 10.0f * sy),
                juce::Justification::centredRight);
    const float inX = in.getX() + lab - 2.0f * sy, outX = in.getRight() - lab - 4.0f * sy;
    const auto lane = in.withTrimmedLeft (lab + 2.0f * sy).withTrimmedRight (lab + 6.0f * sy);
    const float rowH = lane.getHeight() / (float) chains.size();
    const float gap = 9.0f * sy;
    for (size_t c = 0; c < chains.size(); ++c)
    {
        const auto row = lane.withHeight (rowH).translated (0.0f, rowH * (float) c).reduced (0.0f, 2.0f * sy);
        const auto& ch = chains[c];
        if (ch.empty()) continue;
        const float bw = (row.getWidth() - gap * (float) (ch.size() + 1)) / (float) ch.size();
        float x = row.getX();
        if (chains.size() > 1)
        {
            // split after IN, join before OUT
            g.setColour (amber.withAlpha (0.8f));
            g.drawLine (inX, in.getCentreY(), row.getX(), row.getCentreY(), 1.0f);
            g.drawLine (row.getRight(), row.getCentreY(), outX, in.getCentreY(), 1.0f);
        }
        else
            arrow (inX, x + gap, row.getCentreY());
        x += gap;
        for (size_t i = 0; i < ch.size(); ++i)
        {
            const Rectangle<float> b { x, row.getY(), bw, row.getHeight() };
            g.setColour (amber.withAlpha (0.10f));
            g.fillRoundedRectangle (b, 3.0f * sy);
            g.setColour (amber.withAlpha (0.85f));
            g.drawRoundedRectangle (b, 3.0f * sy, 1.0f);
            auto t = b.reduced (3.0f * sy, 2.0f * sy);
            g.setFont (font (7.0f * sy, true, true));
            g.setColour (amber.withAlpha (0.65f));
            g.drawText (ch[i].kind, t.removeFromTop (8.0f * sy), juce::Justification::centredLeft);
            g.setFont (font (8.0f * sy, true, true));
            g.setColour (amber);
            g.drawFittedText (ch[i].name, t.toNearestInt(), juce::Justification::centredLeft, t.getHeight() > 22.0f * sy ? 2 : 1, 0.75f);
            x += bw;
            const bool last = i + 1 == ch.size();
            if (! last) arrow (x, x + gap, row.getCentreY());
            else if (chains.size() == 1) arrow (x, outX, row.getCentreY());
            x += gap;
        }
    }
}

// rubber treadle; the lit bar shows the pedal position (toe at the top)
inline void drawTreadle (Graphics& g, Rectangle<float> r, float value01, bool on, bool active)
{
    ColourGradient tg (Colour (0xff3a3a3a), r.getX(), r.getY(), Colour (0xff111111), r.getX(), r.getBottom(), false);
    g.setGradientFill (tg);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    for (int k = 1; k < 9; ++k)
    {
        const float yy = r.getY() + (float) k * r.getHeight() / 9.0f;
        g.setColour (Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) yy, r.getX() + 6.0f, r.getRight() - 12.0f);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawHorizontalLine ((int) yy + 1, r.getX() + 6.0f, r.getRight() - 12.0f);
    }
    auto bar = Rectangle<float> (r.getRight() - 8.0f, r.getY() + 4.0f, 4.0f, r.getHeight() - 8.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (bar, 2.0f);
    const float fillH = bar.getHeight() * juce::jlimit (0.0f, 1.0f, value01);
    g.setColour ((on && active) ? Colour (0xffffbf5a) : Colour (0xff5a4a30));
    g.fillRoundedRectangle (bar.withTop (bar.getBottom() - fillH), 2.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.8f : 0.35f));
    g.setFont (font (7.0f, true));
    const auto lab = r.withTrimmedRight (8.0f).toNearestInt();
    g.drawText ("TOE", lab.withHeight (14), juce::Justification::centred);
    g.drawText ("HEEL", lab.withTop (lab.getBottom() - 14), juce::Justification::centred);
}

// the stomp-box enclosure: shadow, shaded body, gloss, diagonal sheen, bevel, screws
inline void drawEnclosure (Graphics& g, Rectangle<float> r, Colour body, bool selected)
{
    Path shape; shape.addRoundedRectangle (r, 9.0f);
    juce::DropShadow (Colours::black.withAlpha (0.7f), 12, { 0, 5 }).drawForPath (g, shape);
    if (selected) juce::DropShadow (Colour (0xfff5a623), 12, {}).drawForPath (g, shape);

    ColourGradient bg (body.brighter (0.35f), 0.0f, r.getY(), body.darker (0.5f), 0.0f, r.getBottom(), false);
    bg.addColour (0.5, body);
    g.setGradientFill (bg);
    g.fillPath (shape);
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        ColourGradient gloss (Colours::white.withAlpha (0.26f), 0.0f, r.getY(), Colours::white.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.42f, false);
        g.setGradientFill (gloss);
        g.fillRect (r.withHeight (r.getHeight() * 0.42f));
        ColourGradient sheen (Colours::white.withAlpha (0.0f), r.getX(), r.getY(), Colours::white.withAlpha (0.0f), r.getRight(), r.getY() + r.getHeight() * 0.6f, false);
        sheen.addColour (0.45, Colours::white.withAlpha (0.10f));
        sheen.addColour (0.55, Colours::white.withAlpha (0.0f));
        g.setGradientFill (sheen);
        g.fillRect (r);
    }
    ColourGradient bevel (Colours::white.withAlpha (0.45f), 0.0f, r.getY(), Colours::black.withAlpha (0.55f), 0.0f, r.getBottom(), false);
    bevel.addColour (0.5, Colours::white.withAlpha (0.05f));
    g.setGradientFill (bevel);
    g.drawRoundedRectangle (r.reduced (0.75f), 8.5f, 1.5f);

    if (selected)
    {
        Path sel; sel.addRoundedRectangle (r.expanded (1.0f), 10.0f);
        g.setColour (Colour (0xfff5a623));
        g.strokePath (sel, PathStrokeType (2.0f));
    }
    drawScrew (g, r.getX() + 8.0f, r.getY() + 8.0f, 0.6f);
    drawScrew (g, r.getRight() - 8.0f, r.getY() + 8.0f, 2.1f);
    drawScrew (g, r.getX() + 8.0f, r.getBottom() - 8.0f, 1.2f);
    drawScrew (g, r.getRight() - 8.0f, r.getBottom() - 8.0f, 0.2f);
}

// a fine woven texture (tiled over painted enclosures), made once
inline const juce::Image& linenTexture()
{
    static const juce::Image tex = []
    {
        juce::Image img (juce::Image::ARGB, 128, 128, true);
        juce::Random rnd (7);
        juce::Image::BitmapData d (img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
            {
                // threads both ways plus grain: light or dark, low alpha
                const float weave = 0.5f + 0.25f * std::sin ((float) x * 1.9f) + 0.25f * std::sin ((float) y * 2.3f);
                const float v = juce::jlimit (0.0f, 1.0f, weave * 0.6f + rnd.nextFloat() * 0.4f);
                const auto c = v > 0.5f ? Colours::white.withAlpha ((v - 0.5f) * 0.22f) : Colours::black.withAlpha ((0.5f - v) * 0.3f);
                d.setPixelColour (x, y, c);
            }
        return img;
    }();
    return tex;
}

// painted enclosure (skins): the pedal's colour with a woven texture, gloss and a dark edge, like a printed pedal
inline void drawPaintedEnclosure (Graphics& g, Rectangle<float> r, Colour body, bool on, bool selected)
{
    Path shape; shape.addRoundedRectangle (r, 9.0f);
    juce::DropShadow (Colours::black.withAlpha (0.7f), 12, { 0, 5 }).drawForPath (g, shape);
    if (selected) juce::DropShadow (Colour (0xfff5a623), 12, {}).drawForPath (g, shape);
    if (! on) body = body.withMultipliedSaturation (0.4f).withMultipliedBrightness (0.6f);
    ColourGradient bg (body.brighter (0.2f), 0.0f, r.getY(), body.darker (0.35f), 0.0f, r.getBottom(), false);
    g.setGradientFill (bg);
    g.fillPath (shape);
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        g.setTiledImageFill (linenTexture(), 0, 0, 1.0f);
        g.fillRect (r);
        ColourGradient gloss (Colours::white.withAlpha (0.18f), 0.0f, r.getY(), Colours::white.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.3f, false);
        g.setGradientFill (gloss);
        g.fillRect (r);
    }
    g.setColour (Colours::black.withAlpha (0.75f));
    g.strokePath (shape, PathStrokeType (2.0f));
    ColourGradient bevel (Colours::white.withAlpha (0.4f), 0.0f, r.getY(), Colours::black.withAlpha (0.4f), 0.0f, r.getBottom(), false);
    g.setGradientFill (bevel);
    g.drawRoundedRectangle (r.reduced (2.0f), 7.5f, 1.2f);
    if (selected)
    {
        g.setColour (Colour (0xfff5a623));
        g.drawRoundedRectangle (r.expanded (1.0f), 10.0f, 2.0f);
    }
}

// a picture scaled to cover `size` (cropped, centred), its edges fading out over `feather` px; done once per size
inline juce::Image coverScaled (const juce::Image& src, juce::Rectangle<int> size, float feather = 0.0f)
{
    juce::Image out (juce::Image::ARGB, juce::jmax (1, size.getWidth()), juce::jmax (1, size.getHeight()), true);
    {
        juce::Graphics g (out);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const float s = juce::jmax ((float) out.getWidth() / (float) src.getWidth(), (float) out.getHeight() / (float) src.getHeight());
        const float w = (float) src.getWidth() * s, h = (float) src.getHeight() * s;
        // big pictures shrunk in one step alias: halve them first
        juce::Image step = src;
        while (step.getWidth() > 2 * (int) w + 2 && step.getHeight() > 2 * (int) h + 2)
            step = step.rescaled (step.getWidth() / 2, step.getHeight() / 2, Graphics::highResamplingQuality);
        g.drawImage (step, juce::Rectangle<float> (((float) out.getWidth() - w) * 0.5f, ((float) out.getHeight() - h) * 0.5f, w, h));
    }
    if (feather > 0.5f)
    {
        juce::Image::BitmapData d (out, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < out.getHeight(); ++y)
            for (int x = 0; x < out.getWidth(); ++x)
            {
                const float e = (float) juce::jmin (juce::jmin (x, out.getWidth() - 1 - x), juce::jmin (y, out.getHeight() - 1 - y));
                if (e >= feather) continue;
                const float t = e / feather, a = t * t * (3.0f - 2.0f * t);
                auto c = d.getPixelColour (x, y);
                d.setPixelColour (x, y, c.withMultipliedAlpha (a));
            }
    }
    return out;
}

// mini toggle switch: hex nut and a metal bat lever; 2 or 3 positions (index 0 = down, last = up)
inline void drawToggle (Graphics& g, float cx, float cy, float r, int index, int positions, bool active)
{
    juce::Graphics::ScopedSaveState state (g);
    if (! active) g.setOpacity (0.4f);
    Path nut; nut.addPolygon ({ cx, cy }, 6, r * 0.75f, juce::MathConstants<float>::pi / 6.0f);
    ColourGradient ng (Colour (0xffe0e0e0), 0.0f, cy - r, Colour (0xff505050), 0.0f, cy + r, false);
    g.setGradientFill (ng);
    g.fillPath (nut);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.strokePath (nut, PathStrokeType (0.8f));
    const float t = positions <= 1 ? 0.0f : (float) index / (float) (positions - 1);   // 0 down .. 1 up
    const float len = r * 1.25f * (positions == 3 && index == 1 ? 0.35f : 1.0f);
    const float dir = 1.0f - 2.0f * t;            // +1 down, -1 up
    const float tipY = cy + dir * len;
    // position marks
    g.setColour (Colours::white.withAlpha (0.6f));
    for (int k = 0; k < positions; ++k)
    {
        const float my = cy + (1.0f - 2.0f * (positions <= 1 ? 0.0f : (float) k / (float) (positions - 1))) * r * 1.35f;
        g.fillEllipse (cx + r * 1.05f, my - 1.0f, 2.0f, 2.0f);
    }
    ColourGradient lever (Colour (0xfff5f5f5), cx - r * 0.3f, 0.0f, Colour (0xff6a6a6a), cx + r * 0.35f, 0.0f, false);
    g.setGradientFill (lever);
    const float lw = juce::jmax (2.0f, r * 0.42f);
    Path bat;
    bat.addRoundedRectangle (cx - lw * 0.5f, juce::jmin (cy, tipY), lw, std::abs (tipY - cy) + 0.01f, lw * 0.5f);
    g.fillPath (bat);
    g.fillEllipse (cx - lw * 0.65f, tipY - lw * 0.65f, lw * 1.3f, lw * 1.3f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawEllipse (cx - lw * 0.65f, tipY - lw * 0.65f, lw * 1.3f, lw * 1.3f, 0.7f);
}

// rotary selector: a pointer knob with a dot for every position
inline void drawSelector (Graphics& g, float cx, float cy, float r, int index, int positions, bool active)
{
    juce::Graphics::ScopedSaveState state (g);
    if (! active) g.setOpacity (0.4f);
    const float a0 = -0.75f * juce::MathConstants<float>::pi, a1 = 0.75f * juce::MathConstants<float>::pi;
    for (int k = 0; k < positions; ++k)
    {
        const float a = a0 + (a1 - a0) * (float) k / (float) juce::jmax (1, positions - 1);
        g.setColour (k == index ? Colour (0xffffbf5a) : Colours::white.withAlpha (0.55f));
        const float d = k == index ? 2.6f : 1.8f;
        g.fillEllipse (cx + std::sin (a) * r * 1.38f - d * 0.5f, cy - std::cos (a) * r * 1.38f - d * 0.5f, d, d);
    }
    const float a = a0 + (a1 - a0) * (float) index / (float) juce::jmax (1, positions - 1);
    // chicken-head style pointer body
    Path p;
    p.addEllipse (cx - r * 0.78f, cy - r * 0.78f, r * 1.56f, r * 1.56f);
    p.addTriangle (cx - r * 0.45f, cy - r * 0.4f, cx + r * 0.45f, cy - r * 0.4f, cx, cy - r * 1.18f);
    p.applyTransform (juce::AffineTransform::rotation (a, cx, cy));
    juce::DropShadow (Colours::black.withAlpha (0.6f), 3, { 1, 2 }).drawForPath (g, p);
    ColourGradient body (Colour (0xfff2ead8), cx - r * 0.5f, cy - r * 0.6f, Colour (0xff8a826f), cx + r * 0.7f, cy + r * 0.7f, false);
    g.setGradientFill (body);
    g.fillPath (p);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.strokePath (p, PathStrokeType (0.8f));
    g.drawLine (cx, cy, cx + std::sin (a) * r * 1.05f, cy - std::cos (a) * r * 1.05f, juce::jmax (1.0f, r * 0.14f));
}

// patch cable between two jacks, with metal plugs
// patch cable between two jacks. Stereo signals get a pair of cables (blue-ish sheen), mono a single one.
inline void drawCable (Graphics& g, float x0, float x1, float y, bool stereo = false)
{
    const float sag = juce::jlimit (6.0f, 18.0f, std::abs (x1 - x0) * 0.08f + 6.0f);
    auto one = [&] (float dy, float width, Colour sheen)
    {
        Path cable;
        cable.startNewSubPath (x0, y + dy);
        cable.cubicTo (x0 + 6.0f, y + dy + sag, x1 - 6.0f, y + dy + sag, x1, y + dy);
        g.setColour (Colour (0xff0a0a0a));
        g.strokePath (cable, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (sheen);
        g.strokePath (cable, PathStrokeType (1.1f), juce::AffineTransform::translation (0.0f, -1.0f));
    };
    if (stereo) { one (-3.2f, 3.6f, Colour (0xff3d8bfd).withAlpha (0.55f)); one (3.2f, 3.6f, Colour (0xff3d8bfd).withAlpha (0.55f)); }
    else one (0.0f, 5.0f, Colours::white.withAlpha (0.12f));
    for (float px : { x0, x1 })
    {
        ColourGradient jg (Colour (0xffe8e8e8), 0.0f, y - 4.0f, Colour (0xff666666), 0.0f, y + 4.0f, false);
        g.setGradientFill (jg);
        g.fillRoundedRectangle (px - 3.0f, y - 4.0f, 6.0f, 8.0f, 1.5f);
    }
}

// the engage switch, in one of the styles real pedals use (face::Switch numbering)
class Footswitch : public juce::Button
{
public:
    enum Style { stomp, topper, soft, ring, pad };
    Footswitch() : juce::Button ("footswitch") { setClickingTogglesState (true); }
    void setStyle (int s, Colour bodyColour) { style = s; body = bodyColour; repaint(); }
    int getStyle() const { return style; }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat();
        if (style == pad) { paintPad (g, b, on, over, down); return; }
        const float cx = b.getCentreX(), cy = b.getCentreY();
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 1.0f;
        if (style == soft) { paintSoft (g, cx, cy, R, on, over, down); return; }

        // hex nut (stomp, topper) or a plain bezel (ring)
        if (style == ring)
        {
            g.setColour (Colour (0xff1a1a1a));
            g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
            const auto lit = Colour (0xff3d8bfd);
            if (on)
            {
                ColourGradient glow (lit.withAlpha (0.55f), cx, cy, lit.withAlpha (0.0f), cx + R * 1.5f, cy, true);
                g.setGradientFill (glow);
                g.fillEllipse (cx - R * 1.5f, cy - R * 1.5f, R * 3.0f, R * 3.0f);
            }
            g.setColour (on ? lit.brighter (0.4f) : Colour (0xff2a3446));
            g.drawEllipse (cx - R * 0.82f, cy - R * 0.82f, R * 1.64f, R * 1.64f, juce::jmax (2.0f, R * 0.14f));
        }
        else
        {
            Path nut; nut.addPolygon ({ cx, cy }, 6, R, juce::MathConstants<float>::pi / 6.0f);
            ColourGradient ng (Colour (0xffd0d0d0), 0.0f, cy - R, Colour (0xff4a4a4a), 0.0f, cy + R, false);
            g.setGradientFill (ng);
            g.fillPath (nut);
            g.setColour (Colours::black.withAlpha (0.6f));
            g.strokePath (nut, PathStrokeType (1.0f));
        }
        const bool pressed = on || down;
        const float dy = pressed ? 1.0f : 0.0f;
        if (style == topper)
        {
            // big coloured plastic cap with a rim, sits on the switch
            const auto cap = body.withRotatedHue (0.5f).withSaturation (0.75f).withBrightness (0.85f);
            const float r = R * 1.02f;
            juce::DropShadow (Colours::black.withAlpha (0.6f), 5, { 0, 3 }).drawForPath (g, [&] { Path p; p.addEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f); return p; }());
            ColourGradient cg (cap.brighter (0.5f), cx - r * 0.4f, cy - r * 0.5f + dy, cap.darker (0.6f), cx + r * 0.6f, cy + r * 0.8f + dy, true);
            g.setGradientFill (cg);
            g.fillEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f);
            g.setColour (Colours::black.withAlpha (over ? 0.85f : 0.6f));
            g.drawEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.25f));
            g.drawEllipse (cx - r * 0.7f, cy - r * 0.7f + dy, r * 1.4f, r * 1.4f, 1.0f);
            return;
        }
        const float r = R * (style == ring ? 0.6f : (pressed ? 0.66f : 0.72f));
        ColourGradient dg (on ? Colour (0xffa8a8a8) : Colour (0xffffffff), cx - 3.0f, cy - 4.0f + dy,
                           on ? Colour (0xff2e2e2e) : Colour (0xff707070), cx - 3.0f + r * 1.4f, cy - 4.0f + dy, true);
        g.setGradientFill (dg);
        g.fillEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f);
        g.setColour (Colours::black.withAlpha (over ? 0.9f : 0.7f));
        g.drawEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f, 1.0f);
    }

private:
    int style = stomp;
    Colour body { 0xff808080 };

    // soft-touch: chrome bezel ring and a black rubber button
    void paintSoft (Graphics& g, float cx, float cy, float R, bool on, bool over, bool down)
    {
        ColourGradient bz (Colour (0xfff0f0f0), cx, cy - R, Colour (0xff5a5a5a), cx, cy + R, false);
        g.setGradientFill (bz);
        g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
        const float r = R * 0.74f, dy = (on || down) ? 0.8f : 0.0f;
        ColourGradient rb (Colour (0xff4a4a4a), cx - r * 0.3f, cy - r * 0.4f + dy, Colour (0xff0d0d0d), cx + r * 0.6f, cy + r * 0.7f + dy, true);
        g.setGradientFill (rb);
        g.fillEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f);
        g.setColour (Colours::black.withAlpha (over ? 0.95f : 0.75f));
        g.drawEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.12f));
        g.fillEllipse (cx - r * 0.55f, cy - r * 0.6f + dy, r * 0.8f, r * 0.45f);
    }

    // compact-pedal pad: a rubber plate hinged at its top edge, ribbed, a little darker when pressed
    void paintPad (Graphics& g, Rectangle<float> b, bool on, bool over, bool down)
    {
        auto r = b.reduced (1.0f);
        Path p; p.addRoundedRectangle (r, 6.0f);
        juce::DropShadow (Colours::black.withAlpha (0.7f), 6, { 0, 3 }).drawForPath (g, p);
        const auto plate = body.darker (0.55f).withMultipliedSaturation (0.7f);
        ColourGradient pg (plate.brighter (0.35f), 0.0f, r.getY(), plate.darker (0.4f), 0.0f, r.getBottom(), false);
        g.setGradientFill (pg);
        g.fillPath (p);
        g.setColour (Colour (0xff141414).withAlpha (0.85f));   // rubber insert
        auto rub = r.reduced (r.getWidth() * 0.12f, r.getHeight() * 0.22f).translated (0.0f, r.getHeight() * 0.08f);
        g.fillRoundedRectangle (rub, 3.0f);
        g.setColour (Colours::white.withAlpha (0.08f));
        for (float x = rub.getX() + 4.0f; x < rub.getRight() - 2.0f; x += 4.0f)
            g.drawVerticalLine ((int) x, rub.getY() + 2.0f, rub.getBottom() - 2.0f);
        g.setColour (Colours::black.withAlpha (0.55f));          // hinge line
        g.drawHorizontalLine ((int) (r.getY() + 4.0f), r.getX() + 6.0f, r.getRight() - 6.0f);
        if (on || down)
        {
            g.setColour (Colours::black.withAlpha (0.18f));
            g.fillPath (p);
        }
        g.setColour (Colours::black.withAlpha (over ? 0.9f : 0.7f));
        g.strokePath (p, PathStrokeType (1.2f));
    }
};

// 3D knobs everywhere in the editor
class PedalLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s) override
    {
        const float rad = juce::jmin ((float) w, (float) h) * 0.5f - juce::jmax (5.0f, (float) juce::jmin (w, h) * 0.12f);
        drawKnob (g, (float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f, juce::jmax (6.0f, rad), pos, s.isEnabled());
    }
};
} // namespace gfx
