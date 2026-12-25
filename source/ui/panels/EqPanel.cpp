#include "ui/panels/EqPanel.h"
#include "PluginProcessor.h"
#include "state/Parameters.h"

#include <algorithm>
#include <cmath>

namespace godeye::ui
{
namespace
{

constexpr const char* kFreqIds[5] = {
    ParamIDs::eqB1FreqHz, ParamIDs::eqB2FreqHz, ParamIDs::eqB3FreqHz, ParamIDs::eqB4FreqHz, ParamIDs::eqB5FreqHz
};
constexpr const char* kGainIds[5] = {
    ParamIDs::eqB1GainDb, ParamIDs::eqB2GainDb, ParamIDs::eqB3GainDb, ParamIDs::eqB4GainDb, ParamIDs::eqB5GainDb
};
constexpr const char* kQIds[5] = {
    ParamIDs::eqB1Q, ParamIDs::eqB2Q, ParamIDs::eqB3Q, ParamIDs::eqB4Q, ParamIDs::eqB5Q
};

} // namespace

InteractiveEqGraph::InteractiveEqGraph(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : processor(procRef),
      lnf(lnfRef)
{
}

float InteractiveEqGraph::freqToX(float hz, juce::Rectangle<float> plot) const noexcept
{
    const float clamped = std::clamp(hz, 20.0f, 20000.0f);
    const float norm    = std::log10(clamped / 20.0f) / std::log10(20000.0f / 20.0f);
    return plot.getX() + norm * plot.getWidth();
}

float InteractiveEqGraph::xToFreq(float x, juce::Rectangle<float> plot) const noexcept
{
    const float norm = std::clamp((x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.0f, 1.0f);
    return 20.0f * std::pow(1000.0f, norm);
}

float InteractiveEqGraph::gainToY(float db, juce::Rectangle<float> plot) const noexcept
{
    const float norm = 1.0f - std::clamp((db + 18.0f) / 36.0f, 0.0f, 1.0f);
    return plot.getY() + norm * plot.getHeight();
}

float InteractiveEqGraph::yToGain(float y, juce::Rectangle<float> plot) const noexcept
{
    const float norm = 1.0f - std::clamp((y - plot.getY()) / std::max(1.0f, plot.getHeight()), 0.0f, 1.0f);
    return std::clamp(norm * 36.0f - 18.0f, -15.0f, 15.0f);
}

int InteractiveEqGraph::hitTestHandle(juce::Point<float> pos, juce::Rectangle<float> plot) const noexcept
{
    auto& apvts    = processor.getAPVTS();
    int   bestBand = -1;
    float bestDist = 22.0f;
    for (int b = 0; b < 5; ++b)
    {
        const float f = apvts.getRawParameterValue(kFreqIds[b])->load(std::memory_order_relaxed);
        const float g = apvts.getRawParameterValue(kGainIds[b])->load(std::memory_order_relaxed);
        const float d = pos.getDistanceFrom({ freqToX(f, plot), gainToY(g, plot) });
        if (d < bestDist)
        {
            bestDist = d;
            bestBand = b;
        }
    }
    return bestBand;
}

void InteractiveEqGraph::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    auto bounds     = getLocalBounds().toFloat().reduced(4.0f);
    g.setColour(juce::Colour(0xFF0A0E14));
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(bounds, 10.0f, 1.0f);

    auto plot = bounds.reduced(24.0f, 18.0f);

    // Grid lines
    g.setColour(pal.borderSubtle.withAlpha(0.5f));
    const float freqs[] = { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 5000.0f, 10000.0f };
    for (float f : freqs)
    {
        const float x = freqToX(f, plot);
        g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
    }
    for (int db = -12; db <= 12; db += 6)
    {
        const float y = gainToY(static_cast<float>(db), plot);
        g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
    }

    auto& apvts = processor.getAPVTS();
    EqParams params;
    params.bypass    = false; // Always plot curve preview even when bypassed
    params.lowCutHz  = apvts.getRawParameterValue(ParamIDs::eqLowCutHz)->load(std::memory_order_relaxed);
    params.highCutHz = apvts.getRawParameterValue(ParamIDs::eqHighCutHz)->load(std::memory_order_relaxed);
    for (size_t b = 0; b < 5; ++b)
    {
        params.bands[b].freqHz = apvts.getRawParameterValue(kFreqIds[b])->load(std::memory_order_relaxed);
        params.bands[b].gainDb = apvts.getRawParameterValue(kGainIds[b])->load(std::memory_order_relaxed);
        params.bands[b].q      = apvts.getRawParameterValue(kQIds[b])->load(std::memory_order_relaxed);
    }

    const bool bypassed = apvts.getRawParameterValue(ParamIDs::eqBypass)->load(std::memory_order_relaxed) > 0.5f;

    juce::Path curve;
    constexpr int kSteps = 128;
    for (int i = 0; i < kSteps; ++i)
    {
        const float norm   = static_cast<float>(i) / static_cast<float>(kSteps - 1);
        const float freqHz = 20.0f * std::pow(1000.0f, norm);
        const double mag   = processor.getEqBlock().getMagnitudeAtFrequency(freqHz, params);
        const float  db    = static_cast<float>(20.0 * std::log10(std::max(1e-4, mag)));
        const float  px    = plot.getX() + norm * plot.getWidth();
        const float  py    = gainToY(db, plot);
        if (i == 0)
            curve.startNewSubPath(px, py);
        else
            curve.lineTo(px, py);
    }

    g.setColour(bypassed ? pal.textMuted : pal.accent);
    g.strokePath(curve, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Band handles
    for (int b = 0; b < 5; ++b)
    {
        const float hx = freqToX(params.bands[static_cast<size_t>(b)].freqHz, plot);
        const float hy = gainToY(params.bands[static_cast<size_t>(b)].gainDb, plot);

        g.setColour(b == draggingBand ? pal.textPrimary : (bypassed ? pal.textMuted : pal.accent));
        g.fillEllipse(hx - 7.5f, hy - 7.5f, 15.0f, 15.0f);
        g.setColour(juce::Colour(0xFF0A0E14));
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.drawText(juce::String(b + 1),
                   static_cast<int>(hx - 7), static_cast<int>(hy - 7), 14, 14,
                   juce::Justification::centred);
    }
}

void InteractiveEqGraph::mouseDown(const juce::MouseEvent& event)
{
    auto plot    = getLocalBounds().toFloat().reduced(28.0f, 22.0f);
    draggingBand = hitTestHandle(event.position, plot);
    repaint();
}

void InteractiveEqGraph::mouseDrag(const juce::MouseEvent& event)
{
    if (draggingBand < 0)
        return;

    auto plot = getLocalBounds().toFloat().reduced(28.0f, 22.0f);
    auto& apvts = processor.getAPVTS();
    const float newFreq = xToFreq(event.position.x, plot);
    const float newGain = yToGain(event.position.y, plot);

    if (auto* pf = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(kFreqIds[draggingBand])))
        pf->setValueNotifyingHost(pf->convertTo0to1(newFreq));
    if (auto* pg = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(kGainIds[draggingBand])))
        pg->setValueNotifyingHost(pg->convertTo0to1(newGain));

    repaint();
}

void InteractiveEqGraph::mouseUp(const juce::MouseEvent&)
{
    draggingBand = -1;
    repaint();
}

void InteractiveEqGraph::mouseDoubleClick(const juce::MouseEvent& event)
{
    auto plot   = getLocalBounds().toFloat().reduced(28.0f, 22.0f);
    const int b = hitTestHandle(event.position, plot);
    if (b >= 0)
    {
        if (auto* pg = dynamic_cast<juce::RangedAudioParameter*>(processor.getAPVTS().getParameter(kGainIds[b])))
            pg->setValueNotifyingHost(pg->convertTo0to1(0.0f));
        repaint();
    }
}

void InteractiveEqGraph::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    auto plot   = getLocalBounds().toFloat().reduced(28.0f, 22.0f);
    const int b = hitTestHandle(event.position, plot);
    if (b >= 0)
    {
        if (auto* pq = dynamic_cast<juce::RangedAudioParameter*>(processor.getAPVTS().getParameter(kQIds[b])))
        {
            const float curQ = pq->convertFrom0to1(pq->getValue());
            pq->setValueNotifyingHost(pq->convertTo0to1(curQ + wheel.deltaY * 0.6f));
            repaint();
        }
    }
}

EqPanel::EqPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(processorRef.getAPVTS(),
                      lnfRef,
                      "EQ · POST-AMP PARAMETRIC",
                      "5-Band Parametric EQ",
                      "Drag band handles 1-5 to shape · Scroll wheel for Q",
                      ParamIDs::eqBypass),
      eqGraph(processorRef, lnfRef)
{
    initKnob(lowCutKnob,  ParamIDs::eqLowCutHz,  "LOW CUT",
             [](double v) { return juce::String(static_cast<int>(std::round(v))) + " Hz"; });
    initKnob(highCutKnob, ParamIDs::eqHighCutHz, "HIGH CUT",
             [](double v) { return juce::String(v / 1000.0, 1) + " kHz"; });
    initPillToggle(bypassBtn, ParamIDs::eqBypass, "Bypass");
    addAndMakeVisible(eqGraph);
}

void EqPanel::refresh()
{
    ModulePanelBase::refresh();
    eqGraph.repaint();
}

void EqPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);

    auto leftCol = b.removeFromLeft(160);
    b.removeFromLeft(16);
    eqGraph.setBounds(b);

    bypassBtn.setBounds(leftCol.removeFromBottom(36).reduced(10, 0));
    leftCol.removeFromBottom(14);
    const int kh = leftCol.getHeight() / 2;
    layoutKnob(lowCutKnob,  leftCol.removeFromTop(kh));
    layoutKnob(highCutKnob, leftCol);
}

} // namespace godeye::ui
