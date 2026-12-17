#pragma once
// Drum replacement on the Grooves page: two lanes, each plays a pad on every hit found in one channel of PercForge's
// Trigger input (left = lane 1, right = lane 2). Shows each lane's input level with its threshold, and flashes on a hit.

#include "PluginProcessor.h"
#include "HardwareLook.h"

class TriggerStrip : public juce::Component
{
public:
    explicit TriggerStrip (PercForgeProcessor& p) : proc (p)
    {
        static const char* names[] { "Threshold", "Retrigger", "Dynamics" };
        static const char* what[] { "Thresh", "Retrig", "Dyn" };
        static const char* tips[] {
            "Hits quieter than this are ignored. Watch the meter: set it below your softest real hit and above the bleed "
            "from the other drums",
            "No new hit this soon after one: raise it if one hit plays twice, lower it for fast rolls",
            "How much the velocity follows how hard each hit was played (0 = every hit the same)" };
        for (int l = 0; l < PercForgeProcessor::kNumTrigLanes; ++l)
        {
            auto& ln = lanes[(size_t) l];
            ln.pad.setTooltip ("The pad played on every hit of lane " + juce::String (l + 1)
                               + (l == 0 ? " (the input's left channel, or the only one)" : " (the input's right channel)"));
            fillPads (ln.pad);
            addAndMakeVisible (ln.pad);
            ln.padAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                proc.apvts, PercForgeProcessor::trigId (l, "Pad"), ln.pad);
            for (int k = 0; k < 3; ++k)
            {
                auto& kn = ln.knobs[(size_t) k];
                kn.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                kn.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 14);
                kn.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                kn.slider.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent2);
                kn.slider.setTooltip (tips[k]);
                kn.label.setText (names[k], juce::dontSendNotification);
                kn.label.setJustificationType (juce::Justification::centred);
                kn.label.setFont (juce::FontOptions (11.0f));
                kn.label.setColour (juce::Label::textColourId, Colours::dimText);
                addAndMakeVisible (kn.slider);
                addAndMakeVisible (kn.label);
                const auto id = PercForgeProcessor::trigId (l, what[k]);
                kn.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, kn.slider);
                proc.resetOnDoubleClick (kn.slider, id);
            }
        }
    }

    void tick()
    {
        bool changed = false;
        for (int l = 0; l < PercForgeProcessor::kNumTrigLanes; ++l)
        {
            auto& ln = lanes[(size_t) l];
            const float lvl = proc.getTriggerLevel (l);
            if (std::abs (lvl - ln.shownLevel) > 0.002f) { ln.shownLevel = lvl; changed = true; }
            const int pad = (int) proc.apvts.getRawParameterValue (PercForgeProcessor::trigId (l, "Pad"))->load() - 1;
            const int hits = pad >= 0 ? proc.getHitCount (pad) : 0;
            if (pad >= 0 && hits != ln.lastHits && pad == ln.lastPad) { ln.flash = 1.0f; changed = true; }
            ln.lastHits = hits; ln.lastPad = pad;
            if (ln.flash > 0.0f) { ln.flash = juce::jmax (0.0f, ln.flash - 0.15f); changed = true; }
            // pad names follow the kit
            for (int i = 0; i < perc::kNumPads; ++i)
                if (ln.pad.getItemText (i + 1) != padText (i)) { ln.pad.changeItemText (i + 2, padText (i)); }
        }
        if (changed) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::lcd.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (Colours::text.withAlpha (0.85f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        juce::String title = "TRIGGER FROM AUDIO: a pad plays on every hit of a recorded drum track";
        juce::String help;
        if (! proc.hasTriggerInput())
            help = "This plugin format has no audio input for PercForge: use the VST3 or LV2 one";
        else if (! proc.isTriggerInputOn())
            help = "The host has PercForge's input switched off: switch it on to use this";
        else
            help = "Send the track into PercForge's input: left (or mono) = lane 1, right = lane 2";
        g.drawText (title, titleRect, juce::Justification::centredLeft);
        g.setColour (Colours::dimText);
        g.setFont (juce::FontOptions (10.5f));
        g.drawText (help, helpRect, juce::Justification::centredRight);

        for (int l = 0; l < PercForgeProcessor::kNumTrigLanes; ++l)
        {
            const auto& ln = lanes[(size_t) l];
            g.setColour (Colours::text.withAlpha (0.75f));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ("LANE " + juce::String (l + 1), ln.labelRect, juce::Justification::centredLeft);
            // input level (-60..0 dB) with the threshold marked
            auto m = ln.meterRect.toFloat();
            g.setColour (Colours::lcd);
            g.fillRoundedRectangle (m, 3.0f);
            auto toX = [&m] (float db) { return m.getX() + m.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
            const float db = juce::Decibels::gainToDecibels (ln.shownLevel, -100.0f);
            const float thr = proc.apvts.getRawParameterValue (PercForgeProcessor::trigId (l, "Thresh"))->load();
            g.setColour (db > thr ? Colours::accent2 : Colours::dimText.withAlpha (0.6f));
            g.fillRoundedRectangle (m.withRight (toX (db)), 3.0f);
            g.setColour (Colours::blood);
            g.fillRect (juce::Rectangle<float> (toX (thr) - 1.0f, m.getY() - 2.0f, 2.0f, m.getHeight() + 4.0f));
            if (ln.flash > 0.0f)   // a hit was played
            {
                g.setColour (Colours::accent2.withAlpha (ln.flash));
                g.fillEllipse (ln.ledRect.toFloat());
            }
            g.setColour (Colours::outline);
            g.drawEllipse (ln.ledRect.toFloat(), 1.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 3);
        auto top = r.removeFromTop (16);
        titleRect = top.removeFromLeft (top.getWidth() / 2);
        helpRect = top;
        const int laneW = r.getWidth() / PercForgeProcessor::kNumTrigLanes;
        for (int l = 0; l < PercForgeProcessor::kNumTrigLanes; ++l)
        {
            auto& ln = lanes[(size_t) l];
            auto a = r.removeFromLeft (laneW).reduced (4, 0);
            auto left = a.removeFromLeft (juce::jmin (210, a.getWidth() / 2));
            auto row1 = left.removeFromTop (22);
            ln.labelRect = row1.removeFromLeft (52);
            ln.ledRect = row1.removeFromRight (14).withSizeKeepingCentre (10, 10);
            row1.removeFromRight (4);
            ln.pad.setBounds (row1);
            left.removeFromTop (8);
            ln.meterRect = left.removeFromTop (10).withTrimmedLeft (52);
            a.removeFromLeft (6);
            const int w = a.getWidth() / 3;
            for (auto& kn : ln.knobs)
            {
                auto cell = a.removeFromLeft (w);
                kn.label.setBounds (cell.removeFromTop (13));
                kn.slider.setBounds (cell);
            }
        }
    }

private:
    juce::String padText (int pad) const { return juce::String (pad + 1) + ": " + proc.getPadName (pad); }
    void fillPads (juce::ComboBox& box)
    {
        box.addItem ("Off", 1);
        for (int i = 0; i < perc::kNumPads; ++i)
            box.addItem (padText (i), i + 2);
    }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Lane
    {
        juce::ComboBox pad;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> padAttachment;
        std::array<Knob, 3> knobs;
        juce::Rectangle<int> labelRect, meterRect, ledRect;
        float shownLevel = 0.0f, flash = 0.0f;
        int lastHits = 0, lastPad = -1;
    };

    PercForgeProcessor& proc;
    std::array<Lane, PercForgeProcessor::kNumTrigLanes> lanes;
    juce::Rectangle<int> titleRect, helpRect;
};
