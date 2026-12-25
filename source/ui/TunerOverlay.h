#pragma once

#include "dsp/TunerEngine.h"
#include "ui/GodEyeLookAndFeel.h"
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

class TunerOverlay final : public juce::Component
{
public:
    TunerOverlay(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef);

    void setReading(const TunerReading& r);
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onClose;

private:
    const GodEyeLookAndFeel& lnf;
    TunerReading             reading {};

    juce::Slider     refHzSlider;
    juce::Label      refLabel;
    juce::TextButton muteButton  { "Mute Output" };
    juce::TextButton closeButton { "Close" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> refAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
};

} // namespace godeye::ui
