#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::StringArray delayDivisions { "1/2", "1/4", "1/4 dotted", "1/8", "1/8 dotted", "1/16" };
    const float divisionBeats[] { 2.0f, 1.0f, 1.5f, 0.5f, 0.75f, 0.25f };
    const juce::StringArray compStyles { "Clean", "Smooth", "Punchy" };
    const juce::StringArray satStyles { "Tape", "Tube" };
    const juce::StringArray reverbTypes { "Plate", "Room", "Hall", "Chamber" };

    struct Preset
    {
        const char* name;
        std::vector<std::pair<const char*, float>> values;
    };

    // Each preset only lists values; anything not listed keeps the default.
    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> p {
            { "Default Vocal", {} },
            { "Pop Shine",   { {"hpf", 100}, {"compThresh", -22}, {"compRatio", 4}, {"compAttack", 3}, {"compRelease", 90},
                               {"compMakeup", 6}, {"delaySync", 1}, {"delayDiv", 4}, {"delayFeedback", 0.25f},
                               {"delayTone", 6000}, {"delayMix", 0.12f}, {"reverbSize", 0.55f}, {"reverbDamping", 0.4f},
                               {"reverbMix", 0.22f} } },
            { "Rap Upfront", { {"hpf", 90}, {"compThresh", -24}, {"compRatio", 6}, {"compAttack", 2}, {"compRelease", 70},
                               {"compMakeup", 7}, {"delaySync", 1}, {"delayDiv", 3}, {"delayFeedback", 0.15f},
                               {"delayTone", 4000}, {"delayMix", 0.08f}, {"reverbSize", 0.3f}, {"reverbDamping", 0.6f},
                               {"reverbMix", 0.08f} } },
            { "Ballad Hall", { {"hpf", 80}, {"compThresh", -18}, {"compRatio", 3}, {"compAttack", 10}, {"compRelease", 200},
                               {"compMakeup", 4}, {"delaySync", 1}, {"delayDiv", 1}, {"delayFeedback", 0.35f},
                               {"delayTone", 3500}, {"delayMix", 0.15f}, {"reverbSize", 0.85f}, {"reverbDamping", 0.35f},
                               {"reverbMix", 0.35f} } },
            { "Slapback",    { {"hpf", 100}, {"compThresh", -20}, {"compRatio", 4}, {"compAttack", 5}, {"compRelease", 100},
                               {"compMakeup", 5}, {"delaySync", 0}, {"delayTime", 110}, {"delayFeedback", 0.05f},
                               {"delayTone", 5000}, {"delayMix", 0.25f}, {"reverbSize", 0.35f}, {"reverbMix", 0.1f} } },
            { "Dry + Comp",  { {"compOn", 1}, {"delayOn", 0}, {"reverbOn", 0} } },
        };
        return p;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout VoxChainProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto range = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    };
    auto add = [&p] (const char* id, const char* name, NormalisableRange<float> r, float def, const char* unit = "")
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                                                            AudioParameterFloatAttributes().withLabel (unit)));
    };

    add ("hpf",          "Low Cut",          range (20.0f, 400.0f, 100.0f), 80.0f, "Hz");

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "compOn", 1 }, "Comp On", true));
    add ("compThresh",   "Comp Threshold",   NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -18.0f, "dB");
    add ("compRatio",    "Comp Ratio",       range (1.0f, 20.0f, 4.0f), 4.0f, ":1");
    add ("compAttack",   "Comp Attack",      range (0.1f, 100.0f, 10.0f), 5.0f, "ms");
    add ("compRelease",  "Comp Release",     range (10.0f, 1000.0f, 150.0f), 120.0f, "ms");
    add ("compMakeup",   "Comp Makeup",      NormalisableRange<float> (0.0f, 24.0f, 0.1f), 4.0f, "dB");
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "compStyle", 1 }, "Comp Style", compStyles, 0));
    add ("compLevel",    "Leveler",          NormalisableRange<float> (0.0f, 1.0f), 0.0f);
    add ("compMix",      "Comp Mix",         NormalisableRange<float> (0.0f, 1.0f), 1.0f);

    add ("satDrive",    "Warmth",           NormalisableRange<float> (0.0f, 1.0f), 0.0f);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "satStyle", 1 }, "Warmth Style", satStyles, 0));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "eqOn", 1 }, "EQ On", true));
    add ("eqMud",       "EQ Mud",           NormalisableRange<float> (-12.0f, 6.0f, 0.1f), 0.0f, "dB");
    add ("eqMudFreq",   "EQ Mud Freq",      range (120.0f, 800.0f, 300.0f), 300.0f, "Hz");
    add ("eqPresence",  "EQ Presence",      NormalisableRange<float> (-6.0f, 12.0f, 0.1f), 0.0f, "dB");
    add ("eqPresFreq",  "EQ Presence Freq", range (1000.0f, 8000.0f, 3000.0f), 3000.0f, "Hz");
    add ("eqAir",       "EQ Air",           NormalisableRange<float> (-6.0f, 12.0f, 0.1f), 0.0f, "dB");

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "deessOn", 1 }, "De-esser On", true));
    add ("deessThresh", "De-esser Threshold", NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -30.0f, "dB");
    add ("deessFreq",   "De-esser Freq",      range (3000.0f, 12000.0f, 6500.0f), 6500.0f, "Hz");
    add ("deessRange",  "De-esser Range",     NormalisableRange<float> (0.0f, 20.0f, 0.1f), 10.0f, "dB");
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "deessListen", 1 }, "De-esser Listen", false));

    add ("dblAmount",   "Double",           NormalisableRange<float> (0.0f, 1.0f), 0.0f);
    add ("dblWidth",    "Double Width",     NormalisableRange<float> (0.0f, 1.0f), 0.8f);

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "delayOn", 1 }, "Delay On", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "delaySync", 1 }, "Delay Sync", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "delayDiv", 1 }, "Delay Division", delayDivisions, 1));
    add ("delayTime",     "Delay Time",     range (1.0f, 2000.0f, 300.0f), 250.0f, "ms");
    add ("delayFeedback", "Delay Feedback", NormalisableRange<float> (0.0f, 0.95f), 0.3f);
    add ("delayTone",     "Delay Tone",     range (1000.0f, 20000.0f, 5000.0f), 5000.0f, "Hz");
    add ("delayMix",      "Delay Mix",      NormalisableRange<float> (0.0f, 1.0f), 0.15f);

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "reverbOn", 1 }, "Reverb On", true));
    add ("reverbSize",    "Reverb Size",    NormalisableRange<float> (0.0f, 1.0f), 0.6f);
    add ("reverbDamping", "Reverb Damping", NormalisableRange<float> (0.0f, 1.0f), 0.5f);
    add ("reverbWidth",   "Reverb Width",   NormalisableRange<float> (0.0f, 1.0f), 1.0f);
    add ("reverbMix",     "Reverb Mix",     NormalisableRange<float> (0.0f, 1.0f), 0.2f);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "reverbType", 1 }, "Reverb Type", reverbTypes, 0));
    add ("reverbPredelay", "Reverb Pre-delay", range (0.0f, 150.0f, 30.0f), 20.0f, "ms");

    add ("output",        "Output",         NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, "dB");

    return { p.begin(), p.end() };
}

VoxChainProcessor::VoxChainProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

bool VoxChainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void VoxChainProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    monoRight.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    engine.prepare (sampleRate);
}

float VoxChainProcessor::getDelayTimeMs()
{
    if (getParam ("delaySync") < 0.5f)
        return getParam ("delayTime");

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 20.0)
                    bpm = *hostBpm;

    const int div = juce::jlimit (0, 5, (int) getParam ("delayDiv"));
    return juce::jmin (2000.0f, (float) (60000.0 / bpm) * divisionBeats[div]);
}

vox::Params VoxChainProcessor::currentParams()
{
    auto on = [this] (const char* id) { return getParam (id) > 0.5f; };
    vox::Params p;
    p.hpf = getParam ("hpf");

    p.compOn      = on ("compOn");
    p.compThresh  = getParam ("compThresh");
    p.compRatio   = getParam ("compRatio");
    p.compAttack  = getParam ("compAttack");
    p.compRelease = getParam ("compRelease");
    p.compMakeup  = getParam ("compMakeup");
    p.compStyle   = (int) getParam ("compStyle");
    p.compLevel   = getParam ("compLevel");
    p.compMix     = getParam ("compMix");

    p.satDrive = getParam ("satDrive");
    p.satStyle = (int) getParam ("satStyle");

    p.eqOn       = on ("eqOn");
    p.eqMud      = getParam ("eqMud");
    p.eqMudFreq  = getParam ("eqMudFreq");
    p.eqPresence = getParam ("eqPresence");
    p.eqPresFreq = getParam ("eqPresFreq");
    p.eqAir      = getParam ("eqAir");

    p.deessOn     = on ("deessOn");
    p.deessListen = on ("deessListen");
    p.deessThresh = getParam ("deessThresh");
    p.deessFreq   = getParam ("deessFreq");
    p.deessRange  = getParam ("deessRange");

    p.dblAmount = getParam ("dblAmount");
    p.dblWidth  = getParam ("dblWidth");

    p.delayOn       = on ("delayOn");
    p.delayMs       = getDelayTimeMs();
    p.delayFeedback = getParam ("delayFeedback");
    p.delayTone     = getParam ("delayTone");
    p.delayMix      = getParam ("delayMix");

    p.reverbOn       = on ("reverbOn");
    p.reverbType     = (int) getParam ("reverbType");
    p.reverbSize     = getParam ("reverbSize");
    p.reverbDamping  = getParam ("reverbDamping");
    p.reverbWidth    = getParam ("reverbWidth");
    p.reverbMix      = getParam ("reverbMix");
    p.reverbPredelay = getParam ("reverbPredelay");

    p.outputDb = getParam ("output");
    return p;
}

void VoxChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (buffer.getNumChannels() == 0 || numSamples == 0)
        return;

    const auto params = currentParams();
    float* L = buffer.getWritePointer (0);
    if (buffer.getNumChannels() > 1)
    {
        engine.process (L, buffer.getWritePointer (1), numSamples, params);
        return;
    }

    // mono track: run the stereo chain and fold it back (reverb and doubler keep their body)
    for (int start = 0; start < numSamples; start += (int) monoRight.size())
    {
        const int n = juce::jmin ((int) monoRight.size(), numSamples - start);
        std::copy (L + start, L + start + n, monoRight.data());
        engine.process (L + start, monoRight.data(), n, params);
        for (int i = 0; i < n; ++i)
            L[start + i] = 0.5f * (L[start + i] + monoRight[(size_t) i]);
    }
}

int VoxChainProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String VoxChainProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) presets().size()))
        return presets()[(size_t) index].name;
    return {};
}

void VoxChainProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;

    // Reset everything to defaults, then apply the preset's values
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

void VoxChainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VoxChainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* VoxChainProcessor::createEditor() { return new VoxChainEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoxChainProcessor(); }
