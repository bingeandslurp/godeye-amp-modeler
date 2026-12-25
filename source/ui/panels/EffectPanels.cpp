#include "ui/panels/EffectPanels.h"
#include "PluginProcessor.h"
#include "StandaloneSupport.h"
#include "state/Parameters.h"

#include <algorithm>
#include <cmath>

namespace godeye::ui
{
namespace
{

void drawVisualBox(juce::Graphics& g, juce::Rectangle<int> area, const ThemePalette& pal)
{
    auto f = area.toFloat().reduced(4.0f);
    g.setColour(juce::Colour(0xFF0A0E14));
    g.fillRoundedRectangle(f, 10.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(f, 10.0f, 1.0f);
}

void drawStereoMetersBox(juce::Graphics& g,
                         juce::Rectangle<float> box,
                         const MeterSnapshot& m,
                         const ThemePalette& pal,
                         const juce::String& title)
{
    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText(title, box.removeFromTop(22.0f), juce::Justification::centredLeft);

    auto drawBar = [&](juce::Rectangle<float> r, const juce::String& ch, float peak, float rms)
    {
        g.setColour(pal.textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(ch, r.removeFromLeft(20.0f), juce::Justification::centredLeft);

        g.setColour(pal.bgTrack);
        g.fillRoundedRectangle(r, 4.0f);

        const float pkNorm  = std::clamp((juce::Decibels::gainToDecibels(peak, -60.0f) + 60.0f) / 60.0f, 0.0f, 1.0f);
        const float rmsNorm = std::clamp((juce::Decibels::gainToDecibels(rms, -60.0f) + 60.0f) / 60.0f, 0.0f, 1.0f);

        if (rmsNorm > 0.0f)
        {
            g.setColour(pal.accent.withAlpha(0.45f));
            g.fillRoundedRectangle(r.withWidth(r.getWidth() * rmsNorm), 4.0f);
        }
        if (pkNorm > 0.0f)
        {
            g.setColour(peak >= 0.99f ? pal.danger : pal.accent);
            g.fillRoundedRectangle(r.withWidth(r.getWidth() * pkNorm).reduced(0.0f, 2.0f), 3.0f);
        }
    };

    drawBar(box.removeFromTop(20.0f), "L", m.peakL, m.rmsL);
    box.removeFromTop(8.0f);
    drawBar(box.removeFromTop(20.0f), "R", m.peakR, m.rmsR);
}

} // namespace

// ============================================================================
// 1. InPanel (+ Gate Transfer Curve)
// ============================================================================
InPanel::InPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "INPUT · INTERFACE & GATE",
                      "Input Calibration & Noise Gate",
                      "15 Hz DC Blocker · Focusrite 2i2 Channel Routing",
                      ParamIDs::gateBypass),
      processor(procRef)
{
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = chButtons[static_cast<size_t>(i)];
        btn.onClick = [this, i]
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::inChannel)))
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(btn);
    }

    initHSlider(trimSlider, ParamIDs::inTrimDb, "INPUT TRIM", " dB");
    initKnob(threshKnob,  ParamIDs::gateThreshDb,  "THRESHOLD", [](double v) { return juce::String(static_cast<int>(std::round(v))) + " dB"; });
    initKnob(attackKnob,  ParamIDs::gateAttackMs,  "ATTACK",    [](double v) { return juce::String(v, 1) + " ms"; });
    initKnob(holdKnob,    ParamIDs::gateHoldMs,    "HOLD",      [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initKnob(releaseKnob, ParamIDs::gateReleaseMs, "RELEASE",   [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initPillToggle(gateBypassBtn, ParamIDs::gateBypass, "Gate Bypass");
}

void InPanel::refresh()
{
    ModulePanelBase::refresh();
    const int ch = static_cast<int>(apvts.getRawParameterValue(ParamIDs::inChannel)->load(std::memory_order_relaxed));
    for (int i = 0; i < 3; ++i)
        chButtons[static_cast<size_t>(i)].setToggleState(i == ch, juce::dontSendNotification);
    repaint();
}

void InPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto inner = visualBounds.toFloat().reduced(18.0f);
    auto meterBox = inner.removeFromTop(78.0f);
    drawStereoMetersBox(g, meterBox, processor.getInputMeters(), pal, "INPUT STEREO METERS");

    // Monitoring tip / speaker warning
    const bool warnSpeakers = standalone::isAvailable() && standalone::isUsingBuiltInSpeakers() && ! standalone::isInputMuted();
    g.setColour(warnSpeakers ? pal.warning : pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f, warnSpeakers ? juce::Font::bold : juce::Font::plain)));
    g.drawText(warnSpeakers ? "Warning: Built-in speakers active — use headphones to prevent feedback."
                            : "Tip: Turn off Focusrite 2i2 Direct Monitor so you hear processed audio only.",
               inner.removeFromBottom(20.0f), juce::Justification::centredLeft);

    // Gate transfer curve (-90..0 dB input vs output)
    inner.removeFromBottom(8.0f);
    auto plot = inner.reduced(6.0f, 4.0f);
    g.setColour(pal.borderSubtle.withAlpha(0.5f));
    g.drawRect(plot, 1.0f);

    const float threshDb = apvts.getRawParameterValue(ParamIDs::gateThreshDb)->load(std::memory_order_relaxed);
    const float tNorm    = std::clamp((threshDb + 90.0f) / 90.0f, 0.0f, 1.0f);
    const float tx       = plot.getX() + tNorm * plot.getWidth();
    const float ty       = plot.getBottom() - tNorm * plot.getHeight();

    // Threshold marker line
    g.setColour(pal.warning.withAlpha(0.75f));
    g.drawVerticalLine(static_cast<int>(tx), plot.getY(), plot.getBottom());
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("Thresh " + juce::String(static_cast<int>(std::round(threshDb))) + " dB",
               static_cast<int>(tx + 6), static_cast<int>(plot.getY() + 6), 120, 18, juce::Justification::centredLeft);

    juce::Path curve;
    if (isBypassed)
    {
        curve.startNewSubPath(plot.getBottomLeft());
        curve.lineTo(plot.getTopRight());
    }
    else
    {
        curve.startNewSubPath(plot.getX(), plot.getBottom());
        curve.lineTo(tx, plot.getBottom());
        curve.lineTo(tx, ty);
        curve.lineTo(plot.getRight(), plot.getY());
    }
    g.setColour(isBypassed ? pal.textMuted : pal.accent);
    g.strokePath(curve, juce::PathStrokeType(2.4f));
}

void InPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);

    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    auto chRow = left.removeFromTop(32);
    const int cw = (chRow.getWidth() - 16) / 3;
    for (int i = 0; i < 3; ++i)
    {
        chButtons[static_cast<size_t>(i)].setBounds(chRow.removeFromLeft(cw));
        if (i < 2) chRow.removeFromLeft(8);
    }

    left.removeFromTop(14);
    layoutHSlider(trimSlider, left.removeFromTop(38));
    left.removeFromTop(12);

    gateBypassBtn.setBounds(left.removeFromBottom(36).removeFromLeft(124));
    left.removeFromBottom(10);

    const int kw = left.getWidth() / 4;
    layoutKnob(threshKnob,  left.removeFromLeft(kw));
    layoutKnob(attackKnob,  left.removeFromLeft(kw));
    layoutKnob(holdKnob,    left.removeFromLeft(kw));
    layoutKnob(releaseKnob, left);
}

// ============================================================================
// 2. WahPanel
// ============================================================================
WahPanel::WahPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "WAH · RESONANT FILTER", "Cry-Style Wah Pedal",
                      "TPT State-Variable Filter · MIDI Expression CC 11 Ready", ParamIDs::wahBypass),
      processor(procRef)
{
    pedalBtn.onClick = [this] { if (auto* p = apvts.getParameter(ParamIDs::wahMode)) p->setValueNotifyingHost(0.0f); };
    autoBtn.onClick  = [this] { if (auto* p = apvts.getParameter(ParamIDs::wahMode)) p->setValueNotifyingHost(1.0f); };
    addAndMakeVisible(pedalBtn);
    addAndMakeVisible(autoBtn);

    initKnob(posKnob,   ParamIDs::wahPos,        "POSITION",  [](double v) { return juce::String(static_cast<int>(std::round(v * 100.0))) + "%"; });
    initKnob(qKnob,     ParamIDs::wahQ,          "RESONANCE", [](double v) { return juce::String(v, 1); });
    initKnob(levelKnob, ParamIDs::wahLevelDb,    "LEVEL",     [](double v) { return (v > 0.05 ? "+" : "") + juce::String(v, 1) + " dB"; });
    initKnob(rateKnob,  ParamIDs::wahAutoRateHz, "AUTO RATE", [](double v) { return juce::String(v, 1) + " Hz"; });
    initPillToggle(bypassBtn, ParamIDs::wahBypass, "Bypass");
}

void WahPanel::refresh()
{
    ModulePanelBase::refresh();
    const int mode = static_cast<int>(apvts.getRawParameterValue(ParamIDs::wahMode)->load(std::memory_order_relaxed));
    pedalBtn.setToggleState(mode == 0, juce::dontSendNotification);
    autoBtn.setToggleState(mode == 1, juce::dontSendNotification);
    repaint();
}

void WahPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto plot = visualBounds.toFloat().reduced(24.0f);
    const float pos = apvts.getRawParameterValue(ParamIDs::wahPos)->load(std::memory_order_relaxed);
    const float q   = apvts.getRawParameterValue(ParamIDs::wahQ)->load(std::memory_order_relaxed);
    const float fc  = 360.0f * std::pow(2200.0f / 360.0f, pos);

    juce::Path resp;
    constexpr int N = 120;
    for (int i = 0; i < N; ++i)
    {
        const float xNorm = static_cast<float>(i) / static_cast<float>(N - 1);
        const float f     = 80.0f * std::pow(10000.0f / 80.0f, xNorm);
        const float ratio = f / fc - fc / f;
        const float mag   = 1.0f / std::sqrt(1.0f + q * q * ratio * ratio);
        const float px    = plot.getX() + xNorm * plot.getWidth();
        const float py    = plot.getBottom() - mag * plot.getHeight() * 0.85f - 10.0f;
        if (i == 0) resp.startNewSubPath(px, py);
        else resp.lineTo(px, py);
    }

    g.setColour(isBypassed ? pal.textMuted : pal.accent);
    g.strokePath(resp, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText("Peak: " + juce::String(static_cast<int>(std::round(fc))) + " Hz",
               plot.toNearestInt().removeFromTop(22), juce::Justification::centredRight);
}

void WahPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    auto modeRow = left.removeFromTop(32);
    pedalBtn.setBounds(modeRow.removeFromLeft(100));
    modeRow.removeFromLeft(8);
    autoBtn.setBounds(modeRow.removeFromLeft(100));

    bypassBtn.setBounds(left.removeFromBottom(36).removeFromLeft(110));
    left.removeFromBottom(12);
    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    layoutKnob(posKnob,   r1.removeFromLeft(r1.getWidth() / 2));
    layoutKnob(qKnob,     r1);
    layoutKnob(levelKnob, r2.removeFromLeft(r2.getWidth() / 2));
    layoutKnob(rateKnob,  r2);
}

// ============================================================================
// 3. CompPanel
// ============================================================================
CompPanel::CompPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "COMP · OPTICAL DYNAMICS", "Optical Compressor",
                      "Feed-Forward Soft-Knee Compressor · Parallel Blend", ParamIDs::compBypass),
      processor(procRef)
{
    initKnob(threshKnob,  ParamIDs::compThreshDb,  "THRESH",  [](double v) { return juce::String(static_cast<int>(std::round(v))) + " dB"; });
    initKnob(ratioKnob,   ParamIDs::compRatio,     "RATIO",   [](double v) { return juce::String(v, 1) + ":1"; });
    initKnob(attackKnob,  ParamIDs::compAttackMs,  "ATTACK",  [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initKnob(releaseKnob, ParamIDs::compReleaseMs, "RELEASE", [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initKnob(makeupKnob,  ParamIDs::compMakeupDb,  "MAKEUP",  [](double v) { return "+" + juce::String(v, 1) + " dB"; });
    initKnob(mixKnob,     ParamIDs::compMix,       "MIX",     [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initPillToggle(softKneeBtn, ParamIDs::compSoftKnee, "Soft Knee");
    initPillToggle(bypassBtn,   ParamIDs::compBypass,   "Bypass");
}

void CompPanel::refresh()
{
    ModulePanelBase::refresh();
    repaint();
}

void CompPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto inner = visualBounds.toFloat().reduced(20.0f);
    auto grArea = inner.removeFromRight(42.0f);
    inner.removeFromRight(14.0f);

    // Gain Reduction vertical meter
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("GR", grArea.removeFromTop(16.0f), juce::Justification::centred);
    g.setColour(pal.bgTrack);
    g.fillRoundedRectangle(grArea, 4.0f);
    const float grDb   = processor.getCompBlock().getGainReductionDb();
    const float grNorm = std::clamp(-grDb / 24.0f, 0.0f, 1.0f);
    if (grNorm > 0.0f)
    {
        g.setColour(pal.warning);
        g.fillRoundedRectangle(grArea.withHeight(grArea.getHeight() * grNorm), 4.0f);
    }

    // Compression transfer curve (-60..0 dB)
    const float thresh = apvts.getRawParameterValue(ParamIDs::compThreshDb)->load(std::memory_order_relaxed);
    const float ratio  = std::max(1.0f, apvts.getRawParameterValue(ParamIDs::compRatio)->load(std::memory_order_relaxed));
    g.setColour(pal.borderSubtle.withAlpha(0.5f));
    g.drawRect(inner, 1.0f);

    juce::Path curve;
    for (int i = 0; i <= 60; ++i)
    {
        const float inDb = -60.0f + static_cast<float>(i);
        float outDb      = inDb;
        if (! isBypassed && inDb > thresh)
            outDb = thresh + (inDb - thresh) / ratio;
        const float px = inner.getX() + (static_cast<float>(i) / 60.0f) * inner.getWidth();
        const float py = inner.getBottom() - std::clamp((outDb + 60.0f) / 60.0f, 0.0f, 1.0f) * inner.getHeight();
        if (i == 0) curve.startNewSubPath(px, py);
        else curve.lineTo(px, py);
    }
    g.setColour(isBypassed ? pal.textMuted : pal.accent);
    g.strokePath(curve, juce::PathStrokeType(2.4f));
}

void CompPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    auto pills = left.removeFromBottom(36);
    bypassBtn.setBounds(pills.removeFromLeft(105));
    pills.removeFromLeft(8);
    softKneeBtn.setBounds(pills.removeFromLeft(115));
    left.removeFromBottom(12);

    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    const int cw = r1.getWidth() / 3;
    layoutKnob(threshKnob,  r1.removeFromLeft(cw));
    layoutKnob(ratioKnob,   r1.removeFromLeft(cw));
    layoutKnob(attackKnob,  r1);
    layoutKnob(releaseKnob, r2.removeFromLeft(cw));
    layoutKnob(makeupKnob,  r2.removeFromLeft(cw));
    layoutKnob(mixKnob,     r2);
}

// ============================================================================
// 4. DrivePanel (Green Overdrive Pedal graphic)
// ============================================================================
DrivePanel::DrivePanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "DRIVE · OVERDRIVE PEDAL", "GodEye Mid-Boost Overdrive",
                      "Asymmetric Diode Soft-Clipper · 2x/4x Polyphase Oversampling", ParamIDs::driveBypass),
      processor(procRef)
{
    os2xBtn.onClick = [this] { if (auto* p = apvts.getParameter(ParamIDs::driveOs)) p->setValueNotifyingHost(0.0f); };
    os4xBtn.onClick = [this] { if (auto* p = apvts.getParameter(ParamIDs::driveOs)) p->setValueNotifyingHost(1.0f); };
    addAndMakeVisible(os2xBtn);
    addAndMakeVisible(os4xBtn);

    initKnob(gainKnob,   ParamIDs::driveGain,     "DRIVE");
    initKnob(toneKnob,   ParamIDs::driveTone,     "TONE");
    initKnob(levelKnob,  ParamIDs::driveLevel,    "LEVEL");
    initKnob(lowCutKnob, ParamIDs::driveLowCutHz, "LOW CUT", [](double v) { return juce::String(static_cast<int>(std::round(v))) + " Hz"; });
    initKnob(midKnob,    ParamIDs::driveMidDb,    "MID",     [](double v) { return (v > 0.05 ? "+" : "") + juce::String(v, 1) + " dB"; });
    initPillToggle(bypassBtn, ParamIDs::driveBypass, "Bypass");
}

void DrivePanel::refresh()
{
    ModulePanelBase::refresh();
    const int os = static_cast<int>(apvts.getRawParameterValue(ParamIDs::driveOs)->load(std::memory_order_relaxed));
    os2xBtn.setToggleState(os == 0, juce::dontSendNotification);
    os4xBtn.setToggleState(os == 1, juce::dontSendNotification);
    repaint();
}

void DrivePanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, pedalBounds, pal);

    // Draw green stompbox pedal centered inside pedalBounds
    auto box = pedalBounds.toFloat().withSizeKeepingCentre(210.0f, std::min(330.0f, pedalBounds.getHeight() - 28.0f));
    g.setColour(juce::Colour(0xFF15803D));
    g.fillRoundedRectangle(box, 14.0f);
    g.setColour(juce::Colour(0xFF22C55E));
    g.drawRoundedRectangle(box, 14.0f, 2.0f);

    // LED at top center
    g.setColour(isBypassed ? juce::Colour(0xFF3F1D1D) : juce::Colour(0xFFEF4444));
    g.fillEllipse(box.getCentreX() - 5.0f, box.getY() + 18.0f, 10.0f, 10.0f);

    // 3 synced knobs (DRIVE, TONE, LEVEL)
    const float vals[3] = {
        static_cast<float>(gainKnob.slider.getValue() / 10.0),
        static_cast<float>(toneKnob.slider.getValue() / 10.0),
        static_cast<float>(levelKnob.slider.getValue() / 10.0)
    };
    const char* names[3] = { "DRIVE", "TONE", "LEVEL" };
    const juce::Point<float> centers[3] = {
        { box.getX() + 52.0f, box.getY() + 72.0f },
        { box.getRight() - 52.0f, box.getY() + 72.0f },
        { box.getCentreX(), box.getY() + 132.0f }
    };

    constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
    constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;
    for (int i = 0; i < 3; ++i)
    {
        const float r = 20.0f;
        const auto  c = centers[i];
        g.setColour(juce::Colour(0xFF0F172A));
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.setColour(juce::Colour(0xFFE2E8F0));
        g.drawEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.5f);
        const float a = startAng + vals[i] * (endAng - startAng);
        g.drawLine(c.x, c.y, c.x + std::sin(a) * r * 0.8f, c.y - std::cos(a) * r * 0.8f, 2.2f);
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.drawText(names[i], static_cast<int>(c.x - 24), static_cast<int>(c.y + 22), 48, 14, juce::Justification::centred);
    }

    // Footswitch pad at bottom
    auto pad = box.reduced(16.0f).removeFromBottom(82.0f);
    footswitchHitBounds = pad.toNearestInt();
    g.setColour(juce::Colour(0xFF0A120E));
    g.fillRoundedRectangle(pad, 8.0f);
    g.setColour(juce::Colour(0xFFCBD5E1));
    g.fillEllipse(pad.getCentreX() - 12.0f, pad.getCentreY() - 12.0f, 24.0f, 24.0f);
}

void DrivePanel::mouseDown(const juce::MouseEvent& e)
{
    if (footswitchHitBounds.contains(e.getPosition()))
    {
        if (auto* p = apvts.getParameter(ParamIDs::driveBypass))
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
    }
}

void DrivePanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    pedalBounds = b;

    auto bottom = left.removeFromBottom(36);
    bypassBtn.setBounds(bottom.removeFromLeft(105));
    bottom.removeFromLeft(12);
    os2xBtn.setBounds(bottom.removeFromLeft(66));
    bottom.removeFromLeft(6);
    os4xBtn.setBounds(bottom.removeFromLeft(66));
    left.removeFromBottom(12);

    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    const int cw = r1.getWidth() / 3;
    layoutKnob(gainKnob,   r1.removeFromLeft(cw));
    layoutKnob(toneKnob,   r1.removeFromLeft(cw));
    layoutKnob(levelKnob,  r1);
    layoutKnob(lowCutKnob, r2.removeFromLeft(cw));
    layoutKnob(midKnob,    r2.removeFromLeft(cw));
}

// ============================================================================
// 5. ChorusPanel
// ============================================================================
ChorusPanel::ChorusPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "CHORUS · STEREO MODULATION", "Stereo Chorus",
                      "Selectable BBD Analog, Tri-Chorus & Spatial Dimension", ParamIDs::chorusBypass),
      processor(procRef)
{
    typeBox.addItemList({ "BBD Analog", "Tri-Chorus", "Dimension" }, 1);
    typeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, ParamIDs::chorusType, typeBox);
    addAndMakeVisible(typeBox);

    initKnob(rateKnob,  ParamIDs::chorusRateHz,  "RATE",  [](double v) { return juce::String(v, 2) + " Hz"; });
    initKnob(depthKnob, ParamIDs::chorusDepth,   "DEPTH", [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(mixKnob,   ParamIDs::chorusMix,     "MIX",   [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(delayKnob, ParamIDs::chorusDelayMs, "DELAY", [](double v) { return juce::String(v, 1) + " ms"; });
    initPillToggle(bypassBtn, ParamIDs::chorusBypass, "Bypass");
}

void ChorusPanel::refresh() { ModulePanelBase::refresh(); repaint(); }

void ChorusPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto plot = visualBounds.toFloat().reduced(24.0f);
    const float rate  = apvts.getRawParameterValue(ParamIDs::chorusRateHz)->load(std::memory_order_relaxed);
    const float depth = apvts.getRawParameterValue(ParamIDs::chorusDepth)->load(std::memory_order_relaxed) * 0.01f;

    juce::Path pathL, pathR;
    for (int i = 0; i <= 120; ++i)
    {
        const float t  = static_cast<float>(i) / 120.0f;
        const float ph = t * std::max(0.5f, rate) * 6.2831853f;
        const float yL = plot.getCentreY() - std::sin(ph) * depth * plot.getHeight() * 0.38f;
        const float yR = plot.getCentreY() - std::cos(ph) * depth * plot.getHeight() * 0.38f;
        const float px = plot.getX() + t * plot.getWidth();
        if (i == 0) { pathL.startNewSubPath(px, yL); pathR.startNewSubPath(px, yR); }
        else        { pathL.lineTo(px, yL);          pathR.lineTo(px, yR); }
    }
    g.setColour(isBypassed ? pal.textMuted : pal.accent);
    g.strokePath(pathL, juce::PathStrokeType(2.2f));
    g.setColour(isBypassed ? pal.textMuted.withAlpha(0.5f) : pal.accent.withAlpha(0.45f));
    g.strokePath(pathR, juce::PathStrokeType(2.2f));
}

void ChorusPanel::resized()
{
    auto b   = getLocalBounds().reduced(22, 16);
    auto hdr = b.removeFromTop(68);
    typeBox.setBounds(hdr.removeFromRight(180).reduced(0, 16));
    b.removeFromTop(10);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    bypassBtn.setBounds(left.removeFromBottom(36).removeFromLeft(110));
    left.removeFromBottom(14);
    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    layoutKnob(rateKnob,  r1.removeFromLeft(r1.getWidth() / 2));
    layoutKnob(depthKnob, r1);
    layoutKnob(mixKnob,   r2.removeFromLeft(r2.getWidth() / 2));
    layoutKnob(delayKnob, r2);
}

// ============================================================================
// 6. DelayPanel (Decaying repeat bars)
// ============================================================================
DelayPanel::DelayPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "DELAY · STEREO / ECHO", "Stereo Delay",
                      "Manual · Digital · Analog · Stereo Ping-Pong", ParamIDs::delayBypass),
      processor(procRef)
{
    typeBox.addItemList({ "Manual", "Digital", "Analog", "Stereo Ping-Pong" }, 1);
    typeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, ParamIDs::delayType, typeBox);
    addAndMakeVisible(typeBox);

    initKnob(timeKnob,     ParamIDs::delayTimeMs,   "TIME",     [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initKnob(feedbackKnob, ParamIDs::delayFeedback, "FEEDBACK", [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(mixKnob,      ParamIDs::delayMix,      "MIX",      [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(modKnob,      ParamIDs::delayMod,      "MOD",      [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(duckKnob,     ParamIDs::delayDuck,     "DUCK",     [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(toneKnob,     ParamIDs::delayTone,     "TONE");

    divBox.addItemList({ "1/1", "1/2", "1/4", "1/4d", "1/4t", "1/8", "1/8d", "1/8t", "1/16" }, 1);
    divAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, ParamIDs::delayDiv, divBox);
    addAndMakeVisible(divBox);

    initPillToggle(bypassBtn,   ParamIDs::delayBypass,   "Bypass");
    initPillToggle(syncBtn,     ParamIDs::delaySync,     "Sync");
    initPillToggle(pingPongBtn, ParamIDs::delayPingPong, "Ping-Pong");
}

void DelayPanel::refresh() { ModulePanelBase::refresh(); repaint(); }

void DelayPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto plot = visualBounds.toFloat().reduced(24.0f);
    const float fb  = std::clamp(apvts.getRawParameterValue(ParamIDs::delayFeedback)->load(std::memory_order_relaxed) * 0.01f, 0.0f, 0.95f);
    const float mix = std::clamp(apvts.getRawParameterValue(ParamIDs::delayMix)->load(std::memory_order_relaxed) * 0.01f, 0.05f, 1.0f);
    const bool pp   = apvts.getRawParameterValue(ParamIDs::delayPingPong)->load(std::memory_order_relaxed) > 0.5f;

    constexpr int kTaps = 10;
    const float spacing = plot.getWidth() / static_cast<float>(kTaps + 1);
    float amp = mix;
    for (int t = 1; t <= kTaps; ++t)
    {
        const float x = plot.getX() + static_cast<float>(t) * spacing;
        const float h = amp * plot.getHeight() * 0.8f;
        const float y = pp ? (t % 2 == 0 ? plot.getCentreY() - h * 0.5f : plot.getCentreY()) : (plot.getBottom() - h);
        g.setColour((isBypassed ? pal.textMuted : pal.accent).withAlpha(std::clamp(amp + 0.25f, 0.15f, 1.0f)));
        g.fillRoundedRectangle(x - 6.0f, y, 12.0f, std::max(4.0f, pp ? h * 0.5f : h), 3.0f);
        amp *= fb;
    }
}

void DelayPanel::resized()
{
    auto b   = getLocalBounds().reduced(22, 16);
    auto hdr = b.removeFromTop(68);
    typeBox.setBounds(hdr.removeFromRight(180).reduced(0, 16));
    b.removeFromTop(10);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    auto pills = left.removeFromBottom(36);
    bypassBtn.setBounds(pills.removeFromLeft(90));   pills.removeFromLeft(6);
    syncBtn.setBounds(pills.removeFromLeft(76));     pills.removeFromLeft(6);
    pingPongBtn.setBounds(pills.removeFromLeft(96)); pills.removeFromLeft(6);
    divBox.setBounds(pills);
    left.removeFromBottom(10);

    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    const int cw = r1.getWidth() / 3;
    layoutKnob(timeKnob,     r1.removeFromLeft(cw));
    layoutKnob(feedbackKnob, r1.removeFromLeft(cw));
    layoutKnob(mixKnob,      r1);
    layoutKnob(modKnob,      r2.removeFromLeft(cw));
    layoutKnob(duckKnob,     r2.removeFromLeft(cw));
    layoutKnob(toneKnob,     r2);
}

// ============================================================================
// 7. ReverbPanel (Early reflections + decay envelope)
// ============================================================================
ReverbPanel::ReverbPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "REVERB · HADAMARD FDN", "Plate / Hall / Room / Cathedral",
                      "Early Reflections + 4-Channel Damped FDN Tail", ParamIDs::reverbBypass),
      processor(procRef)
{
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = typeButtons[static_cast<size_t>(i)];
        btn.onClick = [this, i]
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ParamIDs::reverbType)))
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
        };
        addAndMakeVisible(btn);
    }

    initKnob(decayKnob,    ParamIDs::reverbDecayS,     "DECAY",     [](double v) { return juce::String(v, 1) + " s"; });
    initKnob(predelayKnob, ParamIDs::reverbPredelayMs, "PRE-DELAY", [](double v) { return juce::String(static_cast<int>(std::round(v))) + " ms"; });
    initKnob(sizeKnob,     ParamIDs::reverbSize,       "SIZE",      [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(dampKnob,     ParamIDs::reverbDamp,       "DAMPING",   [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(mixKnob,      ParamIDs::reverbMix,        "MIX",       [](double v) { return juce::String(static_cast<int>(std::round(v))) + "%"; });
    initKnob(toneKnob,     ParamIDs::reverbTone,       "TONE");
    initPillToggle(bypassBtn, ParamIDs::reverbBypass, "Bypass");
}

void ReverbPanel::refresh()
{
    ModulePanelBase::refresh();
    const int t = static_cast<int>(apvts.getRawParameterValue(ParamIDs::reverbType)->load(std::memory_order_relaxed));
    for (int i = 0; i < 4; ++i)
        typeButtons[static_cast<size_t>(i)].setToggleState(i == t, juce::dontSendNotification);
    repaint();
}

void ReverbPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto plot = visualBounds.toFloat().reduced(24.0f);
    const float decay   = apvts.getRawParameterValue(ParamIDs::reverbDecayS)->load(std::memory_order_relaxed);
    const float preMs   = apvts.getRawParameterValue(ParamIDs::reverbPredelayMs)->load(std::memory_order_relaxed);
    const float preFrac = std::clamp(preMs / 200.0f, 0.0f, 0.25f);

    // Early reflection spikes
    const float erOffsets[4] = { 0.02f, 0.06f, 0.11f, 0.16f };
    const float erHeights[4] = { 0.72f, 0.54f, 0.38f, 0.28f };
    g.setColour((isBypassed ? pal.textMuted : pal.accent).withAlpha(0.75f));
    for (int i = 0; i < 4; ++i)
    {
        const float x = plot.getX() + (preFrac + erOffsets[i]) * plot.getWidth();
        const float h = erHeights[i] * plot.getHeight() * 0.7f;
        g.drawLine(x, plot.getBottom(), x, plot.getBottom() - h, 2.5f);
    }

    // Exponential decay envelope
    juce::Path env;
    const float tailStart = plot.getX() + preFrac * plot.getWidth();
    env.startNewSubPath(tailStart, plot.getBottom() - plot.getHeight() * 0.75f);
    for (int i = 1; i <= 80; ++i)
    {
        const float tNorm = static_cast<float>(i) / 80.0f;
        const float yNorm = std::exp(-tNorm * (6.0f / std::max(0.4f, decay)));
        const float px    = tailStart + tNorm * (plot.getRight() - tailStart);
        const float py    = plot.getBottom() - yNorm * plot.getHeight() * 0.75f;
        env.lineTo(px, py);
    }
    g.setColour(isBypassed ? pal.textMuted : pal.accent);
    g.strokePath(env, juce::PathStrokeType(2.4f));
}

void ReverbPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    auto pills = left.removeFromBottom(36);
    bypassBtn.setBounds(pills.removeFromLeft(86));
    pills.removeFromLeft(8);
    const int tw = (pills.getWidth() - 18) / 4;
    for (int i = 0; i < 4; ++i)
    {
        typeButtons[static_cast<size_t>(i)].setBounds(pills.removeFromLeft(tw));
        if (i < 3) pills.removeFromLeft(6);
    }
    left.removeFromBottom(10);

    const int rowH = left.getHeight() / 2;
    auto r1 = left.removeFromTop(rowH);
    auto r2 = left;
    const int cw = r1.getWidth() / 3;
    layoutKnob(decayKnob,    r1.removeFromLeft(cw));
    layoutKnob(predelayKnob, r1.removeFromLeft(cw));
    layoutKnob(sizeKnob,     r1);
    layoutKnob(dampKnob,     r2.removeFromLeft(cw));
    layoutKnob(mixKnob,      r2.removeFromLeft(cw));
    layoutKnob(toneKnob,     r2);
}

// ============================================================================
// 8. OutPanel (Stereo meters + Zero-Lookahead Limiter)
// ============================================================================
OutPanel::OutPanel(GodEyeAudioProcessor& procRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(procRef.getAPVTS(), lnfRef,
                      "OUT · MASTER & LIMITER", "Output Stage & Soft Limiter",
                      "Linked to Footer Master · Zero-Lookahead -0.5 dBFS Ceiling", nullptr),
      processor(procRef)
{
    initHSlider(masterSlider, ParamIDs::outMasterDb, "MASTER OUTPUT LEVEL", " dB");
    initPillToggle(limiterBtn, ParamIDs::outLimiter, "Soft Limiter (-0.5 dBFS)");
}

void OutPanel::refresh()
{
    isBypassed = apvts.getRawParameterValue(ParamIDs::outLimiter)->load(std::memory_order_relaxed) < 0.5f;
    repaint();
}

void OutPanel::paint(juce::Graphics& g)
{
    ModulePanelBase::paint(g);
    const auto& pal = lnf.getPalette();
    drawVisualBox(g, visualBounds, pal);

    auto inner   = visualBounds.toFloat().reduced(20.0f);
    const auto m = processor.getOutputMeters();
    drawStereoMetersBox(g, inner.removeFromTop(88.0f), m, pal, "OUTPUT STEREO METERS");

    inner.removeFromTop(16.0f);
    g.setColour(pal.textSecondary);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText("LIMITER GAIN REDUCTION: " + juce::String(m.extraDb, 1) + " dB",
               inner.removeFromTop(24.0f), juce::Justification::centredLeft);
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText("Total Reported Plugin Latency: " + juce::String(processor.getTotalLatencySamples()) + " samples",
               inner.removeFromTop(24.0f), juce::Justification::centredLeft);
}

void OutPanel::resized()
{
    auto b = getLocalBounds().reduced(22, 16);
    b.removeFromTop(78);
    auto left = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    visualBounds = b;

    layoutHSlider(masterSlider, left.removeFromTop(42));
    left.removeFromTop(18);
    limiterBtn.setBounds(left.removeFromTop(38).removeFromLeft(210));
}

} // namespace godeye::ui
