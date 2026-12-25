#pragma once

#include "dsp/BiquadFilter.h"
#include <array>

namespace godeye
{

struct EqBandParams
{
    float freqHz = 1000.0f;
    float gainDb = 0.0f;
    float q      = 1.0f;
};

struct EqParams
{
    bool  bypass    = true;
    float lowCutHz  = 80.0f;
    float highCutHz = 9500.0f;
    std::array<EqBandParams, 5> bands {{
        { 80.0f,   3.0f,  0.7f },
        { 250.0f, -2.0f,  1.0f },
        { 800.0f,  1.0f,  1.0f },
        { 2500.0f, 4.0f,  1.0f },
        { 7000.0f,-3.0f,  0.7f }
    }};
};

class EqBlock
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const EqParams& params) noexcept;

    /** Computes combined magnitude (linear) at freqHz for tests & UI curve plotting. */
    double getMagnitudeAtFrequency(double freqHz, const EqParams& params) const noexcept;

private:
    void updateCoefficients(const EqParams& params) noexcept;

    double sampleRateHz = 48000.0;

    BiquadFilter lowCut;
    BiquadFilter highCut;
    std::array<BiquadFilter, 5> bandFilters;

    EqParams lastParams {};
    bool     initialized = false;
};

} // namespace godeye
