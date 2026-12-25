#include "dsp/ChorusBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr double kTwoPi = 6.28318530717958647692;

float readHermite(const std::vector<float>& buf, int writeIdx, double delaySamples, int cap) noexcept
{
    const double clamped = std::clamp(delaySamples, 1.0, static_cast<double>(cap - 4));
    const double readPos = static_cast<double>(writeIdx) - clamped;
    const int    idx0    = static_cast<int>(std::floor(readPos));
    const float  frac    = static_cast<float>(readPos - static_cast<double>(idx0));

    auto at = [&](int idx) noexcept
    {
        int wrapped = idx % cap;
        if (wrapped < 0)
            wrapped += cap;
        return buf[static_cast<size_t>(wrapped)];
    };

    const float ym1 = at(idx0 - 1);
    const float y0  = at(idx0);
    const float y1  = at(idx0 + 1);
    const float y2  = at(idx0 + 2);

    const float c0 = y0;
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

} // namespace

void ChorusBlock::prepare(double sampleRate)
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int size = std::max(kBufSize, static_cast<int>(std::ceil(0.060 * sampleRateHz)));
    bufL.assign(static_cast<size_t>(size), 0.0f);
    bufR.assign(static_cast<size_t>(size), 0.0f);

    for (auto& lp : bbdToneLp)
        lp.setLowPass(sampleRateHz, 6500.0, 0.7071);

    reset();
}

void ChorusBlock::reset() noexcept
{
    std::fill(bufL.begin(), bufL.end(), 0.0f);
    std::fill(bufR.begin(), bufR.end(), 0.0f);
    writeIdx = 0;
    lfoPhase = 0.0;
    for (auto& lp : bbdToneLp)
        lp.reset();
}

void ChorusBlock::process(float* left, float* right, int numSamples, const ChorusParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || left == nullptr || bufL.empty())
        return;

    const int cap        = static_cast<int>(bufL.size());
    const double lfoInc  = std::clamp(static_cast<double>(params.rateHz), 0.05, 10.0) / sampleRateHz;
    const double baseMs  = std::clamp(static_cast<double>(params.delayMs), 3.0, 20.0);
    const double depthMs = std::clamp(static_cast<double>(params.depth) * 0.01, 0.0, 1.0) * 4.5;
    const float  mix     = std::clamp(params.mix * 0.01f, 0.0f, 1.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right != nullptr ? right[i] : inL;

        bufL[static_cast<size_t>(writeIdx)] = inL;
        bufR[static_cast<size_t>(writeIdx)] = inR;

        const double modL = std::sin(kTwoPi * lfoPhase);
        const double modR = std::cos(kTwoPi * lfoPhase);

        float wetL = 0.0f;
        float wetR = 0.0f;

        if (params.type == 1) // Tri-Chorus (3-phase 0 / 120 / 240 deg)
        {
            const double mod2 = std::sin(kTwoPi * lfoPhase + 2.0943951);
            const double mod3 = std::sin(kTwoPi * lfoPhase + 4.1887902);
            const double d1   = (baseMs + depthMs * (0.5 + 0.5 * modL)) * 0.001 * sampleRateHz;
            const double d2   = (baseMs + depthMs * (0.5 + 0.5 * mod2)) * 0.001 * sampleRateHz;
            const double d3   = (baseMs + depthMs * (0.5 + 0.5 * mod3)) * 0.001 * sampleRateHz;
            wetL = 0.55f * readHermite(bufL, writeIdx, d1, cap) + 0.45f * readHermite(bufL, writeIdx, d2, cap);
            wetR = 0.55f * readHermite(bufR, writeIdx, d2, cap) + 0.45f * readHermite(bufR, writeIdx, d3, cap);
        }
        else if (params.type == 2) // Dimension (wide spatial cross-blend)
        {
            const double dL = (baseMs + depthMs * 0.55 * (0.5 + 0.5 * modL)) * 0.001 * sampleRateHz;
            const double dR = (baseMs + depthMs * 0.55 * (0.5 - 0.5 * modL)) * 0.001 * sampleRateHz;
            const float cL  = readHermite(bufL, writeIdx, dL, cap);
            const float cR  = readHermite(bufR, writeIdx, dR, cap);
            wetL = 0.75f * cL - 0.35f * cR;
            wetR = 0.75f * cR - 0.35f * cL;
        }
        else // 0: BBD Analog
        {
            const double dL = (baseMs + depthMs * (0.5 + 0.5 * modL)) * 0.001 * sampleRateHz;
            const double dR = (baseMs + depthMs * (0.5 + 0.5 * modR)) * 0.001 * sampleRateHz;
            wetL = bbdToneLp[0].processSample(readHermite(bufL, writeIdx, dL, cap));
            wetR = bbdToneLp[1].processSample(readHermite(bufR, writeIdx, dR, cap));
        }

        left[i] = inL * (1.0f - mix * 0.5f) + wetL * mix;
        if (right != nullptr)
            right[i] = inR * (1.0f - mix * 0.5f) + wetR * mix;

        writeIdx = (writeIdx + 1) % cap;
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0)
            lfoPhase -= 1.0;
    }
}

} // namespace godeye
