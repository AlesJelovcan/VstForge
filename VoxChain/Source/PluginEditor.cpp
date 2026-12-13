#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg       { 0xff121418 };
    const juce::Colour panel    { 0xff1d2027 };
    const juce::Colour outline  { 0xff2f343e };
    const juce::Colour text     { 0xffe8eaee };
    const juce::Colour dimText  { 0xff8d94a0 };

    // one colour per section, so the eye finds them quickly
    const juce::Colour clean    { 0xff9aa5b1 };
    const juce::Colour comp     { 0xffff9f43 };
    const juce::Colour warmth   { 0xffff6b5b };
    const juce::Colour eq       { 0xff4fd1c5 };
    const juce::Colour deess    { 0xffb48cff };
    const juce::Colour dbl      { 0xffff7ac6 };
    const juce::Colour delay    { 0xff5aa9ff };
    const juce::Colour reverb   { 0xff7bd88f };
    const juce::Colour out      { 0xffd8dde4 };
}

namespace
{
    constexpr int kCellW = 62;     // one knob
    constexpr int kMeterW = 20;
    constexpr int kTitleH = 30;
    const char* kBipolar = "bipolar";
}

// ---------------------------------------------------------------- look

VoxLook::VoxLook()
{
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, Colours::eq.withAlpha (0.4f));
    setColour (juce::Slider::rotarySliderOutlineColourId, Colours::outline);
    setColour (juce::Label::textColourId, Colours::dimText);
    setColour (juce::TextButton::buttonColourId, Colours::panel.brighter (0.08f));
    setColour (juce::TextButton::textColourOffId, Colours::dimText);
    setColour (juce::TextButton::textColourOnId, Colours::bg);
    setColour (juce::ComboBox::backgroundColourId, Colours::bg);
    setColour (juce::ComboBox::outlineColourId, Colours::outline);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::arrowColourId, Colours::dimText);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::outline);
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panel.brighter (0.1f));
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TooltipWindow::outlineColourId, Colours::outline);
}

void VoxLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);

    juce::Path track;
    track.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0.0f, start, end, true);
    g.setColour (Colours::outline);
    g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // gains (EQ) light up from their centre, everything else from the left
    const float from = s.getProperties().contains (kBipolar)
                         ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (colour.withAlpha (s.isEnabled() ? 1.0f : 0.4f));
    g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float br = r - 7.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff353b46), c.x, c.y - br, juce::Colour (0xff181b20), c.x, c.y + br, false));
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (juce::Colour (0xff3c4350));
    g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.0f);

    const auto tip = c.getPointOnCircumference (br * 0.82f, angle), base = c.getPointOnCircumference (br * 0.3f, angle);
    g.setColour (Colours::text);
    g.drawLine ({ base, tip }, 2.4f);
}

void VoxLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : b.findColour (juce::TextButton::buttonColourId);
    if (over || down) fill = fill.brighter (0.12f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    if (! on)
    {
        g.setColour (Colours::outline.brighter (0.2f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    }
}

juce::Font VoxLook::getTextButtonFont (juce::TextButton&, int) { return juce::Font (juce::FontOptions (11.0f, juce::Font::bold)); }
juce::Font VoxLook::getComboBoxFont (juce::ComboBox&)          { return juce::Font (juce::FontOptions (12.0f)); }

// ---------------------------------------------------------------- editor

VoxChainEditor::VoxChainEditor (VoxChainProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);

    // Row 1
    {
        auto& s = section ("CLEAN", Colours::clean);
        s.knobs = { knob ("hpf", "Low Cut", "Removes rumble, handling noise and breath pops below this frequency. 80-120 Hz suits most voices.") };
    }
    {
        auto& s = section ("COMPRESS", Colours::comp);
        s.power = toggle ("compOn", "ON", "Compressor on/off (the Leveler too)");
        s.top = { &choice ("compStyle", "Clean: neutral and precise. Smooth: gentle, slow to let go, very natural on vocals. "
                                         "Punchy: grabs fast and lets go fast, for an upfront, aggressive voice.")->box };
        s.knobs = { knob ("compThresh", "Threshold", "Above this level the voice gets turned down. Lower = more compression."),
                    knob ("compRatio", "Ratio", "How hard: 2:1 gentle, 4:1 typical vocal, 8:1 and up = very even, flat."),
                    knob ("compAttack", "Attack", "How fast it reacts. Fast tames peaks; slower lets the start of each word through (punchier)."),
                    knob ("compRelease", "Release", "How fast it lets go. Around 100 ms suits most vocals."),
                    knob ("compMakeup", "Makeup", "Brings the level back up after compression."),
                    knob ("compLevel", "Leveler", "A slow, smooth stage before the compressor: evens out quiet and loud phrases. "
                                                  "The level is kept, so just turn it up until it sounds even."),
                    knob ("compMix", "Mix", "Below 100% blends the uncompressed voice back in (parallel compression): "
                                            "keeps it lively while the compressed part adds body.") };
        s.meters = { mLevel, mComp };
    }
    {
        auto& s = section ("WARMTH", Colours::warmth);
        satStyle = choice ("satStyle", "Tape: smooth, rounds off the top. Tube: thicker, richer (adds even harmonics).");
        s.top = { &satStyle->box };
        s.knobs = { knob ("satDrive", "Warmth", "Saturation, like recording through tape or a tube preamp. Quiet parts keep their "
                                                "level, loud parts get rounded and thicker. 0 = off.") };
    }
    {
        auto& s = section ("EQ", Colours::eq);
        s.power = toggle ("eqOn", "ON", "EQ on/off");
        s.knobs = { knob ("eqMud", "Mud", "Cut here if the voice sounds boxy or muddy, boost a little for warmth."),
                    knob ("eqMudFreq", "Mud Freq", "Where the mud is: usually 200-500 Hz."),
                    knob ("eqPresence", "Presence", "Brings the voice forward in the mix (clarity, words easier to understand)."),
                    knob ("eqPresFreq", "Pres Freq", "Where to add presence: 2-5 kHz is typical."),
                    knob ("eqAir", "Air", "Adds breathy sparkle on top (a shelf from 10 kHz). The de-esser after it keeps the S's in check.") };
        for (auto* k : s.knobs)
            if (k->slider.getMinimum() < 0.0)
                k->slider.getProperties().set (kBipolar, true);
    }
    firstOfRow2 = sections.size();

    // Row 2
    {
        auto& s = section ("DE-ESS", Colours::deess);
        s.power = toggle ("deessOn", "ON", "De-esser on/off");
        deessListen = toggle ("deessListen", "LISTEN", "Hear only the band the de-esser is watching, to find the harsh S's. Turn off when done!");
        s.top = { &deessListen->button };
        s.knobs = { knob ("deessThresh", "Threshold", "Lower until the S's are tamed but the voice doesn't lisp. Watch the meter: a few dB on each S is right."),
                    knob ("deessFreq", "Freq", "Where the harsh S's are: 5-8 kHz for most voices, higher for bright ones."),
                    knob ("deessRange", "Range", "The most it will ever turn the S's down.") };
        s.meters = { mDeess };
    }
    {
        auto& s = section ("DOUBLE", Colours::dbl);
        dblWidth = knob ("dblWidth", "Width", "How far left and right the doubles sit.");
        s.knobs = { knob ("dblAmount", "Double", "Adds two slightly different copies of the voice, like a singer who recorded the part three times. 0 = off."),
                    dblWidth };
    }
    {
        auto& s = section ("DELAY", Colours::delay);
        s.power = toggle ("delayOn", "ON", "Delay on/off");
        delaySync = toggle ("delaySync", "SYNC", "Lock the echoes to the song tempo");
        delayDiv = choice ("delayDiv", "Echo spacing in notes (when Sync is on)");
        s.top = { &delaySync->button, &delayDiv->box };
        delayTime = knob ("delayTime", "Time", "Echo time in milliseconds (when Sync is off). About 100 ms = slapback.");
        s.knobs = { delayTime,
                    knob ("delayFeedback", "Feedback", "How many repeats."),
                    knob ("delayTone", "Tone", "How dark each repeat gets. Darker echoes stay behind the voice."),
                    knob ("delayMix", "Mix", "Echo level.") };
    }
    {
        auto& s = section ("REVERB", Colours::reverb);
        s.power = toggle ("reverbOn", "ON", "Reverb on/off");
        s.top = { &choice ("reverbType", "Plate: bright and smooth, the classic vocal reverb. Room: small and natural. "
                                         "Hall: big and long. Chamber: warm and dense.")->box };
        s.knobs = { knob ("reverbSize", "Size", "Size of the space; bigger also rings longer."),
                    knob ("reverbDamping", "Damping", "Higher = darker tail, sits further back."),
                    knob ("reverbWidth", "Width", "Stereo spread of the reverb."),
                    knob ("reverbMix", "Mix", "Reverb level."),
                    knob ("reverbPredelay", "Pre-delay", "A short gap before the reverb starts: keeps the words clear. 20-60 ms is typical.") };
    }
    {
        auto& s = section ("OUT", Colours::out);
        s.knobs = { knob ("output", "Output", "Final level") };
        s.meters = { mIn, mOut };
    }

    for (auto& s : sections)
    {
        for (auto* k : s.knobs)
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, s.colour);
        if (s.power != nullptr)
            s.power->button.setColour (juce::TextButton::buttonOnColourId, s.colour);
        for (auto* c : s.top)
            c->setColour (juce::TextButton::buttonOnColourId, s.colour);
    }
    deessListen->button.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffd166));

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    presetBox.setTooltip ("Starting points. Every knob can be changed afterwards.");
    addAndMakeVisible (presetBox);

    setSize (1180, 440);
    startTimerHz (30);
}

VoxChainEditor::~VoxChainEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

VoxChainEditor::Knob* VoxChainEditor::knob (const juce::String& paramId, const juce::String& text, const juce::String& tip)
{
    auto k = std::make_unique<Knob>();
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, kCellW, 15);
    k->slider.setTooltip (tip);
    k->slider.setPopupDisplayEnabled (false, false, nullptr);
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::Font (juce::FontOptions (11.5f)));
    k->label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    if (auto* param = proc.apvts.getParameter (paramId))   // double-click returns to the default
        k->slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

VoxChainEditor::Toggle* VoxChainEditor::toggle (const juce::String& paramId, const juce::String& text, const juce::String& tip)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    t->button.setClickingTogglesState (true);
    t->button.setTooltip (tip);
    addAndMakeVisible (t->button);
    t->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, paramId, t->button);
    toggles.push_back (std::move (t));
    return toggles.back().get();
}

VoxChainEditor::Choice* VoxChainEditor::choice (const juce::String& paramId, const juce::String& tip)
{
    auto c = std::make_unique<Choice>();
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (paramId)))
        c->box.addItemList (param->choices, 1);
    c->box.setTooltip (tip);
    addAndMakeVisible (c->box);
    c->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, c->box);
    choices.push_back (std::move (c));
    return choices.back().get();
}

VoxChainEditor::Section& VoxChainEditor::section (const juce::String& title, juce::Colour colour)
{
    sections.push_back ({});
    sections.back().title = title;
    sections.back().colour = colour;
    return sections.back();
}

int VoxChainEditor::sectionWidth (const Section& s) const
{
    int top = 14 + (int) s.title.length() * 9 + 10;   // title text
    if (s.power != nullptr) top += 40;
    for (auto* c : s.top) top += (dynamic_cast<juce::ComboBox*> (c) != nullptr ? 92 : 60) + 4;
    const int body = (int) s.knobs.size() * kCellW + (s.meters.empty() ? 0 : 8 + (int) s.meters.size() * (kMeterW + 6));
    return juce::jmax (top, body + 16);
}

void VoxChainEditor::timerCallback()
{
    auto& m = proc.meters();
    const float now[kNumMeters] {
        vox::gainToDb (vox::Meters::take (m.in)), vox::gainToDb (vox::Meters::take (m.out)),
        vox::Meters::take (m.levelGr), vox::Meters::take (m.compGr), vox::Meters::take (m.deessGr) };
    for (int i = 0; i < kNumMeters; ++i)
    {
        const float fall = i <= mOut ? 1.2f : 0.8f;   // dB per frame: jump up at once, fall back gently
        meterValues[i] = juce::jmax (now[i], meterValues[i] - fall);
    }

    // dim what is off or has no effect right now
    for (auto& s : sections)
    {
        const bool on = s.power == nullptr || s.power->button.getToggleState();
        for (auto* k : s.knobs) k->slider.setAlpha (on ? 1.0f : 0.4f);
        for (auto* c : s.top) c->setAlpha (on ? 1.0f : 0.4f);
    }
    const bool synced = delaySync->button.getToggleState();
    if (synced) delayTime->slider.setAlpha (0.4f); else delayDiv->box.setAlpha (0.4f);
    if (proc.apvts.getRawParameterValue ("satDrive")->load() < 0.001f) satStyle->box.setAlpha (0.4f);
    if (proc.apvts.getRawParameterValue ("dblAmount")->load() < 0.001f) dblWidth->slider.setAlpha (0.4f);

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    for (auto& s : sections)
        if (! s.meters.empty())
            repaint (s.area);
}

void VoxChainEditor::drawMeter (juce::Graphics& g, juce::Rectangle<int> r, int meter, juce::Colour colour)
{
    static const char* names[kNumMeters] { "IN", "OUT", "LVL", "COMP", "S" };
    auto label = r.removeFromBottom (14);
    g.setColour (Colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
    g.drawText (names[meter], label.expanded (6, 0), juce::Justification::centred);

    const auto bar = r.toFloat();
    g.setColour (Colours::bg);
    g.fillRoundedRectangle (bar, 3.0f);
    const float v = meterValues[meter];
    if (meter <= mOut)   // level, -60..0 dBFS, grows upwards
    {
        const float frac = juce::jlimit (0.0f, 1.0f, (v + 60.0f) / 60.0f);
        const auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * frac);
        g.setColour (v > -1.0f ? juce::Colour (0xffff5b5b) : v > -9.0f ? juce::Colour (0xffffd166) : juce::Colour (0xff7bd88f));
        g.fillRoundedRectangle (fill, 3.0f);
        for (float db : { -6.0f, -18.0f, -36.0f })   // scale ticks
        {
            const float y = bar.getBottom() - bar.getHeight() * (db + 60.0f) / 60.0f;
            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) y, bar.getX(), bar.getRight());
        }
    }
    else                 // gain reduction, 0..20 dB, grows downwards from the top
    {
        const float frac = juce::jlimit (0.0f, 1.0f, v / 20.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * frac), 3.0f);
        for (float db : { 3.0f, 6.0f, 10.0f })
        {
            const float y = bar.getY() + bar.getHeight() * db / 20.0f;
            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) y, bar.getX(), bar.getRight());
        }
    }
}

void VoxChainEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);

    g.setColour (Colours::text);
    g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
    g.drawText ("VOXCHAIN", 18, 12, 160, 30, juce::Justification::centredLeft);
    g.setColour (Colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (12.5f)));
    g.drawText (juce::CharPointer_UTF8 ("vocal channel strip   \xc2\xb7   Low Cut \xe2\x86\x92 Compress \xe2\x86\x92 Warmth \xe2\x86\x92 EQ "
                                        "\xe2\x86\x92 De-ess \xe2\x86\x92 Double \xe2\x86\x92 Delay \xe2\x86\x92 Reverb"),
                170, 16, 700, 24, juce::Justification::centredLeft);

    for (auto& s : sections)
    {
        const auto r = s.area.toFloat();
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (s.colour);
        g.fillRoundedRectangle (r.withHeight (3.0f).reduced (10.0f, 0.0f), 1.5f);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (s.title, s.area.getX() + 12, s.area.getY() + 6, 120, kTitleH - 8, juce::Justification::centredLeft);

        auto meters = s.area.reduced (8).withTrimmedTop (kTitleH + 4);
        meters = meters.removeFromRight ((int) s.meters.size() * (kMeterW + 6));
        for (int m : s.meters)
            drawMeter (g, meters.removeFromLeft (kMeterW + 6).withTrimmedRight (6).withTrimmedBottom (4), m, s.colour);
    }
}

void VoxChainEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto header = area.removeFromTop (40);
    presetBox.setBounds (header.removeFromRight (210).reduced (0, 6));
    area.removeFromTop (6);

    const int gap = 8;
    const int rowH = (area.getHeight() - gap) / 2;
    auto layoutRow = [&] (size_t from, size_t to, juce::Rectangle<int> row)
    {
        int natural = 0;
        for (size_t i = from; i < to; ++i) natural += sectionWidth (sections[i]);
        const int spare = juce::jmax (0, row.getWidth() - natural - gap * (int) (to - from - 1));
        for (size_t i = from; i < to; ++i)
        {
            auto& s = sections[i];
            // leftover width goes to the bigger panels: a one-knob panel shouldn't turn into an empty field
            const int w = i + 1 == to ? row.getWidth() : sectionWidth (s) + spare * sectionWidth (s) / juce::jmax (1, natural);
            s.area = row.removeFromLeft (w);
            row.removeFromLeft (gap);

            // title line: on button and choices on the right
            auto title = s.area.reduced (8, 0).withHeight (kTitleH).withTrimmedTop (6);
            for (auto it = s.top.rbegin(); it != s.top.rend(); ++it)
            {
                const int cw = dynamic_cast<juce::ComboBox*> (*it) != nullptr ? 92 : 60;
                (*it)->setBounds (title.removeFromRight (cw).reduced (0, 1));
                title.removeFromRight (4);
            }
            if (s.power != nullptr)
            {
                s.power->button.setBounds (title.removeFromRight (36).reduced (0, 1));
            }

            // knobs, centred in what the meters leave
            auto body = s.area.reduced (8).withTrimmedTop (kTitleH + 2);
            body.removeFromRight ((int) s.meters.size() * (kMeterW + 6) + (s.meters.empty() ? 0 : 4));
            const int kw = (int) s.knobs.size() * kCellW;
            body = body.withSizeKeepingCentre (juce::jmin (body.getWidth(), kw), body.getHeight());
            for (auto* k : s.knobs)
            {
                auto cell = body.removeFromLeft (kCellW);
                k->label.setBounds (cell.removeFromTop (16));
                k->slider.setBounds (cell.reduced (2, 0));
            }
        }
    };
    layoutRow (0, firstOfRow2, area.removeFromTop (rowH));
    area.removeFromTop (gap);
    layoutRow (firstOfRow2, sections.size(), area);
}
