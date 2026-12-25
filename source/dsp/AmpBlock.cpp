#include "dsp/AmpBlock.h"

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{
namespace
{

float sanitize(float x) noexcept
{
    if (! std::isfinite(x))
        return 0.0f;
    return std::clamp(x, -16.0f, 16.0f);
}

float triodeStage(float x, float drive, float bias) noexcept
{
    const float shifted = x * drive + bias;
    const float pos     = shifted >= 0.0f
                              ? std::tanh(shifted * 1.15f)
                              : std::tanh(shifted * 0.85f) / 0.85f;
    return pos - std::tanh(bias);
}

} // namespace

AmpBlock::~AmpBlock()
{
    if (auto* pending = pendingModel.exchange(nullptr, std::memory_order_acq_rel))
        delete pending;

    delete activeModel;
    activeModel = nullptr;

    drainRetiredModels();
}

void AmpBlock::prepare(double sampleRate, int maxBlockSize)
{
    sampleRateHz    = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlockSamples = std::max(64, maxBlockSize);

    hostSampleRateAtomic.store(sampleRateHz, std::memory_order_relaxed);
    maxHostBlockAtomic.store(maxBlockSamples, std::memory_order_relaxed);

    const size_t safeMaxBlock = static_cast<size_t>(maxBlockSamples);

    os2x = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
    os4x = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);

    os2x->initProcessing(safeMaxBlock);
    os4x->initProcessing(safeMaxBlock);

    tightHpf.setHighPass(sampleRateHz, 120.0, 0.7071);
    brightShelf.setHighShelf(sampleRateHz, 3200.0, 0.7071, 3.5);

    sagAttackCoeff  = static_cast<float>(std::exp(-1.0 / (0.008 * sampleRateHz)));
    sagReleaseCoeff = static_cast<float>(std::exp(-1.0 / (0.140 * sampleRateHz)));

    swapFadeTotalSamples = std::max(32, static_cast<int>(std::round(0.005 * sampleRateHz)));

    pollPendingModel();
    swapFadeSamplesRemaining = 0;

    if (activeModel != nullptr)
    {
        activeModel->rateBridge.prepare(sampleRateHz, activeModel->expectedSampleRate, maxBlockSamples);
        activeNamLatency.store(activeModel->rateBridge.getLatencySamples(), std::memory_order_relaxed);
    }

    lastBass = lastMid = lastTreble = lastPresence = lastDepth = -1.0f;
    lastOsChoice = -1;

    reset();
}

void AmpBlock::reset() noexcept
{
    if (os2x != nullptr)
        os2x->reset();
    if (os4x != nullptr)
        os4x->reset();

    if (activeModel != nullptr)
        activeModel->rateBridge.reset();

    tightHpf.reset();
    brightShelf.reset();
    stage1CouplingHpf.reset();
    stage2CouplingHpf.reset();
    preampLp.reset();
    bassShelf.reset();
    midPeak.reset();
    trebleShelf.reset();
    presenceShelf.reset();
    depthShelf.reset();

    sagEnvelope              = 0.0f;
    dcPrevIn                 = 0.0f;
    dcPrevOut                = 0.0f;
    swapFadeSamplesRemaining = 0;
}

void AmpBlock::publishPendingModel(std::unique_ptr<NamModelInstance> newModel)
{
    clearRequested.store(false, std::memory_order_relaxed);
    NamModelInstance* raw = newModel.release();
    if (auto* unconsumed = pendingModel.exchange(raw, std::memory_order_acq_rel))
        delete unconsumed;
}

void AmpBlock::clearNamModel()
{
    if (auto* unconsumed = pendingModel.exchange(nullptr, std::memory_order_acq_rel))
        delete unconsumed;
    clearRequested.store(true, std::memory_order_release);
}

void AmpBlock::retireModelOnAudioThread(NamModelInstance* model) noexcept
{
    if (model == nullptr)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    retireFifo.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        retireSlots[static_cast<size_t>(start1)] = model;
        retireFifo.finishedWrite(1);
    }
    // Note: if retireFifo is full (32 rapid swaps without loader draining), we do not delete on audio thread.
}

void AmpBlock::drainRetiredModels()
{
    const int numReady = retireFifo.getNumReady();
    if (numReady <= 0)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    retireFifo.prepareToRead(numReady, start1, size1, start2, size2);

    for (int i = 0; i < size1; ++i)
    {
        delete retireSlots[static_cast<size_t>(start1 + i)];
        retireSlots[static_cast<size_t>(start1 + i)] = nullptr;
    }
    for (int i = 0; i < size2; ++i)
    {
        delete retireSlots[static_cast<size_t>(start2 + i)];
        retireSlots[static_cast<size_t>(start2 + i)] = nullptr;
    }

    retireFifo.finishedRead(size1 + size2);
}

void AmpBlock::pollPendingModel() noexcept
{
    if (clearRequested.exchange(false, std::memory_order_acquire))
    {
        if (activeModel != nullptr)
        {
            retireModelOnAudioThread(activeModel);
            activeModel = nullptr;
        }
        activeModelLoaded.store(false, std::memory_order_relaxed);
        activeNamLatency.store(0, std::memory_order_relaxed);
        swapFadeSamplesRemaining = swapFadeTotalSamples;
    }

    if (auto* next = pendingModel.exchange(nullptr, std::memory_order_acquire))
    {
        if (activeModel != nullptr)
            retireModelOnAudioThread(activeModel);

        activeModel = next;
        activeModelLoaded.store(true, std::memory_order_relaxed);
        activeNamLatency.store(activeModel->rateBridge.getLatencySamples(), std::memory_order_relaxed);
        swapFadeSamplesRemaining = swapFadeTotalSamples;
    }
}

int AmpBlock::getLatencySamples(int mode, int osChoice, float master, bool bypassed) const noexcept
{
    if (bypassed)
        return 0;

    const bool useNam = (mode == 0) && activeModelLoaded.load(std::memory_order_relaxed);
    if (useNam)
    {
        int lat = activeNamLatency.load(std::memory_order_relaxed);
        if (master > 0.001f && os2x != nullptr)
            lat += static_cast<int>(std::ceil(os2x->getLatencyInSamples()));
        return lat;
    }

    auto* os = (osChoice == 0) ? os2x.get() : os4x.get();
    if (os == nullptr)
        return 0;

    return static_cast<int>(std::ceil(os->getLatencyInSamples()));
}

void AmpBlock::updateToneStackFilters(const AmpParams& params) noexcept
{
    if (std::abs(params.bass - lastBass) > 0.005f)
    {
        const double db = (static_cast<double>(params.bass) - 5.0) * 1.8;
        bassShelf.setLowShelf(sampleRateHz, 110.0, 0.7071, db);
        lastBass = params.bass;
    }
    if (std::abs(params.mid - lastMid) > 0.005f)
    {
        const double db = (static_cast<double>(params.mid) - 5.0) * 2.0;
        midPeak.setPeak(sampleRateHz, 580.0, 0.9, db);
        lastMid = params.mid;
    }
    if (std::abs(params.treble - lastTreble) > 0.005f)
    {
        const double db = (static_cast<double>(params.treble) - 5.0) * 2.0;
        trebleShelf.setHighShelf(sampleRateHz, 2200.0, 0.7071, db);
        lastTreble = params.treble;
    }
    if (std::abs(params.presence - lastPresence) > 0.005f)
    {
        const double db = (static_cast<double>(params.presence) - 5.0) * 1.6;
        presenceShelf.setHighShelf(sampleRateHz, 3600.0, 0.7071, db);
        lastPresence = params.presence;
    }
    if (std::abs(params.depth - lastDepth) > 0.005f || params.deep != lastDeep)
    {
        const double deepBoost = params.deep ? 3.5 : 0.0;
        const double db        = (static_cast<double>(params.depth) - 5.0) * 1.4 + deepBoost;
        depthShelf.setLowShelf(sampleRateHz, 85.0, 0.85, db);
        lastDepth = params.depth;
        lastDeep  = params.deep;
    }
}

void AmpBlock::process(float* monoSamples, int numSamples, const AmpParams& params) noexcept
{
    pollPendingModel();

    if (params.bypass || numSamples <= 0 || monoSamples == nullptr)
        return;

    updateToneStackFilters(params);

    const bool useNam = (params.mode == 0) && (activeModel != nullptr) && (activeModel->dsp != nullptr);

    if (useNam)
    {
        processNamCore(monoSamples, numSamples, params);
        processPostPowerAndTone(monoSamples, numSamples, params, activeModel->outputCalDb);
    }
    else
    {
        processTubeDsp(monoSamples, numSamples, params);
        processPostPowerAndTone(monoSamples, numSamples, params, 0.0f);
    }

    if (swapFadeSamplesRemaining > 0)
    {
        for (int i = 0; i < numSamples && swapFadeSamplesRemaining > 0; ++i)
        {
            const int done = swapFadeTotalSamples - swapFadeSamplesRemaining;
            const float f  = static_cast<float>(done) / static_cast<float>(swapFadeTotalSamples);
            monoSamples[i] *= f;
            --swapFadeSamplesRemaining;
        }
    }
}

void AmpBlock::processNamCore(float* monoSamples, int numSamples, const AmpParams& params) noexcept
{
    // Gain around 5.0 is unity (0 dB); 0..10 adjusts +/- 6 dB capture drive
    const float gainTrimDb = (std::clamp(params.gain, 0.0f, 10.0f) - 5.0f) * 1.2f;
    const float totalInGain =
        juce::Decibels::decibelsToGain(params.trimDb + activeModel->inputCalDb + gainTrimDb);

    for (int i = 0; i < numSamples; ++i)
    {
        float x = monoSamples[i] * totalInGain;
        if (params.tight)
            x = tightHpf.processSample(x);
        if (params.bright)
            x = brightShelf.processSample(x);
        monoSamples[i] = sanitize(x);
    }

    auto* dspPtr        = activeModel->dsp.get();
    const double idleDc = activeModel->idleDcOffset;

    // Run through optional polyphase resampler bridge and chunk <= kMaxNamChunkSize at model rate
    activeModel->rateBridge.process(monoSamples, numSamples,
        [this, dspPtr, idleDc](float* modelSamples, int numModelSamples) noexcept
        {
            int offset = 0;
            while (offset < numModelSamples)
            {
                const int chunk = std::min(numModelSamples - offset, AssetLoaderThread::kMaxNamChunkSize);

                for (int i = 0; i < chunk; ++i)
                    namInScratch[static_cast<size_t>(i)] = static_cast<NAM_SAMPLE>(modelSamples[offset + i]);

                NAM_SAMPLE* inPtr  = namInScratch.data();
                NAM_SAMPLE* outPtr = namOutScratch.data();
                dspPtr->process(&inPtr, &outPtr, chunk);

                for (int i = 0; i < chunk; ++i)
                    modelSamples[offset + i] = sanitize(static_cast<float>(static_cast<double>(namOutScratch[static_cast<size_t>(i)]) - idleDc));

                offset += chunk;
            }
        });

    // Post-NAM DC blocker + optional 2x oversampled post-NAM power stage drive (Master > 0)
    const float masterNorm = std::clamp(params.master / 10.0f, 0.0f, 1.0f);
    if (masterNorm > 0.001f && os2x != nullptr)
    {
        float* ptrs[1] = { monoSamples };
        juce::dsp::AudioBlock<float> baseBlock(ptrs, 1, static_cast<size_t>(numSamples));
        auto osBlock = os2x->processSamplesUp(baseBlock);

        const size_t osSamples = osBlock.getNumSamples();
        float* osData          = osBlock.getChannelPointer(0);
        const double osRate    = sampleRateHz * static_cast<double>(os2x->getOversamplingFactor());
        const float dcCoeff    = static_cast<float>(std::clamp(1.0 - (6.28318530718 * 15.0 / osRate), 0.9, 0.9999));
        const float pDrive     = 1.0f + masterNorm * 2.0f;
        const float normFactor = 1.0f / std::tanh(pDrive);

        for (size_t i = 0; i < osSamples; ++i)
        {
            const float sat       = std::tanh(sanitize(osData[i]) * pDrive) * normFactor;
            float       dcBlocked = sat - dcPrevIn + dcCoeff * dcPrevOut;
            if (! std::isfinite(dcBlocked))
            {
                dcBlocked = 0.0f;
                dcPrevIn  = 0.0f;
                dcPrevOut = 0.0f;
            }
            else
            {
                dcPrevIn  = sat;
                dcPrevOut = dcBlocked;
            }
            osData[i] = sanitize(dcBlocked);
        }

        os2x->processSamplesDown(baseBlock);
    }
    else
    {
        const float dcCoeff = static_cast<float>(std::clamp(1.0 - (6.28318530718 * 15.0 / sampleRateHz), 0.9, 0.9999));
        for (int i = 0; i < numSamples; ++i)
        {
            const float x         = monoSamples[i];
            float       dcBlocked = x - dcPrevIn + dcCoeff * dcPrevOut;
            if (! std::isfinite(dcBlocked))
            {
                dcBlocked = 0.0f;
                dcPrevIn  = 0.0f;
                dcPrevOut = 0.0f;
            }
            else
            {
                dcPrevIn  = x;
                dcPrevOut = dcBlocked;
            }
            monoSamples[i] = sanitize(dcBlocked);
        }
    }
}

void AmpBlock::processTubeDsp(float* monoSamples, int numSamples, const AmpParams& params) noexcept
{
    auto* os = (params.osChoice == 0) ? os2x.get() : os4x.get();
    if (os == nullptr)
        return;

    if (params.osChoice != lastOsChoice)
    {
        const double osRate = sampleRateHz * static_cast<double>(os->getOversamplingFactor());
        stage1CouplingHpf.setHighPass(osRate, 75.0, 0.7071);
        stage2CouplingHpf.setHighPass(osRate, 95.0, 0.7071);
        preampLp.setLowPass(osRate, 7200.0, 0.7071);
        lastOsChoice = params.osChoice;
    }

    const float inputTrim = juce::Decibels::decibelsToGain(params.trimDb);
    for (int i = 0; i < numSamples; ++i)
    {
        float x = monoSamples[i] * inputTrim;
        if (params.tight)
            x = tightHpf.processSample(x);
        if (params.bright)
            x = brightShelf.processSample(x);
        monoSamples[i] = sanitize(x);
    }

    const float gainNorm   = std::clamp(params.gain / 10.0f, 0.0f, 1.0f);
    // Voicing shapes Tube DSP headroom & gain curve across Clean / Crunch / Rhythm / Lead
    float vDriveScale = 1.0f;
    float vBias       = 0.12f;
    if (params.voicing == 0)      { vDriveScale = 0.35f; vBias = 0.03f; } // Clean Studio
    else if (params.voicing == 1) { vDriveScale = 0.65f; vBias = 0.08f; } // Crunch Plexi
    else if (params.voicing == 2) { vDriveScale = 0.95f; vBias = 0.14f; } // Tight Rhythm

    const float stage1Drv  = 1.2f + gainNorm * 4.8f * vDriveScale;
    const float stage2Drv  = 1.1f + gainNorm * 6.2f * vDriveScale;
    const float stage3Drv  = 1.0f + gainNorm * 4.2f * vDriveScale;
    const float masterNorm = std::clamp(params.master / 10.0f, 0.0f, 1.0f);

    float* ptrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(ptrs, 1, static_cast<size_t>(numSamples));
    auto osBlock = os->processSamplesUp(baseBlock);

    const size_t osSamples = osBlock.getNumSamples();
    float* osData          = osBlock.getChannelPointer(0);
    const double osRate    = sampleRateHz * static_cast<double>(os->getOversamplingFactor());
    const float dcCoeff    = static_cast<float>(std::clamp(1.0 - (6.28318530718 * 15.0 / osRate), 0.9, 0.9999));

    for (size_t i = 0; i < osSamples; ++i)
    {
        float s = triodeStage(osData[i], stage1Drv, vBias);
        s       = stage1CouplingHpf.processSample(s);
        s       = triodeStage(s, stage2Drv, -vBias * 1.25f);
        s       = stage2CouplingHpf.processSample(s);
        s       = triodeStage(s, stage3Drv, vBias * 0.7f);
        s       = preampLp.processSample(s);

        if (masterNorm > 0.001f)
        {
            const float pDrive = 1.0f + masterNorm * 2.2f;
            s = std::tanh(s * pDrive) / std::tanh(pDrive);
        }

        float dcBlocked = s - dcPrevIn + dcCoeff * dcPrevOut;
        if (! std::isfinite(dcBlocked))
        {
            dcBlocked = 0.0f;
            dcPrevIn  = 0.0f;
            dcPrevOut = 0.0f;
        }
        else
        {
            dcPrevIn  = s;
            dcPrevOut = dcBlocked;
        }

        osData[i] = sanitize(dcBlocked);
    }

    os->processSamplesDown(baseBlock);
}

void AmpBlock::processPostPowerAndTone(float* monoSamples,
                                       int numSamples,
                                       const AmpParams& params,
                                       float extraOutDb) noexcept
{
    const float masterNorm = std::clamp(params.master / 10.0f, 0.0f, 1.0f);
    const float outGain    = juce::Decibels::decibelsToGain(params.outputDb + extraOutDb);
    const float sagDepth   = params.sag ? (0.15f + 0.35f * masterNorm) : 0.0f;
    const float tubeScale  = (params.mode == 0 && activeModel != nullptr) ? 1.0f : 0.65f;

    for (int i = 0; i < numSamples; ++i)
    {
        float x = monoSamples[i];
        x = bassShelf.processSample(x);
        x = midPeak.processSample(x);
        x = trebleShelf.processSample(x);
        x = depthShelf.processSample(x);
        x = presenceShelf.processSample(x);

        if (sagDepth > 0.0f)
        {
            const float absX  = std::abs(x);
            const float coeff = absX > sagEnvelope ? sagAttackCoeff : sagReleaseCoeff;
            sagEnvelope       = absX + coeff * (sagEnvelope - absX);
            const float droop = 1.0f / (1.0f + sagDepth * sagEnvelope * 1.5f);
            x *= droop;
        }

        monoSamples[i] = sanitize(x * outGain * tubeScale);
    }
}

} // namespace godeye
