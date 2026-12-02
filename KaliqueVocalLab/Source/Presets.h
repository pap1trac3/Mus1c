#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace KVL
{
/**
    The factory preset library, parsed once from the embedded presets.json.

    The JSON is the single source of truth for both the preset values and the
    parameter ranges, so a preset and the parameter it drives can never drift
    apart: adding a preset is a data change, not a code change.

    Parsing happens on first use from the message thread. Nothing here is
    called from processBlock - the processor reads parameters, not presets.
*/
struct Preset
{
    juce::String id;
    juce::String name;
    juce::String inspiredBy;
    juce::String description;

    /** JSON key -> value, exactly as the file spells them. */
    std::vector<std::pair<juce::String, float>> values;

    /** "Toronto Clean (Drake)", the form the dropdown shows. */
    juce::String getDisplayName() const;
};

/** min / max / default for one parameter, read from the JSON. */
struct ParameterRange
{
    juce::String jsonKey;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    float defaultValue = 0.0f;
};

class PresetLibrary
{
public:
    /** The 36 factory presets in file order. Empty only if the JSON is broken. */
    static const std::vector<Preset>& getAllPresets();

    /** Ranges for all 32 parameters, keyed by the JSON spelling. */
    static const std::vector<ParameterRange>& getParameterRanges();

    /** nullptr if no preset has that id. */
    static const Preset* getPresetById (const juce::String& id);

    /** Index into getAllPresets, or -1. */
    static int indexOfPreset (const juce::String& id);

    /** The version string from the JSON, for the UI and the state block. */
    static juce::String getLibraryVersion();

    // --- User presets ------------------------------------------------------

    /** Documents/Kalique Vocal Lab/Presets, created on demand. */
    static juce::File getUserPresetDirectory();

    /** Writes name.json. Returns false and leaves the disk alone on failure. */
    static bool saveUserPreset (const juce::String& name,
                                const std::vector<std::pair<juce::String, float>>& values);

    /** Re-reads the user preset directory. Call before showing the menu. */
    static std::vector<Preset> loadUserPresets();
};
} // namespace KVL
