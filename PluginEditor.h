#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

class BeatFXLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    float blinkBrightness = 1.0f;
};

class FxOnButton : public juce::ToggleButton
{
public:
    std::function<bool()> isLatchMode;
    std::function<void(bool)> setMomentaryState;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (isLatchMode && !isLatchMode())
        {
            if (setMomentaryState) setMomentaryState(true);
            return;
        }
        juce::ToggleButton::mouseDown(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (isLatchMode && !isLatchMode())
        {
            if (setMomentaryState) setMomentaryState(false);
            return;
        }
        juce::ToggleButton::mouseUp(e);
    }
};

class BeatFXAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    explicit BeatFXAudioProcessorEditor(BeatFXAudioProcessor&);
    ~BeatFXAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresetList(const juce::String& selectName = {});
    void applyFactoryPreset(int presetId);
    void promptAndSavePreset();
    void drawOledScreen(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    void drawVerticalMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float level) const;

    BeatFXAudioProcessor& audioProcessor;
    BeatFXLookAndFeel beatLnf;
    juce::Image bgPlate;

    float smoothedL = 0.0f;
    float smoothedR = 0.0f;

    // 13 Beat FX buttons & 4 Sweep FX buttons
    std::array<juce::TextButton, 13> fxButtons;
    std::array<juce::TextButton, 4> sweepButtons;

    // 6 Rotary Knobs
    juce::Slider sweepSlider, timeBeatSlider, paramSlider, fxFreqSlider, fxAmountSlider, outputSlider;

    // Buttons & Dropdowns
    FxOnButton fxOnBtn;
    juce::ToggleButton latchBtn, bypassBtn;
    juce::TextButton beatDownBtn, beatUpBtn, tapBtn, initBtn, saveBtn;
    juce::ComboBox presetBox;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAtt> sweepAtt, timeBeatAtt, paramAtt, fxFreqAtt, fxAmountAtt, outputAtt;
    std::unique_ptr<ButtonAtt> fxOnAtt, latchAtt, bypassAtt;

    static constexpr int kNumFactoryPresets = 6;
    juce::StringArray userPresetNames;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BeatFXAudioProcessorEditor)
};
