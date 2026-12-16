#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Window size of a plugin editor: the whole interface scaled 50..150 %, on top of the host's own display scaling.
// Laid out at its normal size and drawn smaller (or bigger), so nothing has to fit a squeezed layout.
// The choice is a user setting (~/.config/<Plugin>/ui.settings), not saved with the song: it belongs to the screen.
// With no choice yet, a screen too small for the window picks the largest size that fits.
//
// Use: a member `forge::UiZoom zoom { *this, "PercForge" };`, `zoom.start()` at the end of the constructor
// (after setSize), `void setScaleFactor (float s) override { zoom.hostScale (s); }`, and place `zoom.button`.
namespace forge
{
class UiZoom
{
public:
    UiZoom (juce::AudioProcessorEditor& e, const char* pluginName) : editor (e), name (pluginName) {}

    juce::TextButton button;

    void start()
    {
        const double saved = settings().getDoubleValue ("zoom", 0.0);
        zoom = saved > 0.0 ? juce::jlimit (kSteps[0], kSteps[kNumSteps - 1], (float) saved) : fitScreen();
        button.setTooltip ("Window size: make everything smaller for a small screen, or bigger");
        button.onClick = [this] { showMenu(); };
        apply();
    }

    // the host's display scaling (from the editor's setScaleFactor)
    void hostScale (float s)
    {
        host = s > 0.0f ? s : 1.0f;
        apply();
    }

    void set (float z, bool remember = true)
    {
        zoom = juce::jlimit (kSteps[0], kSteps[kNumSteps - 1], z);
        if (remember)
        {
            settings().setValue ("zoom", zoom);
            settings().saveIfNeeded();
        }
        apply();
    }

    float get() const { return zoom; }

    void showMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Window size");
        for (int i = 0; i < kNumSteps; ++i)
            m.addItem (i + 1, juce::String (juce::roundToInt (kSteps[i] * 100.0f)) + " %", true, std::abs (kSteps[i] - zoom) < 0.01f);
        m.addSeparator();
        m.addItem (100, "Fit my screen");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&button),
                         [safe = juce::Component::SafePointer<juce::AudioProcessorEditor> (&editor), this] (int r)
                         {
                             if (safe == nullptr || r == 0) return;
                             if (r == 100) set (fitScreen());
                             else set (kSteps[r - 1]);
                         });
    }

private:
    static constexpr int kNumSteps = 9;
    static constexpr float kSteps[kNumSteps] = { 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f };

public:
    // this plugin's user settings file (other editor settings may live here too)
    juce::PropertiesFile& settings()
    {
        if (props == nullptr)
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "ui";
            o.folderName = name;
            o.filenameSuffix = "settings";
            props = std::make_unique<juce::PropertiesFile> (o);
        }
        return *props;
    }

private:

    // the largest size whose window fits the screen (with room for the host's title bar), at most 100 %
    float fitScreen() const
    {
        const auto& displays = juce::Desktop::getInstance().getDisplays();
        const auto* d = editor.isShowing() ? displays.getDisplayForRect (editor.getScreenBounds()) : displays.getPrimaryDisplay();
        if (d == nullptr || editor.getWidth() <= 0 || editor.getHeight() <= 0) return 1.0f;
        const auto area = d->userArea;
        const float k = juce::jmin ((float) area.getWidth() * 0.97f / (float) editor.getWidth(),
                                    (float) (area.getHeight() - 80) / (float) editor.getHeight());
        float best = kSteps[0];
        for (float s : kSteps)
            if (s <= 1.0f && s <= k + 0.001f) best = s;
        return best;
    }

    void apply()
    {
        editor.juce::AudioProcessorEditor::setScaleFactor (host * zoom);
        button.setButtonText ("Size " + juce::String (juce::roundToInt (zoom * 100.0f)) + "%");
        // LV2 hosts follow the editor only when its size changes: nudge it so the window takes the new scale
        const int w = editor.getWidth(), h = editor.getHeight();
        if (w > 0 && h > 0)
        {
            editor.setSize (w + 1, h);
            editor.setSize (w, h);
        }
    }

    juce::AudioProcessorEditor& editor;
    juce::String name;
    std::unique_ptr<juce::PropertiesFile> props;
    float zoom = 1.0f, host = 1.0f;
};
}
