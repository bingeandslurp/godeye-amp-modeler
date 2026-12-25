#include "dsp/WahBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr double kTwoPi = 6.28318530717958647692;
constexpr float  kPi    = 3.14159265358979323846f;

} // namespace

void WahBlock::prepare(double sampleRate) noexcept
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    smoothPos.reset(sampleRateHz, 0.010);
    smoothLevel.reset(sampleRateHz, 0.015);
    smoothPos.setCurrentAndTargetValue(0.5f);
    smoothLevel.setCurrentAndTargetValue(1.0f);
    reset();
}

void WahBlock::reset() noexcept
{
    ic1eq    = 0.0f;
    ic2eq    = 0.0f;
    lfoPhase = 0.0;
}

void WahBlock::process(float* monoSamples, int numSamples, const WahParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || monoSamples == nullptr)
        return;

    smoothPos.setTargetValue(std::clamp(params.pos, 0.0f, 1.0f));
    smoothLevel.setTargetValue(juce::Decibels::decibelsToGain(params.levelDb));

    const float q      = std::clamp(params.q, 1.0f, 10.0f);
    const float k      = 1.0f / (0.8f + 0.55f * q);
    const double lfoInc = std::clamp(static_cast<double>(params.autoRateHz), 0.1, 10.0) / sampleRateHz;

    for (int i = 0; i < numSamples; ++i)
    {
        float pos = smoothPos.getNextValue();
        if (params.mode == 1) // Auto-Wah LFO
        {
            const float lfo = 0.5f - 0.5f * std::cos(static_cast<float>(kTwoPi * lfoPhase));
            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0)
                lfoPhase -= 1.0;
            pos = std::clamp(0.15f + 0.85f * lfo, 0.0f, 1.0f);
        }

        // Exponential sweep 360 Hz -> 2200 Hz
        const float fc = std::clamp(360.0f * std::pow(2200.0f / 360.0f, pos),
                                    80.0f,
                                    static_cast<float>(0.42 * sampleRateHz));
        const float g  = std::tan(kPi * fc / static_cast<float>(sampleRateHz));
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float x  = monoSamples[i];
        const float v3 = x - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;

        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;

        if (! std::isfinite(ic1eq) || ! std::isfinite(ic2eq))
        {
            ic1eq = 0.0f;
            ic2eq = 0.0f;
        }

        // Classic CryBaby-style resonant bandpass + subtle low-end body blend
        const float wet = 1.35f * v1 + 0.25f * v2;
        monoSamples[i]  = wet * smoothLevel.getNextValue();
    }
}

} // namespace godeye
