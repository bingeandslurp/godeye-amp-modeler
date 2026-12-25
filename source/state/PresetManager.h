#pragma once

#include "state/AssetStorage.h"

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include <vector>

namespace godeye
{

class AmpBlock;
class CabBlock;
class AssetLoaderThread;

struct SceneSnapshot
{
    juce::String name;
    std::map<juce::String, float> values; // parameterId -> plain value (excludes in_channel, tempo_bpm, tuner_*)
};

struct PresetState
{
    int          stateVersion = 1;
    juce::String name         = "Cathedral Lead";
    juce::String bank         = "Bank 02 - Modern & Lead";
    int          slot         = 4;
    AssetRef     captureRef;
    AssetRef     irRef;
    std::array<SceneSnapshot, 4> scenes;
    int          activeScene  = 2; // C
};

struct PresetEntry
{
    juce::File   file;
    juce::String bank;
    juce::String name;
    int          slot = 1;
};

struct AssetWarningState
{
    bool         missingCapture = false;
    bool         missingIr      = false;
    juce::String message;
};

/**
 * Manages .godeye JSON patches organized into Banks & Slots, factory bank seeding,
 * Scenes A-D, in-memory A/B compare, DAW state serialization (stateVersion=1),
 * and portable .godeyepack ZIP export/import.
 */
class PresetManager
{
public:
    PresetManager(juce::AudioProcessorValueTreeState& apvts,
                  AssetStorage& storage,
                  AssetLoaderThread& loader,
                  AmpBlock& amp,
                  CabBlock& cab);

    static bool isExcludedFromScene(const juce::String& paramId) noexcept;

    void captureCurrentIntoScene(int sceneIndex);
    void selectScene(int sceneIndex);
    int  getActiveScene() const noexcept { return currentPreset.activeScene; }

    void toggleAB();
    bool isSlotBActive() const noexcept { return abSlotBActive; }

    void applyAssetRefs(const AssetRef& capture, const AssetRef& ir, float interfaceFullScaleDbu = 12.0f);
    void applyCaptureRefOnly(const AssetRef& capture, float interfaceFullScaleDbu = 12.0f);
    void applyIrRefOnly(const AssetRef& ir);

    bool savePresetToFile(const juce::File& file, const juce::String& presetName, const juce::String& bankName, int slot = 1);
    bool savePatchToBank(const juce::String& bankName, int slotNumber, const juce::String& patchName);
    bool loadPresetFromFile(const juce::File& file, float interfaceFullScaleDbu = 12.0f);
    bool deletePresetFile(const juce::File& file);

    bool exportPresetBundle(const juce::File& packFile);
    bool importPresetBundle(const juce::File& packFile, float interfaceFullScaleDbu = 12.0f);

    std::unique_ptr<juce::XmlElement> createStateXml() const;
    bool restoreFromStateXml(const juce::XmlElement& root, float interfaceFullScaleDbu = 12.0f);

    void loadFactoryDefaults();
    void seedFactoryBanksIfEmpty();
    void refreshPresetList();

    std::vector<juce::String> getBankNames() const;
    std::vector<PresetEntry>  getPresetsInBank(const juce::String& bankName) const;
    int                       getNumPresets() const noexcept { return static_cast<int>(presetEntries.size()); }

    void stepPreset(int delta, float interfaceFullScaleDbu = 12.0f);
    void stepBank(int delta, float interfaceFullScaleDbu = 12.0f);
    void selectBank(const juce::String& bankName, float interfaceFullScaleDbu = 12.0f);

    juce::String getCurrentPresetName() const { return currentPreset.name; }
    juce::String getCurrentBankName() const { return currentPreset.bank; }
    int          getCurrentSlotNumber() const noexcept { return currentPreset.slot; }
    juce::String getCurrentBankSlotSubLabel() const;

    const PresetState& getCurrentPreset() const noexcept { return currentPreset; }
    void setCaptureRef(const AssetRef& ref) { currentPreset.captureRef = ref; }
    void setIrRef(const AssetRef& ref) { currentPreset.irRef = ref; }

    AssetWarningState getWarnings() const noexcept { return warnings; }
    void clearWarnings() noexcept { warnings = {}; }

private:
    struct AbWorkingSlot
    {
        bool initialized = false;
        juce::ValueTree apvtsState;
        PresetState     presetMeta;
    };

    void captureParamsIntoMap(std::map<juce::String, float>& outMap) const;
    void applyMapToApvts(const std::map<juce::String, float>& values, bool excludeSceneGlobals);
    juce::var presetToJsonVar(const PresetState& state, const std::map<juce::String, float>& baseParams) const;
    bool      jsonVarToPreset(const juce::var& v, PresetState& outState) const;
    void      writeFactoryPatch(const juce::String& bank,
                                int slot,
                                const juce::String& name,
                                const std::map<juce::String, float>& overrides,
                                const AssetRef& cap,
                                const AssetRef& ir);

    juce::AudioProcessorValueTreeState& apvts;
    AssetStorage&                       storage;
    AssetLoaderThread&                  assetLoader;
    AmpBlock&                           ampBlock;
    CabBlock&                           cabBlock;

    PresetState                  currentPreset {};
    std::array<AbWorkingSlot, 2> abSlots {};
    bool                         abSlotBActive = false;
    AssetWarningState            warnings {};
    std::vector<PresetEntry>     presetEntries;
};

} // namespace godeye
