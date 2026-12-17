#include "PluginEditor.h"
#if MASTERFORGE_ART
 #include "MasterArt.h"
#endif

namespace
{
    constexpr int kCellW = 64;      // one knob
    constexpr int kLadderW = 16;
    constexpr int kTitleH = 32;
    constexpr int kVuW = 118, kVuH = 92;

    juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    // an LCD window set into the panel (same as VoxChain's choice windows)
    void lcdWindow (juce::Graphics& g, juce::Rectangle<float> r, float corner = 4.0f)
    {
        g.setColour (Colours::lcd);
        g.fillRoundedRectangle (r, corner);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.7f), 0.0f, r.getY(),
                                                 juce::Colours::transparentBlack, 0.0f, r.getY() + 8.0f, false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (r, corner, 1.0f);
    }

    // LCD text with a slight glow
    void lcdText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour ink)
    {
        g.setColour (ink.withAlpha (0.25f));
        g.drawText (t, r.translated (0.0f, 0.5f).expanded (0.5f), j, false);
        g.setColour (ink);
        g.drawText (t, r, j, false);
    }

    void plate (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour colour, int& screw)
    {
        // shadow, then a smoked plate the backdrop shows through
        for (int i = 6; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.07f));
            g.fillRoundedRectangle (r.expanded ((float) i * 0.6f).translated (0.0f, (float) i * 0.7f), 7.0f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x8a181b20), 0.0f, r.getY(), juce::Colour (0xa608090b), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.16f));   // bevel: light top edge, dark outline
        g.drawLine (r.getX() + 6.0f, r.getY() + 0.5f, r.getRight() - 6.0f, r.getY() + 0.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (colour.withAlpha (0.65f));
        g.fillRect (r.getX() + 1.0f, r.getY() + 3.0f, 2.0f, r.getHeight() - 6.0f);   // colour edge on the left

        for (auto p : { r.getTopLeft() + juce::Point<float> (7.0f, 7.0f), r.getTopRight() + juce::Point<float> (-7.0f, 7.0f),
                        r.getBottomLeft() + juce::Point<float> (7.0f, -7.0f), r.getBottomRight() + juce::Point<float> (-7.0f, -7.0f) })
            hw::drawScrew (g, p, 3.6f, (float) (screw++ * 37 % 180) * 0.0174533f);

        // enamel badge with the module's name
        g.setFont (font (12.0f, true));
        const float bw = (float) title.length() * 8.6f + 16.0f;
        const juce::Rectangle<float> badge (r.getX() + 18.0f, r.getY() + 9.0f, bw, 20.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (badge.translated (0.0f, 1.5f), 3.0f);
        g.setGradientFill (juce::ColourGradient (colour.brighter (0.25f), 0.0f, badge.getY(), colour.darker (0.35f), 0.0f, badge.getBottom(), false));
        g.fillRoundedRectangle (badge, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawHorizontalLine ((int) badge.getY() + 1, badge.getX() + 2.0f, badge.getRight() - 2.0f);
        g.setColour (juce::Colour (0xff121316));
        g.drawText (title, badge, juce::Justification::centred, false);
    }

    int badgeWidth (const juce::String& title) { return (int) ((float) title.length() * 8.6f) + 16 + 30; }
}

// =====================================================================================  spectrum + EQ

SpectrumView::SpectrumView (MasterForgeProcessor& p) : proc (p)
{
    fftData.assign ((size_t) kFftSize * 2, 0.0f);
    inSpec.assign ((size_t) kFftSize / 2, kMinDb);
    outSpec.assign ((size_t) kFftSize / 2, kMinDb);
    handles = { { mf::pLowCut, -1, -1, "C", Colours::clean },
                { mf::pLsFreq, mf::pLsGain, -1, "L", Colours::eq },
                { mf::pB1Freq, mf::pB1Gain, mf::pB1Q, "1", Colours::eq },
                { mf::pB2Freq, mf::pB2Gain, mf::pB2Q, "2", Colours::eq },
                { mf::pHsFreq, mf::pHsGain, -1, "H", Colours::eq } };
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

std::vector<int> SpectrumView::paramsOf (int target) const
{
    if (target >= 100) return { target == 100 ? mf::pXLow : mf::pXHigh };
    const auto& h = handles[(size_t) target];
    if (h.gain >= 0) return { h.freq, h.gain };
    return { h.freq };
}

void SpectrumView::setParam (int p, float value)
{
    if (auto* rp = proc.param (p))
        rp->setValueNotifyingHost (rp->convertTo0to1 (juce::jlimit (mf::kSpecs[p].min, mf::kSpecs[p].max, value)));
}

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position);
    if (dragging >= 0)
        for (int p : paramsOf (dragging))
            if (auto* rp = proc.param (p)) rp->beginChangeGesture();
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const float f = freqForX (juce::jlimit (0.0f, (float) getWidth(), e.position.x));
    if (dragging >= 100)
        setParam (dragging == 100 ? mf::pXLow : mf::pXHigh, f);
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
    if (dragging >= 0)
        for (int p : paramsOf (dragging))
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
    if (auto* rp = proc.param (h.gain >= 0 ? h.gain : h.freq))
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
        // a sine reads its level; tilted +3 dB per octave around 1 kHz so a balanced mix looks level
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
    lcdWindow (g, getLocalBounds().toFloat());
    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (1));

    // grid, printed faintly on the screen
    g.setFont (font (9.5f, true));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForFreq (f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) x, 0, H);
        g.setColour (Colours::dimText.withAlpha (0.8f));
        g.drawText (f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f), (int) x + 3, (int) H - 14, 30, 12, juce::Justification::left);
    }
    for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = yForEq (db);
        g.setColour (juce::Colours::white.withAlpha (std::abs (db) < 0.1f ? 0.16f : 0.07f));
        g.drawHorizontalLine ((int) y, 0, W);
        g.setColour (Colours::dimText.withAlpha (0.8f));
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), (int) W - 30, (int) y - 12, 26, 12, juce::Justification::right);
    }

    // spectra: input in bone, output in the EQ's teal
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
    g.setColour (Colours::clean.withAlpha (0.10f));
    g.fillPath (inP);
    g.setGradientFill (juce::ColourGradient (Colours::eq.withAlpha (0.28f), 0, 0, Colours::eq.withAlpha (0.04f), 0, H, false));
    g.fillPath (outP);
    g.setColour (Colours::eq.withAlpha (0.7f));
    g.strokePath (outP, juce::PathStrokeType (1.0f));

    const auto s = proc.currentSettings();

    // crossovers, in the dynamics colour
    const float dash[] { 4.0f, 4.0f };
    const bool bandsUsed = s[mf::pMbOn] > 0.5f || s[mf::pImgOn] > 0.5f;
    for (int k = 0; k < 2; ++k)
    {
        const float x = xForFreq (s[(size_t) (k == 0 ? mf::pXLow : mf::pXHigh)]);
        g.setColour (Colours::dyn.withAlpha (hover == 100 + k || dragging == 100 + k ? 0.95f : (bandsUsed ? 0.55f : 0.2f)));
        g.drawDashedLine ({ x, 0, x, H }, dash, 2, 1.2f);
    }
    g.setFont (font (10.0f, true));
    const float xl = xForFreq (s[mf::pXLow]), xh = xForFreq (s[mf::pXHigh]);
    const auto ink = Colours::dyn.withAlpha (bandsUsed ? 0.9f : 0.35f);
    lcdText (g, "LOW", { 0, 6, xl, 12 }, juce::Justification::centred, ink);
    lcdText (g, "MID", { xl, 6, xh - xl, 12 }, juce::Justification::centred, ink);
    lcdText (g, "HIGH", { xh, 6, W - xh, 12 }, juce::Justification::centred, ink);

    // EQ curve, glowing
    const bool eqOn = s[mf::pEqOn] > 0.5f;
    juce::Path curve;
    for (float x = 0; x <= W; x += 2.0f)
    {
        const float y = yForEq ((float) mf::eqResponseDb (s, freqForX (x), fs));
        if (curve.isEmpty()) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    const auto curveInk = eqOn ? Colours::text : Colours::dimText.withAlpha (0.5f);
    g.setColour (curveInk.withAlpha (0.18f));
    g.strokePath (curve, juce::PathStrokeType (5.0f));
    g.setColour (curveInk);
    g.strokePath (curve, juce::PathStrokeType (1.8f));

    // handles: little LEDs
    for (int i = 0; i < (int) handles.size(); ++i)
    {
        const auto p = handlePos (i);
        const auto& h = handles[(size_t) i];
        const bool hot = hover == i || dragging == i;
        const auto c = eqOn ? h.colour : Colours::dimText;
        if (hot || eqOn)
        {
            g.setGradientFill (juce::ColourGradient (c.withAlpha (hot ? 0.6f : 0.3f), p.x, p.y, c.withAlpha (0.0f), p.x + 16.0f, p.y, true));
            g.fillEllipse (p.x - 16, p.y - 16, 32, 32);
        }
        g.setGradientFill (juce::ColourGradient (c.brighter (0.6f), p.x - 2, p.y - 3, c, p.x + 3, p.y + 4, true));
        g.fillEllipse (p.x - 7, p.y - 7, 14, 14);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawEllipse (p.x - 7, p.y - 7, 14, 14, 0.8f);
        g.setColour (juce::Colour (0xff121316));
        g.setFont (font (9.0f, true));
        g.drawText (h.label, juce::Rectangle<float> (p.x - 7, p.y - 7, 14, 14), juce::Justification::centred);
        if (hot)
        {
            juce::String t = proc.param (h.freq)->getCurrentValueAsText();
            if (h.gain >= 0) t << "  " << proc.param (h.gain)->getCurrentValueAsText();
            if (h.q >= 0) t << "  width " << juce::String (s[(size_t) h.q], 1);
            g.setFont (font (11.0f, true));
            lcdText (g, t, juce::Rectangle<float> (p.x - 110, p.y - 28, 220, 14), juce::Justification::centred, Colours::eq);
        }
    }
    g.restoreState();
}

// =====================================================================================  editor

MasterForgeEditor::Knob* MasterForgeEditor::knob (int param, const juce::String& text, const juce::String& tip)
{
    auto k = std::make_unique<Knob>();
    const auto& s = mf::kSpecs[param];
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    k->slider.setTooltip (tip);
    if (s.min < 0 && std::abs (s.min + s.max) < 0.01f)
        k->slider.getProperties().set (hw::kBipolar, true);   // the lit scale grows from the middle
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (font (11.0f, true));
    k->label.setTooltip (tip);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, s.id, k->slider);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

MasterForgeEditor::Toggle* MasterForgeEditor::toggle (int param, const juce::String& text, const juce::String& tip)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    t->button.setClickingTogglesState (true);
    t->button.setTooltip (tip);
    addAndMakeVisible (t->button);
    t->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, mf::kSpecs[param].id, t->button);
    toggles.push_back (std::move (t));
    return toggles.back().get();
}

MasterForgeEditor::Section& MasterForgeEditor::section (const juce::String& title, juce::Colour colour, int onParam, int cols)
{
    Section s;
    s.title = title; s.colour = colour; s.onParam = onParam; s.cols = cols;
    sections.push_back (std::move (s));
    return sections.back();
}

MasterForgeEditor::MasterForgeEditor (MasterForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p), spectrum (p)
{
    setLookAndFeel (&look);
#if MASTERFORGE_ART
    {
        int size = 0;
        if (auto* data = MasterArt::getNamedResource (MasterArt::namedResourceList[0], size))
            painting = juce::ImageCache::getFromMemory (data, size);
    }
#endif
    addAndMakeVisible (spectrum);

    using namespace mf;
    {
        auto& s = section ("EQ", Colours::eq, pEqOn, 4);
        s.knobs = { knob (pLowCut, "Low Cut", "Removes rumble below this frequency that nobody hears but that eats loudness."),
                    knob (pLsFreq, "Low Freq", "Where the low shelf starts."),
                    knob (pLsGain, "Low", "More or less bass: everything below Low Freq."),
                    knob (pHsFreq, "High Freq", "Where the high shelf starts."),
                    knob (pB1Freq, "Bell 1", "First bell: usually low mids (mud around 200-500 Hz)."),
                    knob (pB1Gain, "Gain", "Boost or cut around Bell 1."),
                    knob (pB1Q, "Width", "Higher = a narrower bell."),
                    knob (pHsGain, "High", "More or less top end: everything above High Freq."),
                    knob (pB2Freq, "Bell 2", "Second bell: usually presence or harshness (2-5 kHz)."),
                    knob (pB2Gain, "Gain", "Boost or cut around Bell 2."),
                    knob (pB2Q, "Width", "Higher = a narrower bell.") };
    }
    {
        auto& s = section ("DYNAMICS", Colours::dyn, pMbOn, 5);
        s.knobs = { knob (pThrLow, "Low Thr", "Lows louder than this get turned down."),
                    knob (pRatioLow, "Ratio", "How hard: 2:1 is gentle, 6:1 is firm."),
                    knob (pGainLow, "Makeup", "Turns the low band back up after compression."),
                    knob (pXLow, "Low/Mid", "Where low ends and mid begins (also the dashed line on the screen)."),
                    knob (pMbAttack, "Attack", "How fast it grabs. Slower lets drum hits through."),
                    knob (pThrMid, "Mid Thr", "Mids louder than this get turned down."),
                    knob (pRatioMid, "Ratio", "How hard: 2:1 is gentle, 6:1 is firm."),
                    knob (pGainMid, "Makeup", "Turns the mid band back up after compression."),
                    knob (pXHigh, "Mid/High", "Where mid ends and high begins."),
                    knob (pMbRelease, "Release", "How fast it lets go."),
                    knob (pThrHigh, "High Thr", "Highs louder than this get turned down (tames harsh cymbals)."),
                    knob (pRatioHigh, "Ratio", "How hard: 2:1 is gentle, 6:1 is firm."),
                    knob (pGainHigh, "Makeup", "Turns the high band back up after compression.") };
        s.ladders = { mLow, mMid, mHigh };
        soloBox.addItemList ({ "SOLO OFF", "SOLO LOW", "SOLO MID", "SOLO HIGH" }, 1);
        soloBox.setTooltip ("Listen to one band alone");
        soloBox.setColour (juce::ComboBox::textColourId, Colours::dyn);
        addAndMakeVisible (soloBox);
        soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, kSpecs[pSolo].id, soloBox);
        s.topButtons = { &soloBox };
    }
    {
        auto& s = section ("WIDTH", Colours::width, pImgOn, 2);
        s.knobs = { knob (pWidthLow, "Low", "Stereo width of the lows. Less is tighter."),
                    knob (pWidthMid, "Mid", "Stereo width of the mids."),
                    knob (pWidthHigh, "High", "Stereo width of the highs. More sounds wider and airier."),
                    knob (pMonoBass, "Mono Bass", "Everything below this is mono: a solid centre for kick and bass.") };
    }
    {
        auto& s = section ("SATURATION", Colours::sat, pSatOn, 2);
        s.knobs = { knob (pDrive, "Drive", "Rounds off peaks like tape. Quiet parts keep their level."),
                    knob (pSatMix, "Mix", "Blend of saturated and clean."),
                    knob (pAirAmount, "Air", "Adds sheen and sparkle above Air Freq."),
                    knob (pAirFreq, "Air Freq", "Where the air starts.") };
    }
    {
        auto& s = section ("LIMITER", Colours::limiter, pLimOn, 2);
        s.knobs = { knob (pLimGain, "Push", "Drives the song into the limiter: this is what makes it louder."),
                    knob (pCeiling, "Ceiling", "The highest level that gets out. -1 dB is safe for streaming."),
                    knob (pLimRelease, "Release", "How fast it lets go. Short is louder, long is smoother.") };
        s.ladders = { mLim };
        truePeakButton = toggle (pTruePeak, "TRUE PEAK", "Also catches the peaks between samples, so the file stays under the ceiling after MP3 or streaming conversion.");
        s.topButtons = { &truePeakButton->button };
    }
    {
        auto& s = section ("LEVEL", Colours::level, -1, 1);
        s.knobs = { knob (pInGain, "Input", "Level going in."),
                    knob (pOutGain, "Output", "Level after the limiter.") };
    }
    for (auto& s : sections)
    {
        for (auto* k : s.knobs)
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, s.colour);
        if (s.onParam >= 0)
        {
            s.power = toggle (s.onParam, "ON", "Switch " + s.title.toLowerCase() + " on or off");
            s.power->button.setColour (juce::TextButton::buttonOnColourId, s.colour);
        }
    }
    truePeakButton->button.setColour (juce::TextButton::buttonOnColourId, Colours::limiter);

    compareButton = toggle (pCompare, "COMPARE", "Hear your original mix at the same loudness as the result, so louder doesn't fool your ears.");
    compareButton->button.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffd166));

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    presetBox.setTooltip ("Starting points by style. Every knob can be changed afterwards.");
    presetBox.setColour (juce::ComboBox::textColourId, Colours::limiter);
    addAndMakeVisible (presetBox);
    plugButton.setClickingTogglesState (false);
    plugButton.onClick = [this] { proc.plug.showMenu (plugButton, [this] { updatePlugButton(); }); };
    addAndMakeVisible (plugButton);
    updatePlugButton();
    auto step = [this] (int d)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    };
    prevPreset.onClick = [step] { step (-1); };
    nextPreset.onClick = [step] { step (1); };
    resetLoudness.onClick = [this] { proc.engine.resetLoudness.store (true); };
    resetLoudness.setTooltip ("Start measuring the whole-song loudness and the highest true peak again");
    resetLoudness.setColour (juce::TextButton::buttonOnColourId, Colours::loud);
    for (auto* b : { &prevPreset, &nextPreset, &resetLoudness })
    {
        b->getProperties().set ("noLed", true);
        addAndMakeVisible (*b);
    }

    setSize (1480, 790);
    addAndMakeVisible (zoom.button);
    zoom.start();
    startTimerHz (30);
}

MasterForgeEditor::~MasterForgeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

int MasterForgeEditor::sectionWidth (const Section& s) const
{
    int top = badgeWidth (s.title);
    if (s.power != nullptr) top += 50;
    for (auto* c : s.topButtons) top += c->getWidth() > 0 ? c->getWidth() + 6 : 106;
    const int body = s.cols * kCellW + (s.ladders.empty() ? 0 : 10 + (int) s.ladders.size() * (kLadderW + 6));
    return juce::jmax (top, body + 24);
}

juce::Rectangle<int> MasterForgeEditor::ladderArea (const Section& s) const
{
    auto r = s.area.reduced (12).withTrimmedTop (kTitleH + 6).withTrimmedBottom (4);
    return r.removeFromRight ((int) s.ladders.size() * (kLadderW + 6));
}

void MasterForgeEditor::layoutSection (Section& s)
{
    auto title = s.area.reduced (12, 0).withTrimmedTop (9).withHeight (22);
    if (s.power != nullptr)
        s.power->button.setBounds (title.removeFromRight (46));
    for (auto it = s.topButtons.rbegin(); it != s.topButtons.rend(); ++it)
    {
        title.removeFromRight (6);
        (*it)->setBounds (title.removeFromRight (100));
    }

    auto body = s.area.reduced (12).withTrimmedTop (kTitleH + 2);
    if (! s.ladders.empty()) body.removeFromRight ((int) s.ladders.size() * (kLadderW + 6) + 6);
    body = body.withSizeKeepingCentre (juce::jmin (body.getWidth(), s.cols * kCellW), body.getHeight());
    const int rows = 3, rh = body.getHeight() / rows;
    for (size_t i = 0; i < s.knobs.size(); ++i)
    {
        juce::Rectangle<int> cell (body.getX() + (int) (i % (size_t) s.cols) * kCellW, body.getY() + (int) (i / (size_t) s.cols) * rh, kCellW, rh);
        s.knobs[i]->label.setBounds (cell.removeFromTop (16));
        s.knobs[i]->slider.setBounds (cell.withTrimmedTop (2));
    }
}

void MasterForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (14);
    auto header = area.removeFromTop (46);
    compareButton->button.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, 26));
    header.removeFromRight (16);
    nextPreset.setBounds (header.removeFromRight (30).withSizeKeepingCentre (30, 26));
    header.removeFromRight (4);
    presetBox.setBounds (header.removeFromRight (220).withSizeKeepingCentre (220, 28));
    header.removeFromRight (4);
    prevPreset.setBounds (header.removeFromRight (30).withSizeKeepingCentre (30, 26));
    header.removeFromRight (12);
    zoom.button.setBounds (header.removeFromRight (86).withSizeKeepingCentre (86, 26));
    header.removeFromRight (8);
    plugButton.setBounds (header.removeFromRight (180).withSizeKeepingCentre (180, 26));
    area.removeFromTop (4);

    const int gap = 10;
    auto top = area.removeFromTop (330);
    area.removeFromTop (gap);

    // top row: the screen, and the loudness panel with its VU meters
    loudPlate = top.removeFromRight (420);
    top.removeFromRight (gap);
    screenPlate = top;
    spectrum.setBounds (screenPlate.reduced (12).withTrimmedTop (kTitleH + 2));
    resetLoudness.setBounds (loudPlate.getRight() - 12 - 70, loudPlate.getY() + 9, 70, 22);
    auto inner = loudPlate.reduced (12).withTrimmedTop (kTitleH + 2);
    vuArea = inner.removeFromRight (kVuW + 4);
    inner.removeFromRight (10);
    loudText = inner;

    // bottom row: the modules; spare width goes to the bigger ones
    int natural = 0;
    for (auto& s : sections) natural += sectionWidth (s);
    const int spare = juce::jmax (0, area.getWidth() - natural - gap * ((int) sections.size() - 1));
    for (size_t i = 0; i < sections.size(); ++i)
    {
        auto& s = sections[i];
        const int w = i + 1 == sections.size() ? area.getWidth() : sectionWidth (s) + spare * sectionWidth (s) / juce::jmax (1, natural);
        s.area = area.removeFromLeft (w);
        area.removeFromLeft (gap);
        layoutSection (s);
    }
    renderBackdrop();
}

// Everything that doesn't move, drawn once: the artwork (or a night sky), the plates with screws and badges, the title.
void MasterForgeEditor::renderBackdrop()
{
    const int w = getWidth(), h = getHeight();
    backdrop = juce::Image (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), true);
    juce::Graphics g (backdrop);

    if (painting.isValid())
    {
        const float scale = juce::jmax ((float) w / (float) painting.getWidth(), (float) h / (float) painting.getHeight());
        const float pw = (float) painting.getWidth() * scale, ph = (float) painting.getHeight() * scale;
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (painting, juce::Rectangle<float> (((float) w - pw) * 0.5f, ((float) h - ph) * 0.25f, pw, ph));
    }
    else
    {
        // VoxChain's night sky
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d5d66), 0.0f, 0.0f, juce::Colour (0xff050608), 0.0f, (float) h * 0.55f, false));
        g.fillAll();
        juce::Random rnd (11);
        for (int i = 0; i < 280; ++i)
        {
            const float x = rnd.nextFloat() * (float) w, y = rnd.nextFloat() * (float) h, s = rnd.nextFloat() * 1.4f + 0.3f;
            g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.6f + 0.2f));
            g.fillEllipse (x, y, s, s);
        }
        g.setGradientFill (juce::ColourGradient (Colours::limiter.withAlpha (0.5f), (float) w * 0.5f, 30.0f,
                                                 Colours::limiter.withAlpha (0.0f), (float) w * 0.5f + 160.0f, 30.0f, true));
        g.fillEllipse ((float) w * 0.5f - 160.0f, -130.0f, 320.0f, 320.0f);
    }

    // darken the top so the title reads on a busy painting
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, 80.0f, false));
    g.fillRect (0, 0, w, 80);
    g.setFont (font (30.0f, true));
    hw::engraved (g, "MASTERFORGE", { 18.0f, 12.0f, 260.0f, 36.0f }, juce::Justification::centredLeft, Colours::text);
    g.setFont (font (12.5f, true));
    hw::engraved (g, "MASTERING SUITE", { 252.0f, 22.0f, 200.0f, 20.0f }, juce::Justification::centredLeft, Colours::clean);

    int screw = 0;
    plate (g, screenPlate.toFloat(), "SPECTRUM + EQ", Colours::clean, screw);
    plate (g, loudPlate.toFloat(), "LOUDNESS", Colours::loud, screw);
    for (auto& s : sections)
        plate (g, s.area.toFloat(), s.title, s.colour, screw);
}

void MasterForgeEditor::updatePlugButton()
{
    const auto text = proc.plug.buttonText();
    if (plugButton.getButtonText() != text) plugButton.setButtonText (text);
    plugButton.setToggleState (proc.plug.isLoaded() && proc.plug.isOn(), juce::dontSendNotification);
    juce::String tip = proc.plug.isLoaded() ? "Click: open it, move it, turn it off, swap or remove it"
                                            : "Load a VST3 plugin before MasterForge (or after it): tape, an outboard compressor, a TONE3000 capture ...";
    if (proc.plug.isLoaded() && proc.plug.latencySamples() > 0)
        tip << ". It delays the sound by " << proc.plug.latencySamples() << " samples (the host makes up for it)";
    if (plugButton.getTooltip() != tip) plugButton.setTooltip (tip);
}

void MasterForgeEditor::timerCallback()
{
    updatePlugButton();
    spectrum.update();

    auto& m = proc.engine.meters;
    const float gr[kNumMeters] { -m.bandGr[0].exchange (0.0f), -m.bandGr[1].exchange (0.0f), -m.bandGr[2].exchange (0.0f), -m.limGr.exchange (0.0f) };
    for (int i = 0; i < kNumMeters; ++i)
        meterValues[i] = juce::jmax (gr[i], meterValues[i] - 0.8f);   // jump up at once, fall back gently
    const float in = juce::Decibels::gainToDecibels (m.inPeak.exchange (0.0f), -60.0f);
    const float out = juce::Decibels::gainToDecibels (juce::jmax (m.outPeakL.exchange (0.0f), m.outPeakR.exchange (0.0f)), -60.0f);
    needle[0] += (in - needle[0]) * 0.35f;   // VU needles: a little mass, so they swing rather than jump
    needle[1] += (out - needle[1]) * 0.35f;

    // dim what is off or has no effect right now
    const auto s = proc.currentSettings();
    for (auto& sec : sections)
    {
        const bool on = sec.onParam < 0 || s[(size_t) sec.onParam] > 0.5f;
        for (auto* k : sec.knobs) { k->slider.setAlpha (on ? 1.0f : 0.4f); k->label.setAlpha (on ? 1.0f : 0.5f); }
        for (auto* c : sec.topButtons) c->setAlpha (on ? 1.0f : 0.5f);
    }
    if (s[mf::pMonoBass] < 20.0f) sections[2].knobs[3]->slider.setAlpha (0.4f);
    if (s[mf::pAirAmount] < 0.001f) sections[3].knobs[3]->slider.setAlpha (0.4f);
    if (s[mf::pSatMix] < 0.001f) sections[3].knobs[0]->slider.setAlpha (0.4f);
    truePeakButton->button.setAlpha (s[mf::pLimOn] > 0.5f ? 1.0f : 0.5f);
    if (s[mf::pSolo] > 0.5f) soloBox.setAlpha (1.0f);   // solo works even with dynamics off

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    repaint (loudPlate);
    for (auto& sec : sections)
        if (! sec.ladders.empty())
            repaint (ladderArea (sec));
}

void MasterForgeEditor::drawLadder (juce::Graphics& g, juce::Rectangle<int> r, int meter, juce::Colour colour) const
{
    static const char* names[kNumMeters] { "L", "M", "H", "GR" };
    auto label = r.removeFromBottom (14).toFloat();
    g.setFont (font (9.0f, true));
    hw::engraved (g, names[meter], label.expanded (8.0f, 0.0f), juce::Justification::centred, Colours::dimText);

    // a column of LEDs: gain reduction lights from the top down, 0..12 dB
    auto bar = r.toFloat().reduced (0.0f, 2.0f);
    g.setColour (Colours::lcd);
    g.fillRoundedRectangle (bar, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawRoundedRectangle (bar, 2.5f, 0.8f);
    const int n = 14;
    const float seg = (bar.getHeight() - 4.0f) / (float) n;
    const float v = meterValues[meter];
    for (int i = 0; i < n; ++i)
    {
        const bool lit = v > (float) i * 12.0f / (float) n + 0.15f;
        const juce::Rectangle<float> led (bar.getX() + 3.0f, bar.getY() + 2.0f + (float) i * seg + 1.0f, bar.getWidth() - 6.0f, seg - 2.0f);
        g.setColour (lit ? colour : colour.withAlpha (0.12f));
        g.fillRoundedRectangle (led, 1.0f);
    }
}

// a needle VU, as in VoxChain
void MasterForgeEditor::drawVu (juce::Graphics& g, juce::Rectangle<float> r, float db, const juce::String& name) const
{
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 5.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4e55), 0.0f, r.getY(), juce::Colour (0xff15171a), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);
    const auto face = r.reduced (5.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6e6bc), face.getCentreX(), face.getY(), juce::Colour (0xffcdb47e), face.getCentreX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);

    const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.18f);
    const float len = face.getHeight() * 0.98f;
    auto angleFor = [] (float d)
    {
        auto pos = [] (float x) { return std::pow (10.0f, x / 40.0f); };
        return juce::jmap (pos (juce::jlimit (-40.0f, 3.0f, d)), pos (-40.0f), pos (3.0f), -0.82f, 0.82f);
    };

    g.saveState();
    g.reduceClipRegion (face.toNearestInt());
    juce::Path red;
    red.addCentredArc (pivot.x, pivot.y, len * 0.86f, len * 0.86f, 0.0f, angleFor (-6.0f), angleFor (3.0f), true);
    g.setColour (juce::Colour (0xffc4302b));
    g.strokePath (red, juce::PathStrokeType (3.0f));
    g.setFont (font (8.5f, true));
    for (int d : { -40, -30, -20, -15, -10, -6, -3, 0, 3 })
    {
        const float a = angleFor ((float) d);
        const auto p1 = pivot.getPointOnCircumference (len * 0.8f, a), p2 = pivot.getPointOnCircumference (len * 0.9f, a);
        g.setColour (d > -6 ? juce::Colour (0xffb0201c) : juce::Colour (0xff2a2418));
        g.drawLine ({ p1, p2 }, 1.2f);
        if (d == -20 || d == -10 || d == -6 || d == -3 || d == 0 || d == 3)
        {
            const auto t = pivot.getPointOnCircumference (len * 0.7f, a);
            g.drawText (d > 0 ? "+" + juce::String (d) : juce::String (d), juce::Rectangle<float> (20.0f, 10.0f).withCentre (t), juce::Justification::centred, false);
        }
    }
    g.setColour (juce::Colour (0xff2a2418));
    g.setFont (font (10.0f, true));
    g.drawText (name, face.withTrimmedTop (face.getHeight() * 0.5f).withTrimmedBottom (4.0f), juce::Justification::centredBottom, false);
    const float a = angleFor (db);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawLine ({ pivot.translated (2.0f, 1.0f), pivot.getPointOnCircumference (len * 0.92f, a).translated (2.0f, 1.0f) }, 1.4f);
    g.setColour (juce::Colour (0xff1a1410));
    g.drawLine ({ pivot, pivot.getPointOnCircumference (len * 0.92f, a) }, 1.4f);
    g.restoreState();

    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f), face.getX(), face.getY(),
                                             juce::Colours::white.withAlpha (0.0f), face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.45f), 3.0f);
}

// the loudness readout: an LCD with the numbers, the correlation bar, and the VU meters beside it
void MasterForgeEditor::drawLoudness (juce::Graphics& g) const
{
    auto& m = proc.engine.meters;
    const auto s = proc.currentSettings();
    const auto ink = Colours::loud;
    auto r = loudText.toFloat();
    lcdWindow (g, r);
    r = r.reduced (12.0f, 8.0f);
    auto lufs = [] (float v) { return v <= -99.0f ? juce::String ("--") : juce::String (v, 1); };

    g.setFont (font (38.0f, true));
    lcdText (g, lufs (m.shortTerm.load()), r.removeFromTop (44.0f), juce::Justification::centredLeft, ink);
    g.setFont (font (10.0f, true));
    lcdText (g, "LUFS SHORT-TERM (LAST 3 S)", r.removeFromTop (14.0f), juce::Justification::centredLeft, ink.withAlpha (0.6f));
    r.removeFromTop (10.0f);

    auto row = [&] (const juce::String& name, const juce::String& value, juce::Colour c)
    {
        auto line = r.removeFromTop (21.0f);
        g.setFont (font (10.5f, true));
        lcdText (g, name, line, juce::Justification::centredLeft, ink.withAlpha (0.6f));
        g.setFont (font (14.0f, true));
        lcdText (g, value, line, juce::Justification::centredRight, c);
    };
    row ("WHOLE SONG", lufs (m.integrated.load()) + " LUFS", ink);
    row ("MOMENTARY", lufs (m.momentary.load()) + " LUFS", ink);
    const float tp = juce::Decibels::gainToDecibels (m.truePeakMax.load(), -100.0f);
    row ("TRUE PEAK (HIGHEST)", tp <= -99.0f ? juce::String ("--") : juce::String (tp, 1) + " dB",
         tp > s[mf::pCeiling] + 0.05f && s[mf::pLimOn] > 0.5f ? Colours::warn : ink);
    const float louder = m.shortTerm.load() - m.inShortTerm.load();
    row ("LOUDER THAN ORIGINAL", m.inShortTerm.load() <= -99.0f ? juce::String ("--") : (louder >= 0 ? "+" : "") + juce::String (louder, 1) + " dB", ink);

    // correlation: -1 (cancels in mono) .. +1 (mono)
    r.removeFromTop (10.0f);
    g.setFont (font (10.0f, true));
    lcdText (g, "STEREO CORRELATION", r.removeFromTop (13.0f), juce::Justification::centredLeft, ink.withAlpha (0.6f));
    auto bar = r.removeFromTop (12.0f);
    const int n = 20;
    const float c = juce::jlimit (-1.0f, 1.0f, m.correlation.load());
    const float segW = bar.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float v0 = -1.0f + 2.0f * (float) i / (float) n, v1 = v0 + 2.0f / (float) n;
        const bool lit = c >= 0 ? (v1 > 0.0f && v0 < c) : (v0 < 0.0f && v1 > c);
        const auto col = v0 < 0 ? Colours::warn : ink;
        g.setColour (lit ? col : col.withAlpha (0.12f));
        g.fillRoundedRectangle (bar.getX() + (float) i * segW + 1.0f, bar.getY(), segW - 2.0f, bar.getHeight(), 1.0f);
    }
    auto labels = r.removeFromTop (13.0f);
    g.setFont (font (9.0f, true));
    lcdText (g, "-1", labels, juce::Justification::centredLeft, ink.withAlpha (0.6f));
    lcdText (g, "+1", labels, juce::Justification::centredRight, ink.withAlpha (0.6f));

    auto vu = vuArea.toFloat();
    const float vh = juce::jmin ((float) kVuH, (vu.getHeight() - 10.0f) / 2.0f);
    drawVu (g, vu.removeFromTop (vh), needle[0], "IN");
    vu.removeFromTop (vu.getHeight() - vh);
    drawVu (g, vu, needle[1], "OUT");
}

void MasterForgeEditor::paint (juce::Graphics& g)
{
    if (backdrop.isValid())
        g.drawImageAt (backdrop, 0, 0);
    else
        g.fillAll (Colours::bg);

    drawLoudness (g);
    for (auto& s : sections)
        if (! s.ladders.empty())
        {
            auto meters = ladderArea (s);
            for (int m : s.ladders)
                drawLadder (g, meters.removeFromLeft (kLadderW + 6).withTrimmedRight (6), m, s.colour);
        }
}
