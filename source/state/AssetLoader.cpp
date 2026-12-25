#include "state/AssetLoader.h"
#include "dsp/AmpBlock.h"

#include "NAM/get_dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <fstream>
#include <string>

namespace godeye
{

AssetLoaderThread::AssetLoaderThread(AmpBlock& targetAmpBlock)
    : juce::Thread("GodEyeAssetLoader"),
      ampBlock(targetAmpBlock)
{
    startThread(juce::Thread::Priority::normal);
}

AssetLoaderThread::~AssetLoaderThread()
{
    signalThreadShouldExit();
    notify();
    stopThread(3000);
    drainRetireQueue();
}

void AssetLoaderThread::requestLoadNam(const juce::File& file, float interfaceFullScaleDbu)
{
    {
        const juce::ScopedLock sl(requestLock);
        pendingFile         = file;
        pendingInterfaceDbu = interfaceFullScaleDbu;
    }

    {
        const juce::ScopedLock sl(statusLock);
        status.state     = NamLoadStatus::State::Loading;
        status.modelName = file.getFileNameWithoutExtension();
        status.message   = "Loading " + file.getFileName() + "...";
    }

    hasPendingRequest.store(true, std::memory_order_release);
    notify();
}

bool AssetLoaderThread::loadNamJsonString(const std::string& rawContent,
                                          const juce::String& displayName,
                                          const juce::String& sourcePath,
                                          std::int64_t fileSize,
                                          float interfaceFullScaleDbu)
{
    auto setFailed = [this, &displayName](const juce::String& reason)
    {
        const juce::ScopedLock sl(statusLock);
        status.state     = NamLoadStatus::State::Failed;
        status.modelName = displayName;
        status.message   = reason;
    };

    try
    {
        // Strip optional UTF-8 BOM
        size_t offset = 0;
        if (rawContent.size() >= 3
            && static_cast<unsigned char>(rawContent[0]) == 0xEF
            && static_cast<unsigned char>(rawContent[1]) == 0xBB
            && static_cast<unsigned char>(rawContent[2]) == 0xBF)
        {
            offset = 3;
        }

        const nlohmann::json jsonObj = nlohmann::json::parse(rawContent.begin() + static_cast<std::ptrdiff_t>(offset),
                                                             rawContent.end());
        nam::dspData returnedConfig;
        auto dsp = nam::get_dsp(jsonObj, returnedConfig, nam::DspLoadOptions { false });

        if (dsp == nullptr)
        {
            setFailed("NAM core returned null DSP instance.");
            return false;
        }

        double modelRate = dsp->GetExpectedSampleRate();
        if (modelRate <= 0.0)
            modelRate = 48000.0;

        dsp->SetPrewarmOnReset(true);
        dsp->Reset(modelRate, kMaxNamChunkSize);

        std::array<NAM_SAMPLE, kMaxNamChunkSize> zeroIn {};
        std::array<NAM_SAMPLE, kMaxNamChunkSize> zeroOut {};
        NAM_SAMPLE* inPtr  = zeroIn.data();
        NAM_SAMPLE* outPtr = zeroOut.data();
        for (int pass = 0; pass < 8; ++pass)
            dsp->process(&inPtr, &outPtr, kMaxNamChunkSize);

        // Measure steady-state idle DC offset (e.g. LSTM bias output at 0 input) so swapping or idling is pop/noise-free
        double dcSum = 0.0;
        constexpr int kTailSamples = 32;
        for (int i = kMaxNamChunkSize - kTailSamples; i < kMaxNamChunkSize; ++i)
            dcSum += static_cast<double>(zeroOut[static_cast<size_t>(i)]);
        const double measuredIdleDc = std::isfinite(dcSum) ? (dcSum / static_cast<double>(kTailSamples)) : 0.0;

        float inputCalDb  = 0.0f;
        float outputCalDb = 0.0f;
        if (dsp->HasInputLevel())
        {
            inputCalDb = std::clamp(
                interfaceFullScaleDbu - static_cast<float>(dsp->GetInputLevel()),
                -24.0f, 24.0f);
        }

        if (dsp->HasOutputLevel())
        {
            outputCalDb = std::clamp(
                static_cast<float>(dsp->GetOutputLevel()) - interfaceFullScaleDbu,
                -24.0f, 24.0f);
        }
        else if (dsp->HasLoudness())
        {
            outputCalDb = std::clamp(
                -18.0f - static_cast<float>(dsp->GetLoudness()),
                -24.0f, 24.0f);
        }

        auto instance = std::make_unique<NamModelInstance>();
        instance->dsp                = std::move(dsp);
        instance->expectedSampleRate = modelRate;
        instance->idleDcOffset       = measuredIdleDc;
        instance->inputCalDb         = inputCalDb;
        instance->outputCalDb        = outputCalDb;
        instance->modelName          = displayName;
        instance->architecture       = juce::String(returnedConfig.architecture);
        instance->filePath           = sourcePath;
        instance->fileSizeBytes      = fileSize;
        instance->rateBridge.prepare(ampBlock.getHostSampleRate(),
                                     modelRate,
                                     ampBlock.getMaxHostBlockSize());

        {
            const juce::ScopedLock sl(statusLock);
            status.state         = NamLoadStatus::State::Loaded;
            status.modelName     = instance->modelName;
            status.architecture  = instance->architecture;
            status.sampleRate    = modelRate;
            status.fileSizeBytes = fileSize;
            status.message       = "Loaded " + displayName;
        }

        ampBlock.publishPendingModel(std::move(instance));
        return true;
    }
    catch (const std::exception& e)
    {
        setFailed(juce::String("Invalid .nam file: ") + e.what());
        return false;
    }
    catch (...)
    {
        setFailed("Unknown error while loading .nam file.");
        return false;
    }
}

bool AssetLoaderThread::loadNamFileNow(const juce::File& file, float interfaceFullScaleDbu)
{
    auto setFailed = [this, &file](const juce::String& reason)
    {
        const juce::ScopedLock sl(statusLock);
        status.state     = NamLoadStatus::State::Failed;
        status.modelName = file.getFileNameWithoutExtension();
        status.message   = reason;
    };

    if (! file.existsAsFile())
    {
        setFailed("Capture file not found: " + file.getFileName());
        return false;
    }

    const std::int64_t fileSize = file.getSize();
    if (fileSize <= 0 || fileSize > kMaxNamFileBytes)
    {
        setFailed("Invalid capture size (" + juce::String(fileSize) + " bytes; limit 16 MB).");
        return false;
    }

    std::ifstream ifs(file.getFullPathName().toStdString(), std::ios::binary);
    if (! ifs.is_open())
    {
        setFailed("Unable to open capture file: " + file.getFileName());
        return false;
    }

    std::string content(static_cast<size_t>(fileSize), '\0');
    if (! ifs.read(content.data(), fileSize))
    {
        setFailed("Failed reading capture file: " + file.getFileName());
        return false;
    }

    return loadNamJsonString(content,
                             file.getFileNameWithoutExtension(),
                             file.getFullPathName(),
                             fileSize,
                             interfaceFullScaleDbu);
}

bool AssetLoaderThread::loadNamMemoryNow(const void* data,
                                         size_t sizeBytes,
                                         const juce::String& displayName,
                                         float interfaceFullScaleDbu)
{
    if (data == nullptr || sizeBytes == 0 || static_cast<std::int64_t>(sizeBytes) > kMaxNamFileBytes)
        return false;

    std::string content(static_cast<const char*>(data), sizeBytes);
    return loadNamJsonString(content,
                             displayName,
                             "bundled://" + displayName,
                             static_cast<std::int64_t>(sizeBytes),
                             interfaceFullScaleDbu);
}

void AssetLoaderThread::drainRetireQueue()
{
    ampBlock.drainRetiredModels();
}

NamLoadStatus AssetLoaderThread::getStatus() const
{
    const juce::ScopedLock sl(statusLock);
    return status;
}

void AssetLoaderThread::run()
{
    while (! threadShouldExit())
    {
        if (hasPendingRequest.exchange(false, std::memory_order_acquire))
        {
            juce::File fileToLoad;
            float      dbu = 12.0f;
            {
                const juce::ScopedLock sl(requestLock);
                fileToLoad = pendingFile;
                dbu        = pendingInterfaceDbu;
            }
            loadNamFileNow(fileToLoad, dbu);
        }

        drainRetireQueue();
        wait(50);
    }
}

} // namespace godeye
