#include "state/Parameters.h"

#include <cmath>

namespace godeye
{
namespace
{

using APVTS = juce::AudioProcessorValueTreeState;

juce::NormalisableRange<float> makeRange(float start, float end, float interval = 0.01f, float skew = 1.0f)
{
    return { start, end, interval, skew };
}

juce::NormalisableRange<float> makeFreqRange(float startHz, float endHz, float centreHz)
{
    juce::NormalisableRange<float> range(startHz, endHz, 0.1f);
    range.setSkewForCentre(centreHz);
    return range;
}

void addFloat(APVTS::ParameterLayout& layout,
              const char* id,
              const juce::String& name,
              juce::NormalisableRange<float> range,
              float defaultValue,
              const juce::String& label = {})
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(id, 1),
        name,
        range,
        defaultValue,
        juce::AudioParameterFloatAttributes().withLabel(label)));
}

void addBool(APVTS::ParameterLayout& layout,
             const char* id,
             const juce::String& name,
             bool defaultValue)
{
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID(id, 1),
        name,
        defaultValue));
}

void addChoice(APVTS::ParameterLayout& layout,
               const char* id,
               const juce::String& name,
               const juce::StringArray& choices,
               int defaultIndex)
{
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(id, 1),
        name,
        choices,
        defaultIndex));
}

void addInAndGateParams(APVTS::ParameterLayout& layout)
{
    addChoice(layout, ParamIDs::inChannel, "In Channel", { "Ch 1", "Ch 2", "1+2 Sum" }, 0);
    addFloat(layout, ParamIDs::inTrimDb, "In Trim", makeRange(-24.0f, 24.0f, 0.1f), 0.0f, "dB");

    addBool(layout, ParamIDs::gateBypass, "Gate Bypass", false);
    addFloat(layout, ParamIDs::gateThreshDb, "Gate Threshold", makeRange(-90.0f, -10.0f, 0.5f), -62.0f, "dB");
    addFloat(layout, ParamIDs::gateAttackMs, "Gate Attack", makeRange(0.5f, 50.0f, 0.1f, 0.5f), 1.0f, "ms");
    addFloat(layout, ParamIDs::gateHoldMs, "Gate Hold", makeRange(10.0f, 500.0f, 1.0f, 0.5f), 20.0f, "ms");
    addFloat(layout, ParamIDs::gateReleaseMs, "Gate Release", makeRange(20.0f, 1000.0f, 1.0f, 0.5f), 80.0f, "ms");
}

void addWahParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::wahBypass, "Wah Bypass", true);
    addChoice(layout, ParamIDs::wahMode, "Wah Mode", { "Pedal", "Auto" }, 0);
    addFloat(layout, ParamIDs::wahPos, "Wah Position", makeRange(0.0f, 1.0f, 0.005f), 0.5f);
    addFloat(layout, ParamIDs::wahQ, "Wah Q", makeRange(1.0f, 10.0f, 0.05f), 4.5f);
    addFloat(layout, ParamIDs::wahLevelDb, "Wah Level", makeRange(-12.0f, 12.0f, 0.1f), 0.0f, "dB");
    addFloat(layout, ParamIDs::wahAutoRateHz, "Wah Auto Rate", makeRange(0.1f, 10.0f, 0.05f, 0.5f), 1.2f, "Hz");
}

void addCompParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::compBypass, "Comp Bypass", false);
    addFloat(layout, ParamIDs::compThreshDb, "Comp Threshold", makeRange(-60.0f, 0.0f, 0.5f), -24.0f, "dB");
    addFloat(layout, ParamIDs::compRatio, "Comp Ratio", makeRange(1.0f, 20.0f, 0.1f, 0.5f), 4.0f, ":1");
    addFloat(layout, ParamIDs::compAttackMs, "Comp Attack", makeRange(1.0f, 100.0f, 0.5f, 0.5f), 12.0f, "ms");
    addFloat(layout, ParamIDs::compReleaseMs, "Comp Release", makeRange(20.0f, 1000.0f, 1.0f, 0.5f), 180.0f, "ms");
    addFloat(layout, ParamIDs::compMakeupDb, "Comp Makeup", makeRange(0.0f, 24.0f, 0.1f), 3.0f, "dB");
    addFloat(layout, ParamIDs::compMix, "Comp Mix", makeRange(0.0f, 100.0f, 1.0f), 100.0f, "%");
    addBool(layout, ParamIDs::compSoftKnee, "Comp Soft Knee", true);
}

void addDriveParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::driveBypass, "Drive Bypass", false);
    addFloat(layout, ParamIDs::driveGain, "Drive Gain", makeRange(0.0f, 10.0f, 0.05f), 5.5f);
    addFloat(layout, ParamIDs::driveTone, "Drive Tone", makeRange(0.0f, 10.0f, 0.05f), 5.0f);
    addFloat(layout, ParamIDs::driveLevel, "Drive Level", makeRange(0.0f, 10.0f, 0.05f), 6.0f);
    addFloat(layout, ParamIDs::driveLowCutHz, "Drive Low Cut", makeFreqRange(20.0f, 500.0f, 120.0f), 120.0f, "Hz");
    addFloat(layout, ParamIDs::driveMidDb, "Drive Mid Boost", makeRange(-6.0f, 6.0f, 0.1f), 3.0f, "dB");
    addChoice(layout, ParamIDs::driveOs, "Drive Oversampling", { "2x", "4x" }, 1);
}

void addAmpParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::ampBypass, "Amp Bypass", false);
    addChoice(layout, ParamIDs::ampMode, "Amp Mode", { "NAM Capture", "GodEye Tube" }, 0);
    addChoice(layout, ParamIDs::ampVoicing, "Amp Model", { "Clean Studio", "Crunch Plexi", "Tight Rhythm", "Cathedral Lead" }, 3);
    addFloat(layout, ParamIDs::ampTrimDb, "Amp Input Trim", makeRange(-12.0f, 12.0f, 0.1f), 1.5f, "dB");
    addFloat(layout, ParamIDs::ampGain, "Amp Gain", makeRange(0.0f, 10.0f, 0.05f), 6.8f);
    addFloat(layout, ParamIDs::ampBass, "Amp Bass", makeRange(0.0f, 10.0f, 0.05f), 5.5f);
    addFloat(layout, ParamIDs::ampMid, "Amp Mid", makeRange(0.0f, 10.0f, 0.05f), 4.2f);
    addFloat(layout, ParamIDs::ampTreble, "Amp Treble", makeRange(0.0f, 10.0f, 0.05f), 6.2f);
    addFloat(layout, ParamIDs::ampPresence, "Amp Presence", makeRange(0.0f, 10.0f, 0.05f), 5.0f);
    addFloat(layout, ParamIDs::ampDepth, "Amp Depth", makeRange(0.0f, 10.0f, 0.05f), 3.8f);
    addFloat(layout, ParamIDs::ampMaster, "Amp Master", makeRange(0.0f, 10.0f, 0.05f), 6.0f);
    addFloat(layout, ParamIDs::ampOutputDb, "Amp Output Level", makeRange(-24.0f, 12.0f, 0.1f), -4.5f, "dB");
    addBool(layout, ParamIDs::ampBright, "Amp Bright", true);
    addBool(layout, ParamIDs::ampTight, "Amp Tight", true);
    addBool(layout, ParamIDs::ampSag, "Amp Sag", false);
    addBool(layout, ParamIDs::ampDeep, "Amp Deep", false);
    addChoice(layout, ParamIDs::ampOs, "Amp Oversampling", { "2x", "4x" }, 1);
}

void addEqBand(APVTS::ParameterLayout& layout,
               const char* freqId, const char* gainId, const char* qId,
               const juce::String& bandName,
               float minHz, float maxHz, float defaultHz,
               float defaultGainDb, float maxQ, float defaultQ)
{
    const float centreHz = std::sqrt(minHz * maxHz);
    addFloat(layout, freqId, bandName + " Freq", makeFreqRange(minHz, maxHz, centreHz), defaultHz, "Hz");
    addFloat(layout, gainId, bandName + " Gain", makeRange(-15.0f, 15.0f, 0.1f), defaultGainDb, "dB");
    addFloat(layout, qId, bandName + " Q", makeRange(0.3f, maxQ, 0.05f, 0.6f), defaultQ);
}

void addEqParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::eqBypass, "EQ Bypass", true);
    addFloat(layout, ParamIDs::eqLowCutHz, "EQ Low Cut", makeFreqRange(20.0f, 500.0f, 100.0f), 80.0f, "Hz");
    addFloat(layout, ParamIDs::eqHighCutHz, "EQ High Cut", makeFreqRange(2000.0f, 20000.0f, 8000.0f), 9500.0f, "Hz");

    addEqBand(layout, ParamIDs::eqB1FreqHz, ParamIDs::eqB1GainDb, ParamIDs::eqB1Q,
              "EQ Band 1", 40.0f, 400.0f, 80.0f, 3.0f, 2.0f, 0.7f);
    addEqBand(layout, ParamIDs::eqB2FreqHz, ParamIDs::eqB2GainDb, ParamIDs::eqB2Q,
              "EQ Band 2", 100.0f, 1000.0f, 250.0f, -2.0f, 5.0f, 1.0f);
    addEqBand(layout, ParamIDs::eqB3FreqHz, ParamIDs::eqB3GainDb, ParamIDs::eqB3Q,
              "EQ Band 3", 300.0f, 3000.0f, 800.0f, 1.0f, 5.0f, 1.0f);
    addEqBand(layout, ParamIDs::eqB4FreqHz, ParamIDs::eqB4GainDb, ParamIDs::eqB4Q,
              "EQ Band 4", 1000.0f, 8000.0f, 2500.0f, 4.0f, 5.0f, 1.0f);
    addEqBand(layout, ParamIDs::eqB5FreqHz, ParamIDs::eqB5GainDb, ParamIDs::eqB5Q,
              "EQ Band 5", 3000.0f, 16000.0f, 7000.0f, -3.0f, 2.0f, 0.7f);
}

void addCabParams(APVTS::ParameterLayout& layout)
{
    addBool(layout, ParamIDs::cabBypass, "Cab Bypass", false);
    addChoice(layout, ParamIDs::cabModel, "Cab Model", { "1x12 Tweed Combo", "2x12 Vintage Open", "4x12 Classic Green", "4x12 Modern V30", "Custom IR" }, 3);
    addChoice(layout, ParamIDs::cabMic, "Cab Mic", { "Dynamic 57 (On-Axis)", "Dynamic 57 (Off-Axis)", "Ribbon 121 (Warm)", "Condenser 414 (Bright)", "Dual 57 + 121" }, 0);
    addFloat(layout, ParamIDs::cabLowCutHz, "Cab Low Cut", makeFreqRange(20.0f, 500.0f, 100.0f), 80.0f, "Hz");
    addFloat(layout, ParamIDs::cabHighCutHz, "Cab High Cut", makeFreqRange(2000.0f, 20000.0f, 8000.0f), 8200.0f, "Hz");
    addFloat(layout, ParamIDs::cabRoom, "Cab Room", makeRange(0.0f, 100.0f, 1.0f), 15.0f, "%");
    addFloat(layout, ParamIDs::cabMix, "Cab Mix", makeRange(0.0f, 100.0f, 1.0f), 100.0f, "%");
    addFloat(layout, ParamIDs::cabLevelDb, "Cab Level", makeRange(-12.0f, 12.0f, 0.1f), 0.0f, "dB");
}

void addModAndTimeParams(APVTS::ParameterLayout& layout)
{
    // Chorus
    addBool(layout, ParamIDs::chorusBypass, "Chorus Bypass", true);
    addChoice(layout, ParamIDs::chorusType, "Chorus Type", { "BBD Analog", "Tri-Chorus", "Dimension" }, 0);
    addFloat(layout, ParamIDs::chorusRateHz, "Chorus Rate", makeRange(0.05f, 10.0f, 0.01f, 0.5f), 0.8f, "Hz");
    addFloat(layout, ParamIDs::chorusDepth, "Chorus Depth", makeRange(0.0f, 100.0f, 1.0f), 45.0f, "%");
    addFloat(layout, ParamIDs::chorusMix, "Chorus Mix", makeRange(0.0f, 100.0f, 1.0f), 30.0f, "%");
    addFloat(layout, ParamIDs::chorusDelayMs, "Chorus Delay", makeRange(3.0f, 20.0f, 0.1f), 8.0f, "ms");

    // Delay
    addBool(layout, ParamIDs::delayBypass, "Delay Bypass", false);
    addChoice(layout, ParamIDs::delayType, "Delay Type", { "Manual", "Digital", "Analog", "Stereo Ping-Pong" }, 2);
    addFloat(layout, ParamIDs::delayTimeMs, "Delay Time", makeRange(20.0f, 2000.0f, 1.0f, 0.5f), 380.0f, "ms");
    addBool(layout, ParamIDs::delaySync, "Delay Sync", false);
    addBool(layout, ParamIDs::delayPingPong, "Delay Ping Pong", false);
    addChoice(layout, ParamIDs::delayDiv, "Delay Division",
              { "1/1", "1/2", "1/4", "1/4d", "1/4t", "1/8", "1/8d", "1/8t", "1/16" }, 6);
    addFloat(layout, ParamIDs::delayFeedback, "Delay Feedback", makeRange(0.0f, 95.0f, 1.0f), 40.0f, "%");
    addFloat(layout, ParamIDs::delayMix, "Delay Mix", makeRange(0.0f, 100.0f, 1.0f), 18.0f, "%");
    addFloat(layout, ParamIDs::delayMod, "Delay Modulation", makeRange(0.0f, 100.0f, 1.0f), 20.0f, "%");
    addFloat(layout, ParamIDs::delayDuck, "Delay Ducking", makeRange(0.0f, 100.0f, 1.0f), 30.0f, "%");
    addFloat(layout, ParamIDs::delayTone, "Delay Tone", makeRange(0.0f, 10.0f, 0.05f), 5.0f);

    // Reverb
    addBool(layout, ParamIDs::reverbBypass, "Reverb Bypass", false);
    addChoice(layout, ParamIDs::reverbType, "Reverb Type", { "Plate", "Hall", "Room", "Cathedral" }, 0);
    addFloat(layout, ParamIDs::reverbDecayS, "Reverb Decay", makeRange(0.2f, 10.0f, 0.05f, 0.5f), 2.4f, "s");
    addFloat(layout, ParamIDs::reverbPredelayMs, "Reverb Pre-Delay", makeRange(0.0f, 200.0f, 1.0f), 20.0f, "ms");
    addFloat(layout, ParamIDs::reverbSize, "Reverb Size", makeRange(0.0f, 100.0f, 1.0f), 60.0f, "%");
    addFloat(layout, ParamIDs::reverbDamp, "Reverb Damping", makeRange(0.0f, 100.0f, 1.0f), 45.0f, "%");
    addFloat(layout, ParamIDs::reverbMix, "Reverb Mix", makeRange(0.0f, 100.0f, 1.0f), 14.0f, "%");
    addFloat(layout, ParamIDs::reverbTone, "Reverb Tone", makeRange(0.0f, 10.0f, 0.05f), 5.5f);
}

void addOutAndGlobalParams(APVTS::ParameterLayout& layout)
{
    addFloat(layout, ParamIDs::outMasterDb, "Master", makeRange(-60.0f, 12.0f, 0.1f, 2.0f), -4.5f, "dB");
    addBool(layout, ParamIDs::outLimiter, "Output Limiter", true);

    addFloat(layout, ParamIDs::tempoBpm, "Tempo", makeRange(40.0f, 300.0f, 0.5f), 120.0f, "BPM");
    addFloat(layout, ParamIDs::tunerRefHz, "Tuner Reference", makeRange(430.0f, 450.0f, 0.5f), 440.0f, "Hz");
    addBool(layout, ParamIDs::tunerMute, "Tuner Mute", true);
}

} // namespace

APVTS::ParameterLayout createParameterLayout()
{
    APVTS::ParameterLayout layout;
    addInAndGateParams(layout);
    addWahParams(layout);
    addCompParams(layout);
    addDriveParams(layout);
    addAmpParams(layout);
    addEqParams(layout);
    addCabParams(layout);
    addModAndTimeParams(layout);
    addOutAndGlobalParams(layout);
    return layout;
}

} // namespace godeye
