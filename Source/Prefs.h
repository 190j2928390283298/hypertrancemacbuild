// Preferences: how the plugin behaves for this person, on this computer. Not part of a sound. One copy is shared by
// every open instance, so a change in the settings window reaches all of them at once.
// The audio thread reads the atomics. Everything is kept in settings.xml.
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>

namespace ht
{
struct Prefs
{
    Prefs();
    std::unique_ptr<juce::PropertiesFile> file;

    struct Item { const char* key; int def; std::atomic<int>* value; };
    int get (const char* key) const;
    void set (const char* key, int value);                // applies and saves
    void resetAll();                                      // every item in the table goes back to its default
    void reload();                                        // reads the file again

    // Audio
    std::atomic<int> draft1 { 0 }, draft2 { 0 }, unisonLimit { 16 }, voiceLimit { 32 }, tail { 0 }, fxOver { 3 }, coreDouble { 1 }, exportBest { 0 };
    std::atomic<int> embed { 0 };                         // samples in projects: 0 up to 24 MB, 1 always, 2 only their file names
    std::atomic<int> transportStop { 0 };                 // 0 notes ring on, 1 release them, 2 silence everything
    // MIDI
    std::atomic<int> channel { 0 }, velocity { 1 }, pedal { 1 }, wheelVibrato { 0 }, mpe { 0 }, mpeBend { 48 };
    // Screen
    std::atomic<int> tooltips { 1 }, tooltipDelay { 1 }, readouts { 0 }, doubleClick { 0 }, wheel { 1 }, dragSpeed { 1 }, confirmLoad { 0 }, waveView { 0 }, waveDetail { 1 };
    std::atomic<int> animation { 0 }, coreFrames { 2 }, seqHear { 1 }, bendLock { 0 }, startTab { 0 }, showFooter { 1 }, rememberSize { 1 }, typeOctave { 6 }, keyVelocity { 0 };
    std::atomic<int> modView { 0 };                       // modulation on the knobs: 0 strong, 1 discreet
    std::atomic<int> changes { 0 };                       // counts up with every change, so windows can notice

    static float shapeVelocity (float v, int curve) { switch (curve) { case 0: return std::pow (v, 0.6f); case 2: return std::pow (v, 1.7f); case 3: return 1.0f; default: return v; } }
private:
    std::vector<Item> items;
};
} // namespace ht
