#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
// A model knob: its name follows the model that is playing ("P3 Delay Time" style, as in PedalForge)
class ModelKnobParam : public juce::AudioParameterFloat
{
public:
    ModelKnobParam (int knob, const std::atomic<int>& model)
        : juce::AudioParameterFloat (juce::ParameterID { SynthForgeProcessor::knobId (knob), 1 },
                                     "Knob " + juce::String (knob + 1),
                                     juce::NormalisableRange<float> (0.0f, 1.0f),
                                     synth::kModels[0].defaults[knob],
                                     juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                         [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })),
          index (knob), modelRef (model) {}

    juce::String getName (int maxLength) const override
    {
        const int m = juce::jlimit (0, synth::kNumModels - 1, modelRef.load());
        return juce::String (synth::kModels[m].knobs[index]).substring (0, maxLength);
    }

private:
    const int index;
    const std::atomic<int>& modelRef;
};

juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout SynthForgeProcessor::createLayout (std::atomic<int>& model)
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    StringArray models;
    for (const auto& m : synth::kModels)
        models.add (m.name);
    params.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "model", 1 }, "Instrument", models, 0));

    for (int k = 0; k < synth::kNumKnobs; ++k)
        params.push_back (std::make_unique<ModelKnobParam> (k, model));

    const auto& first = *synth::allSounds()[0].sound;
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (0.0f, 1.0f),
        first.attack, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const float s = synth::attackSeconds (v);
            return s < 1.0f ? String (roundToInt (s * 1000.0f)) + " ms" : String (s, 2) + " s";
        })));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (0.0f, 1.0f),
        first.release, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const float s = synth::releaseSeconds (v);
            return s < 1.0f ? String (roundToInt (s * 1000.0f)) + " ms" : String (s, 2) + " s";
        })));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "space", 1 }, "Space", NormalisableRange<float> (0.0f, 1.0f),
        first.space, AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (-24.0f, 6.0f),
        0.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            return (v > 0.05f ? "+" : "") + String (v, 1) + " dB";
        })));

    return { params.begin(), params.end() };
}

SynthForgeProcessor::SynthForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout (modelForNames))
{
    modelRaw = apvts.getRawParameterValue ("model");
    for (int k = 0; k < synth::kNumKnobs; ++k)
        knobRaw[k] = apvts.getRawParameterValue (knobId (k));
    attackRaw  = apvts.getRawParameterValue ("attack");
    releaseRaw = apvts.getRawParameterValue ("release");
    spaceRaw   = apvts.getRawParameterValue ("space");
    volumeRaw  = apvts.getRawParameterValue ("volume");

    for (const auto& id : { "model", "m1", "m2", "m3", "m4", "m5", "m6", "attack", "release", "space" })
        apvts.addParameterListener (id, &editWatcher);

    setCurrentProgram (0);
}

void SynthForgeProcessor::EditWatcher::parameterChanged (const juce::String& id, float value)
{
    if (id == "model")
        owner.modelForNames.store (juce::jlimit (0, synth::kNumModels - 1, juce::roundToInt (value)));
    if (! owner.loadingSound.load())
        owner.edited.store (true);
}

bool SynthForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SynthForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    syncEngine();
    engine.prepare (sampleRate);   // allocates the reverb: fine here, never on the audio thread
    scratch.setSize (2, juce::jmax (1, samplesPerBlock));
    keyboardState.reset();
}

void SynthForgeProcessor::syncEngine()
{
    const int m = juce::jlimit (0, synth::kNumModels - 1, juce::roundToInt (modelRaw->load()));
    engine.model = m;
    for (int k = 0; k < synth::kNumKnobs; ++k)
        engine.knobs[m][k] = knobRaw[k]->load();
    engine.attack   = attackRaw->load();
    engine.release  = releaseRaw->load();
    engine.space    = spaceRaw->load();
    engine.volumeDb = volumeRaw->load();
    engine.trimDb   = trimDb.load();
}

void SynthForgeProcessor::handleMidi (const juce::MidiMessage& msg)
{
    if (msg.isNoteOn())
        engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
    else if (msg.isNoteOff())
        engine.noteOff (msg.getNoteNumber());
    else if (msg.isSustainPedalOn())
        engine.setSustain (true);
    else if (msg.isSustainPedalOff())
        engine.setSustain (false);
    else if (msg.isPitchWheel())
        engine.setPitchBend ((float) (msg.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (msg.isController() && msg.getControllerNumber() == 1)
        engine.setModWheel ((float) msg.getControllerValue() / 127.0f);
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        engine.allNotesOff (msg.isAllSoundOff());
}

void SynthForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);   // adds the on-screen keyboard's notes

    if (scratch.getNumSamples() < numSamples)
        scratch.setSize (2, numSamples, false, false, true);   // only if the host lied about the block size
    syncEngine();

    float* L = scratch.getWritePointer (0);
    float* R = scratch.getWritePointer (1);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int when = juce::jlimit (0, numSamples, meta.samplePosition);
        if (when > pos)
        {
            engine.render (L + pos, R + pos, when - pos);
            pos = when;
        }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples)
        engine.render (L + pos, R + pos, numSamples - pos);

    if (buffer.getNumChannels() > 1)
    {
        buffer.copyFrom (0, 0, scratch, 0, 0, numSamples);
        buffer.copyFrom (1, 0, scratch, 1, 0, numSamples);
        for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
            buffer.clear (ch, 0, numSamples);
    }
    else
    {
        buffer.copyFrom (0, 0, scratch, 0, 0, numSamples);
        buffer.addFrom (0, 0, scratch, 1, 0, numSamples);
        buffer.applyGain (0, 0, numSamples, 0.5f);
    }
}

// ------------------------------------------------------------------ sounds

const juce::String SynthForgeProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms()))
        return synth::allSounds()[(size_t) index].sound->name;
    return {};
}

void SynthForgeProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;
    currentSound = index;
    const auto& s = *synth::allSounds()[(size_t) index].sound;

    loadingSound.store (true);
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    set ("model", (float) s.model);
    modelForNames.store (s.model);
    for (int k = 0; k < synth::kNumKnobs; ++k)
        set (knobId (k), s.knobs[k]);
    set ("attack", s.attack);
    set ("release", s.release);
    set ("space", s.space);
    trimDb.store (s.trimDb);
    loadingSound.store (false);
    edited.store (false);

    apvts.state.setProperty ("sound", index, nullptr);
    apvts.state.setProperty ("soundName", s.name, nullptr);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

// ------------------------------------------------------------------ state

void SynthForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("trim", trimDb.load(), nullptr);
    state.setProperty ("edited", edited.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SynthForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);

    loadingSound.store (true);
    apvts.replaceState (tree);
    loadingSound.store (false);

    currentSound = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("sound", 0));
    trimDb.store ((float) tree.getProperty ("trim", 0.0f));
    edited.store ((bool) tree.getProperty ("edited", false));
    modelForNames.store (juce::jlimit (0, synth::kNumModels - 1, juce::roundToInt (modelRaw->load())));
}

juce::AudioProcessorEditor* SynthForgeProcessor::createEditor() { return new SynthForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SynthForgeProcessor(); }
