#pragma once

#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{

struct CompParams
{
    bool  bypass    = false;
    float threshDb  = -24.0f; // -60..0
    float ratio     = 4.0f;   // 1..20
    float attackMs  = 12.0f;  // 1..100
    float releaseMs = 180.0f; // 20..1000
    float makeupDb  = 3.0f;   // 0..24
    float mixPct    = 100.0f; // 0..100
    bool  softKnee  = true;
};

/**
 * Optical-style mono guitar compressor with soft-knee option and parallel dry/wet mix.
 */
class CompBlock
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const CompParams& params) noexcept;

    float getGainReductionDb() const noexcept
    {
        return atomicGrDb.load(std::memory_order_relaxed);
    }

private:
    double sampleRateHz = 48000.0;
    float  envDb        = -96.0f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothMakeup;
    std::atomic<float> atomicGrDb { 0.0f };
};

} // namespace godeye
