#include "PluginEditor.h"

namespace Colours
{
    const juce::Colour bg      { 0xff141518 };
    const juce::Colour board   { 0xff1d1f24 };
    const juce::Colour panel   { 0xff22252c };
    const juce::Colour outline { 0xff30343d };
    const juce::Colour text    { 0xffe8e9ec };
    const juce::Colour dim     { 0xff8b919c };
    const juce::Colour led     { 0xffff3b30 };
    const juce::Colour accent  { 0xfff5a623 };
}

static juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

// =====================================================================  PedalTile

// What each pedal shows on its face: three knobs (param + printed label) and a mode display
struct Face { int knob[3]; const char* label[3]; };
static const Face kFaces[pedal::kNumModules] {
    { { pedal::pGateThresh, pedal::pGateRelease, pedal::pGateRange },   { "THRESH", "REL", "RANGE" } },
    { { pedal::pSwellRise,  pedal::pSwellSens,   -1 },                  { "RISE", "SENS", "" } },
    { { pedal::pWahSens,    pedal::pWahFreq,     pedal::pWahQ },        { "SENS", "RANGE", "PEAK" } },
    { { pedal::pVibeSpeed,  pedal::pVibeIntensity, pedal::pVibeLevel }, { "SPEED", "INTENS", "VOL" } },
    { { pedal::pPhRate,     pedal::pPhDepth,     pedal::pPhFeedback },  { "RATE", "DEPTH", "FDBK" } },
    { { pedal::pFlRate,     pedal::pFlDepth,     pedal::pFlFeedback },  { "RATE", "DEPTH", "FDBK" } },
    { { pedal::pChRate,     pedal::pChDepth,     pedal::pChMix },       { "RATE", "DEPTH", "MIX" } },
    { { pedal::pTrRate,     pedal::pTrDepth,     pedal::pTrPan },       { "RATE", "DEPTH", "PAN" } },
    { { pedal::pRtDrive,    pedal::pRtBalance,   pedal::pRtMix },       { "DRIVE", "HORN", "MIX" } },
    { { pedal::pDlTime,     pedal::pDlFeedback,  pedal::pDlMix },       { "TIME", "FDBK", "MIX" } },
    { { pedal::pRvDecay,    pedal::pRvTone,      pedal::pRvMix },       { "DECAY", "TONE", "MIX" } },
    { { -1, -1, -1 },                                                   { "", "", "" } },              // wah: treadle
    { { pedal::pHmV1Level,  pedal::pHmV2Level,   pedal::pHmDry },       { "V1", "V2", "DRY" } },
    { { pedal::pLpSend,     pedal::pLpReturn,    pedal::pLpMix },       { "SEND", "RETURN", "MIX" } },
};

static juce::String choiceText (int param, const float* v)
{
    const auto list = juce::StringArray::fromTokens (pedal::kParams[param].choices, "|", "");
    return list[juce::jlimit (0, list.size() - 1, (int) std::lround (v[param]))];
}

// short text for the pedal's little display
static juce::String displayText (int m, const float* v)
{
    using namespace pedal;
    auto up = [] (const juce::String& t) { return t.toUpperCase(); };
    switch (m)
    {
        case mGate:    return juce::String ((int) std::lround (v[pGateThresh])) + " dB";
        case mSwell:   return juce::String ((int) std::lround (v[pSwellRise])) + " ms";
        case mWah:     return juce::String (v[pWahMode] > 0.5f ? "BAND" : "LOW") + (v[pWahDir] > 0.5f ? " DOWN" : " UP");
        case mVibe:    return up (choiceText (pVibeMode, v));
        case mPhaser:  return choiceText (pPhStages, v) + " STAGE";
        case mFlanger: return juce::String (v[pFlManual], 1) + " ms";
        case mChorus:  return choiceText (pChVoices, v) + " VOICE";
        case mTrem:    return up (choiceText (pTrShape, v)) + (v[pTrSync] > 0.5f ? " " + choiceText (pTrSync, v) : juce::String());
        case mRotary:  return up (choiceText (pRtSpeed, v));
        case mDelay:   return up (choiceText (pDlMode, v)) + " " + (v[pDlSync] > 0.5f ? choiceText (pDlSync, v)
                                                                                     : juce::String ((int) std::lround (v[pDlTime])) + "ms");
        case mReverb:  return up (choiceText (pRvMode, v));
        case mPedalWah:return (int) std::lround (v[pPwMode]) == 0 ? up (choiceText (pPwModel, v)) : up (choiceText (pPwMode, v));
        case mHarm:
        {
            static const char* abbr[13] { "maj", "dor", "phr", "lyd", "mix", "min", "loc", "hmin", "mmin", "majP", "minP", "blues", "fixed" };
            juce::String t = (int) std::lround (v[pHmMode]) == 12 ? juce::String() : choiceText (pHmKey, v) + " ";
            t << abbr[juce::jlimit (0, 12, (int) std::lround (v[pHmMode]))];
            // intervals as scale steps: "E min 3+5" = 3rds and 5ths in E minor
            static const char* steps[18] { "", "-8", "-6", "-5", "-4", "-3", "-2", "1", "2", "3", "4", "5", "6", "7", "8", "10", "12", "15" };
            juce::String ivs;
            for (int iv : { (int) std::lround (v[pHmV1]), (int) std::lround (v[pHmV2]) })
                if (iv > 0) ivs << (ivs.isEmpty() ? "" : "+") << steps[juce::jlimit (0, 17, iv)];
            return ivs.isEmpty() ? t : t + " " + ivs;
        }
        default: return {};
    }
}

PedalTile::PedalTile (PedalForgeEditor& o, PedalForgeProcessor& p, int m)
    : module (m), owner (o), proc (p)
{
    footswitch.onStateChange = [this] { repaint(); };
    addAndMakeVisible (footswitch);
    const char* id = pedal::kParams[pedal::kOnParam[m]].id;
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, footswitch);
    onValue = proc.apvts.getRawParameterValue (id);
}

void PedalTile::paint (juce::Graphics& g)
{
    const bool on = onValue != nullptr && onValue->load() > 0.5f;
    const auto& info = pedal::kModules[module];
    float v[pedal::kNumParams];
    for (int i = 0; i < pedal::kNumParams; ++i)
        v[i] = proc.apvts.getRawParameterValue (pedal::kParams[i].id)->load();

    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float sy = r.getHeight() / 252.0f;                 // layout was designed for a 252 px tall pedal
    juce::Colour body (info.colour);
    if (! on) body = body.withMultipliedSaturation (0.35f).withMultipliedBrightness (0.6f);

    juce::Graphics::ScopedSaveState state (g);
    if (dragging) g.setOpacity (0.55f);
    gfx::drawEnclosure (g, r, body, selected);
    gfx::drawLed (g, r.getCentreX(), r.getY() + 13.0f * sy, on);
    const bool loopEmpty = module == pedal::mLoop && ! proc.hasLoopPlugin();
    const juce::String shown = module != pedal::mLoop ? displayText (module, v)
                             : loopEmpty ? juce::String ("EMPTY") : proc.getLoopPluginName().toUpperCase();
    gfx::drawDisplay (g, { r.getX() + 9.0f, r.getY() + 24.0f * sy, r.getWidth() - 18.0f, 16.0f * sy }, shown, on);

    if (module == pedal::mPedalWah)
    {
        const bool pedalMode = pedal::inactiveReason (pedal::pPwPedal, v) == nullptr;
        gfx::drawTreadle (g, { r.getX() + 10.0f, r.getY() + 48.0f * sy, r.getWidth() - 20.0f, 104.0f * sy },
                          proc.apvts.getParameter ("pwPedal")->getValue(), on, pedalMode);
    }
    else
    {
        const auto& face = kFaces[module];
        const float kr = juce::jmin (13.0f * sy, r.getWidth() * 0.15f);
        const juce::Point<float> pos[3] { { r.getX() + r.getWidth() * 0.3f, r.getY() + 66.0f * sy },
                                    { r.getX() + r.getWidth() * 0.7f, r.getY() + 66.0f * sy },
                                    { r.getCentreX(),                r.getY() + 112.0f * sy } };
        for (int k = 0; k < 3; ++k)
        {
            const int p = face.knob[k];
            if (p < 0) continue;
            const bool active = pedal::inactiveReason (p, v) == nullptr && ! loopEmpty;
            gfx::drawKnob (g, pos[k].x, pos[k].y, kr, proc.apvts.getParameter (pedal::kParams[p].id)->getValue(), active);
            g.setColour (juce::Colours::white.withAlpha (active ? 0.85f : 0.35f));
            g.setFont (gfx::font (juce::jmax (6.5f, 7.5f * sy), true));
            g.drawText (face.label[k], juce::Rectangle<float> (pos[k].x - 24.0f, pos[k].y + kr + 3.0f, 48.0f, 10.0f).toNearestInt(),
                        juce::Justification::centred);
        }
    }

    // engraved name
    const auto nameArea = juce::Rectangle<float> (r.getX(), r.getY() + 162.0f * sy, r.getWidth(), 20.0f * sy).toNearestInt();
    g.setFont (gfx::font (juce::jmin (13.0f * sy, r.getWidth() * 0.16f), true));
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (info.shortName, nameArea.translated (0, 1), juce::Justification::centred);
    g.setColour (on ? juce::Colours::white : juce::Colours::white.withAlpha (0.55f));
    g.drawText (info.shortName, nameArea, juce::Justification::centred);

    // what leaves this pedal right now: ST (stereo) or M (mono)
    const bool st = owner.isStereo (module);
    const juce::Rectangle<float> pill (r.getRight() - 25.0f, r.getY() + 7.0f * sy, 19.0f, 11.0f);
    g.setColour (st ? juce::Colour (0xff3d8bfd) : juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (pill, 5.5f);
    g.setColour (st ? juce::Colours::white : juce::Colours::white.withAlpha (0.6f));
    g.setFont (gfx::font (8.0f, true));
    g.drawText (st ? "ST" : "M", pill.toNearestInt(), juce::Justification::centred);
}

void PedalTile::resized()
{
    const auto r = getLocalBounds().reduced (4);
    const int d = juce::jlimit (24, 36, (int) (r.getHeight() * 0.13f));
    footswitch.setBounds (juce::Rectangle<int> (d, d).withCentre ({ r.getCentreX(), r.getBottom() - (int) (r.getHeight() * 0.135f) }));
}

void PedalTile::mouseDown (const juce::MouseEvent&)
{
    owner.selectModule (module);
}

void PedalTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() > 10)
    {
        dragging = true;
        repaint();
    }
    if (dragging)
        owner.dragTile (module, e.getEventRelativeTo (&owner).getPosition());
}

void PedalTile::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        owner.dropTile (module);
        repaint();
    }
}

// =====================================================================  RoutingBlock

void RoutingBlock::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const bool isSplit = block == pedal::kSplitBlock;
    // the connection between the two rows
    g.setColour (juce::Colour (0xff0a0a0a));
    g.fillRoundedRectangle (b.getCentreX() - 3.0f, cableYA, 6.0f, cableYB - cableYA, 3.0f);
    // the junction box on the upper row
    auto box = juce::Rectangle<float> (b.getX() + 2.0f, cableYA - 30.0f, b.getWidth() - 4.0f, 60.0f);
    juce::ColourGradient grad (juce::Colour (0xff4a505c), 0.0f, box.getY(), juce::Colour (0xff272a31), 0.0f, box.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (selected ? juce::Colour (0xfff5a623) : juce::Colours::white.withAlpha (0.25f));
    g.drawRoundedRectangle (box, 6.0f, selected ? 2.0f : 1.0f);
    // lower junction
    auto low = juce::Rectangle<float> (b.getCentreX() - 9.0f, cableYB - 9.0f, 18.0f, 18.0f);
    g.setGradientFill (grad);
    g.fillEllipse (low);
    g.setColour (juce::Colours::white.withAlpha (0.3f));
    g.drawEllipse (low, 1.0f);

    g.setColour (juce::Colours::white);
    g.setFont (gfx::font (9.0f, true));
    g.drawText (isSplit ? "SPLIT" : "MERGE", box.removeFromTop (22.0f).toNearestInt(), juce::Justification::centred);
    juce::String sub;
    if (isSplit)
    {
        const int type = (int) proc.apvts.getRawParameterValue ("spType")->load();
        sub = type == 0 ? "Y" : type == 1 ? "A/B" : juce::String ((int) proc.apvts.getRawParameterValue ("spFreq")->load()) + "Hz";
    }
    else
        sub = proc.apvts.getRawParameterValue ("mgBPhase")->load() > 0.5f ? "A-B" : "A+B";
    g.setColour (juce::Colour (0xfff5a623));
    g.setFont (gfx::font (8.5f, true));
    g.drawText (sub, box.toNearestInt(), juce::Justification::centred);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.setFont (gfx::font (8.0f, true));
    g.drawText ("A", juce::Rectangle<float> (b.getX(), cableYA - 44.0f, b.getWidth(), 12.0f).toNearestInt(), juce::Justification::centred);
    g.drawText ("B", juce::Rectangle<float> (b.getX(), cableYB + 11.0f, b.getWidth(), 12.0f).toNearestInt(), juce::Justification::centred);
}

void RoutingBlock::mouseDown (const juce::MouseEvent&) { owner.selectModule (block); }

// =====================================================================  Editor

PedalForgeEditor::PedalForgeEditor (PedalForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, Colours::outline);
    lnf.setColour (juce::Slider::thumbColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Label::textColourId, Colours::dim);
    lnf.setColour (juce::TextButton::buttonColourId, Colours::panel);
    lnf.setColour (juce::TextButton::textColourOffId, Colours::text);
    lnf.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    lnf.setColour (juce::ToggleButton::textColourId, Colours::text);
    lnf.setColour (juce::ToggleButton::tickColourId, Colours::accent);
    lnf.setColour (juce::ComboBox::backgroundColourId, Colours::panel);
    lnf.setColour (juce::ComboBox::outlineColourId, Colours::outline);
    lnf.setColour (juce::ComboBox::textColourId, Colours::text);
    lnf.setColour (juce::ComboBox::arrowColourId, Colours::accent);
    lnf.setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    lnf.setColour (juce::PopupMenu::textColourId, Colours::text);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.35f));
    setLookAndFeel (&lnf);

    for (int m = 0; m < pedal::kNumModules; ++m)
    {
        tiles[(size_t) m] = std::make_unique<PedalTile> (*this, proc, m);
        addAndMakeVisible (*tiles[(size_t) m]);
    }

    addChildComponent (splitBlock);
    addChildComponent (mergeBlock);
    splitBlock.setTooltip ("Split: click to choose Y, A/B route or crossover");
    mergeBlock.setTooltip ("Merge: click to set the level, pan and polarity of each path");
    positionBox.setTooltip ("Where this pedal sits: in the main chain, or on one of the two parallel paths");
    positionBox.onChange = [this]
    {
        const int id = positionBox.getSelectedId();
        if (id > 0 && selected >= 0)
        {
            proc.moveToLane (selected, id - 1);
            layoutBoard();
            refreshPositionBox();
        }
    };
    addAndMakeVisible (positionBox);

    // presets
    for (int i = 0; i < pedal::kNumPresets; ++i)
        presetBox.addItem (pedal::kPresets[i].name, i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
        {
            proc.setCurrentProgram (id - 1);
            presetHint.setText ("Put this instance: " + juce::String (pedal::kPresets[id - 1].hint), juce::dontSendNotification);
        }
    };
    auto stepPreset = [this] (int d)
    {
        const int n = pedal::kNumPresets;
        presetBox.setSelectedId ((proc.getCurrentProgram() + d + n) % n + 1, juce::sendNotificationSync);
    };
    presetPrev.onClick = [stepPreset] { stepPreset (-1); };
    presetNext.onClick = [stepPreset] { stepPreset (1); };
    presetHint.setFont (font (12.0f));
    presetHint.setColour (juce::Label::textColourId, Colours::accent);
    for (juce::Component* c : { (juce::Component*) &presetBox, (juce::Component*) &presetPrev,
                                (juce::Component*) &presetNext, (juce::Component*) &presetHint })
        addAndMakeVisible (c);

    // global in / out / trails
    for (auto* s : { &inGain, &outGain })
    {
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
        s->setTextValueSuffix (" dB");
        s->setNumDecimalPlacesToDisplay (1);
        addAndMakeVisible (s);
    }
    inLabel.setText ("Input", juce::dontSendNotification);
    outLabel.setText ("Output", juce::dontSendNotification);
    for (auto* l : { &inLabel, &outLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (font (11.0f));
        addAndMakeVisible (l);
    }
    inAtt  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "inGain", inGain);
    outAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "outGain", outGain);
    widthK.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
    balanceK.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
    widthK.setNumDecimalPlacesToDisplay (2);
    balanceK.setNumDecimalPlacesToDisplay (2);
    widthK.setTooltip ("Stereo width of the whole output: 0 = mono, 1 = as is, 2 = extra wide");
    addAndMakeVisible (widthK); addAndMakeVisible (balanceK);
    widthLabel.setText ("Width", juce::dontSendNotification);
    balanceLabel.setText ("Balance", juce::dontSendNotification);
    for (auto* l : { &widthLabel, &balanceLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (font (11.0f));
        addAndMakeVisible (l);
    }
    widthAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "width", widthK);
    balanceAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "balance", balanceK);

    learnButton.setTooltip ("Play the root note, or a phrase in your key, for a few seconds");
    learnButton.onClick = [this]
    {
        if (proc.isLearning()) proc.stopLearn();
        else { proc.startLearn(); learnMessage = {}; }
    };
    loopPicker.setTextWhenNothingSelected ("Choose amp / plugin...");
    loopPicker.onChange = [this] { loopPicked(); };
    loopOpen.onClick = [this] { proc.showLoopWindow(); };
    loopOpen.setTooltip ("Open the loaded plugin's own window");
    loopStatus.setFont (font (13.0f));
    loopStatus.setColour (juce::Label::textColourId, Colours::accent);
    loopPresetBox.setTextWhenNothingSelected ("Amp preset...");
    loopPresetBox.setTextWhenNoChoicesAvailable ("Load a plugin first");
    loopPresetBox.setTooltip ("Presets for the plugin in the loop: its own programs, and snapshots you save here "
                              "(the whole plugin state: model, IR and knobs)");
    loopPresetBox.onChange = [this] { loopPresetPicked(); };
    for (juce::Component* c : { (juce::Component*) &loopPicker, (juce::Component*) &loopOpen, (juce::Component*) &loopStatus,
                                (juce::Component*) &loopPresetBox })
        addChildComponent (c);

    harmStatus.setFont (font (13.0f));
    harmStatus.setColour (juce::Label::textColourId, Colours::accent);
    addChildComponent (learnButton);
    addChildComponent (harmStatus);

    trails.setTooltip ("Delay and reverb tails keep ringing after you switch them off");
    addAndMakeVisible (trails);
    trailsAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "trails", trails);

    // selected-pedal panel
    pedalTitle.setFont (font (20.0f, true));
    pedalTitle.setColour (juce::Label::textColourId, Colours::text);
    pedalHint.setFont (font (12.0f));
    auto step = [this] (int d)
    {
        if (selected < 0) return;
        const auto lists = proc.getLaneLists();
        const int lane = proc.getLanes()[(size_t) selected];
        const auto& v = lists[(size_t) lane];
        const int idx = (int) (std::find (v.begin(), v.end(), selected) - v.begin());
        proc.moveModule (selected, lane, idx + d);
        layoutBoard();
    };
    moveLeft.onClick  = [step] { step (-1); };
    moveRight.onClick = [step] { step (1); };
    for (juce::Component* c : { (juce::Component*) &pedalTitle, (juce::Component*) &pedalHint,
                                (juce::Component*) &moveLeft, (juce::Component*) &moveRight })
        addAndMakeVisible (c);

    setResizable (true, true);
    setResizeLimits (1150, 700, 1950, 1300);
    setSize (1360, 800);
    selectModule (selected);
    startTimerHz (20);
}

PedalForgeEditor::~PedalForgeEditor()
{
    stopTimer();
    sliderAtt.clear(); comboAtt.clear(); buttonAtt.clear();
    inAtt.reset(); outAtt.reset(); trailsAtt.reset(); widthAtt.reset(); balanceAtt.reset();
    setLookAndFeel (nullptr);
}

void PedalForgeEditor::selectModule (int module)
{
    selected = module;
    for (auto& t : tiles)
    {
        t->selected = t->module == module;
        t->repaint();
    }
    splitBlock.selected = module == pedal::kSplitBlock;
    mergeBlock.selected = module == pedal::kMergeBlock;
    splitBlock.repaint(); mergeBlock.repaint();
    buildControls();
}

void PedalForgeEditor::refreshPositionBox()
{
    positionBox.clear (juce::dontSendNotification);
    const bool par = proc.hasParallelPaths();
    if (par)
    {
        positionBox.addItem ("Before the split", 1);
        positionBox.addItem ("Path A (top)", 2);
        positionBox.addItem ("Path B (bottom)", 3);
        positionBox.addItem ("After the merge", 4);
    }
    else
    {
        positionBox.addItem ("Main chain", 1);
        positionBox.addItem ("Path A: split here into two paths", 2);
        positionBox.addItem ("Path B: split here into two paths", 3);
    }
    if (selected >= 0)
    {
        const int lane = proc.getLanes()[(size_t) selected];
        positionBox.setSelectedId (par ? lane + 1 : 1, juce::dontSendNotification);
    }
}

void PedalForgeEditor::buildControls()
{
    sliderAtt.clear(); comboAtt.clear(); buttonAtt.clear();
    controls.clear(); controlLabels.clear(); controlParam.clear();

    const bool isBlock = selected < 0;
    const auto& info = pedal::kModules[isBlock ? 0 : selected];
    pedalTitle.setText (selected == pedal::kSplitBlock ? "Split" : selected == pedal::kMergeBlock ? "Merge" : info.name, juce::dontSendNotification);
    juce::String hint = "Usually: " + juce::String (info.placement)
                      + "   (drag pedals to reorder; drop one on the lower row to run two parallel paths)";
    if (selected == pedal::kSplitBlock)
        hint = "Y: both paths get the full signal.  A/B Route: send it to A, B or both.  Crossover: lows to Path A, highs to Path B.";
    if (selected == pedal::kMergeBlock)
        hint = "Level and pan for each path, and B's polarity. Y-split paths are mixed at half level each, so two dry paths = unity.";
    moveLeft.setVisible (! isBlock); moveRight.setVisible (! isBlock); positionBox.setVisible (! isBlock);
    if (! isBlock) refreshPositionBox();
    if (selected == pedal::mPedalWah)
        hint = "Rock it with your expression pedal: in REAPER click the Pedal knob, then the FX window's Param > Learn, and move your pedal.";
    if (selected == pedal::mHarm)
        hint = "Play single notes. Pick Key and Scale, or press Learn key and play the root note (or a phrase) for a few seconds.";
    learnButton.setVisible (selected == pedal::mHarm);
    harmStatus.setVisible (selected == pedal::mHarm);
    if (selected == pedal::mLoop)
        hint = "Load your amp plugin (e.g. TONE3000) here. Pedals left of LOOP go into the amp, pedals right of it come after. "
               "Mix below 100% blends in the clean signal (kept in time with the amp).";
    for (juce::Component* c : { (juce::Component*) &loopPicker, (juce::Component*) &loopOpen, (juce::Component*) &loopStatus,
                                (juce::Component*) &loopPresetBox })
        c->setVisible (selected == pedal::mLoop);
    if (selected == pedal::mLoop) { refreshLoopPicker(); refreshLoopPresets(); }
    pedalHint.setText (hint, juce::dontSendNotification);
    const juce::Colour col (isBlock ? 0xff8a93a3 : info.colour);

    for (int i = 0; i < pedal::kNumParams; ++i)
    {
        const auto& s = pedal::kParams[i];
        if (s.module != selected || (! isBlock && i == pedal::kOnParam[selected]))
            continue;

        auto label = std::make_unique<juce::Label> (juce::String(), s.name);
        label->setJustificationType (juce::Justification::centred);
        label->setFont (font (12.0f));
        addAndMakeVisible (*label);

        if (s.kind == pedal::kChoice)
        {
            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (juce::StringArray::fromTokens (s.choices, "|", ""), 1);
            addAndMakeVisible (*box);
            comboAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, s.id, *box));
            controls.push_back (std::move (box));
        }
        else if (s.kind == pedal::kBool)
        {
            auto t = std::make_unique<juce::ToggleButton> ("On");
            addAndMakeVisible (*t);
            buttonAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, s.id, *t));
            controls.push_back (std::move (t));
        }
        else
        {
            auto k = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            k->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 16);
            k->setColour (juce::Slider::rotarySliderFillColourId, col.brighter (0.4f));
            if (juce::String (s.unit).isNotEmpty())
                k->setTextValueSuffix (" " + juce::String (s.unit));
            // sensible precision: 380 ms, 2.5 kHz-ish values, -6.0 dB, 0.35
            const juce::String unit (s.unit);
            k->setNumDecimalPlacesToDisplay (unit == "ms" || unit == "ct" || (unit == "Hz" && s.max > 100.0f) ? 0
                                             : unit == "dB" || unit == "st" ? 1 : 2);
            addAndMakeVisible (*k);
            sliderAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, s.id, *k));
            controls.push_back (std::move (k));
        }
        controlLabels.push_back (std::move (label));
        controlParam.push_back (i);
    }
    updateActiveControls();
    resized();
    repaint();
}

void PedalForgeEditor::layoutBoard()
{
    shownOrder = proc.getOrder();
    shownLanes = proc.getLanes();
    const auto area = boardArea.reduced (0, 12).toFloat();
    layout.compute (proc.getLaneLists(), { area.getX(), area.getY(), area.getWidth(), area.getHeight() }, dragging);
    for (int m = 0; m < pedal::kNumModules; ++m)
    {
        if (m == dragging) continue;
        const auto& t = layout.tile[m];
        tiles[(size_t) m]->setBounds (juce::Rectangle<float> (t.x, t.y, t.w, t.h).toNearestInt());
    }
    for (auto* blk : { &splitBlock, &mergeBlock })
    {
        const auto& r = blk == &splitBlock ? layout.split : layout.merge;
        blk->setVisible (layout.parallel);
        blk->setBounds (juce::Rectangle<float> (r.x, r.y, r.w, r.h).toNearestInt());
        blk->cableYA = layout.cableYA - (float) blk->getY();
        blk->cableYB = layout.cableYB - (float) blk->getY();
    }
    if (! layout.parallel && (selected == pedal::kSplitBlock || selected == pedal::kMergeBlock))
        selectModule (pedal::mReverb);
    if (selected >= 0) refreshPositionBox();
    repaint();
}

void PedalForgeEditor::dragTile (int module, juce::Point<int> pos)
{
    if (dragging != module)
    {
        dragging = module;
        layoutBoard();                      // the others close the gap
        tiles[(size_t) module]->toFront (false);
    }
    dragPos = pos;
    auto& t = *tiles[(size_t) module];
    t.setBounds (t.getBounds().withCentre (pos));
    drop = layout.dropAt ((float) pos.x, (float) pos.y);
    repaint();
}

void PedalForgeEditor::dropTile (int module)
{
    if (drop.lane >= 0)
    {
        if (drop.splitAt >= 0) proc.moveToNewPath (module, pedal::kLaneB, drop.splitAt);
        else proc.moveModule (module, drop.lane, drop.index);
    }
    dragging = -1;
    drop = {};
    layoutBoard();
}

bool PedalForgeEditor::isStereo (int source) const
{
    if (source >= 0 && source < pedal::kNumModules) return stereo[(size_t) source];
    switch (source)
    {
        case board::kSrcIn:     return stereo[pedal::kNumModules];
        case board::kSrcSplitA: return stereo[pedal::kNumModules + 1];
        case board::kSrcSplitB: return stereo[pedal::kNumModules + 2];
        case board::kSrcMerge:  return stereo[pedal::kNumModules + 3];
        default:                return false;
    }
}

void PedalForgeEditor::updateStereo()
{
    bool changed = false;
    auto upd = [&changed] (bool& state, float amount)
    {
        const bool next = state ? amount > 0.0015f : amount > 0.004f;   // hysteresis: no flicker on the edge
        changed |= next != state;
        state = next;
    };
    for (int m = 0; m < pedal::kNumModules; ++m) upd (stereo[(size_t) m], proc.stereoOut (m));
    upd (stereo[pedal::kNumModules], proc.stereoIn());
    upd (stereo[pedal::kNumModules + 1], proc.stereoPathA());
    upd (stereo[pedal::kNumModules + 2], proc.stereoPathB());
    upd (stereo[pedal::kNumModules + 3], proc.stereoMerge());
    if (changed) repaint (boardArea);
}

void PedalForgeEditor::drawCables (juce::Graphics& g)
{
    for (const auto& c : layout.cables)
        if (c.pts.size() == 2)
            gfx::drawCable (g, c.pts[0].x, c.pts[1].x, c.pts[0].y, isStereo (c.source));
}

// Dim and disable controls that have no effect in the current setting, with the reason as a tooltip
void PedalForgeEditor::updateActiveControls()
{
    float v[pedal::kNumParams];
    for (int i = 0; i < pedal::kNumParams; ++i)
        v[i] = proc.apvts.getRawParameterValue (pedal::kParams[i].id)->load();
    for (size_t k = 0; k < controls.size(); ++k)
    {
        const char* why = pedal::inactiveReason (controlParam[k], v);
        if (why == nullptr && pedal::kParams[controlParam[k]].module == pedal::mLoop && ! proc.hasLoopPlugin())
            why = "No plugin loaded: pick one below";
        const bool active = why == nullptr;
        auto* c = controls[k].get();
        if (c->isEnabled() != active)
        {
            c->setEnabled (active);
            c->setAlpha (active ? 1.0f : 0.3f);
            controlLabels[k]->setAlpha (active ? 1.0f : 0.35f);
        }
        const juce::String tip = active ? juce::String() : juce::String (why);
        if (auto* tc = dynamic_cast<juce::SettableTooltipClient*> (c))
            if (tc->getTooltip() != tip) tc->setTooltip (tip);
        if (controlLabels[k]->getTooltip() != tip) controlLabels[k]->setTooltip (tip);
    }

    // Learn key only matters when the key does
    const char* why = pedal::inactiveReason (pedal::pHmKey, v);
    const bool learnActive = why == nullptr || proc.isLearning();
    if (learnButton.isEnabled() != learnActive)
    {
        learnButton.setEnabled (learnActive);
        learnButton.setAlpha (learnActive ? 1.0f : 0.35f);
    }
    learnButton.setTooltip (learnActive ? juce::String ("Play the root note, or a phrase in your key, for a few seconds")
                                        : juce::String (why));
}

void PedalForgeEditor::refreshLoopPicker()
{
    loopFiles = proc.findLoopPlugins();
    loopPicker.clear (juce::dontSendNotification);
    for (int i = 0; i < loopFiles.size(); ++i)
        loopPicker.addItem (loopFiles[i].getFileNameWithoutExtension(), i + 1);
    if (! loopFiles.isEmpty()) loopPicker.addSeparator();
    loopPicker.addItem ("Browse for a .vst3...", 1000);
    if (proc.hasLoopPlugin()) loopPicker.addItem ("Unload " + proc.getLoopPluginName(), 1001);
    loopPicker.setText (proc.hasLoopPlugin() ? proc.getLoopPluginName() : juce::String(), juce::dontSendNotification);
}

void PedalForgeEditor::loopPicked()
{
    const int id = loopPicker.getSelectedId();
    auto finish = [this] (const juce::String& error)
    {
        loopMessage = error;
        refreshLoopPicker();
        refreshLoopPresets();
        if (error.isEmpty() && proc.hasLoopPlugin()) proc.showLoopWindow();
    };
    if (id >= 1 && id <= loopFiles.size())
        finish (proc.loadLoopPlugin (loopFiles[id - 1]));
    else if (id == 1001)
    {
        proc.unloadLoopPlugin();
        finish ({});
    }
    else if (id == 1000)
    {
        loopChooser = std::make_unique<juce::FileChooser> ("Choose a VST3 plugin", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.vst3");
        loopChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::canSelectDirectories,
                                  [this, finish] (const juce::FileChooser& fc)
                                  {
                                      const auto f = fc.getResult();
                                      if (f != juce::File()) finish (proc.loadLoopPlugin (f));
                                      else refreshLoopPicker();
                                  });
    }
}

// ---- presets for the plugin in the loop
void PedalForgeEditor::refreshLoopPresets()
{
    loopPresetBox.clear (juce::dontSendNotification);
    loopPrograms = proc.getLoopPrograms();
    loopSnapshots = proc.getLoopSnapshots();
    if (! proc.hasLoopPlugin()) return;
    if (! loopPrograms.isEmpty())
    {
        loopPresetBox.addSectionHeading (proc.getLoopPluginName() + " programs");
        for (int i = 0; i < loopPrograms.size() && i < 190; ++i) loopPresetBox.addItem (loopPrograms[i], 1 + i);
    }
    loopPresetBox.addSectionHeading ("Saved in PedalForge");
    for (int i = 0; i < loopSnapshots.size() && i < 600; ++i) loopPresetBox.addItem (loopSnapshots[i], 200 + i);
    loopPresetBox.addSeparator();
    loopPresetBox.addItem ("Save current settings as preset...", 900);
    const auto cur = proc.getLoopPresetName();
    if (loopSnapshots.contains (cur))
    {
        loopPresetBox.addItem ("Update '" + cur + "' with current settings", 903);
        loopPresetBox.addItem ("Delete '" + cur + "'", 901);
    }
    loopPresetBox.addItem ("Open presets folder", 902);
    loopPresetBox.setText (cur, juce::dontSendNotification);
}

void PedalForgeEditor::loopPresetPicked()
{
    const int id = loopPresetBox.getSelectedId();
    const auto cur = proc.getLoopPresetName();
    if (id >= 1 && id < 200) proc.setLoopProgram (id - 1);
    else if (id >= 200 && id < 900) loopMessage = proc.loadLoopSnapshot (loopSnapshots[id - 200]);
    else if (id == 901) proc.deleteLoopSnapshot (cur);
    else if (id == 903) loopMessage = proc.saveLoopSnapshot (cur);
    else if (id == 902)
    {
        const auto dir = proc.loopPresetFolder();
        dir.createDirectory();
        dir.startAsProcess();
    }
    else if (id == 900)
    {
        saveDialog = std::make_unique<juce::AlertWindow> ("Save amp preset",
                                                          "Saves everything the plugin in the loop is set to right now.",
                                                          juce::MessageBoxIconType::NoIcon, this);
        saveDialog->addTextEditor ("name", cur.isNotEmpty() ? cur : juce::String ("My tone"), "Name:");
        saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
        {
            if (result == 1 && saveDialog != nullptr)
                loopMessage = proc.saveLoopSnapshot (saveDialog->getTextEditorContents ("name"));
            saveDialog.reset();
            refreshLoopPresets();
        }), false);
        refreshLoopPresets();
        return;
    }
    refreshLoopPresets();
}

static juce::String noteName (int midi)
{
    return midi < 0 ? juce::String ("-") : juce::MidiMessage::getMidiNoteName (midi, true, true, 4);
}

void PedalForgeEditor::timerCallback()
{
    updateActiveControls();

    // meters: fast attack, slow fall
    meterL = std::max (proc.peakL(), meterL * 0.85f);
    meterR = std::max (proc.peakR(), meterR * 0.85f);
    repaint (meterArea);

    if (selected == pedal::mLoop)
    {
        juce::String txt = loopMessage.isNotEmpty() ? loopMessage
                         : proc.hasLoopPlugin() ? "Loaded: " + proc.getLoopPluginName() + "   latency "
                                                  + juce::String (proc.getLoopLatency()) + " samples (REAPER compensates it)"
                                                : juce::String ("No plugin loaded: the loop passes your signal straight through");
        if (loopStatus.getText() != txt) loopStatus.setText (txt, juce::dontSendNotification);
        loopOpen.setEnabled (proc.hasLoopPlugin());
    }

    // harmonizer: learning + what it hears
    const auto learned = proc.pollLearn();
    if (learned.isNotEmpty()) { learnMessage = learned; learnMessageTicks = 20 * 6; }
    if (selected == pedal::mHarm)
    {
        juce::String txt;
        if (proc.isLearning())
        {
            learnButton.setButtonText ("Stop");
            txt = "Listening... " + juce::String ((int) (proc.learnProgress() * 100.0f)) + "%   hearing: " + noteName (proc.learnHearing());
        }
        else
        {
            learnButton.setButtonText ("Learn key");
            const int n = proc.detectedNote();
            txt = "Playing: " + noteName (n);
            for (int v = 0; v < 2; ++v)
            {
                const int st = proc.harmonySemis (v);
                if (n >= 0 && st > -999) txt << "    Voice " << (v + 1) << ": " << noteName (n + st);
            }
            if (learnMessageTicks > 0) { --learnMessageTicks; txt = learnMessage + "      " + txt; }
        }
        harmStatus.setText (txt, juce::dontSendNotification);
    }

    updateStereo();
    if (dragging < 0 && (proc.getOrder() != shownOrder || proc.getLanes() != shownLanes))
        layoutBoard();
    for (auto& t : tiles)
        t->repaint();
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void PedalForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    g.setColour (Colours::text);
    g.setFont (font (24.0f, true));
    g.drawText ("PEDALFORGE", 18, 10, 220, 34, juce::Justification::centredLeft);
    g.setColour (Colours::dim);
    g.setFont (font (12.0f));
    g.drawText ("modulation + time pedals, zero latency, chain them any way you like", 18, 40, 420, 16, juce::Justification::centredLeft);

    // output meters
    if (! meterArea.isEmpty())
    {
        auto m = meterArea.toFloat();
        const float bw = (m.getWidth() - 4.0f) / 2.0f;
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (m.getX() + (float) c * (bw + 4.0f), m.getY(), bw, m.getHeight());
            g.setColour (Colours::board);
            g.fillRoundedRectangle (bar, 2.0f);
            const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (c == 0 ? meterL : meterR, -60.0f) + 60.0f) / 60.0f);
            auto fill = bar.withTrimmedTop (bar.getHeight() * (1.0f - v));
            g.setColour (v > 0.95f ? Colours::led : v > 0.8f ? Colours::accent : juce::Colour (0xff4cd964));
            g.fillRoundedRectangle (fill, 2.0f);
        }
        g.setColour (Colours::dim);
        g.setFont (font (9.0f));
        g.drawText ("L  R", meterArea.withY (meterArea.getBottom()).withHeight (12), juce::Justification::centred);
    }

    // the board, with patch cables between the pedals in chain order
    {
        juce::ColourGradient bg (juce::Colour (0xff24262c), 0.0f, (float) boardArea.getY(), juce::Colour (0xff17181c), 0.0f, (float) boardArea.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (boardArea.toFloat(), 12.0f);
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (boardArea.toFloat(), 12.0f, 1.0f);

        if (! layout.parallel)
        {
            // the empty lower row: drop a pedal here to create two parallel paths
            const auto& rb = layout.rowB;
            const juce::Rectangle<float> strip (rb.x, rb.y, rb.w, rb.h);
            const bool hot = dragging >= 0 && drop.splitAt >= 0;
            juce::Path outline; outline.addRoundedRectangle (strip.reduced (2.0f), 8.0f);
            juce::Path dashed;
            const float dashes[] { 6.0f, 5.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (hot ? Colours::accent : Colours::outline.brighter (0.3f));
            g.fillPath (dashed);
            g.setColour (hot ? Colours::accent : Colours::dim.withAlpha (0.8f));
            g.setFont (font (12.0f));
            g.drawText ("Drop a pedal here to split the chain into two parallel paths (like Helix): it goes on Path B, "
                        "the main line becomes Path A", strip.toNearestInt(), juce::Justification::centred);
        }
        else
        {
            g.setColour (Colours::dim.withAlpha (0.6f));
            g.setFont (font (10.0f, true));
            if (layout.lists[pedal::kLaneA].empty())
                g.drawText ("PATH A: DRY", juce::Rectangle<float> (layout.split.r(), layout.cableYA - 22.0f,
                                                                   layout.merge.x - layout.split.r(), 14.0f).toNearestInt(), juce::Justification::centred);
            if (layout.lists[pedal::kLaneB].empty())
                g.drawText ("PATH B: DRY", juce::Rectangle<float> (layout.split.r(), layout.cableYB - 22.0f,
                                                                   layout.merge.x - layout.split.r(), 14.0f).toNearestInt(), juce::Justification::centred);
        }

        const float cy = layout.cableYA;
        g.setFont (font (11.0f, true));
        g.setColour (Colours::dim);
        g.drawText ("IN", boardArea.getX() + 4, (int) cy - 34, 40, 14, juce::Justification::centred);
        g.drawText ("OUT", boardArea.getRight() - 44, (int) cy - 34, 40, 14, juce::Justification::centred);
        g.setFont (font (9.0f, true));
        const bool inSt = isStereo (board::kSrcIn);
        g.setColour (inSt ? juce::Colour (0xff3d8bfd) : Colours::dim);
        g.drawText (inSt ? "STEREO" : "MONO", boardArea.getX() + 2, (int) cy + 12, 44, 12, juce::Justification::centred);
        const int lastSrc = layout.cables.empty() ? board::kSrcIn : layout.cables.back().source;
        const bool outSt = proc.isStereoBus() && isStereo (lastSrc);
        g.setColour (outSt ? juce::Colour (0xff3d8bfd) : Colours::dim);
        g.drawText (proc.isStereoBus() ? (outSt ? "STEREO" : "MONO") : "MONO BUS", boardArea.getRight() - 50, (int) cy + 12, 48, 12,
                    juce::Justification::centred);
        drawCables (g);
    }

    // selected pedal panel
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (panelArea.toFloat(), 10.0f);
    g.setColour (selected < 0 ? juce::Colour (0xff8a93a3) : juce::Colour (pedal::kModules[selected].colour));
    g.fillRoundedRectangle (panelArea.toFloat().removeFromLeft (8.0f), 4.0f);
}

void PedalForgeEditor::paintOverChildren (juce::Graphics& g)
{
    // stereo / mono legend
    {
        auto lg = juce::Rectangle<int> (boardArea.getRight() - 300, boardArea.getBottom() + 1, 290, 12);
        g.setFont (font (9.5f));
        g.setColour (Colours::dim);
        g.drawText ("ST = stereo signal (double cable)    M = mono (single cable)", lg, juce::Justification::centredRight);
    }
    if (dragging < 0 || drop.lane < 0)
        return;
    // show where the dragged pedal will land
    g.setColour (Colours::accent.withAlpha (drop.splitAt >= 0 ? 0.35f : 1.0f));
    g.fillRoundedRectangle (drop.marker.x, drop.marker.y, drop.marker.w, drop.marker.h, 3.0f);
}

void PedalForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto header = area.removeFromTop (58);

    // right side of header: meters, trails, balance, width, output, input
    auto io = header.removeFromRight (390);
    meterArea = io.removeFromRight (26).withTrimmedBottom (12).reduced (0, 2);
    io.removeFromRight (6);
    trails.setBounds (io.removeFromRight (74).withSizeKeepingCentre (74, 26));
    auto balA = io.removeFromRight (64);
    balanceLabel.setBounds (balA.removeFromTop (14));
    balanceK.setBounds (balA);
    auto widA = io.removeFromRight (64);
    widthLabel.setBounds (widA.removeFromTop (14));
    widthK.setBounds (widA);
    auto outA = io.removeFromRight (70);
    outLabel.setBounds (outA.removeFromTop (14));
    outGain.setBounds (outA);
    auto inA = io.removeFromRight (70);
    inLabel.setBounds (inA.removeFromTop (14));
    inGain.setBounds (inA);

    // presets in the middle
    auto pr = header.withTrimmedLeft (440).removeFromTop (30).withSizeKeepingCentre (juce::jmin (380, header.getWidth() - 440), 28);
    presetPrev.setBounds (pr.removeFromLeft (30));
    presetNext.setBounds (pr.removeFromRight (30));
    presetBox.setBounds (pr.reduced (4, 0));
    presetHint.setBounds (header.withTrimmedLeft (440).removeFromBottom (24));

    area.removeFromTop (8);
    boardArea = area.removeFromTop (juce::jmax (330, (int) (area.getHeight() * 0.6f)));
    area.removeFromTop (14);
    panelArea = area;
    layoutBoard();

    auto pnl = panelArea.reduced (20, 12);
    auto top = pnl.removeFromTop (30);
    moveRight.setBounds (top.removeFromRight (80));
    top.removeFromRight (6);
    moveLeft.setBounds (top.removeFromRight (80));
    top.removeFromRight (10);
    positionBox.setBounds (top.removeFromRight (250));
    pedalTitle.setBounds (top);
    pedalHint.setBounds (pnl.removeFromTop (20));
    pnl.removeFromTop (8);

    if (selected == pedal::mLoop)
    {
        auto bottom = pnl.removeFromBottom (30);
        loopPicker.setBounds (bottom.removeFromLeft (240));
        bottom.removeFromLeft (8);
        loopOpen.setBounds (bottom.removeFromLeft (100));
        bottom.removeFromLeft (8);
        loopPresetBox.setBounds (bottom.removeFromLeft (240));
        bottom.removeFromLeft (12);
        loopStatus.setBounds (bottom);
        pnl.removeFromBottom (6);
    }
    if (selected == pedal::mHarm)
    {
        auto bottom = pnl.removeFromBottom (30);
        learnButton.setBounds (bottom.removeFromLeft (110));
        bottom.removeFromLeft (12);
        harmStatus.setBounds (bottom);
        pnl.removeFromBottom (6);
    }
    const int cw = juce::jmin (120, pnl.getWidth() / juce::jmax (1, (int) controls.size()));
    for (size_t i = 0; i < controls.size(); ++i)
    {
        auto cell = pnl.removeFromLeft (cw).reduced (4, 0);
        controlLabels[i]->setBounds (cell.removeFromTop (18));
        if (dynamic_cast<juce::Slider*> (controls[i].get()) != nullptr)
            controls[i]->setBounds (cell.withHeight (juce::jmin (cell.getHeight(), 110)));
        else
            controls[i]->setBounds (cell.withHeight (28).translated (0, 20));
    }
}
