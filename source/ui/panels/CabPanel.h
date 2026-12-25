#pragma once

#include "dsp/CabBlock.h"
#include "ui/panels/ModulePanelBase.h"
#include <functional>

namespace godeye
{
class GodEyeAudioProcessor;
}

namespace godeye::ui
{

class CabVisualizer final : public juce::Component
{
public:
    CabVisualizer(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;

private:
    GodEyeAudioProcessor&    processor;
    const GodEyeLookAndFeel& lnf;
};

class CabPanel final : public ModulePanelBase
{
public:
    CabPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef);

    void resized() override;
    void refresh() override;

    std::function<void()> onLoadIrClicked;

private:
    GodEyeAudioProcessor& processor;

    juce::ComboBox   cabSelector;
    juce::ComboBox   micSelector;
    juce::TextButton loadIrButton { "Load IR (.wav)" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> micAttachment;

    LabeledKnob lowCutKnob;
    LabeledKnob highCutKnob;
    LabeledKnob roomKnob;
    LabeledKnob mixKnob;
    LabeledKnob levelKnob;
    juce::TextButton bypassBtn;

    CabVisualizer visualizer;
};

} // namespace godeye::ui
