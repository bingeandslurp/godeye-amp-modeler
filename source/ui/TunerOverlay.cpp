#include "ui/TunerOverlay.h"
#include "state/Parameters.h"

#include <algorithm>
#include <cmath>

namespace godeye::ui
{

TunerOverlay::TunerOverlay(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef)
    : lnf(lnfRef)
{
    refHzSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    refHzSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
    refAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvtsRef, ParamIDs::tunerRefHz, refHzSlider);
    addAndMakeVisible(refHzSlider);

    refLabel.setText("A4 Ref (Hz)", juce::dontSendNotification);
    refLabel.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    refLabel.setColour(juce::Label::textColourId, juce::Colour(0xFF94A3B8));
    addAndMakeVisible(refLabel);

    muteButton.setClickingTogglesState(true);
    muteButton.getProperties().set("pill", true);
    muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvtsRef, ParamIDs::tunerMute, muteButton);
    addAndMakeVisible(muteButton);

    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible(closeButton);
}

void TunerOverlay::setReading(const TunerReading& r)
{
    reading = r;
    repaint();
}

void TunerOverlay::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    g.fillAll(juce::Colour(0xD806090F));

    auto card = getLocalBounds().withSizeKeepingCentre(520, 320).toFloat();
    g.setColour(pal.bgPanel);
    g.fillRoundedRectangle(card, 14.0f);
    g.setColour(pal.accent);
    g.drawRoundedRectangle(card, 14.0f, 1.5f);

    auto inner = card.reduced(24.0f);
    g.setColour(pal.accent);
    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    g.drawText("CHROMATIC TUNER (YIN BACKGROUND)", inner.removeFromTop(20.0f), juce::Justification::centredLeft);

    static const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    juce::String noteStr = "--";
    juce::String freqStr = "Play a note...";
    bool inTune          = false;

    if (reading.hasSignal && reading.midiNote >= 0)
    {
        const int noteIdx = ((reading.midiNote % 12) + 12) % 12;
        const int octave  = (reading.midiNote / 12) - 1;
        noteStr           = juce::String(kNoteNames[noteIdx]) + juce::String(octave);
        freqStr           = juce::String(reading.detectedHz, 1) + " Hz  ("
                          + (reading.cents >= 0.0f ? "+" : "") + juce::String(reading.cents, 1) + " cents)";
        inTune            = std::abs(reading.cents) <= 3.5f;
    }

    g.setColour(inTune ? juce::Colour(0xFF22C55E) : pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(64.0f, juce::Font::bold)));
    g.drawText(noteStr, inner.removeFromTop(84.0f), juce::Justification::centred);

    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(14.0f)));
    g.drawText(freqStr, inner.removeFromTop(24.0f), juce::Justification::centred);

    // Cents needle bar (-50..+50)
    auto meter = inner.removeFromTop(42.0f).reduced(20.0f, 12.0f);
    g.setColour(pal.bgTrack);
    g.fillRoundedRectangle(meter, 4.0f);
    g.setColour(pal.textMuted);
    g.drawVerticalLine(static_cast<int>(meter.getCentreX()), meter.getY() - 4.0f, meter.getBottom() + 4.0f);

    if (reading.hasSignal)
    {
        const float norm = std::clamp((reading.cents + 50.0f) / 100.0f, 0.0f, 1.0f);
        const float nx   = meter.getX() + norm * meter.getWidth();
        g.setColour(inTune ? juce::Colour(0xFF22C55E) : pal.accent);
        g.fillEllipse(nx - 8.0f, meter.getCentreY() - 8.0f, 16.0f, 16.0f);
    }
}

void TunerOverlay::resized()
{
    auto card = getLocalBounds().withSizeKeepingCentre(520, 320).reduced(24);
    closeButton.setBounds(card.removeFromTop(28).removeFromRight(72));

    auto bottom = card.removeFromBottom(36);
    muteButton.setBounds(bottom.removeFromRight(120));
    bottom.removeFromRight(14);
    refLabel.setBounds(bottom.removeFromLeft(88));
    refHzSlider.setBounds(bottom);
}

} // namespace godeye::ui
