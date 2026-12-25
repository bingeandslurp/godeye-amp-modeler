#pragma once

#include <array>
#include <atomic>
#include <juce_core/juce_core.h>

namespace godeye
{

struct TunerReading
{
    bool  hasSignal  = false;
    float detectedHz = 0.0f;
    float cents      = 0.0f; // -50..+50
    int   midiNote   = -1;
};

/**
 * Chromatic guitar tuner using a lock-free SPSC ring buffer (audio thread)
 * and YIN pitch detection on a dedicated background thread (~40 Hz when active).
 */
class TunerEngine final : private juce::Thread
{
public:
    static constexpr int kRingCapacity = 8192;
    static constexpr int kWindowSize   = 2048;

    TunerEngine();
    ~TunerEngine() override;

    void prepare(double sampleRate) noexcept;
    void setActive(bool shouldRun) noexcept;
    void setReferenceHz(float refA4Hz) noexcept { referenceHz.store(refA4Hz, std::memory_order_relaxed); }

    /** Called on the audio thread: zero-allocation, wait-free push into SPSC ring buffer. */
    void pushSamples(const float* monoSamples, int numSamples) noexcept;

    /** Runs YIN immediately on the provided window (for deterministic unit tests). */
    static float detectPitchYin(const float* samples, int numSamples, double sampleRate) noexcept;

    TunerReading getReading() const noexcept;

private:
    void run() override;

    juce::AbstractFifo fifo { kRingCapacity };
    std::array<float, kRingCapacity> ring {};
    std::array<float, kWindowSize>   analysisWindow {};
    int windowWritePos = 0;

    std::atomic<double> sampleRateHz { 48000.0 };
    std::atomic<float>  referenceHz  { 440.0f };
    std::atomic<bool>   active       { false };

    std::atomic<bool>  outHasSignal  { false };
    std::atomic<float> outDetectedHz { 0.0f };
    std::atomic<float> outCents      { 0.0f };
    std::atomic<int>   outMidiNote   { -1 };
};

} // namespace godeye
