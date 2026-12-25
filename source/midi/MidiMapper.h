#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

namespace godeye
{

enum class MidiActionType : std::uint8_t
{
    None = 0,
    SelectScene,     // value = 0..3 (A..D)
    ToggleTuner,     // value = 0
    TapTempo,        // value = 0
    ToggleBypass,    // value = block index 0..9 (Wah..Gate)
    ProgramChange,   // value = program 0..127
    LearnedCc        // value = (channel << 8) | ccNumber
};

struct MidiAction
{
    MidiActionType type  = MidiActionType::None;
    int            value = 0;
};

struct CcRule
{
    bool           enabled = false;
    int            cc      = -1;
    MidiActionType action  = MidiActionType::None;
    int            arg     = 0;
    bool           isContinuousWah = false;
};

/**
 * Lock-free, zero-allocation MIDI parser for processBlock().
 * Discrete actions go into an SPSC AbstractFifo; continuous expression CC updates
 * an atomic overlay read directly by WahBlock and mirrored to APVTS at ~60 Hz.
 */
class MidiMapper
{
public:
    static constexpr int kActionQueueCap = 64;
    static constexpr int kMaxCcRules     = 32;

    MidiMapper();

    void loadDefaultMappings() noexcept;

    /** Sets MIDI channel filter: 0 = Omni, 1..16 = specific channel. */
    void setChannelFilter(int ch) noexcept { channelFilter.store(ch, std::memory_order_relaxed); }
    int  getChannelFilter() const noexcept { return channelFilter.load(std::memory_order_relaxed); }

    void armLearn(bool armed) noexcept { learnArmed.store(armed, std::memory_order_relaxed); }
    bool isLearnArmed() const noexcept { return learnArmed.load(std::memory_order_relaxed); }

    /** Replaces CC rule table safely off the audio thread (atomic copy-swap via active slot). */
    void setCcRules(const std::array<CcRule, kMaxCcRules>& rules) noexcept;
    std::array<CcRule, kMaxCcRules> getCcRules() const noexcept;

    /** Called on the audio thread: parses MIDI without allocations or locks. */
    void processMidi(const juce::MidiBuffer& midiMessages) noexcept;

    /** Drained by the message thread (~60 Hz). */
    int popActions(MidiAction* dest, int maxCount) noexcept;

    /** Continuous expression override (e.g. CC 11 -> wah_pos). */
    bool  consumeWahOverrideForApvts(float& outNorm01) noexcept;
    bool  hasActiveWahOverride() const noexcept { return wahOverrideActive.load(std::memory_order_relaxed); }
    float getWahOverrideValue() const noexcept { return wahOverrideValue.load(std::memory_order_relaxed); }
    void  clearWahOverride() noexcept { wahOverrideActive.store(false, std::memory_order_relaxed); }

    std::uint32_t getActivityCounter() const noexcept { return activityCounter.load(std::memory_order_relaxed); }

private:
    void pushAction(MidiAction action) noexcept;

    std::atomic<int>  channelFilter { 0 }; // 0 = Omni
    std::atomic<bool> learnArmed    { false };

    // Double-buffered rule tables for wait-free audio-thread reads
    std::array<std::array<CcRule, kMaxCcRules>, 2> ruleBuffers {};
    std::atomic<int> activeRuleBufIdx { 0 };

    juce::AbstractFifo actionFifo { kActionQueueCap };
    std::array<MidiAction, kActionQueueCap> actionRing {};

    std::atomic<bool>          wahOverrideActive     { false };
    std::atomic<float>         wahOverrideValue      { 0.5f };
    std::atomic<bool>          wahApvtsSyncPending   { false };
    std::atomic<std::uint32_t> activityCounter       { 0 };
};

} // namespace godeye
