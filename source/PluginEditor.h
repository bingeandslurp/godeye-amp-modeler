#pragma once

#include "PluginProcessor.h"
#include "ui/FooterBar.h"
#include "ui/GodEyeLookAndFeel.h"
#include "ui/PresetBrowserOverlay.h"
#include "ui/SettingsPopover.h"
#include "ui/SignalChainBar.h"
#include "ui/TopBarComponent.h"
#include "ui/TunerOverlay.h"
#include "ui/panels/AmpPanel.h"
#include "ui/panels/CabPanel.h"
#include "ui/panels/EffectPanels.h"
#include "ui/panels/EqPanel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace godeye
{

class GodEyeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit GodEyeAudioProcessorEditor(GodEyeAudioProcessor& processor);
    ~GodEyeAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void showModule(ui::ChainModuleId id);
    void openPresetMenu();
    void chooseCaptureFile();
    void chooseIrFile();
    void savePresetDialog();
    void exportBundleDialog();
    void importBundleDialog();

    GodEyeAudioProcessor& processorRef;

    ui::GodEyeLookAndFeel lookAndFeel;
    ui::TopBarComponent   topBar { lookAndFeel };
    ui::SignalChainBar    chainBar;
    ui::FooterBar         footerBar;

    ui::InPanel     inPanel;
    ui::WahPanel    wahPanel;
    ui::CompPanel   compPanel;
    ui::DrivePanel  drivePanel;
    ui::AmpPanel    ampPanel;
    ui::EqPanel     eqPanel;
    ui::CabPanel    cabPanel;
    ui::ChorusPanel chorusPanel;
    ui::DelayPanel  delayPanel;
    ui::ReverbPanel reverbPanel;
    ui::OutPanel    outPanel;

    ui::TunerOverlay         tunerOverlay;
    ui::SettingsPopover      settingsPopover;
    ui::PresetBrowserOverlay presetBrowser;

    std::unique_ptr<juce::FileChooser> activeFileChooser;
    bool standaloneMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GodEyeAudioProcessorEditor)
};

} // namespace godeye
