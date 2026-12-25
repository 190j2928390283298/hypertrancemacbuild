// Preset storage: built-in presets plus user files, one folder per Kind.
#pragma once
#include "PluginProcessor.h"

namespace ht
{
struct PresetInfo
{
    juce::String name, category, author;
    juce::StringArray tags;
    juce::File file;                 // empty for factory presets
    int factoryIndex = -1;
    bool hasPattern = false;         // a patch file from before version 3 that still carries a sequence
    bool isFactory() const { return factoryIndex >= 0; }
};

class PresetBank
{
public:
    explicit PresetBank (Processor& p) : proc (p) {}

    // `unit` is the effect prefix (for example "fx_dly_") when kind is FxUnit.
    std::vector<PresetInfo> list (Kind, const juce::String& unit = {}) const;
    bool load (Kind, const PresetInfo&, const juce::String& unit = {});

    // Loading a patch never touches the sequencer. Some patches have a pattern written for them: a
    // sequencer preset of the same name, or one stored inside an older file. Loading it is a separate step.
    bool hasPattern (const PresetInfo& patch) const;
    bool loadPattern (const PresetInfo& patch);

    juce::Result save (Kind, const juce::String& name, const juce::String& category, const juce::String& tags, const juce::String& unit = {});
    juce::Result rename (const PresetInfo&, const juce::String& newName);
    bool remove (const PresetInfo&);
    bool step (int delta);           // next or previous patch
    int numberOf (const juce::String& patch) const;    // 1-based factory number, or 0

    bool isFavourite (Kind, const juce::String& name) const;
    void toggleFavourite (Kind, const juce::String& name);

    static juce::File folder (Kind, const juce::String& unit = {});
    static juce::String extension (Kind);
    static juce::ValueTree factoryTree (Kind, int index, const juce::String& unit, juce::StringArray* problems = nullptr);
    static int factoryCount (Kind);

private:
    Processor& proc;
    PresetInfo patternNamed (const juce::String&) const;
};
} // namespace ht
