// The sampler: samples, how they are spread over the keyboard, and one voice that plays them.
//   SampleData   one recording, kept at several bandwidths so that it can be played high without aliasing
//   Zone         a recording and the keys and velocities it answers to
//   SampleSet    all zones. Never changes once it is in use: an edit makes a new set and the audio thread takes it over
//   SampleVoice  playback, looping and grains for one note, with its own unison
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "../Params.h"

namespace ht
{
class SampleData
{
public:
    using Ptr = std::shared_ptr<const SampleData>;
    static constexpr int kPad = 4, kPeaks = 2048;
    static Ptr create (const juce::AudioBuffer<float>&, double rate, const juce::String& name, const juce::String& path = {}, int bits = 16);

    juce::String name, path;                              // path: the file it came from, or "builtin:..." for the ones made by the synth
    double rate = 44100;
    int frames = 0, channels = 1, bits = 16;              // bits: how finely it is stored in a project
    std::vector<std::pair<float, float>> peaks;           // lowest and highest value in each of kPeaks parts, for drawing
    size_t bytes() const;
    int levels() const { return (int) level[0].size(); }
    const float* data (int channel, int lv) const { return level[(size_t) juce::jmin (channel, channels - 1)][(size_t) lv].data() + kPad; }
    int size (int lv) const { return (int) level[0][(size_t) lv].size() - 2 * kPad; }
private:
    std::array<std::vector<std::vector<float>>, 2> level;         // [channel][octave]; octave 1 holds half as many frames, and so on
};

struct Zone
{
    SampleData::Ptr sample;                               // null: the file is missing. The zone stays, so that it can be found again
    juce::String name, path;
    int lo = 0, hi = 127, root = 60, velLo = 1, velHi = 127;
    float gain = 0, tune = 0, pan = 0;                    // dB, cents, -1..1
    bool own = false;                                     // uses its own start, end and loop in place of the sampler's knobs
    float start = 0, end = 1, loopA = 0, loopB = 1;       // parts of the recording, 0..1
    bool holds (int note, int vel) const { return sample != nullptr && note >= lo && note <= hi && vel >= velLo && vel <= velHi; }
};
struct SampleSet
{
    using Ptr = std::shared_ptr<const SampleSet>;
    std::vector<Zone> zones; juce::String name;
    juce::String builtin;                                 // one of the sets made by the synth, unchanged: a project only has to store its name
};

constexpr int kSmpUnison = 8, kSmpLayers = 4, kSmpGrains = 64, kGrainLimit = 320;        // kGrainLimit: for all voices together
enum SampleMode { smpOnce, smpLoop, smpGrains };

// What the display shows of the newest note. Written by the audio thread.
struct SampleView
{
    static constexpr int kHeads = 32;
    std::array<std::atomic<float>, kHeads> place {}, light {};        // where in the recording (0..1), and how loud (0..1)
    std::atomic<int> count { 0 }, zone { -1 };
    std::atomic<float> scan { 0 };                                     // where the grains are being taken from
};

class SampleVoice
{
public:
    struct Moves { float pitch = 0, place = 0, size = 0, density = 0, spray = 0, grainPitch = 0, detune = 0, spread = 0, speed = 0; };       // modulation, 1 = full travel (pitch in semitones)

    void start (const SampleSet::Ptr&, int note, float vel, const Patch::Smp&, const Moves&, juce::Random&, int turn);
    void letGo()             { released = true; }
    void stop()              { stopping = true; }          // fades out in a few milliseconds
    bool busy() const        { return numLayers > 0; }
    void clear()             { numLayers = 0; set.reset(); }
    int activeGrains() const { return grainsOn; }
    double secondsLeft() const { return remains; }         // until the last playhead reaches the end; without playheads, or in a loop, far away
    // note: the pitch to play in semitones, before the zone's own tuning. key: the part of it that Key tracking applies to
    // Adds nothing: writes n samples to l and r.
    void render (float* l, float* r, int n, const Patch::Smp&, const Moves&, float note, float key, double engineRate, double bpm, juce::Random&, int grainsElsewhere);
    void show (SampleView&, bool backwards) const;

private:
    struct Head  { double pos = 0; float in = 1; signed char dir = 1; bool done = true; float amp = 0; };
    struct Layer { const Zone* zone = nullptr; int index = 0; Head head[kSmpUnison]; };
    struct Grain { double pos = 0; float inc = 0, phase = 1, step = 0, l = 0, r = 0; juce::uint8 layer = 0, level = 0; };
    struct Region { double s, e, a, b; };
    SampleSet::Ptr set;                                    // keeps the zones alive; the last reference is never dropped here
    Layer layer[kSmpLayers]; int numLayers = 0;
    float offset[kSmpUnison] = {};                         // each unison voice's own random pitch, -1..1
    bool released = false, stopping = false;
    float fade = 1, lastL = 0, lastR = 0, restL = 0, restR = 0;       // rest: what a note that was cut off leaves behind, falling to 0
    Grain grain[kSmpGrains]; int grainsOn = 0, nextLayer = 0;
    double wait[kSmpUnison] = {}, scan = 0;                 // scan in seconds of the recording
    float shownScan = 0;
    double remains = 1.0e9;

    static Region region (const Zone&, const Patch::Smp&);
    void playHeads (float* l, float* r, int n, const Patch::Smp&, const float* inc, const float* gl, const float* gr, int uni, float zoneL, float zoneR, Layer&, double engineRate);
    void playGrains (float* l, float* r, int n, const Patch::Smp&, const Moves&, const float* semis, const float* gl, const float* gr, int uni, float note, float key, double engineRate, double bpm, juce::Random&, int elsewhere);
};
} // namespace ht
