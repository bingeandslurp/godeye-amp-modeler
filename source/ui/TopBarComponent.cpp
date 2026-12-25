#include "ui/TopBarComponent.h"

#include <algorithm>
#include <cmath>

namespace godeye::ui
{
namespace
{

void drawGodEyeLogo(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour accent)
{
    const float r  = std::min(area.getWidth(), area.getHeight()) * 0.45f;
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();

    g.setColour(accent.withAlpha(0.18f));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(accent);
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.8f);

    // Waveform eye arc
    juce::Path wave;
    wave.startNewSubPath(cx - r * 0.65f, cy);
    wave.lineTo(cx - r * 0.30f, cy);
    wave.lineTo(cx - r * 0.12f, cy - r * 0.40f);
    wave.lineTo(cx + r * 0.12f, cy + r * 0.40f);
    wave.lineTo(cx + r * 0.30f, cy);
    wave.lineTo(cx + r * 0.65f, cy);
    g.strokePath(wave, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace

TopBarComponent::TopBarComponent(const GodEyeLookAndFeel& lnfRef)
    : lnf(lnfRef)
{
    bankPrevButton.setTooltip("Previous Bank");
    prevButton.setTooltip("Previous Patch in Bank");
    nextButton.setTooltip("Next Patch in Bank");
    bankNextButton.setTooltip("Next Bank");

    bankPrevButton.onClick = [this] { if (onPrevBank) onPrevBank(); };
    prevButton.onClick     = [this] { if (onPrevPreset) onPrevPreset(); };
    nextButton.onClick     = [this] { if (onNextPreset) onNextPreset(); };
    bankNextButton.onClick = [this] { if (onNextBank) onNextBank(); };
    settingsButton.onClick = [this] { if (onOpenSettings) onOpenSettings(); };

    addAndMakeVisible(bankPrevButton);
    addAndMakeVisible(prevButton);
    addAndMakeVisible(nextButton);
    addAndMakeVisible(bankNextButton);
    addAndMakeVisible(settingsButton);
}

void TopBarComponent::updateStatus(const juce::String& presetName,
                                   const juce::String& bankSubLabel,
                                   const MeterSnapshot& inM,
                                   const MeterSnapshot& outM,
                                   std::uint32_t midiActivityCount,
                                   int blockSize,
                                   double sampleRateHz,
                                   float cpuPct)
{
    currentPresetName = presetName;
    currentBankSub    = bankSubLabel;
    inMeters          = inM;
    outMeters         = outM;
    blockSizeSamples  = blockSize;
    sampleRate        = sampleRateHz;
    cpuPercent        = cpuPct;

    if (midiActivityCount != lastMidiCounter)
    {
        lastMidiCounter   = midiActivityCount;
        midiLedHoldFrames = 8;
    }
    else if (midiLedHoldFrames > 0)
    {
        --midiLedHoldFrames;
    }

    repaint();
}

void TopBarComponent::drawSegmentedMeter(juce::Graphics& g,
                                         juce::Rectangle<int> bounds,
                                         const juce::String& label,
                                         float peakLinear,
                                         bool clipped) const
{
    const auto& pal = lnf.getPalette();
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText(label, bounds.removeFromLeft(28), juce::Justification::centredLeft);

    const float db   = juce::Decibels::gainToDecibels(peakLinear, -60.0f);
    const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);

    constexpr int kSegments = 14;
    const int activeSegs    = static_cast<int>(std::round(norm * kSegments));
    const float segW        = static_cast<float>(bounds.getWidth() - (kSegments - 1) * 2) / static_cast<float>(kSegments);
    const float segH        = 13.0f;
    const float segY        = static_cast<float>(bounds.getCentreY()) - segH * 0.5f;

    for (int i = 0; i < kSegments; ++i)
    {
        const float sx = static_cast<float>(bounds.getX()) + static_cast<float>(i) * (segW + 2.0f);
        juce::Colour c = pal.bgTrack;
        if (i < activeSegs)
        {
            if (i >= kSegments - 2 || clipped)
                c = pal.danger;
            else
                c = pal.accent;
        }
        g.setColour(c);
        g.fillRoundedRectangle(sx, segY, std::max(2.0f, segW), segH, 1.5f);
    }
}

void TopBarComponent::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    g.setColour(pal.bgHeader);
    g.fillRect(getLocalBounds());

    g.setColour(pal.borderSubtle);
    g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));

    // Logo + Brand
    drawGodEyeLogo(g, juce::Rectangle<float>(16.0f, 11.0f, 34.0f, 34.0f), pal.accent);
    g.setColour(pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
    g.drawText("GODEYE", 58, 13, 86, 20, juce::Justification::centredLeft);
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText("AMP MODELER", 58, 31, 96, 14, juce::Justification::centredLeft);

    // Preset center box
    g.setColour(pal.bgCard);
    g.fillRoundedRectangle(presetBoxBounds.toFloat(), 7.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(presetBoxBounds.toFloat().reduced(0.5f), 7.0f, 1.0f);

    auto pText = presetBoxBounds.reduced(10, 4);
    g.setColour(pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    g.drawText(currentPresetName, pText.removeFromTop(20), juce::Justification::centred);
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText(currentBankSub, pText, juce::Justification::centred);

    // Meters
    drawSegmentedMeter(g, inMeterBounds, "IN", std::max(inMeters.peakL, inMeters.peakR), inMeters.clipped);
    drawSegmentedMeter(g, outMeterBounds, "OUT", std::max(outMeters.peakL, outMeters.peakR), outMeters.clipped);

    // MIDI activity LED
    auto ledDot = midiLedBounds.removeFromLeft(12).withSizeKeepingCentre(8, 8).toFloat();
    g.setColour(midiLedHoldFrames > 0 ? pal.accent : pal.bgTrack);
    g.fillEllipse(ledDot);
    g.setColour(midiLedHoldFrames > 0 ? pal.textPrimary : pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText("MIDI", midiLedBounds, juce::Justification::centredLeft);

    // DSP stats
    const juce::String stats = juce::String(blockSizeSamples) + " smp · "
                             + juce::String(sampleRate / 1000.0, sampleRate == 44100.0 ? 1 : 0) + " kHz · "
                             + juce::String(static_cast<int>(std::round(cpuPercent))) + "%";
    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    g.drawText(stats, statsBounds, juce::Justification::centredRight);
}

void TopBarComponent::resized()
{
    auto b = getLocalBounds().reduced(16, 8);

    // Center bank & preset navigator
    const int centerX = getWidth() / 2 - 120;
    const int navY    = b.getY() + 2;
    const int navH    = b.getHeight() - 4;
    bankPrevButton.setBounds(centerX - 218, navY, 34, navH);
    prevButton.setBounds(centerX - 180, navY, 34, navH);
    presetBoxBounds = juce::Rectangle<int>(centerX - 140, navY, 272, navH);
    nextButton.setBounds(centerX + 138, navY, 34, navH);
    bankNextButton.setBounds(centerX + 176, navY, 34, navH);

    // Right side status & meters
    auto right = b.withLeft(bankNextButton.getRight() + 14);
    settingsButton.setBounds(right.removeFromRight(74).reduced(0, 4));
    right.removeFromRight(8);
    statsBounds = right.removeFromRight(138);
    right.removeFromRight(8);
    midiLedBounds = right.removeFromRight(46);
    right.removeFromRight(10);

    const int meterW = std::max(80, (right.getWidth() - 12) / 2);
    inMeterBounds    = right.removeFromLeft(meterW);
    right.removeFromLeft(12);
    outMeterBounds   = right.removeFromLeft(meterW);
}

void TopBarComponent::mouseDown(const juce::MouseEvent& event)
{
    const auto pos = event.getPosition();
    if (presetBoxBounds.contains(pos) && onOpenPresetMenu)
        onOpenPresetMenu();
    else if ((inMeterBounds.contains(pos) || outMeterBounds.contains(pos)) && onClearClip)
        onClearClip();
}

} // namespace godeye::ui
