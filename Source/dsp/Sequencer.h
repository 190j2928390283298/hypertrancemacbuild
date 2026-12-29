// Step sequencer and arpeggiator. Consumes held notes, produces note events with
// sample-accurate offsets, locked to the host's position when it is playing.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "../Params.h"

namespace ht
{
constexpr int kMaxSteps = 64, kNoteLow = -32, kNoteHigh = 31, kNoteRows = kNoteHigh - kNoteLow + 1;        // 64 steps, and 64 pitches around the key that is held
enum Lane { laneOn, laneNote, laneVel, laneGate, laneProb, laneRatchet, laneMod, kNumLanes };

struct LaneInfo { const char* id; const char* name; float min, max, def; bool whole; };
inline const LaneInfo& laneInfo (int lane)
{
    static const LaneInfo info[kNumLanes] = {
        { "on", "On", 0, 1, 0, true },            { "note", "Pitch", kNoteLow, kNoteHigh, 0, true },
        { "vel", "Velocity", 0, 1, 0.8f, false }, { "gate", "Gate", 0.05f, kMaxSteps, 0.5f, false },
        { "prob", "Chance", 0, 1, 1, false },     { "ratchet", "Ratchet", 1, 8, 1, true },
        { "mod", "Step mod", -1, 1, 0, false } };
    return info[lane];
}

// Written by the UI, read by the audio thread; every cell is an independent atomic.
struct Pattern
{
    std::atomic<float> cell[kNumLanes][kMaxSteps];
    using Values = std::array<std::array<float, kMaxSteps>, kNumLanes>;

    Pattern() { clear(); }
    float get (int lane, int step) const { return cell[lane][step].load (std::memory_order_relaxed); }
    static float fit (int lane, float v) { const auto& i = laneInfo (lane); v = juce::jlimit (i.min, i.max, v); return i.whole ? std::round (v) : v; }      // what a value becomes when it is stored
    void set (int lane, int step, float v) { cell[lane][step].store (fit (lane, v), std::memory_order_relaxed); }
    void clear() { for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) set (l, s, laneInfo (l).def); }
    Values values() const { Values v; for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) v[(size_t) l][(size_t) s] = get (l, s); return v; }
    void assign (const Values& v) { for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) set (l, s, v[(size_t) l][(size_t) s]); }
};

int quantiseToScale (int note, int key, int scale);

struct SongLoop { double from = 0, to = 0; };             // the part of the song the host repeats, in beats. Empty if it does not, or does not say

class Sequencer
{
public:
    enum Mode { Off, Steps, Arp };

    using Loop = SongLoop;
    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset();
    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples,
                  double bpm, double ppq, bool playing, const Patch&, const Pattern&, Loop loop = {});

    int currentStep() const { return uiStep.load (std::memory_order_relaxed); }

    // Renders the pattern offline with this same code, so the file matches what is heard.
    static juce::MidiFile exportMidi (const Patch&, const Pattern&, const juce::Array<int>& heldNotes, double bpm);
    static double stepBeats (int rate);

private:
    struct Event { double wait; int note; float vel; bool on; };
    struct Key { int note; float vel; bool down; };

    // beat: where in the pattern this moment is. origin: song position where the pattern last began. sinceRestart, sinceStep: samples.
    // done: steps up to here have had their turn. The next stretch goes on from there, so whatever the host's position does in
    // its last decimals, each step gets exactly one turn. expected: the song position the next block should begin at.
    double sr = 44100, beat = 0, origin = 0, done = -1.0e9, expected = 0, sinceRestart = 1.0e9, sinceStep = 1.0e9; juce::int64 lastStep = -1; bool running = false; double limit = 1.0e18, edge = 0.5;        // limit: where a repeat ends. The step there is the first one of the next round. edge: how many samples before the end of a stretch a step is left to the next one
    int mode = Off;
    std::array<Event, 2048> events {};                     // room for every key of a full keyboard chord with all its repeats
    int numEvents = 0;
    std::array<Key, 64> keys {};
    int numKeys = 0, arpIndex = 0;
    juce::Random rng { 77 };
    std::atomic<int> uiStep { -1 };

    void advance (juce::MidiBuffer& out, int from, int to, double bpm, const Patch&, const Pattern&);
    void trigger (juce::MidiBuffer& out, juce::int64 k, int offset, double samplesPerBeat, const Patch&, const Pattern&, int onlyKey = -1);        // onlyKey: a key that joins a step already begun
    void releaseAll (juce::MidiBuffer& out, int offset);  // ends what sounds and forgets what was still to come
    void schedule (double wait, int note, float vel, double length);
    void emitDue (juce::MidiBuffer& out, int from, int to);
    static double stepStart (juce::int64 k, double len, float swing) { return (double) k * len + ((k & 1) ? swing * 0.5 * len : 0.0); }
};
} // namespace ht
