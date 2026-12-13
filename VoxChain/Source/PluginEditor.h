#pragma once

#include "PluginProcessor.h"

// Knobs with a coloured value ring (one colour per section) and pill-shaped on/off buttons.
class VoxLook : public juce::LookAndFeel_V4
{
public:
    VoxLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
};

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
        juce::TextButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };
    struct Choice
    {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    // A panel of the strip: title, its on button / choices on the title line, a row of knobs, meters on the right
    struct Section
    {
        juce::String title;
        juce::Colour colour;
        std::vector<Knob*> knobs;
        std::vector<juce::Component*> top;
        std::vector<int> meters;   // indexes into meterValues
        Toggle* power = nullptr;
        juce::Rectangle<int> area;
    };

    Knob* knob (const juce::String& paramId, const juce::String& text, const juce::String& tip);
    Toggle* toggle (const juce::String& paramId, const juce::String& text, const juce::String& tip);
    Choice* choice (const juce::String& paramId, const juce::String& tip);
    Section& section (const juce::String& title, juce::Colour colour);
    int sectionWidth (const Section&) const;
    void drawMeter (juce::Graphics&, juce::Rectangle<int>, int meter, juce::Colour);

    VoxChainProcessor& proc;
    VoxLook look;
    juce::TooltipWindow tooltips { this, 600 };

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Choice>> choices;
    std::vector<Section> sections;   // row 1, then row 2
    size_t firstOfRow2 = 0;

    // meters: in, out (dBFS), leveler, compressor, de-esser (dB of gain reduction)
    enum { mIn, mOut, mLevel, mComp, mDeess, kNumMeters };
    float meterValues[kNumMeters] {};

    Knob *delayTime = nullptr, *dblWidth = nullptr;
    Toggle *delaySync = nullptr, *deessListen = nullptr;
    Choice *delayDiv = nullptr, *satStyle = nullptr;
    juce::ComboBox presetBox;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChainEditor)
};
