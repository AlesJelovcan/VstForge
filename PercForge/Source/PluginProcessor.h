#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Params.h"
#include "Sounds.h"

class PercForgeProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PercForgeProcessor();
    ~PercForgeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PercForge"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    // Programs = full kits
    int getNumPrograms() override { return (int) perc::kits().size(); }
    int getCurrentProgram() override { return currentKit; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::String paramId (int pad, int field) { return "p" + juce::String (pad) + "_" + perc::kSpecs[field].id; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- editor actions (message thread) ----
    void auditionPad (int pad, float velocity = 0.9f) { pendingAudition[(size_t) pad].store (velocity); }
    void loadSoundIntoPad (int pad, int templateIndex);
    void mutatePad (int pad, float amount);
    void randomizePad (int pad);
    void copyPad (int pad);
    void pastePad (int pad);
    bool hasClipboard() const { return clipboard.valid; }

    juce::String getPadName (int pad) const;
    void setPadName (int pad, const juce::String& name);
    int getHitCount (int pad) const { return engine.hitCounter[(size_t) pad].load(); }

    // MIDI learn: the next note received sets this pad's trigger note
    void startLearn (int pad) { learnPad.store (pad); }
    int  getLearningPad() const { return learnPad.load(); }

    // ---- your own samples ----
    juce::String addSamples (int pad, int bucket, const juce::Array<juce::File>& files); // returns error text
    void clearBucket (int pad, int bucket);
    juce::StringArray getBucketFileNames (int pad, int bucket) const;
    bool padHasSamples (int pad) const;
    juce::AudioFormatManager& getFormatManager() { return formatManager; }

    juce::AudioProcessorValueTreeState apvts;

private:
    struct LoadedSample
    {
        juce::File file;
        std::shared_ptr<const perc::Sample> data;
    };
    using PadSamples = std::array<std::vector<LoadedSample>, perc::kNumBuckets>;

    void timerCallback() override;
    void syncParams();
    void applyPad (int pad, const perc::PadParams& p, bool includeTriggerAndSample);
    void publishSamples (int pad);
    std::shared_ptr<const perc::Sample> loadFile (const juce::File& f, juce::String& error);

    perc::Engine engine;
    std::atomic<float>* raw[perc::kNumPads][perc::kNumSpecs] {};
    std::atomic<float>* spaceSizeRaw = nullptr;
    std::atomic<float>* spaceDarkRaw = nullptr;
    std::atomic<float>* spaceLevelRaw = nullptr;
    std::atomic<float>* masterRaw = nullptr;
    std::array<std::atomic<float>, perc::kNumPads> pendingAudition {};
    std::atomic<int> learnPad { -1 };
    std::atomic<int> learnedNote { -1 };
    juce::AudioBuffer<float> scratch;
    juce::SmoothedValue<float> masterGain;
    int currentKit = 0;
    juce::Random random;

    // samples: message-thread model + the sets the audio thread reads
    juce::AudioFormatManager formatManager;
    std::array<PadSamples, perc::kNumPads> sampleModel;
    std::array<std::shared_ptr<perc::SampleSet>, perc::kNumPads> liveSets;
    std::vector<std::pair<std::shared_ptr<perc::SampleSet>, juce::uint32>> graveyard; // kept alive while voices may still play them

    struct Clipboard
    {
        bool valid = false;
        std::array<float, perc::kNumSpecs> values {};
        juce::String name;
        PadSamples samples;
    } clipboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PercForgeProcessor)
};
