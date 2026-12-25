#pragma once

#include "dsp/AmpBlock.h"
#include "dsp/CabBlock.h"
#include "dsp/ChorusBlock.h"
#include "dsp/CompBlock.h"
#include "dsp/DelayBlock.h"
#include "dsp/EqBlock.h"
#include "dsp/InputBlock.h"
#include "dsp/NoiseGateBlock.h"
#include "dsp/OutputBlock.h"
#include "dsp/OverdriveBlock.h"
#include "dsp/ReverbBlock.h"
#include "dsp/TunerEngine.h"
#include "dsp/WahBlock.h"
#include "midi/MidiLearn.h"
#include "midi/MidiMapper.h"
#include "state/AssetLoader.h"
#include "state/AssetStorage.h"
#include "state/PresetManager.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>

namespace godeye
{

class GodEyeAudioProcessor final : public juce::AudioProcessor,
                                   private juce::Timer
{
public:
    GodEyeAudioProcessor();
    ~GodEyeAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int index) override { juce::ignoreUnused(index); }
    const juce::String getProgramName(int index) override
    {
        juce::ignoreUnused(index);
        return presetManager.getCurrentPresetName();
    }
    void changeProgramName(int index, const juce::String& newName) override
    {
        juce::ignoreUnused(index, newName);
    }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts; }

    MeterSnapshot getInputMeters() const noexcept { return inputBlock.getMeters(); }
    MeterSnapshot getOutputMeters() const noexcept { return outputBlock.getMeters(); }
    void clearClipFlags() noexcept
    {
        inputBlock.clearClipFlag();
        outputBlock.clearClipFlag();
    }

    float  getCpuLoadPercent() const noexcept { return cpuLoadPercent.load(std::memory_order_relaxed); }
    double getSampleRateHz() const noexcept { return currentSampleRateHz.load(std::memory_order_relaxed); }
    int    getBlockSizeSamples() const noexcept { return currentBlockSize.load(std::memory_order_relaxed); }
    int    getTotalLatencySamples() const noexcept { return totalLatencySamples.load(std::memory_order_relaxed); }
    double getEffectiveBpm() const noexcept { return effectiveBpm.load(std::memory_order_relaxed); }

    // Tuner controls (UI opens/closes tuner overlay)
    void setTunerOpen(bool open) noexcept
    {
        tunerOpen.store(open, std::memory_order_relaxed);
        tunerEngine.setActive(open);
    }
    bool isTunerOpen() const noexcept { return tunerOpen.load(std::memory_order_relaxed); }
    TunerReading getTunerReading() const noexcept { return tunerEngine.getReading(); }
    void handleTapTempo();

    // Subsystem accessors for UI & tests
    NoiseGateBlock&   getGateBlock() noexcept { return gateBlock; }
    CompBlock&        getCompBlock() noexcept { return compBlock; }
    AmpBlock&         getAmpBlock() noexcept { return ampBlock; }
    EqBlock&          getEqBlock() noexcept { return eqBlock; }
    CabBlock&         getCabBlock() noexcept { return cabBlock; }
    AssetStorage&     getAssetStorage() noexcept { return assetStorage; }
    AssetLoaderThread& getAssetLoader() noexcept { return assetLoader; }
    PresetManager&    getPresetManager() noexcept { return presetManager; }
    MidiMapper&       getMidiMapper() noexcept { return midiMapper; }
    MidiLearnManager& getMidiLearnManager() noexcept { return midiLearnManager; }

    UserSettings getUserSettings() const { return userSettings; }
    void setUserSettings(const UserSettings& settings);

    /** Imports an external .nam or .wav into Application Support/GodEye/ and loads it cleanly. */
    bool importAndLoadCapture(const juce::File& file);
    bool importAndLoadIr(const juce::File& file);

    /** Selects one of the built-in MIT/CC0 amps or cabs cleanly from UI dropdowns. */
    void selectBuiltInAmpModel(int index);
    void selectBuiltInCabModel(int index);

private:
    void timerCallback() override;
    void processMidiActionsOnMessageThread();
    int  computeCurrentLatencySamples() const noexcept;
    void recalculateLatency();

    juce::AudioProcessorValueTreeState apvts;

    InputBlock     inputBlock;
    NoiseGateBlock gateBlock;
    WahBlock       wahBlock;
    CompBlock      compBlock;
    OverdriveBlock driveBlock;
    AmpBlock       ampBlock;
    EqBlock        eqBlock;
    CabBlock       cabBlock;
    ChorusBlock    chorusBlock;
    DelayBlock     delayBlock;
    ReverbBlock    reverbBlock;
    OutputBlock    outputBlock;
    TunerEngine    tunerEngine;

    AssetStorage      assetStorage;
    AssetLoaderThread assetLoader { ampBlock };
    PresetManager     presetManager;
    MidiMapper        midiMapper;
    MidiLearnManager  midiLearnManager { assetStorage.getRootDirectory() };
    UserSettings      userSettings {};

    juce::AudioBuffer<float> monoWorkBuffer;

    // Raw atomic parameter pointers (read lock-free on audio thread)
    std::atomic<float>* inChannelParam = nullptr;
    std::atomic<float>* inTrimDbParam  = nullptr;

    std::atomic<float>* gateBypassParam    = nullptr;
    std::atomic<float>* gateThreshDbParam  = nullptr;
    std::atomic<float>* gateAttackMsParam  = nullptr;
    std::atomic<float>* gateHoldMsParam    = nullptr;
    std::atomic<float>* gateReleaseMsParam = nullptr;

    std::atomic<float>* wahBypassParam     = nullptr;
    std::atomic<float>* wahModeParam       = nullptr;
    std::atomic<float>* wahPosParam        = nullptr;
    std::atomic<float>* wahQParam          = nullptr;
    std::atomic<float>* wahLevelDbParam    = nullptr;
    std::atomic<float>* wahAutoRateHzParam = nullptr;

    std::atomic<float>* compBypassParam    = nullptr;
    std::atomic<float>* compThreshDbParam  = nullptr;
    std::atomic<float>* compRatioParam     = nullptr;
    std::atomic<float>* compAttackMsParam  = nullptr;
    std::atomic<float>* compReleaseMsParam = nullptr;
    std::atomic<float>* compMakeupDbParam  = nullptr;
    std::atomic<float>* compMixParam       = nullptr;
    std::atomic<float>* compSoftKneeParam  = nullptr;

    std::atomic<float>* driveBypassParam   = nullptr;
    std::atomic<float>* driveGainParam     = nullptr;
    std::atomic<float>* driveToneParam     = nullptr;
    std::atomic<float>* driveLevelParam    = nullptr;
    std::atomic<float>* driveLowCutHzParam = nullptr;
    std::atomic<float>* driveMidDbParam    = nullptr;
    std::atomic<float>* driveOsParam       = nullptr;

    std::atomic<float>* ampBypassParam   = nullptr;
    std::atomic<float>* ampModeParam     = nullptr;
    std::atomic<float>* ampVoicingParam  = nullptr;
    std::atomic<float>* ampTrimDbParam   = nullptr;
    std::atomic<float>* ampGainParam     = nullptr;
    std::atomic<float>* ampBassParam     = nullptr;
    std::atomic<float>* ampMidParam      = nullptr;
    std::atomic<float>* ampTrebleParam   = nullptr;
    std::atomic<float>* ampPresenceParam = nullptr;
    std::atomic<float>* ampDepthParam    = nullptr;
    std::atomic<float>* ampMasterParam   = nullptr;
    std::atomic<float>* ampOutputDbParam = nullptr;
    std::atomic<float>* ampBrightParam   = nullptr;
    std::atomic<float>* ampTightParam    = nullptr;
    std::atomic<float>* ampSagParam      = nullptr;
    std::atomic<float>* ampDeepParam     = nullptr;
    std::atomic<float>* ampOsParam       = nullptr;

    std::atomic<float>* eqBypassParam    = nullptr;
    std::atomic<float>* eqLowCutHzParam  = nullptr;
    std::atomic<float>* eqHighCutHzParam = nullptr;
    struct EqBandPtrs
    {
        std::atomic<float>* freqHz = nullptr;
        std::atomic<float>* gainDb = nullptr;
        std::atomic<float>* q      = nullptr;
    };
    std::array<EqBandPtrs, 5> eqBandParams {};

    std::atomic<float>* cabBypassParam    = nullptr;
    std::atomic<float>* cabModelParam     = nullptr;
    std::atomic<float>* cabMicParam       = nullptr;
    std::atomic<float>* cabLowCutHzParam  = nullptr;
    std::atomic<float>* cabHighCutHzParam = nullptr;
    std::atomic<float>* cabRoomParam      = nullptr;
    std::atomic<float>* cabMixParam       = nullptr;
    std::atomic<float>* cabLevelDbParam   = nullptr;

    std::atomic<float>* chorusBypassParam  = nullptr;
    std::atomic<float>* chorusTypeParam    = nullptr;
    std::atomic<float>* chorusRateHzParam  = nullptr;
    std::atomic<float>* chorusDepthParam   = nullptr;
    std::atomic<float>* chorusMixParam     = nullptr;
    std::atomic<float>* chorusDelayMsParam = nullptr;

    std::atomic<float>* delayBypassParam   = nullptr;
    std::atomic<float>* delayTypeParam     = nullptr;
    std::atomic<float>* delayTimeMsParam   = nullptr;
    std::atomic<float>* delaySyncParam     = nullptr;
    std::atomic<float>* delayPingPongParam = nullptr;
    std::atomic<float>* delayDivParam      = nullptr;
    std::atomic<float>* delayFeedbackParam = nullptr;
    std::atomic<float>* delayMixParam      = nullptr;
    std::atomic<float>* delayModParam      = nullptr;
    std::atomic<float>* delayDuckParam     = nullptr;
    std::atomic<float>* delayToneParam     = nullptr;

    std::atomic<float>* reverbBypassParam     = nullptr;
    std::atomic<float>* reverbTypeParam       = nullptr;
    std::atomic<float>* reverbDecaySParam     = nullptr;
    std::atomic<float>* reverbPredelayMsParam = nullptr;
    std::atomic<float>* reverbSizeParam       = nullptr;
    std::atomic<float>* reverbDampParam       = nullptr;
    std::atomic<float>* reverbMixParam        = nullptr;
    std::atomic<float>* reverbToneParam       = nullptr;

    std::atomic<float>* outMasterParam  = nullptr;
    std::atomic<float>* outLimiterParam = nullptr;

    std::atomic<float>* tempoBpmParam   = nullptr;
    std::atomic<float>* tunerRefHzParam = nullptr;
    std::atomic<float>* tunerMuteParam  = nullptr;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tunerMuteGain;
    std::atomic<bool> tunerOpen { false };

    int startupFadeSamplesRemaining = 0;
    int startupFadeTotalSamples     = 1;

    float cpuLoadEma = 0.0f;
    std::atomic<float>  cpuLoadPercent        { 0.0f };
    std::atomic<double> currentSampleRateHz   { 48000.0 };
    std::atomic<int>    currentBlockSize      { 64 };
    std::atomic<int>    totalLatencySamples   { 0 };
    std::atomic<int>    desiredLatencySamples { 0 };
    std::atomic<double> effectiveBpm          { 120.0 };

    double lastTapTimeMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GodEyeAudioProcessor)
};

} // namespace godeye
