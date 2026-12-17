#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::StringArray delayDivisions { "1/2", "1/4", "1/4 dotted", "1/8", "1/8 dotted", "1/16" };
    const float divisionBeats[] { 2.0f, 1.0f, 1.5f, 0.5f, 0.75f, 0.25f };
    const juce::StringArray inputModes { "Mono voice", "Stereo" };
    const juce::StringArray compStyles { "Clean", "Smooth", "Punchy" };
    const juce::StringArray satStyles { "Tape", "Tube" };
    // same lists as PedalForge's harmonizer (PedalParams.h), the engine passes the choice numbers straight through
    const juce::StringArray harmKeys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const juce::StringArray harmScales = juce::StringArray::fromTokens (
        pedal::kParams[pedal::pHmMode].choices, "|", "");
    const juce::StringArray harmIntervals = juce::StringArray::fromTokens (
        pedal::kParams[pedal::pHmV1].choices, "|", "");
    const juce::StringArray followModes { "Key", "Melody", "Chords" };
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
            { "Pop Shine",   { {"hpf", 100}, {"compStyle", 1}, {"compThresh", -24}, {"compRatio", 4}, {"compAttack", 3},
                               {"compRelease", 90}, {"compMakeup", 6}, {"eqMud", -2}, {"eqPresence", 2}, {"eqAir", 4},
                               {"deessThresh", -32}, {"dblAmount", 0.25f}, {"delaySync", 1}, {"delayDiv", 4},
                               {"delayFeedback", 0.25f}, {"delayTone", 6000}, {"delayMix", 0.12f}, {"reverbType", 0},
                               {"reverbSize", 0.55f}, {"reverbDamping", 0.4f}, {"reverbMix", 0.22f}, {"reverbPredelay", 30} } },
            { "Rap Upfront", { {"hpf", 90}, {"compStyle", 2}, {"compThresh", -24}, {"compRatio", 6}, {"compAttack", 2},
                               {"compRelease", 70}, {"compMakeup", 7}, {"satDrive", 0.25f}, {"satStyle", 1}, {"eqMud", -3},
                               {"eqPresence", 3}, {"eqAir", 2}, {"deessThresh", -30}, {"delaySync", 1}, {"delayDiv", 3},
                               {"delayFeedback", 0.15f}, {"delayTone", 4000}, {"delayMix", 0.08f}, {"reverbType", 1},
                               {"reverbSize", 0.3f}, {"reverbDamping", 0.6f}, {"reverbMix", 0.08f} } },
            { "Ballad Hall", { {"hpf", 80}, {"compStyle", 1}, {"compLevel", 0.4f}, {"compThresh", -18}, {"compRatio", 3},
                               {"compAttack", 10}, {"compRelease", 200}, {"compMakeup", 4}, {"eqAir", 3},
                               {"delaySync", 1}, {"delayDiv", 1}, {"delayFeedback", 0.35f}, {"delayTone", 3500},
                               {"delayMix", 0.15f}, {"reverbType", 2}, {"reverbSize", 0.85f}, {"reverbDamping", 0.35f},
                               {"reverbMix", 0.35f}, {"reverbPredelay", 45} } },
            { "Slapback",    { {"hpf", 100}, {"compThresh", -20}, {"compRatio", 4}, {"compAttack", 5}, {"compRelease", 100},
                               {"compMakeup", 5}, {"satDrive", 0.35f}, {"satStyle", 0}, {"delaySync", 0}, {"delayTime", 110},
                               {"delayFeedback", 0.05f}, {"delayTone", 5000}, {"delayMix", 0.25f}, {"reverbType", 1},
                               {"reverbSize", 0.35f}, {"reverbMix", 0.1f} } },
            { "Wide Double", { {"hpf", 100}, {"compStyle", 1}, {"compThresh", -22}, {"compMakeup", 5}, {"eqPresence", 1.5f},
                               {"eqAir", 3}, {"dblAmount", 0.7f}, {"dblWidth", 1}, {"delayMix", 0.1f}, {"reverbType", 0},
                               {"reverbMix", 0.18f} } },
            { "Warm Lo-Fi",  { {"hpf", 160}, {"compStyle", 2}, {"compThresh", -26}, {"compRatio", 6}, {"compMakeup", 6},
                               {"satDrive", 0.6f}, {"satStyle", 0}, {"eqMud", 2}, {"eqPresence", 3}, {"eqPresFreq", 1800},
                               {"eqAir", -5}, {"deessOn", 0}, {"delaySync", 1}, {"delayDiv", 4}, {"delayFeedback", 0.3f},
                               {"delayTone", 2500}, {"delayMix", 0.15f}, {"reverbType", 1}, {"reverbMix", 0.12f} } },
            { "Podcast / Speech", { {"hpf", 90}, {"compStyle", 1}, {"compLevel", 0.5f}, {"compThresh", -20}, {"compRatio", 3},
                               {"compMakeup", 5}, {"eqMud", -3}, {"eqPresence", 2}, {"eqAir", 1.5f}, {"deessThresh", -32},
                               {"delayOn", 0}, {"reverbOn", 0} } },
            { "Hard Tune",   { {"tuneOn", 1}, {"tuneSpeed", 0}, {"compStyle", 2}, {"compThresh", -22}, {"compRatio", 5},
                               {"compMakeup", 6}, {"eqPresence", 2}, {"eqAir", 3}, {"delaySync", 1}, {"delayDiv", 3},
                               {"delayFeedback", 0.2f}, {"delayMix", 0.12f}, {"reverbType", 0}, {"reverbMix", 0.15f} } },
            { "Natural Tune", { {"tuneOn", 1}, {"tuneSpeed", 60}, {"tuneAmount", 0.8f}, {"compStyle", 1}, {"compThresh", -20},
                               {"compMakeup", 5}, {"eqAir", 2}, {"reverbMix", 0.18f} } },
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
    // value texts for the knobs and the host: "6.5 kHz", "-18.0 dB", "120 ms", "4.0:1", unitless ones as "35%"
    auto add = [&p] (const char* id, const char* name, NormalisableRange<float> r, float def, const char* unit = "")
    {
        const String u (unit);
        auto toText = [u] (float v, int)
        {
            if (u == "Hz") return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
            if (u == "dB") return String (v, 1) + " dB";
            if (u == "ms") return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms";
            if (u == ":1") return String (v, 1) + ":1";
            return String (roundToInt (v * 100.0f)) + "%";
        };
        auto fromText = [u] (const String& t)
        {
            const float v = t.getFloatValue();
            if (u == "Hz") return t.containsIgnoreCase ("k") ? v * 1000.0f : v;
            if (u.isEmpty()) return v / 100.0f;
            return v;
        };
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                                                            AudioParameterFloatAttributes().withLabel (unit)
                                                                .withStringFromValueFunction (toText)
                                                                .withValueFromStringFunction (fromText)));
    };

    add ("hpf",          "Low Cut",          range (20.0f, 400.0f, 100.0f), 80.0f, "Hz");

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "tuneOn", 1 }, "Tune On", false));
    add ("tuneSpeed",   "Tune Speed",       range (0.0f, 200.0f, 40.0f), 25.0f, "ms");
    add ("tuneAmount",  "Tune Amount",      NormalisableRange<float> (0.0f, 1.0f), 1.0f);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "tuneFollow", 1 }, "Tune Follow", followModes, 0));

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
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "eqFirst", 1 }, "EQ Before Comp", false));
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
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "deessFirst", 1 }, "De-esser Before Comp", false));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "harmOn", 1 }, "Harmony On", false));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "harmKey", 1 }, "Key", harmKeys, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "harmScale", 1 }, "Scale", harmScales, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "harmV1", 1 }, "Harmony Voice 1", harmIntervals, 9));
    add ("harmV1Level", "Harmony Voice 1 Level", NormalisableRange<float> (0.0f, 1.0f), 0.6f);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "harmV2", 1 }, "Harmony Voice 2", harmIntervals, 0));
    add ("harmV2Level", "Harmony Voice 2 Level", NormalisableRange<float> (0.0f, 1.0f), 0.5f);
    add ("harmWidth",   "Harmony Width",    NormalisableRange<float> (0.0f, 1.0f), 0.6f);
    add ("harmGlide",   "Harmony Glide",    range (0.0f, 200.0f, 50.0f), 30.0f, "ms");

    add ("dblAmount",   "Double",           NormalisableRange<float> (0.0f, 1.0f), 0.0f);
    add ("dblWidth",    "Double Width",     NormalisableRange<float> (0.0f, 1.0f), 0.8f);

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "delayOn", 1 }, "Delay On", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "delaySync", 1 }, "Delay Sync", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "delayDiv", 1 }, "Delay Division", delayDivisions, 1));
    add ("delayTime",     "Delay Time",     range (1.0f, 2000.0f, 300.0f), 250.0f, "ms");
    add ("delayFeedback", "Delay Feedback", NormalisableRange<float> (0.0f, 0.95f), 0.3f);
    add ("delayTone",     "Delay Tone",     range (1000.0f, 20000.0f, 5000.0f), 5000.0f, "Hz");
    add ("delayMix",      "Delay Mix",      NormalisableRange<float> (0.0f, 1.0f), 0.15f);
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "delayIntoReverb", 1 }, "Delay Into Reverb", true));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "reverbOn", 1 }, "Reverb On", true));
    add ("reverbSize",    "Reverb Size",    NormalisableRange<float> (0.0f, 1.0f), 0.6f);
    add ("reverbDamping", "Reverb Damping", NormalisableRange<float> (0.0f, 1.0f), 0.5f);
    add ("reverbWidth",   "Reverb Width",   NormalisableRange<float> (0.0f, 1.0f), 1.0f);
    add ("reverbMix",     "Reverb Mix",     NormalisableRange<float> (0.0f, 1.0f), 0.2f);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "reverbType", 1 }, "Reverb Type", reverbTypes, 0));
    add ("reverbPredelay", "Reverb Pre-delay", range (0.0f, 150.0f, 30.0f), 20.0f, "ms");

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "input", 1 }, "Input", inputModes, 0));
    add ("output",        "Output",         NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, "dB");

    return { p.begin(), p.end() };
}

VoxChainProcessor::VoxChainProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Follow", juce::AudioChannelSet::stereo(), true)),   // sidechain: the track Tune follows (on by default: REAPER may never switch it on)
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    plug.ownName = "VoxChain";
    plug.windowTitle = "VoxChain plug-in";
    plug.beforeText = "Before the vocal chain";
    plug.afterText = "After the vocal chain";
    plug.canHost = wrapperType != wrapperType_LV2;   // LV2 hosts can hang on closing the project (see PluginSlot.h)
    plug.onChange = [this] { setLatencySamples (plug.latencyNow()); };
}

bool VoxChainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        return side.isDisabled() || side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo();
    }
    return true;
}

void VoxChainProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    monoRight.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    engine.prepare (sampleRate);
    plug.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (plug.latencyNow());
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
    p.monoInput = (int) getParam ("input") == 0;
    p.hpf = getParam ("hpf");

    p.tuneOn     = on ("tuneOn");
    p.tuneSpeed  = getParam ("tuneSpeed");
    p.tuneAmount = getParam ("tuneAmount");
    p.tuneFollow = (int) getParam ("tuneFollow");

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
    p.eqFirst    = on ("eqFirst");
    p.eqMud      = getParam ("eqMud");
    p.eqMudFreq  = getParam ("eqMudFreq");
    p.eqPresence = getParam ("eqPresence");
    p.eqPresFreq = getParam ("eqPresFreq");
    p.eqAir      = getParam ("eqAir");

    p.deessOn     = on ("deessOn");
    p.deessListen = on ("deessListen");
    p.deessFirst  = on ("deessFirst");
    p.deessThresh = getParam ("deessThresh");
    p.deessFreq   = getParam ("deessFreq");
    p.deessRange  = getParam ("deessRange");

    p.harmOn      = on ("harmOn");
    p.harmKey     = (int) getParam ("harmKey");
    p.harmScale   = (int) getParam ("harmScale");
    p.harmV1      = (int) getParam ("harmV1");
    p.harmV2      = (int) getParam ("harmV2");
    p.harmV1Level = getParam ("harmV1Level");
    p.harmV2Level = getParam ("harmV2Level");
    p.harmWidth   = getParam ("harmWidth");
    p.harmGlide   = getParam ("harmGlide");

    p.dblAmount = getParam ("dblAmount");
    p.dblWidth  = getParam ("dblWidth");

    p.delayOn       = on ("delayOn");
    p.delayMs       = getDelayTimeMs();
    p.delayFeedback = getParam ("delayFeedback");
    p.delayTone     = getParam ("delayTone");
    p.delayMix      = getParam ("delayMix");
    p.delayIntoReverb = on ("delayIntoReverb");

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
    auto main = getBusBuffer (buffer, false, 0);   // main output (shares channels with the main input)
    if (main.getNumChannels() == 0 || numSamples == 0)
        return;

    // the track to follow (sidechain), if the host connected one
    const float* sideL = nullptr;
    const float* sideR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto side = getBusBuffer (buffer, true, 1);
        if (side.getNumChannels() > 0) sideL = side.getReadPointer (0);
        if (side.getNumChannels() > 1) sideR = side.getReadPointer (1);
    }

    const auto params = currentParams();
    float* L = main.getWritePointer (0);
    const bool plugAfter = plug.after.load();
    if (main.getNumChannels() > 1)
    {
        float* R = main.getWritePointer (1);
        if (! plugAfter) plug.process (L, R, numSamples);
        engine.process (L, R, numSamples, params, sideL, sideR);
        if (plugAfter) plug.process (L, R, numSamples);
        return;
    }

    // mono track: run the stereo chain and fold it back (reverb and doubler keep their body)
    for (int start = 0; start < numSamples; start += (int) monoRight.size())
    {
        const int n = juce::jmin ((int) monoRight.size(), numSamples - start);
        std::copy (L + start, L + start + n, monoRight.data());
        if (! plugAfter) plug.process (L + start, monoRight.data(), n);
        engine.process (L + start, monoRight.data(), n, params,
                        sideL != nullptr ? sideL + start : nullptr, sideR != nullptr ? sideR + start : nullptr);
        if (plugAfter) plug.process (L + start, monoRight.data(), n);
        for (int i = 0; i < n; ++i)
            L[start + i] = 0.5f * (L[start + i] + monoRight[(size_t) i]);
    }
}

int VoxChainProcessor::numPresets() { return (int) presets().size(); }

juce::String VoxChainProcessor::presetName (int index)
{
    if (juce::isPositiveAndBelow (index, numPresets()))
        return presets()[(size_t) index].name;
    return {};
}

void VoxChainProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets()))
        return;
    apvts.state.setProperty ("preset", index, nullptr);

    std::map<juce::String, float> target;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            target[rp->getParameterID()] = rp->getDefaultValue();
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            target[rp->getParameterID()] = rp->convertTo0to1 (value);

    // one gesture per knob, as if turned by hand: the host records it (undo, automation) and keeps its copy in step
    for (auto& [id, norm] : target)
        if (auto* rp = apvts.getParameter (id))
            if (std::abs (rp->getValue() - norm) > 1.0e-6f)
            {
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (norm);
                rp->endChangeGesture();
            }
}

void VoxChainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("PLUGIN"), nullptr);
    state.appendChild (plug.save(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VoxChainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const auto plugTree = tree.getChildWithName ("PLUGIN").createCopy();   // invalid in older sessions: none
            tree.removeChild (tree.getChildWithName ("PLUGIN"), nullptr);
            apvts.replaceState (tree);
            plug.restore (plugTree);
        }
}

juce::AudioProcessorEditor* VoxChainProcessor::createEditor() { return new VoxChainEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoxChainProcessor(); }
