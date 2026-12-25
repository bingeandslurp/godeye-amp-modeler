#pragma once

#include "dsp/BiquadFilter.h"
#include <juce_dsp/juce_dsp.h>
#include <memory>

namespace godeye
{

struct DriveParams
{
    bool  bypass   = false;
    float gain     = 5.5f;   // 0..10
    float tone     = 5.0f;   // 0..10
    float level    = 6.0f;   // 0..10
    float lowCutHz = 120.0f; // 20..500
    float midDb    = 3.0f;   // -6..+6
    int   osChoice = 1;      // 0 = 2x, 1 = 4x
};

class OverdriveBlock
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const DriveParams& params) noexcept;

    int getLatencySamples(int osChoice, bool bypassed) const noexcept;

private:
    double sampleRateHz = 48000.0;

    std::unique_ptr<juce::dsp::Oversampling<float>> os2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> os4x;

    BiquadFilter preLowCut;
    BiquadFilter preMidPeak;
    BiquadFilter postToneLp;

    // Post-clipping DC blocker at oversampled rate
    float dcPrevIn  = 0.0f;
    float dcPrevOut = 0.0f;

    float lastLowCutHz = -1.0f;
    float lastMidDb    = -999.0f;
    float lastTone     = -1.0f;
};

} // namespace godeye
