#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{

struct WahParams
{
    bool  bypass     = true;
    int   mode       = 0;     // 0 = Pedal, 1 = Auto
    float pos        = 0.5f;  // 0..1
    float q          = 4.5f;  // 1..10
    float levelDb    = 0.0f;  // -12..+12
    float autoRateHz = 1.2f;  // 0.1..10
};

/**
 * Resonant TPT State-Variable Filter wah (Pedal or LFO Auto-Wah).
 * Zero allocations and unconditionally stable across rapid pedal sweeps.
 */
class WahBlock
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const WahParams& params) noexcept;

private:
    double sampleRateHz = 48000.0;
    double lfoPhase     = 0.0;

    float ic1eq = 0.0f;
    float ic2eq = 0.0f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothPos;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothLevel;
};

} // namespace godeye
