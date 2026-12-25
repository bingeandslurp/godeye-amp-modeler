#pragma once

#include "ui/panels/ModulePanelBase.h"
#include <array>

namespace godeye
{
class GodEyeAudioProcessor;
}

namespace godeye::ui
{

class InteractiveEqGraph final : public juce::Component
{
public:
    InteractiveEqGraph(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseDoubleClick(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

private:
    float freqToX(float hz, juce::Rectangle<float> plot) const noexcept;
    float xToFreq(float x, juce::Rectangle<float> plot) const noexcept;
    float gainToY(float db, juce::Rectangle<float> plot) const noexcept;
    float yToGain(float y, juce::Rectangle<float> plot) const noexcept;
    int   hitTestHandle(juce::Point<float> pos, juce::Rectangle<float> plot) const noexcept;

    GodEyeAudioProcessor&    processor;
    const GodEyeLookAndFeel& lnf;
    int                      draggingBand = -1;
};

class EqPanel final : public ModulePanelBase
{
public:
    EqPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef);

    void resized() override;
    void refresh() override;

private:
    LabeledKnob      lowCutKnob;
    LabeledKnob      highCutKnob;
    juce::TextButton bypassBtn;
    InteractiveEqGraph eqGraph;
};

} // namespace godeye::ui
