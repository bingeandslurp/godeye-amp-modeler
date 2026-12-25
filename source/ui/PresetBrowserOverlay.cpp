#include "ui/PresetBrowserOverlay.h"

namespace godeye::ui
{

PresetBrowserOverlay::PresetBrowserOverlay(PresetManager& pmRef, const GodEyeLookAndFeel& lnfRef)
    : presetManager(pmRef),
      lnf(lnfRef)
{
    patchNameEdit.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF0C1119));
    patchNameEdit.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xFF232E3F));
    patchNameEdit.setColour(juce::TextEditor::textColourId, juce::Colour(0xFFF1F5F9));
    addAndMakeVisible(patchNameEdit);

    saveBankBox.setEditableText(true);
    addAndMakeVisible(saveBankBox);

    for (int s = 1; s <= 16; ++s)
        saveSlotBox.addItem("Patch " + juce::String(s < 10 ? "0" : "") + juce::String(s), s);
    saveSlotBox.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(saveSlotBox);

    saveToBankBtn.getProperties().set("primary", true);
    saveToBankBtn.onClick = [this]
    {
        const juce::String targetBank = saveBankBox.getText().trim().isNotEmpty()
                                            ? saveBankBox.getText().trim()
                                            : "Bank 03 - User";
        const juce::String targetName = patchNameEdit.getText().trim().isNotEmpty()
                                            ? patchNameEdit.getText().trim()
                                            : "Custom Patch";
        const int targetSlot          = std::max(1, saveSlotBox.getSelectedId());
        if (presetManager.savePatchToBank(targetBank, targetSlot, targetName))
        {
            selectedBank = targetBank;
            refreshList();
        }
    };
    addAndMakeVisible(saveToBankBtn);

    exportPackBtn.onClick = [this] { if (onExportBundle) onExportBundle(); };
    importPackBtn.onClick = [this] { if (onImportBundle) onImportBundle(); };
    closeBtn.onClick      = [this] { if (onClose) onClose(); };

    addAndMakeVisible(exportPackBtn);
    addAndMakeVisible(importPackBtn);
    addAndMakeVisible(closeBtn);
}

void PresetBrowserOverlay::refreshList()
{
    presetManager.refreshPresetList();
    bankNames = presetManager.getBankNames();

    if (selectedBank.isEmpty() || std::find(bankNames.begin(), bankNames.end(), selectedBank) == bankNames.end())
        selectedBank = presetManager.getCurrentBankName();
    if (selectedBank.isEmpty() && ! bankNames.empty())
        selectedBank = bankNames.front();

    patchNameEdit.setText(presetManager.getCurrentPresetName(), juce::dontSendNotification);

    saveBankBox.clear(juce::dontSendNotification);
    int idx = 1;
    int selectedBankId = 1;
    for (const auto& b : bankNames)
    {
        saveBankBox.addItem(b, idx);
        if (b == selectedBank)
            selectedBankId = idx;
        ++idx;
    }
    if (std::find(bankNames.begin(), bankNames.end(), "Bank 03 - User") == bankNames.end())
        saveBankBox.addItem("Bank 03 - User", idx);

    saveBankBox.setSelectedId(selectedBankId, juce::dontSendNotification);
    saveSlotBox.setSelectedId(std::clamp(presetManager.getCurrentSlotNumber(), 1, 16), juce::dontSendNotification);

    rebuildBankButtons();
    rebuildPatchButtons();
    resized();
    repaint();
}

void PresetBrowserOverlay::rebuildBankButtons()
{
    bankButtons.clear();
    for (const auto& bank : bankNames)
    {
        auto btn = std::make_unique<juce::TextButton>(bank);
        btn->setToggleState(bank == selectedBank, juce::dontSendNotification);
        btn->onClick = [this, bank]
        {
            selectedBank = bank;
            rebuildBankButtons();
            rebuildPatchButtons();
            resized();
        };
        addAndMakeVisible(*btn);
        bankButtons.push_back(std::move(btn));
    }
}

void PresetBrowserOverlay::rebuildPatchButtons()
{
    patchButtons.clear();
    bankPatches = presetManager.getPresetsInBank(selectedBank);

    const auto curName = presetManager.getCurrentPresetName();
    const auto curBank = presetManager.getCurrentBankName();

    for (const auto& entry : bankPatches)
    {
        const juce::String slotStr = (entry.slot < 10 ? "0" : "") + juce::String(entry.slot);
        auto btn = std::make_unique<juce::TextButton>(slotStr + "  ·  " + entry.name);
        btn->setToggleState(entry.bank == curBank && entry.name == curName, juce::dontSendNotification);
        const auto file = entry.file;
        btn->onClick = [this, file]
        {
            if (onLoadPatch)
                onLoadPatch(file);
            refreshList();
        };
        addAndMakeVisible(*btn);
        patchButtons.push_back(std::move(btn));
    }
}

void PresetBrowserOverlay::paint(juce::Graphics& g)
{
    const auto& pal = lnf.getPalette();
    g.fillAll(juce::Colour(0xD806090F));

    auto card = getLocalBounds().withSizeKeepingCentre(820, 540).toFloat();
    g.setColour(pal.bgPanel);
    g.fillRoundedRectangle(card, 14.0f);
    g.setColour(pal.accent);
    g.drawRoundedRectangle(card, 14.0f, 1.4f);

    auto inner = card.toNearestInt().reduced(24);
    g.setColour(pal.textPrimary);
    g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
    g.drawText("Banks & Patches (with Scenes A-D)", inner.removeFromTop(30), juce::Justification::centredLeft);

    inner.removeFromTop(10);
    auto headers = inner.removeFromTop(20);
    g.setColour(pal.textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("BANKS", headers.removeFromLeft(250), juce::Justification::centredLeft);
    headers.removeFromLeft(16);
    g.drawText("PATCHES IN BANK (CLICK TO LOAD)", headers, juce::Justification::centredLeft);

    auto saveHeader = card.toNearestInt().reduced(24).removeFromBottom(86).removeFromTop(18);
    g.drawText("SAVE CURRENT TONE & SCENES A-D TO BANK / SLOT", saveHeader, juce::Justification::centredLeft);
}

void PresetBrowserOverlay::resized()
{
    auto card = getLocalBounds().withSizeKeepingCentre(820, 540).reduced(24);
    auto top  = card.removeFromTop(32);
    closeBtn.setBounds(top.removeFromRight(76));
    top.removeFromRight(8);
    importPackBtn.setBounds(top.removeFromRight(140));
    top.removeFromRight(8);
    exportPackBtn.setBounds(top.removeFromRight(140));

    auto saveArea = card.removeFromBottom(66);
    saveArea.removeFromTop(8);
    auto saveRow1 = saveArea.removeFromTop(30);
    patchNameEdit.setBounds(saveRow1.removeFromLeft(240));
    saveRow1.removeFromLeft(8);
    saveBankBox.setBounds(saveRow1.removeFromLeft(210));
    saveRow1.removeFromLeft(8);
    saveSlotBox.setBounds(saveRow1.removeFromLeft(110));
    saveRow1.removeFromLeft(8);
    saveToBankBtn.setBounds(saveRow1);

    card.removeFromTop(34);
    card.removeFromBottom(24);

    auto leftCol = card.removeFromLeft(250);
    card.removeFromLeft(16);
    auto rightCol = card;

    for (auto& b : bankButtons)
    {
        if (leftCol.getHeight() < 34) break;
        b->setBounds(leftCol.removeFromTop(32));
        leftCol.removeFromTop(6);
    }

    for (auto& p : patchButtons)
    {
        if (rightCol.getHeight() < 34) break;
        p->setBounds(rightCol.removeFromTop(32));
        rightCol.removeFromTop(6);
    }
}

} // namespace godeye::ui
