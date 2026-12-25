#pragma once

#include "ui/panels/ModulePanelBase.h"
#include <array>

namespace godeye
{
class GodEyeAudioProcessor;
}

namespace godeye::ui
{

// 1. IN (+ Gate) Panel
class InPanel final : public ModulePanelBase
{
public:
    InPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    std::array<juce::TextButton, 3> chButtons {
        juce::TextButton("Ch 1"), juce::TextButton("Ch 2"), juce::TextButton("1+2 Sum")
    };
    LabeledHorizontalSlider trimSlider;
    LabeledKnob threshKnob, attackKnob, holdKnob, releaseKnob;
    juce::TextButton gateBypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 2. WAH Panel
class WahPanel final : public ModulePanelBase
{
public:
    WahPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    juce::TextButton pedalBtn { "Pedal" };
    juce::TextButton autoBtn  { "Auto" };
    LabeledKnob posKnob, qKnob, levelKnob, rateKnob;
    juce::TextButton bypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 3. COMP Panel
class CompPanel final : public ModulePanelBase
{
public:
    CompPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    LabeledKnob threshKnob, ratioKnob, attackKnob, releaseKnob, makeupKnob, mixKnob;
    juce::TextButton softKneeBtn, bypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 4. DRIVE Panel (Green Overdrive Pedal graphic)
class DrivePanel final : public ModulePanelBase
{
public:
    DrivePanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    LabeledKnob gainKnob, toneKnob, levelKnob, lowCutKnob, midKnob;
    juce::TextButton os2xBtn { "2x OS" };
    juce::TextButton os4xBtn { "4x OS" };
    juce::TextButton bypassBtn;
    juce::Rectangle<int> pedalBounds;
    juce::Rectangle<int> footswitchHitBounds;
};

// 5. CHORUS Panel
class ChorusPanel final : public ModulePanelBase
{
public:
    ChorusPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    juce::ComboBox typeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttachment;
    LabeledKnob rateKnob, depthKnob, mixKnob, delayKnob;
    juce::TextButton bypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 6. DELAY Panel (Decaying repeat bars)
class DelayPanel final : public ModulePanelBase
{
public:
    DelayPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    juce::ComboBox typeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttachment;
    LabeledKnob timeKnob, feedbackKnob, mixKnob, modKnob, duckKnob, toneKnob;
    juce::ComboBox divBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divAttachment;
    juce::TextButton syncBtn, pingPongBtn, bypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 7. REVERB Panel (Early reflections + decay envelope)
class ReverbPanel final : public ModulePanelBase
{
public:
    ReverbPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    std::array<juce::TextButton, 4> typeButtons {
        juce::TextButton("Plate"), juce::TextButton("Hall"), juce::TextButton("Room"), juce::TextButton("Cathedral")
    };
    LabeledKnob decayKnob, predelayKnob, sizeKnob, dampKnob, mixKnob, toneKnob;
    juce::TextButton bypassBtn;
    juce::Rectangle<int> visualBounds;
};

// 8. OUT Panel (Stereo meters + Limiter)
class OutPanel final : public ModulePanelBase
{
public:
    OutPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh() override;

private:
    GodEyeAudioProcessor& processor;
    LabeledHorizontalSlider masterSlider;
    juce::TextButton limiterBtn;
    juce::Rectangle<int> visualBounds;
};

} // namespace godeye::ui
