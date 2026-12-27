// How the person has arranged the presets: categories of their own, which preset is in which category, and the order.
// It is one small file beside the presets. Preset files and the factory's presets are never touched by it, so taking
// the file away brings the original arrangement back and nothing can be lost with it.
#pragma once
#include <juce_core/juce_core.h>
#include <map>

namespace ht
{
class Organiser
{
public:
    // The arrangement of one kind of preset. Presets are named by PresetInfo::key().
    struct Shelf
    {
        juce::StringArray categories;                     // the person's own, in order
        std::map<juce::String, juce::String> place;       // preset -> category, where it differs from its own
        std::map<juce::String, juce::StringArray> order;  // view (a category, "All", "User", "Favourites") -> presets
    };
    const Shelf& shelf (const juce::String& kind);        // as it is on disk now, whichever instance wrote it
    bool change (const juce::String& kind, const std::function<void (Shelf&)>&);        // reads, changes and writes
    static juce::File file();
private:
    std::map<juce::String, Shelf> shelves; juce::Time stamp; juce::int64 size = -1;
    void read();
    bool write() const;
};
} // namespace ht
