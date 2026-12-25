#pragma once

#include "dsp/InputBlock.h"
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{

class OutputBlock
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    /** Applies smoothed global master gain and zero-lookahead soft limiter (-0.5 dBFS ceiling). */
    void process(juce::AudioBuffer<float>& stereoBuffer,
                 int numSamples,
                 float masterDb,
                 bool limiterEnabled) noexcept;

    int getLatencySamples() const noexcept { return 0; }

    MeterSnapshot getMeters() const noexcept;
    void clearClipFlag() noexcept { clippedFlag.store(false, std::memory_order_relaxed); }

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> masterGain;

    float envPeakL = 0.0f;
    float envPeakR = 0.0f;
    float envRmsL  = 0.0f;
    float envRmsR  = 0.0f;
    float meterDecayPerSample = 0.9995f;
    float ceilingLinear       = 0.94406088f; // -0.5 dBFS

    std::atomic<float> atomicPeakL     { 0.0f };
    std::atomic<float> atomicPeakR     { 0.0f };
    std::atomic<float> atomicRmsL      { 0.0f };
    std::atomic<float> atomicRmsR      { 0.0f };
    std::atomic<float> atomicLimGrDb   { 0.0f };
    std::atomic<bool>  clippedFlag     { false };
};

} // namespace godeye
