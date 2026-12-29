// A filter drawn as a curve: how much each frequency is let through. Drawn by hand, built in, or taken from a recording.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>

namespace ht
{
class FilterShape
{
public:
    using Ptr = std::shared_ptr<const FilterShape>;
    static constexpr int kPoints = 512;                    // evenly spaced by octave from 20 Hz to 20 kHz: about 51 to the octave
    static constexpr float kLowest = -48, kHighest = 24;   // dB
    static float hz (float point) noexcept    { return 20.0f * std::pow (1000.0f, point / (float) (kPoints - 1)); }
    static float point (float hz) noexcept    { return (float) (kPoints - 1) * std::log (juce::jmax (1.0e-3f, hz) / 20.0f) / std::log (1000.0f); }

    juce::String name, source;                             // source: the file it was taken from, for information only
    std::vector<float> db;                                 // kPoints of them
    float at (float point) const noexcept;                 // held at both ends

    explicit FilterShape (juce::String n = "Flat") : name (std::move (n)), db ((size_t) kPoints, 0.0f) {}
    bool operator== (const FilterShape& o) const { return name == o.name && db == o.db; }
    void tidy();                                           // into range, and onto the steps in which it is stored: what is saved is exactly what was heard
    juce::String toString() const;
    static bool fromString (const juce::String&, FilterShape&);

    // The long-term spectrum of a recording. Measured against pink noise, whose energy is even across the octaves, so that a full
    // mix gives a balanced filter rather than a dark one, and set so that such a sound keeps its loudness.
    static juce::Result analyse (const juce::AudioBuffer<float>&, double rate, FilterShape&);

    // Edits for the drawing board
    FilterShape smoothed (float octaves) const;
    FilterShape levelled() const;                          // takes the overall slope out
    FilterShape inverted() const;
    void keepLoudness();                                   // moves the curve so that pink noise comes out as loud as it went in

    static juce::StringArray builtins();
    static Ptr builtin (const juce::String&);              // null if there is none of that name
};
} // namespace ht
