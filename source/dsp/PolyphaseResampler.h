#pragma once

#include <array>
#include <vector>

namespace godeye
{

/**
 * Zero-allocation polyphase windowed-sinc FIR resampler for arbitrary sample-rate ratios.
 * Pre-computes all filter phases in prepare(); process() touches only stack/member buffers.
 */
class PolyphaseStreamResampler
{
public:
    static constexpr int kTaps   = 16;
    static constexpr int kPhases = 256;
    static constexpr int kHistSize = 32; // power of 2 >= kTaps

    void prepare(double inputSampleRate, double outputSampleRate);
    void reset() noexcept;

    /** Resamples numIn samples into out (up to maxOut). Returns number of output samples written. */
    int process(const float* in, int numIn, float* out, int maxOut) noexcept;

    double getFilterDelaySamples() const noexcept { return (kTaps - 1) * 0.5; }

private:
    double stepRatio = 1.0; // inRate / outRate
    double phasePos  = 0.0;

    std::array<float, kPhases * kTaps> coeffTable {};
    std::array<float, kHistSize>       history {};
    int writeIdx = 0;
};

/**
 * Paired up/down polyphase bridge that guarantees exact block-synchronous output counts
 * across fractional ratios (e.g. 44.1 kHz <-> 48 kHz) with zero audio-thread allocations.
 */
class NamRateBridge
{
public:
    static constexpr int kJitterPadSamples = 16;
    static constexpr int kMaxRingCapacity  = 8192;

    void prepare(double hostRate, double modelRate, int maxHostBlockSize);
    void reset() noexcept;

    bool isBypassed() const noexcept { return bypassed; }
    int  getLatencySamples() const noexcept { return latencySamples; }

    /**
     * Runs hostSamples[0..numSamples) through the model-rate callback.
     * Callback signature: void(float* modelSamples, int numModelSamples)
     */
    template <typename ModelProcessFn>
    void process(float* hostSamples, int numSamples, ModelProcessFn&& modelFn) noexcept
    {
        if (numSamples <= 0 || hostSamples == nullptr)
            return;

        if (bypassed)
        {
            modelFn(hostSamples, numSamples);
            return;
        }

        const int maxModelCap = static_cast<int>(modelWorkBuf.size());
        const int modelCount  = upResampler.process(hostSamples, numSamples, modelWorkBuf.data(), maxModelCap);

        if (modelCount > 0)
            modelFn(modelWorkBuf.data(), modelCount);

        const int maxDownCap = static_cast<int>(tempDownBuf.size());
        const int downCount  = downResampler.process(modelWorkBuf.data(), modelCount, tempDownBuf.data(), maxDownCap);

        for (int i = 0; i < downCount; ++i)
        {
            if (ringCount < kMaxRingCapacity)
            {
                hostOutRing[ringWrite] = tempDownBuf[static_cast<size_t>(i)];
                ringWrite              = (ringWrite + 1) % kMaxRingCapacity;
                ++ringCount;
            }
        }

        for (int i = 0; i < numSamples; ++i)
        {
            if (ringCount > 0)
            {
                const float s = hostOutRing[ringRead];
                ringRead      = (ringRead + 1) % kMaxRingCapacity;
                --ringCount;
                lastOutSample  = s;
                hostSamples[i] = s;
            }
            else
            {
                hostSamples[i] = lastOutSample;
            }
        }

        // Prevent long-term drift if fractional rounding accumulates > 4x jitter pad
        while (ringCount > kJitterPadSamples * 4)
        {
            ringRead = (ringRead + 1) % kMaxRingCapacity;
            --ringCount;
        }
    }

private:
    bool   bypassed       = true;
    int    latencySamples = 0;
    double cachedHostRate  = 48000.0;
    double cachedModelRate = 48000.0;

    PolyphaseStreamResampler upResampler;
    PolyphaseStreamResampler downResampler;

    std::vector<float> modelWorkBuf;
    std::vector<float> tempDownBuf;
    std::array<float, kMaxRingCapacity> hostOutRing {};
    int   ringRead      = 0;
    int   ringWrite     = 0;
    int   ringCount     = 0;
    float lastOutSample = 0.0f;
};

} // namespace godeye
