#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout PedalForgeProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;
    for (int i = 0; i < pedal::kNumParams; ++i)
    {
        const auto& s = pedal::kParams[i];
        // automation names: "Delay Time", "Delay On", "Input"...
        String name (s.name);
        if (s.module >= 0)
        {
            const String mod (pedal::kModules[s.module].name);
            name = i == pedal::kOnParam[s.module] ? mod + " On" : mod + " " + name;
        }
        else if (s.module == pedal::kSplitBlock) name = "Split " + name;
        else if (s.module == pedal::kMergeBlock) name = "Merge " + name;
        const ParameterID id { s.id, 1 };

        switch (s.kind)
        {
            case pedal::kBool:
                params.push_back (std::make_unique<AudioParameterBool> (id, name, s.def > 0.5f));
                break;
            case pedal::kChoice:
                params.push_back (std::make_unique<AudioParameterChoice> (id, name, StringArray::fromTokens (s.choices, "|", ""),
                                                                          (int) s.def));
                break;
            case pedal::kFloat:
            default:
            {
                NormalisableRange<float> range (s.min, s.max);
                if (s.centre > 0.0f) range.setSkewForCentre (s.centre);
                params.push_back (std::make_unique<AudioParameterFloat> (id, name, range, s.def,
                                                                         AudioParameterFloatAttributes().withLabel (s.unit)));
            }
        }
    }
    return { params.begin(), params.end() };
}

PedalForgeProcessor::PedalForgeProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < pedal::kNumParams; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (pedal::kParams[i].id);
    setOrder (pedal::kDefaultOrder);
    // register the VST3 loader explicitly (doesn't depend on what addDefaultFormats() decides for plugin builds)
   #if JUCE_PLUGINHOST_VST3
    pluginFormats.addFormat (new juce::VST3PluginFormat());
   #else
    #error "PedalForge's FX Loop needs JUCE_PLUGINHOST_VST3=1 (it's set in CMakeLists.txt): delete the build folder and build again"
   #endif
    engine.setLoopHost (&hostedLoop);
}

PedalForgeProcessor::~PedalForgeProcessor()
{
    cancelPendingUpdate();
    loopWindow.reset();                      // the hosted plugin's window must go before the plugin itself
    engine.setLoopHost (nullptr);
    const juce::SpinLock::ScopedLockType sl (hostedLoop.lock);
    hostedLoop.instance.reset();
}

// ------------------------------------------------------------------ FX loop hosting

void HostedLoop::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate; block = juce::jmax (32, blockSize);
    const juce::SpinLock::ScopedLockType sl (lock);   // the audio thread uses 'buffer' under this lock too
    if (instance != nullptr)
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

juce::String PedalForgeProcessor::loadLoopPlugin (const juce::File& vst3, const juce::MemoryBlock* state)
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
            return loadLoopPlugin (*t, state);
    return loadLoopPlugin (*types[0], state);
}

juce::String PedalForgeProcessor::loadLoopPlugin (const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    juce::String error;
    const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    const int bs = juce::jmax (32, getBlockSize() > 0 ? getBlockSize() : 512);
    auto inst = pluginFormats.createPluginInstance (desc, sr, bs, error);
    if (inst == nullptr)
        return error.isNotEmpty() ? error : juce::String ("Couldn't load ") + desc.name;

    // ask for stereo in/out if the plugin can do it
    juce::AudioProcessor::BusesLayout stereo;
    stereo.inputBuses.add (juce::AudioChannelSet::stereo());
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    if (inst->getBusCount (true) == 1 && inst->getBusCount (false) == 1 && inst->checkBusesLayoutSupported (stereo))
        inst->setBusesLayout (stereo);
    inst->prepareToPlay (sr, bs);
    if (state != nullptr && state->getSize() > 0)
        inst->setStateInformation (state->getData(), (int) state->getSize());

    loopWindow.reset();
    {
        const juce::SpinLock::ScopedLockType sl (hostedLoop.lock);
        std::swap (hostedLoop.instance, inst);
        hostedLoop.latency.store (hostedLoop.instance->getLatencySamples());
    }
    hostedLoop.prepare (sr, bs);
    if (inst != nullptr) inst->releaseResources();      // the previous plugin, freed at the end of this scope
    loopDesc = desc;
    loopPresetName = {};
    loopLoaded.store (true);
    handleAsyncUpdate();
    return {};
}

void PedalForgeProcessor::unloadLoopPlugin()
{
    loopWindow.reset();
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::SpinLock::ScopedLockType sl (hostedLoop.lock);
        std::swap (old, hostedLoop.instance);
        hostedLoop.latency.store (0);
    }
    loopLoaded.store (false);
    loopDesc = {};
    loopPresetName = {};
    handleAsyncUpdate();
}

// ---- FX loop presets
// Two kinds: the hosted plugin's own programs (if it has any), and snapshots you save here. A snapshot is the
// plugin's complete state (for TONE3000: the model, IR and every knob), stored as a file per preset in
//   Linux:   ~/.config/PedalForge/LoopPresets/<plugin>/
//   Windows: %APPDATA%\PedalForge\LoopPresets\<plugin>\
//   macOS:   ~/Library/PedalForge/LoopPresets/<plugin>/
// Loading a preset doesn't lock the audio: VST3 plugins accept state changes while they play (hosts do this
// all the time), so the amp keeps sounding instead of dropping to the clean signal.
juce::File PedalForgeProcessor::loopPresetFolder() const
{
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    return base.getChildFile ("PedalForge").getChildFile ("LoopPresets")
               .getChildFile (juce::File::createLegalFileName (loopDesc.name.isNotEmpty() ? loopDesc.name : "Unknown"));
}

juce::StringArray PedalForgeProcessor::getLoopPrograms() const
{
    juce::StringArray out;
    if (auto* p = hostedLoop.instance.get())
        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            auto n = p->getProgramName (i).trim();
            out.add (n.isNotEmpty() ? n : "Program " + juce::String (i + 1));
        }
    if (out.size() == 1) out.clear();   // a single program is just "the current settings"
    return out;
}

void PedalForgeProcessor::setLoopProgram (int index)
{
    if (auto* p = hostedLoop.instance.get())
        if (juce::isPositiveAndBelow (index, p->getNumPrograms()))
        {
            p->setCurrentProgram (index);
            loopPresetName = getLoopPrograms()[index];
            afterLoopStateChange();
        }
}

juce::StringArray PedalForgeProcessor::getLoopSnapshots() const
{
    juce::StringArray out;
    if (! hasLoopPlugin()) return out;
    for (const auto& f : loopPresetFolder().findChildFiles (juce::File::findFiles, false, "*.pfloop"))
        out.add (f.getFileNameWithoutExtension());
    out.sortNatural();
    return out;
}

juce::String PedalForgeProcessor::saveLoopSnapshot (const juce::String& name)
{
    auto* p = hostedLoop.instance.get();
    if (p == nullptr) return "No plugin in the loop";
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return "Give the preset a name";
    juce::MemoryBlock mb;
    p->getStateInformation (mb);
    auto dir = loopPresetFolder();
    if (! dir.createDirectory()) return "Couldn't create " + dir.getFullPathName();
    if (! dir.getChildFile (clean + ".pfloop").replaceWithData (mb.getData(), mb.getSize()))
        return "Couldn't write the preset file";
    loopPresetName = clean;
    return {};
}

juce::String PedalForgeProcessor::loadLoopSnapshot (const juce::String& name)
{
    auto* p = hostedLoop.instance.get();
    if (p == nullptr) return "No plugin in the loop";
    juce::MemoryBlock mb;
    if (! loopPresetFolder().getChildFile (name + ".pfloop").loadFileAsData (mb) || mb.getSize() == 0)
        return "Couldn't read the preset " + name;
    p->setStateInformation (mb.getData(), (int) mb.getSize());
    loopPresetName = name;
    afterLoopStateChange();
    return {};
}

void PedalForgeProcessor::deleteLoopSnapshot (const juce::String& name)
{
    loopPresetFolder().getChildFile (name + ".pfloop").deleteFile();
    if (loopPresetName == name) loopPresetName = {};
}

void PedalForgeProcessor::afterLoopStateChange()
{
    if (auto* p = hostedLoop.instance.get())
        hostedLoop.latency.store (p->getLatencySamples());
    handleAsyncUpdate();
    if (loopWindow != nullptr) loopWindow->repaint();
}

void PedalForgeProcessor::showLoopWindow()
{
    if (hostedLoop.instance == nullptr)
        return;
    if (loopWindow == nullptr)
    {
        auto* ed = hostedLoop.instance->createEditorIfNeeded();
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (*hostedLoop.instance);
        loopWindow = std::make_unique<LoopWindow> ("FX Loop: " + loopDesc.name, ed);
    }
    loopWindow->setVisible (true);
    loopWindow->toFront (true);
}

void PedalForgeProcessor::handleAsyncUpdate()
{
    const int lat = engine.latency();
    reportedLatency.store (lat);
    setLatencySamples (lat);
}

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
        engine.params[i] = raw[(size_t) i]->load();
    hostedLoop.prepare (sampleRate, samplesPerBlock);
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.setSize (1, juce::jmax (1, samplesPerBlock));
    setLatencySamples (engine.latency());
    reportedLatency.store (engine.latency());
}

void PedalForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();

    for (int i = 0; i < pedal::kNumParams; ++i)
        engine.params[i] = raw[(size_t) i]->load();

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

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

    engine.process (L, R, n, bpm);
    if (engine.latency() != reportedLatency.load())
        triggerAsyncUpdate();   // the hosted plugin changed its latency

    if (outCh < 2)   // mono out: fold the stereo effects back down
        for (int i = 0; i < n; ++i)
            L[i] = 0.5f * (L[i] + R[i]);
}

void PedalForgeProcessor::setOrder (const std::array<int, pedal::kNumModules>& order)
{
    setLayout (order, getLanes());
}

void PedalForgeProcessor::setLayout (const pedal::Engine::Order& order, const pedal::Engine::Lanes& lanes)
{
    engine.setLayout (order, lanes);
    juce::StringArray s, l;
    for (int m : order) s.add (juce::String (m));
    for (int v : lanes) l.add (juce::String (v));
    apvts.state.setProperty ("order", s.joinIntoString (","), nullptr);
    apvts.state.setProperty ("lanes", l.joinIntoString (","), nullptr);
}

std::array<std::vector<int>, 4> PedalForgeProcessor::getLaneLists() const
{
    std::array<std::vector<int>, 4> out;
    const auto lanes = getLanes();
    for (int m : getOrder())
        if (juce::isPositiveAndBelow (m, (int) pedal::kNumModules))
            out[(size_t) lanes[(size_t) m]].push_back (m);
    return out;
}

void PedalForgeProcessor::moveModule (int module, int lane, int indexInLane)
{
    auto lists = getLaneLists();
    for (auto& l : lists) l.erase (std::remove (l.begin(), l.end(), module), l.end());
    auto& dst = lists[(size_t) juce::jlimit (0, 3, lane)];
    dst.insert (dst.begin() + juce::jlimit (0, (int) dst.size(), indexInLane), module);
    setLaneLists (lists);
}

void PedalForgeProcessor::moveToNewPath (int module, int lane, int splitAt)
{
    // no paths yet: the first splitAt pedals of the chain stay before the split, the rest go after the merge
    auto lists = getLaneLists();
    std::vector<int> main;
    for (int ln : { pedal::kLanePre, pedal::kLaneA, pedal::kLaneB, pedal::kLanePost })
        for (int m : lists[(size_t) ln]) if (m != module) main.push_back (m);
    for (auto& l : lists) l.clear();
    splitAt = juce::jlimit (0, (int) main.size(), splitAt);
    lists[pedal::kLanePre].assign (main.begin(), main.begin() + splitAt);
    lists[pedal::kLanePost].assign (main.begin() + splitAt, main.end());
    lists[(size_t) (lane == pedal::kLaneA ? pedal::kLaneA : pedal::kLaneB)].push_back (module);
    setLaneLists (lists);
}

void PedalForgeProcessor::moveToLane (int module, int lane)
{
    if (! hasParallelPaths() && (lane == pedal::kLaneA || lane == pedal::kLaneB))
    {
        const auto o = getOrder();
        moveToNewPath (module, lane, (int) (std::find (o.begin(), o.end(), module) - o.begin()));
        return;
    }
    const auto lists = getLaneLists();
    moveModule (module, lane, lane == pedal::kLanePost ? 0 : (int) lists[(size_t) lane].size());
}

void PedalForgeProcessor::setLaneLists (std::array<std::vector<int>, 4> lists)
{
    // with both paths empty there's nothing to split: it's one plain chain again
    if (lists[pedal::kLaneA].empty() && lists[pedal::kLaneB].empty())
    {
        lists[pedal::kLanePre].insert (lists[pedal::kLanePre].end(), lists[pedal::kLanePost].begin(), lists[pedal::kLanePost].end());
        lists[pedal::kLanePost].clear();
    }
    pedal::Engine::Order order {};
    pedal::Engine::Lanes lanes {};
    size_t k = 0;
    for (int ln = 0; ln < 4; ++ln)
        for (int m : lists[(size_t) ln]) { order[k++] = m; lanes[(size_t) m] = ln; }
    setLayout (order, lanes);
}

void PedalForgeProcessor::moveModule (int module, int newIndex)
{
    auto order = getOrder();
    std::vector<int> v (order.begin(), order.end());
    v.erase (std::remove (v.begin(), v.end(), module), v.end());
    newIndex = juce::jlimit (0, (int) v.size(), newIndex);
    v.insert (v.begin() + newIndex, module);
    std::copy (v.begin(), v.end(), order.begin());
    setOrder (order);
}

juce::String PedalForgeProcessor::pollLearn()
{
    if (engine.learnState.load() != 2)
        return {};
    engine.learnState.store (0);
    static const char* names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int key = engine.learnedKey.load(), minor = engine.learnedMinor.load();
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    set ("hmKey", (float) key);
    const int mode = (int) apvts.getRawParameterValue ("hmMode")->load();
    if (minor == 1 && ! pedal::scaleIsMinor (mode)) set ("hmMode", 5.0f);        // switch to natural minor
    if (minor == 0 && (pedal::scaleIsMinor (mode) || mode == 12)) set ("hmMode", 0.0f);   // switch to major
    if (minor < 0)
        return "Learned root: " + juce::String (names[key]) + " (scale unchanged)";
    return "Learned key: " + juce::String (names[key]) + (minor ? " minor" : " major");
}

const juce::String PedalForgeProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, pedal::kNumPresets) ? juce::String (pedal::kPresets[index].name) : juce::String();
}

void PedalForgeProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, pedal::kNumPresets))
        return;
    currentPreset = index;
    const auto& pr = pedal::kPresets[index];

    auto set = [this] (int i, float v)
    {
        if (auto* p = apvts.getParameter (pedal::kParams[i].id))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    // everything back to default with all pedals off (input/output/trails are kept)
    // (the FX loop and its plugin stay as they are: changing pedal presets never removes your amp)
    for (int i = 0; i < pedal::kNumParams; ++i)
        if (pedal::kParams[i].module != -1 && pedal::kParams[i].module != pedal::mLoop)
            set (i, pedal::kParams[i].def);
    for (int m = 0; m < pedal::kNumModules; ++m)
        if (m != pedal::mLoop)
            set (pedal::kOnParam[m], 0.0f);

    pedal::Engine::Lanes lanes {};   // the FX loop goes back into the main chain (a lone amp on a path would sit next to a dry path)
    for (const auto& tok : juce::StringArray::fromTokens (pr.settings, " ", ""))
    {
        const auto key = tok.upToFirstOccurrenceOf ("=", false, false);
        if (key == "pathA" || key == "pathB")
        {
            for (const auto& m : juce::StringArray::fromTokens (tok.fromFirstOccurrenceOf ("=", false, false), ",", ""))
                if (juce::isPositiveAndBelow (m.getIntValue(), (int) pedal::kNumModules) && m.getIntValue() != pedal::mLoop)
                    lanes[(size_t) m.getIntValue()] = key == "pathA" ? pedal::kLaneA : pedal::kLaneB;
            continue;
        }
        const int idx = pedal::paramIndex (tok.upToFirstOccurrenceOf ("=", false, false).toStdString());
        if (idx >= 0)
            set (idx, tok.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    }
    // apply the preset's order, but keep the FX loop at the position the user gave it
    auto order = pr.order;
    const auto current = getOrder();
    const int loopSlot = (int) (std::find (current.begin(), current.end(), (int) pedal::mLoop) - current.begin());
    std::vector<int> v;
    for (int m : order) if (m != pedal::mLoop) v.push_back (m);
    v.insert (v.begin() + juce::jlimit (0, (int) v.size(), loopSlot), pedal::mLoop);
    std::copy (v.begin(), v.end(), order.begin());
    // pedals after the paths go to Post, before them stay Pre (keeps the chain reading left to right)
    bool seenPath = false;
    for (int m : order)
    {
        if (lanes[(size_t) m] == pedal::kLaneA || lanes[(size_t) m] == pedal::kLaneB) seenPath = true;
        else if (seenPath && m != pedal::mLoop) lanes[(size_t) m] = pedal::kLanePost;
    }
    setLayout (order, lanes);
}

void PedalForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("LOOP"), nullptr);
    if (loopLoaded.load())
    {
        juce::MemoryBlock plugState;
        {
            const juce::SpinLock::ScopedLockType sl (hostedLoop.lock);
            if (hostedLoop.instance != nullptr) hostedLoop.instance->getStateInformation (plugState);
        }
        juce::ValueTree loop ("LOOP");
        if (auto xml = loopDesc.createXml())
            loop.setProperty ("desc", xml->toString(), nullptr);
        loop.setProperty ("state", plugState.toBase64Encoding(), nullptr);
        loop.setProperty ("preset", loopPresetName, nullptr);
        state.appendChild (loop, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PedalForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto loop = tree.getChildWithName ("LOOP").createCopy();
    tree.removeChild (tree.getChildWithName ("LOOP"), nullptr);
    apvts.replaceState (tree);

    // reload the plugin that was in the FX loop, with its settings (plugins must be created on the UI thread)
    if (loop.isValid())
    {
        juce::PluginDescription desc;
        if (auto dxml = juce::parseXML (loop.getProperty ("desc").toString()))
            desc.loadFromXml (*dxml);
        juce::MemoryBlock plugState;
        plugState.fromBase64Encoding (loop.getProperty ("state").toString());
        juce::WeakReference<PedalForgeProcessor> self (this);
        const auto presetName = loop.getProperty ("preset").toString();
        auto doLoad = [self, desc, plugState, presetName]
        {
            if (self != nullptr && desc.fileOrIdentifier.isNotEmpty())
                if (self->loadLoopPlugin (desc, &plugState).isEmpty())
                    self->loopPresetName = presetName;
        };
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) doLoad();
        else juce::MessageManager::callAsync (doLoad);
    }

    // restore the chain order (any missing pedals are appended, so old sessions stay valid)
    std::array<int, pedal::kNumModules> order {};
    std::vector<int> v;
    for (const auto& t : juce::StringArray::fromTokens (apvts.state.getProperty ("order").toString(), ",", ""))
    {
        const int m = t.getIntValue();
        if (juce::isPositiveAndBelow (m, (int) pedal::kNumModules) && std::find (v.begin(), v.end(), m) == v.end())
            v.push_back (m);
    }
    // pedals added in newer versions go in at their usual place in the default order
    for (size_t di = 0; di < pedal::kDefaultOrder.size(); ++di)
    {
        const int m = pedal::kDefaultOrder[di];
        if (std::find (v.begin(), v.end(), m) != v.end()) continue;
        auto insertAt = v.end();
        for (size_t later = di + 1; later < pedal::kDefaultOrder.size(); ++later)
        {
            auto it = std::find (v.begin(), v.end(), pedal::kDefaultOrder[later]);
            if (it != v.end()) { insertAt = it; break; }
        }
        v.insert (insertAt, m);
    }
    std::copy (v.begin(), v.end(), order.begin());
    pedal::Engine::Lanes lanes {};
    const auto lt = juce::StringArray::fromTokens (apvts.state.getProperty ("lanes").toString(), ",", "");
    for (int m = 0; m < (int) pedal::kNumModules && m < lt.size(); ++m)
        lanes[(size_t) m] = juce::jlimit (0, 3, lt[m].getIntValue());
    setLayout (order, lanes);
}

juce::AudioProcessorEditor* PedalForgeProcessor::createEditor() { return new PedalForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PedalForgeProcessor(); }
