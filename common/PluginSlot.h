#pragma once
// One hosted VST3 plugin (an outboard compressor, a tape machine, a TONE3000 capture ...) that a plugin runs on its own
// audio, with its window, saving and a menu to pick it. Used by VoxChain and MasterForge (PercForge's mixer busses
// and PedalForge's FX Loop have their own copies of the same approach).
// Rules, learnt in PedalForge's FX Loop:
//  - the audio thread only *tries* the lock: loading or swapping a plugin never stalls the audio, the signal passes
//    straight through meanwhile;
//  - plugins are created, shown and destroyed on the message thread; the window goes before the plugin;
//  - the LV2 builds don't host: JUCE runs its own message thread there and closing a project can hang;
//  - JUCE_PLUGINHOST_VST3=1 must be a directory-level add_compile_definitions in the plugin's CMakeLists.txt.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <memory>

namespace forge
{
class PluginSlot : private juce::AsyncUpdater
{
public:
    PluginSlot() { formats.addFormat (new juce::VST3PluginFormat()); }
    ~PluginSlot() override { cancelPendingUpdate(); unload(); }

    // ---- audio thread
    bool inUse() const { return loaded.load() && ! bypassed.load(); }
    int latencyNow() const { return inUse() ? latency.load() : 0; }
    // in place, stereo; false = passed straight through this time
    bool process (float* L, float* R, int n)
    {
        if (! inUse()) return false;
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked() || instance == nullptr)
            return false;
        const int inCh = instance->getTotalNumInputChannels(), outCh = instance->getTotalNumOutputChannels();
        const int ch = juce::jmax (1, inCh, outCh);
        if (ch > buffer.getNumChannels())
            return false;   // never allocate here: wait for the next prepare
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
        if (const int l = instance->getLatencySamples(); l != latency.exchange (l))
            triggerAsyncUpdate();   // the processor reports the new latency on the message thread
        return true;
    }

    // ---- prepareToPlay
    void prepare (double sampleRate, int blockSize)
    {
        sr = sampleRate; block = juce::jmax (32, blockSize);
        const juce::SpinLock::ScopedLockType sl (lock);
        if (instance != nullptr)
        {
            instance->releaseResources();
            instance->prepareToPlay (sr, block);
            latency.store (instance->getLatencySamples());
        }
        sizeBuffer();
    }

    // ---- message thread
    bool canHost = true;               // false in LV2 builds: set from the processor's wrapperType
    juce::String ownName;              // never load this plugin into itself ("VoxChain")
    std::function<void()> onChange;    // loaded / removed / switched / latency may differ: the processor reports latency
    juce::String windowTitle;          // "VoxChain plug-in"
    // Where it sits, when the plugin offers a choice (empty = no choice): e.g. "Before the vocal chain" / "After it"
    juce::String beforeText, afterText;
    std::atomic<bool> after { false };   // read by the audio thread

    bool isLoaded() const { return loaded.load(); }
    bool isOn() const { return ! bypassed.load(); }
    void setOn (bool on) { bypassed.store (! on); changed(); }
    juce::String name() const { return desc.name; }
    int latencySamples() const { return latency.load(); }

    juce::Array<juce::File> findPlugins() const   // VST3 plugins in the usual folders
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
                    if (ownName.isEmpty() || ! f.getFileName().containsIgnoreCase (ownName))
                        found.add (f);
        std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });
        return found;
    }

    juce::String load (const juce::File& vst3, const juce::MemoryBlock* state = nullptr)   // error text, empty = fine
    {
        if (ownName.isNotEmpty() && vst3.getFileName().containsIgnoreCase (ownName))
            return ownName + " can't load itself";
        juce::OwnedArray<juce::PluginDescription> types;
        for (auto* format : formats.getFormats())
            if (format->fileMightContainThisPluginType (vst3.getFullPathName()))
                format->findAllTypesForFile (types, vst3.getFullPathName());
        if (types.isEmpty())
            return vst3.getFileName() + ": couldn't read the plugin";
        for (auto* t : types)   // prefer an effect over an instrument
            if (! t->isInstrument)
                return load (*t, state);
        return load (*types[0], state);
    }

    juce::String load (const juce::PluginDescription& d, const juce::MemoryBlock* state = nullptr)
    {
        if (! canHost)
            return "Plugins can be loaded in the VST3 version only (this is the LV2 one)";
        juce::String error;
        auto inst = formats.createPluginInstance (d, sr, block, error);
        if (inst == nullptr)
            return error.isNotEmpty() ? error : juce::String ("Couldn't load ") + d.name;
        juce::AudioProcessor::BusesLayout stereo;   // ask for stereo in/out if the plugin can do it
        stereo.inputBuses.add (juce::AudioChannelSet::stereo());
        stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        if (inst->getBusCount (true) == 1 && inst->getBusCount (false) == 1 && inst->checkBusesLayoutSupported (stereo))
            inst->setBusesLayout (stereo);
        inst->prepareToPlay (sr, block);
        if (state != nullptr && state->getSize() > 0)
            inst->setStateInformation (state->getData(), (int) state->getSize());
        window.reset();
        {
            const juce::ScopedLock stl (stateLock);
            const juce::SpinLock::ScopedLockType sl (lock);
            std::swap (instance, inst);
            latency.store (instance->getLatencySamples());
            sizeBuffer();
        }
        if (inst != nullptr) inst->releaseResources();   // the previous plugin, freed at the end of this scope
        desc = d;
        loaded.store (true);
        changed();
        return {};
    }

    void unload()
    {
        window.reset();
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock stl (stateLock);
            const juce::SpinLock::ScopedLockType sl (lock);
            loaded.store (false);
            std::swap (old, instance);
            latency.store (0);
        }
        if (old == nullptr) return;
        old->releaseResources();   // destroyed here, outside the locks
        old.reset();
        desc = {};
        bypassed.store (false);
        changed();
    }

    void showWindow()
    {
        if (instance == nullptr) return;
        if (window == nullptr)
        {
            auto* ed = instance->createEditorIfNeeded();
            if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (*instance);
            window = std::make_unique<Window> (windowTitle + ": " + desc.name, ed);
        }
        window->setVisible (true);
        window->toFront (true);
    }

    // saved with the project: which plugin, on or off, its settings. Any thread (the host saves from its own).
    juce::ValueTree save() const
    {
        {
            const juce::ScopedLock pl (pendingLock);
            if (pending.isValid()) return pending.createCopy();   // not loaded yet: keep what the project had
        }
        juce::ValueTree t ("PLUGIN");
        const juce::ScopedLock stl (stateLock);
        if (instance == nullptr) return t;
        t.setProperty ("on", ! bypassed.load(), nullptr);
        t.setProperty ("after", after.load(), nullptr);
        if (auto xml = desc.createXml())
            t.setProperty ("desc", xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
        juce::MemoryBlock mb;
        instance->getStateInformation (mb);
        t.setProperty ("state", mb.toBase64Encoding(), nullptr);
        return t;
    }
    // from the project (any thread): on the message thread at once, otherwise on the next restorePending()
    void restore (const juce::ValueTree& t)
    {
        const auto tree = t.isValid() ? t.createCopy() : juce::ValueTree ("PLUGIN");
        if (juce::MessageManager::existsAndIsCurrentThread())
        {
            { const juce::ScopedLock pl (pendingLock); pending = {}; }
            apply (tree);
        }
        else
        {
            {
                const juce::ScopedLock pl (pendingLock);
                pending = tree;
            }
            triggerAsyncUpdate();
        }
    }
    void restorePending()   // message thread
    {
        juce::ValueTree p;
        {
            const juce::ScopedLock pl (pendingLock);
            std::swap (p, pending);
        }
        if (p.isValid()) apply (p);
    }

    // The button's text and the menu to pick, open, switch off, swap or remove the plugin
    juce::String buttonText() const
    {
        return isLoaded() ? name() + (isOn() ? "" : " (off)") : juce::String ("+ Plug-in");
    }
    void showMenu (juce::Component& target, std::function<void()> afterChange)
    {
        juce::PopupMenu m;
        if (! canHost)
        {
            m.addItem (1, "Plugins can be loaded in the VST3 version only (this is the LV2 one)", false);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
            return;
        }
        menuFiles = findPlugins();
        juce::PopupMenu list;
        for (int i = 0; i < menuFiles.size(); ++i)
            list.addItem (100 + i, menuFiles[i].getFileNameWithoutExtension());
        if (menuFiles.isEmpty())
            list.addItem (2, "No VST3 plugins found in the usual folders", false);
        list.addSeparator();
        list.addItem (99, "Other file...");
        if (isLoaded())
        {
            m.addItem (10, "Open " + name());
            m.addItem (11, isOn() ? "Turn it off (bypass)" : "Turn it on");
            if (beforeText.isNotEmpty())
            {
                m.addItem (13, beforeText, true, ! after.load());
                m.addItem (14, afterText, true, after.load());
            }
            m.addSubMenu ("Replace with", list);
            m.addSeparator();
            m.addItem (12, "Remove");
        }
        else
            m = list;
        juce::Component::SafePointer<juce::Component> safe (&target);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [this, safe, afterChange] (int id)
        {
            auto loadFile = [this, safe, afterChange] (const juce::File& f)
            {
                const auto err = load (f);
                if (err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load the plugin", err);
                else
                    showWindow();   // most need a choice first (TONE3000: which capture)
                if (afterChange) afterChange();
            };
            if (id == 10) showWindow();
            else if (id == 11) setOn (! isOn());
            else if (id == 12) unload();
            else if (id == 13 || id == 14) { after.store (id == 14); changed(); }
            else if (id >= 100 && id - 100 < menuFiles.size()) loadFile (menuFiles[id - 100]);
            else if (id == 99)
            {
                chooser = std::make_unique<juce::FileChooser> ("Choose a VST3 plugin", juce::File(), "*.vst3");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                          | juce::FileBrowserComponent::canSelectDirectories,   // a .vst3 is a folder on Linux and macOS
                                      [loadFile] (const juce::FileChooser& fc)
                                      {
                                          if (fc.getResult() != juce::File()) loadFile (fc.getResult());
                                      });
            }
            if (afterChange) afterChange();
        });
    }

private:
    class Window : public juce::DocumentWindow
    {
    public:
        Window (const juce::String& title, juce::AudioProcessorEditor* editor)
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

    void changed() { if (onChange) onChange(); }
    void handleAsyncUpdate() override { restorePending(); changed(); }
    void sizeBuffer()   // under 'lock'
    {
        const int ch = instance != nullptr ? juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()) : 2;
        buffer.setSize (juce::jmax (2, ch), block, false, true, false);
    }
    void apply (const juce::ValueTree& t)
    {
        if (! t.hasProperty ("desc")) { unload(); return; }
        juce::PluginDescription d;
        if (auto xml = juce::parseXML (t.getProperty ("desc").toString()))
            d.loadFromXml (*xml);
        juce::MemoryBlock mb;
        mb.fromBase64Encoding (t.getProperty ("state").toString());
        const auto err = load (d, &mb);
        if (err.isNotEmpty())
            juce::Logger::outputDebugString ("[" + windowTitle + "] " + err);
        else
        {
            after.store ((bool) t.getProperty ("after", false));
            setOn ((bool) t.getProperty ("on", true));
        }
    }

    juce::AudioPluginFormatManager formats;
    juce::SpinLock lock;
    juce::CriticalSection stateLock;
    mutable juce::CriticalSection pendingLock;
    juce::ValueTree pending;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    std::atomic<int> latency { 0 };
    std::atomic<bool> loaded { false }, bypassed { false };
    double sr = 48000.0;
    int block = 512;
    juce::PluginDescription desc;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    std::unique_ptr<Window> window;
    juce::Array<juce::File> menuFiles;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace forge
