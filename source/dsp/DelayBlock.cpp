#include "dsp/DelayBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr double kTwoPi = 6.28318530717958647692;

// Division multipliers in quarter-note beats: 1/1, 1/2, 1/4, 1/4d, 1/4t, 1/8, 1/8d, 1/8t, 1/16
constexpr double kDivBeats[9] = { 4.0, 2.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25 };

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

void DelayBlock::prepare(double sampleRate)
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int maxSamples = static_cast<int>(std::ceil(2.2 * sampleRateHz)) + 16;
    bufL.assign(static_cast<size_t>(maxSamples), 0.0f);
    bufR.assign(static_cast<size_t>(maxSamples), 0.0f);

    duckAttackCoeff  = static_cast<float>(std::exp(-1.0 / (0.008 * sampleRateHz)));
    duckReleaseCoeff = static_cast<float>(std::exp(-1.0 / (0.220 * sampleRateHz)));

    lastTone = -1.0f;
    lastType = -1;
    reset();
}

void DelayBlock::reset() noexcept
{
    std::fill(bufL.begin(), bufL.end(), 0.0f);
    std::fill(bufR.begin(), bufR.end(), 0.0f);
    writeIdx            = 0;
    currentDelaySamples = 0.380 * sampleRateHz;
    lfoPhase            = 0.0;
    duckEnv             = 0.0f;
    for (auto& lp : feedbackLp)
        lp.reset();
}

void DelayBlock::process(float* left, float* right, int numSamples, const DelayParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || left == nullptr || bufL.empty())
        return;

    if (std::abs(params.tone - lastTone) > 0.01f || params.type != lastType)
    {
        const double norm   = std::clamp(static_cast<double>(params.tone) / 10.0, 0.0, 1.0);
        const double maxHz  = (params.type == 0 || params.type == 1) ? 18000.0 : 9500.0;
        const double minHz  = (params.type == 0 || params.type == 1) ? 3500.0 : 1100.0;
        const double cutHz  = minHz * std::pow(maxHz / minHz, norm);
        for (auto& lp : feedbackLp)
            lp.setLowPass(sampleRateHz, cutHz, 0.7071);
        lastTone = params.tone;
        lastType = params.type;
    }

    double targetMs = static_cast<double>(params.timeMs);
    if (params.sync && params.type != 0) // Manual mode always uses the explicit ms knob
    {
        const int    divIdx = std::clamp(params.divIndex, 0, 8);
        const double bpm    = std::clamp(params.bpm, 40.0, 300.0);
        targetMs            = (60000.0 / bpm) * kDivBeats[divIdx];
    }
    targetMs = std::clamp(targetMs, 20.0, 2000.0);

    const int    cap               = static_cast<int>(bufL.size());
    const double targetSamples     = std::clamp(targetMs * 0.001 * sampleRateHz, 4.0, static_cast<double>(cap - 16));
    const double timeSmoothCoeff   = std::exp(-1.0 / (0.045 * sampleRateHz));
    const float  feedback          = std::clamp(params.feedbackPct * 0.01f, 0.0f, 0.95f);
    const float  mix               = std::clamp(params.mixPct * 0.01f, 0.0f, 1.0f);
    const double modAmount         = (params.type == 0 || params.type == 1) ? 0.0 : std::clamp(static_cast<double>(params.modPct) * 0.01, 0.0, 1.0);
    const double modDepthSamples   = modAmount * 0.0025 * sampleRateHz;
    const double lfoInc            = 0.75 / sampleRateHz;
    const float  duckAmount        = std::clamp(params.duckPct * 0.01f, 0.0f, 1.0f);
    const bool   usePingPong       = params.pingPong || (params.type == 3);
    const bool   useAnalogSat      = (params.type == 2);

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right != nullptr ? right[i] : inL;

        currentDelaySamples = targetSamples + timeSmoothCoeff * (currentDelaySamples - targetSamples);

        const double mod = std::sin(kTwoPi * lfoPhase) * modDepthSamples;
        const double dL  = std::clamp(currentDelaySamples + mod, 2.0, static_cast<double>(cap - 6));
        const double dR  = std::clamp(currentDelaySamples - mod, 2.0, static_cast<double>(cap - 6));

        const float tapL = feedbackLp[0].processSample(readHermite(bufL, writeIdx, dL, cap));
        const float tapR = feedbackLp[1].processSample(readHermite(bufR, writeIdx, dR, cap));

        const float fbL = (useAnalogSat ? std::tanh(tapL * 0.9f) : tapL) * feedback;
        const float fbR = (useAnalogSat ? std::tanh(tapR * 0.9f) : tapR) * feedback;

        if (usePingPong)
        {
            const float monoSum = 0.5f * (inL + inR);
            bufL[static_cast<size_t>(writeIdx)] = monoSum + fbR;
            bufR[static_cast<size_t>(writeIdx)] = fbL;
        }
        else
        {
            bufL[static_cast<size_t>(writeIdx)] = inL + fbL;
            bufR[static_cast<size_t>(writeIdx)] = inR + fbR;
        }

        const float level     = std::max(std::abs(inL), std::abs(inR));
        const float dCoeff    = (level > duckEnv) ? duckAttackCoeff : duckReleaseCoeff;
        duckEnv               = level + dCoeff * (duckEnv - level);
        const float duckGain  = 1.0f / (1.0f + duckAmount * duckEnv * 6.0f);

        left[i] = inL + tapL * mix * duckGain;
        if (right != nullptr)
            right[i] = inR + tapR * mix * duckGain;

        writeIdx = (writeIdx + 1) % cap;
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0)
            lfoPhase -= 1.0;
    }
}

} // namespace godeye
