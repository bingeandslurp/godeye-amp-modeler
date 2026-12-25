#include "dsp/CompBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

float msToCoeff(float ms, double sampleRate) noexcept
{
    const double seconds = std::max(0.0002, static_cast<double>(ms) * 0.001);
    return static_cast<float>(std::exp(-1.0 / (seconds * sampleRate)));
}

} // namespace

void CompBlock::prepare(double sampleRate) noexcept
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    smoothMakeup.reset(sampleRateHz, 0.015);
    smoothMakeup.setCurrentAndTargetValue(1.0f);
    reset();
}

void CompBlock::reset() noexcept
{
    envDb = -96.0f;
    atomicGrDb.store(0.0f, std::memory_order_relaxed);
}

void CompBlock::process(float* monoSamples, int numSamples, const CompParams& params) noexcept
{
    if (numSamples <= 0 || monoSamples == nullptr)
        return;

    if (params.bypass)
    {
        atomicGrDb.store(0.0f, std::memory_order_relaxed);
        return;
    }

    smoothMakeup.setTargetValue(juce::Decibels::decibelsToGain(params.makeupDb));

    const float attackCoeff  = msToCoeff(params.attackMs, sampleRateHz);
    const float releaseCoeff = msToCoeff(params.releaseMs, sampleRateHz);
    const float ratio        = std::max(1.0f, params.ratio);
    const float invRatio     = 1.0f / ratio;
    const float kneeWidthDb  = params.softKnee ? 6.0f : 0.0f;
    const float halfKnee     = 0.5f * kneeWidthDb;
    const float mix          = std::clamp(params.mixPct * 0.01f, 0.0f, 1.0f);

    float maxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float x     = monoSamples[i];
        const float inDb  = juce::Decibels::gainToDecibels(std::abs(x), -96.0f);
        const float coeff = (inDb > envDb) ? attackCoeff : releaseCoeff;
        envDb             = inDb + coeff * (envDb - inDb);

        float gainReductionDb = 0.0f;
        const float overDb    = envDb - params.threshDb;

        if (kneeWidthDb > 0.0f && overDb > -halfKnee && overDb < halfKnee)
        {
            const float delta = overDb + halfKnee;
            gainReductionDb   = (invRatio - 1.0f) * (delta * delta) / (2.0f * kneeWidthDb);
        }
        else if (overDb >= halfKnee)
        {
            gainReductionDb = (invRatio - 1.0f) * overDb;
        }

        maxGrDb = std::min(maxGrDb, gainReductionDb);

        const float compGain = juce::Decibels::decibelsToGain(gainReductionDb);
        const float wet      = x * compGain * smoothMakeup.getNextValue();
        monoSamples[i]       = x * (1.0f - mix) + wet * mix;
    }

    atomicGrDb.store(maxGrDb, std::memory_order_relaxed);
}

} // namespace godeye
