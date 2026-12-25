#include "ui/SettingsPopover.h"
#include "StandaloneSupport.h"

namespace godeye::ui
{

SettingsPopover::SettingsPopover(const GodEyeLookAndFeel& lnfRef)
    : lnf(lnfRef)
{
    for (int i = 0; i < 4; ++i)
    {
        auto& b = themeButtons[static_cast<size_t>(i)];
        b.onClick = [this, i]
        {
            current.accentTheme = i;
            for (int k = 0; k < 4; ++k)
                themeButtons[static_cast<size_t>(k)].setToggleState(k == i, juce::dontSendNotification);
            if (onSettingsChanged) onSettingsChanged(current);
        };
        addAndMakeVisible(b);
    }

    dbuSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    dbuSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 24);
    dbuSlider.setRange(0.0, 24.0, 0.5);
    dbuSlider.setTextValueSuffix(" dBu");
    dbuSlider.onValueChange = [this]
    {
        current.interfaceFullScaleDbu = static_cast<float>(dbuSlider.getValue());
        if (onSettingsChanged) onSettingsChanged(current);
    };
    addAndMakeVisible(dbuSlider);

    midiChBox.addItem("Omni (All Channels)", 1);
    for (int ch = 1; ch <= 16; ++ch)
        midiChBox.addItem("Channel " + juce::String(ch), ch + 1);
    midiChBox.onChange = [this]
    {
        current.midiChannelFilter = midiChBox.getSelectedId() - 1;
        if (onSettingsChanged) onSettingsChanged(current);
    };
    addAndMakeVisible(midiChBox);

    lowLatencyBtn.setVisible(standalone::isAvailable());
    lowLatencyBtn.onClick = [this]
    {
        standalone::switchToLowLatencyAudio();
        repaint();
    };
    addAndMakeVisible(lowLatencyBtn);

    audioSetupBtn.setVisible(standalone::isAvailable());
    audioSetupBtn.onClick = [this]
    {
        if (onOpenAudioDeviceDialog)
            onOpenAudioDeviceDialog();
        repaint();
    };
    addAndMakeVisible(audioSetupBtn);

    closeBtn.getProperties().set("primary", true);
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible(closeBtn);
}

void SettingsPopover::setUserSettings(const UserSettings& s)
{
    current = s;
    for (int i = 0; i < 4; ++i)
        themeButtons[static_cast<size_t>(i)].setToggleState(i == s.accentTheme, juce::dontSendNotification);
    dbuSlider.setValue(s.interfaceFullScaleDbu, juce::dontSendNotification);
    midiChBox.setSelectedId(s.midiChannelFilter + 1, juce::dontSendNotification);
}

void SettingsPopover::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    g.fillAll(juce::Colour(0xC806090F));

    auto card = getLocalBounds().withSizeKeepingCentre(540, 380).toFloat();
    g.setColour(pal.bgPanel);
    g.fillRoundedRectangle(card, 12.0f);
    g.setColour(pal.accent);
    g.drawRoundedRectangle(card, 12.0f, 1.4f);

    auto inner = card.toNearestInt().reduced(24);
    g.setColour(pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
    g.drawText("GodEye Tweaks & Settings", inner.removeFromTop(28), juce::Justification::centredLeft);

    inner.removeFromTop(10);
    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText("Accent Colour", inner.removeFromTop(20), juce::Justification::centredLeft);
    inner.removeFromTop(42);
    g.drawText("Interface Full-Scale Calibration (Focusrite 2i2 = 12 dBu)", inner.removeFromTop(20), juce::Justification::centredLeft);
    inner.removeFromTop(38);
    g.drawText("MIDI Foot Controller Channel Filter", inner.removeFromTop(20), juce::Justification::centredLeft);

    if (standalone::isAvailable())
    {
        inner.removeFromTop(42);
        const bool highLat = standalone::isHighLatencyDriver();
        g.setColour(highLat ? pal.warning : pal.accent);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        const juce::String prefix = highLat ? "High-Latency Driver: " : "Audio Driver: ";
        g.drawText(prefix + standalone::getAudioStatusSummary(),
                   inner.removeFromTop(20),
                   juce::Justification::centredLeft);

        if (highLat)
        {
            g.setColour(pal.textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
            g.drawText("Use Focusrite USB ASIO or Windows Audio (Exclusive) at 64-128 smp for zero-delay monitoring.",
                       inner.removeFromTop(18),
                       juce::Justification::centredLeft);
        }
    }
}

void SettingsPopover::resized()
{
    auto card = getLocalBounds().withSizeKeepingCentre(540, 380).reduced(24);
    card.removeFromTop(60);

    auto themeRow = card.removeFromTop(32);
    const int tw  = (themeRow.getWidth() - 24) / 4;
    for (int i = 0; i < 4; ++i)
    {
        themeButtons[static_cast<size_t>(i)].setBounds(themeRow.removeFromLeft(tw));
        if (i < 3) themeRow.removeFromLeft(8);
    }

    card.removeFromTop(28);
    dbuSlider.setBounds(card.removeFromTop(28));

    card.removeFromTop(28);
    midiChBox.setBounds(card.removeFromTop(28));

    auto bottom = card.removeFromBottom(34);
    closeBtn.setBounds(bottom.removeFromRight(80));
    if (standalone::isAvailable())
    {
        bottom.removeFromRight(10);
        audioSetupBtn.setBounds(bottom.removeFromRight(170));
        bottom.removeFromRight(10);
        lowLatencyBtn.setBounds(bottom);
    }
}

} // namespace godeye::ui
