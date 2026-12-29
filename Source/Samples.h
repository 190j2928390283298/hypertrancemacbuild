// Samples outside the audio engine: reading files, spreading them over the keyboard, storing them in projects,
// and the instruments the synth makes for itself. Message thread only.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include "dsp/Sampler.h"

namespace ht::samples
{
juce::String wildcard();                                  // "*.wav;*.aif;..."
bool readable (const juce::File&);

// Reads one file as a zone. Root key, tuning and loop are taken from the file if it has them, otherwise the root comes
// from a note name in the file's name ("Piano C#3.wav").
juce::Result read (const juce::File&, Zone&);
// Several files, folders or .sfz instruments at once. Files whose root is known are spread over the keyboard around their
// roots, with files of the same root as velocity layers. If no root is known, each file gets a key of its own from C3 up.
juce::Result read (const juce::StringArray& paths, std::vector<Zone>&, juce::StringArray& problems);
void spread (std::vector<Zone>&);                         // over the keyboard by root, layers by order
int noteFromName (const juce::String&);                   // -1: none found

// How a project stores a set. Audio is packed as FLAC up to `limit` bytes; what does not fit is remembered by its file.
juce::ValueTree toTree (const SampleSet&, juce::int64 limit, int* linked = nullptr);
SampleSet::Ptr fromTree (const juce::ValueTree&);

juce::StringArray builtins();
SampleSet::Ptr builtin (const juce::String& name);        // null if there is no such set
juce::StringArray impulses();                             // impulse responses made by the synth: names that builtin() knows as well
} // namespace ht::samples
