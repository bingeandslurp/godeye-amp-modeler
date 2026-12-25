#include "ui/FooterBar.h"
#include "state/Parameters.h"

#include <cmath>

namespace godeye::ui
{

FooterBar::FooterBar(juce::AudioProcessorValueTreeState& apvtsRef, const GodEyeLookAndFeel& lnfRef)
    : lnf(lnfRef)
{
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = sceneButtons[static_cast<size_t>(i)];
        btn.setClickingTogglesState(false);
        btn.onClick = [this, i] { if (onSelectScene) onSelectScene(i); };
        addAndMakeVisible(btn);
    }

    abButton.onClick        = [this] { if (onToggleAB) onToggleAB(); };
    tunerButton.onClick     = [this] { if (onToggleTuner) onToggleTuner(); };
    midiLearnButton.onClick = [this] { if (onToggleMidiLearn) onToggleMidiLearn(); };
    bpmButton.onClick       = [this] { if (onTapTempo) onTapTempo(); };
    saveButton.onClick      = [this] { if (onSavePreset) onSavePreset(); };

    saveButton.getProperties().set("primary", true);

    masterSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    masterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvtsRef, ParamIDs::outMasterDb, masterSlider);

    addAndMakeVisible(abButton);
    addAndMakeVisible(tunerButton);
    addAndMakeVisible(midiLearnButton);
    addAndMakeVisible(bpmButton);
    addAndMakeVisible(masterSlider);
    addAndMakeVisible(saveButton);
}

void FooterBar::updateState(int activeSceneIndex,
                            bool slotBActive,
                            bool tunerOpen,
                            bool midiLearnArmed,
                            double bpm)
{
    for (int i = 0; i < 4; ++i)
        sceneButtons[static_cast<size_t>(i)].setToggleState(i == activeSceneIndex, juce::dontSendNotification);

    abButton.setToggleState(slotBActive, juce::dontSendNotification);
    abButton.setButtonText(slotBActive ? "A / [B]" : "[A] / B");
    tunerButton.setToggleState(tunerOpen, juce::dontSendNotification);
    midiLearnButton.setToggleState(midiLearnArmed, juce::dontSendNotification);
    bpmButton.setButtonText(juce::String(static_cast<int>(std::round(bpm))) + " BPM");
}

void FooterBar::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    g.setColour(pal.bgHeader);
    g.fillRect(getLocalBounds());

    g.setColour(pal.borderSubtle);
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));

    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("SCENE", sceneLabelBounds, juce::Justification::centredLeft);
    g.drawText("MASTER", masterLabelBounds, juce::Justification::centredRight);
}

void FooterBar::resized()
{
    auto b = getLocalBounds().reduced(18, 10);

    sceneLabelBounds = b.removeFromLeft(50);
    for (int i = 0; i < 4; ++i)
    {
        sceneButtons[static_cast<size_t>(i)].setBounds(b.removeFromLeft(36));
        b.removeFromLeft(6);
    }

    b.removeFromLeft(14);
    abButton.setBounds(b.removeFromLeft(66));
    b.removeFromLeft(8);
    tunerButton.setBounds(b.removeFromLeft(74));
    b.removeFromLeft(8);
    midiLearnButton.setBounds(b.removeFromLeft(96));

    saveButton.setBounds(b.removeFromRight(116));
    b.removeFromRight(14);
    masterSlider.setBounds(b.removeFromRight(150));
    b.removeFromRight(8);
    masterLabelBounds = b.removeFromRight(58);
    b.removeFromRight(14);
    bpmButton.setBounds(b.removeFromRight(82));
}

} // namespace godeye::ui
