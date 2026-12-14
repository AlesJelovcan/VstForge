#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "SynthEngine.h"
#include "Packs.h"

// Host parameters (never rename or remove these ids; append new ones at the end):
//   model           which instrument model plays (choice; saved as its number, models are append-only)
//   m1 .. m6        the model's six knobs, 0..1; their names follow the model ("Hardness", "Drawbar Low"...)
//   attack, release, space, volume
class SynthForgeProcessor : public juce::AudioProcessor
{
public:
    SynthForgeProcessor();
    ~SynthForgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SynthForge"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    // Programs = the sounds of every pack, in order
    int getNumPrograms() override { return (int) synth::allSounds().size(); }
    int getCurrentProgram() override { return currentSound; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::atomic<int>& modelForNames);
    static juce::String knobId (int k) { return "m" + juce::String (k + 1); }

    int getModel() const { return modelForNames.load(); }
    juce::String getSoundName() const { return apvts.state.getProperty ("soundName", "Grand Piano").toString(); }
    bool isEdited() const { return edited.load(); }   // a knob moved since the sound was loaded

    juce::MidiKeyboardState keyboardState;   // the editor's on-screen keyboard

private:
    std::atomic<int> modelForNames { 0 };   // read by the knob parameters' getName(); declared before apvts on purpose
    std::atomic<bool> edited { false };

public:
    juce::AudioProcessorValueTreeState apvts;

private:
    void syncEngine();
    void handleMidi (const juce::MidiMessage&);
    synth::Engine engine;
    std::atomic<float>* modelRaw = nullptr;
    std::atomic<float>* knobRaw[synth::kNumKnobs] {};
    std::atomic<float>* attackRaw = nullptr;
    std::atomic<float>* releaseRaw = nullptr;
    std::atomic<float>* spaceRaw = nullptr;
    std::atomic<float>* volumeRaw = nullptr;
    std::atomic<float> trimDb { 0.0f };
    juce::AudioBuffer<float> scratch;
    int currentSound = 0;
    std::atomic<bool> loadingSound { false };

    struct EditWatcher : juce::AudioProcessorValueTreeState::Listener
    {
        SynthForgeProcessor& owner;
        explicit EditWatcher (SynthForgeProcessor& o) : owner (o) {}
        void parameterChanged (const juce::String&, float) override;
    } editWatcher { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthForgeProcessor)
};
