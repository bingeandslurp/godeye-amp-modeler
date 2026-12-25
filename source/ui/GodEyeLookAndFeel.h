#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace godeye::ui
{

enum class AccentTheme
{
    Cyan = 0,
    Amber,
    Green,
    Red
};

struct ThemePalette
{
    juce::Colour bgRoot        { 0xFF0A0E14 };
    juce::Colour bgHeader      { 0xFF0D121A };
    juce::Colour bgPanel       { 0xFF101620 };
    juce::Colour bgCard        { 0xFF141C28 };
    juce::Colour bgCardHover   { 0xFF1A2433 };
    juce::Colour bgTrack       { 0xFF1F2937 };
    juce::Colour borderSubtle  { 0xFF232E3F };
    juce::Colour textPrimary   { 0xFFF1F5F9 };
    juce::Colour textSecondary { 0xFF94A3B8 };
    juce::Colour textMuted     { 0xFF64748B };
    juce::Colour danger        { 0xFFEF4444 };
    juce::Colour warning       { 0xFFF59E0B };
    juce::Colour accent        { 0xFF38BDF8 };
    juce::Colour accentDim     { 0x3338BDF8 };
};

class GodEyeLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GodEyeLookAndFeel();

    void setAccentTheme(AccentTheme theme);
    AccentTheme getAccentTheme() const noexcept { return currentTheme; }
    const ThemePalette& getPalette() const noexcept { return palette; }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float minSliderPos,
                          float maxSliderPos,
                          juce::Slider::SliderStyle style,
                          juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

private:
    AccentTheme  currentTheme = AccentTheme::Cyan;
    ThemePalette palette {};
};

} // namespace godeye::ui
