#pragma once

#include "ui/GodEyeLookAndFeel.h"
#include <array>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

class FooterBar final : public juce::Component
{
public:
    FooterBar(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef);

    void paint(juce::Graphics& g) override;
    void resized() override;

    void updateState(int activeSceneIndex, bool slotBActive, bool tunerOpen, bool midiLearnArmed, double bpm);

    std::function<void(int)> onSelectScene;
    std::function<void()>    onToggleAB;
    std::function<void()>    onToggleTuner;
    std::function<void()>    onToggleMidiLearn;
    std::function<void()>    onTapTempo;
    std::function<void()>    onSavePreset;

private:
    const GodEyeLookAndFeel& lnf;

    std::array<juce::TextButton, 4> sceneButtons {
        juce::TextButton("A"),
        juce::TextButton("B"),
        juce::TextButton("C"),
        juce::TextButton("D")
    };
    juce::TextButton abButton        { "A / B" };
    juce::TextButton tunerButton     { "Tuner" };
    juce::TextButton midiLearnButton { "MIDI Learn" };
    juce::TextButton bpmButton       { "120 BPM" };
    juce::TextButton saveButton      { "Save preset" };

    juce::Slider masterSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAttachment;

    juce::Rectangle<int> sceneLabelBounds;
    juce::Rectangle<int> masterLabelBounds;
};

} // namespace godeye::ui
