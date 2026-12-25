#include "state/PresetManager.h"
#include "dsp/AmpBlock.h"
#include "dsp/CabBlock.h"
#include "state/AssetLoader.h"
#include "state/Parameters.h"

#include <algorithm>
#include <set>

namespace godeye
{
namespace
{

juce::var assetRefToVar(const AssetRef& ref)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("relativePath", ref.relativePath);
    obj->setProperty("sha256", ref.sha256);
    obj->setProperty("bundledId", ref.bundledId);
    return juce::var(obj);
}

AssetRef varToAssetRef(const juce::var& v)
{
    AssetRef ref;
    if (auto* obj = v.getDynamicObject())
    {
        ref.relativePath = obj->getProperty("relativePath").toString();
        ref.sha256       = obj->getProperty("sha256").toString();
        ref.bundledId    = obj->getProperty("bundledId").toString();
    }
    return ref;
}

} // namespace

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& apvtsRef,
                             AssetStorage& storageRef,
                             AssetLoaderThread& loaderRef,
                             AmpBlock& ampRef,
                             CabBlock& cabRef)
    : apvts(apvtsRef),
      storage(storageRef),
      assetLoader(loaderRef),
      ampBlock(ampRef),
      cabBlock(cabRef)
{
    loadFactoryDefaults();
    seedFactoryBanksIfEmpty();
    refreshPresetList();
}

bool PresetManager::isExcludedFromScene(const juce::String& paramId) noexcept
{
    return paramId == ParamIDs::inChannel
        || paramId == ParamIDs::tempoBpm
        || paramId.startsWith("tuner_");
}

void PresetManager::captureParamsIntoMap(std::map<juce::String, float>& outMap) const
{
    outMap.clear();
    for (auto* param : apvts.processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
        {
            const auto id = ranged->paramID;
            if (! isExcludedFromScene(id))
                outMap[id] = ranged->convertFrom0to1(ranged->getValue());
        }
    }
}

void PresetManager::applyMapToApvts(const std::map<juce::String, float>& values, bool excludeSceneGlobals)
{
    for (const auto& [id, plainVal] : values)
    {
        if (excludeSceneGlobals && isExcludedFromScene(id))
            continue;

        if (auto* param = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(id)))
            param->setValueNotifyingHost(param->convertTo0to1(plainVal));
    }
}

void PresetManager::captureCurrentIntoScene(int sceneIndex)
{
    const int idx = std::clamp(sceneIndex, 0, 3);
    captureParamsIntoMap(currentPreset.scenes[static_cast<size_t>(idx)].values);
}

void PresetManager::selectScene(int sceneIndex)
{
    const int idx = std::clamp(sceneIndex, 0, 3);
    captureCurrentIntoScene(currentPreset.activeScene);
    currentPreset.activeScene = idx;

    const auto& targetValues = currentPreset.scenes[static_cast<size_t>(idx)].values;
    if (! targetValues.empty())
        applyMapToApvts(targetValues, true);
}

void PresetManager::toggleAB()
{
    const int currentSlot = abSlotBActive ? 1 : 0;
    const int nextSlot    = abSlotBActive ? 0 : 1;

    captureCurrentIntoScene(currentPreset.activeScene);
    abSlots[static_cast<size_t>(currentSlot)].initialized = true;
    abSlots[static_cast<size_t>(currentSlot)].apvtsState  = apvts.copyState();
    abSlots[static_cast<size_t>(currentSlot)].presetMeta  = currentPreset;

    abSlotBActive = ! abSlotBActive;

    if (abSlots[static_cast<size_t>(nextSlot)].initialized)
    {
        apvts.replaceState(abSlots[static_cast<size_t>(nextSlot)].apvtsState.createCopy());
        currentPreset = abSlots[static_cast<size_t>(nextSlot)].presetMeta;
    }
    else
    {
        abSlots[static_cast<size_t>(nextSlot)].initialized = true;
        abSlots[static_cast<size_t>(nextSlot)].apvtsState  = apvts.copyState();
        abSlots[static_cast<size_t>(nextSlot)].presetMeta  = currentPreset;
    }
}

void PresetManager::applyCaptureRefOnly(const AssetRef& capture, float interfaceFullScaleDbu)
{
    currentPreset.captureRef = capture;
    warnings.missingCapture  = false;

    if (! capture.isEmpty())
    {
        const auto resolved = storage.resolveAsset(capture, AssetKind::Capture);
        if (resolved.found)
        {
            currentPreset.captureRef = resolved.canonicalRef;
            if (resolved.isBundled)
            {
                assetLoader.loadNamMemoryNow(resolved.binaryData,
                                             resolved.binarySize,
                                             resolved.displayName,
                                             interfaceFullScaleDbu);
            }
            else
            {
                assetLoader.requestLoadNam(resolved.file, interfaceFullScaleDbu);
            }
        }
        else
        {
            warnings.missingCapture = true;
            warnings.message        = "Missing capture: "
                                    + (capture.relativePath.isNotEmpty() ? capture.relativePath : capture.sha256)
                                    + " (using built-in Tube DSP)";
            ampBlock.clearNamModel();
        }
    }
    else
    {
        ampBlock.clearNamModel();
    }
}

void PresetManager::applyIrRefOnly(const AssetRef& ir)
{
    currentPreset.irRef = ir;
    warnings.missingIr  = false;

    if (! ir.isEmpty())
    {
        const auto resolved = storage.resolveAsset(ir, AssetKind::ImpulseResponse);
        if (resolved.found)
        {
            currentPreset.irRef = resolved.canonicalRef;
            if (resolved.isBundled)
                cabBlock.loadImpulseResponseFromMemory(resolved.binaryData, resolved.binarySize, resolved.displayName);
            else
                cabBlock.loadImpulseResponseFile(resolved.file);
        }
        else
        {
            warnings.missingIr = true;
            warnings.message   = "Missing IR: "
                               + (ir.relativePath.isNotEmpty() ? ir.relativePath : ir.sha256)
                               + " (using synthetic 4x12 IR)";
            cabBlock.loadSynthetic4x12Ir();
        }
    }
    else
    {
        cabBlock.loadSynthetic4x12Ir();
    }
}

void PresetManager::applyAssetRefs(const AssetRef& capture, const AssetRef& ir, float interfaceFullScaleDbu)
{
    warnings = {};
    applyCaptureRefOnly(capture, interfaceFullScaleDbu);
    applyIrRefOnly(ir);
}

juce::var PresetManager::presetToJsonVar(const PresetState& state,
                                         const std::map<juce::String, float>& baseParams) const
{
    auto* root = new juce::DynamicObject();
    root->setProperty("stateVersion", kStateVersion);
    root->setProperty("name", state.name);
    root->setProperty("bank", state.bank);
    root->setProperty("slot", state.slot);
    root->setProperty("activeScene", state.activeScene);
    root->setProperty("captureRef", assetRefToVar(state.captureRef));
    root->setProperty("irRef", assetRefToVar(state.irRef));

    auto* paramsObj = new juce::DynamicObject();
    for (const auto& [k, v] : baseParams)
        paramsObj->setProperty(k, v);
    root->setProperty("parameters", juce::var(paramsObj));

    juce::Array<juce::var> scenesArr;
    for (size_t s = 0; s < 4; ++s)
    {
        auto* sObj = new juce::DynamicObject();
        sObj->setProperty("name", state.scenes[s].name);
        auto* svObj = new juce::DynamicObject();
        for (const auto& [k, val] : state.scenes[s].values)
            svObj->setProperty(k, val);
        sObj->setProperty("values", juce::var(svObj));
        scenesArr.add(juce::var(sObj));
    }
    root->setProperty("scenes", scenesArr);

    return juce::var(root);
}

bool PresetManager::jsonVarToPreset(const juce::var& v, PresetState& outState) const
{
    auto* root = v.getDynamicObject();
    if (root == nullptr)
        return false;

    const int ver = static_cast<int>(root->getProperty("stateVersion"));
    if (ver < 1)
        return false;

    outState.stateVersion = ver;
    outState.name         = root->getProperty("name").toString();
    outState.bank         = root->getProperty("bank").toString();
    outState.slot         = std::max(1, static_cast<int>(root->hasProperty("slot") ? root->getProperty("slot") : juce::var(1)));
    outState.activeScene  = std::clamp(static_cast<int>(root->getProperty("activeScene")), 0, 3);
    outState.captureRef   = varToAssetRef(root->getProperty("captureRef"));
    outState.irRef        = varToAssetRef(root->getProperty("irRef"));

    if (auto* scenesArr = root->getProperty("scenes").getArray())
    {
        for (int s = 0; s < std::min(4, scenesArr->size()); ++s)
        {
            if (auto* sObj = scenesArr->getReference(s).getDynamicObject())
            {
                outState.scenes[static_cast<size_t>(s)].name = sObj->getProperty("name").toString();
                outState.scenes[static_cast<size_t>(s)].values.clear();
                if (auto* svObj = sObj->getProperty("values").getDynamicObject())
                {
                    for (const auto& prop : svObj->getProperties())
                        outState.scenes[static_cast<size_t>(s)].values[prop.name.toString()] = static_cast<float>(prop.value);
                }
            }
        }
    }

    return true;
}

bool PresetManager::savePresetToFile(const juce::File& file,
                                     const juce::String& presetName,
                                     const juce::String& bankName,
                                     int slot)
{
    captureCurrentIntoScene(currentPreset.activeScene);
    currentPreset.name = presetName.isNotEmpty() ? presetName : file.getFileNameWithoutExtension();
    currentPreset.bank = bankName.isNotEmpty() ? bankName : "Bank 03 - User";
    currentPreset.slot = std::max(1, slot);

    std::map<juce::String, float> baseParams;
    captureParamsIntoMap(baseParams);
    const auto jsonText = juce::JSON::toString(presetToJsonVar(currentPreset, baseParams), false);
    if (! file.getParentDirectory().createDirectory())
        return false;

    const bool ok = file.replaceWithText(jsonText);
    if (ok)
        refreshPresetList();
    return ok;
}

bool PresetManager::savePatchToBank(const juce::String& bankName, int slotNumber, const juce::String& patchName)
{
    const juce::String safeBank = juce::File::createLegalFileName(bankName.isNotEmpty() ? bankName : "Bank 03 - User");
    const juce::String safeName = juce::File::createLegalFileName(patchName.isNotEmpty() ? patchName : "New Patch");
    const int clampedSlot       = std::clamp(slotNumber, 1, 99);
    const juce::String slotStr  = (clampedSlot < 10 ? "0" : "") + juce::String(clampedSlot);

    const auto bankDir = storage.getPresetsDirectory().getChildFile(safeBank);
    bankDir.createDirectory();

    // Remove any previous patch occupying this exact slot in the target bank
    for (const auto& entry : juce::RangedDirectoryIterator(bankDir, false, slotStr + "_*.godeye", juce::File::findFiles))
        entry.getFile().deleteFile();

    const juce::File targetFile = bankDir.getChildFile(slotStr + "_" + safeName + ".godeye");
    return savePresetToFile(targetFile, patchName, safeBank, clampedSlot);
}

bool PresetManager::loadPresetFromFile(const juce::File& file, float interfaceFullScaleDbu)
{
    if (! file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(file);
    PresetState loaded;
    if (! jsonVarToPreset(parsed, loaded))
        return false;

    if (auto* root = parsed.getDynamicObject())
    {
        if (auto* paramsObj = root->getProperty("parameters").getDynamicObject())
        {
            std::map<juce::String, float> pMap;
            for (const auto& prop : paramsObj->getProperties())
                pMap[prop.name.toString()] = static_cast<float>(prop.value);
            applyMapToApvts(pMap, true);
        }
    }

    currentPreset = loaded;
    selectScene(currentPreset.activeScene);
    applyAssetRefs(currentPreset.captureRef, currentPreset.irRef, interfaceFullScaleDbu);
    return true;
}

bool PresetManager::deletePresetFile(const juce::File& file)
{
    if (! file.existsAsFile())
        return false;
    const bool ok = file.deleteFile();
    if (ok)
        refreshPresetList();
    return ok;
}

bool PresetManager::exportPresetBundle(const juce::File& packFile)
{
    captureCurrentIntoScene(currentPreset.activeScene);

    juce::ZipFile::Builder builder;

    PresetState portableState = currentPreset;
    auto* manifestObj         = new juce::DynamicObject();
    manifestObj->setProperty("stateVersion", kStateVersion);
    manifestObj->setProperty("presetName", currentPreset.name);

    const auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("GodEyePack_" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt()));
    tempDir.createDirectory();

    auto stageAsset = [&](const AssetRef& ref, AssetKind kind, const juce::String& entryName) -> AssetRef
    {
        if (ref.isEmpty())
            return ref;

        const auto resolved = storage.resolveAsset(ref, kind);
        if (! resolved.found)
            return ref;

        const juce::File staged = tempDir.getChildFile(entryName);
        if (resolved.isBundled && resolved.binaryData != nullptr)
            staged.replaceWithData(resolved.binaryData, resolved.binarySize);
        else if (resolved.file.existsAsFile())
            resolved.file.copyFileTo(staged);

        if (staged.existsAsFile())
        {
            builder.addFile(staged, 5, entryName);
            AssetRef bundledRef = resolved.canonicalRef;
            bundledRef.bundledId.clear();
            bundledRef.relativePath = (kind == AssetKind::Capture ? "Captures/" : "IRs/") + staged.getFileName();
            if (bundledRef.sha256.isEmpty())
                bundledRef.sha256 = AssetStorage::computeFileSha256(staged);
            manifestObj->setProperty(entryName, bundledRef.sha256);
            return bundledRef;
        }
        return ref;
    };

    if (! currentPreset.captureRef.isEmpty())
    {
        const juce::String capName = currentPreset.captureRef.relativePath.isNotEmpty()
                                         ? juce::File(currentPreset.captureRef.relativePath).getFileName()
                                         : "capture.nam";
        portableState.captureRef = stageAsset(currentPreset.captureRef, AssetKind::Capture, "assets/" + capName);
    }

    if (! currentPreset.irRef.isEmpty())
    {
        const juce::String irName = currentPreset.irRef.relativePath.isNotEmpty()
                                        ? juce::File(currentPreset.irRef.relativePath).getFileName()
                                        : "ir.wav";
        portableState.irRef = stageAsset(currentPreset.irRef, AssetKind::ImpulseResponse, "assets/" + irName);
    }

    std::map<juce::String, float> baseParams;
    captureParamsIntoMap(baseParams);

    const juce::File presetJsonFile = tempDir.getChildFile("preset.godeye");
    presetJsonFile.replaceWithText(juce::JSON::toString(presetToJsonVar(portableState, baseParams), false));
    builder.addFile(presetJsonFile, 5, "preset.godeye");

    const juce::File manifestFile = tempDir.getChildFile("manifest.json");
    manifestFile.replaceWithText(juce::JSON::toString(juce::var(manifestObj), false));
    builder.addFile(manifestFile, 5, "manifest.json");

    juce::FileOutputStream outStream(packFile);
    const bool ok = outStream.openedOk() && builder.writeToStream(outStream, nullptr);
    tempDir.deleteRecursively();
    return ok;
}

bool PresetManager::importPresetBundle(const juce::File& packFile, float interfaceFullScaleDbu)
{
    if (! packFile.existsAsFile())
        return false;

    juce::ZipFile zip(packFile);
    const int presetIdx = zip.getIndexOfFileName("preset.godeye");
    if (presetIdx < 0)
        return false;

    const auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("GodEyeImport_" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt()));
    tempDir.createDirectory();

    if (zip.uncompressTo(tempDir).failed())
    {
        tempDir.deleteRecursively();
        return false;
    }

    const juce::File presetFile = tempDir.getChildFile("preset.godeye");
    const auto parsed           = juce::JSON::parse(presetFile);
    PresetState imported;
    if (! jsonVarToPreset(parsed, imported))
    {
        tempDir.deleteRecursively();
        return false;
    }

    const juce::File assetsDir = tempDir.getChildFile("assets");
    if (assetsDir.isDirectory())
    {
        for (const auto& entry : juce::RangedDirectoryIterator(assetsDir, false, "*", juce::File::findFiles))
        {
            const auto f = entry.getFile();
            if (f.hasFileExtension("nam"))
            {
                const auto ref = storage.importAsset(f, AssetKind::Capture);
                if (! ref.isEmpty() && (imported.captureRef.sha256.isEmpty() || imported.captureRef.sha256 == ref.sha256))
                    imported.captureRef = ref;
            }
            else if (f.hasFileExtension("wav"))
            {
                const auto ref = storage.importAsset(f, AssetKind::ImpulseResponse);
                if (! ref.isEmpty() && (imported.irRef.sha256.isEmpty() || imported.irRef.sha256 == ref.sha256))
                    imported.irRef = ref;
            }
        }
    }

    if (auto* root = parsed.getDynamicObject())
    {
        if (auto* paramsObj = root->getProperty("parameters").getDynamicObject())
        {
            std::map<juce::String, float> pMap;
            for (const auto& prop : paramsObj->getProperties())
                pMap[prop.name.toString()] = static_cast<float>(prop.value);
            applyMapToApvts(pMap, true);
        }
    }

    currentPreset = imported;
    selectScene(currentPreset.activeScene);
    applyAssetRefs(currentPreset.captureRef, currentPreset.irRef, interfaceFullScaleDbu);

    tempDir.deleteRecursively();
    return true;
}

std::unique_ptr<juce::XmlElement> PresetManager::createStateXml() const
{
    std::map<juce::String, float> baseParams;
    captureParamsIntoMap(baseParams);

    auto root = std::make_unique<juce::XmlElement>("GodEyeState");
    root->setAttribute("stateVersion", kStateVersion);
    root->setAttribute("presetJson", juce::JSON::toString(presetToJsonVar(currentPreset, baseParams), true));
    root->setAttribute("abSlotB", abSlotBActive ? 1 : 0);

    if (auto paramsXml = apvts.copyState().createXml())
        root->addChildElement(paramsXml.release());

    return root;
}

bool PresetManager::restoreFromStateXml(const juce::XmlElement& root, float interfaceFullScaleDbu)
{
    if (! root.hasTagName("GodEyeState"))
        return false;

    const int version = root.getIntAttribute("stateVersion", 0);
    if (version < 1)
        return false;

    if (auto* paramsXml = root.getChildByName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*paramsXml));

    const auto jsonStr = root.getStringAttribute("presetJson");
    if (jsonStr.isNotEmpty())
    {
        PresetState restored;
        if (jsonVarToPreset(juce::JSON::parse(jsonStr), restored))
        {
            currentPreset = restored;
            applyAssetRefs(currentPreset.captureRef, currentPreset.irRef, interfaceFullScaleDbu);
        }
    }

    abSlotBActive = root.getIntAttribute("abSlotB", 0) != 0;
    return true;
}

void PresetManager::loadFactoryDefaults()
{
    currentPreset             = {};
    currentPreset.name        = "Cathedral Lead";
    currentPreset.bank        = "Bank 02 - Modern & Lead";
    currentPreset.slot        = 4;
    currentPreset.activeScene = 2;
    currentPreset.captureRef  = { {}, {}, "bundled:godeye_crunch_lead" };
    currentPreset.irRef       = { {}, {}, "bundled:godeye_4x12_modern" };

    const char* sceneNames[4] = { "Clean", "Crunch", "Lead", "Solo" };
    for (int s = 0; s < 4; ++s)
    {
        currentPreset.scenes[static_cast<size_t>(s)].name = sceneNames[s];
        captureParamsIntoMap(currentPreset.scenes[static_cast<size_t>(s)].values);
    }

    currentPreset.scenes[0].values[ParamIDs::driveBypass]  = 1.0f;
    currentPreset.scenes[0].values[ParamIDs::ampVoicing]   = 0.0f;
    currentPreset.scenes[0].values[ParamIDs::ampGain]      = 2.8f;
    currentPreset.scenes[0].values[ParamIDs::chorusBypass] = 0.0f;

    currentPreset.scenes[1].values[ParamIDs::ampVoicing]   = 1.0f;
    currentPreset.scenes[1].values[ParamIDs::ampGain]      = 4.8f;

    currentPreset.scenes[3].values[ParamIDs::eqBypass]     = 0.0f;
    currentPreset.scenes[3].values[ParamIDs::ampGain]      = 8.0f;
    currentPreset.scenes[3].values[ParamIDs::delayMix]     = 26.0f;
}

void PresetManager::writeFactoryPatch(const juce::String& bank,
                                      int slot,
                                      const juce::String& name,
                                      const std::map<juce::String, float>& overrides,
                                      const AssetRef& cap,
                                      const AssetRef& ir)
{
    std::map<juce::String, float> base;
    captureParamsIntoMap(base);
    for (const auto& [k, v] : overrides)
        base[k] = v;

    PresetState p;
    p.stateVersion = kStateVersion;
    p.bank         = bank;
    p.slot         = slot;
    p.name         = name;
    p.activeScene  = 2;
    p.captureRef   = cap;
    p.irRef        = ir;

    const char* sceneNames[4] = { "Clean", "Crunch", "Main", "Solo" };
    for (int s = 0; s < 4; ++s)
    {
        p.scenes[static_cast<size_t>(s)].name   = sceneNames[s];
        p.scenes[static_cast<size_t>(s)].values = base;
    }

    // Scene A = backed off / clean; Scene B = rhythm; Scene D = solo boost
    p.scenes[0].values[ParamIDs::driveBypass]  = 1.0f;
    p.scenes[0].values[ParamIDs::ampGain]      = std::max(1.5f, base[ParamIDs::ampGain] - 3.5f);
    p.scenes[0].values[ParamIDs::chorusBypass] = 0.0f;
    p.scenes[1].values[ParamIDs::ampGain]      = std::max(2.5f, base[ParamIDs::ampGain] - 1.2f);
    p.scenes[3].values[ParamIDs::eqBypass]     = 0.0f;
    p.scenes[3].values[ParamIDs::ampGain]      = std::min(10.0f, base[ParamIDs::ampGain] + 1.4f);
    p.scenes[3].values[ParamIDs::delayMix]     = std::min(55.0f, base[ParamIDs::delayMix] + 10.0f);

    const juce::String slotStr = (slot < 10 ? "0" : "") + juce::String(slot);
    const auto bankDir         = storage.getPresetsDirectory().getChildFile(bank);
    bankDir.createDirectory();
    const auto file = bankDir.getChildFile(slotStr + "_" + juce::File::createLegalFileName(name) + ".godeye");
    file.replaceWithText(juce::JSON::toString(presetToJsonVar(p, base), false));
}

void PresetManager::seedFactoryBanksIfEmpty()
{
    const auto dir = storage.getPresetsDirectory();
    dir.createDirectory();

    for (const auto& entry : juce::RangedDirectoryIterator(dir, true, "*.godeye", juce::File::findFiles))
    {
        juce::ignoreUnused(entry);
        return; // Already seeded
    }

    const juce::String b1 = "Bank 01 - Clean & Crunch";
    const juce::String b2 = "Bank 02 - Modern & Lead";

    writeFactoryPatch(b1, 1, "Crystal Clean", {
        { ParamIDs::gateThreshDb, -54.0f },
        { ParamIDs::driveBypass, 1.0f }, { ParamIDs::ampVoicing, 0.0f }, { ParamIDs::ampGain, 2.4f },
        { ParamIDs::cabModel, 1.0f },    { ParamIDs::cabMic, 3.0f },     { ParamIDs::chorusBypass, 0.0f },
        { ParamIDs::chorusType, 1.0f },  { ParamIDs::reverbType, 1.0f }, { ParamIDs::reverbMix, 24.0f }
    }, { {}, {}, "bundled:godeye_clean_studio" }, { {}, {}, "bundled:godeye_2x12_vintage" });

    writeFactoryPatch(b1, 2, "Edge of Breakup", {
        { ParamIDs::gateThreshDb, -50.0f },
        { ParamIDs::driveBypass, 1.0f }, { ParamIDs::ampVoicing, 1.0f }, { ParamIDs::ampGain, 4.2f },
        { ParamIDs::cabModel, 0.0f },    { ParamIDs::cabMic, 2.0f },     { ParamIDs::reverbType, 0.0f },
        { ParamIDs::delayBypass, 1.0f }
    }, { {}, {}, "bundled:godeye_crunch_plexi" }, { {}, {}, "bundled:godeye_1x12_combo" });

    writeFactoryPatch(b1, 3, "Classic British", {
        { ParamIDs::gateThreshDb, -48.0f },
        { ParamIDs::driveGain, 3.5f },   { ParamIDs::ampVoicing, 1.0f }, { ParamIDs::ampGain, 6.0f },
        { ParamIDs::cabModel, 2.0f },    { ParamIDs::cabMic, 0.0f },     { ParamIDs::reverbType, 2.0f },
        { ParamIDs::delayType, 2.0f }
    }, { {}, {}, "bundled:godeye_crunch_plexi" }, { {}, {}, "bundled:godeye_4x12_classic" });

    writeFactoryPatch(b1, 4, "Boutique Ambient", {
        { ParamIDs::gateThreshDb, -54.0f },
        { ParamIDs::driveBypass, 1.0f }, { ParamIDs::ampVoicing, 0.0f }, { ParamIDs::ampGain, 3.2f },
        { ParamIDs::cabModel, 1.0f },    { ParamIDs::cabMic, 4.0f },     { ParamIDs::chorusBypass, 0.0f },
        { ParamIDs::chorusType, 2.0f },  { ParamIDs::delayType, 3.0f },  { ParamIDs::delayMix, 28.0f },
        { ParamIDs::reverbType, 3.0f },  { ParamIDs::reverbDecayS, 4.5f }, { ParamIDs::reverbMix, 30.0f }
    }, { {}, {}, "bundled:godeye_clean_studio" }, { {}, {}, "bundled:godeye_2x12_vintage" });

    writeFactoryPatch(b2, 1, "Tight Metal Rhythm", {
        { ParamIDs::gateThreshDb, -46.0f },
        { ParamIDs::driveGain, 4.5f },   { ParamIDs::ampVoicing, 2.0f }, { ParamIDs::ampGain, 7.2f },
        { ParamIDs::ampTight, 1.0f },    { ParamIDs::cabModel, 3.0f },   { ParamIDs::cabMic, 0.0f },
        { ParamIDs::delayBypass, 1.0f }, { ParamIDs::reverbMix, 8.0f }
    }, { {}, {}, "bundled:godeye_rhythm_modern" }, { {}, {}, "bundled:godeye_4x12_modern" });

    writeFactoryPatch(b2, 2, "Modern Djent", {
        { ParamIDs::gateThreshDb, -44.0f },
        { ParamIDs::driveGain, 6.2f },   { ParamIDs::ampVoicing, 2.0f }, { ParamIDs::ampGain, 7.6f },
        { ParamIDs::eqBypass, 0.0f },    { ParamIDs::cabModel, 3.0f },   { ParamIDs::cabMic, 4.0f },
        { ParamIDs::delayBypass, 1.0f }, { ParamIDs::reverbBypass, 1.0f }
    }, { {}, {}, "bundled:godeye_rhythm_modern" }, { {}, {}, "bundled:godeye_4x12_modern" });

    writeFactoryPatch(b2, 3, "Liquid Solo", {
        { ParamIDs::gateThreshDb, -46.0f },
        { ParamIDs::driveGain, 5.5f },   { ParamIDs::ampVoicing, 3.0f }, { ParamIDs::ampGain, 7.8f },
        { ParamIDs::cabModel, 2.0f },    { ParamIDs::cabMic, 2.0f },     { ParamIDs::delayType, 1.0f },
        { ParamIDs::delayMix, 24.0f },   { ParamIDs::reverbType, 1.0f }, { ParamIDs::reverbMix, 20.0f }
    }, { {}, {}, "bundled:godeye_crunch_lead" }, { {}, {}, "bundled:godeye_4x12_classic" });

    writeFactoryPatch(b2, 4, "Cathedral Lead", {
        { ParamIDs::gateThreshDb, -46.0f },
        { ParamIDs::ampVoicing, 3.0f },  { ParamIDs::ampGain, 6.8f },
        { ParamIDs::cabModel, 3.0f },    { ParamIDs::cabMic, 0.0f },
        { ParamIDs::delayType, 2.0f },   { ParamIDs::reverbType, 0.0f }
    }, { {}, {}, "bundled:godeye_crunch_lead" }, { {}, {}, "bundled:godeye_4x12_modern" });
}

void PresetManager::refreshPresetList()
{
    presetEntries.clear();
    const auto dir = storage.getPresetsDirectory();
    if (! dir.isDirectory())
        return;

    for (const auto& entry : juce::RangedDirectoryIterator(dir, true, "*.godeye", juce::File::findFiles))
    {
        const auto f = entry.getFile();
        PresetEntry pe;
        pe.file = f;
        pe.bank = f.getParentDirectory() == dir ? "Bank 03 - User" : f.getParentDirectory().getFileName();
        pe.name = f.getFileNameWithoutExtension();

        if (auto* obj = juce::JSON::parse(f).getDynamicObject())
        {
            if (obj->hasProperty("bank")) pe.bank = obj->getProperty("bank").toString();
            if (obj->hasProperty("name")) pe.name = obj->getProperty("name").toString();
            if (obj->hasProperty("slot")) pe.slot = std::max(1, static_cast<int>(obj->getProperty("slot")));
        }
        presetEntries.push_back(std::move(pe));
    }

    std::sort(presetEntries.begin(), presetEntries.end(),
              [](const PresetEntry& a, const PresetEntry& b)
              {
                  if (a.bank != b.bank) return a.bank < b.bank;
                  if (a.slot != b.slot) return a.slot < b.slot;
                  return a.name < b.name;
              });
}

std::vector<juce::String> PresetManager::getBankNames() const
{
    std::vector<juce::String> banks;
    for (const auto& pe : presetEntries)
    {
        if (std::find(banks.begin(), banks.end(), pe.bank) == banks.end())
            banks.push_back(pe.bank);
    }
    return banks;
}

std::vector<PresetEntry> PresetManager::getPresetsInBank(const juce::String& bankName) const
{
    std::vector<PresetEntry> out;
    for (const auto& pe : presetEntries)
    {
        if (pe.bank == bankName)
            out.push_back(pe);
    }
    return out;
}

void PresetManager::stepPreset(int delta, float interfaceFullScaleDbu)
{
    if (presetEntries.empty())
        return;

    int idx = 0;
    for (size_t i = 0; i < presetEntries.size(); ++i)
    {
        if (presetEntries[i].bank == currentPreset.bank && presetEntries[i].name == currentPreset.name)
        {
            idx = static_cast<int>(i);
            break;
        }
    }

    const int count = static_cast<int>(presetEntries.size());
    idx             = ((idx + delta) % count + count) % count;
    loadPresetFromFile(presetEntries[static_cast<size_t>(idx)].file, interfaceFullScaleDbu);
}

void PresetManager::stepBank(int delta, float interfaceFullScaleDbu)
{
    const auto banks = getBankNames();
    if (banks.empty())
        return;

    int bankIdx = 0;
    for (size_t i = 0; i < banks.size(); ++i)
    {
        if (banks[i] == currentPreset.bank)
        {
            bankIdx = static_cast<int>(i);
            break;
        }
    }

    const int count = static_cast<int>(banks.size());
    bankIdx         = ((bankIdx + delta) % count + count) % count;
    selectBank(banks[static_cast<size_t>(bankIdx)], interfaceFullScaleDbu);
}

void PresetManager::selectBank(const juce::String& bankName, float interfaceFullScaleDbu)
{
    const auto entries = getPresetsInBank(bankName);
    if (! entries.empty())
        loadPresetFromFile(entries.front().file, interfaceFullScaleDbu);
}

juce::String PresetManager::getCurrentBankSlotSubLabel() const
{
    const juce::String shortBank = currentPreset.bank.upToFirstOccurrenceOf(" -", false, false).toUpperCase();
    const juce::String slotStr   = (currentPreset.slot < 10 ? "0" : "") + juce::String(currentPreset.slot);
    const juce::String sceneChar = juce::String::charToString(static_cast<juce::juce_wchar>('A' + currentPreset.activeScene));
    return shortBank + " · PATCH " + slotStr + " · SCENE " + sceneChar;
}

} // namespace godeye
