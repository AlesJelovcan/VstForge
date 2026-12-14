#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg       { 0xff121419 };
    const juce::Colour panel    { 0xff1c1f26 };
    const juce::Colour outline  { 0xff2d313b };
    const juce::Colour accent   { 0xffe9b949 };   // warm gold
    const juce::Colour accent2  { 0xff5fc9b4 };   // teal
    const juce::Colour text     { 0xffe8e9ec };
    const juce::Colour dimText  { 0xff8b919b };
}

static juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

static void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (Colours::accent);
        g.setFont (font (11.0f, true));
        g.drawText (title, r.getX() + 12, r.getY() + 6, r.getWidth() - 24, 14, juce::Justification::centredLeft);
    }
}

// =====================================================================================  SoundLibrary

SoundLibrary::SoundLibrary (SynthForgeProcessor& p) : proc (p)
{
    const auto& all = synth::allSounds();
    int y = 6, lastPack = -1, lastModel = -1;
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& ref = all[(size_t) i];
        if (ref.pack != lastPack)
        {
            headers.add ({ juce::String (synth::packs()[(size_t) ref.pack].name).toUpperCase(), true, y });
            y += 26;
            lastPack = ref.pack;
            lastModel = -1;
        }
        if (ref.sound->model != lastModel)
        {
            headers.add ({ synth::kModels[ref.sound->model].name, false, y });
            y += 20;
            lastModel = ref.sound->model;
        }
        auto* b = buttons.add (new juce::TextButton (ref.sound->name));
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonColourId, Colours::bg);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        b->setColour (juce::TextButton::textColourOffId, Colours::text);
        b->setColour (juce::TextButton::textColourOnId, Colours::bg);
        b->setComponentID (juce::String (y));
        b->onClick = [this, i] { proc.setCurrentProgram (i); refresh(); };
        addAndMakeVisible (b);
        buttonSound.add (i);
        y += 26;
    }
    height = y + 6;
}

void SoundLibrary::refresh()
{
    const int current = proc.getCurrentProgram();
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (buttonSound[i] == current, juce::dontSendNotification);
}

void SoundLibrary::paint (juce::Graphics& g)
{
    for (const auto& h : headers)
    {
        g.setColour (h.pack ? Colours::accent : Colours::dimText);
        g.setFont (font (h.pack ? 12.0f : 11.0f, true));
        g.drawText (h.text, 10, h.y, getWidth() - 20, h.pack ? 22 : 18, juce::Justification::centredLeft);
    }
}

void SoundLibrary::resized()
{
    for (auto* b : buttons)
        b->setBounds (10, b->getComponentID().getIntValue(), getWidth() - 20, 23);
}

// =====================================================================================  Editor

SynthForgeEditor::SynthForgeEditor (SynthForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p), library (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, Colours::outline);
    lnf.setColour (juce::Slider::thumbColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::TextButton::buttonColourId, Colours::panel);
    lnf.setColour (juce::TextButton::textColourOffId, Colours::text);
    lnf.setColour (juce::ScrollBar::thumbColourId, Colours::outline);
    setLookAndFeel (&lnf);

    libraryView.setViewedComponent (&library, false);
    libraryView.setScrollBarsShown (true, false);
    addAndMakeVisible (libraryView);

    soundName.setFont (font (26.0f, true));
    soundName.setColour (juce::Label::textColourId, Colours::text);
    instrumentName.setFont (font (13.0f));
    instrumentName.setColour (juce::Label::textColourId, Colours::dimText);
    addAndMakeVisible (soundName);
    addAndMakeVisible (instrumentName);

    prevButton.onClick = [this] { step (-1); };
    nextButton.onClick = [this] { step (1); };
    addAndMakeVisible (prevButton);
    addAndMakeVisible (nextButton);

    auto setupKnob = [this] (Knob& k, const juce::String& id, const juce::String& name)
    {
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        k.label.setText (name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (font (13.0f, true));
        k.label.setColour (juce::Label::textColourId, Colours::text);
        k.attachment = std::make_unique<SliderAttachment> (proc.apvts, id, k.slider);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
    };
    for (int i = 0; i < synth::kNumKnobs; ++i)
        setupKnob (modelKnobs[(size_t) i], SynthForgeProcessor::knobId (i), {});
    const char* shared[4][2] { { "attack", "Attack" }, { "release", "Release" }, { "space", "Space" }, { "volume", "Volume" } };
    for (int i = 0; i < 4; ++i)
        setupKnob (sharedKnobs[(size_t) i], shared[i][0], shared[i][1]);
    for (auto& k : sharedKnobs)
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent2);

    keyboard.setKeyWidth (22.0f);
    keyboard.setOctaveForMiddleC (4);   // middle C = C4, as most keyboards and DAWs label it
    keyboard.setAvailableRange (21, 108);
    keyboard.setLowestVisibleKey (36);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Colours::accent);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::accent.withAlpha (0.3f));
    addAndMakeVisible (keyboard);

    setResizable (true, true);
    setResizeLimits (820, 520, 1600, 1000);
    setSize (920, 580);
    timerCallback();
    startTimerHz (15);
}

SynthForgeEditor::~SynthForgeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SynthForgeEditor::step (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
}

void SynthForgeEditor::timerCallback()
{
    const int model = proc.getModel();
    if (model != shownModel)
    {
        shownModel = model;
        for (int i = 0; i < synth::kNumKnobs; ++i)
            modelKnobs[(size_t) i].label.setText (synth::kModels[model].knobs[i], juce::dontSendNotification);
        const juce::String wheel = model == synth::kOrgan ? "   |   mod wheel: fast rotor"
                                 : model == synth::kPiano ? "" : "   |   mod wheel: vibrato";
        instrumentName.setText (juce::String (synth::kModels[model].name) + wheel, juce::dontSendNotification);
        repaint();
    }
    const int sound = proc.getCurrentProgram();
    const bool editedNow = proc.isEdited();
    if (sound != shownSound || editedNow != shownEdited)
    {
        shownSound = sound;
        shownEdited = editedNow;
        soundName.setText (proc.getSoundName() + (editedNow ? " *" : ""), juce::dontSendNotification);
        library.refresh();
    }
}

void SynthForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    drawPanel (g, libraryView.getBounds().expanded (0, 4), {});
    drawPanel (g, modelRect, "INSTRUMENT");
    drawPanel (g, sharedRect, "SOUND");
    g.setColour (Colours::dimText);
    g.setFont (font (11.0f));
    g.drawText ("SynthForge", headerRect.removeFromRight (120), juce::Justification::centredRight);
}

void SynthForgeEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    keyboard.setBounds (r.removeFromBottom (90));
    r.removeFromBottom (10);

    auto left = r.removeFromLeft (230);
    libraryView.setBounds (left.reduced (0, 4));
    library.setSize (libraryView.getMaximumVisibleWidth(), library.preferredHeight());
    r.removeFromLeft (10);

    headerRect = r.removeFromTop (60);
    auto h = headerRect;
    prevButton.setBounds (h.removeFromLeft (34).withSizeKeepingCentre (34, 34));
    h.removeFromLeft (6);
    nextButton.setBounds (h.removeFromLeft (34).withSizeKeepingCentre (34, 34));
    h.removeFromLeft (12);
    soundName.setBounds (h.removeFromTop (34));
    instrumentName.setBounds (h);
    r.removeFromTop (8);

    modelRect = r.removeFromTop (r.getHeight() / 2);
    r.removeFromTop (10);
    sharedRect = r;

    auto layoutKnobs = [] (auto& knobs, juce::Rectangle<int> area, int perRow)
    {
        area = area.reduced (10).withTrimmedTop (16);
        const int rows = ((int) knobs.size() + perRow - 1) / perRow;
        const int rowH = area.getHeight() / rows;
        for (int row = 0; row < rows; ++row)
        {
            auto line = area.removeFromTop (rowH);
            const int w = line.getWidth() / perRow;
            for (int c = 0; c < perRow; ++c)
            {
                const int i = row * perRow + c;
                if (i >= (int) knobs.size()) break;
                auto cell = line.removeFromLeft (w).reduced (4);
                knobs[(size_t) i].label.setBounds (cell.removeFromTop (18));
                knobs[(size_t) i].slider.setBounds (cell);
            }
        }
    };
    layoutKnobs (modelKnobs, modelRect, modelRect.getWidth() >= 560 ? 6 : 3);
    layoutKnobs (sharedKnobs, sharedRect, 4);
}
