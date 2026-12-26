// Polyphonic synth engine. Runs at the (possibly oversampled) engine rate.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "../Params.h"
#include "../Prefs.h"
#include "Primitives.h"
#include "Wavetable.h"

namespace ht
{
constexpr int kMaxVoices = 32, kMaxUnison = 16, kControl = 16, kNumSources = 19;
constexpr int kStepModCC = 119;   // internal message that carries the sequencer's per-step modulation

struct Voice
{
    bool active = false, gate = false, sustained = false;
    int note = 60, channel = 1;
    float slide = 1, noiseRight = 0;      // slide: stretches the glide time; see glide_type
    float vel = 1, pitch = 60, random = 0;
    juce::uint64 age = 0;
    Envelope env[3];
    double lfoCycles[3] = {};
    float lfoTime = 0, master = 0, subPhase = 0, noiseState = 0;
    float phase[2][kMaxUnison] = {}, drift[2] = {};
    float gain[5] = { 0, 0, 0, 0, -1 };   // osc1, osc2, sub, noise, amp (ramped); amp < 0 marks a new voice
    float syncDelay[2] = {};              // one-sample delay used by the hard-sync polyBLEP
    Filter filter[2];
};

class Engine
{
public:
    explicit Engine (const Prefs& p) : prefs (p) {}
    void setSampleRate (double newRate) { sr = (float) newRate; }
    void silence()                      { allOff (true); }
    void letGo()                        { allOff (false); }
    float soundingPitch() const         { return sounding; }        // of the newest note, with glide, bend and vibrato; stays after the note ends
    std::array<std::atomic<float>, 128> tuning {};                  // semitones added to each key: concert pitch and scale
    void reset();
    void handleMidi (const juce::MidiMessage&, const Patch&);
    void fitVoices (const Patch&);        // after a change of patch: held notes beyond the new voice limit stop, newest first to stay
    void render (float* left, float* right, int numSamples, const Patch&,
                 const Wavetable& t1, const Wavetable& t2, double bpm, double ppq, bool playing);

    float liveMod (int dest) const { return live[(size_t) dest].load (std::memory_order_relaxed); }
    float liveSource (int source) const { return liveSrc[(size_t) source].load (std::memory_order_relaxed); }
    int activeVoices() const       { return voiceCount.load(); }
    float pitchBend() const        { return bendForUi.load (std::memory_order_relaxed); }        // -1..1

private:
    const Prefs& prefs;
    float sr = 44100, sounding = 60;
    std::array<float, 17> chanBend {}, chanPress {}, chanSlide {};      // MPE: by MIDI channel
    double vibrato = 0;
    float tuned (float pitch) const;
    int preferred (const Patch&) const;                             // of the keys held in mono, the one that sounds
    int limitFor (const Patch&) const;
    std::array<Voice, kMaxVoices> voices;
    std::array<int, 128> held {};
    int numHeld = 0, lastNote = -1;
    juce::uint64 clock = 0;
    float modWheel = 0, bend = 0, pressure = 0, seqMod = 0;
    bool pedal = false;
    double freeCycles[3] = {};
    std::array<std::atomic<float>, kNumDests> live {};
    std::array<std::atomic<float>, kNumSources> liveSrc {};
    std::atomic<int> voiceCount { 0 };
    std::atomic<float> bendForUi { 0 };
    juce::Random rng { 0x5eed };

    void noteOn (int note, float vel, const Patch&, int channel);
    void noteOff (int note, const Patch&, int channel);
    void startVoice (Voice&, int note, float vel, float fromPitch, const Patch&);
    void release (Voice&);
    void allOff (bool kill);
    void computeMods (const Voice*, const Patch&, float* dest, float* sources = nullptr) const;
    void renderVoice (Voice&, float* left, float* right, int n, const Patch&,
                      const Wavetable&, const Wavetable&, double bpm);
};
} // namespace ht
