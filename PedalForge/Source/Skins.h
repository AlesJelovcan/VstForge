#pragma once
// Pedal skins: a skin is a folder of pictures, one per pedal type, printed on the pedal's metal face.
//   <user app data>/PedalForge/Skins/<skin name>/delay.png   (file name = the pedal's short name, lower case)
//   .../pedal.png   used for every pedal type that has no picture of its own
//   .../delay.title.png  optional: the pedal's name as a picture (transparent PNG), drawn instead of text
//   .../colours.txt (or skin.txt) optional settings, one per line ("pedal.<what>" = for every pedal type):
//        delay = #2e7d5b                enclosure colour (without one a pedal keeps its usual colour)
//        delay.switch = ring            engage switch: stomp, topper, soft, ring or pad
//        delay.font = Creepster.ttf     font of the printed name (a file in the skin folder or its fonts/ folder)
//        delay.label = ECHO             the printed name (default: the pedal's short name)
//        delay.title = #ffe36e          colour of the printed name
// PNG or JPG, any size: the picture is scaled to cover the face and centred (portrait, about 1 : 2.2 fits best).
// The "Faces" skin is built into the plugin (SkinData); a Faces folder in the skins folder takes its place.
// A pedal a folder skin has no picture for (and no pedal.png) takes its look from the built-in skin, so an older
// copy of a skin still shows the pedals added since.
// UI thread only.
#include <juce_gui_basics/juce_gui_basics.h>
#include "PedalFace.h"
#include "SkinData.h"
#include <map>

namespace skins
{
inline juce::File root()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("PedalForge").getChildFile ("Skins");
}

// "delay", "verb", ...: the picture's file name (without extension) for a pedal type
inline juce::String fileKey (int type)
{
    return juce::String (pedal::kModules[type].shortName).toLowerCase();
}

inline const juce::String builtIn { "Faces" };   // the skin compiled into the plugin, and the default one

inline juce::StringArray available()
{
    juce::StringArray names { builtIn };
    for (const auto& d : root().findChildFiles (juce::File::findDirectories, false))
        names.addIfNotAlreadyThere (d.getFileName());
    names.sort (true);
    return names;
}

// a file of the built-in skin by its name (folders are dropped: fonts/x.ttf = x.ttf)
inline bool builtInFile (const juce::String& path, juce::MemoryBlock& out)
{
    const auto fileName = path.fromLastOccurrenceOf ("/", false, false);
    for (int i = 0; i < SkinData::namedResourceListSize; ++i)
        if (fileName == SkinData::originalFilenames[i])
        {
            int size = 0;
            if (const char* data = SkinData::getNamedResource (SkinData::namedResourceList[i], size))
            {
                out.replaceAll (data, (size_t) size);
                return true;
            }
        }
    return false;
}

// the chosen skin is a look preference of the user, not part of a song: kept outside the plugin state
inline std::unique_ptr<juce::PropertiesFile> settings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "PedalForge";
    o.folderName = "PedalForge";
    o.filenameSuffix = "settings";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

class Skin
{
public:
    // empty name = plain pedals (no pictures)
    void load (const juce::String& skinName)
    {
        name = skinName;
        for (auto& l : looks) l = {};
        ++generation;
        if (name.isEmpty()) return;
        const auto dir = root().getChildFile (name);
        const bool embedded = name == builtIn && ! dir.isDirectory();
        loadFrom (dir, embedded);
        if (embedded || looks[(size_t) pedal::kNumModules].picture.isValid()) return;
        Skin base;
        base.loadFrom ({}, true);
        for (int k = 0; k < pedal::kNumModules; ++k)
            if (! looks[(size_t) k].picture.isValid()) looks[(size_t) k] = base.looks[(size_t) k];
    }

private:
    void loadFrom (const juce::File& dir, bool embedded)
    {
        // a file of the skin (relative path), from its folder or from the built-in data
        auto fileData = [&dir, embedded] (const juce::String& path, juce::MemoryBlock& out)
        {
            if (embedded) return builtInFile (path, out);
            const auto f = dir.getChildFile (path);
            return f.existsAsFile() && f.loadFileAsData (out);
        };
        auto read = [&fileData] (const juce::String& key)
        {
            for (auto ext : { ".png", ".jpg", ".jpeg", ".PNG", ".JPG" })
            {
                juce::MemoryBlock data;
                if (fileData (key + ext, data))
                    if (auto img = juce::ImageFileFormat::loadFrom (data.getData(), data.getSize()); img.isValid()) return img;
            }
            return juce::Image();
        };
        auto text = [&fileData] (const juce::String& path)
        {
            juce::MemoryBlock data;
            return fileData (path, data) ? data.toString() : juce::String();
        };
        for (int k = 0; k <= pedal::kNumModules; ++k)
        {
            looks[(size_t) k].picture = read (keyOf (k));
            looks[(size_t) k].titleImage = read (keyOf (k) + ".title");
        }

        // settings: "<pedal>[.what] = value" (colours.txt; skin.txt works too)
        std::map<juce::String, juce::Typeface::Ptr> fonts;
        juce::StringArray lines;
        lines.addLines (text ("colours.txt"));
        lines.addLines (text ("skin.txt"));
        for (auto line : lines)
        {
            line = line.upToFirstOccurrenceOf ("//", false, false).trim();
            if (! line.containsChar ('=')) continue;
            auto key = line.upToFirstOccurrenceOf ("=", false, false).trim().toLowerCase();
            const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim();
            const auto what = key.fromFirstOccurrenceOf (".", false, false);
            key = key.upToFirstOccurrenceOf (".", false, false);
            int k = -1;
            for (int i = 0; i <= pedal::kNumModules; ++i) if (key == keyOf (i)) k = i;
            if (k < 0) continue;
            auto& l = looks[(size_t) k];
            if (what.isEmpty() || what == "colour" || what == "color") l.colour = parseColour (value);
            else if (what == "title") l.titleColour = parseColour (value);
            else if (what == "label") l.label = value.unquoted();
            else if (what == "switch")
            {
                for (int sw = 0; sw < face::kNumSwitches; ++sw)
                    if (value.toLowerCase() == face::kSwitchNames[sw]) l.switchStyle = sw;
            }
            else if (what == "font")
            {
                // a font file in the skin folder (or its fonts/ folder), loaded once per skin
                auto& tf = fonts[value];
                if (tf == nullptr)
                {
                    juce::MemoryBlock data;
                    if (fileData (value, data) || fileData ("fonts/" + value, data))
                        tf = juce::Typeface::createSystemTypefaceFor (data.getData(), data.getSize());
                }
                l.font = tf;
            }
        }
    }

public:
    // the enclosure colour for a pedal type: the skin's, else its usual one
    juce::Colour colour (int type) const
    {
        const auto c = pick (type, [] (const Look& l) { return ! l.colour.isTransparent(); }).colour;
        return c.isTransparent() ? juce::Colour (pedal::kModules[type].colour) : c;
    }

    // the engage switch style for a pedal type (face::Switch): the skin's, else the type's usual one
    int switchStyle (int type) const
    {
        const int s = pick (type, [] (const Look& l) { return l.switchStyle >= 0; }).switchStyle;
        return s >= 0 ? s : (int) face::kDefaultSwitch[type];
    }

    // the picture for a pedal type, or an invalid image (plain pedal)
    const juce::Image& face (int type) const { return pick (type, [] (const Look& l) { return l.picture.isValid(); }).picture; }

    // the pedal's name as printed: a picture of the lettering, or text in the skin's font and colour
    const juce::Image& titleImage (int type) const { return looks[(size_t) type].titleImage; }
    juce::String title (int type) const
    {
        const auto& l = looks[(size_t) type].label;
        return l.isNotEmpty() ? l : juce::String (pedal::kModules[type].shortName);
    }
    juce::Typeface::Ptr titleFont (int type) const { return pick (type, [] (const Look& l) { return l.font != nullptr; }).font; }
    juce::Colour titleColour (int type) const
    {
        const auto c = pick (type, [] (const Look& l) { return ! l.titleColour.isTransparent(); }).titleColour;
        return c.isTransparent() ? juce::Colour (0xfffff6e0) : c;
    }

    juce::String name;
    int generation = 0;   // changes on every load, so cached scaled pictures know they are stale

private:
    struct Look
    {
        juce::Image picture, titleImage;
        juce::Colour colour, titleColour;
        int switchStyle = -1;
        juce::Typeface::Ptr font;
        juce::String label;
    };
    std::array<Look, pedal::kNumModules + 1> looks {};   // one per pedal type, the last: "pedal" (any type)

    static juce::String keyOf (int k) { return k < pedal::kNumModules ? fileKey (k) : juce::String ("pedal"); }
    static juce::Colour parseColour (juce::String v)
    {
        v = v.trim().removeCharacters ("#");
        if (v.length() != 6 || ! v.containsOnly ("0123456789abcdefABCDEF")) return {};
        return juce::Colour ((juce::uint32) (0xff000000u | (juce::uint32) v.getHexValue32()));
    }
    // the type's own setting if it has one, else the "pedal" one
    template <typename Has> const Look& pick (int type, Has has) const
    {
        const auto& own = looks[(size_t) type];
        return has (own) ? own : looks[(size_t) pedal::kNumModules];
    }
};
} // namespace skins
