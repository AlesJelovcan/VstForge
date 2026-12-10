#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PedalEngine.h"

// Runs the plugin loaded into the FX Loop pedal. The audio thread only ever *tries* the lock, so loading a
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

class PedalForgeProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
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

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // chain order (message thread)
    std::array<int, pedal::kNumModules> getOrder() const { return engine.getOrder(); }
    void setOrder (const std::array<int, pedal::kNumModules>& order);
    void moveModule (int module, int newIndex);
    // routing: lanes (Pre / Path A / Path B / Post) for each pedal
    pedal::Engine::Lanes getLanes() const { return engine.getLanes(); }
    void setLayout (const pedal::Engine::Order& order, const pedal::Engine::Lanes& lanes);
    std::array<std::vector<int>, 4> getLaneLists() const;   // pedals per lane, in chain order
    void moveModule (int module, int lane, int indexInLane);
    void moveToNewPath (int module, int lane, int splitAt);   // creates the split/merge around chain position splitAt
    void moveToLane (int module, int lane);                    // the panel's "Position" menu
    void setLaneLists (std::array<std::vector<int>, 4> lists);
    bool hasParallelPaths() const { for (int l : getLanes()) if (l == pedal::kLaneA || l == pedal::kLaneB) return true; return false; }
    // live stereo-ness (0 = mono) of the signal leaving each pedal / entering the board / at split & merge
    float stereoOut (int module) const { return engine.stereoOut[module].load(); }
    float stereoIn() const    { return engine.stereoIn.load(); }
    float stereoPathA() const { return engine.stereoSplitA.load(); }
    float stereoPathB() const { return engine.stereoSplitB.load(); }
    float stereoMerge() const { return engine.stereoMerge.load(); }
    bool isStereoBus() const { return getTotalNumOutputChannels() > 1; }

    // harmonizer key learning + displays (message thread)
    void startLearn() { engine.startLearn(); }
    void stopLearn()  { engine.stopLearn(); }
    bool isLearning() const { return engine.learnState.load() == 1; }
    float learnProgress() const { return engine.learnProgress.load(); }
    juce::String pollLearn();                       // applies a finished result to Key/Scale; returns a status message
    int learnHearing() const { return engine.learnNote.load(); }
    int detectedNote() { return engine.harmonizer().detected.load(); }
    int harmonySemis (int voice) { return engine.harmonizer().targetSemis[voice].load(); }
    float peakL() const { return engine.peakL.load(); }
    float peakR() const { return engine.peakR.load(); }

    // ---- FX loop (message thread)
    juce::Array<juce::File> findLoopPlugins() const;         // VST3 plugins in the usual folders
    juce::String loadLoopPlugin (const juce::File& vst3, const juce::MemoryBlock* state = nullptr);   // returns error text
    juce::String loadLoopPlugin (const juce::PluginDescription& desc, const juce::MemoryBlock* state = nullptr);
    void unloadLoopPlugin();
    void showLoopWindow();
    bool hasLoopPlugin() const { return loopLoaded.load(); }
    juce::String getLoopPluginName() const { return loopDesc.name; }
    int getLoopLatency() const { return hostedLoop.latency.load(); }
    // FX loop presets: the plugin's own programs + snapshots saved by PedalForge (message thread)
    juce::StringArray getLoopPrograms() const;
    void setLoopProgram (int index);
    juce::StringArray getLoopSnapshots() const;
    juce::String saveLoopSnapshot (const juce::String& name);   // returns error text
    juce::String loadLoopSnapshot (const juce::String& name);
    void deleteLoopSnapshot (const juce::String& name);
    juce::File loopPresetFolder() const;
    juce::String getLoopPresetName() const { return loopPresetName; }

    juce::AudioProcessorValueTreeState apvts;

private:
    void handleAsyncUpdate() override;    // reports latency changes to the host on the message thread
    void afterLoopStateChange();
    juce::String loopPresetName;
    HostedLoop hostedLoop;
    juce::AudioPluginFormatManager pluginFormats;
    juce::PluginDescription loopDesc;
    std::atomic<bool> loopLoaded { false };
    std::unique_ptr<LoopWindow> loopWindow;
    std::atomic<int> reportedLatency { 0 };
    JUCE_DECLARE_WEAK_REFERENCEABLE (PedalForgeProcessor)

    pedal::Engine engine;
    std::array<std::atomic<float>*, pedal::kNumParams> raw {};
    juce::AudioBuffer<float> monoScratch;
    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalForgeProcessor)
};
