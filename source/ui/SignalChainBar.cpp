#include "ui/SignalChainBar.h"
#include "state/Parameters.h"

namespace godeye::ui
{

SignalChainBar::SignalChainBar(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef)
    : apvts(apvtsRef),
      lnf(lnfRef),
      cards {{
          { ChainModuleId::In,     "IN",     "2i2 + Gate",   ParamIDs::gateBypass },
          { ChainModuleId::Wah,    "WAH",    "Pedal",        ParamIDs::wahBypass },
          { ChainModuleId::Comp,   "COMP",   "Optical",      ParamIDs::compBypass },
          { ChainModuleId::Drive,  "DRIVE",  "Mid boost",    ParamIDs::driveBypass },
          { ChainModuleId::Amp,    "AMP",    "Cathedral HG", ParamIDs::ampBypass },
          { ChainModuleId::Eq,     "EQ",     "5-band",       ParamIDs::eqBypass },
          { ChainModuleId::Cab,    "CAB",    "4x12 IR",      ParamIDs::cabBypass },
          { ChainModuleId::Chorus, "CHORUS", "BBD",          ParamIDs::chorusBypass },
          { ChainModuleId::Delay,  "DELAY",  "Analog",       ParamIDs::delayBypass },
          { ChainModuleId::Reverb, "REVERB", "Plate",        ParamIDs::reverbBypass },
          { ChainModuleId::Out,    "OUT",    "Limiter",      nullptr }
      }}
{
}

void SignalChainBar::setSelectedModule(ChainModuleId id)
{
    if (selectedModule != id)
    {
        selectedModule = id;
        repaint();
    }
}

void SignalChainBar::setAmpSubtitle(const juce::String& text)
{
    if (cards[4].subtitle != text)
    {
        cards[4].subtitle = text;
        repaint();
    }
}

void SignalChainBar::setCabSubtitle(const juce::String& text)
{
    if (cards[6].subtitle != text)
    {
        cards[6].subtitle = text;
        repaint();
    }
}

void SignalChainBar::setEffectSubtitles(const juce::String& chorusSub,
                                          const juce::String& delaySub,
                                          const juce::String& reverbSub)
{
    if (cards[7].subtitle != chorusSub || cards[8].subtitle != delaySub || cards[9].subtitle != reverbSub)
    {
        cards[7].subtitle = chorusSub;
        cards[8].subtitle = delaySub;
        cards[9].subtitle = reverbSub;
        repaint();
    }
}

bool SignalChainBar::isModuleBypassed(int idx) const noexcept
{
    if (idx < 0 || idx >= kNumBlocks)
        return false;

    const char* pid = cards[static_cast<size_t>(idx)].bypassParamId;
    if (pid == nullptr)
    {
        if (idx == 10) // OUT limiter status
        {
            if (auto* raw = apvts.getRawParameterValue(ParamIDs::outLimiter))
                return raw->load(std::memory_order_relaxed) < 0.5f;
        }
        return false;
    }

    if (auto* raw = apvts.getRawParameterValue(pid))
        return raw->load(std::memory_order_relaxed) > 0.5f;
    return false;
}

void SignalChainBar::toggleModuleBypass(int idx)
{
    if (idx < 0 || idx >= kNumBlocks)
        return;

    const char* pid = cards[static_cast<size_t>(idx)].bypassParamId;
    if (pid == nullptr && idx == 10)
        pid = ParamIDs::outLimiter;

    if (pid != nullptr)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(pid)))
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
        repaint();
    }
}

void SignalChainBar::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();

    // Connecting signal-flow lines between adjacent cards
    g.setColour(pal.borderSubtle.brighter(0.25f));
    for (int i = 0; i < kNumBlocks - 1; ++i)
    {
        const auto& a = cardBounds[static_cast<size_t>(i)];
        const auto& b = cardBounds[static_cast<size_t>(i + 1)];
        const float y = static_cast<float>(a.getCentreY());
        g.drawLine(static_cast<float>(a.getRight()), y, static_cast<float>(b.getX()), y, 1.5f);
    }

    for (int i = 0; i < kNumBlocks; ++i)
    {
        const auto& card     = cards[static_cast<size_t>(i)];
        const auto  bounds   = cardBounds[static_cast<size_t>(i)].toFloat();
        const bool  selected = (card.id == selectedModule);
        const bool  bypassed = isModuleBypassed(i);

        g.setColour(selected ? pal.bgCardHover : pal.bgCard);
        g.fillRoundedRectangle(bounds, 8.0f);

        g.setColour(selected ? pal.accent : pal.borderSubtle);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 8.0f, selected ? 1.8f : 1.0f);

        auto inner = cardBounds[static_cast<size_t>(i)].reduced(10, 9);
        auto topRow = inner.removeFromTop(18);

        // LED dot on top right
        auto led = topRow.removeFromRight(12).withSizeKeepingCentre(8, 8).toFloat();
        g.setColour(bypassed ? pal.textMuted.withAlpha(0.35f) : pal.accent);
        g.fillEllipse(led);

        // Module Name
        g.setColour(bypassed ? pal.textSecondary : pal.textPrimary);
        g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
        g.drawText(card.title, topRow, juce::Justification::centredLeft);

        // Subtitle
        g.setColour(pal.textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawText(card.subtitle, inner.removeFromTop(22), juce::Justification::centredLeft, true);

        // Status label
        g.setColour(bypassed ? pal.textMuted : pal.accent);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(bypassed ? "BYPASS" : "ON", inner, juce::Justification::bottomLeft);
    }
}

void SignalChainBar::resized()
{
    auto area      = getLocalBounds().reduced(18, 8);
    constexpr int kGap = 10;
    const int cardW    = (area.getWidth() - (kNumBlocks - 1) * kGap) / kNumBlocks;

    for (int i = 0; i < kNumBlocks; ++i)
    {
        cardBounds[static_cast<size_t>(i)] = area.removeFromLeft(cardW);
        if (i < kNumBlocks - 1)
            area.removeFromLeft(kGap);
    }
}

void SignalChainBar::mouseDown(const juce::MouseEvent& event)
{
    const auto pos = event.getPosition();
    for (int i = 0; i < kNumBlocks; ++i)
    {
        const auto& rect = cardBounds[static_cast<size_t>(i)];
        if (! rect.contains(pos))
            continue;

        auto ledHit    = rect.withTrimmedLeft(rect.getWidth() - 28).withTrimmedBottom(rect.getHeight() - 28);
        auto statusHit = rect.withTrimmedTop(rect.getHeight() - 26);

        if (ledHit.contains(pos) || statusHit.contains(pos))
        {
            toggleModuleBypass(i);
        }
        else
        {
            setSelectedModule(cards[static_cast<size_t>(i)].id);
            if (onModuleSelected)
                onModuleSelected(selectedModule);
        }
        return;
    }
}

} // namespace godeye::ui
