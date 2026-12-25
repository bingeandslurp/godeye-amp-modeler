#include "PluginEditor.h"
#include "StandaloneSupport.h"
#include "state/Parameters.h"

namespace godeye
{

GodEyeAudioProcessorEditor::GodEyeAudioProcessorEditor(GodEyeAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processorRef(processor),
      chainBar(processor.getAPVTS(), lookAndFeel),
      footerBar(processor.getAPVTS(), lookAndFeel),
      inPanel(processor, lookAndFeel),
      wahPanel(processor, lookAndFeel),
      compPanel(processor, lookAndFeel),
      drivePanel(processor, lookAndFeel),
      ampPanel(processor, lookAndFeel),
      eqPanel(processor, lookAndFeel),
      cabPanel(processor, lookAndFeel),
      chorusPanel(processor, lookAndFeel),
      delayPanel(processor, lookAndFeel),
      reverbPanel(processor, lookAndFeel),
      outPanel(processor, lookAndFeel),
      tunerOverlay(processor.getAPVTS(), lookAndFeel),
      settingsPopover(lookAndFeel),
      presetBrowser(processor.getPresetManager(), lookAndFeel)
{
    setLookAndFeel(&lookAndFeel);

    const auto settings = processorRef.getUserSettings();
    lookAndFeel.setAccentTheme(static_cast<ui::AccentTheme>(settings.accentTheme));
    settingsPopover.setUserSettings(settings);

    standaloneMode = standalone::isAvailable();
    if (standaloneMode)
        standalone::ensureInputUnmutedIfExternalOutput();

    addAndMakeVisible(topBar);
    addAndMakeVisible(chainBar);
    addAndMakeVisible(footerBar);

    addChildComponent(inPanel);
    addChildComponent(wahPanel);
    addChildComponent(compPanel);
    addChildComponent(drivePanel);
    addChildComponent(ampPanel);
    addChildComponent(eqPanel);
    addChildComponent(cabPanel);
    addChildComponent(chorusPanel);
    addChildComponent(delayPanel);
    addChildComponent(reverbPanel);
    addChildComponent(outPanel);

    addChildComponent(tunerOverlay);
    addChildComponent(settingsPopover);
    addChildComponent(presetBrowser);

    // Top bar actions
    topBar.onPrevBank       = [this] { processorRef.getPresetManager().stepBank(-1, processorRef.getUserSettings().interfaceFullScaleDbu); };
    topBar.onNextBank       = [this] { processorRef.getPresetManager().stepBank(1, processorRef.getUserSettings().interfaceFullScaleDbu); };
    topBar.onPrevPreset     = [this] { processorRef.getPresetManager().stepPreset(-1, processorRef.getUserSettings().interfaceFullScaleDbu); };
    topBar.onNextPreset     = [this] { processorRef.getPresetManager().stepPreset(1, processorRef.getUserSettings().interfaceFullScaleDbu); };
    topBar.onOpenPresetMenu = [this] { presetBrowser.refreshList(); presetBrowser.setVisible(true); presetBrowser.toFront(true); };
    topBar.onOpenSettings   = [this] { settingsPopover.repaint(); settingsPopover.setVisible(true); settingsPopover.toFront(true); };
    topBar.onClearClip      = [this] { processorRef.clearClipFlags(); };

    // Chain selection
    chainBar.onModuleSelected = [this](ui::ChainModuleId id) { showModule(id); };

    // File loaders
    ampPanel.onLoadNamClicked = [this] { chooseCaptureFile(); };
    cabPanel.onLoadIrClicked  = [this] { chooseIrFile(); };

    // Footer actions
    footerBar.onSelectScene = [this](int idx) { processorRef.getPresetManager().selectScene(idx); };
    footerBar.onToggleAB    = [this] { processorRef.getPresetManager().toggleAB(); };
    footerBar.onToggleTuner = [this]
    {
        const bool next = ! processorRef.isTunerOpen();
        processorRef.setTunerOpen(next);
        tunerOverlay.setVisible(next);
        if (next)
            tunerOverlay.toFront(true);
    };
    footerBar.onToggleMidiLearn = [this]
    {
        auto& mapper = processorRef.getMidiMapper();
        const bool next = ! mapper.isLearnArmed();
        mapper.armLearn(next);
        if (next)
            processorRef.getMidiLearnManager().setPendingTarget(MidiActionType::SelectScene,
                                                                processorRef.getPresetManager().getActiveScene());
    };
    footerBar.onTapTempo   = [this] { processorRef.handleTapTempo(); };
    footerBar.onSavePreset = [this] { presetBrowser.refreshList(); presetBrowser.setVisible(true); presetBrowser.toFront(true); };

    presetBrowser.onLoadPatch = [this](const juce::File& f)
    {
        processorRef.getPresetManager().loadPresetFromFile(f, processorRef.getUserSettings().interfaceFullScaleDbu);
    };
    presetBrowser.onExportBundle = [this] { exportBundleDialog(); };
    presetBrowser.onImportBundle = [this] { importBundleDialog(); };
    presetBrowser.onClose        = [this] { presetBrowser.setVisible(false); };

    tunerOverlay.onClose = [this]
    {
        processorRef.setTunerOpen(false);
        tunerOverlay.setVisible(false);
    };

    settingsPopover.onSettingsChanged = [this](const UserSettings& s)
    {
        lookAndFeel.setAccentTheme(static_cast<ui::AccentTheme>(s.accentTheme));
        processorRef.setUserSettings(s);
        repaint();
    };
    settingsPopover.onOpenAudioDeviceDialog = [] { standalone::openAudioSettings(); };
    settingsPopover.onClose                 = [this] { settingsPopover.setVisible(false); };

    showModule(ui::ChainModuleId::Amp);

    setResizable(true, true);
    setResizeLimits(960, 600, 2560, 1600);
    setSize(1280, 800);

    startTimerHz(30);
}

GodEyeAudioProcessorEditor::~GodEyeAudioProcessorEditor()
{
    stopTimer();
    processorRef.setTunerOpen(false);
    setLookAndFeel(nullptr);
}

void GodEyeAudioProcessorEditor::showModule(ui::ChainModuleId id)
{
    chainBar.setSelectedModule(id);

    inPanel.setVisible(id == ui::ChainModuleId::In);
    wahPanel.setVisible(id == ui::ChainModuleId::Wah);
    compPanel.setVisible(id == ui::ChainModuleId::Comp);
    drivePanel.setVisible(id == ui::ChainModuleId::Drive);
    ampPanel.setVisible(id == ui::ChainModuleId::Amp);
    eqPanel.setVisible(id == ui::ChainModuleId::Eq);
    cabPanel.setVisible(id == ui::ChainModuleId::Cab);
    chorusPanel.setVisible(id == ui::ChainModuleId::Chorus);
    delayPanel.setVisible(id == ui::ChainModuleId::Delay);
    reverbPanel.setVisible(id == ui::ChainModuleId::Reverb);
    outPanel.setVisible(id == ui::ChainModuleId::Out);
}

void GodEyeAudioProcessorEditor::openPresetMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Load Built-in: Studio Clean (.nam)");
    menu.addItem(2, "Load Built-in: Crunch Lead (.nam)");
    menu.addSeparator();
    menu.addItem(3, "Load Capture from Disk (.nam)...");
    menu.addItem(4, "Load Cabinet IR from Disk (.wav)...");
    menu.addSeparator();
    menu.addItem(5, "Save Preset (.godeye)...");
    menu.addItem(6, "Export Portable Bundle (.godeyepack)...");
    menu.addItem(7, "Import Portable Bundle (.godeyepack)...");

    menu.showMenuAsync(juce::PopupMenu::Options(), [this](int result)
    {
        const float dbu = processorRef.getUserSettings().interfaceFullScaleDbu;
        if (result == 1)
            processorRef.getPresetManager().applyAssetRefs({ {}, {}, "bundled:godeye_clean_studio" }, {}, dbu);
        else if (result == 2)
            processorRef.getPresetManager().applyAssetRefs({ {}, {}, "bundled:godeye_crunch_lead" }, {}, dbu);
        else if (result == 3)
            chooseCaptureFile();
        else if (result == 4)
            chooseIrFile();
        else if (result == 5)
            savePresetDialog();
        else if (result == 6)
            exportBundleDialog();
        else if (result == 7)
            importBundleDialog();
    });
}

void GodEyeAudioProcessorEditor::chooseCaptureFile()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Select Neural Amp Modeler Capture (.nam)",
        processorRef.getAssetStorage().getCapturesDirectory(),
        "*.nam");

    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile())
                processorRef.importAndLoadCapture(file);
        });
}

void GodEyeAudioProcessorEditor::chooseIrFile()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Select Cabinet Impulse Response (.wav)",
        processorRef.getAssetStorage().getIrsDirectory(),
        "*.wav");

    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile())
                processorRef.importAndLoadIr(file);
        });
}

void GodEyeAudioProcessorEditor::savePresetDialog()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Save GodEye Preset (.godeye)",
        processorRef.getAssetStorage().getPresetsDirectory().getChildFile(
            processorRef.getPresetManager().getCurrentPresetName() + ".godeye"),
        "*.godeye");

    activeFileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file != juce::File())
            {
                if (! file.hasFileExtension("godeye"))
                    file = file.withFileExtension("godeye");
                processorRef.getPresetManager().savePresetToFile(file, file.getFileNameWithoutExtension(), "User");
            }
        });
}

void GodEyeAudioProcessorEditor::exportBundleDialog()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Export Portable Preset Bundle (.godeyepack)",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
            .getChildFile(processorRef.getPresetManager().getCurrentPresetName() + ".godeyepack"),
        "*.godeyepack");

    activeFileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file != juce::File())
            {
                if (! file.hasFileExtension("godeyepack"))
                    file = file.withFileExtension("godeyepack");
                processorRef.getPresetManager().exportPresetBundle(file);
            }
        });
}

void GodEyeAudioProcessorEditor::importBundleDialog()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Import Portable Preset Bundle (.godeyepack)",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
        "*.godeyepack");

    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile())
                processorRef.getPresetManager().importPresetBundle(
                    file, processorRef.getUserSettings().interfaceFullScaleDbu);
        });
}

void GodEyeAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();
    g.fillAll(pal.bgRoot);

    const auto warn = processorRef.getPresetManager().getWarnings();
    if (warn.missingCapture || warn.missingIr)
    {
        auto banner = getLocalBounds().removeFromBottom(82).removeFromTop(24).reduced(18, 2).toFloat();
        g.setColour(pal.warning.withAlpha(0.18f));
        g.fillRoundedRectangle(banner, 4.0f);
        g.setColour(pal.warning);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.drawText(warn.message, banner.toNearestInt().reduced(10, 0), juce::Justification::centredLeft);
    }
}

void GodEyeAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    topBar.setBounds(bounds.removeFromTop(60));
    footerBar.setBounds(bounds.removeFromBottom(56));
    chainBar.setBounds(bounds.removeFromTop(92));

    auto panelBounds = bounds.reduced(18, 6);
    inPanel.setBounds(panelBounds);
    wahPanel.setBounds(panelBounds);
    compPanel.setBounds(panelBounds);
    drivePanel.setBounds(panelBounds);
    ampPanel.setBounds(panelBounds);
    eqPanel.setBounds(panelBounds);
    cabPanel.setBounds(panelBounds);
    chorusPanel.setBounds(panelBounds);
    delayPanel.setBounds(panelBounds);
    reverbPanel.setBounds(panelBounds);
    outPanel.setBounds(panelBounds);

    tunerOverlay.setBounds(getLocalBounds());
    settingsPopover.setBounds(getLocalBounds());
    presetBrowser.setBounds(getLocalBounds());
}

void GodEyeAudioProcessorEditor::timerCallback()
{
    const auto& pm = processorRef.getPresetManager();
    const juce::String bankSub = pm.getCurrentBankSlotSubLabel();

    topBar.updateStatus(pm.getCurrentPresetName(),
                        bankSub,
                        processorRef.getInputMeters(),
                        processorRef.getOutputMeters(),
                        processorRef.getMidiMapper().getActivityCounter(),
                        processorRef.getBlockSizeSamples(),
                        processorRef.getSampleRateHz(),
                        processorRef.getCpuLoadPercent());

    const auto namStatus = processorRef.getAssetLoader().getStatus();
    if (processorRef.getAmpBlock().hasLoadedNamModel() && namStatus.modelName.isNotEmpty())
        chainBar.setAmpSubtitle(namStatus.modelName);
    else
        chainBar.setAmpSubtitle("Tube DSP");

    chainBar.setCabSubtitle(processorRef.getCabBlock().getCurrentIrName());

    static const char* kChorusSubs[3] = { "BBD", "Tri-Chorus", "Dimension" };
    static const char* kDelaySubs[4]  = { "Manual", "Digital", "Analog", "Ping-Pong" };
    static const char* kReverbSubs[4] = { "Plate", "Hall", "Room", "Cathedral" };
    const int chIdx = std::clamp(static_cast<int>(processorRef.getAPVTS().getRawParameterValue(ParamIDs::chorusType)->load(std::memory_order_relaxed)), 0, 2);
    const int dlIdx = std::clamp(static_cast<int>(processorRef.getAPVTS().getRawParameterValue(ParamIDs::delayType)->load(std::memory_order_relaxed)), 0, 3);
    const int rvIdx = std::clamp(static_cast<int>(processorRef.getAPVTS().getRawParameterValue(ParamIDs::reverbType)->load(std::memory_order_relaxed)), 0, 3);
    chainBar.setEffectSubtitles(kChorusSubs[chIdx], kDelaySubs[dlIdx], kReverbSubs[rvIdx]);
    chainBar.repaint();

    footerBar.updateState(pm.getActiveScene(),
                          pm.isSlotBActive(),
                          processorRef.isTunerOpen(),
                          processorRef.getMidiMapper().isLearnArmed(),
                          processorRef.getEffectiveBpm());

    if (tunerOverlay.isVisible())
        tunerOverlay.setReading(processorRef.getTunerReading());

    switch (chainBar.getSelectedModule())
    {
        case ui::ChainModuleId::In:     inPanel.refresh(); break;
        case ui::ChainModuleId::Wah:    wahPanel.refresh(); break;
        case ui::ChainModuleId::Comp:   compPanel.refresh(); break;
        case ui::ChainModuleId::Drive:  drivePanel.refresh(); break;
        case ui::ChainModuleId::Amp:    ampPanel.refresh(); break;
        case ui::ChainModuleId::Eq:     eqPanel.refresh(); break;
        case ui::ChainModuleId::Cab:    cabPanel.refresh(); break;
        case ui::ChainModuleId::Chorus: chorusPanel.refresh(); break;
        case ui::ChainModuleId::Delay:  delayPanel.refresh(); break;
        case ui::ChainModuleId::Reverb: reverbPanel.refresh(); break;
        case ui::ChainModuleId::Out:    outPanel.refresh(); break;
    }
}

} // namespace godeye
