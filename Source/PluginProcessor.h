// Host-facing class: parameters, state, undo, MIDI learn, and the audio graph
//   MIDI -> Sequencer -> Engine (oversampled) -> HalfBand -> EngineCore -> FxChain -> output
// EngineCore can also sit after the effects.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "Prefs.h"
#include "dsp/Core.h"
#include "dsp/Effects.h"
#include "dsp/Engine.h"
#include "dsp/LfoShape.h"
#include "dsp/Sequencer.h"

namespace ht
{
// What a preset covers. Patch is the whole sound and Seq is the whole sequencer: they never
// overlap, so changing one cannot disturb the other. Session is everything, for the host's
// project file. FxUnit covers one effect, chosen by its prefix. When it is not in its home unit, the unit's number
// follows after an @, as in "fx_dly_@0". Core is Engine Core.
// Sampler is the sampler with its samples. Shape is one drawn LFO shape; the unit is the number of the LFO, "1" to "3".
// The layout of what is saved, in projects and presets. 1: up to version 11 of the synth. 2: effects units with twenty controls, .hrt files
constexpr int kStateVersion = 2;
enum class Kind { Patch, Osc, FxChainKind, Seq, FxUnit, Session, Core, Sampler, Shape };

// Where the pattern in the sequencer comes from. A sequence saved with a sound belongs to it: loading the sound brings it,
// and leaving the sound for one without a sequence clears it. Any other pattern is a working pattern and stays while sounds change.
enum class SequenceFrom { nowhere, library, sound };
struct SequenceState
{
    juce::String name; SequenceFrom from = SequenceFrom::nowhere;      // of the pattern preset or the sound it was loaded from or saved to
    bool owned = false;                                                // does the present sound have a saved sequence of its own?
    Pattern::Values clean {}; std::vector<float> cleanSettings;        // to see whether it has been edited since
};

struct FactoryTables { std::vector<Wavetable::Ptr> tables = makeFactoryTables(); };

struct Snapshot
{
    std::vector<float> params;
    Pattern::Values pattern;
    FxOrder order;
    Wavetable::Ptr user[2];
    juce::String userName[2], presetName;
    LfoShape shapes[3];
    SampleSet::Ptr samples;
    SequenceState sequence;
    bool soundOnly = false;             // taken before a sound change: going back leaves the sequencer alone
};

class Processor : public juce::AudioProcessor,
                  private juce::AudioProcessorListener,
                  private juce::Timer
{
public:
    Processor();
    ~Processor() override;

    // --- juce::AudioProcessor ---
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                       { return true; }
    const juce::String getName() const override           { return JucePlugin_Name; }
    bool acceptsMidi() const override                     { return true; }
    bool supportsMPE() const override                     { return prefs->mpe.load() != 0; }
    bool producesMidi() const override                    { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override                         { return 1; }
    int getCurrentProgram() override                      { return 0; }
    void setCurrentProgram (int) override                 {}
    const juce::String getProgramName (int) override      { return presetName; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- Parameters ---
    struct UnitNames;                                     // gives the general controls names and texts that suit the effect in the unit
    std::shared_ptr<UnitNames> names;                     // must come before the parameters, which hold on to it
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* routeParams[kNumMatrix][5] {};    // src, via, dst, pol, amt; read many times a second by the UI
    float value (const juce::String& id) const            { return apvts.getRawParameterValue (id)->load(); }
    void setValue (const juce::String& id, float realValue);
    Patch currentPatch() const;                           // unsmoothed copy for the UI and MIDI export
    static bool inScope (Kind, const juce::String& id, const juce::String& unitPrefix = {});

    // --- Pattern, effect order and wavetables (message thread) ---
    Pattern pattern;
    const SequenceState& sequenceState() const            { return sequence; }
    bool sequenceModified() const;                        // edited since it was loaded or saved
    bool sequenceEmpty() const;
    void markSequenceClean (const juce::String& name, SequenceFrom);
    void setSequenceOwned (bool b)                        { sequence.owned = b; }
    void clearSequence();
    int patternLoads = 0;                                 // counts patterns that were loaded, as opposed to edited, undone or redone
    void renameSequence (const juce::String& n)           { sequence.name = n; }
    void audition (int note, float vel);                  // sounds one note until endAudition(), beside whatever plays
    void endAudition();
    FxOrder getFxOrder() const;
    void setFxOrder (const FxOrder&);

    // --- The effects rack (message thread). `unit` counts from 0 and is named by its home effect; `control` indexes FxType::controls
    int fxIn (int unit) const;                            // FxId, or fxEmpty
    void setFx (int unit, int fxId);                      // one undo step. Settings are remembered per unit and effect, so changing back restores them
    void setDistortionType (int unit, int type);          // also gives the type's own controls their defaults
    void setCompressorMode (int unit, int mode);          // CompMode
    juce::String destName (int dest) const;               // of a target of the router, as it is at the moment: "EQ low", "Reverb mix (C)"
    juce::String fxId (int unit, int control) const;      // parameter that currently holds this control
    juce::String fxOnId (int unit) const;
    juce::String fxPresetUnit (int unit) const;           // for Kind::FxUnit
    float fxValue (int unit, int control) const;          // in real units
    void setFxValue (int unit, int control, float real);

    // --- Tuning: belongs to the project
    struct Tuning { double a4 = 440; juce::String name; std::vector<double> cents; };        // cents: steps of the scale above its root, the last is the octave. Empty: 12 equal steps
    Tuning tuning;
    void setTuning (const Tuning&, bool asDefault = false);
    static juce::Result readScala (const juce::String& text, Tuning&);

    // --- What Init and new instances start from
    static juce::File defaultPatchFile (bool toWrite = false);
    juce::Result saveDefaultPatch();
    bool modified() const;                                // has the sound changed since it was loaded or saved?
    void markClean();
    Wavetable::Ptr tableFor (int osc) const;              // what the oscillator currently plays
    void setUserTable (int osc, Wavetable::Ptr, const juce::String& name);
    juce::String tableName (int osc) const;
    Wavetable::Ptr userTable (int osc) const              { return user[osc]; }

    // --- Drawn LFO shapes and samples (message thread). Neither counts as an undo step by itself: call beginEdit() first
    const LfoShape& shape (int lfo) const                 { return shapes[(size_t) lfo]; }
    void setShape (int lfo, LfoShape);                    // heard at once if the LFO is set to Drawn
    const float* shapeTable (int lfo) const               { return shapeTables[(size_t) lfo]->data(); }
    SampleSet::Ptr sampleSet() const                      { return samples; }
    void setSampleSet (SampleSet::Ptr);                   // null: no samples
    const SampleView& sampleView() const                  { return engine.sampleView; }
    float lfoPhase (int lfo) const                        { return engine.lfoAt[(size_t) lfo].load (std::memory_order_relaxed); }
    float envelopeLevel (int env) const                   { return engine.envLevel[(size_t) env].load (std::memory_order_relaxed); }
    int envelopeStage (int env) const                     { return engine.envStage[(size_t) env].load (std::memory_order_relaxed); }        // Envelope::Stage
    float sourceLevel (int source) const                  { return engine.sourceLevel[(size_t) source].load (std::memory_order_relaxed); }   // 0, 1: oscillators, 2: sampler
    int linkedSamples() const                             { return linkedInProject.load(); }        // how many samples the last saved project only points to

    // --- State shared by sessions and presets ---
    juce::ValueTree saveTree (Kind, const juce::String& unitPrefix = {}) const;
    void loadTree (const juce::ValueTree&, Kind, const juce::String& unitPrefix = {});
    juce::String presetName { "Init" };
    void initialise (Kind, const juce::String& unitPrefix = {});
    void randomise (Kind);

    // --- Undo ---
    void beginEdit (bool soundOnly = false);              // call before any change that should be undoable
    bool undo();
    bool redo();
    bool canUndo() const                                  { return ! undoStack.empty(); }
    bool canRedo() const                                  { return ! redoStack.empty(); }

    // --- MIDI learn ---
    void startLearn (const juce::String& id);
    void clearLearn (const juce::String& id);
    int learnedCC (const juce::String& id) const;
    void clearAllLearned() { for (auto& c : ccMap) c = -1; }
    bool isLearning (const juce::String& id) const;

    // --- Intro sound ---
    void playIntroSound();
    void stopIntroSound()                                 { introStop = true; }

    // --- For the UI ---
    juce::MidiKeyboardState keyboard;
    // The on-screen wheels. The newest position waits until the audio thread takes it, so letting go is never lost, even after a dropout.
    void movePitchWheel (int value)                       { wheelBend.store (juce::jlimit (0, 16383, value)); }
    void moveModWheel (int value)                         { wheelMod.store (juce::jlimit (0, 127, value)); }
    float liveMod (int dest) const                        { return engine.liveMod (dest); }
    float liveSource (int source) const                   { return engine.liveSource (source); }
    int activeVoices() const                              { return engine.activeVoices(); }
    float bendRange (bool up) const                       { const float d = value ("bend_down"); return up || d < -0.5f ? value ("bend") : d; }        // in semitones
    float pitchBend() const                               { const int v = wheelBend.load(); return v >= 0 ? (float) (v - 8192) / 8192.0f : engine.pitchBend(); }        // -1..1: a move still on its way counts
    int currentStep() const                               { return sequencer.currentStep(); }
    float gainReduction (int unit) const                  { return fx.gainReduction (unit); }
    float bandGain (int unit, int band) const             { return fx.bandGain (unit, band); }       // in dB, up or down
    const EngineCore& engineCore() const                  { return core; }
    double cpuLoad() const                                { return loadMeter.getLoadAsProportion(); }
    double hostBpm() const                                { return bpmForUi.load(); }
    void readScope (float* dest, int num) const;
    std::atomic<float> peak { 0 };
    juce::Array<int> lastHeldNotes() const;
    juce::PropertiesFile& settings()                      { return *prefs->file; }
    juce::SharedResourcePointer<Prefs> prefs;

private:
    struct Bind { std::atomic<float>* source; float* target; bool smooth, early; };       // early: needed when a note starts, so it cannot wait for the first chunk after a jump

    juce::SharedResourcePointer<FactoryTables> factory;

    // Audio side
    Patch smoothed;
    std::vector<Bind> binds;
    Engine engine { *prefs };
    EngineCore core;
    float glideStep = 1;
    bool transportWasRunning = false;
    FxChain fx;
    Sequencer sequencer;
    HalfBand half4, half2;
    std::array<std::atomic<int>, kNumFx> order;
    juce::MidiBuffer sequenced, received;
    std::atomic<int> wheelBend { -1 }, wheelMod { -1 };   // -1: nothing new
    double freePpq = 0;
    bool snap = true;
    std::atomic<bool> soundChanged { false };             // set around a change of patch; the audio thread answers with a short dip
    float dip = 1;
    int dipHold = 0;
    int lastOversampling = 0;
    std::atomic<double> bpmForUi { 140 };
    juce::AudioProcessLoadMeasurer loadMeter;

    juce::SpinLock tableLock;                             // held only to swap pointers
    Wavetable::Ptr pending[2], playing[2];
    std::vector<Wavetable::Ptr> tablePool;                // keeps tables alive so the audio thread never frees one
    Wavetable::Ptr user[2];
    juce::String userName[2];
    std::array<LfoShape, 3> shapes, cleanShapes;
    std::array<LfoShape::TablePtr, 3> shapeTables, shapesPending, shapesPlaying;
    std::vector<LfoShape::TablePtr> shapePool;
    SampleSet::Ptr samples, samplesPending, samplesPlaying, cleanSamples;
    mutable std::atomic<int> linkedInProject { 0 };
    std::vector<SampleSet::Ptr> samplePool;               // as with the tables: the audio thread never holds the last reference

    juce::SpinLock introLock;
    std::shared_ptr<juce::AudioBuffer<float>> introSound;
    double introRate = 0;
    int introPos = -1;
    float introGain = 1;
    std::atomic<bool> introStop { false };

    static constexpr int kScope = 4096;
    std::array<std::atomic<float>, kScope> scope;
    std::atomic<int> scopePos { 0 };

    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learning { -1 };

    std::vector<Snapshot> undoStack, redoStack;
    std::atomic<bool> restoring { false };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<UnitNames>&);
    std::array<std::atomic<float>*, kNumFx> unitType {};
    std::map<std::pair<int, int>, std::array<float, kFxControls>> fxMemory;       // (unit, effect) -> controls 0..1
    juce::CriticalSection unitLock;
    void refreshUnits();
    std::vector<float> clean;
    SequenceState sequence;
    std::vector<float> sequenceSettings() const;
    std::atomic<int> auditionWanted { 0 }, auditionEnded { 0 }; int auditionSerial = 0;        // serial, note and velocity in one number
    int auditionSeen = 0; double auditionAge = 0; bool auditionOn = false;                     // the audio thread's side
    void playAudition (int numSamples);
    void applyTuning();
    const juce::MidiBuffer& filterMidi (const juce::MidiBuffer&);
    void randomiseEffect (int unit);
    void updatePatch (int numSamples);
    void renderChunk (float* l, float* r, int n, double bpm, double ppq, bool isPlaying);
    void mixIntro (juce::AudioBuffer<float>&, bool transportRunning);
    void handleLearn (const juce::MidiBuffer&);
    void refreshTables();
    Snapshot capture (bool soundOnly) const;
    void restore (const Snapshot&);
    int paramIndex (const juce::String& id) const;

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override;
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override;
    int routeEndedBy (int parameter) const;               // the route whose source or target this parameter is, or -1
    bool routeWasActive = false;
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace ht
