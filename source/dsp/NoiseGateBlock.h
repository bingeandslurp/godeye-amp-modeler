#pragma once

#include <atomic>

namespace godeye
{

struct GateParams
{
    bool  bypass    = false;
    float threshDb  = -62.0f;
    float attackMs  = 1.0f;
    float holdMs    = 20.0f;
    float releaseMs = 80.0f;
};

class NoiseGateBlock
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const GateParams& params) noexcept;

    float getCurrentGain() const noexcept { return atomicGateGain.load(std::memory_order_relaxed); }
    float getDetectedLevelDb() const noexcept { return atomicLevelDb.load(std::memory_order_relaxed); }

private:
    double sampleRateHz = 48000.0;

    float detectorEnv     = 0.0f;
    float detectorDecay   = 0.999f;
    float sidechainHpCoeff = 0.98f;
    float sidechainPrevIn  = 0.0f;
    float sidechainPrevOut = 0.0f;
    float gateGain        = 1.0f;
    int   holdCounter   = 0;
    bool  gateOpen      = false;

    std::atomic<float> atomicGateGain { 1.0f };
    std::atomic<float> atomicLevelDb  { -96.0f };
};

} // namespace godeye
