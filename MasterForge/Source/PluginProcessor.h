#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "MasterEngine.h"
#include "PluginSlot.h"

class MasterForgeProcessor : public juce::AudioProcessor
{
public:
    MasterForgeProcessor();
    ~MasterForgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MasterForge"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    // programs = the style presets
    int getNumPrograms() override { return (int) mf::presets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::RangedAudioParameter* param (int p) const { return apvts.getParameter (mf::kSpecs[p].id); }
    mf::Settings currentSettings() const;   // what the parameters say now (any thread)
    double getSampleRateOrDefault() const { return getSampleRate() > 0 ? getSampleRate() : 48000.0; }

    juce::AudioProcessorValueTreeState apvts;
    mf::Engine engine;
    // a VST3 plugin before MasterForge (tape, an outboard compressor, TONE3000 ...) or after it
    forge::PluginSlot plug;

private:
    std::array<std::atomic<float>*, mf::kNumParams> raw {};
    juce::AudioBuffer<float> monoScratch;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterForgeProcessor)
};
