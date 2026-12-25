#pragma once

#include "ui/GodEyeLookAndFeel.h"
#include <array>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

enum class ChainModuleId
{
    In = 0,
    Wah,
    Comp,
    Drive,
    Amp,
    Eq,
    Cab,
    Chorus,
    Delay,
    Reverb,
    Out
};

/**
 * Fixed 11-block signal chain strip across the top of the editor.
 * Click a card to select its module panel; click the LED/status row to toggle bypass.
 */
class SignalChainBar final : public juce::Component
{
public:
    static constexpr int kNumBlocks = 11;

    SignalChainBar(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;

    void setSelectedModule(ChainModuleId id);
    ChainModuleId getSelectedModule() const noexcept { return selectedModule; }

    void setAmpSubtitle(const juce::String& text);
    void setCabSubtitle(const juce::String& text);
    void setEffectSubtitles(const juce::String& chorusSub, const juce::String& delaySub, const juce::String& reverbSub);

    std::function<void(ChainModuleId)> onModuleSelected;

private:
    struct CardInfo
    {
        ChainModuleId id;
        juce::String  title;
        juce::String  subtitle;
        const char*   bypassParamId; // nullptr for IN/OUT (Gate uses gate_bypass inside IN)
    };

    bool isModuleBypassed(int idx) const noexcept;
    void toggleModuleBypass(int idx);

    juce::AudioProcessorValueTreeState& apvts;
    const GodEyeLookAndFeel&            lnf;
    ChainModuleId                       selectedModule = ChainModuleId::Amp;

    std::array<CardInfo, kNumBlocks>             cards;
    std::array<juce::Rectangle<int>, kNumBlocks> cardBounds {};
};

} // namespace godeye::ui
