#pragma once

#include "PluginProcessor.h"
#include "UiZoom.h"
#include "HardwareLook.h"
#include <juce_dsp/juce_dsp.h>

// Spectrum (input and output) with the EQ curve on top, in an LCD screen. Drag a dot to move a band, scroll on a
// bell to change its width, double-click a dot to reset it. The dashed lines are the dynamics crossovers: drag them.
class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (MasterForgeProcessor&);
    void update();   // editor timer, ~30 Hz
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Handle { int freq, gain, q; const char* label; juce::Colour colour; };   // param indices, -1 = none
    static constexpr int kFftOrder = 12, kFftSize = 1 << kFftOrder;
    static constexpr float kMinDb = -90.0f, kEqRange = 15.0f;

    float xForFreq (float f) const;
    float freqForX (float x) const;
    float yForEq (float db) const;
    float eqForY (float y) const;
    juce::Point<float> handlePos (int i) const;
    int handleAt (juce::Point<float>) const;   // handle index, 100 + crossover, or -1
    std::vector<int> paramsOf (int target) const;
    void analyse (const mf::SpectrumFeed&, std::vector<float>& smoothed);
    void setParam (int p, float value);

    MasterForgeProcessor& proc;
    juce::dsp::FFT fft { kFftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) kFftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> fftData, inSpec, outSpec;   // smoothed dB per bin
    std::vector<Handle> handles;
    int dragging = -1, hover = -1;
};

class MasterForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    void setScaleFactor (float s) override { zoom.hostScale (s); }   // the host's display scaling, times our window size
    explicit MasterForgeEditor (MasterForgeProcessor&);
    ~MasterForgeEditor() override;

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
    // One hardware module: badge + on button on the title line, a grid of knobs, LED ladders on the right.
    struct Section
    {
        juce::String title;
        juce::Colour colour;
        int onParam = -1;
        std::vector<Knob*> knobs;
        int cols = 1;
        std::vector<int> ladders;           // gain-reduction meters (indexes into meterValues)
        std::vector<juce::Component*> topButtons;
        Toggle* power = nullptr;
        juce::Rectangle<int> area;
    };

    Knob* knob (int param, const juce::String& text, const juce::String& tip);
    Toggle* toggle (int param, const juce::String& text, const juce::String& tip);
    Section& section (const juce::String& title, juce::Colour colour, int onParam, int cols);
    int sectionWidth (const Section&) const;
    void layoutSection (Section&);
    void renderBackdrop();
    void drawLadder (juce::Graphics&, juce::Rectangle<int>, int meter, juce::Colour) const;
    void drawVu (juce::Graphics&, juce::Rectangle<float>, float db, const juce::String& name) const;
    void drawLoudness (juce::Graphics&) const;
    juce::Rectangle<int> ladderArea (const Section&) const;

    MasterForgeProcessor& proc;
    HardwareLook look;
    juce::TooltipWindow tooltips { this, 600 };
    juce::Image painting;   // optional artwork behind the rack (built in from MasterForge/art/ when present)
    juce::Image backdrop;   // painting or sky + plates + screws + badges, rendered once per size
    SpectrumView spectrum;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<Section> sections;
    Toggle *compareButton = nullptr, *truePeakButton = nullptr;

    juce::ComboBox presetBox, soloBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soloAttachment;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, resetLoudness { "RESET" };

    juce::Rectangle<int> screenPlate, loudPlate, loudText, vuArea;
    enum { mLow, mMid, mHigh, mLim, kNumMeters };
    float meterValues[kNumMeters] {};       // gain reduction, dB (positive)
    float needle[2] { -60.0f, -60.0f };     // VU needles: in, out

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterForgeEditor)
    // the loaded VST3 plugin (PluginSlot.h): its name, lit while on; click for the menu
    juce::TextButton plugButton;
    void updatePlugButton();
    forge::UiZoom zoom { *this, "MasterForge" };   // last: it scales the editor once everything exists
};
