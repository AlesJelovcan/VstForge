#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::StringArray delayDivisions { "1/2", "1/4", "1/4 dotted", "1/8", "1/8 dotted", "1/16" };
    const float divisionBeats[] { 2.0f, 1.0f, 1.5f, 0.5f, 0.75f, 0.25f };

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
    sr = sampleRate;
    const auto numCh = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, numCh };

    hpf.prepare (spec);
    hpf.reset();
    lastHpfFreq = -1.0f;

    compressor.prepare (spec);
    makeup.prepare (spec);
    makeup.setRampDurationSeconds (0.05);

    delayLine.setMaximumDelayInSamples ((int) (sampleRate * 2.1) + 8);
    delayLine.prepare (spec);
    delayLine.reset();
    fbLowpassState[0] = fbLowpassState[1] = 0.0f;

    delaySamples.reset (sampleRate, 0.08);
    delayMix.reset (sampleRate, 0.05);
    delayFeedback.reset (sampleRate, 0.05);
    delaySamples.setCurrentAndTargetValue (getDelayTimeMs() * 0.001f * (float) sampleRate);
    delayMix.setCurrentAndTargetValue (getParam ("delayMix"));
    delayFeedback.setCurrentAndTargetValue (getParam ("delayFeedback"));

    reverb.prepare (spec);
    reverb.reset();

    outputGain.prepare (spec);
    outputGain.setRampDurationSeconds (0.05);

    updateDsp();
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

void VoxChainProcessor::updateDsp()
{
    const float hpfFreq = getParam ("hpf");
    if (std::abs (hpfFreq - lastHpfFreq) > 0.01f)
    {
        *hpf.state = *IIRCoefs::makeHighPass (sr, hpfFreq, 0.707f);
        lastHpfFreq = hpfFreq;
    }

    compressor.setThreshold (getParam ("compThresh"));
    compressor.setRatio (getParam ("compRatio"));
    compressor.setAttack (getParam ("compAttack"));
    compressor.setRelease (getParam ("compRelease"));
    makeup.setGainDecibels (getParam ("compMakeup"));

    delaySamples.setTargetValue (juce::jlimit (1.0f, (float) (sr * 2.0), getDelayTimeMs() * 0.001f * (float) sr));
    delayMix.setTargetValue (getParam ("delayMix"));
    delayFeedback.setTargetValue (getParam ("delayFeedback"));

    // Send-style reverb: dry stays mostly intact, wet is blended in
    const float mix = getParam ("reverbMix");
    juce::dsp::Reverb::Parameters rp;
    rp.roomSize   = getParam ("reverbSize");
    rp.damping    = getParam ("reverbDamping");
    rp.width      = getParam ("reverbWidth");
    rp.wetLevel   = mix * 0.5f;
    rp.dryLevel   = 1.0f - mix * 0.4f;
    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);

    outputGain.setGainDecibels (getParam ("output"));
}

void VoxChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    updateDsp();

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // 1. Low cut (removes rumble and mic handling noise)
    hpf.process (ctx);

    // 2. Compressor + makeup gain
    if (getParam ("compOn") > 0.5f)
    {
        compressor.process (ctx);
        makeup.process (ctx);
    }

    // 3. Delay with a darkening filter in the feedback path
    if (getParam ("delayOn") > 0.5f)
    {
        const float a = std::exp (-juce::MathConstants<float>::twoPi * getParam ("delayTone") / (float) sr);
        for (int i = 0; i < numSamples; ++i)
        {
            const float d  = delaySamples.getNextValue();
            const float fb = delayFeedback.getNextValue();
            const float mx = delayMix.getNextValue();
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* data = buffer.getWritePointer (ch);
                const float dry = data[i];
                float wet = delayLine.popSample (ch, d);
                wet = (1.0f - a) * wet + a * fbLowpassState[ch];
                fbLowpassState[ch] = wet;
                delayLine.pushSample (ch, dry + wet * fb);
                data[i] = dry + wet * mx;
            }
        }
    }
    else
    {
        // keep smoothers current so re-enabling doesn't jump
        delaySamples.skip (numSamples);
        delayMix.skip (numSamples);
        delayFeedback.skip (numSamples);
    }

    // 4. Reverb
    if (getParam ("reverbOn") > 0.5f)
        reverb.process (ctx);

    // 5. Output
    outputGain.process (ctx);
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
