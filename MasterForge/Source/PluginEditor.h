#pragma once

#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>

// Knobs: dark caps with a gold arc (from the centre for +/- controls)
class MasterLook : public juce::LookAndFeel_V4
{
public:
    MasterLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
};

// Spectrum (input and output) with the EQ curve on top. Drag a dot to move a band, scroll on a bell to change its
// width, double-click a dot to reset its gain. The dashed lines are the dynamics crossovers: drag them sideways.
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
    struct Handle { int freq, gain, q; const char* label; };   // param indices, -1 = none
    static constexpr int kFftOrder = 12, kFftSize = 1 << kFftOrder;
    static constexpr float kMinDb = -90.0f, kEqRange = 15.0f;

    float xForFreq (float f) const;
    float freqForX (float x) const;
    float yForEq (float db) const;
    float eqForY (float y) const;
    juce::Point<float> handlePos (int i) const;
    int handleAt (juce::Point<float>) const;   // handle index, 100 + crossover, or -1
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
    struct Panel
    {
        juce::String title;
        int onParam = -1;              // -1: always on
        std::vector<Knob*> knobs;
        int cols = 1;
        juce::Rectangle<int> area;
        Toggle* power = nullptr;
    };

    Knob* knob (int param, const juce::String& text);
    Toggle* toggle (int param, const juce::String& text);
    void layoutPanel (Panel&);
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float level, float hold, bool gr) const;

    MasterForgeProcessor& proc;
    MasterLook look;
    SpectrumView spectrum;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<Panel> panels;
    Toggle *compareButton = nullptr, *truePeakButton = nullptr;

    juce::ComboBox presetBox, soloBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soloAttachment;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, resetLoudness { "Reset" };

    juce::Rectangle<int> loudArea, grArea, limGrArea;
    // meter state (UI thread)
    float outL = 0, outR = 0, holdL = 0, holdR = 0, band[3] {}, lim = 0;
    int holdTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterForgeEditor)
};
