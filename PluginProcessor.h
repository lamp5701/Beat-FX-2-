#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

class BeatFXAudioProcessor : public juce::AudioProcessor
{
public:
    BeatFXAudioProcessor();
    ~BeatFXAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Persistent preset management on disk
    static juce::File getPresetDirectory();
    bool savePresetToDisk(const juce::String& presetName) const;
    bool loadPresetFromDisk(const juce::String& presetName);
    juce::StringArray getSavedUserPresetNames() const;

    // Tap Tempo
    void registerTapTempo();
    void resetTapTempo() noexcept { tapBpmOverride.store(0.0f, std::memory_order_relaxed); }

    // Telemetry for OLED & meters
    float getCurrentBpm() const noexcept { return activeBpm.load(std::memory_order_relaxed); }
    float getBeatPhase() const noexcept { return beatPhase.load(std::memory_order_relaxed); }
    float getLeftLevel() const noexcept { return leftLevel.load(std::memory_order_relaxed); }
    float getRightLevel() const noexcept { return rightLevel.load(std::memory_order_relaxed); }
    std::array<float, 64> getWaveformScope() const noexcept;

private:
    double currentSampleRate = 44100.0;

    // 4-second stereo delay/roll buffer
    std::array<std::vector<float>, 2> delayBuffer;
    int delayBufferSize = 192000;
    int delayWriteIdx = 0;

    // Sweep Echo separate delay buffer (up to 1s)
    std::array<std::vector<float>, 2> sweepDelayBuffer;
    int sweepDelaySize = 48000;
    int sweepWriteIdx = 0;

    // Roll / Rev Roll capture state
    bool wasFxActive = false;
    int rollSliceSamples = 22050;
    int rollReadPos = 0;
    std::array<std::vector<float>, 2> rollCapture;

    // LFO & Beat phases
    double lfoPhase = 0.0;
    double internalBeatPhase = 0.0;

    // Filters & Reverb
    std::array<juce::dsp::IIR::Filter<float>, 2> fxFreqFilters;
    std::array<juce::dsp::IIR::Filter<float>, 2> echoDampFilters;
    juce::dsp::StateVariableTPTFilter<float> sweepFilter;
    juce::dsp::StateVariableTPTFilter<float> autoFilterFx;
    juce::dsp::Reverb beatReverb;
    juce::dsp::Reverb sweepWashReverb;

    // Phaser 4-stage allpass state
    std::array<std::array<float, 4>, 2> phaserAllpass {};
    std::array<float, 2> phaserFeedback {};

    // Bit Crush sample-and-hold
    std::array<float, 2> crushHeld {};
    double crushPhase = 0.0;

    // Noise RNG
    uint32_t rngState = 0x13579BDFu;
    float nextNoise() noexcept;

    // Tap tempo state
    double lastTapTimeMs = 0.0;
    std::atomic<float> tapBpmOverride { 0.0f };

    // Telemetry
    std::atomic<float> activeBpm { 128.0f };
    std::atomic<float> beatPhase { 0.0f };
    std::atomic<float> leftLevel { 0.0f };
    std::atomic<float> rightLevel { 0.0f };
    std::array<std::atomic<float>, 64> scopeBins {};
    int scopeWriteIdx = 0;
    int scopeDecimator = 0;

    float readDelayLinear(const std::vector<float>& buf, int bufSize, int wIdx, double delaySmp) const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BeatFXAudioProcessor)
};
