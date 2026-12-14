#pragma once
// The Grooves page: HUMANIZE (live timing / velocity variation of all drum MIDI) on top; pick a folder of MIDI files, every .mid in it (and its subfolders) is listed. Click one to hear it on
// the kit, see its notes per drum, and drag it into the DAW ("Drag to track" handle or the picture) or save it as a .mid. The folder is a user setting, not part of the project.

#include "PluginProcessor.h"
#include "HardwareLook.h"

// Reads a MIDI file: every track's note-ons in seconds, the length rounded up to whole bars
inline std::shared_ptr<perc::GrooveSeq> loadGroove (const juce::File& f)
{
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
        return nullptr;
    mf.convertTimestampTicksToSeconds();
    auto seq = std::make_shared<perc::GrooveSeq>();
    double secPerQuarter = 0.5;
    int num = 4, den = 4;
    bool tempoFound = false, sigFound = false;
    for (int t = 0; t < mf.getNumTracks(); ++t)
        for (const auto* ev : *mf.getTrack (t))
        {
            const auto& m = ev->message;
            if (m.isTempoMetaEvent() && ! tempoFound) { secPerQuarter = m.getTempoSecondsPerQuarterNote(); tempoFound = true; }
            if (m.isTimeSignatureMetaEvent() && ! sigFound) { m.getTimeSignatureInfo (num, den); sigFound = true; }
            if (m.isNoteOn() && m.getVelocity() > 0)
                seq->events.push_back ({ m.getTimeStamp(), m.getNoteNumber(), m.getFloatVelocity() });
        }
    if (seq->events.empty())
        return nullptr;
    std::sort (seq->events.begin(), seq->events.end(), [] (const auto& a, const auto& b) { return a.time < b.time; });
    seq->bpm = 60.0 / juce::jmax (0.05, secPerQuarter);
    const double barSec = secPerQuarter * 4.0 * num / juce::jmax (1, den);
    seq->bars = juce::jmax (1, (int) std::ceil ((seq->events.back().time + 0.02) / barSec - 1.0e-6));
    seq->length = seq->bars * barSec;
    return seq;
}

// A button-like handle: press and drag it onto a track in the DAW to drop the selected groove there as a MIDI item
class GrooveDragHandle : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<juce::File()> fileToDrag;

    void paint (juce::Graphics& g) override
    {
        const bool on = fileToDrag != nullptr && fileToDrag().existsAsFile();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour ((on ? Colours::accent2 : Colours::outline).withAlpha (isMouseOver() && on ? 0.55f : 0.3f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? Colours::accent2 : Colours::outline);
        g.drawRoundedRectangle (r, 4.0f, 1.2f);
        // grip dots
        g.setColour (on ? Colours::text : Colours::dimText);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j)
                g.fillEllipse (r.getX() + 8.0f + 5.0f * (float) j, r.getCentreY() - 6.0f + 5.0f * (float) i, 2.5f, 2.5f);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("Drag to track", r.withTrimmedLeft (22.0f), juce::Justification::centred);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 4 || fileToDrag == nullptr)
            return;
        const auto f = fileToDrag();
        if (! f.existsAsFile())
            return;
        dragging = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ dragAddress (f) }, false, this,
                                                                   [safe = juce::Component::SafePointer<GrooveDragHandle> (this)]
                                                                   { if (safe != nullptr) safe->dragging = false; });
    }
    juce::MouseCursor getMouseCursor() override { return juce::MouseCursor::DraggingHandCursor; }

    // What is handed to the DAW: a copy with a plain name (letters, digits, - and _), as an escaped file:// address.
    // JUCE on Linux passes paths unescaped, and REAPER then fails on spaces and the like ("Could not import items").
    static juce::String dragAddress (const juce::File& f)
    {
        juce::String name;
        for (auto c : f.getFileNameWithoutExtension())
            name << (juce::CharacterFunctions::isLetterOrDigit (c) || c == '-' || c == '_' ? juce::String::charToString (c) : "_");
        const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PercForge").getChildFile ("Dragged grooves");
        dir.createDirectory();
        auto copy = dir.getChildFile (name.substring (0, 80) + ".mid");
        if (! f.copyFileTo (copy))
            copy = f;
       #if JUCE_LINUX || JUCE_BSD
        return juce::URL (copy).toString (false) + "\r\n";
       #else
        return copy.getFullPathName();
       #endif
    }

private:
    bool dragging = false;
};

class GroovesView : public juce::Component, private juce::ListBoxModel
{
public:
    explicit GroovesView (PercForgeProcessor& p) : proc (p)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "PercForge";
        o.filenameSuffix = ".settings";
        o.folderName = "PercForge";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);

        dragHandle.fileToDrag = [this] { return selectedFile(); };
        dragHandle.setTooltip ("Press here and drag onto a track (or the empty space below the tracks) to put this groove in your song");
        addAndMakeVisible (dragHandle);
        saveButton.setTooltip ("Save this groove as a .mid file, e.g. into your project folder. In REAPER: Insert > Media file.");
        saveButton.onClick = [this] { saveGroove(); };
        for (auto* b : { &openButton, &playButton, &loopButton, &revealButton, &saveButton })
        {
            if (b != &loopButton) b->getProperties().set ("noLed", true);
            addAndMakeVisible (b);
        }
        openButton.onClick = [this] { chooseFolder(); };
        revealButton.onClick = [this] { if (folder.isDirectory()) folder.startAsProcess(); };
        playButton.onClick = [this]
        {
            if (proc.groovePlayer.nowPlaying() != nullptr) proc.groovePlayer.stop();
            else play (list.getSelectedRow());
        };
        loopButton.setClickingTogglesState (true);
        loopButton.setToggleState (true, juce::dontSendNotification);
        loopButton.onClick = [this] { proc.groovePlayer.setLoop (loopButton.getToggleState()); };
        autoPlay.setToggleState (true, juce::dontSendNotification);
        autoPlay.setColour (juce::ToggleButton::textColourId, Colours::dimText);
        addAndMakeVisible (autoPlay);

        // Humanize: works on everything that plays the kit (your MIDI items, live playing, this page's preview)
        humButton.setClickingTogglesState (true);
        humButton.setTooltip ("Live timing and velocity variation of the drum MIDI. Your MIDI items are never changed: "
                              "switch it off and you hear them exactly as written. Notes can land early too: PercForge "
                              "asks the DAW to send the MIDI 'Lookahead' earlier while this is on.");
        addAndMakeVisible (humButton);
        humOnAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "humOn", humButton);
        const char* names[] { "Timing", "Feel", "Snare", "Hats", "Kick tight", "Velocity", "Drift", "Strength", "Repeats", "Lookahead" };
        const char* tips[] {
            "Random timing spread (ms)",
            "Whole kit: - rushes, + lays back (ms)",
            "Snare: + drags behind the beat, - pushes ahead (ms)",
            "Hi-hats and ride: + drag, - push (ms)",
            "How locked the kick stays to the grid (1 = exactly on it)",
            "Random velocity (%)",
            "Slow ups and downs in energy, like a real player (%)",
            "Every hit harder or softer (%)",
            "Quick repeats of the same drum come out softer (%)",
            "How early the DAW sends the MIDI, so notes can also land early. Bigger than your biggest push; adds this much delay when playing live" };
        for (size_t i = 0; i < humKnobs.size(); ++i)
        {
            auto& k = humKnobs[i];
            k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
            k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            k.slider.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent2);
            k.slider.setTooltip (tips[i]);
            k.label.setText (names[i], juce::dontSendNotification);
            k.label.setJustificationType (juce::Justification::centred);
            k.label.setFont (juce::FontOptions (11.0f));
            k.label.setColour (juce::Label::textColourId, Colours::dimText);
            addAndMakeVisible (k.slider);
            addAndMakeVisible (k.label);
            k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                proc.apvts, PercForgeProcessor::kHumanSpecs[i].id, k.slider);
        }

        filter.setTextToShowWhenEmpty ("filter: e.g. jazz, fill, 7-8", Colours::dimText);
        filter.onTextChange = [this] { applyFilter(); };
        addAndMakeVisible (filter);

        list.setModel (this);
        list.setRowHeight (22);
        list.setColour (juce::ListBox::backgroundColourId, Colours::lcd.withAlpha (0.85f));
        list.setColour (juce::ListBox::outlineColourId, Colours::outline);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        setFolder (juce::File (settings->getValue ("midiFolder")));
    }

    ~GroovesView() override
    {
        proc.groovePlayer.stop();   // closing the window stops the preview
    }

    void tick()
    {
        const bool playing = proc.groovePlayer.nowPlaying() != nullptr;
        playButton.setButtonText (playing ? "Stop" : "Play");
        if (playing || wasPlaying)
            repaint (rollRect);
        wasPlaying = playing;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Colours::lcd.withAlpha (0.55f));
        g.fillRoundedRectangle (humRect.toFloat(), 6.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (humRect.toFloat(), 6.0f, 1.0f);
        g.setColour (Colours::dimText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (savedMessage.isNotEmpty() ? savedMessage
                    : folder.isDirectory() ? folder.getFullPathName() + "   (" + juce::String (files.size()) + " MIDI files)"
                                           : juce::String ("Choose a folder with MIDI drum grooves (.mid). Subfolders are included."),
                    folderRect, juce::Justification::centredLeft, true);
        drawRoll (g, rollRect);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        humRect = r.removeFromTop (78);
        {
            auto h = humRect.reduced (4, 4);
            humButton.setBounds (h.removeFromLeft (110).withSizeKeepingCentre (110, 28));
            h.removeFromLeft (8);
            const int w = h.getWidth() / (int) humKnobs.size();
            for (auto& k : humKnobs)
            {
                auto cell = h.removeFromLeft (w);
                k.label.setBounds (cell.removeFromTop (13));
                k.slider.setBounds (cell);
            }
        }
        r.removeFromTop (8);
        auto top = r.removeFromTop (28);
        openButton.setBounds (top.removeFromLeft (170).reduced (0, 2));
        top.removeFromLeft (6);
        revealButton.setBounds (top.removeFromLeft (110).reduced (0, 2));
        top.removeFromLeft (10);
        folderRect = top;
        r.removeFromTop (6);
        auto bar = r.removeFromTop (28);
        playButton.setBounds (bar.removeFromLeft (80).reduced (0, 2));
        bar.removeFromLeft (6);
        loopButton.setBounds (bar.removeFromLeft (80).reduced (0, 2));
        bar.removeFromLeft (10);
        autoPlay.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (10);
        dragHandle.setBounds (bar.removeFromLeft (140).reduced (0, 1));
        bar.removeFromLeft (6);
        saveButton.setBounds (bar.removeFromLeft (100).reduced (0, 2));
        filter.setBounds (bar.removeFromRight (260).reduced (0, 2));
        r.removeFromTop (6);
        rollRect = r.removeFromBottom (juce::jmax (180, r.getHeight() * 2 / 5));
        r.removeFromBottom (6);
        list.setBounds (r);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        // drag the selected groove out of the picture, into the DAW
        if (rollRect.contains (e.getMouseDownPosition()) && e.getDistanceFromDragStart() > 6 && ! dragging)
            if (auto f = selectedFile(); f.existsAsFile())
            {
                dragging = true;
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ GrooveDragHandle::dragAddress (f) }, false, this,
                                                                           [this] { dragging = false; });
            }
    }

private:
    void saveGroove()
    {
        const auto f = selectedFile();
        if (! f.existsAsFile()) return;
        const juce::File start (settings->getValue ("saveFolder", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName()));
        chooser = std::make_unique<juce::FileChooser> ("Save groove as MIDI", start.getChildFile (f.getFileName()), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, f] (const juce::FileChooser& fc)
                              {
                                  auto dest = fc.getResult();
                                  if (dest == juce::File()) return;
                                  if (! dest.hasFileExtension ("mid;midi")) dest = dest.withFileExtension ("mid");
                                  settings->setValue ("saveFolder", dest.getParentDirectory().getFullPathName());
                                  settings->saveIfNeeded();
                                  savedMessage = f.copyFileTo (dest) ? "Saved " + dest.getFullPathName()
                                                                     : "Could not save to " + dest.getFullPathName();
                                  repaint();
                              });
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Folder with MIDI grooves", folder.isDirectory() ? folder : juce::File());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (! f.isDirectory()) return;
                                  settings->setValue ("midiFolder", f.getFullPathName());
                                  settings->saveIfNeeded();
                                  setFolder (f);
                              });
    }

    void setFolder (const juce::File& f)
    {
        folder = f;
        files.clear();
        if (folder.isDirectory())
        {
            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.mid;*.midi;*.MID;*.MIDI"))
            {
                files.add (entry.getFile());
                if (files.size() >= 20000) break;   // a whole library is fine; a whole disk is not
            }
            files.sort();
        }
        applyFilter();
        repaint();
    }

    void applyFilter()
    {
        shown.clear();
        const auto words = juce::StringArray::fromTokens (filter.getText().toLowerCase(), " ", "");
        for (int i = 0; i < files.size(); ++i)
        {
            const auto name = files[i].getRelativePathFrom (folder).toLowerCase();
            bool ok = true;
            for (const auto& w : words) ok = ok && name.contains (w);
            if (ok) shown.add (i);
        }
        list.updateContent();
        list.repaint();
    }

    juce::File selectedFile() const
    {
        const int row = list.getSelectedRow();
        return juce::isPositiveAndBelow (row, shown.size()) ? files[shown[row]] : juce::File();
    }

    void play (int row)
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        if (current == nullptr) select (row);
        if (current == nullptr) return;
        proc.groovePlayer.setLoop (loopButton.getToggleState());
        proc.playGroove (current);   // the processor keeps it alive while the audio thread plays it
    }

    void select (int row)
    {
        current = juce::isPositiveAndBelow (row, shown.size()) ? loadGroove (files[shown[row]]) : nullptr;
        repaint (rollRect);
    }

    // ListBoxModel
    int getNumRows() override { return shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        if (selected) g.fillAll (Colours::accent2.withAlpha (0.25f));
        const auto f = files[shown[row]];
        const auto dir = f.getParentDirectory().getRelativePathFrom (folder);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (Colours::dimText);
        int x = 8;
        if (dir != ".")
        {
            const auto d = dir + "/";
            const int dw = juce::jmin (w / 2, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), d) + 2);
            g.drawText (d, x, 0, dw, h, juce::Justification::centredLeft, true);
            x += dw;
        }
        g.setColour (selected ? Colours::text : Colours::text.withAlpha (0.85f));
        g.drawText (f.getFileNameWithoutExtension(), x, 0, w - x - 8, h, juce::Justification::centredLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        savedMessage.clear();
        dragHandle.repaint();
        const bool wasOn = proc.groovePlayer.nowPlaying() != nullptr;
        select (row);
        if (current != nullptr && (autoPlay.getToggleState() || wasOn))
        {
            proc.groovePlayer.setLoop (loopButton.getToggleState());
            proc.playGroove (current);
        }
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { play (row); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override { return {}; }

    // the selected groove's notes: one lane per drum, named after the pad that plays it
    void drawRoll (juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour (Colours::lcd.withAlpha (0.9f));
        g.fillRoundedRectangle (area.toFloat(), 6.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (area.toFloat(), 6.0f, 1.0f);
        if (current == nullptr)
        {
            g.setColour (Colours::dimText);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText ("Click a groove to hear it on this kit. Then use \"Drag to track\" (or drag this picture) to put it in your song.", area, juce::Justification::centred);
            return;
        }
        auto r = area.reduced (8);
        auto head = r.removeFromTop (16);
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (selectedFile().getFileNameWithoutExtension() + "   " + juce::String (current->bpm, 0) + " BPM, "
                        + juce::String (current->bars) + (current->bars == 1 ? " bar" : " bars") + "     drag this onto a track",
                    head, juce::Justification::centredLeft, true);
        // lanes: the notes used, low (kick) at the bottom
        std::vector<int> notes;
        for (const auto& e : current->events)
            if (std::find (notes.begin(), notes.end(), e.note) == notes.end()) notes.push_back (e.note);
        std::sort (notes.begin(), notes.end(), std::greater<int>());
        const int labelW = 110;
        auto lanes = r;
        auto labels = lanes.removeFromLeft (labelW);
        const float laneH = (float) lanes.getHeight() / (float) juce::jmax (1, (int) notes.size());
        const int noteField = perc::fieldIndex ("note");
        g.setFont (juce::FontOptions (juce::jlimit (8.0f, 11.0f, laneH * 0.8f)));
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const float y = (float) lanes.getY() + laneH * (float) i;
            if (i % 2 == 0)
            {
                g.setColour (Colours::text.withAlpha (0.04f));
                g.fillRect ((float) lanes.getX(), y, (float) lanes.getWidth(), laneH);
            }
            juce::String name = juce::MidiMessage::getMidiNoteName (notes[i], true, true, 3);
            for (int pad = 0; pad < perc::kNumPads; ++pad)
                if ((int) proc.apvts.getRawParameterValue (PercForgeProcessor::paramId (pad, noteField))->load() == notes[i])
                {
                    name = proc.getPadName (pad);
                    break;
                }
            g.setColour (Colours::dimText);
            g.drawText (name, labels.getX(), (int) y, labelW - 6, (int) laneH, juce::Justification::centredRight, true);
        }
        // bars and beats
        const double barSec = current->length / current->bars;
        for (int b = 0; b <= current->bars; ++b)
        {
            const float x = (float) lanes.getX() + (float) lanes.getWidth() * (float) (b * barSec / current->length);
            g.setColour (Colours::outline);
            g.drawVerticalLine ((int) x, (float) lanes.getY(), (float) lanes.getBottom());
        }
        for (const auto& e : current->events)
        {
            const auto lane = (size_t) (std::find (notes.begin(), notes.end(), e.note) - notes.begin());
            const float x = (float) lanes.getX() + (float) lanes.getWidth() * (float) (e.time / current->length);
            const float y = (float) lanes.getY() + laneH * (float) lane;
            g.setColour (Colours::accent2.withAlpha (0.35f + 0.65f * e.velocity));
            g.fillRect (x, y + laneH * 0.15f, juce::jmax (2.0f, (float) lanes.getWidth() / 400.0f), laneH * 0.7f);
        }
        if (proc.groovePlayer.nowPlaying() == current.get())
        {
            const float x = (float) lanes.getX() + (float) lanes.getWidth() * (float) (proc.groovePlayer.position() / current->length);
            g.setColour (Colours::accent);
            g.drawVerticalLine ((int) x, (float) lanes.getY(), (float) lanes.getBottom());
        }
    }

    PercForgeProcessor& proc;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton openButton { "Open MIDI folder..." }, revealButton { "Show folder" }, playButton { "Play" }, loopButton { "Loop" };
    juce::TextButton saveButton { "Save MIDI..." };
    juce::TextButton humButton { "HUMANIZE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> humOnAttachment;
    struct HumKnob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    std::array<HumKnob, PercForgeProcessor::kHumanSpecs.size()> humKnobs;
    juce::Rectangle<int> humRect;
    GrooveDragHandle dragHandle;
    juce::String savedMessage;
    juce::ToggleButton autoPlay { "Play on click" };
    juce::TextEditor filter;
    juce::ListBox list { "grooves" };
    juce::File folder;
    juce::Array<juce::File> files;
    juce::Array<int> shown;
    std::shared_ptr<perc::GrooveSeq> current;
    juce::Rectangle<int> folderRect, rollRect;
    bool wasPlaying = false, dragging = false;
};
