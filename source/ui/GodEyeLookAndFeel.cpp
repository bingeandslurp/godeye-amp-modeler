#include "ui/GodEyeLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace godeye::ui
{

GodEyeLookAndFeel::GodEyeLookAndFeel()
{
    setAccentTheme(AccentTheme::Cyan);
}

void GodEyeLookAndFeel::setAccentTheme(AccentTheme theme)
{
    currentTheme = theme;
    switch (theme)
    {
        case AccentTheme::Cyan:  palette.accent = juce::Colour(0xFF38BDF8); break;
        case AccentTheme::Amber: palette.accent = juce::Colour(0xFFF59E0B); break;
        case AccentTheme::Green: palette.accent = juce::Colour(0xFF22C55E); break;
        case AccentTheme::Red:   palette.accent = juce::Colour(0xFFEF4444); break;
    }
    palette.accentDim = palette.accent.withAlpha(0.20f);

    setColour(juce::ResizableWindow::backgroundColourId, palette.bgRoot);
    setColour(juce::ComboBox::backgroundColourId, palette.bgCard);
    setColour(juce::ComboBox::outlineColourId, palette.borderSubtle);
    setColour(juce::ComboBox::textColourId, palette.textPrimary);
    setColour(juce::PopupMenu::backgroundColourId, palette.bgCard);
    setColour(juce::PopupMenu::textColourId, palette.textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, palette.accent.withAlpha(0.25f));
}

void GodEyeLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPosProportional,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const float radius  = static_cast<float>(juce::jmin(width, height)) * 0.44f;
    const float centreX = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float centreY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle   = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    const bool enabled = slider.isEnabled();
    const auto accent  = enabled ? palette.accent : palette.textMuted;

    // Background ring track
    juce::Path trackArc;
    trackArc.addCentredArc(centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(palette.bgTrack);
    g.strokePath(trackArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    if (sliderPosProportional > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc(centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(accent);
        g.strokePath(valueArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Inner dark cap
    const float innerR = radius * 0.78f;
    g.setColour(juce::Colour(0xFF141B26));
    g.fillEllipse(centreX - innerR, centreY - innerR, innerR * 2.0f, innerR * 2.0f);
    g.setColour(palette.borderSubtle);
    g.drawEllipse(centreX - innerR, centreY - innerR, innerR * 2.0f, innerR * 2.0f, 1.2f);

    // Pointer indicator line
    juce::Path pointer;
    const float ptrLen   = innerR * 0.78f;
    const float ptrStart = innerR * 0.25f;
    pointer.startNewSubPath(centreX + std::sin(angle) * ptrStart, centreY - std::cos(angle) * ptrStart);
    pointer.lineTo(centreX + std::sin(angle) * ptrLen, centreY - std::cos(angle) * ptrLen);
    g.setColour(enabled ? palette.textPrimary : palette.textMuted);
    g.strokePath(pointer, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void GodEyeLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPos,
                                         float minSliderPos,
                                         float maxSliderPos,
                                         juce::Slider::SliderStyle style,
                                         juce::Slider& slider)
{
    juce::ignoreUnused(minSliderPos, maxSliderPos, style);

    const float cy     = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float left   = static_cast<float>(x) + 6.0f;
    const float right  = static_cast<float>(x + width) - 6.0f;
    const float trackH = 4.0f;

    g.setColour(palette.bgTrack);
    g.fillRoundedRectangle(left, cy - trackH * 0.5f, right - left, trackH, 2.0f);

    const float clampedPos = std::clamp(sliderPos, left, right);
    g.setColour(slider.isEnabled() ? palette.accent : palette.textMuted);
    g.fillRoundedRectangle(left, cy - trackH * 0.5f, clampedPos - left, trackH, 2.0f);

    const float thumbR = 6.5f;
    g.setColour(slider.isEnabled() ? palette.accent : palette.textMuted);
    g.fillEllipse(clampedPos - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f);
    g.setColour(palette.textPrimary);
    g.drawEllipse(clampedPos - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f, 1.2f);
}

void GodEyeLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour& backgroundColour,
                                             bool shouldDrawButtonAsHighlighted,
                                             bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(backgroundColour);
    auto bounds       = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool active = button.getToggleState();
    const bool isPill = button.getProperties().getWithDefault("pill", false);
    const float r     = isPill ? bounds.getHeight() * 0.5f : 6.0f;

    const bool isPrimary = button.getProperties().getWithDefault("primary", false);
    if (isPrimary)
    {
        auto fill = shouldDrawButtonAsDown ? palette.accent.darker(0.15f)
                                           : (shouldDrawButtonAsHighlighted ? palette.accent.brighter(0.1f) : palette.accent);
        g.setColour(fill);
        g.fillRoundedRectangle(bounds, r);
        return;
    }

    auto fill = active ? palette.accent.withAlpha(0.18f)
                       : (shouldDrawButtonAsHighlighted ? palette.bgCardHover : palette.bgCard);
    if (shouldDrawButtonAsDown)
        fill = fill.brighter(0.08f);

    g.setColour(fill);
    g.fillRoundedRectangle(bounds, r);

    g.setColour(active ? palette.accent : palette.borderSubtle);
    g.drawRoundedRectangle(bounds, r, active ? 1.5f : 1.0f);
}

void GodEyeLookAndFeel::drawButtonText(juce::Graphics& g,
                                       juce::TextButton& button,
                                       bool shouldDrawButtonAsHighlighted,
                                       bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);
    const bool isPrimary = button.getProperties().getWithDefault("primary", false);
    const bool active    = button.getToggleState();

    g.setColour(isPrimary ? juce::Colour(0xFF07111C)
                          : (active ? palette.textPrimary : palette.textSecondary));
    g.setFont(juce::Font(juce::FontOptions(12.5f, isPrimary || active ? juce::Font::bold : juce::Font::plain)));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(6, 2), juce::Justification::centred, 1);
}

} // namespace godeye::ui
