#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout PercForgeProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    for (int pad = 0; pad < perc::kNumPads; ++pad)
    {
        const auto defaults = perc::kitPad (0, pad);
        const String prefix = "Pad " + String (pad + 1) + " ";

        for (int f = 0; f < perc::kNumSpecs; ++f)
        {
            const auto& s = perc::kSpecs[f];
            const ParameterID id { paramId (pad, f), 1 };
            const String name = prefix + s.name;
            const float def = perc::getField (defaults, f);
            const String sid (s.id);

            if (s.isInt)
            {
                AudioParameterIntAttributes attr;
                if (sid == "note")
                    attr = attr.withStringFromValueFunction ([] (int v, int) { return MidiMessage::getMidiNoteName (v, true, true, 3) + " (" + String (v) + ")"; });
                else if (sid == "choke")
                    attr = attr.withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("Off") : "Group " + String (v); });
                else if (sid == "material")
                    attr = attr.withStringFromValueFunction ([] (int v, int) { return String (perc::materialName (v)); });
                else if (sid == "reverse")
                    attr = attr.withStringFromValueFunction ([] (int v, int) { return v ? String ("On") : String ("Off"); });

                params.push_back (std::make_unique<AudioParameterInt> (id, name, (int) s.min, (int) s.max,
                                                                       (int) std::lround (def), attr));
            }
            else
            {
                NormalisableRange<float> range (s.min, s.max);
                if (s.centre > 0.0f)
                    range.setSkewForCentre (s.centre);
                params.push_back (std::make_unique<AudioParameterFloat> (id, name, range, def,
                                                                         AudioParameterFloatAttributes().withLabel (s.unit)));
            }
        }
    }

    auto global = [&params] (const char* id, const char* name, float lo, float hi, float def, const char* unit)
    {
        params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                                 NormalisableRange<float> (lo, hi), def,
                                                                 AudioParameterFloatAttributes().withLabel (unit)));
    };
    const auto& k0 = perc::kits()[0];
    global ("spaceSize",  "Space Size",  0.0f, 1.0f, k0.spaceSize,  "");
    global ("spaceDark",  "Space Dark",  0.0f, 1.0f, k0.spaceDark,  "");
    global ("spaceLevel", "Space Level", 0.0f, 1.0f, k0.spaceLevel, "");
    global ("master",     "Master",    -36.0f, 6.0f, -9.0f, "dB");

    return { params.begin(), params.end() };
}

PercForgeProcessor::PercForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int pad = 0; pad < perc::kNumPads; ++pad)
        for (int f = 0; f < perc::kNumSpecs; ++f)
            raw[pad][f] = apvts.getRawParameterValue (paramId (pad, f));
    spaceSizeRaw  = apvts.getRawParameterValue ("spaceSize");
    spaceDarkRaw  = apvts.getRawParameterValue ("spaceDark");
    spaceLevelRaw = apvts.getRawParameterValue ("spaceLevel");
    masterRaw     = apvts.getRawParameterValue ("master");

    for (int pad = 0; pad < perc::kNumPads; ++pad)
        setPadName (pad, perc::kits()[0].slots[pad].sound);

    formatManager.registerBasicFormats();
    startTimerHz (20);
}

PercForgeProcessor::~PercForgeProcessor()
{
    stopTimer();
    for (auto& s : engine.sampleSets)
        s.store (nullptr);
}

bool PercForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void PercForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    scratch.setSize (2, juce::jmax (1, samplesPerBlock));
    masterGain.reset (sampleRate, 0.05);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (masterRaw->load()));
}

void PercForgeProcessor::syncParams()
{
    for (int pad = 0; pad < perc::kNumPads; ++pad)
        for (int f = 0; f < perc::kNumSpecs; ++f)
            perc::setField (engine.pads[(size_t) pad], f, raw[pad][f]->load());
    engine.spaceSize  = spaceSizeRaw->load();
    engine.spaceDark  = spaceDarkRaw->load();
    engine.spaceLevel = spaceLevelRaw->load();
}

void PercForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    if (scratch.getNumSamples() < numSamples)
        scratch.setSize (2, numSamples, false, false, true);
    scratch.clear();

    syncParams();

    for (int pad = 0; pad < perc::kNumPads; ++pad)
        if (const float v = pendingAudition[(size_t) pad].exchange (0.0f); v > 0.0f)
            engine.triggerPad (pad, v);

    float* L = scratch.getWritePointer (0);
    float* R = scratch.getWritePointer (1);

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int when = juce::jlimit (0, numSamples, meta.samplePosition);
        if (when > pos)
        {
            engine.render (L + pos, R + pos, when - pos);
            pos = when;
        }
        if (msg.isController() && msg.getControllerNumber() == 4)   // hi-hat pedal
            engine.hatPedal = (float) msg.getControllerValue() / 127.0f;
        if (msg.isNoteOn())
        {
            int lp = learnPad.load();
            if (lp >= 0 && learnPad.compare_exchange_strong (lp, -1))
                learnedNote.store ((lp << 8) | msg.getNoteNumber());
            engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        }
    }
    if (pos < numSamples)
        engine.render (L + pos, R + pos, numSamples - pos);

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (masterRaw->load()));
    const bool stereo = buffer.getNumChannels() > 1;
    float* outL = buffer.getWritePointer (0);
    float* outR = stereo ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = masterGain.getNextValue();
        const float l = std::tanh (L[i] * g);
        const float r = std::tanh (R[i] * g);
        if (stereo) { outL[i] = l; outR[i] = r; }
        else        { outL[i] = 0.5f * (l + r); }
    }
}

// ------------------------------------------------------------------ message-thread housekeeping

void PercForgeProcessor::timerCallback()
{
    // finish MIDI learn
    const int learned = learnedNote.exchange (-1);
    if (learned >= 0)
    {
        const int pad = learned >> 8, note = learned & 0x7f;
        if (auto* p = apvts.getParameter (paramId (pad, perc::fieldIndex ("note"))))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) note));
    }

    // free replaced sample sets once no voice can still be playing them
    const auto now = juce::Time::getMillisecondCounter();
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [now] (const auto& e) { return now - e.second > 150000; }),
                     graveyard.end());
}

// ------------------------------------------------------------------ pads, kits, crafting

juce::String PercForgeProcessor::getPadName (int pad) const
{
    return apvts.state.getProperty ("padName" + juce::String (pad), "Pad " + juce::String (pad + 1)).toString();
}

void PercForgeProcessor::setPadName (int pad, const juce::String& name)
{
    apvts.state.setProperty ("padName" + juce::String (pad), name, nullptr);
}

void PercForgeProcessor::applyPad (int pad, const perc::PadParams& prm, bool includeTriggerAndSample)
{
    for (int f = 0; f < perc::kNumSpecs; ++f)
    {
        if (! perc::kSpecs[f].fromTemplate && ! includeTriggerAndSample)
            continue;
        if (auto* p = apvts.getParameter (paramId (pad, f)))
            p->setValueNotifyingHost (p->convertTo0to1 (perc::getField (prm, f)));
    }
}

const juce::String PercForgeProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms()))
        return perc::kits()[(size_t) index].name;
    return {};
}

void PercForgeProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;
    currentKit = index;
    for (int pad = 0; pad < perc::kNumPads; ++pad)
    {
        const auto prm = perc::kitPad (index, pad);
        applyPad (pad, prm, false);
        for (const char* id : { "note", "choke" })
        {
            const int f = perc::fieldIndex (id);
            if (auto* p = apvts.getParameter (paramId (pad, f)))
                p->setValueNotifyingHost (p->convertTo0to1 (perc::getField (prm, f)));
        }
        setPadName (pad, perc::kits()[(size_t) index].slots[pad].sound);
    }

    // each kit brings its own room
    const auto& kit = perc::kits()[(size_t) index];
    for (auto [id, v] : { std::pair<const char*, float> { "spaceSize", kit.spaceSize },
                          std::pair<const char*, float> { "spaceDark", kit.spaceDark },
                          std::pair<const char*, float> { "spaceLevel", kit.spaceLevel } })
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void PercForgeProcessor::loadSoundIntoPad (int pad, int templateIndex)
{
    const auto& t = perc::templates()[(size_t) templateIndex];
    applyPad (pad, t.params, false);
    setPadName (pad, t.name);
}

void PercForgeProcessor::mutatePad (int pad, float amount)
{
    for (int f = 0; f < perc::kNumSpecs; ++f)
    {
        const juce::String id (perc::kSpecs[f].id);
        if (! perc::kSpecs[f].fromTemplate || id == "level")
            continue;
        if (auto* p = apvts.getParameter (paramId (pad, f)))
        {
            const float v = p->getValue() + (random.nextFloat() * 2.0f - 1.0f) * amount;
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
        }
    }
    auto name = getPadName (pad);
    if (! name.endsWithChar ('*'))
        setPadName (pad, name + "*");
}

void PercForgeProcessor::randomizePad (int pad)
{
    const int t = random.nextInt ((int) perc::templates().size());
    loadSoundIntoPad (pad, t);
    mutatePad (pad, 0.3f);
}

void PercForgeProcessor::copyPad (int pad)
{
    for (int f = 0; f < perc::kNumSpecs; ++f)
        if (auto* p = apvts.getParameter (paramId (pad, f)))
            clipboard.values[(size_t) f] = p->getValue();
    clipboard.name = getPadName (pad);
    clipboard.samples = sampleModel[(size_t) pad];
    clipboard.valid = true;
}

void PercForgeProcessor::pastePad (int pad)
{
    if (! clipboard.valid)
        return;
    for (int f = 0; f < perc::kNumSpecs; ++f)
    {
        const juce::String id (perc::kSpecs[f].id);
        if (id == "note" || id == "choke")
            continue;
        if (auto* p = apvts.getParameter (paramId (pad, f)))
            p->setValueNotifyingHost (clipboard.values[(size_t) f]);
    }
    setPadName (pad, clipboard.name);
    sampleModel[(size_t) pad] = clipboard.samples;
    publishSamples (pad);
}

// ------------------------------------------------------------------ samples

std::shared_ptr<const perc::Sample> PercForgeProcessor::loadFile (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (f));
    if (reader == nullptr)
    {
        error << f.getFileName() << ": not a supported audio file\n";
        return nullptr;
    }

    const auto maxSamples = (juce::int64) (reader->sampleRate * 30.0);   // 30 s cap per file
    const int length = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    if (length <= 1)
    {
        error << f.getFileName() << ": file is empty\n";
        return nullptr;
    }

    const int channels = (int) juce::jmax (1u, reader->numChannels);
    juce::AudioBuffer<float> buf (channels, length);
    reader->read (&buf, 0, length, 0, true, true);

    auto s = std::make_shared<perc::Sample>();
    s->sampleRate = reader->sampleRate;
    s->data.resize ((size_t) length);
    for (int i = 0; i < length; ++i)
    {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c)
            sum += buf.getSample (c, i);
        s->data[(size_t) i] = sum / (float) channels;
    }
    return s;
}

juce::String PercForgeProcessor::addSamples (int pad, int bucket, const juce::Array<juce::File>& files)
{
    juce::String error;
    auto& b = sampleModel[(size_t) pad][(size_t) bucket];
    for (const auto& f : files)
        if (auto s = loadFile (f, error))
            b.push_back ({ f, s });
    publishSamples (pad);
    return error.trim();
}

void PercForgeProcessor::clearBucket (int pad, int bucket)
{
    sampleModel[(size_t) pad][(size_t) bucket].clear();
    publishSamples (pad);
}

juce::StringArray PercForgeProcessor::getBucketFileNames (int pad, int bucket) const
{
    juce::StringArray names;
    for (const auto& s : sampleModel[(size_t) pad][(size_t) bucket])
        names.add (s.file.getFileNameWithoutExtension());
    return names;
}

bool PercForgeProcessor::padHasSamples (int pad) const
{
    for (const auto& b : sampleModel[(size_t) pad])
        if (! b.empty()) return true;
    return false;
}

void PercForgeProcessor::publishSamples (int pad)
{
    auto set = std::make_shared<perc::SampleSet>();
    for (int b = 0; b < perc::kNumBuckets; ++b)
        for (const auto& s : sampleModel[(size_t) pad][(size_t) b])
            set->buckets[(size_t) b].push_back (s.data);

    engine.sampleSets[(size_t) pad].store (set->empty() ? nullptr : set.get());
    if (liveSets[(size_t) pad] != nullptr)
        graveyard.push_back ({ liveSets[(size_t) pad], juce::Time::getMillisecondCounter() });
    liveSets[(size_t) pad] = set;
}

// ------------------------------------------------------------------ state

void PercForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);

    juce::ValueTree samples ("SAMPLES");
    for (int pad = 0; pad < perc::kNumPads; ++pad)
        for (int b = 0; b < perc::kNumBuckets; ++b)
            for (const auto& s : sampleModel[(size_t) pad][(size_t) b])
            {
                juce::ValueTree e ("S");
                e.setProperty ("pad", pad, nullptr);
                e.setProperty ("bucket", b, nullptr);
                e.setProperty ("path", s.file.getFullPathName(), nullptr);
                samples.appendChild (e, nullptr);
            }
    state.appendChild (samples, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PercForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    const auto samples = tree.getChildWithName ("SAMPLES").createCopy();
    tree.removeChild (tree.getChildWithName ("SAMPLES"), nullptr);
    apvts.replaceState (tree);

    for (auto& pad : sampleModel)
        for (auto& b : pad)
            b.clear();

    juce::String ignored;
    for (const auto& e : samples)
    {
        const int pad = e.getProperty ("pad");
        const int b = e.getProperty ("bucket");
        const juce::File f (e.getProperty ("path").toString());
        if (juce::isPositiveAndBelow (pad, perc::kNumPads) && juce::isPositiveAndBelow (b, perc::kNumBuckets) && f.existsAsFile())
            if (auto s = loadFile (f, ignored))
                sampleModel[(size_t) pad][(size_t) b].push_back ({ f, s });
    }
    for (int pad = 0; pad < perc::kNumPads; ++pad)
        publishSamples (pad);
}

juce::AudioProcessorEditor* PercForgeProcessor::createEditor() { return new PercForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PercForgeProcessor(); }
