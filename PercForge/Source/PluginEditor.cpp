#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg       { 0xff0f1014 };
    const juce::Colour panel    { 0xff1b1d24 };
    const juce::Colour outline  { 0xff2c303a };
    const juce::Colour accent   { 0xffff8a3d };   // orange
    const juce::Colour accent2  { 0xff4fd1c5 };   // teal (hits)
    const juce::Colour blood    { 0xffd6455d };   // learn / horror red
    const juce::Colour text     { 0xffe6e8eb };
    const juce::Colour dimText  { 0xff8a919c };
}

static juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

static void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour titleColour = Colours::accent)
{
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
    g.setColour (titleColour);
    g.setFont (font (11.0f, true));
    g.drawText (title, r.getX() + 10, r.getY() + 4, r.getWidth() - 20, 14, juce::Justification::centredLeft);
}

// =====================================================================================  BucketBox

BucketBox::BucketBox (PercForgeProcessor& p, int bucketIndex) : proc (p), bucket (bucketIndex)
{
    addButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add samples to " + juce::String (perc::bucketName (bucket)),
                                                       juce::File(), proc.getFormatManager().getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc) { addFiles (fc.getResults()); });
    };
    clearButton.onClick = [this] { proc.clearBucket (pad, bucket); refresh(); };
    addAndMakeVisible (addButton);
    addAndMakeVisible (clearButton);
}

void BucketBox::refresh()
{
    auto now = proc.getBucketFileNames (pad, bucket);
    if (now != names)
    {
        names = now;
        repaint();
    }
}

void BucketBox::addFiles (const juce::Array<juce::File>& files)
{
    if (files.isEmpty())
        return;
    const auto error = proc.addSamples (pad, bucket, files);
    if (onMessage)
        onMessage (error.isNotEmpty() ? error
                                      : juce::String (files.size()) + " file(s) added to " + perc::bucketName (bucket));
    refresh();
}

bool BucketBox::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (proc.getFormatManager().findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr)
            return true;
    return false;
}

void BucketBox::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    juce::Array<juce::File> list;
    for (const auto& f : files)
        list.add (juce::File (f));
    addFiles (list);
    repaint();
}

void BucketBox::paint (juce::Graphics& g)
{
    static const char* ranges[perc::kNumBuckets] { "vel 1-40", "vel 41-80", "vel 81-110", "vel 111-127" };
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (dragOver ? Colours::accent.withAlpha (0.25f) : Colours::bg);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (dragOver ? Colours::accent : Colours::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    g.setColour (Colours::text);
    g.setFont (font (12.0f, true));
    g.drawText (juce::String (perc::bucketName (bucket)).toUpperCase(), 8, 4, getWidth() - 16, 16, juce::Justification::centredLeft);
    g.setColour (Colours::dimText);
    g.setFont (font (10.0f));
    g.drawText (ranges[bucket], 8, 4, getWidth() - 16, 16, juce::Justification::centredRight);

    g.setFont (font (11.0f));
    int y = 24;
    if (names.isEmpty())
    {
        g.setColour (Colours::dimText);
        g.drawFittedText ("Drop audio here", 8, y, getWidth() - 16, 30, juce::Justification::centredLeft, 2);
    }
    else
    {
        g.setColour (Colours::accent2);
        const int shown = juce::jmin (3, names.size());
        for (int i = 0; i < shown; ++i, y += 14)
            g.drawText (names[i], 8, y, getWidth() - 16, 14, juce::Justification::centredLeft, true);
        if (names.size() > shown)
        {
            g.setColour (Colours::dimText);
            g.drawText ("+" + juce::String (names.size() - shown) + " more", 8, y, getWidth() - 16, 14, juce::Justification::centredLeft);
        }
    }
}

void BucketBox::resized()
{
    auto r = getLocalBounds().reduced (6).removeFromBottom (22);
    addButton.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (1, 0));
    clearButton.setBounds (r.reduced (1, 0));
}

// =====================================================================================  Editor

PercForgeEditor::PercForgeEditor (PercForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, Colours::outline);
    lnf.setColour (juce::Slider::thumbColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Label::textColourId, Colours::dimText);
    lnf.setColour (juce::TextButton::buttonColourId, Colours::panel);
    lnf.setColour (juce::TextButton::textColourOffId, Colours::text);
    lnf.setColour (juce::TextButton::textColourOnId, Colours::text);
    lnf.setColour (juce::ToggleButton::textColourId, Colours::text);
    lnf.setColour (juce::ToggleButton::tickColourId, Colours::accent);
    lnf.setColour (juce::ComboBox::backgroundColourId, Colours::panel);
    lnf.setColour (juce::ComboBox::outlineColourId, Colours::outline);
    lnf.setColour (juce::ComboBox::textColourId, Colours::text);
    lnf.setColour (juce::ComboBox::arrowColourId, Colours::accent);
    lnf.setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    lnf.setColour (juce::PopupMenu::textColourId, Colours::text);
    lnf.setColour (juce::PopupMenu::headerTextColourId, Colours::accent);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.35f));
    setLookAndFeel (&lnf);

    // --- pads ---
    for (int i = 0; i < perc::kNumPads; ++i)
    {
        auto& b = padButtons[(size_t) i];
        b.onClick = [this, i] { selectPad (i); proc.auditionPad (i); };
        addAndMakeVisible (b);
        lastHits[(size_t) i] = proc.getHitCount (i);
    }

    // --- per-pad controls ---
    for (int f = 0; f < perc::kNumSpecs; ++f)
    {
        const auto& spec = perc::kSpecs[f];
        auto& k = knobs[(size_t) f];
        k.isToggle = juce::String (spec.id) == "reverse";
        k.label.setText (spec.name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (font (11.0f));
        addAndMakeVisible (k.label);

        if (k.isToggle)
        {
            k.toggle.setButtonText ("On");
            addAndMakeVisible (k.toggle);
        }
        else if (spec.group == perc::gTrigger)
        {
            k.slider.setSliderStyle (juce::Slider::IncDecButtons);
            k.slider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 80, 22);
            k.label.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (k.slider);
        }
        else
        {
            k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 15);
            if (juce::String (spec.unit).isNotEmpty())
                k.slider.setTextValueSuffix (" " + juce::String (spec.unit));
            addAndMakeVisible (k.slider);
        }
    }

    // --- global space + master ---
    const char* globalIds[4]   { "spaceSize", "spaceDark", "spaceLevel", "master" };
    const char* globalNames[4] { "Size", "Dark", "Level", "Master" };
    for (int i = 0; i < 4; ++i)
    {
        auto& gk = globals[(size_t) i];
        gk.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
        gk.label.setText (globalNames[i], juce::dontSendNotification);
        gk.label.setJustificationType (juce::Justification::centred);
        gk.label.setFont (font (11.0f));
        addAndMakeVisible (gk.slider);
        addAndMakeVisible (gk.label);
        gk.attachment = std::make_unique<SliderAttachment> (proc.apvts, globalIds[i], gk.slider);
    }

    // --- kit selector ---
    {
        juce::String lastCat;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
        {
            const juce::String cat (perc::kits()[(size_t) i].category);
            if (cat != lastCat) { kitBox.addSectionHeading (cat); lastCat = cat; }
            kitBox.addItem (proc.getProgramName (i), i + 1);
        }
    }
    kitBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    kitBox.onChange = [this] { proc.setCurrentProgram (kitBox.getSelectedId() - 1); showMessage ("Loaded " + kitBox.getText()); };
    addAndMakeVisible (kitBox);
    auto stepKit = [this] (int d)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
        kitBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        showMessage ("Loaded " + proc.getProgramName (proc.getCurrentProgram()));
    };
    kitPrev.onClick = [stepKit] { stepKit (-1); };
    kitNext.onClick = [stepKit] { stepKit (1); };
    soundPrev.onClick = [this] { stepSound (-1); };
    soundNext.onClick = [this] { stepSound (1); };
    kitPrev.setTooltip ("Previous kit");   kitNext.setTooltip ("Next kit");
    soundPrev.setTooltip ("Previous sound for this pad (plays it)");
    soundNext.setTooltip ("Next sound for this pad (plays it)");
    for (auto* b : { &kitPrev, &kitNext, &soundPrev, &soundNext })
        addAndMakeVisible (b);

    // --- sound templates, grouped by category ---
    {
        juce::String lastCat;
        const auto& t = perc::templates();
        for (size_t i = 0; i < t.size(); ++i)
        {
            if (lastCat != t[i].category)
            {
                lastCat = t[i].category;
                soundBox.addSectionHeading (lastCat);
            }
            soundBox.addItem (t[i].name, (int) i + 1);
        }
    }
    soundBox.setTextWhenNothingSelected ("Load sound into pad...");
    soundBox.onChange = [this]
    {
        const int id = soundBox.getSelectedId();
        if (id > 0)
        {
            proc.loadSoundIntoPad (selectedPad, id - 1);
            browseSound = id - 1;
            soundBox.setSelectedId (0, juce::dontSendNotification);
            proc.auditionPad (selectedPad);
        }
    };
    addAndMakeVisible (soundBox);

    playButton.onClick   = [this] { proc.auditionPad (selectedPad); };
    mutateButton.onClick = [this] { proc.mutatePad (selectedPad, 0.08f); proc.auditionPad (selectedPad); };
    randomButton.onClick = [this] { proc.randomizePad (selectedPad); proc.auditionPad (selectedPad); };
    copyButton.onClick   = [this] { proc.copyPad (selectedPad); showMessage ("Copied pad " + juce::String (selectedPad + 1)); };
    pasteButton.onClick  = [this]
    {
        if (! proc.hasClipboard()) { showMessage ("Copy a pad first"); return; }
        proc.pastePad (selectedPad);
        for (auto& b : buckets) b->refresh();
        proc.auditionPad (selectedPad);
    };
    learnButton.onClick  = [this] { proc.startLearn (selectedPad); showMessage ("Hit a drum or key to set the trigger note"); };
    mutateButton.setTooltip ("Nudge every sound knob a little at random");
    randomButton.setTooltip ("Random starting sound, heavily mutated");
    for (auto* b : { &playButton, &mutateButton, &randomButton, &copyButton, &pasteButton, &learnButton })
        addAndMakeVisible (b);

    padTitle.setFont (font (17.0f, true));
    padTitle.setColour (juce::Label::textColourId, Colours::text);
    addAndMakeVisible (padTitle);

    statusLabel.setFont (font (11.0f));
    statusLabel.setColour (juce::Label::textColourId, Colours::accent2);
    statusLabel.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (statusLabel);

    for (int b = 0; b < perc::kNumBuckets; ++b)
    {
        buckets[(size_t) b] = std::make_unique<BucketBox> (proc, b);
        buckets[(size_t) b]->onMessage = [this] (const juce::String& m) { showMessage (m); };
        addAndMakeVisible (*buckets[(size_t) b]);
    }

    setResizable (true, true);
    setResizeLimits (1050, 760, 1800, 1300);
    setSize (1270, 950);
    selectPad (0);
    showMessage ("Click a pad to hear it. Drop your own sounds into the buckets.");
    startTimerHz (30);
}

PercForgeEditor::~PercForgeEditor()
{
    stopTimer();
    for (auto& k : knobs)
    {
        k.sliderAttachment.reset();
        k.buttonAttachment.reset();
    }
    for (auto& g : globals)
        g.attachment.reset();
    setLookAndFeel (nullptr);
}

void PercForgeEditor::stepSound (int delta)
{
    const int n = (int) perc::templates().size();
    if (browseSound < 0)
    {
        // start from the pad's current sound if it matches a template name
        browseSound = 0;
        const auto name = proc.getPadName (selectedPad).trimCharactersAtEnd ("*");
        for (int i = 0; i < n; ++i)
            if (name == perc::templates()[(size_t) i].name) { browseSound = i; break; }
    }
    browseSound = (browseSound + delta + n) % n;
    proc.loadSoundIntoPad (selectedPad, browseSound);
    proc.auditionPad (selectedPad);
    const auto& t = perc::templates()[(size_t) browseSound];
    showMessage (juce::String (t.category) + ": " + t.name);
}

void PercForgeEditor::showMessage (const juce::String& text)
{
    statusLabel.setText (text, juce::dontSendNotification);
    messageTicks = 30 * 6;
}

void PercForgeEditor::selectPad (int pad)
{
    if (pad != selectedPad) browseSound = -1;
    selectedPad = pad;
    for (int f = 0; f < perc::kNumSpecs; ++f)
    {
        auto& k = knobs[(size_t) f];
        const auto id = PercForgeProcessor::paramId (pad, f);
        k.sliderAttachment.reset();
        k.buttonAttachment.reset();
        if (k.isToggle)
            k.buttonAttachment = std::make_unique<ButtonAttachment> (proc.apvts, id, k.toggle);
        else
            k.sliderAttachment = std::make_unique<SliderAttachment> (proc.apvts, id, k.slider);
    }
    for (auto& b : buckets)
        b->setPad (pad);
    timerCallback();
}

void PercForgeEditor::timerCallback()
{
    const int learning = proc.getLearningPad();
    const int noteField = perc::fieldIndex ("note");

    for (int i = 0; i < perc::kNumPads; ++i)
    {
        const auto idx = (size_t) i;
        const int hits = proc.getHitCount (i);
        if (hits != lastHits[idx])
        {
            lastHits[idx] = hits;
            flashFrames[idx] = 6;
        }

        juce::Colour c = Colours::panel;
        if (i == selectedPad)     c = Colours::accent.withAlpha (0.35f);
        if (i == learning)        c = Colours::blood.withAlpha (0.6f);
        if (flashFrames[idx] > 0) { c = Colours::accent2.withAlpha (0.2f + 0.12f * (float) flashFrames[idx]); --flashFrames[idx]; }
        padButtons[idx].setColour (juce::TextButton::buttonColourId, c);

        const int note = (int) proc.apvts.getRawParameterValue (PercForgeProcessor::paramId (i, noteField))->load();
        const auto text = proc.getPadName (i) + "\n" + juce::MidiMessage::getMidiNoteName (note, true, true, 3)
                        + (proc.padHasSamples (i) ? "  +smp" : "");
        if (padButtons[idx].getButtonText() != text)
            padButtons[idx].setButtonText (text);
    }

    const auto title = "Pad " + juce::String (selectedPad + 1) + ": " + proc.getPadName (selectedPad);
    if (padTitle.getText() != title)
        padTitle.setText (title, juce::dontSendNotification);

    learnButton.setColour (juce::TextButton::buttonColourId, learning >= 0 ? Colours::blood : Colours::panel);
    if (kitBox.getSelectedId() != proc.getCurrentProgram() + 1)
        kitBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    for (auto& b : buckets)
        b->refresh();

    if (messageTicks > 0 && --messageTicks == 0)
        statusLabel.setText ({}, juce::dontSendNotification);
}

void PercForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);

    g.setColour (Colours::text);
    g.setFont (font (24.0f, true));
    g.drawText ("PERCFORGE", 18, 12, 200, 32, juce::Justification::centredLeft);
    g.setColour (Colours::dimText);
    g.setFont (font (12.0f));
    g.drawText ("generated drums: acoustic rock / jazz / metal, electronic, horror, your own sounds",
                200, 16, 520, 26, juce::Justification::centredLeft);

    drawPanel (g, padsRect, "PADS");
    drawPanel (g, spaceRect, "SPACE (reverb) + MASTER");
    for (int gi = 0; gi < perc::kNumGroups; ++gi)
        if (gi != perc::gTrigger && ! groupRects[(size_t) gi].isEmpty())
            drawPanel (g, groupRects[(size_t) gi], perc::groupName (gi),
                       gi == perc::gSample ? Colours::accent2 : Colours::accent);
    drawPanel (g, bucketsRect, "EXPRESSION BUCKETS: hit softer or harder to pick a bucket", Colours::accent2);
}

void PercForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (12);

    // header
    auto header = area.removeFromTop (40);
    kitNext.setBounds (header.removeFromRight (32).reduced (0, 6));
    header.removeFromRight (4);
    kitBox.setBounds (header.removeFromRight (240).reduced (0, 6));
    header.removeFromRight (4);
    kitPrev.setBounds (header.removeFromRight (32).reduced (0, 6));
    area.removeFromTop (8);

    // ---- left column: pads, space, status ----
    auto left = area.removeFromLeft (318);
    area.removeFromLeft (14);

    padsRect = left.removeFromTop (330);
    {
        auto grid = padsRect.reduced (8);
        grid.removeFromTop (16);
        const int cw = grid.getWidth() / 4, ch = grid.getHeight() / 4;
        for (int i = 0; i < perc::kNumPads; ++i)
            padButtons[(size_t) i].setBounds (juce::Rectangle<int> (grid.getX() + (i % 4) * cw, grid.getY() + (i / 4) * ch, cw, ch).reduced (3));
    }
    left.removeFromTop (8);

    spaceRect = left.removeFromTop (130);
    {
        auto inner = spaceRect.reduced (6);
        inner.removeFromTop (18);
        const int w = inner.getWidth() / 4;
        for (auto& gk : globals)
        {
            auto cell = inner.removeFromLeft (w);
            gk.label.setBounds (cell.removeFromTop (14));
            gk.slider.setBounds (cell);
        }
    }
    left.removeFromTop (8);
    statusLabel.setBounds (left.removeFromTop (60));

    // ---- right: toolbar ----
    auto row1 = area.removeFromTop (30);
    padTitle.setBounds (row1.removeFromLeft (260));
    {
        auto& choke = knobs[(size_t) perc::fieldIndex ("choke")];
        auto& note  = knobs[(size_t) perc::fieldIndex ("note")];
        choke.slider.setBounds (row1.removeFromRight (120));
        choke.label.setBounds (row1.removeFromRight (56));
        row1.removeFromRight (12);
        learnButton.setBounds (row1.removeFromRight (60).reduced (0, 2));
        row1.removeFromRight (4);
        note.slider.setBounds (row1.removeFromRight (150));
        note.label.setBounds (row1.removeFromRight (80));
    }
    area.removeFromTop (6);
    auto row2 = area.removeFromTop (28);
    soundPrev.setBounds (row2.removeFromLeft (30));
    row2.removeFromLeft (4);
    soundBox.setBounds (row2.removeFromLeft (230));
    row2.removeFromLeft (4);
    soundNext.setBounds (row2.removeFromLeft (30));
    row2.removeFromLeft (8);
    for (auto* b : { &playButton, &mutateButton, &randomButton, &copyButton, &pasteButton })
    {
        b->setBounds (row2.removeFromLeft (76));
        row2.removeFromLeft (6);
    }
    area.removeFromTop (10);

    // ---- right: knob rows ----
    const std::vector<std::vector<int>> rows {
        { perc::gBody }, { perc::gTone }, { perc::gNoise }, { perc::gMotion, perc::gRes }, { perc::gChar, perc::gOut }, { perc::gSample } };
    const int knobW = juce::jlimit (56, 96, (area.getWidth() - 40) / 10);   // scales with window size
    const int rowH = (area.getHeight() - 8 * ((int) rows.size() - 1)) / (int) rows.size();

    for (auto& rg : groupRects) rg = {};
    for (size_t ri = 0; ri < rows.size(); ++ri)
    {
        auto row = area.removeFromTop (rowH);
        area.removeFromTop (8);
        for (int gi : rows[ri])
        {
            int count = 0;
            for (int f = 0; f < perc::kNumSpecs; ++f)
                if (perc::kSpecs[f].group == gi) ++count;

            auto box = row.removeFromLeft (count * knobW + 12);
            row.removeFromLeft (8);
            groupRects[(size_t) gi] = box;

            auto inner = box.reduced (6);
            inner.removeFromTop (16);
            for (int f = 0; f < perc::kNumSpecs; ++f)
            {
                if (perc::kSpecs[f].group != gi) continue;
                auto cell = inner.removeFromLeft (knobW);
                auto& k = knobs[(size_t) f];
                k.label.setBounds (cell.removeFromTop (14));
                if (k.isToggle)
                    k.toggle.setBounds (cell.withSizeKeepingCentre (56, 26));
                else
                    k.slider.setBounds (cell);
            }
        }
        if (ri == rows.size() - 1)
        {
            bucketsRect = row;
            auto inner = row.reduced (6);
            inner.removeFromTop (16);
            const int bw = inner.getWidth() / perc::kNumBuckets;
            for (auto& b : buckets)
                b->setBounds (inner.removeFromLeft (bw).reduced (3, 0));
        }
    }
}
