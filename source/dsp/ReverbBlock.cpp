#include "dsp/ReverbBlock.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

// Prime delay lengths at 48 kHz (~29 ms, 37 ms, 43 ms, 53 ms)
constexpr int kBaseFdnSamples48k[4] = { 1399, 1777, 2069, 2543 };

} // namespace

void ReverbBlock::prepare(double sampleRate)
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    const double scale = sampleRateHz / 48000.0;

    const int preMax = static_cast<int>(std::ceil(0.250 * sampleRateHz)) + 16;
    preDelayL.assign(static_cast<size_t>(preMax), 0.0f);
    preDelayR.assign(static_cast<size_t>(preMax), 0.0f);

    const int earlyMax = static_cast<int>(std::ceil(0.100 * sampleRateHz)) + 16;
    earlyBufL.assign(static_cast<size_t>(earlyMax), 0.0f);
    earlyBufR.assign(static_cast<size_t>(earlyMax), 0.0f);

    for (int i = 0; i < kNumFdnLines; ++i)
    {
        const int maxLen = static_cast<int>(std::ceil(static_cast<double>(kBaseFdnSamples48k[i]) * scale * 1.6)) + 16;
        fdnLines[static_cast<size_t>(i)].assign(static_cast<size_t>(maxLen), 0.0f);
        fdnLengths[static_cast<size_t>(i)] = std::max(64, static_cast<int>(std::round(kBaseFdnSamples48k[i] * scale)));
    }

    lastTone = -1.0f;
    reset();
}

void ReverbBlock::reset() noexcept
{
    std::fill(preDelayL.begin(), preDelayL.end(), 0.0f);
    std::fill(preDelayR.begin(), preDelayR.end(), 0.0f);
    std::fill(earlyBufL.begin(), earlyBufL.end(), 0.0f);
    std::fill(earlyBufR.begin(), earlyBufR.end(), 0.0f);
    preDelayWriteIdx = 0;
    earlyWriteIdx    = 0;

    for (int i = 0; i < kNumFdnLines; ++i)
    {
        std::fill(fdnLines[static_cast<size_t>(i)].begin(), fdnLines[static_cast<size_t>(i)].end(), 0.0f);
        fdnWriteIdx[static_cast<size_t>(i)]  = 0;
        fdnDampState[static_cast<size_t>(i)] = 0.0f;
    }

    for (auto& lp : outputToneLp)
        lp.reset();
}

void ReverbBlock::process(float* left, float* right, int numSamples, const ReverbParams& params) noexcept
{
    if (params.bypass || numSamples <= 0 || left == nullptr || preDelayL.empty())
        return;

    if (std::abs(params.tone - lastTone) > 0.01f)
    {
        const double norm  = std::clamp(static_cast<double>(params.tone) / 10.0, 0.0, 1.0);
        const double cutHz = 1600.0 * std::pow(14000.0 / 1600.0, norm);
        for (auto& lp : outputToneLp)
            lp.setLowPass(sampleRateHz, cutHz, 0.7071);
        lastTone = params.tone;
    }

    const int preCap   = static_cast<int>(preDelayL.size());
    const int earlyCap = static_cast<int>(earlyBufL.size());
    const int preDelaySamples = std::clamp(
        static_cast<int>(std::round(params.predelayMs * 0.001 * sampleRateHz)),
        0,
        preCap - 4);

    // Type scaling: Plate (tight/bright), Hall (large), Room (compact/early-heavy), Cathedral (expansive)
    float typeSizeScale = 1.0f;
    float earlyGain     = 0.35f;
    if (params.type == 1)      { typeSizeScale = 1.35f; earlyGain = 0.25f; }
    else if (params.type == 2) { typeSizeScale = 0.65f; earlyGain = 0.55f; }
    else if (params.type == 3) { typeSizeScale = 1.55f; earlyGain = 0.20f; }

    const float sizeScale = (0.55f + 0.65f * std::clamp(params.sizePct * 0.01f, 0.0f, 1.0f)) * typeSizeScale;
    const double scale    = sampleRateHz / 48000.0;

    std::array<int, kNumFdnLines> activeLens {};
    for (int k = 0; k < kNumFdnLines; ++k)
    {
        const int cap = static_cast<int>(fdnLines[static_cast<size_t>(k)].size());
        const int len = static_cast<int>(std::round(static_cast<double>(kBaseFdnSamples48k[k]) * scale * sizeScale));
        activeLens[static_cast<size_t>(k)] = std::clamp(len, 64, cap - 2);
    }

    const float decaySec = std::clamp(params.decayS, 0.2f, 10.0f);
    std::array<float, kNumFdnLines> lineGains {};
    for (int k = 0; k < kNumFdnLines; ++k)
    {
        // RT60 gain g = 10^(-3 * L / (Fs * RT60))
        const double delaySec = static_cast<double>(activeLens[static_cast<size_t>(k)]) / sampleRateHz;
        lineGains[static_cast<size_t>(k)] = static_cast<float>(std::pow(10.0, -3.0 * delaySec / decaySec));
    }

    const float damp = std::clamp(params.dampPct * 0.01f, 0.0f, 0.92f) * 0.78f;
    const float mix  = std::clamp(params.mixPct * 0.01f, 0.0f, 1.0f);

    // 4 early-reflection taps
    const int er1 = std::min(earlyCap - 2, std::max(1, static_cast<int>(0.0041 * sampleRateHz * sizeScale)));
    const int er2 = std::min(earlyCap - 2, std::max(2, static_cast<int>(0.0113 * sampleRateHz * sizeScale)));
    const int er3 = std::min(earlyCap - 2, std::max(3, static_cast<int>(0.0187 * sampleRateHz * sizeScale)));
    const int er4 = std::min(earlyCap - 2, std::max(4, static_cast<int>(0.0271 * sampleRateHz * sizeScale)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right != nullptr ? right[i] : inL;

        preDelayL[static_cast<size_t>(preDelayWriteIdx)] = inL;
        preDelayR[static_cast<size_t>(preDelayWriteIdx)] = inR;

        const int pdRead = (preDelayWriteIdx - preDelaySamples + preCap) % preCap;
        const float pL   = preDelayL[static_cast<size_t>(pdRead)];
        const float pR   = preDelayR[static_cast<size_t>(pdRead)];
        preDelayWriteIdx = (preDelayWriteIdx + 1) % preCap;

        earlyBufL[static_cast<size_t>(earlyWriteIdx)] = pL;
        earlyBufR[static_cast<size_t>(earlyWriteIdx)] = pR;

        const float eL = 0.45f * earlyBufL[static_cast<size_t>((earlyWriteIdx - er1 + earlyCap) % earlyCap)]
                       - 0.30f * earlyBufR[static_cast<size_t>((earlyWriteIdx - er2 + earlyCap) % earlyCap)]
                       + 0.20f * earlyBufL[static_cast<size_t>((earlyWriteIdx - er3 + earlyCap) % earlyCap)]
                       - 0.15f * earlyBufR[static_cast<size_t>((earlyWriteIdx - er4 + earlyCap) % earlyCap)];

        const float eR = 0.45f * earlyBufR[static_cast<size_t>((earlyWriteIdx - er1 + earlyCap) % earlyCap)]
                       - 0.30f * earlyBufL[static_cast<size_t>((earlyWriteIdx - er2 + earlyCap) % earlyCap)]
                       + 0.20f * earlyBufR[static_cast<size_t>((earlyWriteIdx - er3 + earlyCap) % earlyCap)]
                       - 0.15f * earlyBufL[static_cast<size_t>((earlyWriteIdx - er4 + earlyCap) % earlyCap)];

        earlyWriteIdx = (earlyWriteIdx + 1) % earlyCap;

        // Read 4 FDN delay lines + apply 1-pole HF damping
        std::array<float, kNumFdnLines> r {};
        for (int k = 0; k < kNumFdnLines; ++k)
        {
            const auto& line = fdnLines[static_cast<size_t>(k)];
            const int   cap  = static_cast<int>(line.size());
            const int   rd   = (fdnWriteIdx[static_cast<size_t>(k)] - activeLens[static_cast<size_t>(k)] + cap) % cap;
            const float raw  = line[static_cast<size_t>(rd)] * lineGains[static_cast<size_t>(k)];
            fdnDampState[static_cast<size_t>(k)] = raw * (1.0f - damp) + fdnDampState[static_cast<size_t>(k)] * damp;
            r[static_cast<size_t>(k)] = fdnDampState[static_cast<size_t>(k)];
        }

        // 4x4 Hadamard orthogonal feedback mixing (norm = 0.5)
        const float h0 = 0.5f * ( r[0] + r[1] + r[2] + r[3]);
        const float h1 = 0.5f * ( r[0] - r[1] + r[2] - r[3]);
        const float h2 = 0.5f * ( r[0] + r[1] - r[2] - r[3]);
        const float h3 = 0.5f * ( r[0] - r[1] - r[2] + r[3]);

        const float driveInL = 0.5f * (pL + eL);
        const float driveInR = 0.5f * (pR + eR);
        const float inputs[4] = { driveInL, driveInR, driveInL * 0.7f - driveInR * 0.3f, driveInR * 0.7f - driveInL * 0.3f };
        const float mixed[4]  = { h0, h1, h2, h3 };

        for (int k = 0; k < kNumFdnLines; ++k)
        {
            auto& line = fdnLines[static_cast<size_t>(k)];
            const int cap = static_cast<int>(line.size());
            line[static_cast<size_t>(fdnWriteIdx[static_cast<size_t>(k)])] = mixed[k] + inputs[k];
            fdnWriteIdx[static_cast<size_t>(k)] = (fdnWriteIdx[static_cast<size_t>(k)] + 1) % cap;
        }

        const float tailL = 0.5f * (r[0] + r[2]);
        const float tailR = 0.5f * (r[1] + r[3]);

        const float wetL = outputToneLp[0].processSample(tailL + earlyGain * eL);
        const float wetR = outputToneLp[1].processSample(tailR + earlyGain * eR);

        left[i] = inL + wetL * mix;
        if (right != nullptr)
            right[i] = inR + wetR * mix;
    }
}

} // namespace godeye
