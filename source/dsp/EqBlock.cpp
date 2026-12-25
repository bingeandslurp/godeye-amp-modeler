#include "dsp/EqBlock.h"

#include <cmath>

namespace godeye
{

void EqBlock::prepare(double sampleRate) noexcept
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    initialized  = false;
    reset();
}

void EqBlock::reset() noexcept
{
    lowCut.reset();
    highCut.reset();
    for (auto& f : bandFilters)
        f.reset();
}

void EqBlock::updateCoefficients(const EqParams& params) noexcept
{
    lowCut.setHighPass(sampleRateHz, params.lowCutHz, 0.7071);
    highCut.setLowPass(sampleRateHz, params.highCutHz, 0.7071);

    bandFilters[0].setLowShelf(sampleRateHz, params.bands[0].freqHz, params.bands[0].q, params.bands[0].gainDb);
    bandFilters[1].setPeak(sampleRateHz, params.bands[1].freqHz, params.bands[1].q, params.bands[1].gainDb);
    bandFilters[2].setPeak(sampleRateHz, params.bands[2].freqHz, params.bands[2].q, params.bands[2].gainDb);
    bandFilters[3].setPeak(sampleRateHz, params.bands[3].freqHz, params.bands[3].q, params.bands[3].gainDb);
    bandFilters[4].setHighShelf(sampleRateHz, params.bands[4].freqHz, params.bands[4].q, params.bands[4].gainDb);

    lastParams  = params;
    initialized = true;
}

void EqBlock::process(float* monoSamples, int numSamples, const EqParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || monoSamples == nullptr)
        return;

    bool changed = ! initialized
                || std::abs(params.lowCutHz - lastParams.lowCutHz) > 0.05f
                || std::abs(params.highCutHz - lastParams.highCutHz) > 0.5f;

    if (! changed)
    {
        for (size_t b = 0; b < 5; ++b)
        {
            if (std::abs(params.bands[b].freqHz - lastParams.bands[b].freqHz) > 0.05f
                || std::abs(params.bands[b].gainDb - lastParams.bands[b].gainDb) > 0.01f
                || std::abs(params.bands[b].q - lastParams.bands[b].q) > 0.005f)
            {
                changed = true;
                break;
            }
        }
    }

    if (changed)
        updateCoefficients(params);

    for (int i = 0; i < numSamples; ++i)
    {
        float x = lowCut.processSample(monoSamples[i]);
        for (auto& f : bandFilters)
            x = f.processSample(x);
        x = highCut.processSample(x);
        monoSamples[i] = x;
    }
}

double EqBlock::getMagnitudeAtFrequency(double freqHz, const EqParams& params) const noexcept
{
    if (params.bypass)
        return 1.0;

    BiquadFilter lc, hc, b0, b1, b2, b3, b4;
    lc.setHighPass(sampleRateHz, params.lowCutHz, 0.7071);
    hc.setLowPass(sampleRateHz, params.highCutHz, 0.7071);
    b0.setLowShelf(sampleRateHz, params.bands[0].freqHz, params.bands[0].q, params.bands[0].gainDb);
    b1.setPeak(sampleRateHz, params.bands[1].freqHz, params.bands[1].q, params.bands[1].gainDb);
    b2.setPeak(sampleRateHz, params.bands[2].freqHz, params.bands[2].q, params.bands[2].gainDb);
    b3.setPeak(sampleRateHz, params.bands[3].freqHz, params.bands[3].q, params.bands[3].gainDb);
    b4.setHighShelf(sampleRateHz, params.bands[4].freqHz, params.bands[4].q, params.bands[4].gainDb);

    return lc.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * hc.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * b0.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * b1.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * b2.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * b3.getMagnitudeAtFrequency(freqHz, sampleRateHz)
         * b4.getMagnitudeAtFrequency(freqHz, sampleRateHz);
}

} // namespace godeye
