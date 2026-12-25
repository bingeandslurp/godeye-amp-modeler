#pragma once

#include "ui/panels/ModulePanelBase.h"
#include <array>
#include <functional>

namespace godeye
{
class GodEyeAudioProcessor;
}

namespace godeye::ui
{

class AmpHeadCabGraphic final : public juce::Component
{
public:
    explicit AmpHeadCabGraphic(const GodEyeLookAndFeel& lnfRef);

    void setValues(const std::array<float, 8>& normValues, bool ampBypassed, bool gateBypassed);
    void paint(juce::Graphics& g) override;

private:
    const GodEyeLookAndFeel& lnf;
    std::array<float, 8> knobNorms { 0.68f, 0.55f, 0.42f, 0.62f, 0.50f, 0.38f, 0.35f, 0.60f };
    bool bypassed = false;
    bool gateOff  = false;
};

class AmpPanel final : public ModulePanelBase
{
public:
    AmpPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef);

    void resized() override;
    void refresh() override;

    std::function<void()> onLoadNamClicked;

private:
    GodEyeAudioProcessor& processor;

    juce::ComboBox   ampSelector;
    juce::TextButton modeNamButton  { "NAM" };
    juce::TextButton modeTubeButton { "Tube" };
    juce::TextButton loadNamButton  { "Load .nam" };

    LabeledKnob gainKnob;
    LabeledKnob bassKnob;
    LabeledKnob midKnob;
    LabeledKnob trebleKnob;
    LabeledKnob presenceKnob;
    LabeledKnob depthKnob;
    LabeledKnob gateKnob;
    LabeledKnob masterKnob;

    LabeledHorizontalSlider trimSlider;
    LabeledHorizontalSlider outputSlider;

    juce::TextButton bypassBtn;
    juce::TextButton brightBtn;
    juce::TextButton tightBtn;
    juce::TextButton sagBtn;
    juce::TextButton deepBtn;

    AmpHeadCabGraphic ampGraphic;
};

} // namespace godeye::ui
