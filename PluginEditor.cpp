#include "PluginEditor.h"
#include "BinaryData.h"
#include <cmath>

void BeatFXLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                         float sliderPos, float rotaryStartAngle,
                                         float rotaryEndAngle, juce::Slider&)
{
    const float radius = static_cast<float>(juce::jmin(width, height)) * 0.45f;
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Drop shadow
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - radius + 1.5f, cy - radius + 3.0f, radius * 2.0f, radius * 2.0f);

    // Matte black knurled skirt
    juce::ColourGradient skirtGrad(juce::Colour(0xFF33353A), cx - radius, cy - radius,
                                   juce::Colour(0xFF101114), cx + radius, cy + radius, false);
    g.setGradientFill(skirtGrad);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    g.setColour(juce::Colour(0xFF545861));
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);

    // Brushed silver DJ aluminum cap
    const float capR = radius * 0.62f;
    juce::ColourGradient silverGrad(juce::Colour(0xFFF3F5F8), cx - capR, cy - capR,
                                    juce::Colour(0xFF9EA4AE), cx + capR, cy + capR, false);
    g.setGradientFill(silverGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colour(0xFFD5D9E0));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.8f);

    // Crisp white/dark indicator line
    const float pLen = radius * 0.90f;
    g.setColour(juce::Colours::white);
    g.drawLine(cx + std::sin(angle) * (capR * 0.2f), cy - std::cos(angle) * (capR * 0.2f),
               cx + std::sin(angle) * pLen, cy - std::cos(angle) * pLen, 2.4f);
}

void BeatFXLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                         bool isHover, bool)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState();
    const auto id = button.getComponentID();

    if (id == "fxOn")
    {
        if (on)
        {
            const float alpha = 0.45f + 0.55f * blinkBrightness;
            g.setColour(juce::Colour(0xFF00E5FF).withAlpha(0.32f * alpha));
            g.fillEllipse(bounds.expanded(3.0f));

            juce::ColourGradient glow(juce::Colour(0xFFB2F5FF).withAlpha(alpha), bounds.getCentreX(), bounds.getCentreY(),
                                      juce::Colour(0xFF00A8CC).withAlpha(alpha), bounds.getX(), bounds.getY(), true);
            g.setGradientFill(glow);
            g.fillEllipse(bounds.reduced(3.0f));

            g.setColour(juce::Colour(0xFF80F3FF).withAlpha(alpha));
            g.drawEllipse(bounds.reduced(3.0f), 2.2f);
        }
        else if (isHover)
        {
            g.setColour(juce::Colour(0xFF00E5FF).withAlpha(0.16f));
            g.fillEllipse(bounds.reduced(4.0f));
        }
        return;
    }

    if (id == "latch")
    {
        const float knobX = on ? bounds.getRight() - 20.0f : bounds.getX() + 4.0f;
        if (on)
        {
            g.setColour(juce::Colour(0xFF00D8FF).withAlpha(0.85f));
            g.fillEllipse(knobX, bounds.getCentreY() - 7.0f, 14.0f, 14.0f);
        }
        else
        {
            g.setColour(juce::Colour(0xFF555961));
            g.fillEllipse(knobX, bounds.getCentreY() - 7.0f, 14.0f, 14.0f);
        }
        return;
    }

    if (id == "bypass")
    {
        if (on)
        {
            g.setColour(juce::Colour(0xFFB91C1C).withAlpha(0.85f));
            g.fillRoundedRectangle(bounds, 4.0f);
            g.setColour(juce::Colours::white);
            g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
            g.drawText("BYPASSED", bounds, juce::Justification::centred);
        }
        else if (isHover)
        {
            g.setColour(juce::Colours::white.withAlpha(0.12f));
            g.fillRoundedRectangle(bounds, 4.0f);
        }
    }
}

BeatFXAudioProcessorEditor::BeatFXAudioProcessorEditor(BeatFXAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    bgPlate = juce::ImageCache::getFromMemory(BinaryData::bg_plate_png, BinaryData::bg_plate_pngSize);

    auto setupKnob = [this](juce::Slider& s)
    {
        s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setLookAndFeel(&beatLnf);
        addAndMakeVisible(s);
    };

    for (auto* s : { &sweepSlider, &timeBeatSlider, &paramSlider, &fxFreqSlider, &fxAmountSlider, &outputSlider })
        setupKnob(*s);

    // 13 Beat FX transparent overlay buttons
    for (size_t i = 0; i < fxButtons.size(); ++i)
    {
        auto& btn = fxButtons[i];
        btn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        btn.setColour(juce::TextButton::textColourOffId, juce::Colours::transparentBlack);
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter("beatFxType"))
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(btn);
    }

    // 4 Sweep FX transparent overlay buttons
    for (size_t i = 0; i < sweepButtons.size(); ++i)
    {
        auto& btn = sweepButtons[i];
        btn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        btn.setColour(juce::TextButton::textColourOffId, juce::Colours::transparentBlack);
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter("sweepType"))
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(btn);
    }

    fxOnBtn.setComponentID("fxOn");
    fxOnBtn.setLookAndFeel(&beatLnf);
    fxOnBtn.isLatchMode = [this] { return audioProcessor.apvts.getRawParameterValue("latchMode")->load() > 0.5f; };
    fxOnBtn.setMomentaryState = [this](bool state)
    {
        if (auto* param = audioProcessor.apvts.getParameter("fxOn"))
            param->setValueNotifyingHost(state ? 1.0f : 0.0f);
    };
    addAndMakeVisible(fxOnBtn);

    latchBtn.setComponentID("latch");
    latchBtn.setLookAndFeel(&beatLnf);
    addAndMakeVisible(latchBtn);

    bypassBtn.setComponentID("bypass");
    bypassBtn.setLookAndFeel(&beatLnf);
    addAndMakeVisible(bypassBtn);

    auto setupGhostBtn = [this](juce::TextButton& b)
    {
        b.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        b.setColour(juce::TextButton::textColourOffId, juce::Colours::transparentBlack);
        addAndMakeVisible(b);
    };

    setupGhostBtn(beatDownBtn);
    setupGhostBtn(beatUpBtn);
    setupGhostBtn(tapBtn);
    setupGhostBtn(initBtn);
    setupGhostBtn(saveBtn);

    beatDownBtn.onClick = [this]
    {
        const int cur = static_cast<int>(audioProcessor.apvts.getRawParameterValue("timeBeat")->load());
        if (auto* param = audioProcessor.apvts.getParameter("timeBeat"))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(juce::jmax(0, cur - 1))));
    };
    beatUpBtn.onClick = [this]
    {
        const int cur = static_cast<int>(audioProcessor.apvts.getRawParameterValue("timeBeat")->load());
        if (auto* param = audioProcessor.apvts.getParameter("timeBeat"))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(juce::jmin(6, cur + 1))));
    };
    tapBtn.onClick = [this] { audioProcessor.registerTapTempo(); };

    initBtn.onClick = [this]
    {
        applyFactoryPreset(1);
        presetBox.setSelectedId(1, juce::dontSendNotification);
    };
    saveBtn.onClick = [this] { promptAndSavePreset(); };

    presetBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF1E2024));
    presetBox.setColour(juce::ComboBox::textColourId, juce::Colours::white);
    presetBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF454A54));
    addAndMakeVisible(presetBox);
    refreshPresetList();
    presetBox.setSelectedId(1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id >= 1 && id <= kNumFactoryPresets)
        {
            applyFactoryPreset(id);
        }
        else if (id > kNumFactoryPresets)
        {
            const int idx = id - kNumFactoryPresets - 1;
            if (idx >= 0 && idx < userPresetNames.size())
                audioProcessor.loadPresetFromDisk(userPresetNames[idx]);
        }
    };

    sweepAtt    = std::make_unique<SliderAtt>(audioProcessor.apvts, "sweepKnob", sweepSlider);
    timeBeatAtt = std::make_unique<SliderAtt>(audioProcessor.apvts, "timeBeat", timeBeatSlider);
    paramAtt    = std::make_unique<SliderAtt>(audioProcessor.apvts, "fxParam", paramSlider);
    fxFreqAtt   = std::make_unique<SliderAtt>(audioProcessor.apvts, "fxFreq", fxFreqSlider);
    fxAmountAtt = std::make_unique<SliderAtt>(audioProcessor.apvts, "fxAmount", fxAmountSlider);
    outputAtt   = std::make_unique<SliderAtt>(audioProcessor.apvts, "outputDb", outputSlider);

    fxOnAtt   = std::make_unique<ButtonAtt>(audioProcessor.apvts, "fxOn", fxOnBtn);
    latchAtt  = std::make_unique<ButtonAtt>(audioProcessor.apvts, "latchMode", latchBtn);
    bypassAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "bypass", bypassBtn);

    setSize(1024, 576);
    startTimerHz(60);
}

BeatFXAudioProcessorEditor::~BeatFXAudioProcessorEditor()
{
    for (auto* s : { &sweepSlider, &timeBeatSlider, &paramSlider, &fxFreqSlider, &fxAmountSlider, &outputSlider })
        s->setLookAndFeel(nullptr);
    fxOnBtn.setLookAndFeel(nullptr);
    latchBtn.setLookAndFeel(nullptr);
    bypassBtn.setLookAndFeel(nullptr);
}

void BeatFXAudioProcessorEditor::refreshPresetList(const juce::String& selectName)
{
    presetBox.clear(juce::dontSendNotification);
    presetBox.addItem("Default - Echo 1/4", 1);
    presetBox.addItem("Build-Up Roll 1/8", 2);
    presetBox.addItem("Dub Hall Echo 1/2", 3);
    presetBox.addItem("Club Ping Pong 1/4", 4);
    presetBox.addItem("Trance Auto Gate 1/16", 5);
    presetBox.addItem("8-Bit Beat Break", 6);

    userPresetNames = audioProcessor.getSavedUserPresetNames();
    int selectedId = 0;
    for (int i = 0; i < userPresetNames.size(); ++i)
    {
        const int id = kNumFactoryPresets + 1 + i;
        presetBox.addItem("User: " + userPresetNames[i], id);
        if (selectName.isNotEmpty() && userPresetNames[i] == selectName)
            selectedId = id;
    }
    if (selectedId > 0)
        presetBox.setSelectedId(selectedId, juce::dontSendNotification);
}

void BeatFXAudioProcessorEditor::promptAndSavePreset()
{
    auto* dialog = new juce::AlertWindow("Save Beat FX Preset",
                                         "Enter preset name (saved in Documents\\M32 Producciones\\Beat FX\\Presets):",
                                         juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("presetName", "My Beat FX", "Preset Name:");
    dialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    dialog->enterModalState(true, juce::ModalCallbackFunction::create([this, dialog](int result)
    {
        if (result == 1)
        {
            const auto name = dialog->getTextEditorContents("presetName").trim();
            if (name.isNotEmpty() && audioProcessor.savePresetToDisk(name))
                refreshPresetList(name);
        }
        delete dialog;
    }), false);
}

void BeatFXAudioProcessorEditor::applyFactoryPreset(int presetId)
{
    auto setParam = [this](const char* id, float val)
    {
        if (auto* p = audioProcessor.apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    };

    audioProcessor.resetTapTempo();
    setParam("sweepKnob", 0.0f);
    setParam("outputDb", 0.0f);

    if (presetId == 1) // Default - Echo 1/4
    {
        setParam("beatFxType", 0.0f); setParam("timeBeat", 2.0f);
        setParam("fxParam", 50.0f); setParam("fxFreq", 50.0f); setParam("fxAmount", 65.0f);
        setParam("fxOn", 0.0f);
    }
    else if (presetId == 2) // Build-Up Roll 1/8
    {
        setParam("beatFxType", 10.0f); setParam("timeBeat", 1.0f);
        setParam("fxParam", 60.0f); setParam("fxFreq", 55.0f); setParam("fxAmount", 100.0f);
        setParam("fxOn", 1.0f);
    }
    else if (presetId == 3) // Dub Hall Echo 1/2
    {
        setParam("beatFxType", 2.0f); setParam("timeBeat", 3.0f);
        setParam("fxParam", 72.0f); setParam("fxFreq", 42.0f); setParam("fxAmount", 75.0f);
        setParam("fxOn", 1.0f);
    }
    else if (presetId == 4) // Club Ping Pong 1/4
    {
        setParam("beatFxType", 3.0f); setParam("timeBeat", 2.0f);
        setParam("fxParam", 65.0f); setParam("fxFreq", 52.0f); setParam("fxAmount", 70.0f);
        setParam("fxOn", 1.0f);
    }
    else if (presetId == 5) // Trance Auto Gate 1/16
    {
        setParam("beatFxType", 4.0f); setParam("timeBeat", 0.0f);
        setParam("fxParam", 45.0f); setParam("fxFreq", 50.0f); setParam("fxAmount", 85.0f);
        setParam("fxOn", 1.0f);
    }
    else if (presetId == 6) // 8-Bit Beat Break
    {
        setParam("beatFxType", 12.0f); setParam("timeBeat", 2.0f);
        setParam("fxParam", 70.0f); setParam("fxFreq", 50.0f); setParam("fxAmount", 90.0f);
        setParam("fxOn", 1.0f);
    }
}

void BeatFXAudioProcessorEditor::timerCallback()
{
    smoothedL += (audioProcessor.getLeftLevel() - smoothedL) * 0.35f;
    smoothedR += (audioProcessor.getRightLevel() - smoothedR) * 0.35f;

    // Pulse FX ON/OFF button in sync with project BPM beat phase
    const float phase = audioProcessor.getBeatPhase();
    beatLnf.blinkBrightness = (phase < 0.35f) ? 1.0f : 0.25f;

    repaint();
}

void BeatFXAudioProcessorEditor::drawOledScreen(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    static const char* kFxNames[13] = {
        "ECHO", "DELAY", "HALL ECHO", "PING PONG", "AUTO GATE", "FLANGER", "FILTER",
        "PHASER", "BIT CRUSH", "REVERB", "ROLL", "REV ROLL", "BEAT BREAK"
    };
    static const char* kBeatNames[7] = {
        "1/16 BEAT", "1/8 BEAT", "1/4 BEAT", "1/2 BEAT", "1 BEAT", "2 BEATS", "4 BEATS"
    };

    const int fxIdx = juce::jlimit(0, 12, static_cast<int>(audioProcessor.apvts.getRawParameterValue("beatFxType")->load()));
    const int beatIdx = juce::jlimit(0, 6, static_cast<int>(audioProcessor.apvts.getRawParameterValue("timeBeat")->load()));
    const float bpm = audioProcessor.getCurrentBpm();
    const bool fxOn = audioProcessor.apvts.getRawParameterValue("fxOn")->load() > 0.5f;

    // Effect Name
    g.setColour(fxOn ? juce::Colour(0xFF42EAFF) : juce::Colour(0xFFD8E6EE));
    g.setFont(juce::Font(juce::FontOptions(19.0f).withStyle("Bold")));
    g.drawText(kFxNames[fxIdx], bounds.getX() + 10.0f, bounds.getY() + 8.0f, 130.0f, 24.0f, juce::Justification::centredLeft);

    // Beat Division
    g.setColour(juce::Colour(0xFFB8C7D4));
    g.setFont(juce::Font(juce::FontOptions(13.5f)));
    g.drawText(kBeatNames[beatIdx], bounds.getX() + 10.0f, bounds.getY() + 34.0f, 100.0f, 18.0f, juce::Justification::centredLeft);

    // Host BPM
    g.setColour(juce::Colour(0xFFEAF3F8));
    g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
    g.drawText(juce::String(bpm, 1) + " BPM", bounds.getRight() - 96.0f, bounds.getY() + 34.0f, 88.0f, 18.0f, juce::Justification::centredRight);

    // SYNC Badge
    const juce::Rectangle<float> syncBadge(bounds.getRight() - 48.0f, bounds.getY() + 10.0f, 40.0f, 15.0f);
    g.setColour(juce::Colour(0xFF00D8FF).withAlpha(0.22f));
    g.fillRoundedRectangle(syncBadge, 3.0f);
    g.setColour(juce::Colour(0xFF00E5FF));
    g.drawRoundedRectangle(syncBadge, 3.0f, 1.0f);
    g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
    g.drawText("SYNC", syncBadge, juce::Justification::centred);

    // Live Cyan Audio Waveform Scope
    const auto scope = audioProcessor.getWaveformScope();
    const juce::Rectangle<float> waveBox(bounds.getX() + 8.0f, bounds.getY() + 60.0f, bounds.getWidth() - 16.0f, 56.0f);
    const float midY = waveBox.getCentreY();
    const float barW = waveBox.getWidth() / 64.0f;

    g.setColour(juce::Colour(0xFF00E5FF).withAlpha(0.18f));
    g.drawHorizontalLine(static_cast<int>(midY), waveBox.getX(), waveBox.getRight());

    for (int i = 0; i < 64; ++i)
    {
        const float amp = juce::jlimit(0.04f, 1.0f, scope[static_cast<size_t>(i)] * 1.4f);
        const float h = amp * (waveBox.getHeight() * 0.85f);
        g.setColour(fxOn ? juce::Colour(0xFF42EAFF) : juce::Colour(0xFF3E9AB8));
        g.fillRect(waveBox.getX() + static_cast<float>(i) * barW + 0.5f, midY - h * 0.5f, juce::jmax(1.5f, barW - 1.0f), h);
    }
}

void BeatFXAudioProcessorEditor::drawVerticalMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float level) const
{
    constexpr int segs = 12;
    const float sh = bounds.getHeight() / static_cast<float>(segs);
    const int lit = static_cast<int>(std::round(juce::jlimit(0.0f, 1.0f, level * 1.35f) * segs));

    for (int i = 0; i < segs; ++i)
    {
        const int fromBottom = i;
        const float y = bounds.getBottom() - static_cast<float>(i + 1) * sh + 1.5f;
        const juce::Rectangle<float> r(bounds.getX() + 1.5f, y, bounds.getWidth() - 3.0f, sh - 3.0f);
        if (fromBottom < lit)
        {
            if (fromBottom >= 10) g.setColour(juce::Colour(0xFFEF4444));
            else if (fromBottom >= 7) g.setColour(juce::Colour(0xFFF59E0B));
            else g.setColour(juce::Colour(0xFF22C55E));
        }
        else
        {
            g.setColour(juce::Colour(0xFF1F2420));
        }
        g.fillRoundedRectangle(r, 2.0f);
    }
}

void BeatFXAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFFE6E8EC));
    if (bgPlate.isValid())
        g.drawImage(bgPlate, getLocalBounds().toFloat());

    // Highlight active Beat FX button
    const int fxIdx = juce::jlimit(0, 12, static_cast<int>(audioProcessor.apvts.getRawParameterValue("beatFxType")->load()));
    const auto activeFxBounds = fxButtons[static_cast<size_t>(fxIdx)].getBounds().toFloat();
    g.setColour(juce::Colour(0xFF00E5FF).withAlpha(0.28f));
    g.fillRoundedRectangle(activeFxBounds.reduced(2.0f), 6.0f);
    g.setColour(juce::Colour(0xFF00E5FF));
    g.drawRoundedRectangle(activeFxBounds.reduced(2.0f), 6.0f, 2.0f);

    // Highlight active Sweep FX LED bar
    const int sweepIdx = juce::jlimit(0, 3, static_cast<int>(audioProcessor.apvts.getRawParameterValue("sweepType")->load()));
    static constexpr float sweepLedXs[4] = { 99.0f, 173.0f, 248.0f, 323.0f };
    g.setColour(juce::Colour(0xFF00E5FF));
    g.fillRoundedRectangle(sweepLedXs[sweepIdx], 329.0f, 14.0f, 4.0f, 1.5f);

    drawOledScreen(g, { 115.0f, 140.0f, 206.0f, 128.0f });
    drawVerticalMeter(g, { 899.0f, 336.0f, 12.0f, 158.0f }, smoothedL);
    drawVerticalMeter(g, { 940.0f, 336.0f, 12.0f, 158.0f }, smoothedR);

    // Live dynamic value readouts under knobs
    auto drawVal = [&g](float cx, float y, const juce::String& txt)
    {
        const juce::Rectangle<float> r(cx - 28.0f, y, 56.0f, 12.0f);
        g.setColour(juce::Colour(0xFF1F2329).withAlpha(0.85f));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(juce::Colour(0xFFEAF4FF));
        g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
        g.drawText(txt, r, juce::Justification::centred);
    };

    static const char* kBeatShort[7] = { "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BAR", "4 BAR" };
    const int bIdx = juce::jlimit(0, 6, static_cast<int>(audioProcessor.apvts.getRawParameterValue("timeBeat")->load()));
    const float pVal = audioProcessor.apvts.getRawParameterValue("fxParam")->load();
    const float fVal = audioProcessor.apvts.getRawParameterValue("fxFreq")->load();
    const float aVal = audioProcessor.apvts.getRawParameterValue("fxAmount")->load();
    const float oVal = audioProcessor.apvts.getRawParameterValue("outputDb")->load();
    const float sVal = audioProcessor.apvts.getRawParameterValue("sweepKnob")->load();

    drawVal(456.0f, 421.0f, kBeatShort[bIdx]);
    drawVal(571.0f, 421.0f, juce::String(static_cast<int>(std::round(pVal))) + "%");
    drawVal(686.0f, 421.0f, juce::String(static_cast<int>(std::round(fVal))) + "%");
    drawVal(801.0f, 421.0f, juce::String(static_cast<int>(std::round(aVal))) + "%");
    drawVal(802.0f, 535.0f, juce::String(oVal, 1) + " dB");
    drawVal(211.0f, 532.0f, (sVal > 0.03f ? "+" : "") + juce::String(static_cast<int>(std::round(sVal * 100.0f))) + "%");
}

void BeatFXAudioProcessorEditor::resized()
{
    presetBox.setBounds(416, 43, 258, 32);
    initBtn.setBounds(746, 43, 52, 32);
    saveBtn.setBounds(814, 43, 52, 32);
    bypassBtn.setBounds(882, 43, 76, 32);

    beatDownBtn.setBounds(74, 232, 32, 20);
    beatUpBtn.setBounds(331, 232, 32, 20);

    // 13 Beat FX buttons
    static constexpr int row1Xs[7] = { 416, 496, 576, 656, 735, 815, 895 };
    for (int i = 0; i < 7; ++i)
        fxButtons[static_cast<size_t>(i)].setBounds(row1Xs[i], 143, 66, 48);

    static constexpr int row2Xs[6] = { 416, 496, 576, 656, 735, 815 };
    for (int i = 0; i < 6; ++i)
        fxButtons[static_cast<size_t>(7 + i)].setBounds(row2Xs[i], 208, 66, 48);

    // 4 Sweep FX buttons
    static constexpr int sweepXs[4] = { 76, 150, 225, 300 };
    for (int i = 0; i < 4; ++i)
        sweepButtons[static_cast<size_t>(i)].setBounds(sweepXs[i], 342, 60, 34);

    // 6 Rotary Knobs (exact measured centers)
    sweepSlider.setBounds(211 - 36, 455 - 36, 72, 72);
    timeBeatSlider.setBounds(456 - 26, 366 - 26, 52, 52);
    paramSlider.setBounds(571 - 26, 366 - 26, 52, 52);
    fxFreqSlider.setBounds(686 - 26, 366 - 26, 52, 52);
    fxAmountSlider.setBounds(801 - 26, 366 - 26, 52, 52);
    outputSlider.setBounds(802 - 26, 480 - 26, 52, 52);

    // Large FX ON/OFF, LATCH, TAP
    fxOnBtn.setBounds(456 - 30, 476 - 30, 60, 60);
    latchBtn.setBounds(534, 463, 74, 26);
    tapBtn.setBounds(686 - 24, 476 - 24, 48, 48);
}
