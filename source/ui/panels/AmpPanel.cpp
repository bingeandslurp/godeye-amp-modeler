#include "ui/panels/AmpPanel.h"
#include "PluginProcessor.h"
#include "state/Parameters.h"

#include <cmath>

namespace godeye::ui
{

AmpHeadCabGraphic::AmpHeadCabGraphic(const GodEyeLookAndFeel& lnfRef)
    : lnf(lnfRef)
{
}

void AmpHeadCabGraphic::setValues(const std::array<float, 8>& normValues, bool ampBypassed, bool gateBypassed)
{
    if (knobNorms != normValues || bypassed != ampBypassed || gateOff != gateBypassed)
    {
        knobNorms = normValues;
        bypassed  = ampBypassed;
        gateOff   = gateBypassed;
        repaint();
    }
}

void AmpHeadCabGraphic::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    auto area       = getLocalBounds().toFloat().reduced(8.0f);

    g.setColour(juce::Colour(0xFF0A0E14));
    g.fillRoundedRectangle(area, 10.0f);
    g.setColour(pal.borderSubtle);
    g.drawRoundedRectangle(area, 10.0f, 1.0f);

    auto inner = area.reduced(22.0f, 18.0f);
    auto head  = inner.removeFromTop(inner.getHeight() * 0.44f);
    inner.removeFromTop(10.0f);
    auto cab   = inner;

    // Top handle
    auto handle = juce::Rectangle<float>(head.getCentreX() - 48.0f, head.getY() - 5.0f, 96.0f, 7.0f);
    g.setColour(juce::Colour(0xFF1F2735));
    g.fillRoundedRectangle(handle, 3.0f);

    // Amp head chassis
    g.setColour(juce::Colour(0xFF151B26));
    g.fillRoundedRectangle(head, 8.0f);
    g.setColour(juce::Colour(0xFF283244));
    g.drawRoundedRectangle(head, 8.0f, 1.5f);

    auto faceplate = head.reduced(12.0f, 10.0f);
    g.setColour(juce::Colour(0xFF0C1018));
    g.fillRoundedRectangle(faceplate, 5.0f);

    // Power LED & Stand-by ring
    g.setColour(juce::Colour(0xFF64748B));
    g.drawEllipse(faceplate.getX() + 10.0f, faceplate.getY() + 10.0f, 10.0f, 10.0f, 1.5f);
    g.setColour(bypassed ? pal.textMuted.withAlpha(0.3f) : pal.accent);
    g.fillEllipse(faceplate.getRight() - 20.0f, faceplate.getY() + 10.0f, 10.0f, 10.0f);

    // Brand text
    g.setColour(pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
    g.drawText("G O D E Y E", faceplate.withHeight(30.0f), juce::Justification::centred);

    // Accent stripe across faceplate
    const float stripeY = faceplate.getY() + 34.0f;
    g.setColour(bypassed ? pal.textMuted : pal.accent);
    g.fillRoundedRectangle(faceplate.getX() + 10.0f, stripeY, faceplate.getWidth() - 20.0f, 2.5f, 1.2f);

    // 8 chrome knobs synchronized with left Amp knobs
    const char* labels[8] = { "GAIN", "BASS", "MID", "TREBLE", "PRES", "DEPTH", "GATE", "MASTER" };
    auto knobRow          = faceplate.withTop(stripeY + 10.0f).reduced(10.0f, 2.0f);
    const float colW      = knobRow.getWidth() / 8.0f;

    constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
    constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;

    for (int i = 0; i < 8; ++i)
    {
        auto cell = juce::Rectangle<float>(knobRow.getX() + static_cast<float>(i) * colW,
                                         knobRow.getY(),
                                         colW,
                                         knobRow.getHeight());
        auto lblArea = cell.removeFromBottom(16.0f);
        const float r  = std::min(cell.getWidth(), cell.getHeight()) * 0.34f;
        const float cx = cell.getCentreX();
        const float cy = cell.getCentreY();
        const bool dim = (i == 6 && gateOff);

        juce::ColourGradient chrome(juce::Colour(dim ? 0xFF64748B : 0xFFE2E8F0), cx - r * 0.5f, cy - r * 0.5f,
                                    juce::Colour(dim ? 0xFF334155 : 0xFF94A3B8), cx + r, cy + r, false);
        g.setGradientFill(chrome);
        g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour(juce::Colour(0xFF0F172A));
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.2f);

        const float ang = startAng + std::clamp(knobNorms[static_cast<size_t>(i)], 0.0f, 1.0f) * (endAng - startAng);
        g.setColour(juce::Colour(0xFF0F172A));
        g.drawLine(cx, cy, cx + std::sin(ang) * r * 0.85f, cy - std::cos(ang) * r * 0.85f, 2.0f);

        g.setColour(dim ? pal.textMuted.withAlpha(0.5f) : pal.textSecondary);
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.drawText(labels[i], lblArea, juce::Justification::centred);
    }

    // 4x12 Cabinet with diagonal woven grille cloth
    g.setColour(juce::Colour(0xFF151B26));
    g.fillRoundedRectangle(cab, 8.0f);
    g.setColour(juce::Colour(0xFF283244));
    g.drawRoundedRectangle(cab, 8.0f, 1.5f);

    auto grille = cab.reduced(14.0f);
    g.setColour(juce::Colour(0xFF231F1B));
    g.fillRoundedRectangle(grille, 4.0f);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grille.toNearestInt());
        g.setColour(juce::Colour(0x28A1886B));
        for (float d = -grille.getHeight(); d < grille.getWidth() + grille.getHeight(); d += 5.0f)
            g.drawLine(grille.getX() + d, grille.getY(), grille.getX() + d - grille.getHeight(), grille.getBottom(), 1.0f);
    }

    g.setColour(juce::Colour(0xFF64748B));
    g.drawRoundedRectangle(grille, 4.0f, 1.2f);

    auto cabBadge = juce::Rectangle<float>(grille.getCentreX() - 40.0f, grille.getBottom() - 26.0f, 80.0f, 18.0f);
    g.setColour(juce::Colour(0xFFE2E8F0));
    g.fillRoundedRectangle(cabBadge, 3.0f);
    g.setColour(juce::Colour(0xFF0F172A));
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.drawText("G O D E Y E", cabBadge, juce::Justification::centred);
}

AmpPanel::AmpPanel(GodEyeAudioProcessor& processorRef, const GodEyeLookAndFeel& lnfRef)
    : ModulePanelBase(processorRef.getAPVTS(),
                      lnfRef,
                      "AMP · NEURAL CAPTURE",
                      "GodEye Tube DSP (Fallback)",
                      "Ready · built-in cascaded triode",
                      ParamIDs::ampBypass),
      processor(processorRef),
      ampGraphic(lnfRef)
{
    ampSelector.addItem("Clean Studio (MIT)", 1);
    ampSelector.addItem("Crunch Plexi (MIT)", 2);
    ampSelector.addItem("Tight Rhythm (MIT)", 3);
    ampSelector.addItem("Cathedral Lead (MIT)", 4);
    ampSelector.addItem("Custom .nam from Disk...", 5);
    ampSelector.onChange = [this]
    {
        const int id = ampSelector.getSelectedId();
        if (id >= 1 && id <= 4)
            processor.selectBuiltInAmpModel(id - 1);
        else if (id == 5 && onLoadNamClicked)
            onLoadNamClicked();
    };
    addAndMakeVisible(ampSelector);

    modeNamButton.onClick = [this]
    {
        if (auto* p = apvts.getParameter(ParamIDs::ampMode))
            p->setValueNotifyingHost(0.0f);
    };
    modeTubeButton.onClick = [this]
    {
        if (auto* p = apvts.getParameter(ParamIDs::ampMode))
            p->setValueNotifyingHost(1.0f);
    };
    addAndMakeVisible(modeNamButton);
    addAndMakeVisible(modeTubeButton);

    loadNamButton.onClick = [this] { if (onLoadNamClicked) onLoadNamClicked(); };
    addAndMakeVisible(loadNamButton);

    initKnob(gainKnob,     ParamIDs::ampGain,     "GAIN");
    initKnob(bassKnob,     ParamIDs::ampBass,     "BASS");
    initKnob(midKnob,      ParamIDs::ampMid,      "MID");
    initKnob(trebleKnob,   ParamIDs::ampTreble,   "TREBLE");
    initKnob(presenceKnob, ParamIDs::ampPresence, "PRESENCE");
    initKnob(depthKnob,    ParamIDs::ampDepth,    "DEPTH");
    initKnob(gateKnob,     ParamIDs::gateThreshDb,"GATE",
             [](double v) { return juce::String(static_cast<int>(std::round(v))) + " dB"; });
    initKnob(masterKnob,   ParamIDs::ampMaster,   "MASTER");

    initHSlider(trimSlider,   ParamIDs::ampTrimDb,   "AMP INPUT TRIM",   " dB");
    initHSlider(outputSlider, ParamIDs::ampOutputDb, "AMP OUTPUT LEVEL", " dB");

    initPillToggle(bypassBtn, ParamIDs::ampBypass, "Bypass");
    initPillToggle(brightBtn, ParamIDs::ampBright, "Bright");
    initPillToggle(tightBtn,  ParamIDs::ampTight,  "Tight");
    initPillToggle(sagBtn,    ParamIDs::ampSag,    "Sag");
    initPillToggle(deepBtn,   ParamIDs::ampDeep,   "Deep");

    addAndMakeVisible(ampGraphic);
}

void AmpPanel::refresh()
{
    ModulePanelBase::refresh();

    const int mode = static_cast<int>(apvts.getRawParameterValue(ParamIDs::ampMode)->load(std::memory_order_relaxed));
    modeNamButton.setToggleState(mode == 0, juce::dontSendNotification);
    modeTubeButton.setToggleState(mode == 1, juce::dontSendNotification);

    const bool gateBypassed = apvts.getRawParameterValue(ParamIDs::gateBypass)->load(std::memory_order_relaxed) > 0.5f;
    gateKnob.slider.setEnabled(! gateBypassed);
    gateKnob.titleLabel.setAlpha(gateBypassed ? 0.45f : 1.0f);
    gateKnob.valueLabel.setAlpha(gateBypassed ? 0.45f : 1.0f);

    const int voicing = static_cast<int>(apvts.getRawParameterValue(ParamIDs::ampVoicing)->load(std::memory_order_relaxed));
    const auto capRef = processor.getPresetManager().getCurrentPreset().captureRef;
    const bool isCustomDisk = ! capRef.isEmpty() && capRef.bundledId.isEmpty();
    ampSelector.setSelectedId(isCustomDisk ? 5 : std::clamp(voicing + 1, 1, 4), juce::dontSendNotification);

    const auto status = processor.getAssetLoader().getStatus();
    if (mode == 0 && processor.getAmpBlock().hasLoadedNamModel() && status.state == NamLoadStatus::State::Loaded)
    {
        eyebrow = "AMP · NEURAL CAPTURE";
        const double sizeKb = static_cast<double>(status.fileSizeBytes) / 1024.0;
        const juce::String sizeStr = sizeKb >= 1024.0
                                         ? juce::String(sizeKb / 1024.0, 1) + " MB"
                                         : juce::String(static_cast<int>(std::round(sizeKb))) + " KB";
        setMetadata(status.modelName,
                    status.architecture + " · " + juce::String(status.sampleRate / 1000.0, 0) + " kHz · " + sizeStr);
    }
    else
    {
        static const char* kTubeNames[4] = { "Clean Studio", "Crunch Plexi", "Tight Rhythm", "Cathedral Lead" };
        eyebrow = "AMP · GODEYE TUBE DSP";
        setMetadata(juce::String("GodEye ") + kTubeNames[std::clamp(voicing, 0, 3)],
                    "4x Oversampled Cascaded Triode · FMV Tone Stack");
    }

    auto norm = [](juce::Slider& s)
    {
        const double span = s.getMaximum() - s.getMinimum();
        return span > 0.0 ? static_cast<float>((s.getValue() - s.getMinimum()) / span) : 0.0f;
    };

    ampGraphic.setValues({
        norm(gainKnob.slider),
        norm(bassKnob.slider),
        norm(midKnob.slider),
        norm(trebleKnob.slider),
        norm(presenceKnob.slider),
        norm(depthKnob.slider),
        norm(gateKnob.slider),
        norm(masterKnob.slider)
    }, isBypassed, gateBypassed);
}

void AmpPanel::resized()
{
    auto b   = getLocalBounds().reduced(22, 16);
    auto hdr = b.removeFromTop(68);
    auto hdrRight = hdr.removeFromRight(460).reduced(0, 14);
    loadNamButton.setBounds(hdrRight.removeFromRight(96));
    hdrRight.removeFromRight(8);
    ampSelector.setBounds(hdrRight.removeFromRight(216));
    hdrRight.removeFromRight(10);
    modeTubeButton.setBounds(hdrRight.removeFromRight(58));
    hdrRight.removeFromRight(4);
    modeNamButton.setBounds(hdrRight.removeFromRight(58));

    b.removeFromTop(10);
    auto leftArea = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.44f));
    b.removeFromLeft(18);
    ampGraphic.setBounds(b);

    // Left bottom pills & sliders
    auto pillRow = leftArea.removeFromBottom(36);
    leftArea.removeFromBottom(12);
    auto sliderRow = leftArea.removeFromBottom(36);
    leftArea.removeFromBottom(12);

    const int pillW = (pillRow.getWidth() - 4 * 8) / 5;
    bypassBtn.setBounds(pillRow.removeFromLeft(pillW)); pillRow.removeFromLeft(8);
    brightBtn.setBounds(pillRow.removeFromLeft(pillW)); pillRow.removeFromLeft(8);
    tightBtn.setBounds(pillRow.removeFromLeft(pillW));  pillRow.removeFromLeft(8);
    sagBtn.setBounds(pillRow.removeFromLeft(pillW));    pillRow.removeFromLeft(8);
    deepBtn.setBounds(pillRow.removeFromLeft(pillW));

    const int sW = (sliderRow.getWidth() - 16) / 2;
    layoutHSlider(trimSlider, sliderRow.removeFromLeft(sW));
    sliderRow.removeFromLeft(16);
    layoutHSlider(outputSlider, sliderRow);

    // 2x4 Knob Grid
    const int rowH = leftArea.getHeight() / 2;
    auto row1      = leftArea.removeFromTop(rowH);
    auto row2      = leftArea;
    const int colW = row1.getWidth() / 4;

    layoutKnob(gainKnob,     row1.removeFromLeft(colW));
    layoutKnob(bassKnob,     row1.removeFromLeft(colW));
    layoutKnob(midKnob,      row1.removeFromLeft(colW));
    layoutKnob(trebleKnob,   row1);
    layoutKnob(presenceKnob, row2.removeFromLeft(colW));
    layoutKnob(depthKnob,    row2.removeFromLeft(colW));
    layoutKnob(gateKnob,     row2.removeFromLeft(colW));
    layoutKnob(masterKnob,   row2);
}

} // namespace godeye::ui
