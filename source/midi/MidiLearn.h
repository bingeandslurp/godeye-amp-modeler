#pragma once

#include "midi/MidiMapper.h"
#include <juce_core/juce_core.h>

namespace godeye
{

struct UserSettings
{
    int   accentTheme           = 0;     // 0: Cyan, 1: Amber, 2: Green, 3: Red
    float interfaceFullScaleDbu = 12.0f; // Scarlett 2i2 reference dBu
    int   midiChannelFilter     = 0;     // 0: Omni, 1..16
};

/**
 * Manages user-level preferences (settings.json) and MIDI Learn bindings (midi_map.json)
 * stored under ~/Library/Application Support/GodEye/ (not inside presets).
 */
class MidiLearnManager
{
public:
    explicit MidiLearnManager(const juce::File& storageRootDir);

    void load(MidiMapper& mapper);
    bool saveMidiMap(const MidiMapper& mapper) const;

    UserSettings loadUserSettings() const;
    bool         saveUserSettings(const UserSettings& settings) const;

    void setPendingTarget(MidiActionType action, int arg, bool isContinuousWah = false) noexcept;
    bool hasPendingTarget() const noexcept { return pendingTargetActive; }
    void applyLearnedCc(MidiMapper& mapper, int ccNumber);

    static const char* getBypassParamIdForIndex(int blockIdx) noexcept;

private:
    juce::File rootDir;
    bool           pendingTargetActive = false;
    MidiActionType pendingAction       = MidiActionType::None;
    int            pendingArg          = 0;
    bool           pendingWah          = false;
};

} // namespace godeye
