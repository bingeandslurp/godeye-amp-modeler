#pragma once

#include "dsp/InputBlock.h"
#include "ui/GodEyeLookAndFeel.h"
#include <cstdint>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

class TopBarComponent final : public juce::Component
{
public:
    explicit TopBarComponent(const GodEyeLookAndFeel& lnfRef);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;

    void updateStatus(const juce::String& presetName,
                      const juce::String& bankSubLabel,
                      const MeterSnapshot& inM,
                      const MeterSnapshot& outM,
                      std::uint32_t midiActivityCount,
                      int blockSize,
                      double sampleRateHz,
                      float cpuPct);

    std::function<void()> onPrevBank;
    std::function<void()> onNextBank;
    std::function<void()> onPrevPreset;
    std::function<void()> onNextPreset;
    std::function<void()> onOpenPresetMenu;
    std::function<void()> onOpenSettings;
    std::function<void()> onClearClip;

private:
    void drawSegmentedMeter(juce::Graphics& g,
                            juce::Rectangle<int> bounds,
                            const juce::String& label,
                            float peakLinear,
                            bool clipped) const;

    const GodEyeLookAndFeel& lnf;

    juce::TextButton bankPrevButton { "B-" };
    juce::TextButton prevButton     { "<" };
    juce::TextButton nextButton     { ">" };
    juce::TextButton bankNextButton { "B+" };
    juce::TextButton settingsButton { "Settings" };

    juce::String currentPresetName { "Cathedral Lead" };
    juce::String currentBankSub    { "BANK 02 · PRESET 04" };

    MeterSnapshot inMeters {};
    MeterSnapshot outMeters {};
    int           blockSizeSamples = 64;
    double        sampleRate       = 48000.0;
    float         cpuPercent       = 0.0f;

    std::uint32_t lastMidiCounter = 0;
    int           midiLedHoldFrames = 0;

    juce::Rectangle<int> presetBoxBounds;
    juce::Rectangle<int> inMeterBounds;
    juce::Rectangle<int> outMeterBounds;
    juce::Rectangle<int> midiLedBounds;
    juce::Rectangle<int> statsBounds;
};

} // namespace godeye::ui
