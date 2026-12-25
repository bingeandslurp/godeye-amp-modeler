#include "ui/panels/CabPanel.h"
#include "PluginProcessor.h"
#include "state/Parameters.h"

#include <cmath>

namespace godeye::ui
{

CabVisualizer::CabVisualizer(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : processor(procRef),
      lnf(lnfRef)
{
}

void CabVisualizer::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    auto bounds     = getLocalBounds().toFloat().reduced(6.0f);

    g.setColour(juce::Colour(0xFF0A0E14));
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(bounds, 10.0f, 1.0f);

    auto inner   = bounds.reduced(16.0f);
    auto frArea  = inner.removeFromTop(inner.getHeight() * 0.42f);
    inner.removeFromTop(12.0f);
    auto cabArea = inner;

    // 1. Live IR Frequency-Response Curve
    g.setColour(juce::Colour(0xFF0F1520));
    g.fillRoundedRectangle(frArea, 6.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(frArea, 6.0f, 1.0f);

    const auto curve = processor.getCabBlock().getIrMagnitudeCurveDb();
    juce::Path frPath;
    auto plot = frArea.reduced(12.0f, 10.0f);

    for (int i = 0; i < CabBlock::kCurvePoints; ++i)
    {
        const float xNorm = static_cast<float>(i) / static_cast<float>(CabBlock::kCurvePoints - 1);
        const float db    = curve[static_cast<size_t>(i)];
        const float yNorm = 1.0f - std::clamp((db + 36.0f) / 42.0f, 0.0f, 1.0f);
        const float px    = plot.getX() + xNorm * plot.getWidth();
        const float py    = plot.getY() + yNorm * plot.getHeight();
        if (i == 0)
            frPath.startNewSubPath(px, py);
        else
            frPath.lineTo(px, py);
    }

    g.setColour(pal.accent);
    g.strokePath(frPath, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Exposed speakers (1x12, 2x12, or 4x12) + Mic position graphic
    g.setColour(juce::Colour(0xFF131924));
    g.fillRoundedRectangle(cabArea, 8.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(cabArea, 8.0f, 1.2f);

    const int cabModel = static_cast<int>(processor.getAPVTS().getRawParameterValue(ParamIDs::cabModel)->load(std::memory_order_relaxed));
    const int micType  = static_cast<int>(processor.getAPVTS().getRawParameterValue(ParamIDs::cabMic)->load(std::memory_order_relaxed));
    const int rows     = (cabModel == 0 || cabModel == 1) ? 1 : 2;
    const int cols     = (cabModel == 0) ? 1 : 2;

    const float cellW = cabArea.getWidth() / static_cast<float>(cols);
    const float cellH = cabArea.getHeight() / static_cast<float>(rows);
    for (int r = 0; r < rows; ++r)
    {
        for (int c = 0; c < cols; ++c)
        {
            const float cx = cabArea.getX() + (static_cast<float>(c) + 0.5f) * cellW;
            const float cy = cabArea.getY() + (static_cast<float>(r) + 0.5f) * cellH;
            const float spkR = std::min(cellW, cellH) * 0.38f;

            g.setColour(juce::Colour(0xFF1F2937));
            g.fillEllipse(cx - spkR, cy - spkR, spkR * 2.0f, spkR * 2.0f);
            g.setColour(juce::Colour(0xFF0D1117));
            g.fillEllipse(cx - spkR * 0.86f, cy - spkR * 0.86f, spkR * 1.72f, spkR * 1.72f);

            g.setColour(juce::Colour(0xFF1E293B));
            g.drawEllipse(cx - spkR * 0.62f, cy - spkR * 0.62f, spkR * 1.24f, spkR * 1.24f, 1.0f);

            g.setColour(juce::Colour(0xFF18202C));
            g.fillEllipse(cx - spkR * 0.28f, cy - spkR * 0.28f, spkR * 0.56f, spkR * 0.56f);
            g.setColour(pal.borderSubtle);
            g.drawEllipse(cx - spkR * 0.28f, cy - spkR * 0.28f, spkR * 0.56f, spkR * 0.56f, 1.0f);

            // Mic graphic on primary speaker (shifts angle/position with selected Mic)
            if (r == 0 && c == 0)
            {
                const float offsetX = (micType == 1) ? spkR * 0.45f : ((micType == 2 || micType == 3) ? spkR * 0.30f : spkR * 0.14f);
                const float mx = cx + offsetX;
                const float my = cy + spkR * 0.05f;
                g.setColour(pal.accent);
                g.drawLine(mx + 14.0f, my + 24.0f, mx, my, 4.0f);
                g.setColour(micType == 2 ? juce::Colour(0xFFF59E0B) : juce::Colour(0xFFE2E8F0));
                g.fillEllipse(mx - 6.0f, my - 6.0f, 12.0f, 12.0f);
                if (micType == 4) // Dual mic: show 2nd ribbon capsule
                {
                    const float mx2 = cx - spkR * 0.26f;
                    g.setColour(pal.accent.withAlpha(0.75f));
                    g.drawLine(mx2 - 14.0f, my + 22.0f, mx2, my, 3.5f);
                    g.setColour(juce::Colour(0xFFF59E0B));
                    g.fillEllipse(mx2 - 5.0f, my - 5.0f, 10.0f, 10.0f);
                }
            }
        }
    }
}

CabPanel::CabPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(processorRef.getAPVTS(),
                      lnfRef,
                      "CAB · IR CONVOLUTION",
                      "4x12 Cabinet Simulation",
                      "NonUniform{128} · 0 added latency",
                      ParamIDs::cabBypass),
      processor(processorRef),
      visualizer(processorRef, lnfRef)
{
    cabSelector.addItem("1x12 Tweed Combo (CC0)", 1);
    cabSelector.addItem("2x12 Vintage Open (CC0)", 2);
    cabSelector.addItem("4x12 Classic Green (CC0)", 3);
    cabSelector.addItem("4x12 Modern V30 (CC0)", 4);
    cabSelector.addItem("Custom IR (.wav)...", 5);
    cabSelector.onChange = [this]
    {
        const int id = cabSelector.getSelectedId();
        if (id >= 1 && id <= 4)
            processor.selectBuiltInCabModel(id - 1);
        else if (id == 5 && onLoadIrClicked)
            onLoadIrClicked();
    };
    addAndMakeVisible(cabSelector);

    micSelector.addItemList({ "Dynamic 57 (On-Axis)", "Dynamic 57 (Off-Axis)", "Ribbon 121 (Warm)", "Condenser 414 (Bright)", "Dual 57 + 121" }, 1);
    micAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, ParamIDs::cabMic, micSelector);
    addAndMakeVisible(micSelector);

    loadIrButton.onClick = [this] { if (onLoadIrClicked) onLoadIrClicked(); };
    addAndMakeVisible(loadIrButton);

    initKnob(lowCutKnob,  ParamIDs::cabLowCutHz,  "LOW CUT",
             [](double v) { return juce::String(static_cast<int>(std::round(v))) + " Hz"; });
    initKnob(highCutKnob, ParamIDs::cabHighCutHz, "HIGH CUT",
             [](double v) { return juce::String(v / 1000.0, 1) + " kHz"; });
    initKnob(roomKnob,    ParamIDs::cabRoom,      "ROOM",
             [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(mixKnob,     ParamIDs::cabMix,       "MIX",
             [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(levelKnob,   ParamIDs::cabLevelDb,   "LEVEL",
             [](double v) { return (v > 0.05 ? "+" : "") + juce::String(v, 1) + " dB"; });

    initPillToggle(bypassBtn, ParamIDs::cabBypass, "Bypass");
    addAndMakeVisible(visualizer);
}

void CabPanel::refresh()
{
    ModulePanelBase::refresh();
    const int cabModel = static_cast<int>(apvts.getRawParameterValue(ParamIDs::cabModel)->load(std::memory_order_relaxed));
    cabSelector.setSelectedId(std::clamp(cabModel + 1, 1, 5), juce::dontSendNotification);

    const auto irName = processor.getCabBlock().getCurrentIrName();
    setMetadata(irName, "NonUniform{128} Partitioned Convolution · Mic & Room Modeling");
    visualizer.repaint();
}

void CabPanel::resized()
{
    auto b   = getLocalBounds().reduced(22, 16);
    auto hdr = b.removeFromTop(68);
    auto hdrRight = hdr.removeFromRight(490).reduced(0, 14);
    loadIrButton.setBounds(hdrRight.removeFromRight(110));
    hdrRight.removeFromRight(8);
    micSelector.setBounds(hdrRight.removeFromRight(176));
    hdrRight.removeFromRight(8);
    cabSelector.setBounds(hdrRight);

    b.removeFromTop(10);
    auto leftArea = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.42f));
    b.removeFromLeft(18);
    visualizer.setBounds(b);

    auto pillRow = leftArea.removeFromBottom(36);
    bypassBtn.setBounds(pillRow.removeFromLeft(110));
    leftArea.removeFromBottom(14);

    const int rowH = leftArea.getHeight() / 2;
    auto row1      = leftArea.removeFromTop(rowH);
    auto row2      = leftArea;
    const int colW = row1.getWidth() / 3;

    layoutKnob(lowCutKnob,  row1.removeFromLeft(colW));
    layoutKnob(highCutKnob, row1.removeFromLeft(colW));
    layoutKnob(roomKnob,    row1);
    layoutKnob(mixKnob,     row2.removeFromLeft(colW));
    layoutKnob(levelKnob,   row2.removeFromLeft(colW));
}

} // namespace godeye::ui
