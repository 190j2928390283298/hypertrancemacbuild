// Preset storage: built-in presets plus user files, one folder per Kind.
#pragma once
#include "PluginProcessor.h"
#include "Organiser.h"

namespace ht
{
struct PresetInfo
{
    juce::String name, category, author;
    juce::StringArray tags;
    juce::File file;                 // empty for factory presets
    int factoryIndex = -1;
    bool hasPattern = false;         // a patch with a sequence saved in it
    juce::String home;               // the category it was made with; `category` is where the person has put it
    juce::String key() const { return (isFactory() ? "F/" : "U/") + name; }        // names it in the organisation
    bool isFactory() const { return factoryIndex >= 0; }
};

class PresetBank
{
public:
    explicit PresetBank (Processor& p) : proc (p) {}

    // `unit` is the effect prefix (for example "fx_dly_") when kind is FxUnit.
    std::vector<PresetInfo> list (Kind, const juce::String& unit = {}) const;
    bool load (Kind, const PresetInfo&, const juce::String& unit = {});       // if it could not be read, `trouble` says why
    juce::String trouble;

    // A patch can have a sequence: saved in its file or, for the factory's, a pattern written for it. Loading the patch loads
    // that too. Without one, the sequence of the previous patch is cleared if it belonged to that patch, and stays otherwise.
    bool hasPattern (const PresetInfo& patch) const;
    bool loadPattern (const PresetInfo& patch);           // its sequence again, after edits

    // With a patch goes the sequence, unless there are no notes in it or it is not wanted
    juce::Result save (Kind, const juce::String& name, const juce::String& category, const juce::String& tags, const juce::String& unit = {}, bool withSequence = true);
    juce::Result rename (Kind, const PresetInfo&, const juce::String& newName, const juce::String& unit = {});
    bool remove (Kind, const PresetInfo&, const juce::String& unit = {});
    bool step (int delta);           // next or previous patch
    bool stepPattern (int delta);    // next or previous pattern in the sequencer
    juce::Result storeSequence (const PresetInfo& patch);      // writes only the sequence into a patch file
    int numberOf (const juce::String& patch) const;    // 1-based factory number, or 0

    bool isFavourite (Kind, const juce::String& name) const;
    void toggleFavourite (Kind, const juce::String& name);

    // The person's arrangement. A preset that is moved only changes where it is shown. The factory's categories cannot be renamed
    // or removed; the presets of a category that is removed go back to where they belong.
    juce::StringArray categories (Kind, const juce::String& unit = {}) const;           // the factory's first, then the person's
    static juce::StringArray factoryCategories (Kind, const juce::String& unit = {});
    static bool isFactoryCategory (Kind, const juce::String& name, const juce::String& unit = {});
    juce::Result addCategory (Kind, const juce::String& name, const juce::String& unit = {});
    juce::Result renameCategory (Kind, const juce::String& name, const juce::String& newName, const juce::String& unit = {});
    juce::Result removeCategory (Kind, const juce::String& name, const juce::String& unit = {});
    juce::Result move (Kind, const PresetInfo&, const juce::String& category, const juce::String& unit = {});
    std::vector<PresetInfo> arranged (Kind, const juce::String& view, std::vector<PresetInfo>, const juce::String& unit = {}) const;       // in the order of that view
    void setOrder (Kind, const juce::String& view, const juce::StringArray& keys, const juce::String& unit = {});        // empty: as it was at first
    bool hasOrder (Kind, const juce::String& view, const juce::String& unit = {}) const;

    static juce::File folder (Kind, const juce::String& unit = {});
    static juce::String extension (Kind);                 // .hrt for everything that is saved
    static juce::String oldExtension (Kind);              // what versions up to 11 wrote. Those files are read as they are and never changed
    juce::Result bringIn (const juce::File&, juce::String& name, Kind& kind);       // copies a preset file from anywhere into the library, in the present format
    juce::Result sendOut (Kind, const PresetInfo&, const juce::File&) const;       // writes a copy anywhere, in the present format
    static juce::Result readable (const juce::XmlElement*);     // can this version read it?
    bool hasOlderCopy (Kind, const PresetInfo&, const juce::String& unit = {}) const;
    static juce::ValueTree factoryTree (Kind, int index, const juce::String& unit, juce::StringArray* problems = nullptr);
    static juce::ValueTree treeFor (Kind, const juce::String& name, const juce::String& category, const juce::String& body, const juce::String& unit, juce::StringArray* problems = nullptr);      // body: as in FactoryPresets.h
    static int factoryCount (Kind);

private:
    Processor& proc;
    mutable Organiser organiser;
    static juce::String shelfOf (Kind, const juce::String& unit);
    juce::Result checkName (Kind, const juce::String& name, const juce::String& unit) const;
    void follow (Kind, const juce::String& unit, const juce::String& oldKey, const juce::String& newKey) const;        // after a preset is renamed; an empty new key after it is deleted
    static int factoryPatternFor (const juce::String& patch);      // index, or -1
    bool loadSequence (const PresetInfo& patch, const juce::ValueTree& file);
};
} // namespace ht
