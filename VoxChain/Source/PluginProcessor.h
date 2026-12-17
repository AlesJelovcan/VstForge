#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "VoxEngine.h"
#include "PluginSlot.h"

class VoxChainProcessor : public juce::AudioProcessor
{
public:
    VoxChainProcessor();
    ~VoxChainProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VoxChain"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    // The factory presets live in the plugin's own menu, not in the host's program list: a host that keeps its
    // own program number (REAPER) sends it back and undoes the change. Applied as ordinary knob moves instead.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    static int numPresets();
    static juce::String presetName (int index);
    void loadPreset (int index);
    int currentPreset() const { return (int) apvts.state.getProperty ("preset", 0); }   // saved with the session

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    vox::Meters& meters() { return engine.meters; }
    // a VST3 plugin before or after the vocal chain (an outboard compressor, a tape machine, TONE3000 ...)
    forge::PluginSlot plug;

private:
    float getParam (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    float getDelayTimeMs();
    vox::Params currentParams();

    vox::Engine engine;
    std::vector<float> monoRight;   // scratch right channel for mono tracks (sized in prepareToPlay)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChainProcessor)
};
