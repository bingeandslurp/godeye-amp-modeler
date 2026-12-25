#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace godeye
{

inline constexpr int kStateVersion = 1;

namespace ParamIDs
{
    // IN
    inline constexpr const char* inChannel = "in_channel";
    inline constexpr const char* inTrimDb  = "in_trim_db";

    // Gate (lives in IN block; threshold linked to Amp panel GATE knob)
    inline constexpr const char* gateBypass    = "gate_bypass";
    inline constexpr const char* gateThreshDb  = "gate_thresh_db";
    inline constexpr const char* gateAttackMs  = "gate_attack_ms";
    inline constexpr const char* gateHoldMs    = "gate_hold_ms";
    inline constexpr const char* gateReleaseMs = "gate_release_ms";

    // Wah
    inline constexpr const char* wahBypass     = "wah_bypass";
    inline constexpr const char* wahMode       = "wah_mode";
    inline constexpr const char* wahPos        = "wah_pos";
    inline constexpr const char* wahQ          = "wah_q";
    inline constexpr const char* wahLevelDb    = "wah_level_db";
    inline constexpr const char* wahAutoRateHz = "wah_auto_rate_hz";

    // Compressor
    inline constexpr const char* compBypass    = "comp_bypass";
    inline constexpr const char* compThreshDb  = "comp_thresh_db";
    inline constexpr const char* compRatio     = "comp_ratio";
    inline constexpr const char* compAttackMs  = "comp_attack_ms";
    inline constexpr const char* compReleaseMs = "comp_release_ms";
    inline constexpr const char* compMakeupDb  = "comp_makeup_db";
    inline constexpr const char* compMix       = "comp_mix";
    inline constexpr const char* compSoftKnee  = "comp_soft_knee";

    // Drive
    inline constexpr const char* driveBypass   = "drive_bypass";
    inline constexpr const char* driveGain     = "drive_gain";
    inline constexpr const char* driveTone     = "drive_tone";
    inline constexpr const char* driveLevel    = "drive_level";
    inline constexpr const char* driveLowCutHz = "drive_lowcut_hz";
    inline constexpr const char* driveMidDb    = "drive_mid_db";
    inline constexpr const char* driveOs       = "drive_os";

    // Amp
    inline constexpr const char* ampBypass   = "amp_bypass";
    inline constexpr const char* ampMode     = "amp_mode";
    inline constexpr const char* ampVoicing  = "amp_voicing";
    inline constexpr const char* ampTrimDb   = "amp_trim_db";
    inline constexpr const char* ampGain     = "amp_gain";
    inline constexpr const char* ampBass     = "amp_bass";
    inline constexpr const char* ampMid      = "amp_mid";
    inline constexpr const char* ampTreble   = "amp_treble";
    inline constexpr const char* ampPresence = "amp_presence";
    inline constexpr const char* ampDepth    = "amp_depth";
    inline constexpr const char* ampMaster   = "amp_master";
    inline constexpr const char* ampOutputDb = "amp_output_db";
    inline constexpr const char* ampBright   = "amp_bright";
    inline constexpr const char* ampTight    = "amp_tight";
    inline constexpr const char* ampSag      = "amp_sag";
    inline constexpr const char* ampDeep     = "amp_deep";
    inline constexpr const char* ampOs       = "amp_os";

    // EQ (5-band mono post-amp, pre-cab)
    inline constexpr const char* eqBypass     = "eq_bypass";
    inline constexpr const char* eqLowCutHz   = "eq_lowcut_hz";
    inline constexpr const char* eqHighCutHz  = "eq_highcut_hz";
    inline constexpr const char* eqB1FreqHz   = "eq_b1_freq_hz";
    inline constexpr const char* eqB1GainDb   = "eq_b1_gain_db";
    inline constexpr const char* eqB1Q        = "eq_b1_q";
    inline constexpr const char* eqB2FreqHz   = "eq_b2_freq_hz";
    inline constexpr const char* eqB2GainDb   = "eq_b2_gain_db";
    inline constexpr const char* eqB2Q        = "eq_b2_q";
    inline constexpr const char* eqB3FreqHz   = "eq_b3_freq_hz";
    inline constexpr const char* eqB3GainDb   = "eq_b3_gain_db";
    inline constexpr const char* eqB3Q        = "eq_b3_q";
    inline constexpr const char* eqB4FreqHz   = "eq_b4_freq_hz";
    inline constexpr const char* eqB4GainDb   = "eq_b4_gain_db";
    inline constexpr const char* eqB4Q        = "eq_b4_q";
    inline constexpr const char* eqB5FreqHz   = "eq_b5_freq_hz";
    inline constexpr const char* eqB5GainDb   = "eq_b5_gain_db";
    inline constexpr const char* eqB5Q        = "eq_b5_q";

    // Cab
    inline constexpr const char* cabBypass    = "cab_bypass";
    inline constexpr const char* cabModel     = "cab_model";
    inline constexpr const char* cabMic       = "cab_mic";
    inline constexpr const char* cabLowCutHz  = "cab_lowcut_hz";
    inline constexpr const char* cabHighCutHz = "cab_highcut_hz";
    inline constexpr const char* cabRoom      = "cab_room";
    inline constexpr const char* cabMix       = "cab_mix";
    inline constexpr const char* cabLevelDb   = "cab_level_db";

    // Chorus
    inline constexpr const char* chorusBypass  = "chorus_bypass";
    inline constexpr const char* chorusType    = "chorus_type";
    inline constexpr const char* chorusRateHz  = "chorus_rate_hz";
    inline constexpr const char* chorusDepth   = "chorus_depth";
    inline constexpr const char* chorusMix     = "chorus_mix";
    inline constexpr const char* chorusDelayMs = "chorus_delay_ms";

    // Delay
    inline constexpr const char* delayBypass   = "delay_bypass";
    inline constexpr const char* delayType     = "delay_type";
    inline constexpr const char* delayTimeMs   = "delay_time_ms";
    inline constexpr const char* delaySync     = "delay_sync";
    inline constexpr const char* delayPingPong = "delay_pingpong";
    inline constexpr const char* delayDiv      = "delay_div";
    inline constexpr const char* delayFeedback = "delay_feedback";
    inline constexpr const char* delayMix      = "delay_mix";
    inline constexpr const char* delayMod      = "delay_mod";
    inline constexpr const char* delayDuck     = "delay_duck";
    inline constexpr const char* delayTone     = "delay_tone";

    // Reverb
    inline constexpr const char* reverbBypass     = "reverb_bypass";
    inline constexpr const char* reverbType       = "reverb_type";
    inline constexpr const char* reverbDecayS     = "reverb_decay_s";
    inline constexpr const char* reverbPredelayMs = "reverb_predelay_ms";
    inline constexpr const char* reverbSize       = "reverb_size";
    inline constexpr const char* reverbDamp       = "reverb_damp";
    inline constexpr const char* reverbMix        = "reverb_mix";
    inline constexpr const char* reverbTone       = "reverb_tone";

    // OUT
    inline constexpr const char* outMasterDb = "out_master_db";
    inline constexpr const char* outLimiter  = "out_limiter";

    // Global
    inline constexpr const char* tempoBpm   = "tempo_bpm";
    inline constexpr const char* tunerRefHz = "tuner_ref_hz";
    inline constexpr const char* tunerMute  = "tuner_mute";
} // namespace ParamIDs

/** Builds the complete permanent v1 APVTS parameter layout (Appendix A). */
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace godeye
