#include "StandaloneSupport.h"

#include <cmath>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_plugin_client/juce_audio_plugin_client.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace godeye::standalone
{
namespace
{

bool looksLikeBuiltInSpeakers(const juce::String& name)
{
    const auto lower = name.toLowerCase();
    if (lower.contains("focusrite") || lower.contains("scarlett")
        || lower.contains("asio") || lower.contains("usb")
        || lower.contains("interface"))
    {
        return false;
    }

    return lower.contains("built-in")
        || lower.contains("macbook")
        || lower.contains("speakers")
        || lower.contains("imac")
        || lower.contains("realtek")
        || lower.contains("high definition audio");
}

juce::String pickPreferredDeviceName(const juce::StringArray& names, int defaultIdx)
{
    for (const auto& n : names)
    {
        const auto lower = n.toLowerCase();
        if (lower.contains("focusrite") || lower.contains("scarlett"))
            return n;
    }
    if (defaultIdx >= 0 && defaultIdx < names.size())
        return names[defaultIdx];
    return names.isEmpty() ? juce::String {} : names[0];
}

int chooseBestLowLatencyBuffer(const juce::Array<int>& sizes)
{
    if (sizes.isEmpty())
        return 128;

    if (sizes.contains(128))
        return 128;
    if (sizes.contains(64))
        return 64;

    int best = sizes[0];
    for (int s : sizes)
    {
        if (s >= 64 && s <= 256)
            return s;
        if (std::abs(s - 128) < std::abs(best - 128))
            best = s;
    }
    return best;
}

bool switchToLowLatencyAudioImpl()
{
    auto* holder = juce::StandalonePluginHolder::getInstance();
    if (holder == nullptr)
        return false;

    auto& dm = holder->deviceManager;
    const auto& types = dm.getAvailableDeviceTypes();

    const char* preferredOrder[] = {
        "ASIO",
        "Windows Audio (Exclusive Mode)",
        "Windows Audio (Low Latency Mode)",
        "CoreAudio"
    };

    for (const char* wantedType : preferredOrder)
    {
        juce::AudioIODeviceType* matchedType = nullptr;
        for (auto* t : types)
        {
            if (t != nullptr && t->getTypeName() == wantedType)
            {
                matchedType = t;
                break;
            }
        }
        if (matchedType == nullptr)
            continue;

        matchedType->scanForDevices();
        const auto outNames = matchedType->getDeviceNames(false);
        const auto inNames  = matchedType->getDeviceNames(true);
        if (outNames.isEmpty() || inNames.isEmpty())
            continue;

        const juce::String outDev = pickPreferredDeviceName(outNames, matchedType->getDefaultDeviceIndex(false));
        const juce::String inDev  = matchedType->hasSeparateInputsAndOutputs()
                                        ? pickPreferredDeviceName(inNames, matchedType->getDefaultDeviceIndex(true))
                                        : outDev;
        if (outDev.isEmpty() || inDev.isEmpty())
            continue;

        dm.setCurrentAudioDeviceType(wantedType, true);

        auto setup = dm.getAudioDeviceSetup();
        setup.outputDeviceName        = outDev;
        setup.inputDeviceName         = inDev;
        setup.sampleRate              = 48000.0;
        setup.bufferSize              = 128;
        setup.useDefaultInputChannels  = true;
        setup.useDefaultOutputChannels = true;

        if (dm.setAudioDeviceSetup(setup, true).isEmpty())
        {
            if (auto* dev = dm.getCurrentAudioDevice())
            {
                const int bestBuf = chooseBestLowLatencyBuffer(dev->getAvailableBufferSizes());
                if (bestBuf > 0 && bestBuf != dev->getCurrentBufferSizeSamples())
                {
                    auto refined      = dm.getAudioDeviceSetup();
                    refined.bufferSize = bestBuf;
                    dm.setAudioDeviceSetup(refined, true);
                }
            }
            holder->saveAudioDeviceState();
            return true;
        }
    }

    // Fallback: on whatever driver is active, try tightening sampleRate to 48000 Hz & smallest supported buffer
    if (auto* dev = dm.getCurrentAudioDevice())
    {
        const int bestBuf = chooseBestLowLatencyBuffer(dev->getAvailableBufferSizes());
        auto setup        = dm.getAudioDeviceSetup();
        setup.sampleRate  = 48000.0;
        setup.bufferSize  = bestBuf;
        if (dm.setAudioDeviceSetup(setup, true).isEmpty())
        {
            holder->saveAudioDeviceState();
            return true;
        }
    }
    return false;
}

void openAudioSettingsImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        holder->showAudioSettingsDialog();
}

bool isUsingBuiltInSpeakersImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        if (auto* device = holder->deviceManager.getCurrentAudioDevice())
        {
            const auto setup = holder->deviceManager.getAudioDeviceSetup();
            const auto outName = setup.outputDeviceName.isNotEmpty() ? setup.outputDeviceName : device->getName();
            return looksLikeBuiltInSpeakers(outName);
        }
    }
    return false;
}

bool isInputMutedImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        return static_cast<bool>(holder->getMuteInputValue().getValue());
    return false;
}

bool isHighLatencyDriverImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        const auto type = holder->deviceManager.getCurrentAudioDeviceType();
        if (type == "DirectSound" || type == "Windows Audio")
            return true;
        if (auto* device = holder->deviceManager.getCurrentAudioDevice())
            return device->getCurrentBufferSizeSamples() >= 256;
    }
    return false;
}

juce::String getDeviceNameImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        if (auto* device = holder->deviceManager.getCurrentAudioDevice())
            return device->getName();
    }
    return {};
}

juce::String getAudioStatusSummaryImpl()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        const auto type = holder->deviceManager.getCurrentAudioDeviceType();
        if (auto* device = holder->deviceManager.getCurrentAudioDevice())
        {
            const int buf    = device->getCurrentBufferSizeSamples();
            const double sr  = device->getCurrentSampleRate();
            const double ms  = sr > 0.0 ? (static_cast<double>(buf) * 1000.0 / sr) : 0.0;
            return type + " · " + device->getName() + " · "
                 + juce::String(buf) + " smp @ " + juce::String(sr / 1000.0, 1)
                 + " kHz (~" + juce::String(ms, 1) + " ms buffer)";
        }
        return type + " · No active audio device";
    }
    return {};
}

void ensureInputUnmutedIfExternalOutputImpl()
{
    auto* holder = juce::StandalonePluginHolder::getInstance();
    if (holder == nullptr)
        return;

    juce::PropertiesFile::Options opts;
    opts.applicationName     = "GodEye";
    opts.filenameSuffix      = ".settings";
    opts.folderName          = "GodEye";
    opts.osxLibrarySubFolder = "Application Support";

    juce::PropertiesFile props(opts);
    const bool lowLatencyDone = props.getBoolValue("lowLatencyAsioInitV1", false);
    if (! lowLatencyDone)
    {
        switchToLowLatencyAudioImpl();
        props.setValue("lowLatencyAsioInitV1", true);
        props.saveIfNeeded();
    }

    const bool alreadyUnmuted = props.getBoolValue("firstExternalUnmuteDone", false);

    if (! alreadyUnmuted && ! isUsingBuiltInSpeakersImpl())
    {
        holder->getMuteInputValue().setValue(false);
        props.setValue("firstExternalUnmuteDone", true);
        props.saveIfNeeded();
    }
}

struct Registrar
{
    Registrar()
    {
        Hooks hooks;
        hooks.openAudioSettings                  = &openAudioSettingsImpl;
        hooks.ensureInputUnmutedIfExternalOutput = &ensureInputUnmutedIfExternalOutputImpl;
        hooks.switchToLowLatencyAudio            = &switchToLowLatencyAudioImpl;
        hooks.isUsingBuiltInSpeakers             = &isUsingBuiltInSpeakersImpl;
        hooks.isInputMuted                       = &isInputMutedImpl;
        hooks.isHighLatencyDriver                = &isHighLatencyDriverImpl;
        hooks.getDeviceName                      = &getDeviceNameImpl;
        hooks.getAudioStatusSummary              = &getAudioStatusSummaryImpl;
        registerHooks(hooks);
    }
};

static Registrar gStandaloneRegistrar;

} // namespace
} // namespace godeye::standalone
