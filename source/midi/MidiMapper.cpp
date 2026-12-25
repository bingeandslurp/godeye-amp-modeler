#include "midi/MidiMapper.h"

#include <algorithm>

namespace godeye
{

MidiMapper::MidiMapper()
{
    loadDefaultMappings();
}

void MidiMapper::loadDefaultMappings() noexcept
{
    std::array<CcRule, kMaxCcRules> defaults {};
    size_t idx = 0;

    // CC 20-23 = Scene A-D
    for (int s = 0; s < 4; ++s)
        defaults[idx++] = { true, 20 + s, MidiActionType::SelectScene, s, false };

    // CC 24 = Tuner, CC 25 = Tap Tempo
    defaults[idx++] = { true, 24, MidiActionType::ToggleTuner, 0, false };
    defaults[idx++] = { true, 25, MidiActionType::TapTempo, 0, false };

    // CC 11 = Expression (wah_pos)
    defaults[idx++] = { true, 11, MidiActionType::None, 0, true };

    // CC 30-39 = Bypass toggles: Wah, Comp, Drive, Amp, EQ, Cab, Chorus, Delay, Reverb, Gate
    for (int b = 0; b < 10; ++b)
        defaults[idx++] = { true, 30 + b, MidiActionType::ToggleBypass, b, false };

    setCcRules(defaults);
}

void MidiMapper::setCcRules(const std::array<CcRule, kMaxCcRules>& rules) noexcept
{
    const int nextBuf = 1 - activeRuleBufIdx.load(std::memory_order_acquire);
    ruleBuffers[static_cast<size_t>(nextBuf)] = rules;
    activeRuleBufIdx.store(nextBuf, std::memory_order_release);
}

std::array<CcRule, MidiMapper::kMaxCcRules> MidiMapper::getCcRules() const noexcept
{
    const int idx = activeRuleBufIdx.load(std::memory_order_acquire);
    return ruleBuffers[static_cast<size_t>(idx)];
}

void MidiMapper::pushAction(MidiAction action) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    actionFifo.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        actionRing[static_cast<size_t>(start1)] = action;
        actionFifo.finishedWrite(1);
    }
}

int MidiMapper::popActions(MidiAction* dest, int maxCount) noexcept
{
    if (dest == nullptr || maxCount <= 0)
        return 0;

    const int ready = std::min(maxCount, actionFifo.getNumReady());
    if (ready <= 0)
        return 0;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    actionFifo.prepareToRead(ready, start1, size1, start2, size2);

    int out = 0;
    for (int i = 0; i < size1; ++i)
        dest[out++] = actionRing[static_cast<size_t>(start1 + i)];
    for (int i = 0; i < size2; ++i)
        dest[out++] = actionRing[static_cast<size_t>(start2 + i)];

    actionFifo.finishedRead(size1 + size2);
    return out;
}

bool MidiMapper::consumeWahOverrideForApvts(float& outNorm01) noexcept
{
    if (! wahApvtsSyncPending.exchange(false, std::memory_order_acquire))
        return false;
    outNorm01 = wahOverrideValue.load(std::memory_order_relaxed);
    return true;
}

void MidiMapper::processMidi(const juce::MidiBuffer& midiMessages) noexcept
{
    if (midiMessages.isEmpty())
        return;

    const int filterCh  = channelFilter.load(std::memory_order_relaxed);
    const int bufIdx    = activeRuleBufIdx.load(std::memory_order_acquire);
    const auto& rules   = ruleBuffers[static_cast<size_t>(bufIdx)];
    const bool learning = learnArmed.load(std::memory_order_relaxed);

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        const int  ch  = msg.getChannel();
        if (filterCh > 0 && ch != filterCh)
            continue;

        activityCounter.fetch_add(1, std::memory_order_relaxed);

        if (msg.isProgramChange())
        {
            pushAction({ MidiActionType::ProgramChange, msg.getProgramChangeNumber() });
            continue;
        }

        if (msg.isController())
        {
            const int cc  = msg.getControllerNumber();
            const int val = msg.getControllerValue();

            if (learning)
            {
                pushAction({ MidiActionType::LearnedCc, (ch << 8) | cc });
                learnArmed.store(false, std::memory_order_relaxed);
                continue;
            }

            for (const auto& rule : rules)
            {
                if (! rule.enabled || rule.cc != cc)
                    continue;

                if (rule.isContinuousWah)
                {
                    const float norm = std::clamp(static_cast<float>(val) / 127.0f, 0.0f, 1.0f);
                    wahOverrideValue.store(norm, std::memory_order_relaxed);
                    wahOverrideActive.store(true, std::memory_order_relaxed);
                    wahApvtsSyncPending.store(true, std::memory_order_release);
                }
                else if (val >= 64)
                {
                    pushAction({ rule.action, rule.arg });
                }
                break;
            }
        }
    }
}

} // namespace godeye
