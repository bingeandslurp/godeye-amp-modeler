#pragma once

#include "dsp/BiquadFilter.h"
#include <array>
#include <vector>

namespace godeye
{

struct ReverbParams
{
    bool  bypass     = false;
    int   type       = 0;     // 0 = Plate, 1 = Hall, 2 = Room
    float decayS     = 2.4f;  // 0.2..10 s
    float predelayMs = 20.0f; // 0..200 ms
    float sizePct    = 60.0f; // 0..100 %
    float dampPct    = 45.0f; // 0..100 %
    float mixPct     = 14.0f; // 0..100 %
    float tone       = 5.5f;  // 0..10
};

/** Stereo Plate/Hall/Room algorithmic reverb with pre-delay, early reflections, and 4-channel Hadamard FDN. */
class ReverbBlock
{
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    void process(float* left, float* right, int numSamples, const ReverbParams& params) noexcept;

private:
    double sampleRateHz = 48000.0;

    std::vector<float> preDelayL;
    std::vector<float> preDelayR;
    int preDelayWriteIdx = 0;

    std::vector<float> earlyBufL;
    std::vector<float> earlyBufR;
    int earlyWriteIdx = 0;

    static constexpr int kNumFdnLines = 4;
    std::array<std::vector<float>, kNumFdnLines> fdnLines;
    std::array<int, kNumFdnLines>   fdnWriteIdx {};
    std::array<int, kNumFdnLines>   fdnLengths {};
    std::array<float, kNumFdnLines> fdnDampState {};

    std::array<BiquadFilter, 2> outputToneLp;
    float lastTone = -1.0f;
};

} // namespace godeye
