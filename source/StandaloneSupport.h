#pragma once

#include <juce_core/juce_core.h>

namespace godeye::standalone
{

struct Hooks
{
    void (*openAudioSettings)()                    = nullptr;
    void (*ensureInputUnmutedIfExternalOutput)()   = nullptr;
    bool (*switchToLowLatencyAudio)()              = nullptr;
    bool (*isUsingBuiltInSpeakers)()               = nullptr;
    bool (*isInputMuted)()                         = nullptr;
    bool (*isHighLatencyDriver)()                  = nullptr;
    juce::String (*getDeviceName)()                = nullptr;
    juce::String (*getAudioStatusSummary)()        = nullptr;
};

void registerHooks(const Hooks& hooks) noexcept;

bool isAvailable() noexcept;
void openAudioSettings();
void ensureInputUnmutedIfExternalOutput();
bool switchToLowLatencyAudio();
bool isUsingBuiltInSpeakers();
bool isInputMuted();
bool isHighLatencyDriver();
juce::String getDeviceName();
juce::String getAudioStatusSummary();

} // namespace godeye::standalone
