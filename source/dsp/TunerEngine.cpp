#include "dsp/TunerEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace godeye
{

TunerEngine::TunerEngine()
    : juce::Thread("GodEyeTuner")
{
    analysisWindow.fill(0.0f);
    startThread(juce::Thread::Priority::low);
}

TunerEngine::~TunerEngine()
{
    active.store(false, std::memory_order_relaxed);
    signalThreadShouldExit();
    notify();
    stopThread(2000);
}

void TunerEngine::prepare(double sampleRate) noexcept
{
    sampleRateHz.store(sampleRate > 0.0 ? sampleRate : 48000.0, std::memory_order_relaxed);
    fifo.reset();
    windowWritePos = 0;
    analysisWindow.fill(0.0f);
    outHasSignal.store(false, std::memory_order_relaxed);
}

void TunerEngine::setActive(bool shouldRun) noexcept
{
    const bool prev = active.exchange(shouldRun, std::memory_order_relaxed);
    if (shouldRun && ! prev)
        notify();
}

void TunerEngine::pushSamples(const float* monoSamples, int numSamples) noexcept
{
    if (! active.load(std::memory_order_relaxed) || monoSamples == nullptr || numSamples <= 0)
        return;

    const int freeSpace = fifo.getFreeSpace();
    const int toWrite   = std::min(numSamples, freeSpace);
    if (toWrite <= 0)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo.prepareToWrite(toWrite, start1, size1, start2, size2);

    if (size1 > 0)
        std::copy(monoSamples, monoSamples + size1, ring.data() + start1);
    if (size2 > 0)
        std::copy(monoSamples + size1, monoSamples + size1 + size2, ring.data() + start2);

    fifo.finishedWrite(size1 + size2);
}

float TunerEngine::detectPitchYin(const float* samples, int numSamples, double sampleRate) noexcept
{
    if (samples == nullptr || numSamples < 512 || sampleRate <= 0.0)
        return 0.0f;

    // Check RMS energy floor (-55 dBFS) so silence doesn't trigger spurious pitch readings
    double sumSq = 0.0;
    for (int i = 0; i < numSamples; ++i)
        sumSq += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
    const double rms = std::sqrt(sumSq / static_cast<double>(numSamples));
    if (rms < 0.0018)
        return 0.0f;

    const int halfN  = numSamples / 2;
    const int minLag = std::max(8, static_cast<int>(std::floor(sampleRate / 1400.0))); // ~1400 Hz max (above E6)
    const int maxLag = std::min(halfN - 2, static_cast<int>(std::ceil(sampleRate / 55.0))); // ~55 Hz min (drop A1)
    if (maxLag <= minLag + 2)
        return 0.0f;

    // Pre-sized stack array for halfN <= 1024 (kWindowSize = 2048 -> halfN = 1024)
    std::array<float, 1024> cmndf {};
    cmndf[0] = 1.0f;

    double runningSum = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double diffSum = 0.0;
        for (int j = 0; j < halfN; ++j)
        {
            const double d = static_cast<double>(samples[j]) - static_cast<double>(samples[j + tau]);
            diffSum += d * d;
        }
        runningSum += diffSum;
        cmndf[static_cast<size_t>(tau)] = runningSum > 1e-12
                                              ? static_cast<float>(diffSum * static_cast<double>(tau) / runningSum)
                                              : 1.0f;
    }

    constexpr float kYinThreshold = 0.15f;
    int bestTau = -1;
    for (int tau = minLag; tau <= maxLag; ++tau)
    {
        if (cmndf[static_cast<size_t>(tau)] < kYinThreshold)
        {
            while (tau + 1 <= maxLag && cmndf[static_cast<size_t>(tau + 1)] < cmndf[static_cast<size_t>(tau)])
                ++tau;
            bestTau = tau;
            break;
        }
    }

    if (bestTau < 0)
    {
        float minVal = 1.0f;
        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            if (cmndf[static_cast<size_t>(tau)] < minVal)
            {
                minVal  = cmndf[static_cast<size_t>(tau)];
                bestTau = tau;
            }
        }
        if (minVal > 0.35f)
            return 0.0f;
    }

    if (bestTau <= 1 || bestTau >= maxLag)
        return 0.0f;

    // Parabolic interpolation around bestTau (vertex of parabola through (-1,s0), (0,s1), (1,s2))
    const float s0    = cmndf[static_cast<size_t>(bestTau - 1)];
    const float s1    = cmndf[static_cast<size_t>(bestTau)];
    const float s2    = cmndf[static_cast<size_t>(bestTau + 1)];
    const float denom = 2.0f * (s0 + s2 - 2.0f * s1);
    const float shift = std::abs(denom) > 1e-9f ? std::clamp((s0 - s2) / denom, -0.5f, 0.5f) : 0.0f;

    const double refinedTau = static_cast<double>(bestTau) + static_cast<double>(shift);
    return refinedTau > 1.0 ? static_cast<float>(sampleRate / refinedTau) : 0.0f;
}

void TunerEngine::run()
{
    while (! threadShouldExit())
    {
        if (! active.load(std::memory_order_relaxed))
        {
            outHasSignal.store(false, std::memory_order_relaxed);
            wait(100);
            continue;
        }

        const int available = fifo.getNumReady();
        if (available > 0)
        {
            int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
            fifo.prepareToRead(available, start1, size1, start2, size2);

            auto pushChunk = [this](const float* src, int count)
            {
                for (int i = 0; i < count; ++i)
                {
                    analysisWindow[static_cast<size_t>(windowWritePos)] = src[i];
                    windowWritePos = (windowWritePos + 1) % kWindowSize;
                }
            };

            if (size1 > 0)
                pushChunk(ring.data() + start1, size1);
            if (size2 > 0)
                pushChunk(ring.data() + start2, size2);

            fifo.finishedRead(size1 + size2);

            // Unwrap circular analysisWindow into linear order on stack
            std::array<float, kWindowSize> linear {};
            for (int i = 0; i < kWindowSize; ++i)
                linear[static_cast<size_t>(i)] = analysisWindow[static_cast<size_t>((windowWritePos + i) % kWindowSize)];

            const double sr = sampleRateHz.load(std::memory_order_relaxed);
            const float hz  = detectPitchYin(linear.data(), kWindowSize, sr);

            if (hz > 50.0f && hz < 1500.0f)
            {
                const float ref      = std::clamp(referenceHz.load(std::memory_order_relaxed), 430.0f, 450.0f);
                const float midiF    = 69.0f + 12.0f * std::log2(hz / ref);
                const int   nearest  = static_cast<int>(std::round(midiF));
                const float centsVal = (midiF - static_cast<float>(nearest)) * 100.0f;

                outDetectedHz.store(hz, std::memory_order_relaxed);
                outMidiNote.store(nearest, std::memory_order_relaxed);
                outCents.store(centsVal, std::memory_order_relaxed);
                outHasSignal.store(true, std::memory_order_relaxed);
            }
            else
            {
                outHasSignal.store(false, std::memory_order_relaxed);
            }
        }

        wait(25); // ~40 Hz update
    }
}

TunerReading TunerEngine::getReading() const noexcept
{
    TunerReading r;
    r.hasSignal  = outHasSignal.load(std::memory_order_relaxed);
    r.detectedHz = outDetectedHz.load(std::memory_order_relaxed);
    r.cents      = outCents.load(std::memory_order_relaxed);
    r.midiNote   = outMidiNote.load(std::memory_order_relaxed);
    return r;
}

} // namespace godeye
