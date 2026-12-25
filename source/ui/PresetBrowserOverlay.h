#pragma once

#include "state/PresetManager.h"
#include "ui/GodEyeLookAndFeel.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace godeye::ui
{

/**
 * Hardware-style Bank & Patch Browser + Save-to-Bank overlay.
 * Lets users browse Banks, move/load patches, save settings + Scenes A-D into any Bank/Slot,
 * and export/import portable .godeyepack bundles.
 */
class PresetBrowserOverlay final : public juce::Component
{
public:
    PresetBrowserOverlay(PresetManager& pmRef, const GodEyeLookAndFeel& lnfRef);

    void refreshList();
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const juce::File&)> onLoadPatch;
    std::function<void()>                  onExportBundle;
    std::function<void()>                  onImportBundle;
    std::function<void()>                  onClose;

private:
    void rebuildBankButtons();
    void rebuildPatchButtons();

    PresetManager&           presetManager;
    const GodEyeLookAndFeel& lnf;

    juce::String selectedBank;
    std::vector<juce::String> bankNames;
    std::vector<PresetEntry>  bankPatches;

    std::vector<std::unique_ptr<juce::TextButton>> bankButtons;
    std::vector<std::unique_ptr<juce::TextButton>> patchButtons;

    juce::TextEditor patchNameEdit;
    juce::ComboBox   saveBankBox;
    juce::ComboBox   saveSlotBox;
    juce::TextButton saveToBankBtn { "Save Patch (All 4 Scenes)" };
    juce::TextButton exportPackBtn { "Export .godeyepack" };
    juce::TextButton importPackBtn { "Import .godeyepack" };
    juce::TextButton closeBtn      { "Close" };
};

} // namespace godeye::ui
