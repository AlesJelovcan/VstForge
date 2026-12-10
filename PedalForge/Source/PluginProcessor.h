#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PedalEngine.h"
#include <map>

// Runs the plugin loaded into an FX Loop pedal. The audio thread only ever *tries* the lock, so loading a
// plugin on the UI thread can never make the audio stall: during the swap the loop simply passes the signal.
class HostedLoop : public pedal::LoopHost
{
public:
    bool processLoop (float* L, float* R, int n) override;
    int loopLatency() override { return latency.load(); }
    void prepare (double sampleRate, int blockSize);

    juce::SpinLock lock;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    std::atomic<int> latency { 0 };
    double sr = 48000.0;
    int block = 512;
    // message thread
    juce::PluginDescription desc;
    juce::String presetName;
    std::atomic<bool> loaded { false };
private:
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
};

// Window showing the hosted plugin's own interface
class LoopWindow : public juce::DocumentWindow
{
public:
    LoopWindow (const juce::String& title, juce::AudioProcessorEditor* editor)
        : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

// A generic control of a pedal slot. What it means depends on the pedal in the slot, so its name ("P3 Delay
// Time"), its text ("380 ms") and its default follow the slot's pedal type. The value is normalised 0..1;
// the engine maps it to the real range (pedal::fromNorm, with the same skew the old per-pedal knobs had).
class SlotParam : public juce::RangedAudioParameter
{
public:
    SlotParam (int slot, int knob, const std::atomic<int>& type);   // knob -1 = the on switch
    float getValue() const override { return value.load(); }
    void setValue (float v) override { value.store (juce::jlimit (0.0f, 1.0f, v)); }
    float getDefaultValue() const override;
    juce::String getName (int maximumStringLength) const override;
    juce::String getLabel() const override { return {}; }
    juce::String getText (float normalisedValue, int) const override;
    float getValueForText (const juce::String& text) const override;
    bool isBoolean() const override { return knob < 0; }
    int getNumSteps() const override { return knob < 0 ? 2 : juce::AudioProcessor::getDefaultNumParameterSteps(); }
    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }
    int spec() const;   // index into pedal::kParams for the current type, -1 = unused knob
    const int slot, knob;
private:
    const std::atomic<int>& type;
    std::atomic<float> value { 0.0f };
    juce::NormalisableRange<float> range { 0.0f, 1.0f };
};

class PedalForgeProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
    // declared first: the parameters (built in apvts's initialiser) refer to it
    std::array<std::atomic<int>, pedal::kMaxSlots> slotTypes {};
public:
    PedalForgeProcessor();
    ~PedalForgeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PedalForge"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return pedal::kNumPresets; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- the board (message thread)
    using Types = pedal::Engine::Types;
    board::Chain getBoard() const { return engine.getBoard(); }
    int slotType (int slot) const { return juce::isPositiveAndBelow (slot, pedal::kMaxSlots) ? slotTypes[(size_t) slot].load() : -1; }
    int addPedal (int type, const board::ChainPath& path, int index);   // the new slot, or -1 if the board is full
    int duplicatePedal (int slot);                                       // a copy right after it, same settings
    void removePedal (int slot);
    int addSplit (const board::ChainPath& path, int index);             // an empty split (two dry paths)
    void removeSplit (int split);                                        // its pedals stay, in line
    void wrapInSplit (int slot, int side);                               // puts the pedal on path A/B of a new split
    bool moveNode (const board::ChainPath& fromPath, int fromIndex, const board::ChainPath& toPath, int toIndex);
    bool setChain (const board::Chain& c);   // a rearranged board (same pedals); new splits start at their defaults
    int boardVersion() const { return version.load(); }                  // changes whenever the board does

    // ---- parameters of the pedals and splits
    static juce::String slotParamId (int slot, int knob) { return "s" + juce::String (slot + 1) + (knob < 0 ? "on" : "k" + juce::String (knob + 1)); }
    static juce::String splitParamId (int split, int k) { return "j" + juce::String (split + 1) + "_" + pedal::kParams[pedal::kSplitFirst + k].id; }
    // the id of the APVTS parameter behind pedal-table parameter p of a slot ("" if the slot's pedal doesn't have it)
    juce::String paramIdFor (int slot, int p) const;
    juce::String paramIdForSplit (int split, int p) const { return splitParamId (split, p - pedal::kSplitFirst); }
    // every value of a slot (or a split) in the table layout, for displays and the dimmed-controls rules
    void slotValues (int slot, float* out) const;
    void splitValues (int split, float* out) const;

    // live stereo-ness (0 = mono) of the signal leaving each pedal / entering the board / at splits & merges
    float stereoOut (int slot) const   { return engine.stereoOut[slot].load(); }
    float stereoIn() const             { return engine.stereoIn.load(); }
    float stereoPathA (int split) const { return engine.stereoA[split].load(); }
    float stereoPathB (int split) const { return engine.stereoB[split].load(); }
    float stereoMerge (int split) const { return engine.stereoMerge[split].load(); }
    bool isStereoBus() const { return getTotalNumOutputChannels() > 1; }

    // ---- harmonizer key learning + displays (message thread)
    void startLearn (int slot) { learnSlot = slot; engine.startLearn(); }
    void stopLearn()  { engine.stopLearn(); }
    bool isLearning() const { return engine.learnState.load() == 1; }
    int learningSlot() const { return learnSlot; }
    float learnProgress() const { return engine.learnProgress.load(); }
    juce::String pollLearn();                       // applies a finished result to Key/Scale; returns a status message
    int learnHearing() const { return engine.learnNote.load(); }
    int detectedNote (int slot) const;
    int harmonySemis (int slot, int voice) const;
    float peakL() const { return engine.peakL.load(); }
    float peakR() const { return engine.peakR.load(); }

    // ---- FX loops (message thread), one hosted plugin per FX Loop pedal
    juce::Array<juce::File> findLoopPlugins() const;         // VST3 plugins in the usual folders
    juce::String loadLoopPlugin (int slot, const juce::File& vst3, const juce::MemoryBlock* state = nullptr);   // returns error text
    juce::String loadLoopPlugin (int slot, const juce::PluginDescription& desc, const juce::MemoryBlock* state = nullptr);
    void unloadLoopPlugin (int slot);
    void showLoopWindow (int slot);
    bool hasLoopPlugin (int slot) const { return loops[(size_t) slot].loaded.load(); }
    juce::String getLoopPluginName (int slot) const { return loops[(size_t) slot].desc.name; }
    int getLoopLatency (int slot) const { return loops[(size_t) slot].latency.load(); }
    juce::StringArray getLoopPrograms (int slot) const;
    void setLoopProgram (int slot, int index);
    juce::StringArray getLoopSnapshots (int slot) const;
    juce::String saveLoopSnapshot (int slot, const juce::String& name);   // returns error text
    juce::String loadLoopSnapshot (int slot, const juce::String& name);
    void deleteLoopSnapshot (int slot, const juce::String& name);
    juce::File loopPresetFolder (int slot) const;
    juce::String getLoopPresetName (int slot) const { return loops[(size_t) slot].presetName; }

    // ---- tuner (message thread). The "tuner" parameter switches it on (and mutes, if set to); while the tuner
    // view is open the engine records a decimated copy of the input for the analysis.
    bool tunerOn() const { return tunerParam->load() > 0.5f; }
    void setTunerOn (bool on);
    void setTunerListening (bool on) { engine.tunerListen.store (on); }
    bool tunerSamples (std::vector<float>& out, int n) const { out.resize ((size_t) n); return engine.tunerFeed.latest (out.data(), n); }
    double tunerRate() const { return engine.tunerFeed.rate; }
    juce::var getTunerSetting (const juce::Identifier& id, const juce::var& def) const { return apvts.state.getProperty (id, def); }
    void setTunerSetting (const juce::Identifier& id, const juce::var& v);

    juce::AudioProcessorValueTreeState apvts;

private:
    void handleAsyncUpdate() override;    // reports latency changes to the host on the message thread
    void afterLoopStateChange (int slot);
    void applyBoard (board::Chain chain, const Types& types);   // engine + saved state + host parameter names
    void setParam (const juce::String& id, float realOrNorm, bool normalised);
    void resetSlot (int slot, int type, bool on);               // the slot's knobs to the type's defaults
    void copySlot (int from, int to);
    void migrateOldSession (const juce::ValueTree& oldTree);
    void defaultBoard();

    std::array<HostedLoop, pedal::kMaxSlots> loops;
    std::array<std::unique_ptr<LoopWindow>, pedal::kMaxSlots> loopWindows;
    juce::AudioPluginFormatManager pluginFormats;
    std::atomic<int> reportedLatency { 0 };
    JUCE_DECLARE_WEAK_REFERENCEABLE (PedalForgeProcessor)

    pedal::Engine engine;
    std::array<SlotParam*, pedal::kMaxSlots * (1 + pedal::kSlotKnobs)> slotParams {};
    std::array<std::atomic<float>*, pedal::kMaxSplits * pedal::kSplitParams> splitRaw {};
    std::array<std::atomic<float>*, pedal::kNumParams> globalRaw {};   // global parameters (module -1), else nullptr
    std::atomic<float>* tunerParam = nullptr;
    std::atomic<bool> tunerMutes { true };   // the tuner silences the output while it's on (a setting)
    juce::AudioBuffer<float> monoScratch;
    int currentPreset = 0;
    int learnSlot = -1;
    std::atomic<int> version { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalForgeProcessor)
};
