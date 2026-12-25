#include "midi/MidiLearn.h"
#include "state/Parameters.h"

namespace godeye
{

MidiLearnManager::MidiLearnManager(const juce::File& storageRootDir)
    : rootDir(storageRootDir)
{
}

const char* MidiLearnManager::getBypassParamIdForIndex(int blockIdx) noexcept
{
    switch (blockIdx)
    {
        case 0: return ParamIDs::wahBypass;
        case 1: return ParamIDs::compBypass;
        case 2: return ParamIDs::driveBypass;
        case 3: return ParamIDs::ampBypass;
        case 4: return ParamIDs::eqBypass;
        case 5: return ParamIDs::cabBypass;
        case 6: return ParamIDs::chorusBypass;
        case 7: return ParamIDs::delayBypass;
        case 8: return ParamIDs::reverbBypass;
        case 9: return ParamIDs::gateBypass;
        default: return nullptr;
    }
}

void MidiLearnManager::setPendingTarget(MidiActionType action, int arg, bool isContinuousWah) noexcept
{
    pendingTargetActive = true;
    pendingAction       = action;
    pendingArg          = arg;
    pendingWah          = isContinuousWah;
}

void MidiLearnManager::applyLearnedCc(MidiMapper& mapper, int ccNumber)
{
    if (! pendingTargetActive)
        return;

    auto rules = mapper.getCcRules();
    bool updated = false;
    for (auto& r : rules)
    {
        if (r.enabled && r.action == pendingAction && r.arg == pendingArg && r.isContinuousWah == pendingWah)
        {
            r.cc    = ccNumber;
            updated = true;
            break;
        }
    }

    if (! updated)
    {
        for (auto& r : rules)
        {
            if (! r.enabled)
            {
                r = { true, ccNumber, pendingAction, pendingArg, pendingWah };
                break;
            }
        }
    }

    mapper.setCcRules(rules);
    pendingTargetActive = false;
    saveMidiMap(mapper);
}

void MidiLearnManager::load(MidiMapper& mapper)
{
    const auto settings = loadUserSettings();
    mapper.setChannelFilter(settings.midiChannelFilter);

    const juce::File mapFile = rootDir.getChildFile("midi_map.json");
    if (! mapFile.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse(mapFile);
    auto* arr         = parsed.getArray();
    if (arr == nullptr)
        return;

    std::array<CcRule, MidiMapper::kMaxCcRules> rules {};
    int idx = 0;
    for (const auto& entry : *arr)
    {
        if (idx >= MidiMapper::kMaxCcRules)
            break;
        if (auto* obj = entry.getDynamicObject())
        {
            CcRule r;
            r.enabled         = static_cast<bool>(obj->getProperty("enabled"));
            r.cc              = static_cast<int>(obj->getProperty("cc"));
            r.action          = static_cast<MidiActionType>(static_cast<int>(obj->getProperty("action")));
            r.arg             = static_cast<int>(obj->getProperty("arg"));
            r.isContinuousWah = static_cast<bool>(obj->getProperty("isContinuousWah"));
            rules[static_cast<size_t>(idx++)] = r;
        }
    }
    mapper.setCcRules(rules);
}

bool MidiLearnManager::saveMidiMap(const MidiMapper& mapper) const
{
    rootDir.createDirectory();
    const auto rules = mapper.getCcRules();

    juce::Array<juce::var> arr;
    for (const auto& r : rules)
    {
        if (! r.enabled)
            continue;
        auto* obj = new juce::DynamicObject();
        obj->setProperty("enabled", r.enabled);
        obj->setProperty("cc", r.cc);
        obj->setProperty("action", static_cast<int>(r.action));
        obj->setProperty("arg", r.arg);
        obj->setProperty("isContinuousWah", r.isContinuousWah);
        arr.add(juce::var(obj));
    }

    return rootDir.getChildFile("midi_map.json")
        .replaceWithText(juce::JSON::toString(juce::var(arr), false));
}

UserSettings MidiLearnManager::loadUserSettings() const
{
    UserSettings s;
    const juce::File f = rootDir.getChildFile("settings.json");
    if (! f.existsAsFile())
        return s;

    if (auto* obj = juce::JSON::parse(f).getDynamicObject())
    {
        if (obj->hasProperty("accentTheme"))
            s.accentTheme = juce::jlimit(0, 3, static_cast<int>(obj->getProperty("accentTheme")));
        if (obj->hasProperty("interfaceFullScaleDbu"))
            s.interfaceFullScaleDbu = juce::jlimit(0.0f, 24.0f, static_cast<float>(obj->getProperty("interfaceFullScaleDbu")));
        if (obj->hasProperty("midiChannelFilter"))
            s.midiChannelFilter = juce::jlimit(0, 16, static_cast<int>(obj->getProperty("midiChannelFilter")));
    }
    return s;
}

bool MidiLearnManager::saveUserSettings(const UserSettings& settings) const
{
    rootDir.createDirectory();
    auto* obj = new juce::DynamicObject();
    obj->setProperty("accentTheme", settings.accentTheme);
    obj->setProperty("interfaceFullScaleDbu", settings.interfaceFullScaleDbu);
    obj->setProperty("midiChannelFilter", settings.midiChannelFilter);

    return rootDir.getChildFile("settings.json")
        .replaceWithText(juce::JSON::toString(juce::var(obj), false));
}

} // namespace godeye
