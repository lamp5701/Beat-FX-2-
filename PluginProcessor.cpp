#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

BeatFXAudioProcessor::BeatFXAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout BeatFXAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 13 Beat FX types
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("beatFxType", 1), "Beat FX Type",
        juce::StringArray {
            "ECHO", "DELAY", "HALL ECHO", "PING PONG", "AUTO GATE", "FLANGER", "FILTER",
            "PHASER", "BIT CRUSH", "REVERB", "ROLL", "REV ROLL", "BEAT BREAK"
        }, 0));

    // Beat division index: 0=1/16, 1=1/8, 2=1/4, 3=1/2, 4=1, 5=2, 6=4
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("timeBeat", 1), "Time / Beat",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1", "2", "4" }, 2));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fxParam", 1), "FX Parameter",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 50.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fxFreq", 1), "FX Frequency",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 50.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fxAmount", 1), "FX Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 65.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("fxOn", 1), "FX On", false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("latchMode", 1), "Latch Mode", true));

    // 4 Sweep FX
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("sweepType", 1), "Sweep Type",
        juce::StringArray { "FILTER", "NOISE", "ECHO", "WASH" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("sweepKnob", 1), "Sweep",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("outputDb", 1), "Output",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("bypass", 1), "Bypass", false));

    return { params.begin(), params.end() };
}

void BeatFXAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    delayBufferSize = static_cast<int>(currentSampleRate * 4.5) + 64;
    sweepDelaySize = static_cast<int>(currentSampleRate * 1.2) + 64;

    for (size_t ch = 0; ch < 2; ++ch)
    {
        delayBuffer[ch].assign(static_cast<size_t>(delayBufferSize), 0.0f);
        sweepDelayBuffer[ch].assign(static_cast<size_t>(sweepDelaySize), 0.0f);
        rollCapture[ch].assign(static_cast<size_t>(delayBufferSize), 0.0f);
        phaserAllpass[ch].fill(0.0f);
        phaserFeedback[ch] = 0.0f;
        crushHeld[ch] = 0.0f;
    }

    delayWriteIdx = 0;
    sweepWriteIdx = 0;
    rollReadPos = 0;
    wasFxActive = false;
    lfoPhase = 0.0;
    crushPhase = 0.0;

    juce::dsp::ProcessSpec monoSpec { currentSampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 };
    for (size_t ch = 0; ch < 2; ++ch)
    {
        fxFreqFilters[ch].prepare(monoSpec);
        echoDampFilters[ch].prepare(monoSpec);
        echoDampFilters[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass(currentSampleRate, 6500.0f);
    }

    juce::dsp::ProcessSpec stereoSpec { currentSampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
    sweepFilter.prepare(stereoSpec);
    autoFilterFx.prepare(stereoSpec);
    beatReverb.prepare(stereoSpec);
    sweepWashReverb.prepare(stereoSpec);
}

void BeatFXAudioProcessor::releaseResources()
{
    for (size_t ch = 0; ch < 2; ++ch)
    {
        std::fill(delayBuffer[ch].begin(), delayBuffer[ch].end(), 0.0f);
        std::fill(sweepDelayBuffer[ch].begin(), sweepDelayBuffer[ch].end(), 0.0f);
    }
    beatReverb.reset();
    sweepWashReverb.reset();
}

bool BeatFXAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == mainOut;
}

float BeatFXAudioProcessor::nextNoise() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (static_cast<float>(rngState & 0xFFFFu) / 32768.0f) - 1.0f;
}

float BeatFXAudioProcessor::readDelayLinear(const std::vector<float>& buf, int bufSize, int wIdx, double delaySmp) const noexcept
{
    const double clamped = juce::jlimit(1.0, static_cast<double>(bufSize - 4), delaySmp);
    double rPos = static_cast<double>(wIdx) - clamped;
    while (rPos < 0.0)
        rPos += static_cast<double>(bufSize);

    const int i0 = static_cast<int>(rPos) % bufSize;
    const int i1 = (i0 + 1) % bufSize;
    const float frac = static_cast<float>(rPos - std::floor(rPos));
    return buf[static_cast<size_t>(i0)] * (1.0f - frac) + buf[static_cast<size_t>(i1)] * frac;
}

void BeatFXAudioProcessor::registerTapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double dt = now - lastTapTimeMs;
    lastTapTimeMs = now;
    if (dt > 200.0 && dt < 2000.0)
    {
        const float newBpm = juce::jlimit(40.0f, 220.0f, static_cast<float>(60000.0 / dt));
        tapBpmOverride.store(newBpm, std::memory_order_relaxed);
    }
}

std::array<float, 64> BeatFXAudioProcessor::getWaveformScope() const noexcept
{
    std::array<float, 64> out {};
    for (size_t i = 0; i < 64; ++i)
        out[i] = scopeBins[i].load(std::memory_order_relaxed);
    return out;
}

void BeatFXAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalIn = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear(ch, 0, buffer.getNumSamples());

    const int numChannels = juce::jmin(2, totalOut);
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    // 1. Project BPM sync (prefer FL Studio host BPM unless Tap override is active)
    double bpm = 128.0;
    double hostPpq = -1.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 20.0 && *hostBpm < 300.0)
                    bpm = *hostBpm;
            if (auto ppq = pos->getPpqPosition())
                hostPpq = *ppq;
        }
    }

    const float tapBpm = tapBpmOverride.load(std::memory_order_relaxed);
    if (tapBpm > 20.0f)
        bpm = static_cast<double>(tapBpm);

    activeBpm.store(static_cast<float>(bpm), std::memory_order_relaxed);

    const bool isBypassed = apvts.getRawParameterValue("bypass")->load() > 0.5f;
    if (isBypassed)
    {
        const float pL = buffer.getMagnitude(0, 0, numSamples);
        const float pR = numChannels > 1 ? buffer.getMagnitude(1, 0, numSamples) : pL;
        leftLevel.store(juce::jlimit(0.0f, 1.0f, pL), std::memory_order_relaxed);
        rightLevel.store(juce::jlimit(0.0f, 1.0f, pR), std::memory_order_relaxed);
        return;
    }

    const int fxType = static_cast<int>(apvts.getRawParameterValue("beatFxType")->load());
    const int beatIdx = static_cast<int>(apvts.getRawParameterValue("timeBeat")->load());
    const float fxParam = apvts.getRawParameterValue("fxParam")->load() / 100.0f;
    const float fxFreqNorm = apvts.getRawParameterValue("fxFreq")->load() / 100.0f;
    const float fxAmount = apvts.getRawParameterValue("fxAmount")->load() / 100.0f;
    const bool fxOn = apvts.getRawParameterValue("fxOn")->load() > 0.5f;

    const int sweepType = static_cast<int>(apvts.getRawParameterValue("sweepType")->load());
    const float sweepVal = apvts.getRawParameterValue("sweepKnob")->load();
    const float outGain = juce::Decibels::decibelsToGain(apvts.getRawParameterValue("outputDb")->load());

    static constexpr double beatMults[7] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    const double selectedBeats = beatMults[juce::jlimit(0, 6, beatIdx)];
    const double syncedSec = (60.0 / bpm) * selectedBeats;
    const double syncedSamples = juce::jlimit(64.0, static_cast<double>(delayBufferSize - 64), syncedSec * currentSampleRate);

    // Capture slice when Roll or Rev Roll engages
    if (fxOn && !wasFxActive && (fxType == 10 || fxType == 11))
    {
        rollSliceSamples = juce::jlimit(256, delayBufferSize - 64, static_cast<int>(syncedSamples));
        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int i = 0; i < rollSliceSamples; ++i)
            {
                const int srcIdx = (delayWriteIdx - rollSliceSamples + i + delayBufferSize) % delayBufferSize;
                rollCapture[static_cast<size_t>(ch)][static_cast<size_t>(i)] = delayBuffer[static_cast<size_t>(ch)][static_cast<size_t>(srcIdx)];
            }
        }
        rollReadPos = 0;
    }
    wasFxActive = fxOn;

    // FX Freq filter (50% = neutral, <50% = LP, >50% = HP)
    const bool useFxFreqFilter = std::abs(fxFreqNorm - 0.5f) > 0.04f;
    if (useFxFreqFilter)
    {
        if (fxFreqNorm < 0.5f)
        {
            const float cut = 220.0f * std::pow(80.0f, fxFreqNorm * 2.0f);
            auto c = juce::dsp::IIR::Coefficients<float>::makeLowPass(currentSampleRate, juce::jlimit(120.0f, 18000.0f, cut));
            for (int ch = 0; ch < numChannels; ++ch) fxFreqFilters[static_cast<size_t>(ch)].coefficients = c;
        }
        else
        {
            const float cut = 60.0f * std::pow(110.0f, (fxFreqNorm - 0.5f) * 2.0f);
            auto c = juce::dsp::IIR::Coefficients<float>::makeHighPass(currentSampleRate, juce::jlimit(40.0f, 8000.0f, cut));
            for (int ch = 0; ch < numChannels; ++ch) fxFreqFilters[static_cast<size_t>(ch)].coefficients = c;
        }
    }

    const double beatInc = (bpm / 60.0) / currentSampleRate;
    const double lfoInc = 1.0 / juce::jmax(0.02, syncedSec * currentSampleRate);

    // Beat FX buffer processing
    const float feedback = juce::jlimit(0.05f, 0.88f, 0.15f + fxParam * 0.72f);

    for (int n = 0; n < numSamples; ++n)
    {
        internalBeatPhase += beatInc;
        if (internalBeatPhase >= 1.0) internalBeatPhase -= 1.0;

        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;

        const double curBeatFrac = (hostPpq >= 0.0)
            ? std::fmod(hostPpq + static_cast<double>(n) * beatInc, 1.0)
            : internalBeatPhase;
        if (n == 0)
            beatPhase.store(static_cast<float>(curBeatFrac < 0.0 ? curBeatFrac + 1.0 : curBeatFrac), std::memory_order_relaxed);

        // Update scope bins for OLED waveform
        if (++scopeDecimator >= 256)
        {
            scopeDecimator = 0;
            scopeBins[static_cast<size_t>(scopeWriteIdx)].store(std::abs(buffer.getSample(0, n)), std::memory_order_relaxed);
            scopeWriteIdx = (scopeWriteIdx + 1) % 64;
        }

        // Sample-and-hold for Bit Crush (fxType == 8)
        bool crushStep = false;
        if (fxOn && fxType == 8)
        {
            const double rateNorm = 1.0 - fxParam * 0.92;
            crushPhase += juce::jlimit(0.02, 1.0, rateNorm);
            if (crushPhase >= 1.0)
            {
                crushPhase -= 1.0;
                crushStep = true;
            }
        }

        // Write dry into main delay buffer
        const float dryL = buffer.getSample(0, n);
        const float dryR = numChannels > 1 ? buffer.getSample(1, n) : dryL;

        // Read echo/delay taps
        float wetL = dryL;
        float wetR = dryR;

        if (fxOn)
        {
            if (fxType == 0 || fxType == 1 || fxType == 2) // ECHO, DELAY, HALL ECHO
            {
                const float tapL = readDelayLinear(delayBuffer[0], delayBufferSize, delayWriteIdx, syncedSamples);
                const float tapR = readDelayLinear(delayBuffer[1], delayBufferSize, delayWriteIdx, syncedSamples);
                const float fbL = (fxType == 0 || fxType == 2) ? echoDampFilters[0].processSample(tapL) : tapL;
                const float fbR = (fxType == 0 || fxType == 2) ? echoDampFilters[1].processSample(tapR) : tapR;
                delayBuffer[0][static_cast<size_t>(delayWriteIdx)] = dryL + fbL * feedback;
                delayBuffer[1][static_cast<size_t>(delayWriteIdx)] = dryR + fbR * feedback;
                wetL = tapL;
                wetR = tapR;
            }
            else if (fxType == 3) // PING PONG
            {
                const float tapL = readDelayLinear(delayBuffer[0], delayBufferSize, delayWriteIdx, syncedSamples);
                const float tapR = readDelayLinear(delayBuffer[1], delayBufferSize, delayWriteIdx, syncedSamples);
                delayBuffer[0][static_cast<size_t>(delayWriteIdx)] = dryL + tapR * feedback;
                delayBuffer[1][static_cast<size_t>(delayWriteIdx)] = tapL * feedback;
                wetL = tapL;
                wetR = tapR;
            }
            else
            {
                delayBuffer[0][static_cast<size_t>(delayWriteIdx)] = dryL;
                delayBuffer[1][static_cast<size_t>(delayWriteIdx)] = dryR;

                if (fxType == 4) // AUTO GATE
                {
                    const float duty = 0.25f + fxParam * 0.65f;
                    const float gate = (lfoPhase < duty) ? 1.0f : 0.06f;
                    wetL = dryL * gate;
                    wetR = dryR * gate;
                }
                else if (fxType == 5) // FLANGER
                {
                    const double mod = 0.5 + 0.5 * std::sin(lfoPhase * juce::MathConstants<double>::twoPi);
                    const double dSmp = (0.4 + mod * (2.0 + fxParam * 7.0)) * 0.001 * currentSampleRate;
                    const float fl = readDelayLinear(delayBuffer[0], delayBufferSize, delayWriteIdx, dSmp);
                    const float fr = readDelayLinear(delayBuffer[1], delayBufferSize, delayWriteIdx, dSmp);
                    wetL = 0.6f * dryL + 0.6f * fl;
                    wetR = 0.6f * dryR + 0.6f * fr;
                }
                else if (fxType == 7) // PHASER
                {
                    const float mod = 0.5f + 0.5f * std::sin(static_cast<float>(lfoPhase * juce::MathConstants<double>::twoPi));
                    const float coef = 0.2f + mod * 0.68f;
                    for (int ch = 0; ch < numChannels; ++ch)
                    {
                        float x = (ch == 0 ? dryL : dryR) + phaserFeedback[static_cast<size_t>(ch)] * (0.25f + fxParam * 0.5f);
                        for (int st = 0; st < 4; ++st)
                        {
                            const float y = -coef * x + phaserAllpass[static_cast<size_t>(ch)][static_cast<size_t>(st)];
                            phaserAllpass[static_cast<size_t>(ch)][static_cast<size_t>(st)] = x + coef * y;
                            x = y;
                        }
                        phaserFeedback[static_cast<size_t>(ch)] = x;
                        if (ch == 0) wetL = 0.6f * dryL + 0.6f * x;
                        else wetR = 0.6f * dryR + 0.6f * x;
                    }
                }
                else if (fxType == 8) // BIT CRUSH
                {
                    const float levels = std::pow(2.0f, 12.0f - fxParam * 8.5f);
                    if (crushStep)
                    {
                        crushHeld[0] = std::round(dryL * levels) / levels;
                        crushHeld[1] = std::round(dryR * levels) / levels;
                    }
                    wetL = crushHeld[0];
                    wetR = crushHeld[1];
                }
                else if (fxType == 10) // ROLL
                {
                    wetL = rollCapture[0][static_cast<size_t>(rollReadPos)];
                    wetR = rollCapture[1][static_cast<size_t>(rollReadPos)];
                    rollReadPos = (rollReadPos + 1) % juce::jmax(1, rollSliceSamples);
                }
                else if (fxType == 11) // REV ROLL
                {
                    const int revIdx = juce::jmax(0, rollSliceSamples - 1 - rollReadPos);
                    wetL = rollCapture[0][static_cast<size_t>(revIdx)];
                    wetR = rollCapture[1][static_cast<size_t>(revIdx)];
                    rollReadPos = (rollReadPos + 1) % juce::jmax(1, rollSliceSamples);
                }
                else if (fxType == 12) // BEAT BREAK
                {
                    const int step = static_cast<int>(lfoPhase * 8.0) % 8;
                    const bool activeStep = (step == 0 || step == 2 || step == 3 || step == 5 || (fxParam > 0.5f && step == 7));
                    const float g = activeStep ? 1.0f : 0.0f;
                    wetL = dryL * g;
                    wetR = dryR * g;
                }
            }

            if (useFxFreqFilter && fxType != 6 && fxType != 9)
            {
                wetL = fxFreqFilters[0].processSample(wetL);
                wetR = fxFreqFilters[1].processSample(wetR);
            }

            // Mix Beat FX into buffer (Echo/Delay/Reverb add on top of dry; Gate/Roll/Filter replace)
            const bool additive = (fxType == 0 || fxType == 1 || fxType == 2 || fxType == 3 || fxType == 9);
            if (additive && fxType != 9)
            {
                buffer.setSample(0, n, dryL + wetL * fxAmount);
                if (numChannels > 1) buffer.setSample(1, n, dryR + wetR * fxAmount);
            }
            else if (fxType != 6 && fxType != 9)
            {
                buffer.setSample(0, n, dryL * (1.0f - fxAmount) + wetL * fxAmount);
                if (numChannels > 1) buffer.setSample(1, n, dryR * (1.0f - fxAmount) + wetR * fxAmount);
            }
        }
        else
        {
            delayBuffer[0][static_cast<size_t>(delayWriteIdx)] = dryL;
            delayBuffer[1][static_cast<size_t>(delayWriteIdx)] = dryR;
        }

        delayWriteIdx = (delayWriteIdx + 1) % delayBufferSize;
    }

    // Block-based Beat FX: FILTER (fxType == 6) & REVERB / HALL ECHO (fxType == 2 or 9)
    if (fxOn && fxType == 6)
    {
        const float mod = 0.5f + 0.5f * std::sin(static_cast<float>(lfoPhase * juce::MathConstants<double>::twoPi));
        const float center = 180.0f + fxFreqNorm * 7000.0f;
        const float cut = juce::jlimit(80.0f, 16000.0f, center * (0.35f + mod * 1.65f));
        autoFilterFx.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        autoFilterFx.setCutoffFrequency(cut);
        autoFilterFx.setResonance(0.7f + fxParam * 5.0f);

        juce::AudioBuffer<float> wetBuf;
        wetBuf.makeCopyOf(buffer);
        juce::dsp::AudioBlock<float> blk(wetBuf);
        autoFilterFx.process(juce::dsp::ProcessContextReplacing<float>(blk));
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* dst = buffer.getWritePointer(ch);
            const auto* src = wetBuf.getReadPointer(ch);
            for (int n = 0; n < numSamples; ++n)
                dst[n] = dst[n] * (1.0f - fxAmount) + src[n] * fxAmount;
        }
    }
    else if (fxOn && (fxType == 2 || fxType == 9))
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.35f + fxParam * 0.6f;
        rp.damping = 1.0f - fxFreqNorm * 0.75f;
        rp.width = 0.95f;
        rp.wetLevel = fxAmount * (fxType == 2 ? 0.38f : 0.65f);
        rp.dryLevel = 1.0f;
        beatReverb.setParameters(rp);
        juce::dsp::AudioBlock<float> blk(buffer);
        beatReverb.process(juce::dsp::ProcessContextReplacing<float>(blk));
    }

    // 2. SWEEP FX (center [-0.03, +0.03] = 100% clean)
    if (std::abs(sweepVal) > 0.03f)
    {
        const float absSweep = std::abs(sweepVal);
        if (sweepType == 0) // SWEEP FILTER
        {
            if (sweepVal < 0.0f)
            {
                sweepFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
                const float cut = 18000.0f * std::pow(0.012f, absSweep);
                sweepFilter.setCutoffFrequency(juce::jlimit(120.0f, 18000.0f, cut));
            }
            else
            {
                sweepFilter.setType(juce::dsp::StateVariableTPTFilterType::highpass);
                const float cut = 40.0f * std::pow(180.0f, absSweep);
                sweepFilter.setCutoffFrequency(juce::jlimit(40.0f, 9500.0f, cut));
            }
            sweepFilter.setResonance(0.8f + absSweep * 2.4f);
            juce::dsp::AudioBlock<float> blk(buffer);
            sweepFilter.process(juce::dsp::ProcessContextReplacing<float>(blk));
        }
        else if (sweepType == 1) // SWEEP NOISE
        {
            const float nGain = absSweep * 0.14f;
            for (int n = 0; n < numSamples; ++n)
            {
                const float nz = nextNoise() * nGain;
                for (int ch = 0; ch < numChannels; ++ch)
                    buffer.setSample(ch, n, buffer.getSample(ch, n) + nz);
            }
        }
        else if (sweepType == 2) // SWEEP ECHO
        {
            const double dSmp = juce::jlimit(64.0, static_cast<double>(sweepDelaySize - 64),
                                             (0.08 + absSweep * 0.35) * currentSampleRate);
            const float fb = 0.25f + absSweep * 0.55f;
            for (int n = 0; n < numSamples; ++n)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float x = buffer.getSample(ch, n);
                    const float tap = readDelayLinear(sweepDelayBuffer[static_cast<size_t>(ch)], sweepDelaySize, sweepWriteIdx, dSmp);
                    sweepDelayBuffer[static_cast<size_t>(ch)][static_cast<size_t>(sweepWriteIdx)] = x + tap * fb;
                    buffer.setSample(ch, n, x + tap * absSweep * 0.75f);
                }
                sweepWriteIdx = (sweepWriteIdx + 1) % sweepDelaySize;
            }
        }
        else // SWEEP WASH
        {
            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = 0.55f + absSweep * 0.4f;
            rp.damping = sweepVal < 0.0f ? 0.7f : 0.2f;
            rp.width = 0.95f;
            rp.wetLevel = absSweep * 0.7f;
            rp.dryLevel = 1.0f - absSweep * 0.35f;
            sweepWashReverb.setParameters(rp);
            juce::dsp::AudioBlock<float> blk(buffer);
            sweepWashReverb.process(juce::dsp::ProcessContextReplacing<float>(blk));
        }
    }

    // 3. Output Gain & L/R Metering
    buffer.applyGain(outGain);
    float peakL = 0.0f, peakR = 0.0f;
    for (int n = 0; n < numSamples; ++n)
    {
        auto* lPtr = buffer.getWritePointer(0);
        lPtr[n] = juce::jlimit(-1.0f, 1.0f, lPtr[n]);
        peakL = juce::jmax(peakL, std::abs(lPtr[n]));

        if (numChannels > 1)
        {
            auto* rPtr = buffer.getWritePointer(1);
            rPtr[n] = juce::jlimit(-1.0f, 1.0f, rPtr[n]);
            peakR = juce::jmax(peakR, std::abs(rPtr[n]));
        }
        else
        {
            peakR = peakL;
        }
    }

    leftLevel.store(juce::jlimit(0.0f, 1.0f, peakL), std::memory_order_relaxed);
    rightLevel.store(juce::jlimit(0.0f, 1.0f, peakR), std::memory_order_relaxed);
}

juce::File BeatFXAudioProcessor::getPresetDirectory()
{
    auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    auto dir = docs.getChildFile("M32 Producciones").getChildFile("Beat FX").getChildFile("Presets");
    if (!dir.exists())
        dir.createDirectory();
    return dir;
}

bool BeatFXAudioProcessor::savePresetToDisk(const juce::String& presetName) const
{
    auto cleanName = presetName.trim();
    if (cleanName.isEmpty())
        cleanName = "User Preset";

    auto file = getPresetDirectory().getChildFile(cleanName + ".xml");
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        return xml->writeTo(file);
    return false;
}

bool BeatFXAudioProcessor::loadPresetFromDisk(const juce::String& presetName)
{
    auto file = getPresetDirectory().getChildFile(presetName + ".xml");
    if (!file.existsAsFile())
        return false;

    if (auto xml = juce::XmlDocument::parse(file))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            return true;
        }
    }
    return false;
}

juce::StringArray BeatFXAudioProcessor::getSavedUserPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : getPresetDirectory().findChildFiles(juce::File::findFiles, false, "*.xml"))
        names.add(f.getFileNameWithoutExtension());
    names.sort(true);
    return names;
}

juce::AudioProcessorEditor* BeatFXAudioProcessor::createEditor()
{
    return new BeatFXAudioProcessorEditor(*this);
}

void BeatFXAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void BeatFXAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BeatFXAudioProcessor();
}
