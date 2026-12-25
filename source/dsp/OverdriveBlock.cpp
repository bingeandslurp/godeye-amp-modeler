#include "dsp/OverdriveBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

float sanitize(float x) noexcept
{
    if (! std::isfinite(x))
        return 0.0f;
    return std::clamp(x, -16.0f, 16.0f);
}

} // namespace

void OverdriveBlock::prepare(double sampleRate, int maxBlockSize)
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    const size_t safeMaxBlock = static_cast<size_t>(std::max(64, maxBlockSize));

    os2x = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
    os4x = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);

    os2x->initProcessing(safeMaxBlock);
    os4x->initProcessing(safeMaxBlock);

    lastLowCutHz = -1.0f;
    lastMidDb    = -999.0f;
    lastTone     = -1.0f;

    reset();
}

void OverdriveBlock::reset() noexcept
{
    if (os2x != nullptr)
        os2x->reset();
    if (os4x != nullptr)
        os4x->reset();

    preLowCut.reset();
    preMidPeak.reset();
    postToneLp.reset();
    dcPrevIn  = 0.0f;
    dcPrevOut = 0.0f;
}

int OverdriveBlock::getLatencySamples(int osChoice, bool bypassed) const noexcept
{
    if (bypassed)
        return 0;

    auto* os = (osChoice == 0) ? os2x.get() : os4x.get();
    if (os == nullptr)
        return 0;

    return static_cast<int>(std::ceil(os->getLatencyInSamples()));
}

void OverdriveBlock::process(float* monoSamples, int numSamples, const DriveParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || monoSamples == nullptr)
        return;

    if (std::abs(params.lowCutHz - lastLowCutHz) > 0.05f)
    {
        preLowCut.setHighPass(sampleRateHz, params.lowCutHz, 0.7071);
        lastLowCutHz = params.lowCutHz;
    }

    if (std::abs(params.midDb - lastMidDb) > 0.01f)
    {
        preMidPeak.setPeak(sampleRateHz, 750.0, 1.1, params.midDb);
        lastMidDb = params.midDb;
    }

    if (std::abs(params.tone - lastTone) > 0.005f)
    {
        const double toneNorm = std::clamp(static_cast<double>(params.tone) / 10.0, 0.0, 1.0);
        const double toneHz   = 650.0 * std::pow(5500.0 / 650.0, toneNorm);
        postToneLp.setLowPass(sampleRateHz, toneHz, 0.7071);
        lastTone = params.tone;
    }

    // Pre-clipping Tight HPF + Tube Screamer mid hump
    for (int i = 0; i < numSamples; ++i)
    {
        float x = preLowCut.processSample(monoSamples[i]);
        x       = preMidPeak.processSample(x);
        monoSamples[i] = x;
    }

    auto* os = (params.osChoice == 0) ? os2x.get() : os4x.get();
    const float drive = 1.2f + std::clamp(params.gain, 0.0f, 10.0f) * 2.6f;

    if (os != nullptr)
    {
        float* channelPtrs[1] = { monoSamples };
        juce::dsp::AudioBlock<float> baseBlock(channelPtrs, 1, static_cast<size_t>(numSamples));
        auto osBlock = os->processSamplesUp(baseBlock);

        const size_t osSamples = osBlock.getNumSamples();
        float* osData          = osBlock.getChannelPointer(0);
        const double osRate    = sampleRateHz * static_cast<double>(os->getOversamplingFactor());
        const float dcCoeff    = static_cast<float>(std::clamp(1.0 - (6.28318530718 * 15.0 / osRate), 0.9, 0.9999));

        for (size_t i = 0; i < osSamples; ++i)
        {
            const float x = osData[i];
            // Asymmetric diode clipping + subtle clean op-amp bleed
            const float driven   = x * drive;
            const float clip     = (driven >= 0.0f)
                                       ? std::tanh(driven)
                                       : (std::tanh(driven * 0.82f) / 0.82f);
            const float blended  = 0.82f * clip + 0.18f * std::tanh(x * 1.2f);

            float dcBlocked = blended - dcPrevIn + dcCoeff * dcPrevOut;
            if (! std::isfinite(dcBlocked))
            {
                dcBlocked = 0.0f;
                dcPrevIn  = 0.0f;
                dcPrevOut = 0.0f;
            }
            else
            {
                dcPrevIn  = blended;
                dcPrevOut = dcBlocked;
            }

            osData[i] = sanitize(dcBlocked);
        }

        os->processSamplesDown(baseBlock);
    }

    // Post-clipping passive Tone control + Level makeup
    const float levelGain = 0.25f + (std::clamp(params.level, 0.0f, 10.0f) / 10.0f) * 1.5f;
    for (int i = 0; i < numSamples; ++i)
        monoSamples[i] = sanitize(postToneLp.processSample(monoSamples[i]) * levelGain);
}

} // namespace godeye
