#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // value text a musician reads at a glance
    juce::String valueText (int p, float v)
    {
        const auto& s = mf::kSpecs[p];
        const juce::String unit (s.unit);
        if (p == mf::pMonoBass && v < 20.0f) return "Off";
        if (p == mf::pDrive || p == mf::pSatMix || p == mf::pAirAmount
            || p == mf::pWidthLow || p == mf::pWidthMid || p == mf::pWidthHigh)
            return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        if (unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        if (unit == "dB") return std::abs (v) < 0.05f ? juce::String ("0.0 dB") : (v > 0 ? "+" : "") + juce::String (v, 1) + " dB";
        if (unit == "ms") return juce::String (v, v < 10.0f ? 1 : 0) + " ms";
        if (unit == ":1") return juce::String (v, 1) + ":1";
        return juce::String (v, 2);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout MasterForgeProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> out;
    for (int p = 0; p < mf::kNumParams; ++p)
    {
        const auto& s = mf::kSpecs[p];
        const ParameterID id { s.id, 1 };
        if (s.kind == mf::kBool)
            out.push_back (std::make_unique<AudioParameterBool> (id, s.name, s.def > 0.5f));
        else if (s.kind == mf::kChoice)
            out.push_back (std::make_unique<AudioParameterChoice> (id, s.name, StringArray (mf::kSoloChoices, 4), (int) s.def));
        else
        {
            NormalisableRange<float> r (s.min, s.max);
            if (s.centre > s.min && s.centre < s.max)
                r.setSkewForCentre (s.centre);
            out.push_back (std::make_unique<AudioParameterFloat> (id, s.name, r, s.def,
                AudioParameterFloatAttributes()
                    .withLabel (s.unit)
                    .withStringFromValueFunction ([p] (float v, int) { return valueText (p, v); })));
        }
    }
    return { out.begin(), out.end() };
}

MasterForgeProcessor::MasterForgeProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int p = 0; p < mf::kNumParams; ++p)
        raw[(size_t) p] = apvts.getRawParameterValue (mf::kSpecs[p].id);
    plug.ownName = "MasterForge";
    plug.windowTitle = "MasterForge plug-in";
    plug.beforeText = "Before MasterForge (the limiter still guards the ceiling)";
    plug.afterText = "After MasterForge (nothing guards the ceiling)";
    plug.canHost = wrapperType != wrapperType_LV2;   // LV2 hosts can hang on closing the project (see PluginSlot.h)
    plug.onChange = [this] { setLatencySamples (engine.latency() + plug.latencyNow()); };
}

bool MasterForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void MasterForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    plug.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latency() + plug.latencyNow());   // oversampling + limiter look-ahead (+ a loaded plugin)
    monoScratch.setSize (1, juce::jmax (1, samplesPerBlock));
}

mf::Settings MasterForgeProcessor::currentSettings() const
{
    mf::Settings s {};
    for (size_t p = 0; p < s.size(); ++p)
        s[p] = raw[p]->load (std::memory_order_relaxed);
    return s;
}

void MasterForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (n == 0)
        return;

    engine.setSettings (currentSettings());
    const bool plugAfter = plug.after.load();
    if (buffer.getNumChannels() >= 2)
    {
        float* L = buffer.getWritePointer (0);
        float* R = buffer.getWritePointer (1);
        if (! plugAfter) plug.process (L, R, n);
        engine.process (L, R, n);
        if (plugAfter) plug.process (L, R, n);
    }
    else
    {
        // mono: run a copy as the right channel (the engine is stereo throughout)
        if (monoScratch.getNumSamples() < n)
            return;   // the host broke its promise about the block size; never allocate here
        monoScratch.copyFrom (0, 0, buffer, 0, 0, n);
        if (! plugAfter) plug.process (buffer.getWritePointer (0), monoScratch.getWritePointer (0), n);
        engine.process (buffer.getWritePointer (0), monoScratch.getWritePointer (0), n);
        if (plugAfter) plug.process (buffer.getWritePointer (0), monoScratch.getWritePointer (0), n);
    }
}

const juce::String MasterForgeProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) mf::presets().size()))
        return mf::presets()[(size_t) index].name;
    return {};
}

void MasterForgeProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) mf::presets().size()))
        return;
    currentProgram = index;
    const auto s = mf::presetSettings (index);
    for (int p = 0; p < mf::kNumParams; ++p)
    {
        if (p == mf::pCompare)
            continue;   // a listening switch, not part of the sound
        if (auto* rp = param (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (s[(size_t) p]));
    }
}

void MasterForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.removeChild (state.getChildWithName ("PLUGIN"), nullptr);
    state.appendChild (plug.save(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MasterForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
            const auto plugTree = tree.getChildWithName ("PLUGIN").createCopy();   // invalid in older sessions: none
            tree.removeChild (tree.getChildWithName ("PLUGIN"), nullptr);
            apvts.replaceState (tree);
            plug.restore (plugTree);
        }
}

juce::AudioProcessorEditor* MasterForgeProcessor::createEditor() { return new MasterForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasterForgeProcessor(); }
