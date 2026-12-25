#include "StandaloneSupport.h"

namespace godeye::standalone
{
namespace
{

Hooks gHooks {};

} // namespace

void registerHooks(const Hooks& hooks) noexcept
{
    gHooks = hooks;
}

bool isAvailable() noexcept
{
    return gHooks.openAudioSettings != nullptr;
}

void openAudioSettings()
{
    if (gHooks.openAudioSettings != nullptr)
        gHooks.openAudioSettings();
}

void ensureInputUnmutedIfExternalOutput()
{
    if (gHooks.ensureInputUnmutedIfExternalOutput != nullptr)
        gHooks.ensureInputUnmutedIfExternalOutput();
}

bool switchToLowLatencyAudio()
{
    return gHooks.switchToLowLatencyAudio != nullptr ? gHooks.switchToLowLatencyAudio() : false;
}

bool isUsingBuiltInSpeakers()
{
    return gHooks.isUsingBuiltInSpeakers != nullptr ? gHooks.isUsingBuiltInSpeakers() : false;
}

bool isInputMuted()
{
    return gHooks.isInputMuted != nullptr ? gHooks.isInputMuted() : false;
}

bool isHighLatencyDriver()
{
    return gHooks.isHighLatencyDriver != nullptr ? gHooks.isHighLatencyDriver() : false;
}

juce::String getDeviceName()
{
    return gHooks.getDeviceName != nullptr ? gHooks.getDeviceName() : juce::String {};
}

juce::String getAudioStatusSummary()
{
    return gHooks.getAudioStatusSummary != nullptr ? gHooks.getAudioStatusSummary() : juce::String {};
}

} // namespace godeye::standalone
