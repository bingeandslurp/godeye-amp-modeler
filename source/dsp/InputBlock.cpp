#include "dsp/InputBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr float kTwoPi          = 6.28318530717958647692f;
constexpr float kDcCutoffHz     = 15.0f;
constexpr float kClipThreshold  = 0.999f;

float sanitize(float x) noexcept
{
    if (! std::isfinite(x))
        return 0.0f;
    return std::clamp(x, -16.0f, 16.0f);
}

} // namespace

void InputBlock::prepare(double sampleRate, int maxBlockSize) noexcept
{
    juce::ignoreUnused(maxBlockSize);

    const double safeRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    dcCoeff = static_cast<float>(std::clamp(1.0 - (kTwoPi * kDcCutoffHz / safeRate), 0.9, 0.9999));

    // ~150 ms release decay for smooth UI meter ballistics
    meterDecayPerSample = static_cast<float>(std::exp(-1.0 / (0.150 * safeRate)));

    trimGain.reset(safeRate, 0.015);
    trimGain.setCurrentAndTargetValue(1.0f);

    reset();
}

void InputBlock::reset() noexcept
{
    dcPrevIn  = 0.0f;
    dcPrevOut = 0.0f;

    envPeakL = 0.0f;
    envPeakR = 0.0f;
    envRmsL  = 0.0f;
    envRmsR  = 0.0f;

    atomicPeakL.store(0.0f, std::memory_order_relaxed);
    atomicPeakR.store(0.0f, std::memory_order_relaxed);
    atomicRmsL.store(0.0f, std::memory_order_relaxed);
    atomicRmsR.store(0.0f, std::memory_order_relaxed);
    clippedFlag.store(false, std::memory_order_relaxed);
}

void InputBlock::process(const juce::AudioBuffer<float>& inBuffer,
                         float* monoOut,
                         int numSamples,
                         int channelMode,
                         float trimDb) noexcept
{
    if (numSamples <= 0 || monoOut == nullptr || inBuffer.getNumChannels() == 0)
        return;

    trimGain.setTargetValue(juce::Decibels::decibelsToGain(trimDb));

    const int numChannels = inBuffer.getNumChannels();
    const float* in0      = inBuffer.getReadPointer(0);
    const float* in1      = numChannels > 1 ? inBuffer.getReadPointer(1) : nullptr;

    float sumSqL     = 0.0f;
    float sumSqR     = 0.0f;
    bool  anyClipped = false;

    for (int i = 0; i < numSamples; ++i)
    {
        const float rawL = sanitize(in0[i]);
        const float rawR = in1 != nullptr ? sanitize(in1[i]) : rawL;

        const float absL = std::abs(rawL);
        const float absR = std::abs(rawR);

        envPeakL = std::max(absL, envPeakL * meterDecayPerSample);
        envPeakR = std::max(absR, envPeakR * meterDecayPerSample);
        sumSqL += rawL * rawL;
        sumSqR += rawR * rawR;

        if (absL >= kClipThreshold || (in1 != nullptr && absR >= kClipThreshold))
            anyClipped = true;

        float mono = rawL;
        if (channelMode == 1 && in1 != nullptr)
            mono = rawR;
        else if (channelMode == 2 && in1 != nullptr)
            mono = 0.5f * (rawL + rawR);

        const float gained = mono * trimGain.getNextValue();

        // 1st-order DC blocker: y[n] = x[n] - x[n-1] + R * y[n-1]
        float dcBlocked = gained - dcPrevIn + dcCoeff * dcPrevOut;
        if (! std::isfinite(dcBlocked))
        {
            dcBlocked = 0.0f;
            dcPrevIn  = 0.0f;
            dcPrevOut = 0.0f;
        }
        else
        {
            dcPrevIn  = gained;
            dcPrevOut = dcBlocked;
        }

        monoOut[i] = sanitize(dcBlocked);
    }

    const float blockRmsL = std::sqrt(sumSqL / static_cast<float>(numSamples));
    const float blockRmsR = std::sqrt(sumSqR / static_cast<float>(numSamples));
    envRmsL = 0.65f * envRmsL + 0.35f * blockRmsL;
    envRmsR = 0.65f * envRmsR + 0.35f * blockRmsR;

    atomicPeakL.store(envPeakL, std::memory_order_relaxed);
    atomicPeakR.store(envPeakR, std::memory_order_relaxed);
    atomicRmsL.store(envRmsL, std::memory_order_relaxed);
    atomicRmsR.store(envRmsR, std::memory_order_relaxed);

    if (anyClipped)
        clippedFlag.store(true, std::memory_order_relaxed);
}

MeterSnapshot InputBlock::getMeters() const noexcept
{
    MeterSnapshot snap;
    snap.peakL   = atomicPeakL.load(std::memory_order_relaxed);
    snap.peakR   = atomicPeakR.load(std::memory_order_relaxed);
    snap.rmsL    = atomicRmsL.load(std::memory_order_relaxed);
    snap.rmsR    = atomicRmsR.load(std::memory_order_relaxed);
    snap.clipped = clippedFlag.load(std::memory_order_relaxed);
    return snap;
}

} // namespace godeye
