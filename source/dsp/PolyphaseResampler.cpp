#include "dsp/PolyphaseResampler.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr double kPi = 3.14159265358979323846;

double sinc(double x) noexcept
{
    if (std::abs(x) < 1e-9)
        return 1.0;
    const double px = kPi * x;
    return std::sin(px) / px;
}

double blackmanWindow(int n, int N) noexcept
{
    const double a0 = 0.42;
    const double a1 = 0.50;
    const double a2 = 0.08;
    const double r  = static_cast<double>(n) / static_cast<double>(N - 1);
    return a0 - a1 * std::cos(2.0 * kPi * r) + a2 * std::cos(4.0 * kPi * r);
}

} // namespace

void PolyphaseStreamResampler::prepare(double inputSampleRate, double outputSampleRate)
{
    const double inSr  = inputSampleRate > 0.0 ? inputSampleRate : 48000.0;
    const double outSr = outputSampleRate > 0.0 ? outputSampleRate : 48000.0;
    stepRatio          = inSr / outSr;

    // Bandlimit to prevent aliasing on downsampling or imaging on upsampling
    const double ratio  = std::min(1.0, outSr / inSr);
    const double cutoff = 0.45 * ratio;
    const double center = 0.5 * static_cast<double>(kTaps - 1);

    for (int p = 0; p < kPhases; ++p)
    {
        const double frac = static_cast<double>(p) / static_cast<double>(kPhases);
        double sum        = 0.0;
        double temp[kTaps] {};

        for (int t = 0; t < kTaps; ++t)
        {
            const double tapPos = static_cast<double>(t) - center - frac;
            const double w      = blackmanWindow(t, kTaps);
            const double val    = 2.0 * cutoff * sinc(2.0 * cutoff * tapPos) * w;
            temp[t]             = val;
            sum += val;
        }

        const double invSum = (std::abs(sum) > 1e-12) ? (1.0 / sum) : 1.0;
        for (int t = 0; t < kTaps; ++t)
            coeffTable[static_cast<size_t>(p * kTaps + t)] = static_cast<float>(temp[t] * invSum);
    }

    reset();
}

void PolyphaseStreamResampler::reset() noexcept
{
    history.fill(0.0f);
    writeIdx = 0;
    phasePos = 0.0;
}

int PolyphaseStreamResampler::process(const float* in, int numIn, float* out, int maxOut) noexcept
{
    if (in == nullptr || out == nullptr || numIn <= 0 || maxOut <= 0)
        return 0;

    int outCount = 0;

    for (int i = 0; i < numIn; ++i)
    {
        history[static_cast<size_t>(writeIdx)] = in[i];
        writeIdx = (writeIdx + 1) & (kHistSize - 1);

        while (phasePos < 1.0 && outCount < maxOut)
        {
            const double phaseScaled = std::clamp(phasePos, 0.0, 0.999999) * static_cast<double>(kPhases);
            const int    p0          = static_cast<int>(phaseScaled);
            const int    p1          = std::min(kPhases - 1, p0 + 1);
            const float  alpha       = static_cast<float>(phaseScaled - static_cast<double>(p0));

            const float* c0 = &coeffTable[static_cast<size_t>(p0 * kTaps)];
            const float* c1 = &coeffTable[static_cast<size_t>(p1 * kTaps)];

            float acc0 = 0.0f;
            float acc1 = 0.0f;
            for (int t = 0; t < kTaps; ++t)
            {
                const int hIdx = (writeIdx - kTaps + t + kHistSize) & (kHistSize - 1);
                const float s  = history[static_cast<size_t>(hIdx)];
                acc0 += s * c0[t];
                acc1 += s * c1[t];
            }

            out[outCount++] = acc0 + alpha * (acc1 - acc0);
            phasePos += stepRatio;
        }

        phasePos -= 1.0;
    }

    return outCount;
}

void NamRateBridge::prepare(double hostRate, double modelRate, int maxHostBlockSize)
{
    cachedHostRate  = hostRate > 0.0 ? hostRate : 48000.0;
    cachedModelRate = modelRate > 0.0 ? modelRate : 48000.0;

    if (std::abs(cachedHostRate - cachedModelRate) <= 1.0)
    {
        bypassed       = true;
        latencySamples = 0;
        modelWorkBuf.clear();
        tempDownBuf.clear();
        reset();
        return;
    }

    bypassed = false;
    upResampler.prepare(cachedHostRate, cachedModelRate);
    downResampler.prepare(cachedModelRate, cachedHostRate);

    const int safeMax = std::max(64, maxHostBlockSize);
    const int maxModelSamples =
        static_cast<int>(std::ceil(static_cast<double>(safeMax) * (cachedModelRate / cachedHostRate))) + 64;
    const int maxDownSamples = safeMax + 64;

    modelWorkBuf.assign(static_cast<size_t>(maxModelSamples), 0.0f);
    tempDownBuf.assign(static_cast<size_t>(maxDownSamples), 0.0f);

    const double delayHost =
        upResampler.getFilterDelaySamples() * (cachedHostRate / cachedModelRate)
        + downResampler.getFilterDelaySamples();
    latencySamples = kJitterPadSamples + static_cast<int>(std::lround(delayHost));

    reset();
}

void NamRateBridge::reset() noexcept
{
    upResampler.reset();
    downResampler.reset();
    hostOutRing.fill(0.0f);
    ringRead      = 0;
    ringWrite     = 0;
    ringCount     = 0;
    lastOutSample = 0.0f;

    if (! bypassed)
    {
        for (int i = 0; i < kJitterPadSamples; ++i)
        {
            hostOutRing[ringWrite] = 0.0f;
            ringWrite              = (ringWrite + 1) % kMaxRingCapacity;
            ++ringCount;
        }
    }
}

} // namespace godeye
