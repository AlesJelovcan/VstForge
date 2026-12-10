#pragma once

#include "PluginProcessor.h"

// One expression bucket (Ghost / Soft / Hard / Accent) for the selected pad.
// Drop audio files on it or press "+ Add".
class BucketBox : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    BucketBox (PercForgeProcessor& p, int bucketIndex);

    void setPad (int newPad) { pad = newPad; refresh(); }
    void refresh();
    std::function<void (const juce::String&)> onMessage;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void addFiles (const juce::Array<juce::File>& files);

    PercForgeProcessor& proc;
    const int bucket;
    int pad = 0;
    bool dragOver = false;
    juce::StringArray names;
    juce::TextButton addButton { "+ Add" }, clearButton { "Clear" };
    std::unique_ptr<juce::FileChooser> chooser;
};

class PercForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PercForgeEditor (PercForgeProcessor&);
    ~PercForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectPad (int pad);
    void showMessage (const juce::String& text);

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::ToggleButton toggle;           // used instead of the slider for on/off params
        juce::Label label;
        bool isToggle = false;
        std::unique_ptr<SliderAttachment> sliderAttachment;
        std::unique_ptr<ButtonAttachment> buttonAttachment;
    };

    struct GlobalKnob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    PercForgeProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    std::array<juce::TextButton, perc::kNumPads> padButtons;
    std::array<int, perc::kNumPads> lastHits {};
    std::array<int, perc::kNumPads> flashFrames {};
    int selectedPad = 0;

    std::array<Knob, perc::kNumSpecs> knobs;
    std::array<GlobalKnob, 4> globals;

    juce::ComboBox kitBox, soundBox;
    juce::Label padTitle, statusLabel;
    juce::TextButton kitPrev { "<" }, kitNext { ">" }, soundPrev { "<" }, soundNext { ">" };
    int browseSound = -1;
    void stepSound (int delta);
    juce::TextButton playButton { "Play" }, mutateButton { "Mutate" }, randomButton { "Random" },
                     copyButton { "Copy" }, pasteButton { "Paste" }, learnButton { "Learn" };
    std::array<std::unique_ptr<BucketBox>, perc::kNumBuckets> buckets;
    int messageTicks = 0;

    std::array<juce::Rectangle<int>, perc::kNumGroups> groupRects;
    juce::Rectangle<int> padsRect, spaceRect, bucketsRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PercForgeEditor)
};
