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
        juce::DropShadow (Colour (0xfff5a623), 10, {}).drawForPath (g, sel);
        g.setColour (Colour (0xfff5a623));
        g.strokePath (sel, PathStrokeType (2.0f));
    }
    drawScrew (g, r.getX() + 8.0f, r.getY() + 8.0f, 0.6f);
    drawScrew (g, r.getRight() - 8.0f, r.getY() + 8.0f, 2.1f);
    drawScrew (g, r.getX() + 8.0f, r.getBottom() - 8.0f, 1.2f);
    drawScrew (g, r.getRight() - 8.0f, r.getBottom() - 8.0f, 0.2f);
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

// metal footswitch: hex nut and a dome that sits lower when the pedal is on
class Footswitch : public juce::Button
{
public:
    Footswitch() : juce::Button ("footswitch") { setClickingTogglesState (true); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat();
        const float cx = b.getCentreX(), cy = b.getCentreY();
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 1.0f;
        Path nut; nut.addPolygon ({ cx, cy }, 6, R, juce::MathConstants<float>::pi / 6.0f);
        ColourGradient ng (Colour (0xffd0d0d0), 0.0f, cy - R, Colour (0xff4a4a4a), 0.0f, cy + R, false);
        g.setGradientFill (ng);
        g.fillPath (nut);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.strokePath (nut, PathStrokeType (1.0f));
        const float r = R * (on || down ? 0.66f : 0.72f);
        const float dy = (on || down) ? 1.0f : 0.0f;
        ColourGradient dg (on ? Colour (0xffa8a8a8) : Colour (0xffffffff), cx - 3.0f, cy - 4.0f + dy,
                           on ? Colour (0xff2e2e2e) : Colour (0xff707070), cx - 3.0f + r * 1.4f, cy - 4.0f + dy, true);
        g.setGradientFill (dg);
        g.fillEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f);
        g.setColour (Colours::black.withAlpha (over ? 0.9f : 0.7f));
        g.drawEllipse (cx - r, cy - r + dy, r * 2.0f, r * 2.0f, 1.0f);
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
