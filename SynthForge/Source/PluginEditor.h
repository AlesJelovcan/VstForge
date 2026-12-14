#pragma once

#include "PluginProcessor.h"

// Left: the sound library (packs > instruments > sounds), like GarageBand's instrument browser.
// Right: the sound's name, its six instrument knobs, the shared knobs, and a keyboard to play it.
class SoundLibrary : public juce::Component
{
public:
    explicit SoundLibrary (SynthForgeProcessor&);
    void refresh();   // highlight the current sound
    void paint (juce::Graphics&) override;
    void resized() override;
    int preferredHeight() const { return height; }

private:
    struct Header { juce::String text; bool pack; int y; };
    SynthForgeProcessor& proc;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::Array<int> buttonSound;
    juce::Array<Header> headers;
    int height = 0;
};

class SynthForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SynthForgeEditor (SynthForgeProcessor&);
    ~SynthForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void step (int delta);

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    SynthForgeProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    SoundLibrary library;
    juce::Viewport libraryView;
    juce::Label soundName, instrumentName;
    juce::TextButton prevButton { "<" }, nextButton { ">" };
    std::array<Knob, synth::kNumKnobs> modelKnobs;
    std::array<Knob, 4> sharedKnobs;   // attack, release, space, volume
    juce::MidiKeyboardComponent keyboard;

    int shownModel = -1, shownSound = -1;
    bool shownEdited = false;
    juce::Rectangle<int> headerRect, modelRect, sharedRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthForgeEditor)
};
