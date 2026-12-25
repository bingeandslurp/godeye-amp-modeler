#pragma once

#include "ui/GodEyeLookAndFeel.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace godeye::ui
{

struct LabeledKnob
{
    juce::Slider slider;
    juce::Label  titleLabel;
    juce::Label  valueLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::function<juce::String(double)> valueFormatter;
};

struct LabeledHorizontalSlider
{
    juce::Slider slider;
    juce::Label  titleLabel;
    juce::Label  valueLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/**
 * Shared base for all 11 module panels: renders the unified header (eyebrow, title, metadata,
 * BYPASSED tag) and provides clean APVTS knob/slider/pill binding helpers without duplication.
 */
class ModulePanelBase : public juce::Component
{
public:
    ModulePanelBase(juce::AudioProcessorValueTreeState& apvtsRef,
                    const GodEyeLookAndFeel& lnfRef,
                    juce::String eyebrowText,
                    juce::String titleText,
                    juce::String subtitleText,
                    const char* bypassParamId)
        : apvts(apvtsRef),
          lnf(lnfRef),
          eyebrow(std::move(eyebrowText)),
          title(std::move(titleText)),
          subtitle(std::move(subtitleText)),
          bypassId(bypassParamId)
    {
    }

    virtual void refresh()
    {
        if (bypassId != nullptr)
        {
            if (auto* raw = apvts.getRawParameterValue(bypassId))
            {
                const bool nowBypassed = raw->load(std::memory_order_relaxed) > 0.5f;
                if (nowBypassed != isBypassed)
                {
                    isBypassed = nowBypassed;
                    repaint();
                }
            }
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto& pal = lnf.getPalette();
        auto bounds     = getLocalBounds().toFloat();

        g.setColour(pal.bgPanel);
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(pal.borderSubtle);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.0f);

        auto hdr = getLocalBounds().reduced(22, 16).removeFromTop(62);

        // Eyebrow
        g.setColour(pal.accent);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(eyebrow, hdr.removeFromTop(16), juce::Justification::centredLeft);

        // Title + optional BYPASSED badge
        auto titleRow = hdr.removeFromTop(28);
        juce::Font titleFont(juce::FontOptions(22.0f, juce::Font::bold));
        g.setFont(titleFont);
        g.setColour(pal.textPrimary);
        const int titleW = juce::GlyphArrangement::getStringWidthInt(titleFont, title) + 12;
        g.drawText(title, titleRow.removeFromLeft(titleW), juce::Justification::centredLeft);

        if (isBypassed)
        {
            auto badge = titleRow.removeFromLeft(78).reduced(4, 5);
            g.setColour(pal.warning.withAlpha(0.18f));
            g.fillRoundedRectangle(badge.toFloat(), 4.0f);
            g.setColour(pal.warning);
            g.drawRoundedRectangle(badge.toFloat(), 4.0f, 1.0f);
            g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
            g.drawText("BYPASSED", badge, juce::Justification::centred);
        }

        // Subtitle
        g.setColour(pal.textMuted);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText(subtitle, hdr, juce::Justification::centredLeft);
    }

protected:
    static constexpr int kHeaderHeight = 84;

    void initKnob(LabeledKnob& k,
                  const char* paramId,
                  const juce::String& labelText,
                  std::function<juce::String(double)> fmt = nullptr)
    {
        k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        k.slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                     juce::MathConstants<float>::pi * 2.75f,
                                     true);
        addAndMakeVisible(k.slider);

        k.titleLabel.setText(labelText, juce::dontSendNotification);
        k.titleLabel.setJustificationType(juce::Justification::centred);
        k.titleLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        k.titleLabel.setColour(juce::Label::textColourId, juce::Colour(0xFF94A3B8));
        addAndMakeVisible(k.titleLabel);

        k.valueLabel.setJustificationType(juce::Justification::centred);
        k.valueLabel.setFont(juce::Font(juce::FontOptions(11.5f)));
        k.valueLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFCBD5E1));
        addAndMakeVisible(k.valueLabel);

        k.valueFormatter = std::move(fmt);
        k.attachment     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, k.slider);

        auto updateValueText = [&k]
        {
            const double val = k.slider.getValue();
            k.valueLabel.setText(k.valueFormatter ? k.valueFormatter(val) : juce::String(val, 1),
                                 juce::dontSendNotification);
        };
        k.slider.onValueChange = updateValueText;
        updateValueText();
    }

    static void layoutKnob(LabeledKnob& k, juce::Rectangle<int> cell)
    {
        auto valueArea = cell.removeFromBottom(16);
        auto titleArea = cell.removeFromBottom(16);
        k.slider.setBounds(cell.reduced(4, 2));
        k.titleLabel.setBounds(titleArea);
        k.valueLabel.setBounds(valueArea);
    }

    void initHSlider(LabeledHorizontalSlider& s,
                     const char* paramId,
                     const juce::String& titleText,
                     const juce::String& suffix)
    {
        s.slider.setSliderStyle(juce::Slider::LinearHorizontal);
        s.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible(s.slider);

        s.titleLabel.setText(titleText, juce::dontSendNotification);
        s.titleLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        s.titleLabel.setColour(juce::Label::textColourId, juce::Colour(0xFF94A3B8));
        addAndMakeVisible(s.titleLabel);

        s.valueLabel.setJustificationType(juce::Justification::centredRight);
        s.valueLabel.setFont(juce::Font(juce::FontOptions(11.5f)));
        s.valueLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFCBD5E1));
        addAndMakeVisible(s.valueLabel);

        s.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, s.slider);

        auto updateText = [&s, suffix]
        {
            const double v    = s.slider.getValue();
            const juce::String prefix = (v > 0.05 && suffix.contains("dB")) ? "+" : "";
            s.valueLabel.setText(prefix + juce::String(v, 1) + suffix, juce::dontSendNotification);
        };
        s.slider.onValueChange = updateText;
        updateText();
    }

    static void layoutHSlider(LabeledHorizontalSlider& s, juce::Rectangle<int> area)
    {
        auto topRow = area.removeFromTop(16);
        s.valueLabel.setBounds(topRow.removeFromRight(68));
        s.titleLabel.setBounds(topRow);
        s.slider.setBounds(area);
    }

    void initPillToggle(juce::TextButton& btn, const char* paramId, const juce::String& text)
    {
        btn.setButtonText(text);
        btn.setClickingTogglesState(true);
        btn.getProperties().set("pill", true);
        addAndMakeVisible(btn);
        buttonAttachments.push_back(
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, paramId, btn));
    }

    void setMetadata(const juce::String& newTitle, const juce::String& newSubtitle)
    {
        if (title != newTitle || subtitle != newSubtitle)
        {
            title    = newTitle;
            subtitle = newSubtitle;
            repaint();
        }
    }

    juce::AudioProcessorValueTreeState& apvts;
    const GodEyeLookAndFeel&            lnf;
    juce::String                        eyebrow;
    juce::String                        title;
    juce::String                        subtitle;
    const char*                         bypassId = nullptr;
    bool                                isBypassed = false;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
};

} // namespace godeye::ui
