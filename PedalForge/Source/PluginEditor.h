#pragma once

#include "PluginProcessor.h"
#include "PedalGraphics.h"
#include "BoardLayout.h"

class PedalForgeEditor;

// One stomp box on the board: click to select, footswitch toggles it, drag sideways to move it in the chain.
class PedalTile : public juce::Component
{
public:
    PedalTile (PedalForgeEditor& owner, PedalForgeProcessor& proc, int module);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const int module;
    bool selected = false;
    bool dragging = false;

private:
    PedalForgeEditor& owner;
    PedalForgeProcessor& proc;
    gfx::Footswitch footswitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    std::atomic<float>* onValue = nullptr;
};

// The Split / Merge junctions between the paths (click to edit their settings)
class RoutingBlock : public juce::Component, public juce::SettableTooltipClient
{
public:
    RoutingBlock (PedalForgeEditor& o, PedalForgeProcessor& p, int which) : block (which), owner (o), proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    const int block;          // pedal::kSplitBlock or pedal::kMergeBlock
    bool selected = false;
    float cableYA = 0, cableYB = 0;   // in local coordinates
private:
    PedalForgeEditor& owner;
    PedalForgeProcessor& proc;
};

class PedalForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PedalForgeEditor (PedalForgeProcessor&);
    ~PedalForgeEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // called by the tiles
    void selectModule (int module);
    void dragTile (int module, juce::Point<int> posInEditor);
    void dropTile (int module);
    bool isStereo (int source) const;   // the signal leaving a pedal (module id) or a board::Source point

private:
    void timerCallback() override;
    void layoutBoard();
    void buildControls();
    void updateStereo();
    void drawCables (juce::Graphics&);

    PedalForgeProcessor& proc;
    gfx::PedalLook lnf;

    std::array<std::unique_ptr<PedalTile>, pedal::kNumModules> tiles;
    std::array<int, pedal::kNumModules> shownOrder {};
    pedal::Engine::Lanes shownLanes {};
    int selected = pedal::mDelay;     // a module id, or pedal::kSplitBlock / pedal::kMergeBlock
    board::Layout layout;
    RoutingBlock splitBlock { *this, proc, pedal::kSplitBlock }, mergeBlock { *this, proc, pedal::kMergeBlock };
    int dragging = -1;
    juce::Point<int> dragPos;
    board::Drop drop;
    // live mono/stereo state per signal point, with hysteresis: [0..13] pedals, then IN, split A, split B, merge
    std::array<bool, pedal::kNumModules + 4> stereo {};
    juce::ComboBox positionBox;
    void refreshPositionBox();
    juce::Rectangle<int> boardArea, panelArea;

    // controls for the selected pedal (rebuilt on selection)
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<std::unique_ptr<juce::Label>> controlLabels;
    std::vector<int> controlParam;
    juce::TooltipWindow tooltips { this, 500 };
    void updateActiveControls();
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtt;

    juce::Label pedalTitle, pedalHint;
    juce::TextButton moveLeft { "< Move" }, moveRight { "Move >" };

    juce::ComboBox presetBox;
    juce::TextButton presetPrev { "<" }, presetNext { ">" };
    juce::Label presetHint;
    juce::Slider inGain { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Slider outGain { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label inLabel, outLabel;
    juce::ToggleButton trails { "Trails" };
    juce::Slider widthK { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Slider balanceK { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label widthLabel, balanceLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> widthAtt, balanceAtt;
    juce::Rectangle<int> meterArea;
    float meterL = 0, meterR = 0;

    // FX loop extras
    juce::ComboBox loopPicker;
    juce::TextButton loopOpen { "Open plugin" };
    juce::Label loopStatus;
    juce::Array<juce::File> loopFiles;
    std::unique_ptr<juce::FileChooser> loopChooser;
    juce::String loopMessage;
    void refreshLoopPicker();
    void loopPicked();
    juce::ComboBox loopPresetBox;
    juce::StringArray loopPrograms, loopSnapshots;
    std::unique_ptr<juce::AlertWindow> saveDialog;
    void refreshLoopPresets();
    void loopPresetPicked();

    // harmonizer extras
    juce::TextButton learnButton { "Learn key" };
    juce::Label harmStatus;
    juce::String learnMessage;
    int learnMessageTicks = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> trailsAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalForgeEditor)
};
