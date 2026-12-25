#pragma once

#include "dsp/BiquadFilter.h"
#include <array>
#include <vector>

namespace godeye
{

struct DelayParams
{
    bool  bypass      = false;
    int   type        = 2;      // 0: Manual, 1: Digital, 2: Analog, 3: Stereo Ping-Pong
    float timeMs      = 380.0f; // 20..2000
    bool  sync        = false;
    bool  pingPong    = false;
    int   divIndex    = 6;      // 0:1/1, 1:1/2, 2:1/4, 3:1/4d, 4:1/4t, 5:1/8, 6:1/8d, 7:1/8t, 8:1/16
    float feedbackPct = 40.0f;  // 0..95
    float mixPct      = 18.0f;  // 0..100
    float modPct      = 20.0f;  // 0..100
    float duckPct     = 30.0f;  // 0..100
    float tone        = 5.0f;   // 0..10
    double bpm        = 120.0;
};

/** Stereo / Ping-Pong analog-voiced delay with BPM sync, feedback tone filter, modulation, and ducking. */
class DelayBlock
{
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    void process(float* left, float* right, int numSamples, const DelayParams& params) noexcept;

private:
    double sampleRateHz = 48000.0;
    std::vector<float> bufL;
    std::vector<float> bufR;
    int writeIdx = 0;

    double currentDelaySamples = 18240.0;
    double lfoPhase            = 0.0;
    float  duckEnv             = 0.0f;
    float  duckAttackCoeff     = 0.99f;
    float  duckReleaseCoeff    = 0.9997f;

    std::array<BiquadFilter, 2> feedbackLp;
    float lastTone = -1.0f;
    int   lastType = -1;
};

} // namespace godeye
