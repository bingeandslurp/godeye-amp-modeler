#pragma once

#include "NAM/dsp.h"
#include "dsp/PolyphaseResampler.h"

#include <atomic>
#include <cstdint>
#include <juce_core/juce_core.h>
#include <memory>

namespace godeye
{

class AmpBlock;

struct NamModelInstance
{
    std::unique_ptr<nam::DSP> dsp;
    NamRateBridge             rateBridge;
    double expectedSampleRate = 48000.0;
    double idleDcOffset       = 0.0;
    float  inputCalDb         = 0.0f;
    float  outputCalDb        = 0.0f;
    juce::String modelName;
    juce::String architecture;
    juce::String filePath;
    std::int64_t fileSizeBytes = 0;
};

struct NamLoadStatus
{
    enum class State
    {
        None = 0,
        Loading,
        Loaded,
        Failed
    };

    State        state = State::None;
    juce::String modelName;
    juce::String architecture;
    double       sampleRate    = 48000.0;
    std::int64_t fileSizeBytes = 0;
    juce::String message;
};

/**
 * Dedicated background loader thread for .nam models.
 * Handles 16 MB size cap, JSON/DSP try-catch validation, Reset/prewarm,
 * metadata level calibration, and safely retiring old models off the audio thread.
 */
class AssetLoaderThread final : private juce::Thread
{
public:
    static constexpr std::int64_t kMaxNamFileBytes = 16LL * 1024LL * 1024LL;
    static constexpr int          kMaxNamChunkSize = 128;

    explicit AssetLoaderThread(AmpBlock& targetAmpBlock);
    ~AssetLoaderThread() override;

    /** Queues an asynchronous load from disk on the background thread. */
    void requestLoadNam(const juce::File& file, float interfaceFullScaleDbu = 12.0f);

    /** Synchronous helpers used internally by run() and deterministic tests. */
    bool loadNamFileNow(const juce::File& file, float interfaceFullScaleDbu = 12.0f);
    bool loadNamMemoryNow(const void* data, size_t sizeBytes, const juce::String& displayName, float interfaceFullScaleDbu = 12.0f);

    /** Drains retired NamModelInstance pointers pushed by the audio thread. */
    void drainRetireQueue();

    NamLoadStatus getStatus() const;

private:
    void run() override;

    bool loadNamJsonString(const std::string& rawContent,
                           const juce::String& displayName,
                           const juce::String& sourcePath,
                           std::int64_t fileSize,
                           float interfaceFullScaleDbu);

    AmpBlock& ampBlock;

    juce::CriticalSection requestLock;
    juce::File            pendingFile;
    float                 pendingInterfaceDbu = 12.0f;
    std::atomic<bool>     hasPendingRequest { false };

    mutable juce::CriticalSection statusLock;
    NamLoadStatus                 status {};
};

} // namespace godeye
