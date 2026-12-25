#pragma once

#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{

struct MeterSnapshot
{
    float peakL      = 0.0f;
    float peakR      = 0.0f;
    float rmsL       = 0.0f;
    float rmsR       = 0.0f;
    bool  clipped    = false;
    float extraDb    = 0.0f; // e.g., limiter gain reduction
};

class InputBlock
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    /** Routes Ch1, Ch2, or 1+2 sum to monoOut, applies smoothed trim + DC blocker, and updates meters. */
    void process(const juce::AudioBuffer<float>& inBuffer,
                 float* monoOut,
                 int numSamples,
                 int channelMode,
                 float trimDb) noexcept;

    MeterSnapshot getMeters() const noexcept;
    void clearClipFlag() noexcept { clippedFlag.store(false, std::memory_order_relaxed); }

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimGain;

    float dcCoeff   = 0.998f;
    float dcPrevIn  = 0.0f;
    float dcPrevOut = 0.0f;

    float envPeakL = 0.0f;
    float envPeakR = 0.0f;
    float envRmsL  = 0.0f;
    float envRmsR  = 0.0f;
    float meterDecayPerSample = 0.9995f;

    std::atomic<float> atomicPeakL { 0.0f };
    std::atomic<float> atomicPeakR { 0.0f };
    std::atomic<float> atomicRmsL  { 0.0f };
    std::atomic<float> atomicRmsR  { 0.0f };
    std::atomic<bool>  clippedFlag { false };
};

} // namespace godeye
