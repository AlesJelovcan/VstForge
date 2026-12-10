#pragma once

#include "PluginProcessor.h"

class VoxChainEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VoxChainEditor (VoxChainProcessor&);
    ~VoxChainEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    Knob& makeKnob (const juce::String& paramId, const juce::String& text);
    Toggle& makeToggle (const juce::String& paramId, const juce::String& text);

    VoxChainProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;

    Knob *hpf, *thresh, *ratio, *attack, *release, *makeup;
    Knob *dTime, *dFeedback, *dTone, *dMix;
    Knob *rSize, *rDamp, *rWidth, *rMix;
    Knob *output;
    Toggle *compOn, *delayOn, *delaySync, *reverbOn;

    juce::ComboBox delayDiv;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayDivAttachment;

    juce::ComboBox presetBox;

    juce::Rectangle<int> compArea, delayArea, reverbArea, outArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChainEditor)
};
