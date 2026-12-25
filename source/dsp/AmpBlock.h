#pragma once

#include "dsp/BiquadFilter.h"
#include "state/AssetLoader.h"

#include <array>
#include <atomic>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <memory>

namespace godeye
{

struct AmpParams
{
    bool  bypass   = false;
    int   mode     = 0;     // 0 = NAM (falls back to Tube until loaded), 1 = GodEye Tube DSP
    int   voicing  = 3;     // 0 = Clean Studio, 1 = Crunch Plexi, 2 = Tight Rhythm, 3 = Cathedral Lead
    float trimDb   = 1.5f;  // -12..+12 dB
    float gain     = 6.8f;  // 0..10
    float bass     = 5.5f;  // 0..10
    float mid      = 4.2f;  // 0..10
    float treble   = 6.2f;  // 0..10
    float presence = 5.0f;  // 0..10
    float depth    = 3.8f;  // 0..10
    float master   = 6.0f;  // 0..10 (power stage saturation + sag depth)
    float outputDb = -4.5f; // -24..+12 dB
    bool  bright   = true;
    bool  tight    = true;
    bool  sag      = false;
    bool  deep     = false;
    int   osChoice = 1;     // 0 = 2x, 1 = 4x
};

/**
 * AmpBlock: hosts NeuralAmpModelerCore (Phase 4A), pre/post analog tone shaping (Phase 4B),
 * and the built-in GodEye Tube DSP fallback amp (Phase 4C).
 * All model swaps are lock-free on the audio thread with off-thread retirement.
 */
class AmpBlock
{
public:
    AmpBlock() = default;
    ~AmpBlock();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, const AmpParams& params) noexcept;

    int getLatencySamples(int mode, int osChoice, float master, bool bypassed) const noexcept;

    bool hasLoadedNamModel() const noexcept
    {
        return activeModelLoaded.load(std::memory_order_relaxed);
    }

    double getHostSampleRate() const noexcept
    {
        return hostSampleRateAtomic.load(std::memory_order_relaxed);
    }

    int getMaxHostBlockSize() const noexcept
    {
        return maxHostBlockAtomic.load(std::memory_order_relaxed);
    }

    /** Called by AssetLoaderThread off the audio thread. */
    void publishPendingModel(std::unique_ptr<NamModelInstance> newModel);

    /** Called by AssetLoaderThread (and destructor) to free retired models off the audio thread. */
    void drainRetiredModels();

    /** Clears active NAM model cleanly (e.g., on missing asset fallback) via pending null sentinel or off-thread. */
    void clearNamModel();

private:
    void pollPendingModel() noexcept;
    void retireModelOnAudioThread(NamModelInstance* model) noexcept;
    void updateToneStackFilters(const AmpParams& params) noexcept;
    void processNamCore(float* monoSamples, int numSamples, const AmpParams& params) noexcept;
    void processTubeDsp(float* monoSamples, int numSamples, const AmpParams& params) noexcept;
    void processPostPowerAndTone(float* monoSamples, int numSamples, const AmpParams& params, float extraOutDb) noexcept;

    double sampleRateHz     = 48000.0;
    int    maxBlockSamples  = 4096;

    std::atomic<double> hostSampleRateAtomic { 48000.0 };
    std::atomic<int>    maxHostBlockAtomic   { 4096 };

    // Lock-free model swap + retire queue (SPSC: Audio -> AssetLoaderThread)
    static constexpr int kRetireQueueCapacity = 32;
    NamModelInstance*                  activeModel  = nullptr; // owned exclusively by audio thread until retired
    std::atomic<NamModelInstance*>     pendingModel { nullptr };
    std::atomic<bool>                  clearRequested { false };
    std::atomic<bool>                  activeModelLoaded { false };
    std::atomic<int>                   activeNamLatency  { 0 };

    juce::AbstractFifo retireFifo { kRetireQueueCapacity };
    std::array<NamModelInstance*, kRetireQueueCapacity> retireSlots {};

    int swapFadeSamplesRemaining = 0;
    int swapFadeTotalSamples     = 240;

    // Pre-allocated NAM scratch buffers (never resized on audio thread)
    std::array<NAM_SAMPLE, AssetLoaderThread::kMaxNamChunkSize> namInScratch {};
    std::array<NAM_SAMPLE, AssetLoaderThread::kMaxNamChunkSize> namOutScratch {};

    std::unique_ptr<juce::dsp::Oversampling<float>> os2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> os4x;

    // Pre-amp input shaping
    BiquadFilter tightHpf;
    BiquadFilter brightShelf;

    // Inter-stage coupling filters inside tube preamp (at oversampled rate)
    BiquadFilter stage1CouplingHpf;
    BiquadFilter stage2CouplingHpf;
    BiquadFilter preampLp;

    // Post-amp FMV tone stack + power-amp presence/depth
    BiquadFilter bassShelf;
    BiquadFilter midPeak;
    BiquadFilter trebleShelf;
    BiquadFilter presenceShelf;
    BiquadFilter depthShelf;

    float sagEnvelope     = 0.0f;
    float sagAttackCoeff  = 0.99f;
    float sagReleaseCoeff = 0.9995f;

    float dcPrevIn  = 0.0f;
    float dcPrevOut = 0.0f;

    float lastBass     = -1.0f;
    float lastMid      = -1.0f;
    float lastTreble   = -1.0f;
    float lastPresence = -1.0f;
    float lastDepth    = -1.0f;
    bool  lastDeep     = false;
    int   lastOsChoice = -1;
};

} // namespace godeye
