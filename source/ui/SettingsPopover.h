#pragma once

#include "midi/MidiLearn.h"
#include "ui/GodEyeLookAndFeel.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

class SettingsPopover final : public juce::Component
{
public:
    explicit SettingsPopover(const GodEyeLookAndFeel& lnfRef);

    void setUserSettings(const UserSettings& s);
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const UserSettings&)> onSettingsChanged;
    std::function<void()>                    onOpenAudioDeviceDialog;
    std::function<void()>                    onClose;

private:
    const GodEyeLookAndFeel& lnf;
    UserSettings             current {};

    std::array<juce::TextButton, 4> themeButtons {
        juce::TextButton("Cyan"),
        juce::TextButton("Amber"),
        juce::TextButton("Green"),
        juce::TextButton("Red")
    };

    juce::Slider     dbuSlider;
    juce::ComboBox   midiChBox;
    juce::TextButton lowLatencyBtn { "Auto Low-Latency (ASIO)" };
    juce::TextButton audioSetupBtn { "Audio / MIDI Device..." };
    juce::TextButton closeBtn      { "Done" };
};

} // namespace godeye::ui
