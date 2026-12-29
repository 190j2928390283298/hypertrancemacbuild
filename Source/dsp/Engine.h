// Polyphonic synth engine. Runs at the (possibly oversampled) engine rate.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "../Params.h"
#include "../Prefs.h"
#include "Primitives.h"
#include "Sampler.h"
#include "Wavetable.h"

namespace ht
{
constexpr int kMaxVoices = 32, kMaxUnison = 16, kControl = 16, kNumSources = 19;
constexpr int kStepModCC = 119;   // internal message that carries the sequencer's per-step modulation

struct Voice
{
    bool active = false, gate = false, sustained = false;
    int note = 60, channel = 1;
    float cut = 0;                        // above 0: being cut off, with this many samples to go
    float slide = 1, noiseRight = 0;      // slide: stretches the glide time; see glide_type
    float vel = 1, pitch = 60, random = 0;
    juce::uint64 age = 0;
    Envelope env[3];
    double lfoCycles[3] = {};
    float lfoTime = 0, master = 0, subPhase = 0, noiseState = 0;
    float phase[2][kMaxUnison] = {}, drift[2] = {};
    float direct[5] = { -1, 0, 0, 0, 0 }; // osc1, osc2, sub, noise, sampler: 0 on the way through Core and the effects, 1 straight to the output. The first below 0: a new voice
    int directRest = 0;                   // for how long the filters below still ring after the last source has gone back
    Filter directFilter[2];               // for what goes straight out, when something else goes through the effects
    float gain[5] = { 0, 0, 0, 0, -1 };   // osc1, osc2, sub, noise, amp (ramped); amp < 0 marks a new voice
    float syncDelay[2] = {};              // one-sample delay used by the hard-sync polyBLEP
    Filter filter[2];
    SampleVoice smp;
    Filter smpFilter[2];
    Envelope smpEnv;                      // the sampler's own, when it has one
    float smpGain[4] = { 0, 0, 0, -1 };   // level, left, right, amp (ramped); amp < 0 marks a new note
};

class Engine
{
public:
    explicit Engine (const Prefs& p) : prefs (p) {}
    void setSampleRate (double newRate) { sr = (float) newRate; }
    void silence()                      { allOff (true); }
    void letGo()                        { allOff (false); for (auto& v : voices) v.smp.stop(); }
    float soundingPitch() const         { return sounding; }        // of the newest note, with glide, bend and vibrato; stays after the note ends
    std::array<std::atomic<float>, 128> tuning {};                  // semitones added to each key: concert pitch and scale
    void reset();
    // Both stay valid while a block is being rendered; the processor keeps them alive
    std::array<const float*, 3> drawn {};                           // tables of the drawn LFO shapes
    SampleSet::Ptr samples;
    void handleMidi (const juce::MidiMessage&, const Patch&);
    // One note beside everything else, to hear a note of the pattern: takes no key and no voice away from what is playing, in mono too
    void audition (int note, float vel, const Patch&);
    void endAudition();
    void fitVoices (const Patch&);        // after a change of patch: held notes beyond the new voice limit stop, newest first to stay
    // `straight`: two more channels for the sources that go straight to the output. Returns true if anything was added to them
    bool render (float* left, float* right, float* const* straight, int numSamples, const Patch&,
                 const Wavetable& t1, const Wavetable& t2, double bpm, double ppq, bool playing);

    float liveMod (int dest) const { return live[(size_t) dest].load (std::memory_order_relaxed); }
    float liveSource (int source) const { return liveSrc[(size_t) source].load (std::memory_order_relaxed); }
    int activeVoices() const       { return voiceCount.load(); }
    // For the displays, all of the newest note
    std::array<std::atomic<float>, 3> lfoAt {};                      // place in the shape, 0..1
    std::array<std::atomic<float>, 4> envLevel {};                   // the fourth is the sampler's
    std::array<std::atomic<int>, 4> envStage {};
    std::array<std::atomic<float>, 3> sourceLevel {};                // what oscillator 1, oscillator 2 and the sampler put out, all notes together
    SampleView sampleView;
    float pitchBend() const        { return bendForUi.load (std::memory_order_relaxed); }        // -1..1

private:
    const Prefs& prefs;
    float sr = 44100, sounding = 60;
    std::array<float, 17> chanBend {}, chanPress {}, chanSlide {};      // MPE: by MIDI channel
    double vibrato = 0;
    float bendIn (const Patch& p) const { return bend * (bend < 0 && p.bendDown > -0.5f ? p.bendDown : p.bend); }        // in semitones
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
    juce::Random rng { 0x5eed }, smpRng { 0x9a9a };                 // the sampler has its own, so that it changes nothing for the oscillators
    int smpTurn = 0, grainsNow = 0, grainsLast = 0;
    float loudest[3] = {};

    void noteOn (int note, float vel, const Patch&, int channel);
    void noteOff (int note, const Patch&, int channel);
    void startVoice (Voice&, int note, float vel, float fromPitch, const Patch&);
    void release (Voice&);
    void startSamples (Voice&, const Patch&);
    static constexpr float kCutSeconds = 0.003f;
    static SampleVoice::Moves smpMoves (const float* mod);
    void allOff (bool kill);
    void computeMods (const Voice*, const Patch&, float* dest, float* sources = nullptr) const;
    bool straightUsed = false;
    void renderVoice (Voice&, float* left, float* right, float* straightL, float* straightR, int n, const Patch&,
                      const Wavetable&, const Wavetable&, double bpm);
};
} // namespace ht
