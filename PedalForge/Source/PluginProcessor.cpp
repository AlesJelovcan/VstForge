#include "PluginProcessor.h"
#include "PluginEditor.h"

// ------------------------------------------------------------------ text for a parameter value ("380 ms", "Tape")
static juce::String valueText (const pedal::ParamSpec& s, float v)
{
    if (s.kind == pedal::kChoice)
    {
        const auto list = juce::StringArray::fromTokens (s.choices, "|", "");
        return list[juce::jlimit (0, list.size() - 1, (int) std::lround (v))];
    }
    if (s.kind == pedal::kBool) return v > 0.5f ? "On" : "Off";
    const juce::String unit (s.unit);
    // sensible precision: 380 ms, 2.5 kHz-ish values, -6.0 dB, 0.35
    const int dec = unit == "ms" || unit == "ct" || (unit == "Hz" && s.max > 100.0f) ? 0 : unit == "dB" || unit == "st" ? 1 : 2;
    return juce::String (v, dec) + (unit.isNotEmpty() ? " " + unit : juce::String());
}

// ------------------------------------------------------------------ SlotParam

SlotParam::SlotParam (int s, int k, const std::atomic<int>& t)
    : juce::RangedAudioParameter (juce::ParameterID { PedalForgeProcessor::slotParamId (s, k), 1 }, PedalForgeProcessor::slotParamId (s, k)),
      slot (s), knob (k), type (t)
{
}

int SlotParam::spec() const
{
    const int t = type.load();
    if (t < 0 || t >= pedal::kNumModules) return -1;
    if (knob < 0) return pedal::kOnParam[t];
    const auto& tk = pedal::typeKnobs()[(size_t) t];
    return knob < tk.count ? tk.param[knob] : -1;
}

float SlotParam::getDefaultValue() const
{
    const int sp = spec();
    if (sp < 0) return 0.0f;
    if (knob < 0) return 1.0f;   // a pedal you put on the board is on
    return pedal::toNorm (pedal::kParams[sp], pedal::kParams[sp].def);
}

juce::String SlotParam::getName (int maximumStringLength) const
{
    const int t = type.load(), sp = spec();
    juce::String n = "P" + juce::String (slot + 1) + " ";
    if (t < 0 || t >= pedal::kNumModules) n << "(empty) " << (knob < 0 ? juce::String ("On") : juce::String (knob + 1));
    else if (knob < 0) n << pedal::kModules[t].name << " On";
    else if (sp < 0) n << pedal::kModules[t].name << " (unused " << (knob + 1) << ")";
    else n << pedal::kModules[t].name << " " << pedal::kParams[sp].name;
    return maximumStringLength > 0 ? n.substring (0, maximumStringLength) : n;
}

juce::String SlotParam::getText (float v, int) const
{
    const int sp = spec();
    if (sp < 0) return "-";
    if (knob < 0) return v > 0.5f ? "On" : "Off";
    return valueText (pedal::kParams[sp], pedal::fromNorm (pedal::kParams[sp], v));
}

float SlotParam::getValueForText (const juce::String& text) const
{
    const int sp = spec();
    if (sp < 0) return 0.0f;
    const auto& s = pedal::kParams[sp];
    if (knob < 0 || s.kind == pedal::kBool)
        return text.trim().equalsIgnoreCase ("on") || text.getFloatValue() > 0.5f ? 1.0f : 0.0f;
    if (s.kind == pedal::kChoice)
    {
        const auto list = juce::StringArray::fromTokens (s.choices, "|", "");
        const int i = list.indexOf (text.trim(), true);
        return pedal::toNorm (s, (float) (i >= 0 ? i : text.getIntValue()));
    }
    return pedal::toNorm (s, text.getFloatValue());
}

// ------------------------------------------------------------------ parameters

static std::unique_ptr<juce::RangedAudioParameter> makeParam (const juce::String& id, const juce::String& name, const pedal::ParamSpec& s)
{
    using namespace juce;
    const ParameterID pid { id, 1 };
    switch (s.kind)
    {
        case pedal::kBool:
            return std::make_unique<AudioParameterBool> (pid, name, s.def > 0.5f);
        case pedal::kChoice:
            return std::make_unique<AudioParameterChoice> (pid, name, StringArray::fromTokens (s.choices, "|", ""), (int) s.def);
        case pedal::kFloat:
        default:
        {
            NormalisableRange<float> range (s.min, s.max);
            if (s.centre > 0.0f) range.setSkewForCentre (s.centre);
            // plain text with the unit ("-6.0 dB", "500 Hz"); JUCE's default shows 7 decimals
            const auto* spec = &s;
            return std::make_unique<AudioParameterFloat> (pid, name, range, s.def, AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([spec] (float v, int) { return valueText (*spec, v); }));
        }
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout PedalForgeProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    // global controls keep their ids from the first version (saved projects and automation use them)
    for (int i = 0; i < pedal::kNumParams; ++i)
        if (pedal::kParams[i].module == -1)
            params.push_back (makeParam (pedal::kParams[i].id, pedal::kParams[i].name, pedal::kParams[i]));
    params.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tuner", 1 }, "Tuner", false));
    // pedal slots: on switch + generic knobs
    for (int s = 0; s < pedal::kMaxSlots; ++s)
        for (int k = -1; k < pedal::kSlotKnobs; ++k)
            params.push_back (std::make_unique<SlotParam> (s, k, slotTypes[(size_t) s]));
    // splits: the same controls for each
    for (int j = 0; j < pedal::kMaxSplits; ++j)
        for (int k = 0; k < pedal::kSplitParams; ++k)
        {
            const auto& s = pedal::kParams[pedal::kSplitFirst + k];
            const juce::String name = juce::String (s.name).replace ("Split ", "");
            params.push_back (makeParam (splitParamId (j, k), "Split " + juce::String (j + 1) + " " + name, s));
        }
    // last, so the parameters before it keep their positions (hosts that store automation by index)
    juce::StringArray snaps;
    for (int i = 0; i < snap::kCount; ++i) snaps.add (juce::String (i + 1));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "snapshot", 1 }, "Snapshot", snaps, 0));
    return { params.begin(), params.end() };
}

PedalForgeProcessor::PedalForgeProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& t : slotTypes) t.store (-1);
    for (int i = 0; i < pedal::kNumParams; ++i)
        if (pedal::kParams[i].module == -1)
            globalRaw[(size_t) i] = apvts.getRawParameterValue (pedal::kParams[i].id);
    tunerParam = apvts.getRawParameterValue ("tuner");
    for (int s = 0; s < pedal::kMaxSlots; ++s)
        for (int k = -1; k < pedal::kSlotKnobs; ++k)
            slotParams[(size_t) (s * (1 + pedal::kSlotKnobs) + k + 1)] = dynamic_cast<SlotParam*> (apvts.getParameter (slotParamId (s, k)));
    for (int j = 0; j < pedal::kMaxSplits; ++j)
        for (int k = 0; k < pedal::kSplitParams; ++k)
            splitRaw[(size_t) (j * pedal::kSplitParams + k)] = apvts.getRawParameterValue (splitParamId (j, k));
    snapParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("snapshot"));

    // register the VST3 loader explicitly (doesn't depend on what addDefaultFormats() decides for plugin builds)
   #if JUCE_PLUGINHOST_VST3
    pluginFormats.addFormat (new juce::VST3PluginFormat());
   #else
    #error "PedalForge's FX Loop needs JUCE_PLUGINHOST_VST3=1 (it's set in CMakeLists.txt): delete the build folder and build again"
   #endif
    for (int s = 0; s < pedal::kMaxSlots; ++s) engine.setLoopHost (s, &loops[(size_t) s]);
    engine.slotMode = true;
    defaultBoard();
    startTimer (10);   // snapshot switches from MIDI / automation: quick enough to feel instant
}

PedalForgeProcessor::~PedalForgeProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    for (auto& w : loopWindows) w.reset();   // the hosted plugins' windows must go before the plugins themselves
    ++loopLoadGen;   // a state load still waiting on the message thread must not run now
    for (int s = 0; s < pedal::kMaxSlots; ++s)
    {
        engine.setLoopHost (s, nullptr);
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock stl (loops[(size_t) s].stateLock);
            const juce::SpinLock::ScopedLockType sl (loops[(size_t) s].lock);
            std::swap (old, loops[(size_t) s].instance);
        }
        // destroyed outside the locks: an amp plugin's shutdown can take a while (threads, model memory), and
        // anything that needed a loop's lock meanwhile would spin forever
        if (old != nullptr) old->releaseResources();
    }
}

// ------------------------------------------------------------------ the board

void PedalForgeProcessor::setParam (const juce::String& id, float value, bool normalised)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (normalised ? value : p->convertTo0to1 (value));
}

void PedalForgeProcessor::resetSlot (int slot, int type, bool on)
{
    setParam (slotParamId (slot, -1), on ? 1.0f : 0.0f, true);
    const auto& tk = pedal::typeKnobs()[(size_t) type];
    for (int k = 0; k < pedal::kSlotKnobs; ++k)
        setParam (slotParamId (slot, k), k < tk.count ? pedal::toNorm (pedal::kParams[tk.param[k]], pedal::kParams[tk.param[k]].def) : 0.0f, true);
}

void PedalForgeProcessor::copySlot (int from, int to)
{
    for (int k = -1; k < pedal::kSlotKnobs; ++k)
        setParam (slotParamId (to, k), slotParams[(size_t) (from * (1 + pedal::kSlotKnobs) + k + 1)]->getValue(), true);
}

void PedalForgeProcessor::applyBoard (board::Chain chain, const Types& types)
{
    // a slot only holds a pedal while it is on the board
    const auto used = board::slotsIn (chain);
    Types t = types;
    for (int s = 0; s < pedal::kMaxSlots; ++s)
        if (std::find (used.begin(), used.end(), s) == used.end()) t[(size_t) s] = -1;
    for (int s = 0; s < pedal::kMaxSlots; ++s) slotTypes[(size_t) s].store (t[(size_t) s]);
    engine.setBoard (chain, t);
    juce::StringArray ts;
    for (int v : t) ts.add (juce::String (v));
    apvts.state.setProperty ("board", juce::String (board::format (engine.getBoard())), nullptr);
    apvts.state.setProperty ("types", ts.joinIntoString (","), nullptr);
    ++version;
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));   // the generic knobs' names changed
    triggerAsyncUpdate();                                                    // an FX loop may have come or gone
}

static PedalForgeProcessor::Types typesNow (const std::array<std::atomic<int>, pedal::kMaxSlots>& a)
{
    PedalForgeProcessor::Types t;
    for (size_t s = 0; s < t.size(); ++s) t[s] = a[s].load();
    return t;
}

int PedalForgeProcessor::addPedal (int type, const board::ChainPath& path, int index)
{
    if (! juce::isPositiveAndBelow (type, (int) pedal::kNumModules)) return -1;
    auto c = getBoard();
    const int s = board::freeSlot (c);
    if (s < 0) return -1;
    if (! board::insertNode (c, path, index, board::Node::pedal (s)))
        c.push_back (board::Node::pedal (s));
    auto t = typesNow (slotTypes);
    t[(size_t) s] = type;
    slotTypes[(size_t) s].store (type);
    resetSlot (s, type, true);
    snapshotsAdopt (s, -1);
    applyBoard (c, t);
    return s;
}

int PedalForgeProcessor::duplicatePedal (int slot)
{
    const int type = slotType (slot);
    if (type < 0) return -1;
    auto c = getBoard();
    board::ChainPath p; int idx = -1;
    if (! board::locate (c, slot, -1, p, idx)) return -1;
    const int s = board::freeSlot (c);
    if (s < 0) return -1;
    board::insertNode (c, p, idx + 1, board::Node::pedal (s));
    auto t = typesNow (slotTypes);
    t[(size_t) s] = type;
    slotTypes[(size_t) s].store (type);
    copySlot (slot, s);
    snapshotsCopySlot (slot, s);
    applyBoard (c, t);
    if (type == pedal::mLoop && hasLoopPlugin (slot))   // same plugin, same settings
    {
        juce::MemoryBlock state;
        {
            const juce::ScopedLock sl (loops[(size_t) slot].stateLock);
            if (loops[(size_t) slot].instance != nullptr) loops[(size_t) slot].instance->getStateInformation (state);
        }
        loadLoopPlugin (s, loops[(size_t) slot].desc, &state);
    }
    return s;
}

void PedalForgeProcessor::removePedal (int slot)
{
    if (slotType (slot) == pedal::mLoop) unloadLoopPlugin (slot);
    if (learnSlot == slot && isLearning()) stopLearn();
    auto c = getBoard();
    board::removeSlot (c, slot);
    auto t = typesNow (slotTypes);
    t[(size_t) slot] = -1;
    applyBoard (c, t);
}

int PedalForgeProcessor::addSplit (const board::ChainPath& path, int index)
{
    auto c = getBoard();
    const int j = board::freeSplit (c);
    if (j < 0 || path.size() >= 3) return -1;   // splits inside splits, 3 deep at most (it has to fit on screen)
    board::Node n; n.split = j;
    if (! board::insertNode (c, path, index, n)) return -1;
    for (int k = 0; k < pedal::kSplitParams; ++k)
        setParam (splitParamId (j, k), pedal::kParams[pedal::kSplitFirst + k].def, false);
    snapshotsAdopt (-1, j);
    applyBoard (c, typesNow (slotTypes));
    return j;
}

void PedalForgeProcessor::removeSplit (int split)
{
    auto c = getBoard();
    if (board::dissolveSplit (c, split)) applyBoard (c, typesNow (slotTypes));
}

void PedalForgeProcessor::wrapInSplit (int slot, int side)
{
    auto c = getBoard();
    board::ChainPath p; int idx = -1;
    const int j = board::freeSplit (c);
    if (j < 0 || ! board::locate (c, slot, -1, p, idx) || p.size() >= 3) return;
    board::Node pedalNode;
    board::takeNode (c, p, idx, pedalNode);
    board::Node sp; sp.split = j;
    (side == 0 ? sp.a : sp.b).push_back (pedalNode);
    board::insertNode (c, p, idx, sp);
    for (int k = 0; k < pedal::kSplitParams; ++k)
        setParam (splitParamId (j, k), pedal::kParams[pedal::kSplitFirst + k].def, false);
    snapshotsAdopt (-1, j);
    applyBoard (c, typesNow (slotTypes));
}

bool PedalForgeProcessor::moveNode (const board::ChainPath& fromPath, int fromIndex, const board::ChainPath& toPath, int toIndex)
{
    auto c = getBoard();
    if (! board::moveNode (c, fromPath, fromIndex, toPath, toIndex) || board::depth (c) > 3) return false;
    applyBoard (c, typesNow (slotTypes));
    return true;
}

bool PedalForgeProcessor::setChain (const board::Chain& c)
{
    if (board::depth (c) > 3) return false;
    const auto before = board::splitsIn (getBoard());
    for (int j : board::splitsIn (c))
        if (std::find (before.begin(), before.end(), j) == before.end())
        {
            for (int k = 0; k < pedal::kSplitParams; ++k)
                setParam (splitParamId (j, k), pedal::kParams[pedal::kSplitFirst + k].def, false);
            snapshotsAdopt (-1, j);
        }
    applyBoard (c, typesNow (slotTypes));
    return true;
}

juce::String PedalForgeProcessor::paramIdFor (int slot, int p) const
{
    const int t = slotType (slot);
    if (t < 0) return {};
    if (p == pedal::kOnParam[t]) return slotParamId (slot, -1);
    const int k = pedal::knobOf (t, p);
    return k < 0 ? juce::String() : slotParamId (slot, k);
}

void PedalForgeProcessor::slotValues (int slot, float* out) const
{
    pedal::defaultParams (out);
    const int t = slotType (slot);
    if (t < 0) return;
    float norm[1 + pedal::kSlotKnobs];
    for (int k = 0; k <= pedal::kSlotKnobs; ++k) norm[k] = slotParams[(size_t) (slot * (1 + pedal::kSlotKnobs) + k)]->getValue();
    pedal::slotToParams (t, norm, out);
}

void PedalForgeProcessor::splitValues (int split, float* out) const
{
    pedal::defaultParams (out);
    for (int k = 0; k < pedal::kSplitParams; ++k) out[pedal::kSplitFirst + k] = splitRaw[(size_t) (split * pedal::kSplitParams + k)]->load();
}

void PedalForgeProcessor::defaultBoard()
{
    for (auto& t : slotTypes) t.store (-1);
    Types t; t.fill (-1);
    board::Chain c;
    int s = 0;
    for (int type : { (int) pedal::mLoop, (int) pedal::mDelay, (int) pedal::mReverb })
    {
        t[(size_t) s] = type; slotTypes[(size_t) s].store (type);
        resetSlot (s, type, true);
        c.push_back (board::Node::pedal (s++));
    }
    for (int j = 0; j < pedal::kMaxSplits; ++j)
        for (int k = 0; k < pedal::kSplitParams; ++k)
            setParam (splitParamId (j, k), pedal::kParams[pedal::kSplitFirst + k].def, false);
    applyBoard (c, t);
}

// ------------------------------------------------------------------ FX loop hosting

void HostedLoop::prepare (double sampleRate, int blockSize, bool reprepare)
{
    sr = sampleRate; block = juce::jmax (32, blockSize);
    const juce::SpinLock::ScopedLockType sl (lock);   // the audio thread uses 'buffer' under this lock too
    if (instance != nullptr && reprepare)
    {
        instance->releaseResources();
        instance->prepareToPlay (sr, block);
        latency.store (instance->getLatencySamples());
    }
    const int ch = instance != nullptr ? juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()) : 2;
    buffer.setSize (juce::jmax (2, ch), block, false, true, false);
}

bool HostedLoop::processLoop (float* L, float* R, int n)
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || instance == nullptr)
        return false;
    const int inCh = instance->getTotalNumInputChannels(), outCh = instance->getTotalNumOutputChannels();
    const int ch = juce::jmax (1, inCh, outCh);
    for (int off = 0; off < n; off += block)
    {
        const int m = juce::jmin (block, n - off);
        buffer.setSize (ch, m, false, false, true);
        buffer.clear();
        if (inCh >= 2) { buffer.copyFrom (0, 0, L + off, m); buffer.copyFrom (1, 0, R + off, m); }
        else if (inCh == 1) { buffer.copyFrom (0, 0, L + off, m, 0.5f); buffer.addFrom (0, 0, R + off, m, 0.5f); }
        instance->processBlock (buffer, midi);
        midi.clear();
        if (outCh >= 2) { std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + m, L + off);
                          std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + m, R + off); }
        else if (outCh == 1) { std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + m, L + off);
                               std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + m, R + off); }
    }
    latency.store (instance->getLatencySamples());
    return true;
}

juce::Array<juce::File> PedalForgeProcessor::findLoopPlugins() const
{
    juce::Array<juce::File> found;
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    juce::Array<juce::File> dirs;
   #if JUCE_WINDOWS
    dirs.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("Common Files").getChildFile ("VST3"));
    dirs.add (juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs").getChildFile ("Common").getChildFile ("VST3"));
   #elif JUCE_MAC
    dirs.add (juce::File ("/Library/Audio/Plug-Ins/VST3"));
    dirs.add (home.getChildFile ("Library/Audio/Plug-Ins/VST3"));
   #else
    dirs.add (home.getChildFile (".vst3")); dirs.add (juce::File ("/usr/lib/vst3")); dirs.add (juce::File ("/usr/local/lib/vst3"));
   #endif
    for (const auto& dir : dirs)
        if (dir.isDirectory())
            for (const auto& f : dir.findChildFiles (juce::File::findFilesAndDirectories, false, "*.vst3"))
                if (! f.getFileName().containsIgnoreCase ("PedalForge"))   // never load ourselves
                    found.add (f);
    std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });
    return found;
}

juce::String PedalForgeProcessor::loadLoopPlugin (int slot, const juce::File& vst3, const juce::MemoryBlock* state)
{
    if (vst3.getFileName().containsIgnoreCase ("PedalForge"))
        return "PedalForge can't load itself into its own loop";
    if (pluginFormats.getNumFormats() == 0)
        return "This PedalForge build can't host plugins: use the new CMakeLists.txt from the zip and rebuild";
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* format : pluginFormats.getFormats())
        if (format->fileMightContainThisPluginType (vst3.getFullPathName()))
            format->findAllTypesForFile (types, vst3.getFullPathName());
    if (types.isEmpty())
        return vst3.getFileName() + ": couldn't read the plugin (formats available: "
               + juce::String (pluginFormats.getNumFormats()) + ")";
    for (auto* t : types)                       // prefer an effect over an instrument
        if (! t->isInstrument)
            return loadLoopPlugin (slot, *t, state);
    return loadLoopPlugin (slot, *types[0], state);
}

juce::String PedalForgeProcessor::loadLoopPlugin (int slot, const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (! juce::isPositiveAndBelow (slot, pedal::kMaxSlots)) return "No such pedal";
    auto& lp = loops[(size_t) slot];
    juce::String error;
    const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    const int bs = juce::jmax (32, getBlockSize() > 0 ? getBlockSize() : 512);
    // timings go to REAPER's terminal / the system log, to find out what makes opening a project slow
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto inst = pluginFormats.createPluginInstance (desc, sr, bs, error);
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    if (inst == nullptr)
        return error.isNotEmpty() ? error : juce::String ("Couldn't load ") + desc.name;

    // ask for stereo in/out if the plugin can do it
    juce::AudioProcessor::BusesLayout stereo;
    stereo.inputBuses.add (juce::AudioChannelSet::stereo());
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    if (inst->getBusCount (true) == 1 && inst->getBusCount (false) == 1 && inst->checkBusesLayoutSupported (stereo))
        inst->setBusesLayout (stereo);
    inst->prepareToPlay (sr, bs);
    const auto t2 = juce::Time::getMillisecondCounterHiRes();
    if (state != nullptr && state->getSize() > 0)
        inst->setStateInformation (state->getData(), (int) state->getSize());
    const auto t3 = juce::Time::getMillisecondCounterHiRes();
    juce::Logger::outputDebugString ("[PedalForge] FX Loop P" + juce::String (slot + 1) + ": " + desc.name
        + " created in " + juce::String (juce::roundToInt (t1 - t0)) + " ms, prepared in " + juce::String (juce::roundToInt (t2 - t1))
        + " ms, settings (" + juce::String ((int) (state != nullptr ? state->getSize() / 1024 : 0)) + " KB) restored in "
        + juce::String (juce::roundToInt (t3 - t2)) + " ms");

    loopWindows[(size_t) slot].reset();
    {
        const juce::ScopedLock stl (lp.stateLock);
        const juce::SpinLock::ScopedLockType sl (lp.lock);
        std::swap (lp.instance, inst);
        lp.latency.store (lp.instance->getLatencySamples());
    }
    lp.prepare (sr, bs, false);   // already prepared above: amp plugins may reload their model on every prepare
    if (inst != nullptr) inst->releaseResources();      // the previous plugin, freed at the end of this scope
    lp.desc = desc;
    lp.presetName = {};
    lp.loaded.store (true);
    refreshLoopContents (slot);
    handleAsyncUpdate();
    return {};
}

void PedalForgeProcessor::unloadLoopPlugin (int slot)
{
    if (! juce::isPositiveAndBelow (slot, pedal::kMaxSlots)) return;
    auto& lp = loops[(size_t) slot];
    loopWindows[(size_t) slot].reset();
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock stl (lp.stateLock);
        const juce::SpinLock::ScopedLockType sl (lp.lock);
        std::swap (old, lp.instance);
        lp.latency.store (0);
    }
    if (old != nullptr) old->releaseResources();   // destroyed at the end of this function, outside the locks
    lp.loaded.store (false);
    lp.desc = {};
    lp.presetName = {};
    lp.model = lp.ir = lp.plugPreset = {};
    handleAsyncUpdate();
}

// ---- FX loop presets
// Two kinds: the hosted plugin's own programs (if it has any), and snapshots you save here. A snapshot is the
// plugin's complete state (for TONE3000: the model, IR and every knob), stored as a file per preset in
//   Linux:   ~/.config/PedalForge/LoopPresets/<plugin>/
//   Windows: %APPDATA%\PedalForge\LoopPresets\<plugin>\ (folder)
//   macOS:   ~/Library/PedalForge/LoopPresets/<plugin>/
// Loading a preset doesn't lock the audio: VST3 plugins accept state changes while they play (hosts do this
// all the time), so the amp keeps sounding instead of dropping to the clean signal.
juce::File PedalForgeProcessor::loopPresetFolder (int slot) const
{
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto& name = loops[(size_t) slot].desc.name;
    return base.getChildFile ("PedalForge").getChildFile ("LoopPresets")
               .getChildFile (juce::File::createLegalFileName (name.isNotEmpty() ? name : "Unknown"));
}

juce::StringArray PedalForgeProcessor::getLoopPrograms (int slot) const
{
    juce::StringArray out;
    if (auto* p = loops[(size_t) slot].instance.get())
        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            auto n = p->getProgramName (i).trim();
            out.add (n.isNotEmpty() ? n : "Program " + juce::String (i + 1));
        }
    if (out.size() == 1) out.clear();   // a single program is just "the current settings"
    return out;
}

void PedalForgeProcessor::setLoopProgram (int slot, int index)
{
    if (auto* p = loops[(size_t) slot].instance.get())
        if (juce::isPositiveAndBelow (index, p->getNumPrograms()))
        {
            p->setCurrentProgram (index);
            loops[(size_t) slot].presetName = getLoopPrograms (slot)[index];
            afterLoopStateChange (slot);
        }
}

juce::StringArray PedalForgeProcessor::getLoopSnapshots (int slot) const
{
    juce::StringArray out;
    if (! hasLoopPlugin (slot)) return out;
    for (const auto& f : loopPresetFolder (slot).findChildFiles (juce::File::findFiles, false, "*.pfloop"))
        out.add (f.getFileNameWithoutExtension());
    out.sortNatural();
    return out;
}

juce::String PedalForgeProcessor::saveLoopSnapshot (int slot, const juce::String& name)
{
    auto* p = loops[(size_t) slot].instance.get();
    if (p == nullptr) return "No plugin in the loop";
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return "Give the preset a name";
    juce::MemoryBlock mb;
    {
        const juce::ScopedLock sl (loops[(size_t) slot].stateLock);
        p->getStateInformation (mb);
    }
    auto dir = loopPresetFolder (slot);
    if (! dir.createDirectory()) return "Couldn't create " + dir.getFullPathName();
    if (! dir.getChildFile (clean + ".pfloop").replaceWithData (mb.getData(), mb.getSize()))
        return "Couldn't write the preset file";
    loops[(size_t) slot].presetName = clean;
    return {};
}

juce::String PedalForgeProcessor::loadLoopSnapshot (int slot, const juce::String& name)
{
    auto* p = loops[(size_t) slot].instance.get();
    if (p == nullptr) return "No plugin in the loop";
    juce::MemoryBlock mb;
    if (! loopPresetFolder (slot).getChildFile (name + ".pfloop").loadFileAsData (mb) || mb.getSize() == 0)
        return "Couldn't read the preset " + name;
    {
        const juce::ScopedLock sl (loops[(size_t) slot].stateLock);
        p->setStateInformation (mb.getData(), (int) mb.getSize());
    }
    loops[(size_t) slot].presetName = name;
    afterLoopStateChange (slot);
    return {};
}

void PedalForgeProcessor::deleteLoopSnapshot (int slot, const juce::String& name)
{
    loopPresetFolder (slot).getChildFile (name + ".pfloop").deleteFile();
    if (loops[(size_t) slot].presetName == name) loops[(size_t) slot].presetName = {};
}

// File names a plugin's saved state mentions, by kind. JUCE wraps a VST3's state in XML with the plugin's own
// bytes base64-encoded inside, so those are decoded and searched too. NAM-style amp plugins keep the model and
// IR paths there in plain text; plugins that embed the model itself simply give no names.
// TONE3000 stores its settings as a JUCE ValueTree: "activePresetName" plus, for every amp and IR block, a "toneJson"
// with the tone's title as shown on tone3000.com (its file names are download ids like "fzov2rop61e.wav").
// Several titles are joined with " / " (it can run two chains).
static bool tone3000Names (const juce::MemoryBlock& b, juce::String& model, juce::String& ir, juce::String& preset)
{
    const std::string_view all (static_cast<const char*> (b.getData()), b.getSize());
    // a string property's value right after "name\0": size bytes count + size (little-endian), type 5, text, 0
    auto stringAfter = [&all] (size_t pos) -> juce::String
    {
        if (pos >= all.size()) return {};
        const int nb = (unsigned char) all[pos];
        if (nb < 1 || nb > 4 || pos + 1 + (size_t) nb >= all.size()) return {};
        size_t size = 0;
        for (int k = 0; k < nb; ++k) size |= (size_t) (unsigned char) all[pos + 1 + (size_t) k] << (8 * k);
        const size_t start = pos + 1 + (size_t) nb;
        if (size < 2 || start + size > all.size() || all[start] != 5) return {};
        const char* text = all.data() + start + 1;
        const size_t len = size - 2;   // without the type byte and the closing 0
        return juce::CharPointer_UTF8::isValidString (text, (int) len) ? juce::String::fromUTF8 (text, (int) len) : juce::String();
    };
    static constexpr std::string_view presetKey ("activePresetName\0", 17), toneKey ("toneJson\0", 9);
    const auto at = all.find (presetKey);
    bool found = at != std::string_view::npos;
    if (found) preset = stringAfter (at + presetKey.size()).trim();
    juce::StringArray models, irs;
    for (size_t pos = all.find (toneKey); pos != std::string_view::npos; pos = all.find (toneKey, pos + 1))
    {
        found = true;
        const auto json = juce::JSON::parse (stringAfter (pos + toneKey.size()));
        const auto title = json["title"].toString().trim();
        if (title.isEmpty()) continue;
        const auto url = json["models"][0]["model_url"].toString().toLowerCase();
        const auto gear = json["gear"].toString();
        const bool isIr = url.endsWith (".wav") || url.endsWith (".aif") || url.endsWith (".aiff") || url.endsWith (".flac")
                       || (url.isEmpty() && (gear == "space" || gear == "ir" || gear == "cab"));
        (isIr ? irs : models).addIfNotAlreadyThere (title);
    }
    model = models.joinIntoString (" / ");
    ir = irs.joinIntoString (" / ");
    return found;
}

static void fileNamesInState (const juce::MemoryBlock& state, juce::String& model, juce::String& ir, juce::String& preset)
{
    juce::Array<juce::MemoryBlock> blobs;
    blobs.add (state);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
        for (auto* c : xml->getChildIterator())
        {
            juce::MemoryBlock d;
            if (d.fromBase64Encoding (c->getAllSubText().trim()) && d.getSize() > 0) blobs.add (d);
        }
    for (const auto& b : blobs)
        if (tone3000Names (b, model, ir, preset)) return;
    static const char* const modelExt[] = { ".nam", ".aidax", ".tone3000", ".json", ".nnp" };
    static const char* const irExt[] = { ".wav", ".aif", ".aiff", ".flac" };
    // Works on the raw bytes: the state can be megabytes of text (an embedded model), and indexing a juce::String
    // walks it from the start every time, which took a minute here.
    auto lower = [] (char ch) { return (ch >= 'A' && ch <= 'Z') ? (char) (ch + 32) : ch; };
    auto nameBefore = [] (const char* bytes, size_t runStart, size_t at) -> juce::String
    {
        size_t start = at;   // back to the start of the path: a quote, tag or separator ends it (paths are short)
        while (start > runStart && at - start < 400 && std::strchr ("\"'<>=|\t", bytes[start - 1]) == nullptr) --start;
        size_t nameStart = start;   // just the file name, without its folders
        for (size_t k = start; k < at; ++k)
            if (bytes[k] == '/' || bytes[k] == '\\') nameStart = k + 1;
        if (at <= nameStart || at - nameStart >= 120 || ! juce::CharPointer_UTF8::isValidString (bytes + nameStart, (int) (at - nameStart)))
            return {};
        return juce::URL::removeEscapeChars (juce::String::fromUTF8 (bytes + nameStart, (int) (at - nameStart))).trim();
    };
    auto findIn = [&] (const char* bytes, size_t i, size_t j, const char* ext) -> juce::String
    {
        const size_t len = std::strlen (ext);
        for (size_t k = i + 1; k + len <= j; ++k)
        {
            if (lower (bytes[k]) != ext[0]) continue;
            size_t m = 1;
            while (m < len && lower (bytes[k + m]) == ext[m]) ++m;
            if (m < len) continue;
            if (k + len < j && std::isalnum ((unsigned char) bytes[k + len])) continue;   // ".jsonx", ".wave..."
            auto name = nameBefore (bytes, i, k);
            if (name.isNotEmpty()) return name;
        }
        return {};
    };
    for (const auto& b : blobs)
    {
        const auto* bytes = static_cast<const char*> (b.getData());
        const size_t n = b.getSize();
        size_t i = 0;
        while (i < n && (model.isEmpty() || ir.isEmpty()))
        {
            // a run of printable text (UTF-8 bytes count as printable: file names may be in any language)
            size_t j = i;
            while (j < n && ((unsigned char) bytes[j] >= 0x20 && bytes[j] != 0x7f)) ++j;
            if (j - i >= 5)
            {
                for (auto* e : modelExt)
                    if (model.isEmpty()) model = findIn (bytes, i, j, e);
                for (auto* e : irExt)
                    if (ir.isEmpty()) ir = findIn (bytes, i, j, e);
            }
            i = j + 1;
        }
    }
}

bool PedalForgeProcessor::refreshLoopContents (int slot)
{
    if (! juce::isPositiveAndBelow (slot, pedal::kMaxSlots)) return false;
    auto& lp = loops[(size_t) slot];
    juce::String model, ir, preset;
    if (auto* p = lp.instance.get())
    {
        juce::MemoryBlock mb;
        {
            const juce::ScopedLock sl (lp.stateLock);
            p->getStateInformation (mb);
        }
        fileNamesInState (mb, model, ir, preset);
        if (model.isEmpty() && ir.isEmpty())   // nothing named in the state: the preset or the plugin's program
        {
            model = lp.presetName;
            if (model.isEmpty() && p->getNumPrograms() > 1) model = p->getProgramName (p->getCurrentProgram()).trim();
        }
    }
    if (model == lp.model && ir == lp.ir && preset == lp.plugPreset) return false;
    lp.plugPreset = preset;
    lp.model = model;
    lp.ir = ir;
    return true;
}

void PedalForgeProcessor::afterLoopStateChange (int slot)
{
    refreshLoopContents (slot);
    if (auto* p = loops[(size_t) slot].instance.get())
        loops[(size_t) slot].latency.store (p->getLatencySamples());
    handleAsyncUpdate();
    if (loopWindows[(size_t) slot] != nullptr) loopWindows[(size_t) slot]->repaint();
}

void PedalForgeProcessor::showLoopWindow (int slot)
{
    auto& lp = loops[(size_t) slot];
    if (lp.instance == nullptr)
        return;
    auto& w = loopWindows[(size_t) slot];
    if (w == nullptr)
    {
        auto* ed = lp.instance->createEditorIfNeeded();
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (*lp.instance);
        w = std::make_unique<LoopWindow> ("FX Loop P" + juce::String (slot + 1) + ": " + lp.desc.name, ed);
    }
    w->setVisible (true);
    w->toFront (true);
}

void PedalForgeProcessor::handleAsyncUpdate()
{
    engine.collectGarbage();
    const int lat = engine.latency();
    reportedLatency.store (lat);
    setLatencySamples (lat);
}

// ------------------------------------------------------------------ audio

bool PedalForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk  = in  == juce::AudioChannelSet::mono() || in  == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    // mono->mono, mono->stereo (e.g. after a mono amp capture), stereo->stereo
    return inOk && outOk && ! (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono());
}

void PedalForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (int i = 0; i < pedal::kNumParams; ++i)
        if (globalRaw[(size_t) i] != nullptr) engine.params[i] = globalRaw[(size_t) i]->load();
    for (auto& lp : loops) lp.prepare (sampleRate, samplesPerBlock);
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.setSize (1, juce::jmax (1, samplesPerBlock));
    setLatencySamples (engine.latency());
    reportedLatency.store (engine.latency());
}

void PedalForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // footswitches: only noted here; the snapshot is applied on the message thread (timerCallback)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isProgramChange())
        {
            if (pcSelects.load() && m.getProgramChangeNumber() < snap::kCount) pendingSnap.store (m.getProgramChangeNumber());
            continue;
        }
        int kind = snap::kNone, num = 0, val = 0;
        if (m.isController()) { kind = snap::kCC; num = m.getControllerNumber(); val = m.getControllerValue(); }
        else if (m.isNoteOn()) { kind = snap::kNote; num = m.getNoteNumber(); val = m.getVelocity(); }
        else continue;
        if (midiLearnTarget.load() >= 0)
        {
            if (kind == snap::kCC && val == 0) continue;   // learn the press, not the release
            learnedMidi.store (snap::pack (kind, num, val));
            continue;
        }
        const int i = midiMap.match (kind, num, val);
        if (i >= 0) pendingSnap.store (i);
    }
    midi.clear();
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();

    for (int i = 0; i < pedal::kNumParams; ++i)
        if (globalRaw[(size_t) i] != nullptr) engine.params[i] = globalRaw[(size_t) i]->load();
    for (int s = 0; s < pedal::kMaxSlots; ++s)
        if (slotTypes[(size_t) s].load (std::memory_order_relaxed) >= 0)
            for (int k = 0; k <= pedal::kSlotKnobs; ++k)
                engine.slotVals[s][k] = slotParams[(size_t) (s * (1 + pedal::kSlotKnobs) + k)]->getValue();
    for (int j = 0; j < pedal::kMaxSplits; ++j)
        for (int k = 0; k < pedal::kSplitParams; ++k)
            engine.splitVals[j][k] = splitRaw[(size_t) (j * pedal::kSplitParams + k)]->load();
    engine.tunerMute.store (tunerParam->load() > 0.5f && tunerMutes.load());

    double bpm = 120.0, ppq = -1.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
                bpm = *b;
            if (pos->getIsPlaying())   // the rhythmic pedals lock to the song's beat while it plays
                if (auto q = pos->getPpqPosition())
                    ppq = *q;
        }

    float* L = buffer.getWritePointer (0);
    float* R = nullptr;
    if (outCh > 1 && buffer.getNumChannels() > 1)
    {
        R = buffer.getWritePointer (1);
        if (inCh < 2)
            std::copy (L, L + n, R);   // mono in -> stereo out: effects create the stereo image
    }
    else
    {
        if (monoScratch.getNumSamples() < n) monoScratch.setSize (1, n, false, false, true);
        R = monoScratch.getWritePointer (0);
        std::copy (L, L + n, R);
    }

    engine.process (L, R, n, bpm, ppq);
    if (engine.latency() != reportedLatency.load())
        triggerAsyncUpdate();   // a hosted plugin changed its latency

    if (outCh < 2)   // mono out: fold the stereo effects back down
        for (int i = 0; i < n; ++i)
            L[i] = 0.5f * (L[i] + R[i]);
}

void PedalForgeProcessor::setTunerOn (bool on)
{
    setParam ("tuner", on ? 1.0f : 0.0f, true);
}

void PedalForgeProcessor::setTunerSetting (const juce::Identifier& id, const juce::var& v)
{
    apvts.state.setProperty (id, v, nullptr);
    if (id.toString() == "tunerMute") tunerMutes.store ((bool) v);
}

// ------------------------------------------------------------------ harmonizer

juce::String PedalForgeProcessor::pollLearn()
{
    if (engine.learnState.load() != 2)
        return {};
    engine.learnState.store (0);
    if (slotType (learnSlot) != pedal::mHarm) return {};
    static const char* names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int key = engine.learnedKey.load(), minor = engine.learnedMinor.load();
    auto set = [this] (int p, float v) { setParam (paramIdFor (learnSlot, p), pedal::toNorm (pedal::kParams[p], v), true); };
    set (pedal::pHmKey, (float) key);
    float v[pedal::kNumParams];
    slotValues (learnSlot, v);
    const int mode = (int) v[pedal::pHmMode];
    if (minor == 1 && ! pedal::scaleIsMinor (mode)) set (pedal::pHmMode, 5.0f);        // switch to natural minor
    if (minor == 0 && (pedal::scaleIsMinor (mode) || mode == 12)) set (pedal::pHmMode, 0.0f);   // switch to major
    if (minor < 0)
        return "Learned root: " + juce::String (names[key]) + " (scale unchanged)";
    return "Learned key: " + juce::String (names[key]) + (minor ? " minor" : " major");
}

int PedalForgeProcessor::detectedNote (int slot) const
{
    if (auto* h = dynamic_cast<pedal::Harmonizer*> (engine.module (slot))) return h->detected.load();
    return -1;
}

int PedalForgeProcessor::harmonySemis (int slot, int voice) const
{
    if (auto* h = dynamic_cast<pedal::Harmonizer*> (engine.module (slot))) return h->targetSemis[voice].load();
    return -999;
}

// ------------------------------------------------------------------ snapshots
// Stored in the session: SNAPSHOTS (active, remember, pc) with one SNAP per footswitch (name, midi, stored) holding
// VALUES: the normalised value of every parameter it sets, and "t<slot>" = the pedal type it was stored for.
// A pedal whose type differs from the stored one (the slot got reused) is left alone on recall.
// FX Loops add "L<slot>" (the plugin's state, base64), "Lid<slot>" (which plugin) and "Lp<slot>" (its preset name).

juce::ValueTree PedalForgeProcessor::snapshotsTree()
{
    auto t = apvts.state.getOrCreateChildWithName ("SNAPSHOTS", nullptr);
    while (t.getNumChildren() < snap::kCount) t.appendChild (juce::ValueTree ("SNAP"), nullptr);
    return t;
}

bool PedalForgeProcessor::snapshotStored (int index) const
{
    return (bool) snapshotsTree().getChild (index).getProperty ("stored", false);
}

juce::String PedalForgeProcessor::snapshotName (int index) const
{
    return snapshotsTree().getChild (index).getProperty ("name").toString();
}

void PedalForgeProcessor::setSnapshotName (int index, const juce::String& name)
{
    if (juce::isPositiveAndBelow (index, snap::kCount))
        snapshotsTree().getChild (index).setProperty ("name", name.trim().substring (0, 24), nullptr);
}

bool PedalForgeProcessor::remembersTweaks() const
{
    return (bool) snapshotsTree().getProperty ("remember", true);
}

void PedalForgeProcessor::setRemembersTweaks (bool on)
{
    snapshotsTree().setProperty ("remember", on, nullptr);
}

void PedalForgeProcessor::setProgramChangeSelects (bool on)
{
    pcSelects.store (on);
    snapshotsTree().setProperty ("pc", on, nullptr);
}

void PedalForgeProcessor::setMidiCode (int index, int code)
{
    midiMap.code[(size_t) index].store (code);
    snapshotsTree().getChild (index).setProperty ("midi", code, nullptr);
}

void PedalForgeProcessor::forgetSnapshotMidi (int index)
{
    if (juce::isPositiveAndBelow (index, snap::kCount)) setMidiCode (index, 0);
}

juce::String PedalForgeProcessor::snapshotMidiText (int index) const
{
    const int c = midiMap.code[(size_t) index].load();
    if (snap::kindOf (c) == snap::kCC)
        return "CC " + juce::String (snap::numOf (c)) + (midiMap.shared (index) ? " = " + juce::String (snap::valueOf (c)) : juce::String());
    if (snap::kindOf (c) == snap::kNote)
        return "Note " + juce::MidiMessage::getMidiNoteName (snap::numOf (c), true, true, 4);
    return {};
}

void PedalForgeProcessor::storeSnapshot (int index)
{
    auto sn = snapshotsTree().getChild (index);
    juce::ValueTree v ("VALUES");
    const auto c = getBoard();
    for (int s : board::slotsIn (c))
    {
        if (slotType (s) < 0) continue;
        v.setProperty ("t" + juce::String (s), slotType (s), nullptr);
        for (int k = -1; k < pedal::kSlotKnobs; ++k)
            v.setProperty (slotParamId (s, k), slotParams[(size_t) (s * (1 + pedal::kSlotKnobs) + k + 1)]->getValue(), nullptr);
        // an FX Loop: the whole state of its plugin too (for TONE3000: the model, IR and its knobs)
        if (auto* p = loops[(size_t) s].instance.get(); p != nullptr && slotType (s) == pedal::mLoop)
        {
            juce::MemoryBlock mb;
            {
                const juce::ScopedLock sl (loops[(size_t) s].stateLock);
                p->getStateInformation (mb);
            }
            v.setProperty ("L" + juce::String (s), mb.toBase64Encoding(), nullptr);
            v.setProperty ("Lid" + juce::String (s), loops[(size_t) s].desc.createIdentifierString(), nullptr);
            v.setProperty ("Lp" + juce::String (s), loops[(size_t) s].presetName, nullptr);
        }
    }
    for (int j : board::splitsIn (c))
        for (int k = 0; k < pedal::kSplitParams; ++k)
            if (auto* p = apvts.getParameter (splitParamId (j, k))) v.setProperty (splitParamId (j, k), p->getValue(), nullptr);
    v.setProperty ("outGain", apvts.getParameter ("outGain")->getValue(), nullptr);
    sn.removeChild (sn.getChildWithName ("VALUES"), nullptr);
    sn.appendChild (v, nullptr);
    sn.setProperty ("stored", true, nullptr);
}

void PedalForgeProcessor::recallSnapshot (int index)
{
    const auto v = snapshotsTree().getChild (index).getChildWithName ("VALUES");
    if (! v.isValid()) return;
    auto set = [this, &v] (const juce::String& id)
    {
        const juce::Identifier key (id);
        if (! v.hasProperty (key)) return;
        if (auto* p = apvts.getParameter (id))
        {
            const float x = (float) v.getProperty (key);
            if (std::abs (p->getValue() - x) > 1.0e-6f) p->setValueNotifyingHost (x);   // unchanged ones stay quiet
        }
    };
    const auto c = getBoard();
    for (int s : board::slotsIn (c))
        if (slotType (s) >= 0 && (int) v.getProperty ("t" + juce::String (s), -1) == slotType (s))
            for (int k = -1; k < pedal::kSlotKnobs; ++k) set (slotParamId (s, k));
    // FX Loop plugins: only when it is the same plugin as when stored, and only if its state differs (reloading
    // an amp model that is already there would just cost a hiccup). Like amp presets, without the audio lock.
    for (int s : board::slotsIn (c))
    {
        auto* p = loops[(size_t) s].instance.get();
        const auto key = "L" + juce::String (s);
        if (p == nullptr || slotType (s) != pedal::mLoop || ! v.hasProperty (key)
            || v.getProperty ("Lid" + juce::String (s)).toString() != loops[(size_t) s].desc.createIdentifierString())
            continue;
        juce::MemoryBlock stored, now;
        if (! stored.fromBase64Encoding (v.getProperty (key).toString()) || stored.getSize() == 0) continue;
        {
            const juce::ScopedLock sl (loops[(size_t) s].stateLock);
            p->getStateInformation (now);
            if (now != stored) p->setStateInformation (stored.getData(), (int) stored.getSize());
        }
        if (now != stored)
        {
            loops[(size_t) s].presetName = v.getProperty ("Lp" + juce::String (s)).toString();
            afterLoopStateChange (s);
        }
    }
    for (int j : board::splitsIn (c))
        for (int k = 0; k < pedal::kSplitParams; ++k) set (splitParamId (j, k));
    set ("outGain");
}

void PedalForgeProcessor::selectSnapshot (int index)
{
    if (! juce::isPositiveAndBelow (index, snap::kCount)) return;
    if (remembersTweaks() || ! snapshotStored (activeSnap)) storeSnapshot (activeSnap);
    if (snapshotStored (index)) recallSnapshot (index);
    else storeSnapshot (index);   // a fresh snapshot starts as the sound you have now
    activeSnap = index;
    snapshotsTree().setProperty ("active", index, nullptr);
    lastSnapParam = index;
    if (snapParam->getIndex() != index)
        snapParam->setValueNotifyingHost (snapParam->convertTo0to1 ((float) index));
}

void PedalForgeProcessor::saveSnapshot (int index)
{
    if (juce::isPositiveAndBelow (index, snap::kCount)) storeSnapshot (index);
}

void PedalForgeProcessor::snapshotsAdopt (int slot, int split)
{
    auto tree = snapshotsTree();
    for (int i = 0; i < snap::kCount; ++i)
    {
        auto v = tree.getChild (i).getChildWithName ("VALUES");
        if (! v.isValid()) continue;
        if (slot >= 0 && slotType (slot) >= 0)
        {
            v.setProperty ("t" + juce::String (slot), slotType (slot), nullptr);
            for (int k = -1; k < pedal::kSlotKnobs; ++k)
                v.setProperty (slotParamId (slot, k), slotParams[(size_t) (slot * (1 + pedal::kSlotKnobs) + k + 1)]->getValue(), nullptr);
        }
        if (split >= 0)
            for (int k = 0; k < pedal::kSplitParams; ++k)
                v.setProperty (splitParamId (split, k), apvts.getParameter (splitParamId (split, k))->getValue(), nullptr);
    }
}

void PedalForgeProcessor::snapshotsCopySlot (int from, int to)
{
    snapshotsAdopt (to, -1);
    auto tree = snapshotsTree();
    for (int i = 0; i < snap::kCount; ++i)
    {
        auto v = tree.getChild (i).getChildWithName ("VALUES");
        if (! v.isValid() || (int) v.getProperty ("t" + juce::String (from), -1) != slotType (to)) continue;
        for (int k = -1; k < pedal::kSlotKnobs; ++k)
            if (v.hasProperty (slotParamId (from, k)))
                v.setProperty (slotParamId (to, k), v.getProperty (slotParamId (from, k)), nullptr);
    }
}

void PedalForgeProcessor::snapshotsClear()
{
    auto tree = snapshotsTree();
    for (int i = 0; i < snap::kCount; ++i)
    {
        auto sn = tree.getChild (i);
        sn.removeChild (sn.getChildWithName ("VALUES"), nullptr);
        sn.setProperty ("stored", false, nullptr);
    }
}

void PedalForgeProcessor::loadSnapshotSettings()
{
    auto tree = snapshotsTree();
    activeSnap = juce::jlimit (0, snap::kCount - 1, (int) tree.getProperty ("active", 0));
    pcSelects.store ((bool) tree.getProperty ("pc", true));
    for (int i = 0; i < snap::kCount; ++i)
        midiMap.code[(size_t) i].store ((int) tree.getChild (i).getProperty ("midi", 0));
    lastSnapParam = activeSnap;
    pendingSnap.store (-1);
    if (snapParam->getIndex() != activeSnap)   // the knobs are already as saved: only show which snapshot it was
        snapParam->setValueNotifyingHost (snapParam->convertTo0to1 ((float) activeSnap));
}

void PedalForgeProcessor::timerCallback()
{
    const int target = midiLearnTarget.load(), learned = learnedMidi.exchange (0);
    if (target >= 0 && learned != 0)
    {
        for (int i = 0; i < snap::kCount; ++i)   // one MIDI message selects one snapshot: take it off the others
            if (i != target && midiMap.code[(size_t) i].load() == learned) setMidiCode (i, 0);
        setMidiCode (target, learned);
        midiLearnTarget.store (-1);
    }
    const int pending = pendingSnap.exchange (-1);
    if (pending >= 0) selectSnapshot (pending);
    const int p = snapParam->getIndex();   // the host (automation, its own MIDI learn) moved the parameter
    if (p != lastSnapParam)
    {
        lastSnapParam = p;
        if (p != activeSnap) selectSnapshot (p);
    }
}

// ------------------------------------------------------------------ presets

const juce::String PedalForgeProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, pedal::kNumPresets) ? juce::String (pedal::kPresets[index].name) : juce::String();
}

// A preset builds a new board from its pedals (the ones it switches on or places on a path), in its order.
// The FX Loop pedals stay as they are, with their plugins: changing pedal presets never removes your amp.
void PedalForgeProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, pedal::kNumPresets))
        return;
    currentPreset = index;
    const auto& pr = pedal::kPresets[index];

    std::map<juce::String, float> vals;
    std::vector<int> pathA, pathB;
    for (const auto& tok : juce::StringArray::fromTokens (pr.settings, " ", ""))
    {
        const auto key = tok.upToFirstOccurrenceOf ("=", false, false), val = tok.fromFirstOccurrenceOf ("=", false, false);
        if (key == "pathA" || key == "pathB")
            for (const auto& m : juce::StringArray::fromTokens (val, ",", ""))
                (key == "pathA" ? pathA : pathB).push_back (m.getIntValue());
        else vals[key] = val.getFloatValue();
    }
    auto has = [] (const std::vector<int>& v, int m) { return std::find (v.begin(), v.end(), m) != v.end(); };

    auto t = typesNow (slotTypes);
    std::vector<int> loopSlots;
    for (int s : board::slotsIn (getBoard()))
        if (t[(size_t) s] == pedal::mLoop) loopSlots.push_back (s);
        else t[(size_t) s] = -1;

    board::Chain pre, a, b, post;
    bool seenPath = false;
    for (int m : pr.order)
    {
        if (m == pedal::mLoop)
        {
            for (int s : loopSlots) (seenPath ? post : pre).push_back (board::Node::pedal (s));
            continue;
        }
        const bool inA = has (pathA, m), inB = has (pathB, m);
        const auto onIt = vals.find (pedal::kParams[pedal::kOnParam[m]].id);
        const bool on = onIt != vals.end() && onIt->second > 0.5f;
        if (! on && ! inA && ! inB) continue;
        int s = -1;
        for (int i = 0; i < pedal::kMaxSlots && s < 0; ++i) if (t[(size_t) i] < 0) s = i;
        if (s < 0) break;
        t[(size_t) s] = m;
        slotTypes[(size_t) s].store (m);
        resetSlot (s, m, on);
        for (const auto& [id, v] : vals)
        {
            const int p = pedal::paramIndex (id.toStdString());
            if (p >= 0 && pedal::kParams[p].module == m && p != pedal::kOnParam[m])
                setParam (slotParamId (s, pedal::knobOf (m, p)), pedal::toNorm (pedal::kParams[p], v), true);
        }
        if (inA || inB) { (inA ? a : b).push_back (board::Node::pedal (s)); seenPath = true; }
        else (seenPath ? post : pre).push_back (board::Node::pedal (s));
    }
    board::Chain c = pre;
    if (! a.empty() || ! b.empty())
    {
        board::Node sp; sp.split = 0; sp.a = a; sp.b = b;
        c.push_back (sp);
        for (int k = 0; k < pedal::kSplitParams; ++k)
        {
            const auto& spec = pedal::kParams[pedal::kSplitFirst + k];
            const auto it = vals.find (spec.id);
            setParam (splitParamId (0, k), it != vals.end() ? it->second : spec.def, false);
        }
    }
    for (auto& n : post) c.push_back (n);
    applyBoard (c, t);
    snapshotsClear();   // they described the old board
}

// ------------------------------------------------------------------ state

void PedalForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild (i).hasType ("LOOP")) state.removeChild (i, nullptr);
    for (int s = 0; s < pedal::kMaxSlots; ++s)
    {
        auto& lp = loops[(size_t) s];
        if (! lp.loaded.load()) continue;
        juce::MemoryBlock plugState;
        {
            const juce::ScopedLock sl (lp.stateLock);   // not the audio lock: saving mustn't silence the loop
            if (lp.instance != nullptr) lp.instance->getStateInformation (plugState);
        }
        juce::ValueTree loop ("LOOP");
        loop.setProperty ("slot", s, nullptr);
        if (auto xml = lp.desc.createXml())
            loop.setProperty ("desc", xml->toString(), nullptr);
        loop.setProperty ("state", plugState.toBase64Encoding(), nullptr);
        loop.setProperty ("preset", lp.presetName, nullptr);
        state.appendChild (loop, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

// Projects saved by the first version had one pedal of each type with its own parameter ids ("dlTime"...),
// a chain order and a lane per pedal. They become a board with the same pedals, order, paths and settings.
// (Automation recorded on those old ids doesn't carry over: the controls are generic slot knobs now.)
void PedalForgeProcessor::migrateOldSession (const juce::ValueTree& old)
{
    std::map<juce::String, float> vals;
    for (int i = 0; i < old.getNumChildren(); ++i)
    {
        const auto c = old.getChild (i);
        if (c.hasType ("PARAM")) vals[c.getProperty ("id").toString()] = (float) c.getProperty ("value");
    }
    // the chain order (missing pedals go in at their place in the default order, as the old version did)
    std::vector<int> order;
    for (const auto& tok : juce::StringArray::fromTokens (old.getProperty ("order").toString(), ",", ""))
    {
        const int m = tok.getIntValue();
        if (juce::isPositiveAndBelow (m, (int) pedal::kNumModules) && std::find (order.begin(), order.end(), m) == order.end())
            order.push_back (m);
    }
    for (size_t di = 0; di < pedal::kDefaultOrder.size(); ++di)
    {
        const int m = pedal::kDefaultOrder[di];
        if (std::find (order.begin(), order.end(), m) != order.end()) continue;
        auto at = order.end();
        for (size_t later = di + 1; later < pedal::kDefaultOrder.size() && at == order.end(); ++later)
            at = std::find (order.begin(), order.end(), pedal::kDefaultOrder[later]);
        order.insert (at, m);
    }
    pedal::Engine::Lanes lanes {};
    const auto lt = juce::StringArray::fromTokens (old.getProperty ("lanes").toString(), ",", "");
    for (int m = 0; m < (int) pedal::kNumModules && m < lt.size(); ++m) lanes[(size_t) m] = juce::jlimit (0, 3, lt[m].getIntValue());

    Types t; t.fill (-1);
    board::Chain pre, a, b, post;
    for (size_t i = 0; i < order.size(); ++i)
    {
        const int m = order[i], s = (int) i;
        t[(size_t) s] = m;
        slotTypes[(size_t) s].store (m);
        auto get = [&] (int p) { const auto it = vals.find (pedal::kParams[p].id); return it != vals.end() ? it->second : pedal::kParams[p].def; };
        setParam (slotParamId (s, -1), get (pedal::kOnParam[m]) > 0.5f ? 1.0f : 0.0f, true);
        const auto& tk = pedal::typeKnobs()[(size_t) m];
        for (int k = 0; k < pedal::kSlotKnobs; ++k)
            setParam (slotParamId (s, k), k < tk.count ? pedal::toNorm (pedal::kParams[tk.param[k]], get (tk.param[k])) : 0.0f, true);
        const int ln = lanes[(size_t) m];
        (ln == pedal::kLaneA ? a : ln == pedal::kLaneB ? b : ln == pedal::kLanePost ? post : pre).push_back (board::Node::pedal (s));
    }
    for (int k = 0; k < pedal::kSplitParams; ++k)
    {
        const auto& spec = pedal::kParams[pedal::kSplitFirst + k];
        const auto it = vals.find (spec.id);
        setParam (splitParamId (0, k), it != vals.end() ? it->second : spec.def, false);
    }
    board::Chain c = pre;
    if (! a.empty() || ! b.empty()) { board::Node sp; sp.split = 0; sp.a = a; sp.b = b; c.push_back (sp); }
    for (auto& n : post) c.push_back (n);
    applyBoard (c, t);

    // drop the old parameters' entries from the saved state
    auto& st = apvts.state;
    for (int i = st.getNumChildren(); --i >= 0;)
    {
        const auto ch = st.getChild (i);
        if (ch.hasType ("PARAM") && apvts.getParameter (ch.getProperty ("id").toString()) == nullptr) st.removeChild (i, nullptr);
    }
    st.removeProperty ("order", nullptr);
    st.removeProperty ("lanes", nullptr);
}

void PedalForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    std::vector<juce::ValueTree> loopStates;
    for (int i = tree.getNumChildren(); --i >= 0;)
        if (tree.getChild (i).hasType ("LOOP"))
        {
            loopStates.insert (loopStates.begin(), tree.getChild (i).createCopy());
            tree.removeChild (i, nullptr);
        }
    const bool oldVersion = ! tree.hasProperty ("board");
    const auto oldTree = tree.createCopy();
    apvts.replaceState (tree);

    int oldLoopSlot = -1;
    if (oldVersion)
    {
        migrateOldSession (oldTree);
        for (int s : board::slotsIn (getBoard())) if (slotType (s) == pedal::mLoop) oldLoopSlot = s;
    }
    else
    {
        Types t; t.fill (-1);
        const auto ts = juce::StringArray::fromTokens (apvts.state.getProperty ("types").toString(), ",", "");
        for (int s = 0; s < pedal::kMaxSlots && s < ts.size(); ++s)
            t[(size_t) s] = juce::isPositiveAndBelow (ts[s].getIntValue(), (int) pedal::kNumModules) ? ts[s].getIntValue() : -1;
        applyBoard (board::parse (apvts.state.getProperty ("board").toString().toStdString()), t);
    }
    tunerMutes.store ((bool) apvts.state.getProperty ("tunerMute", true));
    loadSnapshotSettings();

    // the plugins in the FX loops, with their settings (plugins must be created on the UI thread)
    juce::WeakReference<PedalForgeProcessor> self (this);
    // Hosts may send the state several times while opening a project: only the last one counts. A loop that already
    // holds the same plugin keeps it and only gets its settings back (if they differ): creating an amp plugin again
    // means loading its model and IR again, which can take many seconds.
    const int gen = ++loopLoadGen;
    auto doLoad = [self, loopStates, oldLoopSlot, gen]
    {
        if (self == nullptr || self->loopLoadGen.load() != gen) return;
        std::array<const juce::ValueTree*, pedal::kMaxSlots> wanted {};
        for (const auto& loop : loopStates)
        {
            const int slot = loop.hasProperty ("slot") ? (int) loop.getProperty ("slot") : oldLoopSlot;
            if (juce::isPositiveAndBelow (slot, pedal::kMaxSlots) && self->slotType (slot) == pedal::mLoop)
                wanted[(size_t) slot] = &loop;
        }
        for (int s = 0; s < pedal::kMaxSlots; ++s)
        {
            auto& lp = self->loops[(size_t) s];
            const auto* loop = wanted[(size_t) s];
            juce::PluginDescription desc;
            if (loop != nullptr)
                if (auto dxml = juce::parseXML (loop->getProperty ("desc").toString()))
                    desc.loadFromXml (*dxml);
            if (loop == nullptr || desc.fileOrIdentifier.isEmpty())
            {
                if (self->hasLoopPlugin (s)) self->unloadLoopPlugin (s);
                continue;
            }
            juce::MemoryBlock plugState;
            plugState.fromBase64Encoding (loop->getProperty ("state").toString());
            if (self->hasLoopPlugin (s) && lp.instance != nullptr
                && lp.desc.createIdentifierString() == desc.createIdentifierString())
            {
                bool changed = false;
                {
                    const juce::ScopedLock sl (lp.stateLock);
                    juce::MemoryBlock now;
                    lp.instance->getStateInformation (now);
                    if (plugState.getSize() > 0 && now != plugState)
                    {
                        lp.instance->setStateInformation (plugState.getData(), (int) plugState.getSize());
                        changed = true;
                    }
                }
                lp.presetName = loop->getProperty ("preset").toString();
                if (changed) self->afterLoopStateChange (s);
                continue;
            }
            if (self->hasLoopPlugin (s)) self->unloadLoopPlugin (s);
            if (self->loadLoopPlugin (s, desc, &plugState).isEmpty())
                lp.presetName = loop->getProperty ("preset").toString();
        }
    };
    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) doLoad();
    else juce::MessageManager::callAsync (doLoad);
}

juce::AudioProcessorEditor* PedalForgeProcessor::createEditor() { return new PedalForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PedalForgeProcessor(); }
