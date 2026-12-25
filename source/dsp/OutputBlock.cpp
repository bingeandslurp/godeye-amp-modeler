#include "dsp/OutputBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr float kCeilingDb = -0.5f;

float sanitize(float x) noexcept
{
    if (! std::isfinite(x))
        return 0.0f;
    return std::clamp(x, -16.0f, 16.0f);
}

// C1-continuous zero-lookahead soft-knee limiter bounding output asymptotically to ceiling.
float softLimitSample(float x, float ceiling, float& minGainRatio) noexcept
{
    const float absX = std::abs(x);
    const float knee = 0.70f * ceiling; // ~ -3.6 dBFS knee onset

    if (absX <= knee)
        return x;

    const float span   = ceiling - knee;
    const float excess = (absX - knee) / span;
    const float shaped = knee + span * std::tanh(excess);
    const float ratio  = shaped / absX;
    minGainRatio       = std::min(minGainRatio, ratio);

    return std::copysign(shaped, x);
}

} // namespace

void OutputBlock::prepare(double sampleRate, int maxBlockSize) noexcept
{
    juce::ignoreUnused(maxBlockSize);

    const double safeRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    ceilingLinear         = juce::Decibels::decibelsToGain(kCeilingDb);
    meterDecayPerSample   = static_cast<float>(std::exp(-1.0 / (0.150 * safeRate)));

    masterGain.reset(safeRate, 0.015);
    masterGain.setCurrentAndTargetValue(1.0f);

    reset();
}

void OutputBlock::reset() noexcept
{
    envPeakL = 0.0f;
    envPeakR = 0.0f;
    envRmsL  = 0.0f;
    envRmsR  = 0.0f;

    atomicPeakL.store(0.0f, std::memory_order_relaxed);
    atomicPeakR.store(0.0f, std::memory_order_relaxed);
    atomicRmsL.store(0.0f, std::memory_order_relaxed);
    atomicRmsR.store(0.0f, std::memory_order_relaxed);
    atomicLimGrDb.store(0.0f, std::memory_order_relaxed);
    clippedFlag.store(false, std::memory_order_relaxed);
}

void OutputBlock::process(juce::AudioBuffer<float>& stereoBuffer,
                          int numSamples,
                          float masterDb,
                          bool limiterEnabled) noexcept
{
    if (numSamples <= 0 || stereoBuffer.getNumChannels() == 0)
        return;

    masterGain.setTargetValue(juce::Decibels::decibelsToGain(masterDb, -60.0f));

    const int numChannels = stereoBuffer.getNumChannels();
    float* out0           = stereoBuffer.getWritePointer(0);
    float* out1           = numChannels > 1 ? stereoBuffer.getWritePointer(1) : nullptr;

    float sumSqL       = 0.0f;
    float sumSqR       = 0.0f;
    float minGainRatio = 1.0f;
    bool  anyClipped   = false;

    for (int i = 0; i < numSamples; ++i)
    {
        const float gain = masterGain.getNextValue();

        float y0 = sanitize(out0[i]) * gain;
        float y1 = out1 != nullptr ? sanitize(out1[i]) * gain : y0;

        if (limiterEnabled)
        {
            y0 = softLimitSample(y0, ceilingLinear, minGainRatio);
            y1 = softLimitSample(y1, ceilingLinear, minGainRatio);
        }

        if (std::abs(y0) >= 0.999f || std::abs(y1) >= 0.999f)
            anyClipped = true;

        y0 = sanitize(y0);
        y1 = sanitize(y1);

        out0[i] = y0;
        if (out1 != nullptr)
            out1[i] = y1;

        const float abs0 = std::abs(y0);
        const float abs1 = std::abs(y1);
        envPeakL         = std::max(abs0, envPeakL * meterDecayPerSample);
        envPeakR         = std::max(abs1, envPeakR * meterDecayPerSample);
        sumSqL += y0 * y0;
        sumSqR += y1 * y1;
    }

    const float blockRmsL = std::sqrt(sumSqL / static_cast<float>(numSamples));
    const float blockRmsR = std::sqrt(sumSqR / static_cast<float>(numSamples));
    envRmsL               = 0.65f * envRmsL + 0.35f * blockRmsL;
    envRmsR               = 0.65f * envRmsR + 0.35f * blockRmsR;

    const float grDb = minGainRatio < 1.0f ? juce::Decibels::gainToDecibels(minGainRatio, -36.0f) : 0.0f;

    atomicPeakL.store(envPeakL, std::memory_order_relaxed);
    atomicPeakR.store(envPeakR, std::memory_order_relaxed);
    atomicRmsL.store(envRmsL, std::memory_order_relaxed);
    atomicRmsR.store(envRmsR, std::memory_order_relaxed);
    atomicLimGrDb.store(grDb, std::memory_order_relaxed);

    if (anyClipped)
        clippedFlag.store(true, std::memory_order_relaxed);
}

MeterSnapshot OutputBlock::getMeters() const noexcept
{
    MeterSnapshot snap;
    snap.peakL   = atomicPeakL.load(std::memory_order_relaxed);
    snap.peakR   = atomicPeakR.load(std::memory_order_relaxed);
    snap.rmsL    = atomicRmsL.load(std::memory_order_relaxed);
    snap.rmsR    = atomicRmsR.load(std::memory_order_relaxed);
    snap.clipped = clippedFlag.load(std::memory_order_relaxed);
    snap.extraDb = atomicLimGrDb.load(std::memory_order_relaxed);
    return snap;
}

} // namespace godeye
