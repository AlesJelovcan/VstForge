#pragma once
// The kit builder page: a starting kit in one click (Jazz, Rock, Metal...), then any piece can be swapped:
// every slot (kick, snare, hi-hat, toms, cymbals...) lists the recorded pieces of all packs that fit it.
// Packs not on this computer yet are downloaded when a piece of theirs is picked (the size is shown).

#include "PluginProcessor.h"
#include "HardwareLook.h"

class KitBuilderView : public juce::Component
{
public:
    explicit KitBuilderView (PercForgeProcessor& p) : proc (p)
    {
        for (size_t i = 0; i < realkits::recipes().size(); ++i)
        {
            auto b = std::make_unique<juce::TextButton> (realkits::recipes()[i].name);
            b->getProperties().set ("noLed", true);
            b->setTooltip (realkits::recipes()[i].about);
            b->onClick = [this, i] { loadRecipe ((int) i); };
            addAndMakeVisible (*b);
            recipeButtons.push_back (std::move (b));
        }
        for (int s = 0; s < realkits::kNumSlots; ++s)
        {
            auto& row = rows[(size_t) s];
            row.label.setText (realkits::slots()[(size_t) s].name, juce::dontSendNotification);
            row.label.setJustificationType (juce::Justification::centredRight);
            row.label.setColour (juce::Label::textColourId, Colours::dimText);
            addAndMakeVisible (row.label);
            fillBox (s);
            row.box.onChange = [this, s] { pieceChosen (s); };
            addAndMakeVisible (row.box);
            row.play.getProperties().set ("noLed", true);
            row.play.setTooltip ("Play this piece");
            row.play.onClick = [this, s]
            {
                const auto& z = realkits::slots()[(size_t) s].zones;
                if (! z.empty()) proc.auditionPad (z.front().pad, 0.8f);
            };
            addAndMakeVisible (row.play);
        }
        for (auto* b : { &liteButton, &fullButton })
        {
            b->setRadioGroupId (91);
            b->setClickingTogglesState (true);
            addAndMakeVisible (b);
        }
        liteButton.setTooltip ("Small downloads: every hit already mixed to stereo (close mics, overheads and room blended)");
        fullButton.setTooltip ("Bigger downloads: close mics, overheads and room kept apart, more velocity layers. Mix them per drum "
                               "on the Drum page and for the whole kit next to Space. Packs without separate mics stay Lite.");
        liteButton.onClick = [this] { if (liteButton.getToggleState()) proc.setFullKit (false); refresh(); };
        fullButton.onClick = [this] { if (fullButton.getToggleState()) proc.setFullKit (true); refresh(); };
        clearButton.getProperties().set ("noLed", true);
        clearButton.setTooltip ("Back to PercForge's generated kit on every slot");
        clearButton.onClick = [this]
        {
            realkits::KitChoice none;
            proc.buildKit (none, allSlots);
            refresh();
        };
        addAndMakeVisible (clearButton);
        refresh();
    }

    // shows the processor's choices (after a session loads, or a build)
    void refresh()
    {
        const auto& c = proc.getKitChoice();
        for (int s = 0; s < realkits::kNumSlots; ++s)
        {
            int id = 1;
            for (size_t i = 0; i < rows[(size_t) s].refs.size(); ++i)
                if (rows[(size_t) s].refs[i] == c[(size_t) s]) id = (int) i + 1;
            rows[(size_t) s].box.setSelectedId (id, juce::dontSendNotification);
        }
        const bool busy = proc.isKitBusy();
        liteButton.setToggleState (! proc.isFullKit(), juce::dontSendNotification);
        fullButton.setToggleState (proc.isFullKit(), juce::dontSendNotification);
        liteButton.setEnabled (! busy);
        fullButton.setEnabled (! busy);
        if (shownFull != proc.isFullKit()) { shownFull = proc.isFullKit(); for (int s = 0; s < realkits::kNumSlots; ++s) fillBox (s); }
        for (auto& b : recipeButtons) b->setEnabled (! busy);
        for (auto& r : rows) r.box.setEnabled (! busy);
        clearButton.setEnabled (! busy);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("START FROM", recipeRow.withWidth (100), juce::Justification::centredLeft);
        g.drawText ("SOUND", editionRow, juce::Justification::centredLeft);
        g.setColour (Colours::dimText);
        g.setFont (juce::FontOptions (11.5f));
        g.drawFittedText ("Then swap any piece. Real recorded drums, free to use (CC0 / public domain). A pack is downloaded "
                          "the first time one of its pieces is picked, then it works offline. Shape each drum on the Drum page; "
                          "the group busses are on the Mixer page.",
                          helpRow, juce::Justification::topLeft, 3);
        g.setFont (juce::FontOptions (11.0f));
        g.drawFittedText (packsLine(), packsRow, juce::Justification::topLeft, 3);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        recipeRow = r.removeFromTop (30);
        {
            auto row = recipeRow;
            row.removeFromLeft (100);
            const int w = juce::jmin (110, row.getWidth() / juce::jmax (1, (int) recipeButtons.size() + 1));
            for (auto& b : recipeButtons)
                b->setBounds (row.removeFromLeft (w).reduced (2, 2));
            clearButton.setBounds (row.removeFromRight (w + 10).reduced (2, 2));
        }
        r.removeFromTop (6);
        {
            auto row = r.removeFromTop (28);
            editionRow = row.removeFromLeft (100);
            liteButton.setBounds (row.removeFromLeft (200).reduced (2, 2));
            fullButton.setBounds (row.removeFromLeft (250).reduced (2, 2));
        }
        r.removeFromTop (4);
        helpRow = r.removeFromTop (46);
        packsRow = r.removeFromBottom (44);
        r.removeFromBottom (6);
        const int rowH = juce::jlimit (22, 34, r.getHeight() / realkits::kNumSlots);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (rowH);
            row.label.setBounds (line.removeFromLeft (100));
            line.removeFromLeft (8);
            row.play.setBounds (line.removeFromRight (52).reduced (2, 2));
            line.removeFromRight (6);
            row.box.setBounds (line.reduced (0, 2));
        }
    }

private:
    static constexpr juce::uint32 allSlots = (1u << realkits::kNumSlots) - 1u;

    struct Row
    {
        juce::Label label;
        juce::ComboBox box;
        juce::TextButton play { "Play" };
        std::vector<juce::String> refs;   // item id - 1 -> "pack/piece" ("" = generated)
    };

    void fillBox (int s)
    {
        auto& row = rows[(size_t) s];
        row.box.clear (juce::dontSendNotification);
        row.refs.clear();
        row.box.addItem ("PercForge's own sound (generated)", 1);
        row.refs.push_back ({});
        for (const auto& pack : realkits::kPacks)
        {
            bool heading = false;
            for (const auto& c : realkits::kCatalog)
            {
                if (juce::String (c.pack) != pack.id || ! realkits::slotAccepts (s, c.kind))
                    continue;
                if (! heading)
                {
                    const bool full = proc.isFullKit() && pack.fullSizeMB > 0;
                    const int mb = full ? pack.fullSizeMB : pack.sizeMB;
                    row.box.addSectionHeading (juce::String (pack.name) + (full ? " FULL" : "")
                                               + (realkits::isInstalled (pack, proc.isFullKit()) ? "" : "   (download " + juce::String (mb) + " MB)"));
                    heading = true;
                }
                row.refs.push_back (juce::String (c.pack) + "/" + c.id);
                row.box.addItem (c.name, (int) row.refs.size());
            }
        }
    }

    void pieceChosen (int s)
    {
        const int id = rows[(size_t) s].box.getSelectedId();
        if (id <= 0) return;
        auto choice = proc.getKitChoice();
        choice[(size_t) s] = rows[(size_t) s].refs[(size_t) id - 1];
        proc.buildKit (choice, 1u << s);
        refresh();
    }

    void loadRecipe (int i)
    {
        const auto& rc = realkits::recipes()[(size_t) i];
        realkits::KitChoice choice;
        for (int s = 0; s < realkits::kNumSlots; ++s)
            choice[(size_t) s] = rc.pieces[(size_t) s];
        proc.buildKit (choice, allSlots);
        refresh();
    }

    juce::String packsLine() const
    {
        juce::String t ("Packs: ");
        for (int i = 0; i < realkits::kNumPacks; ++i)
        {
            const auto& p = realkits::kPacks[i];
            const bool full = proc.isFullKit() && p.fullSizeMB > 0;
            t << p.name << (full ? " Full" : "") << (realkits::isInstalled (p, proc.isFullKit()) ? " (installed)"
                                                    : " (" + juce::String (full ? p.fullSizeMB : p.sizeMB) + " MB)")
              << (i < realkits::kNumPacks - 1 ? ",  " : "");
        }
        return t;
    }

    PercForgeProcessor& proc;
    std::vector<std::unique_ptr<juce::TextButton>> recipeButtons;
    juce::TextButton clearButton { "All generated" };
    std::array<Row, realkits::kNumSlots> rows;
    juce::Rectangle<int> recipeRow, helpRow, packsRow, editionRow;
    juce::TextButton liteButton { "Lite: premixed, small" }, fullButton { "Full: separate mics (close / OH / room)" };
    bool shownFull = false;

public:
    // after a download finishes, the "(download N MB)" headings are out of date
    void packsChanged()
    {
        for (int s = 0; s < realkits::kNumSlots; ++s) fillBox (s);
        refresh();
        repaint();
    }
};
