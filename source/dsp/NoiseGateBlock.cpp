#include "dsp/NoiseGateBlock.h"

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{
namespace
{

constexpr float kHysteresisDb = 4.0f;
constexpr float kClosedFloor  = 0.00001f; // -100 dB floor silences residual noise before high-gain stages
constexpr float kSidechainHpHz = 95.0f;   // attenuates 50/60 Hz pickup hum in detector without thinning guitar tone

float msToCoeff(float ms, double sampleRate) noexcept
{
    const double seconds = std::max(0.0001, static_cast<double>(ms) * 0.001);
    return static_cast<float>(std::exp(-1.0 / (seconds * sampleRate)));
}

} // namespace

void NoiseGateBlock::prepare(double sampleRate) noexcept
{
    sampleRateHz     = sampleRate > 0.0 ? sampleRate : 48000.0;
    detectorDecay    = msToCoeff(25.0f, sampleRateHz);
    sidechainHpCoeff = static_cast<float>(std::clamp(1.0 - (6.28318530717958647692 * kSidechainHpHz / sampleRateHz), 0.9, 0.9999));
    reset();
}

void NoiseGateBlock::reset() noexcept
{
    detectorEnv      = 0.0f;
    sidechainPrevIn  = 0.0f;
    sidechainPrevOut = 0.0f;
    gateGain         = 1.0f;
    holdCounter      = 0;
    gateOpen         = false;
    atomicGateGain.store(1.0f, std::memory_order_relaxed);
    atomicLevelDb.store(-96.0f, std::memory_order_relaxed);
}

void NoiseGateBlock::process(float* monoSamples, int numSamples, const GateParams& params) noexcept
{
    if (numSamples <= 0 || monoSamples == nullptr)
        return;

    if (params.bypass)
    {
        gateGain = 1.0f;
        gateOpen = true;
        atomicGateGain.store(1.0f, std::memory_order_relaxed);
        return;
    }

    const float openThresh  = juce::Decibels::decibelsToGain(params.threshDb, -100.0f);
    const float closeThresh = juce::Decibels::decibelsToGain(params.threshDb - kHysteresisDb, -100.0f);
    const float attackCoeff = msToCoeff(params.attackMs, sampleRateHz);
    const float releaseCoeff = msToCoeff(params.releaseMs, sampleRateHz);
    const int   holdSamples = std::max(0, static_cast<int>(std::round(params.holdMs * 0.001 * sampleRateHz)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float x = monoSamples[i];

        // Sidechain HPF rejects DC & 50/60 Hz mains hum so pickup buzz doesn't hold gate open
        const float hp = x - sidechainPrevIn + sidechainHpCoeff * sidechainPrevOut;
        sidechainPrevIn  = x;
        sidechainPrevOut = std::isfinite(hp) ? hp : 0.0f;
        const float absX = std::abs(sidechainPrevOut);

        // Fast-attack / 25 ms decay envelope for stable detection without chattering
        if (absX > detectorEnv)
            detectorEnv = absX;
        else
            detectorEnv *= detectorDecay;

        if (detectorEnv >= openThresh)
        {
            gateOpen    = true;
            holdCounter = holdSamples;
        }
        else if (gateOpen && detectorEnv < closeThresh)
        {
            if (holdCounter > 0)
                --holdCounter;
            else
                gateOpen = false;
        }

        const float target = gateOpen ? 1.0f : kClosedFloor;
        const float coeff  = (target > gateGain) ? attackCoeff : releaseCoeff;
        gateGain           = target + coeff * (gateGain - target);

        monoSamples[i] = x * gateGain;
    }

    atomicGateGain.store(gateGain, std::memory_order_relaxed);
    atomicLevelDb.store(juce::Decibels::gainToDecibels(detectorEnv, -96.0f), std::memory_order_relaxed);
}

} // namespace godeye
