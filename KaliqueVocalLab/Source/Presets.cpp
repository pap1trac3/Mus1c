#include "Presets.h"
#include "BinaryData.h"

namespace KVL
{
juce::String Preset::getDisplayName() const
{
    // The only place an artist name appears in the interface, and only as the
    // attribution the spec allows. Nothing here claims an endorsement.
    if (inspiredBy.isNotEmpty())
        return name + " (" + inspiredBy + ")";

    return name;
}

namespace
{
    /** The whole parsed file, loaded once. */
    struct Library
    {
        std::vector<Preset> presets;
        std::vector<ParameterRange> ranges;
        juce::String version;
        juce::String parseError;

        Library()
        {
            const auto json = juce::String::createStringFromData (BinaryData::presets_json,
                                                                  BinaryData::presets_jsonSize);
            const auto parsed = juce::JSON::parse (json);
            auto* root = parsed.getDynamicObject();

            if (root == nullptr)
            {
                parseError = "presets.json did not parse as a JSON object";
                return;
            }

            version = root->getProperty ("version").toString();

            if (auto* parameters = root->getProperty ("parameters").getDynamicObject())
            {
                for (const auto& property : parameters->getProperties())
                {
                    if (auto* entry = property.value.getDynamicObject())
                    {
                        ParameterRange range;
                        range.jsonKey = property.name.toString();
                        range.minValue = (float) (double) entry->getProperty ("min");
                        range.maxValue = (float) (double) entry->getProperty ("max");
                        range.defaultValue = (float) (double) entry->getProperty ("default");

                        if (range.maxValue > range.minValue)
                            ranges.push_back (range);
                    }
                }
            }

            if (auto* list = root->getProperty ("presets").getArray())
            {
                for (const auto& item : *list)
                {
                    if (auto* entry = item.getDynamicObject())
                    {
                        Preset preset;
                        preset.id = entry->getProperty ("id").toString();
                        preset.name = entry->getProperty ("name").toString();
                        preset.inspiredBy = entry->getProperty ("inspiredBy").toString();
                        preset.description = entry->getProperty ("description").toString();

                        if (auto* values = entry->getProperty ("values").getDynamicObject())
                            for (const auto& value : values->getProperties())
                                preset.values.emplace_back (value.name.toString(),
                                                            (float) (double) value.value);

                        if (preset.id.isNotEmpty())
                            presets.push_back (std::move (preset));
                    }
                }
            }

            if (presets.empty())
                parseError = "presets.json contained no usable presets";
        }
    };

    const Library& library()
    {
        // Function-local static: initialised on first use, from whichever
        // thread gets there first, and guaranteed thread-safe since C++11.
        static const Library instance;
        return instance;
    }
}

const std::vector<Preset>& PresetLibrary::getAllPresets()
{
    return library().presets;
}

const std::vector<ParameterRange>& PresetLibrary::getParameterRanges()
{
    return library().ranges;
}

const Preset* PresetLibrary::getPresetById (const juce::String& id)
{
    for (const auto& preset : getAllPresets())
        if (preset.id == id)
            return &preset;

    return nullptr;
}

int PresetLibrary::indexOfPreset (const juce::String& id)
{
    const auto& presets = getAllPresets();

    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].id == id)
            return (int) i;

    return -1;
}

juce::String PresetLibrary::getLibraryVersion()
{
    return library().version;
}

juce::File PresetLibrary::getUserPresetDirectory()
{
    // getSpecialLocation rather than a literal path: this has to resolve on
    // every machine and every user account, not just the one it was built on.
    auto directory = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                         .getChildFile ("Kalique Vocal Lab")
                         .getChildFile ("Presets");

    if (! directory.isDirectory())
        directory.createDirectory();

    return directory;
}

bool PresetLibrary::saveUserPreset (const juce::String& name,
                                    const std::vector<std::pair<juce::String, float>>& values)
{
    const auto trimmed = name.trim();

    if (trimmed.isEmpty())
        return false;

    auto object = new juce::DynamicObject();
    object->setProperty ("id", "user-" + trimmed.toLowerCase().replaceCharacter (' ', '-'));
    object->setProperty ("name", trimmed);
    object->setProperty ("inspiredBy", juce::var());
    object->setProperty ("description", "User preset");

    auto valueObject = new juce::DynamicObject();

    for (const auto& value : values)
        valueObject->setProperty (value.first, (double) value.second);

    object->setProperty ("values", juce::var (valueObject));

    const auto file = getUserPresetDirectory()
                          .getChildFile (juce::File::createLegalFileName (trimmed) + ".json");

    return file.replaceWithText (juce::JSON::toString (juce::var (object)));
}

std::vector<Preset> PresetLibrary::loadUserPresets()
{
    std::vector<Preset> result;

    for (const auto& entry : juce::RangedDirectoryIterator (getUserPresetDirectory(), false, "*.json"))
    {
        const auto parsed = juce::JSON::parse (entry.getFile());

        if (auto* object = parsed.getDynamicObject())
        {
            Preset preset;
            preset.id = object->getProperty ("id").toString();
            preset.name = object->getProperty ("name").toString();
            preset.description = object->getProperty ("description").toString();

            if (auto* values = object->getProperty ("values").getDynamicObject())
                for (const auto& value : values->getProperties())
                    preset.values.emplace_back (value.name.toString(), (float) (double) value.value);

            if (preset.id.isNotEmpty() && ! preset.values.empty())
                result.push_back (std::move (preset));
        }
    }

    std::sort (result.begin(), result.end(),
               [] (const Preset& a, const Preset& b) { return a.name < b.name; });

    return result;
}
} // namespace KVL
