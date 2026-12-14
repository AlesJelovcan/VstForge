#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg       { 0xff101216 };
    const juce::Colour panel    { 0xff1a1d24 };
    const juce::Colour outline  { 0xff2c313b };
    const juce::Colour accent   { 0xffe8b04a };   // gold
    const juce::Colour accent2  { 0xff5fb8d6 };   // blue: input spectrum, gain reduction
    const juce::Colour warn     { 0xffe0584f };
    const juce::Colour text     { 0xffe8e9ec };
    const juce::Colour dimText  { 0xff878e99 };
}

static juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

// =====================================================================================  look

MasterLook::MasterLook()
{
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Colours::dimText);
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, Colours::accent.withAlpha (0.4f));
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
    setColour (juce::ComboBox::backgroundColourId, Colours::panel);
    setColour (juce::ComboBox::outlineColourId, Colours::outline);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::arrowColourId, Colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.3f));
    setColour (juce::TextButton::textColourOffId, Colours::dimText);
    setColour (juce::TextButton::textColourOnId, Colours::bg);
    setColour (juce::TextButton::buttonColourId, Colours::panel);
    setColour (juce::TextButton::buttonOnColourId, Colours::accent);
}

void MasterLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float angle = start + pos * (end - start);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const float from = bipolar ? (start + end) * 0.5f : start;

    juce::Path track;
    track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, start, end, true);
    g.setColour (Colours::outline);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (s.isEnabled() ? Colours::accent : Colours::dimText);
    g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float capR = radius - 7;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff343944), c.x, c.y - capR, juce::Colour (0xff1c1f26), c.x, c.y + capR, false));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2, capR * 2);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2, capR * 2, 1.0f);

    juce::Path tick;
    tick.addRoundedRectangle (-1.5f, -capR + 3, 3.0f, capR * 0.45f, 1.5f);
    g.setColour (Colours::text);
    g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void MasterLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = colour;
    if (over) c = c.brighter (0.1f);
    if (down) c = c.darker (0.1f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (b.getToggleState() ? c.brighter (0.2f) : Colours::outline);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

// =====================================================================================  spectrum + EQ

SpectrumView::SpectrumView (MasterForgeProcessor& p) : proc (p)
{
    fftData.assign ((size_t) kFftSize * 2, 0.0f);
    inSpec.assign ((size_t) kFftSize / 2, kMinDb);
    outSpec.assign ((size_t) kFftSize / 2, kMinDb);
    handles = { { mf::pLowCut, -1, -1, "Cut" },
                { mf::pLsFreq, mf::pLsGain, -1, "Low" },
                { mf::pB1Freq, mf::pB1Gain, mf::pB1Q, "1" },
                { mf::pB2Freq, mf::pB2Gain, mf::pB2Q, "2" },
                { mf::pHsFreq, mf::pHsGain, -1, "High" } };
    setRepaintsOnMouseActivity (false);
}

float SpectrumView::xForFreq (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
float SpectrumView::freqForX (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
float SpectrumView::yForEq (float db) const  { return (float) getHeight() * (0.5f - db / (2.0f * kEqRange)); }
float SpectrumView::eqForY (float y) const   { return (0.5f - y / (float) getHeight()) * 2.0f * kEqRange; }

juce::Point<float> SpectrumView::handlePos (int i) const
{
    const auto s = proc.currentSettings();
    const auto& h = handles[(size_t) i];
    const float f = s[(size_t) h.freq];
    const float db = h.gain >= 0 ? s[(size_t) h.gain] : (float) mf::eqResponseDb (s, f, proc.getSampleRateOrDefault());
    return { xForFreq (f), yForEq (db) };
}

int SpectrumView::handleAt (juce::Point<float> p) const
{
    for (int i = (int) handles.size(); --i >= 0;)
        if (handlePos (i).getDistanceFrom (p) < 10.0f)
            return i;
    const auto s = proc.currentSettings();
    for (int k = 0; k < 2; ++k)
        if (std::abs (xForFreq (s[(size_t) (k == 0 ? mf::pXLow : mf::pXHigh)]) - p.x) < 5.0f)
            return 100 + k;
    return -1;
}

void SpectrumView::setParam (int p, float value)
{
    if (auto* rp = proc.param (p))
        rp->setValueNotifyingHost (rp->convertTo0to1 (juce::jlimit (mf::kSpecs[p].min, mf::kSpecs[p].max, value)));
}

static std::vector<int> paramsOf (int target, const std::vector<int>& handleParams)
{
    if (target >= 100) return { target == 100 ? mf::pXLow : mf::pXHigh };
    return handleParams;
}

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position);
    if (dragging < 0) return;
    std::vector<int> ps;
    if (dragging < 100) { const auto& h = handles[(size_t) dragging]; ps = { h.freq }; if (h.gain >= 0) ps.push_back (h.gain); }
    for (int p : paramsOf (dragging, ps))
        if (auto* rp = proc.param (p)) rp->beginChangeGesture();
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const float f = freqForX (juce::jlimit (0.0f, (float) getWidth(), e.position.x));
    if (dragging >= 100)
    {
        setParam (dragging == 100 ? mf::pXLow : mf::pXHigh, f);
    }
    else
    {
        const auto& h = handles[(size_t) dragging];
        setParam (h.freq, f);
        if (h.gain >= 0)
            setParam (h.gain, eqForY (e.position.y));
    }
    repaint();
}

void SpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (dragging < 0) return;
    std::vector<int> ps;
    if (dragging < 100) { const auto& h = handles[(size_t) dragging]; ps = { h.freq }; if (h.gain >= 0) ps.push_back (h.gain); }
    for (int p : paramsOf (dragging, ps))
        if (auto* rp = proc.param (p)) rp->endChangeGesture();
    dragging = -1;
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    setMouseCursor (h >= 100 ? juce::MouseCursor::LeftRightResizeCursor
                  : h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    if (h != hover) { hover = h; repaint(); }
}

void SpectrumView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = handleAt (e.position);
    if (i < 0 || i >= 100) return;
    const auto& h = handles[(size_t) i];
    const int p = h.gain >= 0 ? h.gain : h.freq;
    if (auto* rp = proc.param (p))
    {
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (rp->getDefaultValue());
        rp->endChangeGesture();
    }
}

void SpectrumView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = handleAt (e.position);
    if (i < 0 || i >= 100 || handles[(size_t) i].q < 0) return;
    const int q = handles[(size_t) i].q;
    if (auto* rp = proc.param (q))
    {
        rp->beginChangeGesture();
        setParam (q, proc.currentSettings()[(size_t) q] * std::exp (w.deltaY * 1.2f));
        rp->endChangeGesture();
    }
}

void SpectrumView::analyse (const mf::SpectrumFeed& feed, std::vector<float>& smoothed)
{
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    if (! feed.latest (fftData.data(), kFftSize))
        return;
    window.multiplyWithWindowingTable (fftData.data(), (size_t) kFftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());
    const float fs = (float) proc.getSampleRateOrDefault();
    for (size_t k = 1; k < smoothed.size(); ++k)
    {
        // a sine reads its level; +3 dB per octave above 1 kHz (and less below) so a mix looks level
        const float f = (float) k * fs / (float) kFftSize;
        const float db = juce::Decibels::gainToDecibels (fftData[k] * 4.0f / (float) kFftSize, kMinDb)
                       + 3.0f * std::log2 (juce::jmax (f, 1.0f) / 1000.0f);
        auto& v = smoothed[k];
        v = db > v ? v + (db - v) * 0.6f : v + (db - v) * 0.15f;
    }
}

void SpectrumView::update()
{
    analyse (proc.engine.inFeed, inSpec);
    analyse (proc.engine.outFeed, outSpec);
    repaint();
}

void SpectrumView::paint (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight();
    g.setColour (juce::Colour (0xff0c0e12));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    // grid
    g.setFont (font (10.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForFreq (f);
        g.setColour (Colours::outline.withAlpha (0.6f));
        g.drawVerticalLine ((int) x, 0, H);
        g.setColour (Colours::dimText);
        g.drawText (f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f), (int) x + 3, (int) H - 14, 30, 12, juce::Justification::left);
    }
    for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = yForEq (db);
        g.setColour (Colours::outline.withAlpha (std::abs (db) < 0.1f ? 0.9f : 0.5f));
        g.drawHorizontalLine ((int) y, 0, W);
        g.setColour (Colours::dimText);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), (int) W - 28, (int) y - 12, 24, 12, juce::Justification::right);
    }

    // spectra
    const float fs = (float) proc.getSampleRateOrDefault();
    auto spectrumPath = [&] (const std::vector<float>& spec)
    {
        juce::Path p;
        p.startNewSubPath (0, H);
        for (float x = 0; x <= W; x += 2.0f)
        {
            const float f0 = freqForX (x - 1), f1 = freqForX (x + 1);
            const int k0 = juce::jlimit (1, (int) spec.size() - 1, (int) (f0 * kFftSize / fs));
            const int k1 = juce::jlimit (k0, (int) spec.size() - 1, (int) (f1 * kFftSize / fs));
            float db = kMinDb;
            for (int k = k0; k <= k1; ++k) db = juce::jmax (db, spec[(size_t) k]);
            p.lineTo (x, juce::jmap (db, kMinDb, 0.0f, H, 0.0f));
        }
        p.lineTo (W, H);
        p.closeSubPath();
        return p;
    };
    const auto inP = spectrumPath (inSpec), outP = spectrumPath (outSpec);
    g.setColour (Colours::accent2.withAlpha (0.18f));
    g.fillPath (inP);
    g.setColour (Colours::accent.withAlpha (0.12f));
    g.fillPath (outP);
    g.setColour (Colours::accent.withAlpha (0.55f));
    g.strokePath (outP, juce::PathStrokeType (1.0f));

    const auto s = proc.currentSettings();

    // crossovers
    const float dash[] { 4.0f, 4.0f };
    const bool mbOn = s[mf::pMbOn] > 0.5f || s[mf::pImgOn] > 0.5f;
    for (int k = 0; k < 2; ++k)
    {
        const float x = xForFreq (s[(size_t) (k == 0 ? mf::pXLow : mf::pXHigh)]);
        g.setColour (Colours::accent2.withAlpha (hover == 100 + k || dragging == 100 + k ? 0.9f : (mbOn ? 0.5f : 0.2f)));
        g.drawDashedLine ({ x, 0, x, H }, dash, 2, 1.0f);
    }
    g.setColour (Colours::accent2.withAlpha (0.7f));
    g.setFont (font (10.0f, true));
    const float xl = xForFreq (s[mf::pXLow]), xh = xForFreq (s[mf::pXHigh]);
    g.drawText ("LOW", 0, 4, (int) xl, 12, juce::Justification::centred);
    g.drawText ("MID", (int) xl, 4, (int) (xh - xl), 12, juce::Justification::centred);
    g.drawText ("HIGH", (int) xh, 4, (int) (W - xh), 12, juce::Justification::centred);

    // EQ curve
    const bool eqOn = s[mf::pEqOn] > 0.5f;
    juce::Path curve;
    for (float x = 0; x <= W; x += 2.0f)
    {
        const float y = yForEq ((float) mf::eqResponseDb (s, freqForX (x), fs));
        if (curve.isEmpty()) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    g.setColour ((eqOn ? Colours::text : Colours::dimText).withAlpha (eqOn ? 0.9f : 0.4f));
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    // handles
    for (int i = 0; i < (int) handles.size(); ++i)
    {
        const auto p = handlePos (i);
        const bool hot = hover == i || dragging == i;
        g.setColour ((eqOn ? Colours::accent : Colours::dimText).withAlpha (hot ? 1.0f : 0.8f));
        g.fillEllipse (p.x - 6, p.y - 6, 12, 12);
        g.setColour (Colours::bg);
        g.setFont (font (9.0f, true));
        g.drawText (juce::String (handles[(size_t) i].label).substring (0, 1), juce::Rectangle<float> (p.x - 6, p.y - 6, 12, 12), juce::Justification::centred);
        if (hot)
        {
            const auto& h = handles[(size_t) i];
            juce::String t = proc.param (h.freq)->getCurrentValueAsText();
            if (h.gain >= 0) t << "  " << proc.param (h.gain)->getCurrentValueAsText();
            if (h.q >= 0) t << "  width " << juce::String (s[(size_t) h.q], 1);
            g.setColour (Colours::text);
            g.setFont (font (11.0f));
            g.drawText (t, juce::Rectangle<float> (p.x - 110, p.y - 26, 220, 14), juce::Justification::centred);
        }
    }
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
}

// =====================================================================================  editor

MasterForgeEditor::Knob* MasterForgeEditor::knob (int param, const juce::String& text)
{
    auto k = std::make_unique<Knob>();
    k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 15);
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (font (11.0f));
    const auto& s = mf::kSpecs[param];
    k->slider.getProperties().set ("bipolar", s.min < 0 && std::abs (s.min + s.max) < 0.01f);
    k->slider.setTooltip (s.name);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, s.id, k->slider);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

MasterForgeEditor::Toggle* MasterForgeEditor::toggle (int param, const juce::String& text)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    t->button.setClickingTogglesState (true);
    addAndMakeVisible (t->button);
    t->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, mf::kSpecs[param].id, t->button);
    toggles.push_back (std::move (t));
    return toggles.back().get();
}

MasterForgeEditor::MasterForgeEditor (MasterForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p), spectrum (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (spectrum);

    using namespace mf;
    auto makePanel = [] (const char* title, int on, std::vector<Knob*> ks, int cols)
    {
        Panel pn;
        pn.title = title; pn.onParam = on; pn.knobs = std::move (ks); pn.cols = cols;
        return pn;
    };
    panels.push_back (makePanel ("EQ", pEqOn, { knob (pLowCut, "Low Cut"), knob (pLsFreq, "Low Freq"), knob (pLsGain, "Low"), knob (pHsFreq, "High Freq"),
                                       knob (pB1Freq, "Bell 1"), knob (pB1Gain, "Gain"), knob (pB1Q, "Width"), knob (pHsGain, "High"),
                                       knob (pB2Freq, "Bell 2"), knob (pB2Gain, "Gain"), knob (pB2Q, "Width") }, 4));
    panels.push_back (makePanel ("DYNAMICS", pMbOn, { knob (pThrLow, "Low Thresh"), knob (pRatioLow, "Ratio"), knob (pGainLow, "Makeup"),
                                             knob (pXLow, "Low/Mid"), knob (pMbAttack, "Attack"),
                                             knob (pThrMid, "Mid Thresh"), knob (pRatioMid, "Ratio"), knob (pGainMid, "Makeup"),
                                             knob (pXHigh, "Mid/High"), knob (pMbRelease, "Release"),
                                             knob (pThrHigh, "High Thresh"), knob (pRatioHigh, "Ratio"), knob (pGainHigh, "Makeup") }, 5));
    panels.push_back (makePanel ("WIDTH", pImgOn, { knob (pWidthLow, "Low"), knob (pWidthMid, "Mid"), knob (pWidthHigh, "High"), knob (pMonoBass, "Mono Bass") }, 2));
    panels.push_back (makePanel ("SATURATION", pSatOn, { knob (pDrive, "Drive"), knob (pSatMix, "Mix"), knob (pAirAmount, "Air"), knob (pAirFreq, "Air Freq") }, 2));
    panels.push_back (makePanel ("LIMITER", pLimOn, { knob (pLimGain, "Push"), knob (pCeiling, "Ceiling"), knob (pLimRelease, "Release") }, 2));
    panels.push_back (makePanel ("LEVEL", -1, { knob (pInGain, "Input"), knob (pOutGain, "Output") }, 1));
    for (auto& pn : panels)
        if (pn.onParam >= 0)
            pn.power = toggle (pn.onParam, "ON");

    truePeakButton = toggle (pTruePeak, "True peak");
    truePeakButton->button.setTooltip ("Also catch the peaks between samples, so the file stays under the ceiling after conversion to MP3 or streaming");
    compareButton = toggle (pCompare, "Compare at same loudness");
    compareButton->button.setTooltip ("Hear your original mix, turned up or down to the loudness of the result, so louder doesn't fool your ears");

    soloBox.addItemList ({ "Solo: off", "Solo: low", "Solo: mid", "Solo: high" }, 1);
    soloBox.setTooltip ("Listen to one band alone");
    addAndMakeVisible (soloBox);
    soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, kSpecs[pSolo].id, soloBox);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    auto step = [this] (int d)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    };
    prevPreset.onClick = [step] { step (-1); };
    nextPreset.onClick = [step] { step (1); };
    resetLoudness.onClick = [this] { proc.engine.resetLoudness.store (true); };
    resetLoudness.setTooltip ("Start measuring the integrated loudness and true peak again");
    for (auto* b : { &prevPreset, &nextPreset, &resetLoudness })
        addAndMakeVisible (*b);

    setSize (1200, 740);
    startTimerHz (30);
}

MasterForgeEditor::~MasterForgeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MasterForgeEditor::timerCallback()
{
    spectrum.update();

    auto& m = proc.engine.meters;
    auto decay = [] (float& v, float in) { v = juce::jmax (in, v * 0.85f); };
    decay (outL, m.outPeakL.exchange (0.0f));
    decay (outR, m.outPeakR.exchange (0.0f));
    if (outL > holdL || outR > holdR || ++holdTicks > 45) { holdL = outL; holdR = outR; holdTicks = 0; }
    for (int b = 0; b < 3; ++b)
        band[b] = juce::jmin (m.bandGr[b].exchange (0.0f), band[b] * 0.8f);
    lim = juce::jmin (m.limGr.exchange (0.0f), lim * 0.8f);

    // switched-off modules and controls that do nothing right now look dimmed
    const auto s = proc.currentSettings();
    for (auto& pn : panels)
    {
        const bool on = pn.onParam < 0 || s[(size_t) pn.onParam] > 0.5f;
        for (auto* k : pn.knobs)
        {
            k->slider.setAlpha (on ? 1.0f : 0.4f);
            k->label.setAlpha (on ? 1.0f : 0.4f);
        }
    }
    const bool satOn = s[mf::pSatOn] > 0.5f;
    for (auto* k : panels[3].knobs)
        if (k->slider.getProperties()["air"]) k->slider.setAlpha (satOn ? 1.0f : 0.4f);
    truePeakButton->button.setAlpha (s[mf::pLimOn] > 0.5f ? 1.0f : 0.4f);
    soloBox.setAlpha (s[mf::pMbOn] > 0.5f || s[mf::pImgOn] > 0.5f || s[mf::pSolo] > 0.5f ? 1.0f : 0.6f);

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    repaint (loudArea);
    repaint (grArea);
    repaint (limGrArea);
}

void MasterForgeEditor::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level, float hold, bool gr) const
{
    g.setColour (juce::Colour (0xff0c0e12));
    g.fillRoundedRectangle (r, 2.0f);
    if (gr)
    {
        // gain reduction grows downwards from the top: 0 .. -12 dB
        const float frac = juce::jlimit (0.0f, 1.0f, -level / 12.0f);
        g.setColour (Colours::accent2);
        g.fillRect (r.withHeight (r.getHeight() * frac));
        return;
    }
    auto toFrac = [] (float v) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -60.0f) + 48.0f) / 48.0f); };
    const float f = toFrac (level);
    g.setColour (level > 0.999f ? Colours::warn : Colours::accent);
    g.fillRect (r.withTrimmedTop (r.getHeight() * (1.0f - f)));
    g.setColour (hold > 0.999f ? Colours::warn : Colours::text);
    g.fillRect (r.getX(), r.getBottom() - r.getHeight() * toFrac (hold) - 1, r.getWidth(), 2.0f);
}

void MasterForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    g.setColour (Colours::text);
    g.setFont (font (22.0f, true));
    g.drawText ("MASTERFORGE", 16, 10, 220, 28, juce::Justification::centredLeft);
    g.setColour (Colours::dimText);
    g.setFont (font (12.0f));
    g.drawText ("mastering suite", 186, 14, 200, 22, juce::Justification::centredLeft);

    auto drawPanel = [&g] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
        g.setColour (Colours::accent);
        g.setFont (font (12.0f, true));
        g.drawText (title, r.getX() + 10, r.getY() + 6, r.getWidth() - 20, 16, juce::Justification::centredLeft);
    };
    for (auto& pn : panels)
        drawPanel (pn.area, pn.title);

    // dynamics: gain reduction per band
    {
        auto r = grArea.toFloat();
        g.setFont (font (10.0f));
        const float w = r.getWidth() / 3.0f;
        const char* names[] { "L", "M", "H" };
        for (int b = 0; b < 3; ++b)
        {
            auto col = juce::Rectangle<float> (r.getX() + b * w, r.getY(), w, r.getHeight()).reduced (5, 0);
            g.setColour (Colours::dimText);
            g.drawText (names[b], col.removeFromBottom (12), juce::Justification::centred);
            drawMeter (g, col, band[b], 0, true);
        }
    }
    // limiter gain reduction
    {
        auto r = limGrArea.toFloat();
        g.setColour (Colours::dimText);
        g.setFont (font (10.0f));
        g.drawText ("Reduction " + juce::String (lim, 1) + " dB", r.removeFromTop (14), juce::Justification::centred);
        r = r.reduced (4, 2);
        g.setColour (juce::Colour (0xff0c0e12));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (Colours::accent2);
        const float frac = juce::jlimit (0.0f, 1.0f, -lim / 12.0f);
        g.fillRect (r.withTrimmedLeft (r.getWidth() * (1.0f - frac)));
    }

    // loudness panel
    {
        drawPanel (loudArea, "LOUDNESS");
        auto& m = proc.engine.meters;
        auto r = loudArea.reduced (12);
        r.removeFromTop (22);
        auto meters = r.removeFromRight (34);
        r.removeFromRight (8);
        auto lufs = [] (float v) { return v <= -99.0f ? juce::String ("--") : juce::String (v, 1); };

        g.setColour (Colours::text);
        g.setFont (font (34.0f, true));
        g.drawText (lufs (m.shortTerm.load()), r.removeFromTop (40), juce::Justification::centredLeft);
        g.setColour (Colours::dimText);
        g.setFont (font (11.0f));
        g.drawText ("LUFS short-term (last 3 s)", r.removeFromTop (16), juce::Justification::centredLeft);
        r.removeFromTop (8);

        auto row = [&] (const juce::String& name, const juce::String& value, juce::Colour c)
        {
            auto line = r.removeFromTop (22);
            g.setColour (Colours::dimText);
            g.setFont (font (12.0f));
            g.drawText (name, line, juce::Justification::centredLeft);
            g.setColour (c);
            g.setFont (font (14.0f, true));
            g.drawText (value, line, juce::Justification::centredRight);
        };
        row ("Integrated (whole song)", lufs (m.integrated.load()) + " LUFS", Colours::text);
        row ("Momentary", lufs (m.momentary.load()) + " LUFS", Colours::text);
        const float tp = juce::Decibels::gainToDecibels (m.truePeakMax.load(), -100.0f);
        const auto s = proc.currentSettings();
        row ("True peak (highest)", tp <= -99.0f ? juce::String ("--") : juce::String (tp, 1) + " dB",
             tp > s[mf::pCeiling] + 0.05f && s[mf::pLimOn] > 0.5f ? Colours::warn : Colours::text);
        const float gainMatch = m.shortTerm.load() - m.inShortTerm.load();
        row ("Louder than the original", m.inShortTerm.load() <= -99.0f ? juce::String ("--")
                                         : (gainMatch >= 0 ? "+" : "") + juce::String (gainMatch, 1) + " dB", Colours::text);

        // correlation: -1 (out of phase) .. +1 (mono)
        r.removeFromTop (8);
        g.setColour (Colours::dimText);
        g.setFont (font (11.0f));
        g.drawText ("Stereo correlation", r.removeFromTop (14), juce::Justification::centredLeft);
        auto bar = r.removeFromTop (10).toFloat();
        g.setColour (juce::Colour (0xff0c0e12));
        g.fillRoundedRectangle (bar, 2.0f);
        const float c = juce::jlimit (-1.0f, 1.0f, m.correlation.load());
        const float cx = bar.getCentreX(), x = bar.getX() + (c + 1.0f) * 0.5f * bar.getWidth();
        g.setColour (c < 0 ? Colours::warn : Colours::accent);
        g.fillRect (juce::Rectangle<float> (juce::jmin (cx, x), bar.getY(), std::abs (x - cx), bar.getHeight()));
        g.setColour (Colours::dimText);
        g.drawVerticalLine ((int) cx, bar.getY() - 2, bar.getBottom() + 2);
        auto labels = r.removeFromTop (14);
        g.setFont (font (10.0f));
        g.drawText ("-1", labels, juce::Justification::centredLeft);
        g.drawText ("+1", labels, juce::Justification::centredRight);

        // output level meters
        auto mL = meters.removeFromLeft (15).toFloat(), mR = meters.removeFromRight (15).toFloat();
        auto bottom = mL.removeFromBottom (14); mR.removeFromBottom (14);
        drawMeter (g, mL, outL, holdL, false);
        drawMeter (g, mR, outR, holdR, false);
        g.setColour (Colours::dimText);
        g.drawText ("OUT", bottom.withWidth (34), juce::Justification::centred);
    }
}

void MasterForgeEditor::layoutPanel (Panel& pn)
{
    auto inner = pn.area.reduced (6);
    auto top = inner.removeFromTop (22);
    if (pn.power != nullptr)
        pn.power->button.setBounds (top.removeFromRight (40).reduced (0, 2));
    inner.removeFromTop (4);
    const int rows = 3;
    const int cw = inner.getWidth() / pn.cols, rh = inner.getHeight() / rows;
    for (size_t i = 0; i < pn.knobs.size(); ++i)
    {
        juce::Rectangle<int> cell (inner.getX() + (int) (i % (size_t) pn.cols) * cw, inner.getY() + (int) (i / (size_t) pn.cols) * rh, cw, rh);
        pn.knobs[i]->label.setBounds (cell.removeFromTop (14));
        pn.knobs[i]->slider.setBounds (cell);
    }
}

void MasterForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto header = area.removeFromTop (36);
    compareButton->button.setBounds (header.removeFromRight (200).reduced (0, 4));
    header.removeFromRight (12);
    nextPreset.setBounds (header.removeFromRight (28).reduced (0, 4));
    presetBox.setBounds (header.removeFromRight (210).reduced (2, 4));
    prevPreset.setBounds (header.removeFromRight (28).reduced (0, 4));
    area.removeFromTop (8);

    auto bottom = area.removeFromBottom (300);
    area.removeFromBottom (8);
    loudArea = area.removeFromRight (270);
    area.removeFromRight (8);
    spectrum.setBounds (area);
    resetLoudness.setBounds (loudArea.getRight() - 64, loudArea.getY() + 6, 54, 20);

    // panel widths follow their knob columns
    const float weights[] { 4.0f, 5.0f, 2.0f, 2.0f, 2.2f, 1.2f };
    float total = 0;
    for (float w : weights) total += w;
    const int gap = 8, avail = bottom.getWidth() - gap * ((int) panels.size() - 1);
    for (size_t i = 0; i < panels.size(); ++i)
    {
        const int w = i + 1 == panels.size() ? bottom.getWidth() : juce::roundToInt ((float) avail * weights[i] / total);
        panels[i].area = bottom.removeFromLeft (w);
        bottom.removeFromLeft (gap);
        layoutPanel (panels[i]);
    }

    // dynamics: solo next to the title, band meters in the free cells of the last row
    {
        auto& d = panels[1];
        soloBox.setBounds (d.area.getX() + 90, d.area.getY() + 7, 100, 18);
        auto inner = d.area.reduced (6);
        inner.removeFromTop (26);
        const int cw = inner.getWidth() / 5, rh = inner.getHeight() / 3;
        grArea = { inner.getX() + 3 * cw, inner.getY() + 2 * rh + 6, 2 * cw, rh - 10 };
    }
    // limiter: true-peak switch and the reduction bar in the free space of the last rows
    {
        auto& l = panels[4];
        auto inner = l.area.reduced (6);
        inner.removeFromTop (26);
        const int cw = inner.getWidth() / 2, rh = inner.getHeight() / 3;
        truePeakButton->button.setBounds (inner.getX() + cw + 4, inner.getY() + rh + 26, cw - 8, 24);
        limGrArea = { inner.getX() + 4, inner.getY() + 2 * rh + 10, inner.getWidth() - 8, 34 };
    }
}
