#pragma once
// The hardware look shared with VoxChain (VoxChain/Source/PluginEditor.cpp, VoxLook), MasterForge and SynthForge
// (copied from MasterForge/Source/HardwareLook.h): metal knobs with knurled skirts and LED scales, LED push buttons,
// LCD windows for choices and values, engraved text, screws. Keep them in step when one changes.
// PercForge additions: its own colours (below) and plain +/- buttons on the note and choke steppers.
#include <juce_gui_basics/juce_gui_basics.h>

namespace Colours
{
    const juce::Colour bg       { 0xff07090c };
    const juce::Colour text     { 0xffe9e4d8 };
    const juce::Colour dimText  { 0xff9a968c };
    const juce::Colour lcd      { 0xff0a0c0b };
    const juce::Colour panel    { 0xff17191d };
    const juce::Colour outline  { 0xff2c303a };
    // section colours taken from the eyes painting behind PercForge: eye yellow, flesh red, violet, mint, pink
    const juce::Colour body     { 0xfff5cf3a };   // eye yellow
    const juce::Colour tone     { 0xffff5fb4 };   // pink veins
    const juce::Colour noise    { 0xff8fe3b8 };   // mint background
    const juce::Colour motion   { 0xffa784ff };   // violet arms
    const juce::Colour character{ 0xffff6a4a };   // red tendrils
    const juce::Colour output   { 0xfff3e3b0 };   // the eyes' pale highlight
    const juce::Colour accent   { 0xffff8a3d };   // orange: titles, selection
    const juce::Colour accent2  { 0xff4fd1c5 };   // teal: your samples, hits
    const juce::Colour blood    { 0xffd6455d };   // learn
}

class HardwareLook : public juce::LookAndFeel_V4
{
public:
    HardwareLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;

    // the +/- of the MIDI note and choke steppers: plain push buttons, no LED
    juce::Button* createSliderButton (juce::Slider&, bool isIncrement) override
    {
        auto* b = new juce::TextButton (isIncrement ? "+" : "-");
        b->getProperties().set ("noLed", true);
        return b;
    }
};

namespace hw
{
    inline const char* kBipolar = "bipolar";

    // a screw head, slot at a fixed angle per screw so they don't all line up
    inline void drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - r, c.y - r + 1.0f, r * 2.0f, r * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe4e7ea), c.x - r * 0.6f, c.y - r * 0.7f,
                                                 juce::Colour (0xff5a5f66), c.x + r * 0.7f, c.y + r * 0.8f, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colour (0xff2a2d31));
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.8f);
        const auto d = juce::Point<float> (std::cos (angle), std::sin (angle)) * (r * 0.75f);
        g.setColour (juce::Colour (0xff25282c));
        g.drawLine ({ c - d, c + d }, 1.6f);
    }

    // text that looks printed on the panel: a dark shadow under light ink
    inline void engraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour ink)
    {
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawText (t, r.translated (0.0f, 1.2f), j, false);
        g.setColour (ink);
        g.drawText (t, r, j, false);
    }
}


inline HardwareLook::HardwareLook()
{
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, Colours::accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::TextEditor::backgroundColourId, Colours::lcd);
    setColour (juce::TextEditor::textColourId, Colours::text);
    setColour (juce::TextButton::textColourOffId, Colours::dimText);
    setColour (juce::TextButton::textColourOnId, Colours::text);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff15171b));
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2c3038));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff15171b));
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff3a3e46));
}

inline void HardwareLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float R = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float on = s.getAlpha() > 0.6f ? 1.0f : 0.35f;

    // printed scale: ticks around the knob, the ones up to the value lit like LEDs
    const float from = s.getProperties().contains (hw::kBipolar)
                         ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    for (int i = 0; i <= 20; ++i)
    {
        const float a = start + (end - start) * (float) i / 20.0f;
        const bool lit = a >= juce::jmin (from, angle) - 0.01f && a <= juce::jmax (from, angle) + 0.01f;
        const bool major = i % 5 == 0;
        const auto p1 = c.getPointOnCircumference (R - (major ? 4.5f : 3.0f), a), p2 = c.getPointOnCircumference (R, a);
        g.setColour (lit ? colour.withAlpha (on) : juce::Colours::white.withAlpha (major ? 0.45f : 0.22f));
        g.drawLine ({ p1, p2 }, lit ? 2.0f : 1.2f);
    }

    const float rk = R - 7.0f;   // knob skirt
    // soft shadow under the knob
    for (int i = 4; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.fillEllipse (c.x - rk - (float) i, c.y - rk + 2.0f, (rk + (float) i) * 2.0f, (rk + (float) i) * 2.0f);
    }
    // knurled skirt
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3d42), c.x, c.y - rk, juce::Colour (0xff0b0c0e), c.x, c.y + rk, false));
    g.fillEllipse (c.x - rk, c.y - rk, rk * 2.0f, rk * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i / 48.0f * juce::MathConstants<float>::twoPi + angle;
        g.drawLine ({ c.getPointOnCircumference (rk * 0.84f, a), c.getPointOnCircumference (rk - 0.5f, a) }, 1.0f);
    }
    // metal cap: brushed aluminium with a highlight
    const float rc = rk * 0.76f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeef0f2), c.x - rc * 0.7f, c.y - rc * 0.8f,
                                             juce::Colour (0xff5d626a), c.x + rc * 0.8f, c.y + rc * 0.9f, false));
    g.fillEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);
    for (float f = 0.2f; f < 1.0f; f += 0.16f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawEllipse (c.x - rc * f, c.y - rc * f, rc * f * 2.0f, rc * f * 2.0f, 0.7f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f, 0.8f);
    // pointer: engraved line on the cap + a coloured dot on the skirt
    g.setColour (juce::Colour (0xff15171a));
    g.drawLine ({ c.getPointOnCircumference (rc * 0.15f, angle), c.getPointOnCircumference (rc * 0.95f, angle) }, 2.2f);
    const auto dot = c.getPointOnCircumference (rk * 0.92f, angle);
    g.setColour (colour.withAlpha (on));
    g.fillEllipse (dot.x - 2.0f, dot.y - 2.0f, 4.0f, 4.0f);
}

inline void HardwareLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
    if (down) r = r.translated (0.0f, 1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (over ? 0xff4a4f57 : 0xff3c4047), 0.0f, r.getY(),
                                             juce::Colour (0xff17191c), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3.0f, r.getRight() - 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    if (b.getProperties().contains ("noLed"))   // plain push buttons (arrows, reset)
        return;
    // the LED
    const auto led = b.findColour (juce::TextButton::buttonOnColourId);
    const juce::Point<float> c (r.getX() + 9.0f, r.getCentreY());
    if (b.getToggleState())
    {
        g.setGradientFill (juce::ColourGradient (led.withAlpha (0.7f), c.x, c.y, led.withAlpha (0.0f), c.x + 11.0f, c.y, true));
        g.fillEllipse (c.x - 11.0f, c.y - 11.0f, 22.0f, 22.0f);
        g.setGradientFill (juce::ColourGradient (led.brighter (0.6f), c.x - 1.0f, c.y - 1.5f, led, c.x + 3.0f, c.y + 3.0f, true));
    }
    else
        g.setColour (led.withMultipliedBrightness (0.3f).withMultipliedSaturation (0.6f));
    g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f, 0.8f);
}

inline void HardwareLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
    auto r = b.getProperties().contains ("noLed") ? b.getLocalBounds().toFloat()
                                                   : b.getLocalBounds().toFloat().withTrimmedLeft (16.0f).withTrimmedRight (4.0f);
    if (down) r = r.translated (0.0f, 1.0f);
    hw::engraved (g, b.getButtonText(), r, juce::Justification::centred, b.getToggleState() ? Colours::text : Colours::dimText);
}

inline void HardwareLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    // an LCD window set into the panel
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (Colours::lcd);
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.7f), 0.0f, r.getY(),
                                             juce::Colours::transparentBlack, 0.0f, r.getY() + 6.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 11.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (box.findColour (juce::ComboBox::textColourId).withAlpha (0.8f));
    g.fillPath (arrow);
}

inline void HardwareLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 20, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

inline void HardwareLook::drawLabel (juce::Graphics& g, juce::Label& l)
{
    if (l.isBeingEdited())
        return;
    auto* parent = l.getParentComponent();
    const auto r = l.getLocalBounds().toFloat();
    if (auto* box = dynamic_cast<juce::ComboBox*> (parent))   // LCD text with a slight glow
    {
        const auto ink = box->findColour (juce::ComboBox::textColourId);
        g.setFont (getComboBoxFont (*box));
        g.setColour (ink.withAlpha (0.25f));
        g.drawText (l.getText(), r.translated (0.0f, 0.5f).expanded (0.5f), juce::Justification::centredLeft, true);
        g.setColour (ink);
        g.drawText (l.getText(), r, juce::Justification::centredLeft, true);
        return;
    }
    if (auto* s = dynamic_cast<juce::Slider*> (parent))      // the knob's value, in a small LCD window
    {
        const auto ink = s->findColour (juce::Slider::rotarySliderFillColourId);
        const auto win = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 56.0f), r.getHeight()).reduced (0.0f, 0.5f);
        g.setColour (Colours::lcd.withAlpha (0.92f));
        g.fillRoundedRectangle (win, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.drawRoundedRectangle (win, 2.5f, 0.8f);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.setColour (ink.interpolatedWith (juce::Colours::white, 0.35f));
        g.drawText (l.getText(), win, juce::Justification::centred, false);
        return;
    }
    g.setFont (l.getFont());
    hw::engraved (g, l.getText(), r, l.getJustificationType(), l.findColour (juce::Label::textColourId));
}

inline juce::Font HardwareLook::getComboBoxFont (juce::ComboBox&) { return juce::Font (juce::FontOptions (12.0f, juce::Font::bold)); }
inline juce::Font HardwareLook::getPopupMenuFont()                 { return juce::Font (juce::FontOptions (13.0f)); }

