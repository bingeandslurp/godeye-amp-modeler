#pragma once

#include "dsp/BiquadFilter.h"
#include <array>
#include <vector>

namespace godeye
{

struct ChorusParams
{
    bool  bypass  = true;
    int   type    = 0;     // 0: BBD Analog, 1: Tri-Chorus, 2: Dimension
    float rateHz  = 0.8f;  // 0.05..10
    float depth   = 45.0f; // 0..100 %
    float mix     = 30.0f; // 0..100 %
    float delayMs = 8.0f;  // 3..20 ms
};

/** Stereo BBD-voiced chorus with quadrature L/R LFOs and 4-point Hermite interpolation. */
class ChorusBlock
{
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    void process(float* left, float* right, int numSamples, const ChorusParams& params) noexcept;

private:
    double sampleRateHz = 48000.0;
    double lfoPhase     = 0.0;

    static constexpr int kBufSize = 4096; // > 80 ms @ 48 kHz, > 20 ms @ 192 kHz
    std::vector<float> bufL;
    std::vector<float> bufR;
    int writeIdx = 0;

    std::array<BiquadFilter, 2> bbdToneLp;
};

} // namespace godeye
