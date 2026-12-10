#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg       { 0xff15171c };
    const juce::Colour panel    { 0xff1f232b };
    const juce::Colour outline  { 0xff2e333d };
    const juce::Colour accent   { 0xff4fd1c5 };
    const juce::Colour text     { 0xffe6e8eb };
    const juce::Colour dimText  { 0xff8a919c };
}

VoxChainEditor::VoxChainEditor (VoxChainProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, Colours::outline);
    lnf.setColour (juce::Slider::thumbColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Label::textColourId, Colours::dimText);
    lnf.setColour (juce::ToggleButton::textColourId, Colours::text);
    lnf.setColour (juce::ToggleButton::tickColourId, Colours::accent);
    lnf.setColour (juce::ComboBox::backgroundColourId, Colours::panel);
    lnf.setColour (juce::ComboBox::outlineColourId, Colours::outline);
    lnf.setColour (juce::ComboBox::textColourId, Colours::text);
    lnf.setColour (juce::ComboBox::arrowColourId, Colours::accent);
    lnf.setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.3f));
    setLookAndFeel (&lnf);

    hpf     = &makeKnob ("hpf", "Low Cut");
    thresh  = &makeKnob ("compThresh", "Threshold");
    ratio   = &makeKnob ("compRatio", "Ratio");
    attack  = &makeKnob ("compAttack", "Attack");
    release = &makeKnob ("compRelease", "Release");
    makeup  = &makeKnob ("compMakeup", "Makeup");

    dTime     = &makeKnob ("delayTime", "Time");
    dFeedback = &makeKnob ("delayFeedback", "Feedback");
    dTone     = &makeKnob ("delayTone", "Tone");
    dMix      = &makeKnob ("delayMix", "Mix");

    rSize  = &makeKnob ("reverbSize", "Size");
    rDamp  = &makeKnob ("reverbDamping", "Damping");
    rWidth = &makeKnob ("reverbWidth", "Width");
    rMix   = &makeKnob ("reverbMix", "Mix");

    output = &makeKnob ("output", "Output");

    compOn    = &makeToggle ("compOn", "On");
    delayOn   = &makeToggle ("delayOn", "On");
    delaySync = &makeToggle ("delaySync", "Sync");
    reverbOn  = &makeToggle ("reverbOn", "On");

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("delayDiv")))
        delayDiv.addItemList (choice->choices, 1);
    addAndMakeVisible (delayDiv);
    delayDivAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "delayDiv", delayDiv);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    setSize (880, 370);
    startTimerHz (10);
    timerCallback();
}

VoxChainEditor::~VoxChainEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

VoxChainEditor::Knob& VoxChainEditor::makeKnob (const juce::String& paramId, const juce::String& text)
{
    auto k = std::make_unique<Knob>();
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::Font (juce::FontOptions (12.0f)));
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    knobs.push_back (std::move (k));
    return *knobs.back();
}

VoxChainEditor::Toggle& VoxChainEditor::makeToggle (const juce::String& paramId, const juce::String& text)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    addAndMakeVisible (t->button);
    t->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, paramId, t->button);
    toggles.push_back (std::move (t));
    return *toggles.back();
}

void VoxChainEditor::timerCallback()
{
    const bool synced = delaySync->button.getToggleState();
    dTime->slider.setEnabled (! synced);
    delayDiv.setEnabled (synced);

    for (auto* k : { hpf, thresh, ratio, attack, release, makeup })
        k->slider.setAlpha (compOn->button.getToggleState() ? 1.0f : 0.4f);
    for (auto* k : { dTime, dFeedback, dTone, dMix })
        k->slider.setAlpha (delayOn->button.getToggleState() ? (k == dTime && synced ? 0.4f : 1.0f) : 0.4f);
    for (auto* k : { rSize, rDamp, rWidth, rMix })
        k->slider.setAlpha (reverbOn->button.getToggleState() ? 1.0f : 0.4f);

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void VoxChainEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);

    g.setColour (Colours::text);
    g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    g.drawText ("VOXCHAIN", 20, 12, 200, 28, juce::Justification::centredLeft);
    g.setColour (Colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("vocal channel strip", 140, 16, 200, 24, juce::Justification::centredLeft);

    auto drawPanel = [&g] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
        g.setColour (Colours::accent);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (title, r.getX() + 12, r.getY() + 8, 150, 20, juce::Justification::centredLeft);
    };

    drawPanel (compArea,   "CLEAN + COMPRESS");
    drawPanel (delayArea,  "DELAY");
    drawPanel (reverbArea, "REVERB");
    drawPanel (outArea,    "OUT");
}

void VoxChainEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto header = area.removeFromTop (40);
    presetBox.setBounds (header.removeFromRight (200).reduced (0, 6));
    area.removeFromTop (6);

    compArea   = area.removeFromLeft (270);  area.removeFromLeft (8);
    outArea    = area.removeFromRight (90);  area.removeFromRight (8);
    const int half = (area.getWidth() - 8) / 2;
    delayArea  = area.removeFromLeft (half); area.removeFromLeft (8);
    reverbArea = area;

    auto placeKnob = [] (Knob* k, juce::Rectangle<int> r)
    {
        k->label.setBounds (r.removeFromTop (16));
        k->slider.setBounds (r);
    };

    auto layoutGrid = [&] (juce::Rectangle<int> panel, std::initializer_list<Knob*> ks, int cols,
                           std::initializer_list<juce::Component*> topRow)
    {
        auto inner = panel.reduced (8);
        inner.removeFromTop (24);                 // title
        auto row = inner.removeFromTop (26);      // toggles row
        row.removeFromLeft (juce::jmax (0, row.getWidth() - (int) topRow.size() * 70 - 10));
        for (auto* c : topRow)
        {
            const int w = dynamic_cast<juce::ComboBox*> (c) != nullptr ? 90 : 60;
            c->setBounds (row.removeFromLeft (w).reduced (2, 1));
        }
        inner.removeFromTop (4);

        const int rows = ((int) ks.size() + cols - 1) / cols;
        const int cw = inner.getWidth() / cols;
        const int rh = inner.getHeight() / rows;
        int i = 0;
        for (auto* k : ks)
        {
            placeKnob (k, { inner.getX() + (i % cols) * cw, inner.getY() + (i / cols) * rh, cw, rh });
            ++i;
        }
    };

    layoutGrid (compArea,   { hpf, thresh, ratio, attack, release, makeup }, 3, { &compOn->button });
    layoutGrid (delayArea,  { dTime, dFeedback, dTone, dMix }, 2, { &delaySync->button, &delayDiv, &delayOn->button });
    layoutGrid (reverbArea, { rSize, rDamp, rWidth, rMix }, 2, { &reverbOn->button });

    auto o = outArea.reduced (8);
    o.removeFromTop (24 + 30);
    placeKnob (output, o.removeFromTop (o.getHeight() / 2));
}
