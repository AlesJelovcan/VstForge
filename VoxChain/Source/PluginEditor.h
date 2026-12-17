#pragma once

#include "PluginProcessor.h"
#include "UiZoom.h"

// Hardware look: metal knobs with knurled skirts, LED push buttons, LCD windows for choices and values.
class VoxLook : public juce::LookAndFeel_V4
{
public:
    VoxLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

class VoxChainEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    void setScaleFactor (float s) override { zoom.hostScale (s); }   // the host's display scaling, times our window size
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
        int width = 92;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    // One hardware module: badge + on button + choices on the title line, optional column of labelled
    // choices on the left, a row of knobs, meters on the right.
    struct Section
    {
        juce::String title;
        juce::Colour colour;
        std::vector<Knob*> knobs;
        std::vector<Choice*> top;
        std::vector<std::pair<juce::String, Choice*>> side;
        std::vector<juce::Component*> topButtons;
        std::vector<int> meters;   // LED ladders (indexes into meterValues)
        bool vu = false;           // needle VU meters for In / Out
        bool noteDisplay = false;  // Tune: the note it is tuning to, and how far off the voice was
        Toggle* power = nullptr;
        juce::Rectangle<int> area;
    };

    Knob* knob (const juce::String& paramId, const juce::String& text, const juce::String& tip);
    Toggle* toggle (const juce::String& paramId, const juce::String& text, const juce::String& tip);
    Choice* choice (const juce::String& paramId, int width, const juce::String& tip);
    Section& section (const juce::String& title, juce::Colour colour);
    int sectionWidth (const Section&) const;
    void layoutSection (Section&);
    void renderBackdrop();
    void drawLadder (juce::Graphics&, juce::Rectangle<int>, int meter, juce::Colour);
    void drawVu (juce::Graphics&, juce::Rectangle<float>, float db, const juce::String& name);
    void drawNoteDisplay (juce::Graphics&, juce::Rectangle<float>, juce::Colour);
    juce::Rectangle<int> noteArea (const Section&) const;
    juce::Rectangle<int> meterArea (const Section&) const;
    juce::Rectangle<int> vuArea (const Section&) const;

    VoxChainProcessor& proc;
    VoxLook look;
    juce::TooltipWindow tooltips { this, 600 };
    juce::Image painting;   // the artwork behind the rack (built in from VoxChain/art/ when present)
    juce::Image backdrop;   // painting + plates + screws + badges, rendered once per size

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Choice>> choices;
    std::vector<Section> sections;
    std::vector<size_t> rowStarts;

    enum { mIn, mOut, mLevel, mComp, mDeess, kNumMeters };
    float meterValues[kNumMeters] {};
    float needle[2] { -60.0f, -60.0f };   // VU needles, with their own slower ballistics
    float tuneSung = -1.0f, tuneTarget = -1.0f;

    Knob *delayTime = nullptr, *dblWidth = nullptr, *harmV2Level = nullptr, *harmWidth = nullptr;
    Toggle *delaySync = nullptr, *deessListen = nullptr;
    Choice *delayDiv = nullptr, *satStyle = nullptr, *harmKey = nullptr, *harmScale = nullptr, *harmV2 = nullptr;
    Toggle *harmOn = nullptr;
    juce::ComboBox presetBox;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChainEditor)
    // the loaded VST3 plugin (PluginSlot.h): its name, lit while on; click for the menu
    juce::TextButton plugButton;
    void updatePlugButton();
    forge::UiZoom zoom { *this, "VoxChain" };   // last: it scales the editor once everything exists
};
