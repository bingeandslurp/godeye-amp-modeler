#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "state/Parameters.h"

#include <algorithm>
#include <cmath>

namespace godeye
{
namespace
{

constexpr double kStartupFadeSeconds   = 0.015;
constexpr float  kPi                   = 3.14159265358979323846f;
constexpr int    kMinPreallocatedBlock = 4096;

} // namespace

GodEyeAudioProcessor::GodEyeAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout()),
      presetManager(apvts, assetStorage, assetLoader, ampBlock, cabBlock)
{
    inChannelParam = apvts.getRawParameterValue(ParamIDs::inChannel);
    inTrimDbParam  = apvts.getRawParameterValue(ParamIDs::inTrimDb);

    gateBypassParam    = apvts.getRawParameterValue(ParamIDs::gateBypass);
    gateThreshDbParam  = apvts.getRawParameterValue(ParamIDs::gateThreshDb);
    gateAttackMsParam  = apvts.getRawParameterValue(ParamIDs::gateAttackMs);
    gateHoldMsParam    = apvts.getRawParameterValue(ParamIDs::gateHoldMs);
    gateReleaseMsParam = apvts.getRawParameterValue(ParamIDs::gateReleaseMs);

    wahBypassParam     = apvts.getRawParameterValue(ParamIDs::wahBypass);
    wahModeParam       = apvts.getRawParameterValue(ParamIDs::wahMode);
    wahPosParam        = apvts.getRawParameterValue(ParamIDs::wahPos);
    wahQParam          = apvts.getRawParameterValue(ParamIDs::wahQ);
    wahLevelDbParam    = apvts.getRawParameterValue(ParamIDs::wahLevelDb);
    wahAutoRateHzParam = apvts.getRawParameterValue(ParamIDs::wahAutoRateHz);

    compBypassParam    = apvts.getRawParameterValue(ParamIDs::compBypass);
    compThreshDbParam  = apvts.getRawParameterValue(ParamIDs::compThreshDb);
    compRatioParam     = apvts.getRawParameterValue(ParamIDs::compRatio);
    compAttackMsParam  = apvts.getRawParameterValue(ParamIDs::compAttackMs);
    compReleaseMsParam = apvts.getRawParameterValue(ParamIDs::compReleaseMs);
    compMakeupDbParam  = apvts.getRawParameterValue(ParamIDs::compMakeupDb);
    compMixParam       = apvts.getRawParameterValue(ParamIDs::compMix);
    compSoftKneeParam  = apvts.getRawParameterValue(ParamIDs::compSoftKnee);

    driveBypassParam   = apvts.getRawParameterValue(ParamIDs::driveBypass);
    driveGainParam     = apvts.getRawParameterValue(ParamIDs::driveGain);
    driveToneParam     = apvts.getRawParameterValue(ParamIDs::driveTone);
    driveLevelParam    = apvts.getRawParameterValue(ParamIDs::driveLevel);
    driveLowCutHzParam = apvts.getRawParameterValue(ParamIDs::driveLowCutHz);
    driveMidDbParam    = apvts.getRawParameterValue(ParamIDs::driveMidDb);
    driveOsParam       = apvts.getRawParameterValue(ParamIDs::driveOs);

    ampBypassParam   = apvts.getRawParameterValue(ParamIDs::ampBypass);
    ampModeParam     = apvts.getRawParameterValue(ParamIDs::ampMode);
    ampVoicingParam  = apvts.getRawParameterValue(ParamIDs::ampVoicing);
    ampTrimDbParam   = apvts.getRawParameterValue(ParamIDs::ampTrimDb);
    ampGainParam     = apvts.getRawParameterValue(ParamIDs::ampGain);
    ampBassParam     = apvts.getRawParameterValue(ParamIDs::ampBass);
    ampMidParam      = apvts.getRawParameterValue(ParamIDs::ampMid);
    ampTrebleParam   = apvts.getRawParameterValue(ParamIDs::ampTreble);
    ampPresenceParam = apvts.getRawParameterValue(ParamIDs::ampPresence);
    ampDepthParam    = apvts.getRawParameterValue(ParamIDs::ampDepth);
    ampMasterParam   = apvts.getRawParameterValue(ParamIDs::ampMaster);
    ampOutputDbParam = apvts.getRawParameterValue(ParamIDs::ampOutputDb);
    ampBrightParam   = apvts.getRawParameterValue(ParamIDs::ampBright);
    ampTightParam    = apvts.getRawParameterValue(ParamIDs::ampTight);
    ampSagParam      = apvts.getRawParameterValue(ParamIDs::ampSag);
    ampDeepParam     = apvts.getRawParameterValue(ParamIDs::ampDeep);
    ampOsParam       = apvts.getRawParameterValue(ParamIDs::ampOs);

    eqBypassParam    = apvts.getRawParameterValue(ParamIDs::eqBypass);
    eqLowCutHzParam  = apvts.getRawParameterValue(ParamIDs::eqLowCutHz);
    eqHighCutHzParam = apvts.getRawParameterValue(ParamIDs::eqHighCutHz);
    eqBandParams[0]  = { apvts.getRawParameterValue(ParamIDs::eqB1FreqHz),
                         apvts.getRawParameterValue(ParamIDs::eqB1GainDb),
                         apvts.getRawParameterValue(ParamIDs::eqB1Q) };
    eqBandParams[1]  = { apvts.getRawParameterValue(ParamIDs::eqB2FreqHz),
                         apvts.getRawParameterValue(ParamIDs::eqB2GainDb),
                         apvts.getRawParameterValue(ParamIDs::eqB2Q) };
    eqBandParams[2]  = { apvts.getRawParameterValue(ParamIDs::eqB3FreqHz),
                         apvts.getRawParameterValue(ParamIDs::eqB3GainDb),
                         apvts.getRawParameterValue(ParamIDs::eqB3Q) };
    eqBandParams[3]  = { apvts.getRawParameterValue(ParamIDs::eqB4FreqHz),
                         apvts.getRawParameterValue(ParamIDs::eqB4GainDb),
                         apvts.getRawParameterValue(ParamIDs::eqB4Q) };
    eqBandParams[4]  = { apvts.getRawParameterValue(ParamIDs::eqB5FreqHz),
                         apvts.getRawParameterValue(ParamIDs::eqB5GainDb),
                         apvts.getRawParameterValue(ParamIDs::eqB5Q) };

    cabBypassParam    = apvts.getRawParameterValue(ParamIDs::cabBypass);
    cabModelParam     = apvts.getRawParameterValue(ParamIDs::cabModel);
    cabMicParam       = apvts.getRawParameterValue(ParamIDs::cabMic);
    cabLowCutHzParam  = apvts.getRawParameterValue(ParamIDs::cabLowCutHz);
    cabHighCutHzParam = apvts.getRawParameterValue(ParamIDs::cabHighCutHz);
    cabRoomParam      = apvts.getRawParameterValue(ParamIDs::cabRoom);
    cabMixParam       = apvts.getRawParameterValue(ParamIDs::cabMix);
    cabLevelDbParam   = apvts.getRawParameterValue(ParamIDs::cabLevelDb);

    chorusBypassParam  = apvts.getRawParameterValue(ParamIDs::chorusBypass);
    chorusTypeParam    = apvts.getRawParameterValue(ParamIDs::chorusType);
    chorusRateHzParam  = apvts.getRawParameterValue(ParamIDs::chorusRateHz);
    chorusDepthParam   = apvts.getRawParameterValue(ParamIDs::chorusDepth);
    chorusMixParam     = apvts.getRawParameterValue(ParamIDs::chorusMix);
    chorusDelayMsParam = apvts.getRawParameterValue(ParamIDs::chorusDelayMs);

    delayBypassParam   = apvts.getRawParameterValue(ParamIDs::delayBypass);
    delayTypeParam     = apvts.getRawParameterValue(ParamIDs::delayType);
    delayTimeMsParam   = apvts.getRawParameterValue(ParamIDs::delayTimeMs);
    delaySyncParam     = apvts.getRawParameterValue(ParamIDs::delaySync);
    delayPingPongParam = apvts.getRawParameterValue(ParamIDs::delayPingPong);
    delayDivParam      = apvts.getRawParameterValue(ParamIDs::delayDiv);
    delayFeedbackParam = apvts.getRawParameterValue(ParamIDs::delayFeedback);
    delayMixParam      = apvts.getRawParameterValue(ParamIDs::delayMix);
    delayModParam      = apvts.getRawParameterValue(ParamIDs::delayMod);
    delayDuckParam     = apvts.getRawParameterValue(ParamIDs::delayDuck);
    delayToneParam     = apvts.getRawParameterValue(ParamIDs::delayTone);

    reverbBypassParam     = apvts.getRawParameterValue(ParamIDs::reverbBypass);
    reverbTypeParam       = apvts.getRawParameterValue(ParamIDs::reverbType);
    reverbDecaySParam     = apvts.getRawParameterValue(ParamIDs::reverbDecayS);
    reverbPredelayMsParam = apvts.getRawParameterValue(ParamIDs::reverbPredelayMs);
    reverbSizeParam       = apvts.getRawParameterValue(ParamIDs::reverbSize);
    reverbDampParam       = apvts.getRawParameterValue(ParamIDs::reverbDamp);
    reverbMixParam        = apvts.getRawParameterValue(ParamIDs::reverbMix);
    reverbToneParam       = apvts.getRawParameterValue(ParamIDs::reverbTone);

    outMasterParam  = apvts.getRawParameterValue(ParamIDs::outMasterDb);
    outLimiterParam = apvts.getRawParameterValue(ParamIDs::outLimiter);

    tempoBpmParam   = apvts.getRawParameterValue(ParamIDs::tempoBpm);
    tunerRefHzParam = apvts.getRawParameterValue(ParamIDs::tunerRefHz);
    tunerMuteParam  = apvts.getRawParameterValue(ParamIDs::tunerMute);

    userSettings = midiLearnManager.loadUserSettings();
    midiLearnManager.load(midiMapper);
    assetStorage.refreshHashIndex();

    // Load default bundled capture & IR cleanly on startup
    presetManager.applyAssetRefs(presetManager.getCurrentPreset().captureRef,
                                 presetManager.getCurrentPreset().irRef,
                                 userSettings.interfaceFullScaleDbu);

    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(60);
}

GodEyeAudioProcessor::~GodEyeAudioProcessor()
{
    stopTimer();
}

void GodEyeAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const double safeRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int safeBlock   = std::max(64, samplesPerBlock);
    const int allocSize   = std::max(safeBlock, kMinPreallocatedBlock);

    monoWorkBuffer.setSize(1, allocSize, false, true, false);

    inputBlock.prepare(safeRate, allocSize);
    gateBlock.prepare(safeRate);
    wahBlock.prepare(safeRate);
    compBlock.prepare(safeRate);
    driveBlock.prepare(safeRate, allocSize);
    ampBlock.prepare(safeRate, allocSize);
    eqBlock.prepare(safeRate);
    cabBlock.prepare(safeRate, allocSize);
    chorusBlock.prepare(safeRate);
    delayBlock.prepare(safeRate);
    reverbBlock.prepare(safeRate);
    outputBlock.prepare(safeRate, allocSize);
    tunerEngine.prepare(safeRate);

    tunerMuteGain.reset(safeRate, 0.015);
    tunerMuteGain.setCurrentAndTargetValue(1.0f);

    startupFadeTotalSamples     = std::max(1, static_cast<int>(std::round(safeRate * kStartupFadeSeconds)));
    startupFadeSamplesRemaining = startupFadeTotalSamples;

    currentSampleRateHz.store(safeRate, std::memory_order_relaxed);
    currentBlockSize.store(safeBlock, std::memory_order_relaxed);
    cpuLoadEma = 0.0f;
    cpuLoadPercent.store(0.0f, std::memory_order_relaxed);

    recalculateLatency();
}

void GodEyeAudioProcessor::releaseResources()
{
    inputBlock.reset();
    gateBlock.reset();
    wahBlock.reset();
    compBlock.reset();
    driveBlock.reset();
    ampBlock.reset();
    eqBlock.reset();
    cabBlock.reset();
    chorusBlock.reset();
    delayBlock.reset();
    reverbBlock.reset();
    outputBlock.reset();
}

int GodEyeAudioProcessor::computeCurrentLatencySamples() const noexcept
{
    const bool  driveBypass = driveBypassParam->load(std::memory_order_relaxed) > 0.5f;
    const int   driveOs     = static_cast<int>(driveOsParam->load(std::memory_order_relaxed));
    const bool  ampBypass   = ampBypassParam->load(std::memory_order_relaxed) > 0.5f;
    const int   ampMode     = static_cast<int>(ampModeParam->load(std::memory_order_relaxed));
    const int   ampOs       = static_cast<int>(ampOsParam->load(std::memory_order_relaxed));
    const float ampMaster   = ampMasterParam->load(std::memory_order_relaxed);
    const bool  cabBypass   = cabBypassParam->load(std::memory_order_relaxed) > 0.5f;

    return driveBlock.getLatencySamples(driveOs, driveBypass)
         + ampBlock.getLatencySamples(ampMode, ampOs, ampMaster, ampBypass)
         + (cabBypass ? 0 : cabBlock.getLatencySamples())
         + outputBlock.getLatencySamples();
}

void GodEyeAudioProcessor::recalculateLatency()
{
    const int latency = computeCurrentLatencySamples();
    desiredLatencySamples.store(latency, std::memory_order_relaxed);
    totalLatencySamples.store(latency, std::memory_order_relaxed);
    setLatencySamples(latency);
}

void GodEyeAudioProcessor::setUserSettings(const UserSettings& settings)
{
    userSettings = settings;
    midiMapper.setChannelFilter(settings.midiChannelFilter);
    midiLearnManager.saveUserSettings(settings);
}

bool GodEyeAudioProcessor::importAndLoadCapture(const juce::File& file)
{
    const auto ref = assetStorage.importAsset(file, AssetKind::Capture);
    if (ref.isEmpty())
        return false;

    presetManager.clearWarnings();
    presetManager.applyCaptureRefOnly(ref, userSettings.interfaceFullScaleDbu);
    return true;
}

bool GodEyeAudioProcessor::importAndLoadIr(const juce::File& file)
{
    const auto ref = assetStorage.importAsset(file, AssetKind::ImpulseResponse);
    if (ref.isEmpty())
        return false;

    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::cabModel)))
        p->setValueNotifyingHost(p->convertTo0to1(4.0f)); // Custom IR

    presetManager.clearWarnings();
    presetManager.applyIrRefOnly(ref);
    return true;
}

void GodEyeAudioProcessor::selectBuiltInAmpModel(int index)
{
    const int clamped = std::clamp(index, 0, 3);
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::ampVoicing)))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(clamped)));

    static const char* kBundledCaps[4] = {
        "bundled:godeye_clean_studio",
        "bundled:godeye_crunch_plexi",
        "bundled:godeye_rhythm_modern",
        "bundled:godeye_crunch_lead"
    };
    const AssetRef capRef { {}, {}, kBundledCaps[clamped] };
    presetManager.clearWarnings();
    presetManager.applyCaptureRefOnly(capRef, userSettings.interfaceFullScaleDbu);
}

void GodEyeAudioProcessor::selectBuiltInCabModel(int index)
{
    const int clamped = std::clamp(index, 0, 3);
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::cabModel)))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(clamped)));

    static const char* kBundledIrs[4] = {
        "bundled:godeye_1x12_combo",
        "bundled:godeye_2x12_vintage",
        "bundled:godeye_4x12_classic",
        "bundled:godeye_4x12_modern"
    };
    const AssetRef irRef { {}, {}, kBundledIrs[clamped] };
    presetManager.clearWarnings();
    presetManager.applyIrRefOnly(irRef);
}

void GodEyeAudioProcessor::handleTapTempo()
{
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double diff  = nowMs - lastTapTimeMs;
    lastTapTimeMs      = nowMs;

    if (diff >= 200.0 && diff <= 1500.0)
    {
        const float bpm = std::clamp(static_cast<float>(60000.0 / diff), 40.0f, 300.0f);
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::tempoBpm)))
            p->setValueNotifyingHost(p->convertTo0to1(bpm));
    }
}

void GodEyeAudioProcessor::processMidiActionsOnMessageThread()
{
    float wahNorm = 0.5f;
    if (midiMapper.consumeWahOverrideForApvts(wahNorm))
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::wahPos)))
            p->setValueNotifyingHost(wahNorm);
    }

    std::array<MidiAction, 32> actions {};
    const int count = midiMapper.popActions(actions.data(), static_cast<int>(actions.size()));
    for (int i = 0; i < count; ++i)
    {
        const auto& act = actions[static_cast<size_t>(i)];
        switch (act.type)
        {
            case MidiActionType::SelectScene:
                presetManager.selectScene(act.value);
                break;

            case MidiActionType::ToggleTuner:
                setTunerOpen(! isTunerOpen());
                break;

            case MidiActionType::TapTempo:
                handleTapTempo();
                break;

            case MidiActionType::ToggleBypass:
                if (const char* pid = MidiLearnManager::getBypassParamIdForIndex(act.value))
                {
                    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(pid)))
                        p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
                }
                break;

            case MidiActionType::ProgramChange:
                presetManager.stepPreset(1, userSettings.interfaceFullScaleDbu);
                break;

            case MidiActionType::LearnedCc:
                midiLearnManager.applyLearnedCc(midiMapper, act.value & 0xff);
                break;

            case MidiActionType::None:
                break;
        }
    }
}

void GodEyeAudioProcessor::timerCallback()
{
    const int desired = desiredLatencySamples.load(std::memory_order_relaxed);
    if (desired != totalLatencySamples.load(std::memory_order_relaxed))
    {
        totalLatencySamples.store(desired, std::memory_order_relaxed);
        setLatencySamples(desired);
    }

    processMidiActionsOnMessageThread();
}

bool GodEyeAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::stereo())
        return false;

    return mainIn == juce::AudioChannelSet::mono()
        || mainIn == juce::AudioChannelSet::stereo();
}

void GodEyeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();

    // Parse MIDI CCs & Program Changes with zero allocations
    midiMapper.processMidi(midiMessages);
    midiMessages.clear();

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels == 0)
        return;

    const int totalInChannels  = getTotalNumInputChannels();
    const int totalOutChannels = getTotalNumOutputChannels();
    for (int ch = totalInChannels; ch < totalOutChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    // Resolve tempo (host DAW BPM if available, else internal tempo_bpm)
    double bpm = static_cast<double>(tempoBpmParam->load(std::memory_order_relaxed));
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto hostBpm = pos->getBpm())
            {
                if (*hostBpm >= 40.0 && *hostBpm <= 300.0)
                    bpm = *hostBpm;
            }
        }
    }
    effectiveBpm.store(bpm, std::memory_order_relaxed);

    const int   channelChoice = static_cast<int>(inChannelParam->load(std::memory_order_relaxed));
    const float inTrimDb      = inTrimDbParam->load(std::memory_order_relaxed);

    GateParams gateParams;
    gateParams.bypass    = gateBypassParam->load(std::memory_order_relaxed) > 0.5f;
    gateParams.threshDb  = gateThreshDbParam->load(std::memory_order_relaxed);
    gateParams.attackMs  = gateAttackMsParam->load(std::memory_order_relaxed);
    gateParams.holdMs    = gateHoldMsParam->load(std::memory_order_relaxed);
    gateParams.releaseMs = gateReleaseMsParam->load(std::memory_order_relaxed);

    WahParams wahParams;
    wahParams.bypass     = wahBypassParam->load(std::memory_order_relaxed) > 0.5f;
    wahParams.mode       = static_cast<int>(wahModeParam->load(std::memory_order_relaxed));
    wahParams.pos        = midiMapper.hasActiveWahOverride()
                             ? midiMapper.getWahOverrideValue()
                             : wahPosParam->load(std::memory_order_relaxed);
    wahParams.q          = wahQParam->load(std::memory_order_relaxed);
    wahParams.levelDb    = wahLevelDbParam->load(std::memory_order_relaxed);
    wahParams.autoRateHz = wahAutoRateHzParam->load(std::memory_order_relaxed);

    CompParams compParams;
    compParams.bypass    = compBypassParam->load(std::memory_order_relaxed) > 0.5f;
    compParams.threshDb  = compThreshDbParam->load(std::memory_order_relaxed);
    compParams.ratio     = compRatioParam->load(std::memory_order_relaxed);
    compParams.attackMs  = compAttackMsParam->load(std::memory_order_relaxed);
    compParams.releaseMs = compReleaseMsParam->load(std::memory_order_relaxed);
    compParams.makeupDb  = compMakeupDbParam->load(std::memory_order_relaxed);
    compParams.mixPct    = compMixParam->load(std::memory_order_relaxed);
    compParams.softKnee  = compSoftKneeParam->load(std::memory_order_relaxed) > 0.5f;

    DriveParams driveParams;
    driveParams.bypass   = driveBypassParam->load(std::memory_order_relaxed) > 0.5f;
    driveParams.gain     = driveGainParam->load(std::memory_order_relaxed);
    driveParams.tone     = driveToneParam->load(std::memory_order_relaxed);
    driveParams.level    = driveLevelParam->load(std::memory_order_relaxed);
    driveParams.lowCutHz = driveLowCutHzParam->load(std::memory_order_relaxed);
    driveParams.midDb    = driveMidDbParam->load(std::memory_order_relaxed);
    driveParams.osChoice = static_cast<int>(driveOsParam->load(std::memory_order_relaxed));

    AmpParams ampParams;
    ampParams.bypass   = ampBypassParam->load(std::memory_order_relaxed) > 0.5f;
    ampParams.mode     = static_cast<int>(ampModeParam->load(std::memory_order_relaxed));
    ampParams.voicing  = static_cast<int>(ampVoicingParam->load(std::memory_order_relaxed));
    ampParams.trimDb   = ampTrimDbParam->load(std::memory_order_relaxed);
    ampParams.gain     = ampGainParam->load(std::memory_order_relaxed);
    ampParams.bass     = ampBassParam->load(std::memory_order_relaxed);
    ampParams.mid      = ampMidParam->load(std::memory_order_relaxed);
    ampParams.treble   = ampTrebleParam->load(std::memory_order_relaxed);
    ampParams.presence = ampPresenceParam->load(std::memory_order_relaxed);
    ampParams.depth    = ampDepthParam->load(std::memory_order_relaxed);
    ampParams.master   = ampMasterParam->load(std::memory_order_relaxed);
    ampParams.outputDb = ampOutputDbParam->load(std::memory_order_relaxed);
    ampParams.bright   = ampBrightParam->load(std::memory_order_relaxed) > 0.5f;
    ampParams.tight    = ampTightParam->load(std::memory_order_relaxed) > 0.5f;
    ampParams.sag      = ampSagParam->load(std::memory_order_relaxed) > 0.5f;
    ampParams.deep     = ampDeepParam->load(std::memory_order_relaxed) > 0.5f;
    ampParams.osChoice = static_cast<int>(ampOsParam->load(std::memory_order_relaxed));

    EqParams eqParams;
    eqParams.bypass    = eqBypassParam->load(std::memory_order_relaxed) > 0.5f;
    eqParams.lowCutHz  = eqLowCutHzParam->load(std::memory_order_relaxed);
    eqParams.highCutHz = eqHighCutHzParam->load(std::memory_order_relaxed);
    for (size_t b = 0; b < 5; ++b)
    {
        eqParams.bands[b].freqHz = eqBandParams[b].freqHz->load(std::memory_order_relaxed);
        eqParams.bands[b].gainDb = eqBandParams[b].gainDb->load(std::memory_order_relaxed);
        eqParams.bands[b].q      = eqBandParams[b].q->load(std::memory_order_relaxed);
    }

    CabParams cabParams;
    cabParams.bypass    = cabBypassParam->load(std::memory_order_relaxed) > 0.5f;
    cabParams.micType   = static_cast<int>(cabMicParam->load(std::memory_order_relaxed));
    cabParams.lowCutHz  = cabLowCutHzParam->load(std::memory_order_relaxed);
    cabParams.highCutHz = cabHighCutHzParam->load(std::memory_order_relaxed);
    cabParams.roomPct   = cabRoomParam->load(std::memory_order_relaxed);
    cabParams.mixPct    = cabMixParam->load(std::memory_order_relaxed);
    cabParams.levelDb   = cabLevelDbParam->load(std::memory_order_relaxed);

    ChorusParams chorusParams;
    chorusParams.bypass  = chorusBypassParam->load(std::memory_order_relaxed) > 0.5f;
    chorusParams.type    = static_cast<int>(chorusTypeParam->load(std::memory_order_relaxed));
    chorusParams.rateHz  = chorusRateHzParam->load(std::memory_order_relaxed);
    chorusParams.depth   = chorusDepthParam->load(std::memory_order_relaxed);
    chorusParams.mix     = chorusMixParam->load(std::memory_order_relaxed);
    chorusParams.delayMs = chorusDelayMsParam->load(std::memory_order_relaxed);

    DelayParams delayParams;
    delayParams.bypass      = delayBypassParam->load(std::memory_order_relaxed) > 0.5f;
    delayParams.type        = static_cast<int>(delayTypeParam->load(std::memory_order_relaxed));
    delayParams.timeMs      = delayTimeMsParam->load(std::memory_order_relaxed);
    delayParams.sync        = delaySyncParam->load(std::memory_order_relaxed) > 0.5f;
    delayParams.pingPong    = delayPingPongParam->load(std::memory_order_relaxed) > 0.5f;
    delayParams.divIndex    = static_cast<int>(delayDivParam->load(std::memory_order_relaxed));
    delayParams.feedbackPct = delayFeedbackParam->load(std::memory_order_relaxed);
    delayParams.mixPct      = delayMixParam->load(std::memory_order_relaxed);
    delayParams.modPct      = delayModParam->load(std::memory_order_relaxed);
    delayParams.duckPct     = delayDuckParam->load(std::memory_order_relaxed);
    delayParams.tone        = delayToneParam->load(std::memory_order_relaxed);
    delayParams.bpm         = bpm;

    ReverbParams reverbParams;
    reverbParams.bypass     = reverbBypassParam->load(std::memory_order_relaxed) > 0.5f;
    reverbParams.type       = static_cast<int>(reverbTypeParam->load(std::memory_order_relaxed));
    reverbParams.decayS     = reverbDecaySParam->load(std::memory_order_relaxed);
    reverbParams.predelayMs = reverbPredelayMsParam->load(std::memory_order_relaxed);
    reverbParams.sizePct    = reverbSizeParam->load(std::memory_order_relaxed);
    reverbParams.dampPct    = reverbDampParam->load(std::memory_order_relaxed);
    reverbParams.mixPct     = reverbMixParam->load(std::memory_order_relaxed);
    reverbParams.tone       = reverbToneParam->load(std::memory_order_relaxed);

    const float masterDb = outMasterParam->load(std::memory_order_relaxed);
    const bool limiterOn = outLimiterParam->load(std::memory_order_relaxed) > 0.5f;

    tunerEngine.setReferenceHz(tunerRefHzParam->load(std::memory_order_relaxed));
    const bool muteForTuner = tunerOpen.load(std::memory_order_relaxed)
                           && (tunerMuteParam->load(std::memory_order_relaxed) > 0.5f);
    tunerMuteGain.setTargetValue(muteForTuner ? 0.0f : 1.0f);

    desiredLatencySamples.store(computeCurrentLatencySamples(), std::memory_order_relaxed);

    const int maxChunk = std::max(1, monoWorkBuffer.getNumSamples());
    float* monoPtr     = monoWorkBuffer.getWritePointer(0);

    int offset = 0;
    while (offset < numSamples)
    {
        const int chunk = std::min(numSamples - offset, maxChunk);

        const float* inPtrs[2] = {
            buffer.getReadPointer(0) + offset,
            numChannels > 1 ? buffer.getReadPointer(1) + offset : nullptr
        };
        juce::AudioBuffer<float> inSlice(const_cast<float* const*>(inPtrs), numChannels > 1 ? 2 : 1, chunk);

        // Fixed 11-block chain: IN (+Gate) -> Tuner -> WAH -> COMP -> DRIVE -> AMP -> EQ
        inputBlock.process(inSlice, monoPtr, chunk, channelChoice, inTrimDb);
        tunerEngine.pushSamples(monoPtr, chunk);
        gateBlock.process(monoPtr, chunk, gateParams);
        wahBlock.process(monoPtr, chunk, wahParams);
        compBlock.process(monoPtr, chunk, compParams);
        driveBlock.process(monoPtr, chunk, driveParams);
        ampBlock.process(monoPtr, chunk, ampParams);
        eqBlock.process(monoPtr, chunk, eqParams);

        // Stereo widening: CAB -> CHORUS -> DELAY -> REVERB -> OUT
        float* outPtrs[2] = {
            buffer.getWritePointer(0) + offset,
            numChannels > 1 ? buffer.getWritePointer(1) + offset : nullptr
        };
        juce::AudioBuffer<float> outSlice(outPtrs, numChannels > 1 ? 2 : 1, chunk);

        cabBlock.process(monoPtr, outSlice, chunk, cabParams);
        chorusBlock.process(outPtrs[0], outPtrs[1], chunk, chorusParams);
        delayBlock.process(outPtrs[0], outPtrs[1], chunk, delayParams);
        reverbBlock.process(outPtrs[0], outPtrs[1], chunk, reverbParams);
        outputBlock.process(outSlice, chunk, masterDb, limiterOn);

        for (int i = 0; i < chunk; ++i)
        {
            float scale = tunerMuteGain.getNextValue();
            if (startupFadeSamplesRemaining > 0)
            {
                const int done = startupFadeTotalSamples - startupFadeSamplesRemaining;
                const float t  = static_cast<float>(done) / static_cast<float>(startupFadeTotalSamples);
                scale *= 0.5f * (1.0f - std::cos(kPi * t));
                --startupFadeSamplesRemaining;
            }

            outPtrs[0][i] *= scale;
            if (outPtrs[1] != nullptr)
                outPtrs[1][i] *= scale;
        }

        offset += chunk;
    }

    currentBlockSize.store(numSamples, std::memory_order_relaxed);

    const auto elapsedTicks = juce::Time::getHighResolutionTicks() - startTicks;
    const double elapsedSec = juce::Time::highResolutionTicksToSeconds(elapsedTicks);
    const double sr         = currentSampleRateHz.load(std::memory_order_relaxed);
    const double budgetSec  = static_cast<double>(numSamples) / (sr > 0.0 ? sr : 48000.0);
    const float instantPct  = budgetSec > 0.0
                                  ? static_cast<float>(std::clamp((elapsedSec / budgetSec) * 100.0, 0.0, 100.0))
                                  : 0.0f;
    cpuLoadEma = 0.85f * cpuLoadEma + 0.15f * instantPct;
    cpuLoadPercent.store(cpuLoadEma, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* GodEyeAudioProcessor::createEditor()
{
    return new GodEyeAudioProcessorEditor(*this);
}

void GodEyeAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = presetManager.createStateXml())
        copyXmlToBinary(*xml, destData);
}

void GodEyeAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> root(getXmlFromBinary(data, sizeInBytes));
    if (root == nullptr)
        return;

    if (! presetManager.restoreFromStateXml(*root, userSettings.interfaceFullScaleDbu))
    {
        if (root->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*root));
    }
}

} // namespace godeye

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new godeye::GodEyeAudioProcessor();
}
