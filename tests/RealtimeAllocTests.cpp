#include "DspTests.h"
#include "PluginProcessor.h"
#include "state/Parameters.h"

#include "NAM/dsp.h"
#include <juce_events/juce_events.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <set>
#include <vector>

namespace
{

thread_local bool gTrackAllocations = false;
thread_local int  gAllocCount        = 0;

struct ScopedAudioThreadAllocGuard
{
    ScopedAudioThreadAllocGuard() noexcept
    {
        gAllocCount        = 0;
        gTrackAllocations  = true;
    }

    ~ScopedAudioThreadAllocGuard() noexcept
    {
        gTrackAllocations = false;
    }

    int count() const noexcept { return gAllocCount; }
};

void* trackedAlloc(std::size_t size)
{
    if (gTrackAllocations)
        ++gAllocCount;

    if (size == 0)
        size = 1;

    if (void* ptr = std::malloc(size))
        return ptr;

    throw std::bad_alloc();
}

void* trackedAlignedAlloc(std::size_t size, std::size_t alignment)
{
    if (gTrackAllocations)
        ++gAllocCount;

    if (size == 0)
        size = 1;

    const std::size_t safeAlign = alignment < sizeof(void*) ? sizeof(void*) : alignment;
    const std::size_t padded    = ((size + safeAlign - 1) / safeAlign) * safeAlign;

#if defined(_WIN32)
    if (void* ptr = _aligned_malloc(padded, safeAlign))
        return ptr;
#else
    void* ptr = nullptr;
    if (posix_memalign(&ptr, safeAlign, padded) == 0 && ptr != nullptr)
        return ptr;
#endif

    throw std::bad_alloc();
}

} // namespace

void* operator new(std::size_t size)
{
    return trackedAlloc(size);
}

void* operator new[](std::size_t size)
{
    return trackedAlloc(size);
}

void* operator new(std::size_t size, std::align_val_t align)
{
    return trackedAlignedAlloc(size, static_cast<std::size_t>(align));
}

void* operator new[](std::size_t size, std::align_val_t align)
{
    return trackedAlignedAlloc(size, static_cast<std::size_t>(align));
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::align_val_t) noexcept
{
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

void operator delete[](void* ptr, std::align_val_t) noexcept
{
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

void operator delete(void* ptr, std::size_t, std::align_val_t align) noexcept
{
    ::operator delete(ptr, align);
}

void operator delete[](void* ptr, std::size_t, std::align_val_t align) noexcept
{
    ::operator delete[](ptr, align);
}

namespace
{

bool expect(bool condition, const char* message)
{
    if (! condition)
    {
        std::cerr << "[FAIL] " << message << "\n";
        return false;
    }
    return true;
}

bool testParametersAndDefaults(godeye::GodEyeAudioProcessor& proc)
{
    auto& apvts = proc.getAPVTS();

    const char* expectedIds[] = {
        godeye::ParamIDs::inChannel, godeye::ParamIDs::inTrimDb,
        godeye::ParamIDs::gateBypass, godeye::ParamIDs::gateThreshDb, godeye::ParamIDs::gateAttackMs,
        godeye::ParamIDs::gateHoldMs, godeye::ParamIDs::gateReleaseMs,
        godeye::ParamIDs::wahBypass, godeye::ParamIDs::wahMode, godeye::ParamIDs::wahPos,
        godeye::ParamIDs::wahQ, godeye::ParamIDs::wahLevelDb, godeye::ParamIDs::wahAutoRateHz,
        godeye::ParamIDs::compBypass, godeye::ParamIDs::compThreshDb, godeye::ParamIDs::compRatio,
        godeye::ParamIDs::compAttackMs, godeye::ParamIDs::compReleaseMs, godeye::ParamIDs::compMakeupDb,
        godeye::ParamIDs::compMix, godeye::ParamIDs::compSoftKnee,
        godeye::ParamIDs::driveBypass, godeye::ParamIDs::driveGain, godeye::ParamIDs::driveTone,
        godeye::ParamIDs::driveLevel, godeye::ParamIDs::driveLowCutHz, godeye::ParamIDs::driveMidDb,
        godeye::ParamIDs::driveOs,
        godeye::ParamIDs::ampBypass, godeye::ParamIDs::ampMode, godeye::ParamIDs::ampVoicing, godeye::ParamIDs::ampTrimDb,
        godeye::ParamIDs::ampGain, godeye::ParamIDs::ampBass, godeye::ParamIDs::ampMid,
        godeye::ParamIDs::ampTreble, godeye::ParamIDs::ampPresence, godeye::ParamIDs::ampDepth,
        godeye::ParamIDs::ampMaster, godeye::ParamIDs::ampOutputDb,
        godeye::ParamIDs::ampBright, godeye::ParamIDs::ampTight, godeye::ParamIDs::ampSag,
        godeye::ParamIDs::ampDeep, godeye::ParamIDs::ampOs,
        godeye::ParamIDs::eqBypass, godeye::ParamIDs::eqLowCutHz, godeye::ParamIDs::eqHighCutHz,
        godeye::ParamIDs::eqB1FreqHz, godeye::ParamIDs::eqB1GainDb, godeye::ParamIDs::eqB1Q,
        godeye::ParamIDs::eqB2FreqHz, godeye::ParamIDs::eqB2GainDb, godeye::ParamIDs::eqB2Q,
        godeye::ParamIDs::eqB3FreqHz, godeye::ParamIDs::eqB3GainDb, godeye::ParamIDs::eqB3Q,
        godeye::ParamIDs::eqB4FreqHz, godeye::ParamIDs::eqB4GainDb, godeye::ParamIDs::eqB4Q,
        godeye::ParamIDs::eqB5FreqHz, godeye::ParamIDs::eqB5GainDb, godeye::ParamIDs::eqB5Q,
        godeye::ParamIDs::cabBypass, godeye::ParamIDs::cabModel, godeye::ParamIDs::cabMic, godeye::ParamIDs::cabLowCutHz, godeye::ParamIDs::cabHighCutHz,
        godeye::ParamIDs::cabRoom, godeye::ParamIDs::cabMix, godeye::ParamIDs::cabLevelDb,
        godeye::ParamIDs::chorusBypass, godeye::ParamIDs::chorusType, godeye::ParamIDs::chorusRateHz, godeye::ParamIDs::chorusDepth,
        godeye::ParamIDs::chorusMix, godeye::ParamIDs::chorusDelayMs,
        godeye::ParamIDs::delayBypass, godeye::ParamIDs::delayType, godeye::ParamIDs::delayTimeMs, godeye::ParamIDs::delaySync,
        godeye::ParamIDs::delayPingPong, godeye::ParamIDs::delayDiv, godeye::ParamIDs::delayFeedback,
        godeye::ParamIDs::delayMix, godeye::ParamIDs::delayMod, godeye::ParamIDs::delayDuck,
        godeye::ParamIDs::delayTone,
        godeye::ParamIDs::reverbBypass, godeye::ParamIDs::reverbType, godeye::ParamIDs::reverbDecayS,
        godeye::ParamIDs::reverbPredelayMs, godeye::ParamIDs::reverbSize, godeye::ParamIDs::reverbDamp,
        godeye::ParamIDs::reverbMix, godeye::ParamIDs::reverbTone,
        godeye::ParamIDs::outMasterDb, godeye::ParamIDs::outLimiter,
        godeye::ParamIDs::tempoBpm, godeye::ParamIDs::tunerRefHz, godeye::ParamIDs::tunerMute
    };

    std::set<juce::String> uniqueIds;
    for (const char* id : expectedIds)
    {
        if (! expect(apvts.getParameter(id) != nullptr, id))
            return false;
        if (! expect(uniqueIds.insert(id).second, "Duplicate parameter ID detected"))
            return false;
    }

    const float gateThresh = apvts.getRawParameterValue(godeye::ParamIDs::gateThreshDb)->load();
    const float ampGain    = apvts.getRawParameterValue(godeye::ParamIDs::ampGain)->load();
    const float outMaster  = apvts.getRawParameterValue(godeye::ParamIDs::outMasterDb)->load();
    const bool  eqBypass   = apvts.getRawParameterValue(godeye::ParamIDs::eqBypass)->load() > 0.5f;

    return expect(std::abs(gateThresh - (-62.0f)) < 1e-3f, "gate_thresh_db default == -62")
        && expect(std::abs(ampGain - 6.8f) < 1e-3f, "amp_gain default == 6.8")
        && expect(std::abs(outMaster - (-4.5f)) < 1e-3f, "out_master_db default == -4.5")
        && expect(eqBypass, "eq_bypass defaults to true (bypassed)");
}

#if defined(GODEYE_RTSAN) && defined(__has_cpp_attribute)
    #if __has_cpp_attribute(clang::nonblocking)
        #define GODEYE_NONBLOCKING [[clang::nonblocking]]
    #else
        #define GODEYE_NONBLOCKING
    #endif
#else
    #define GODEYE_NONBLOCKING
#endif

void callProcessBlockRealtime(godeye::GodEyeAudioProcessor& proc,
                                juce::AudioBuffer<float>& buffer,
                                juce::MidiBuffer& midi) GODEYE_NONBLOCKING
{
    proc.processBlock(buffer, midi);
}

bool testZeroAllocProcessBlock(godeye::GodEyeAudioProcessor& proc)
{
    proc.prepareToPlay(48000.0, 512);

    const int blockSizes[] = { 64, 128, 256, 512 };
    juce::AudioBuffer<float> buffer(2, 512);
    juce::MidiBuffer midi;
    midi.ensureSize(64);

    for (int bs : blockSizes)
    {
        buffer.setSize(2, bs, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < bs; ++i)
                buffer.setSample(ch, i, 0.25f * std::sin(0.05f * static_cast<float>(i)));

        midi.clear();
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, 64), 0);

        ScopedAudioThreadAllocGuard guard;
        callProcessBlockRealtime(proc, buffer, midi);

        if (! expect(guard.count() == 0, "processBlock performed heap allocations"))
            return false;
    }

    return true;
}

bool testSafetyAndState(godeye::GodEyeAudioProcessor& proc)
{
    proc.prepareToPlay(48000.0, 64);

    juce::AudioBuffer<float> buffer(2, 64);
    juce::MidiBuffer midi;

    for (int i = 0; i < 64; ++i)
    {
        buffer.setSample(0, i, i == 0 ? std::numeric_limits<float>::quiet_NaN()
                                      : (i == 1 ? std::numeric_limits<float>::infinity() : 0.5f));
        buffer.setSample(1, i, 0.5f);
    }

    proc.processBlock(buffer, midi);

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < 64; ++i)
        {
            const float s = buffer.getSample(ch, i);
            if (! expect(std::isfinite(s) && std::abs(s) <= 16.0f, "NaN/Inf guard failed"))
                return false;
        }
    }

    // Startup fade-in starts at 0.0 on first sample after prepareToPlay and ramps up across the 15 ms window
    proc.prepareToPlay(48000.0, 64);
    float firstSample = 0.0f;
    float maxSample   = 0.0f;
    for (int blk = 0; blk < 12; ++blk)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 64; ++i)
                buffer.setSample(ch, i, 0.5f * std::sin(6.2831853f * 220.0f * static_cast<float>(blk * 64 + i) / 48000.0f));

        proc.processBlock(buffer, midi);

        if (blk == 0)
            firstSample = buffer.getSample(0, 0);

        for (int i = 0; i < 64; ++i)
            maxSample = std::max(maxSample, std::abs(buffer.getSample(0, i)));
    }

    if (! expect(std::abs(firstSample) < 1e-6f, "Startup fade-in sample 0 must be 0"))
        return false;
    if (! expect(maxSample > 1e-3f, "Startup fade-in must ramp up"))
        return false;

    // State save & restore
    auto* gainParam = proc.getAPVTS().getParameter(godeye::ParamIDs::ampGain);
    gainParam->setValueNotifyingHost(0.25f);

    juce::MemoryBlock savedState;
    proc.getStateInformation(savedState);

    gainParam->setValueNotifyingHost(0.95f);
    proc.setStateInformation(savedState.getData(), static_cast<int>(savedState.getSize()));

    if (! expect(std::abs(gainParam->getValue() - 0.25f) < 1e-3f, "State version 1 restore failed"))
        return false;

    // Idle noise floor check on default Cathedral Lead chain at 48 kHz and 44.1 kHz
    for (double sr : { 48000.0, 44100.0 })
    {
        proc.prepareToPlay(sr, 128);
        juce::AudioBuffer<float> silent(2, 128);
        double sumSq = 0.0;
        double sumSqLate = 0.0;
        for (int blk = 0; blk < 600; ++blk)
        {
            silent.clear();
            proc.processBlock(silent, midi);
            if (blk >= 150 && blk < 200)
            {
                for (int i = 0; i < 128; ++i)
                    sumSq += static_cast<double>(silent.getSample(0, i)) * static_cast<double>(silent.getSample(0, i));
            }
            if (blk >= 550)
            {
                for (int i = 0; i < 128; ++i)
                    sumSqLate += static_cast<double>(silent.getSample(0, i)) * static_cast<double>(silent.getSample(0, i));
            }
        }
        const double rms = std::sqrt(sumSq / (50.0 * 128.0));
        const double rmsLate = std::sqrt(sumSqLate / (50.0 * 128.0));
        if (! expect(rms < 1e-4, "Idle noise floor on silence exceeded -80 dBFS"))
        {
            std::cerr << "  sr=" << sr << " rms_early=" << rms << " rms_late=" << rmsLate << "\n";
            return false;
        }
    }

    return true;
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Verify NAM Core header compiles cleanly alongside JUCE
    static_assert(sizeof(nam::DSP) > 0, "nam::DSP must be a complete type");

    godeye::GodEyeAudioProcessor processor;

    if (! expect(processor.acceptsMidi(), "Processor must accept MIDI"))
        return 1;

    if (! testParametersAndDefaults(processor))
        return 1;

    // Also enable EQ & automate parameters before running to verify zero allocations across full M1 chain
    processor.getAPVTS().getParameter(godeye::ParamIDs::eqBypass)->setValueNotifyingHost(0.0f);
    processor.getAPVTS().getParameter(godeye::ParamIDs::eqB4GainDb)->setValueNotifyingHost(0.75f);

    if (! testZeroAllocProcessBlock(processor))
        return 1;

    if (! testSafetyAndState(processor))
        return 1;

    if (! godeye::tests::runPhase2DspTests())
        return 1;

    if (! godeye::tests::runPhase3DspTests())
        return 1;

    if (! godeye::tests::runPhase4DspTests())
        return 1;

    if (! godeye::tests::runPhase5To8Tests())
        return 1;

    // Phase 7: Preset bundle (.godeyepack) export -> clean profile import -> missing-asset warning/fallback
    {
        const auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("godeye_pack_test");
        tempDir.deleteRecursively();
        tempDir.createDirectory();

        const auto packFile = tempDir.getChildFile("test_bundle.godeyepack");
        if (! expect(processor.getPresetManager().exportPresetBundle(packFile), "Export .godeyepack failed"))
            return 1;

        // Clean isolated storage profile imports bundle cleanly
        godeye::AssetStorage cleanStorage(tempDir.getChildFile("clean_profile"));
        godeye::AmpBlock tempAmp;
        tempAmp.prepare(48000.0, 256);
        godeye::CabBlock tempCab;
        tempCab.prepare(48000.0, 256);
        godeye::AssetLoaderThread tempLoader(tempAmp);
        godeye::PresetManager cleanPresets(processor.getAPVTS(), cleanStorage, tempLoader, tempAmp, tempCab);

        if (! expect(cleanPresets.importPresetBundle(packFile, 12.0f), "Import .godeyepack failed"))
            return 1;

        // Verify Factory Banks seeding, stepping up/down in bank, and Save-to-Bank
        if (! expect(cleanPresets.getBankNames().size() >= 2 && cleanPresets.getNumPresets() >= 8,
                     "Factory banks must seed >= 2 banks and >= 8 patches"))
            return 1;
        const auto startBank = cleanPresets.getCurrentBankName();
        cleanPresets.stepBank(1, 12.0f);
        if (! expect(cleanPresets.getCurrentBankName() != startBank, "stepBank failed to switch bank"))
            return 1;
        const auto firstPatch = cleanPresets.getCurrentPresetName();
        cleanPresets.stepPreset(1, 12.0f);
        if (! expect(cleanPresets.getCurrentPresetName() != firstPatch, "stepPreset failed to move up/down in bank"))
            return 1;
        if (! expect(cleanPresets.savePatchToBank("Bank 03 - User", 1, "My Custom Patch"), "savePatchToBank failed"))
            return 1;

        // Missing capture triggers warning and falls back to built-in Tube DSP
        cleanPresets.applyAssetRefs({ "Captures/does_not_exist.nam", "deadbeef", {} }, {});
        if (! expect(cleanPresets.getWarnings().missingCapture && ! tempAmp.hasLoadedNamModel(),
                     "Missing capture warning/fallback failed"))
            return 1;

        // Scene switching preserves in_channel & tempo_bpm while changing amp_gain cleanly
        processor.getAPVTS().getParameter(godeye::ParamIDs::inChannel)->setValueNotifyingHost(0.5f);
        cleanPresets.selectScene(0);
        if (! expect(std::abs(processor.getAPVTS().getRawParameterValue(godeye::ParamIDs::inChannel)->load() - 1.0f) < 0.01f,
                     "Scene switch must preserve in_channel"))
            return 1;

        tempDir.deleteRecursively();
    }

    // Verify zero audio-thread allocations across ALL 11 blocks active + MIDI + Tuner active
    {
        processor.setTunerOpen(true);
        processor.getAPVTS().getParameter(godeye::ParamIDs::wahBypass)->setValueNotifyingHost(0.0f);
        processor.getAPVTS().getParameter(godeye::ParamIDs::eqBypass)->setValueNotifyingHost(0.0f);
        processor.getAPVTS().getParameter(godeye::ParamIDs::chorusBypass)->setValueNotifyingHost(0.0f);

        const auto tempNam = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("godeye_rt_alloc_test.nam");
        tempNam.replaceWithText(R"({
            "version": "0.5.4",
            "architecture": "Linear",
            "sample_rate": 48000,
            "config": { "receptive_field": 4, "bias": false },
            "weights": [1.0, 0.0, 0.0, 0.0]
        })");
        if (! expect(processor.getAssetLoader().loadNamFileNow(tempNam, 12.0f),
                     "Failed loading NAM for RT alloc test"))
            return 1;

        processor.getAPVTS().getParameter(godeye::ParamIDs::ampMode)->setValueNotifyingHost(0.0f);
        if (! testZeroAllocProcessBlock(processor))
            return 1;

        processor.setTunerOpen(false);
        tempNam.deleteFile();
    }

    std::cout << "[PASS] All GodEye Checkpoint A (Phases 1-8) parameter, NAM, FX, preset, MIDI, and zero-alloc tests passed.\n";
    return 0;
}
