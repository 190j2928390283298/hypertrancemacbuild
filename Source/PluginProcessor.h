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
#include "dsp/Sequencer.h"

namespace ht
{
// What a preset covers. Patch is the whole sound and Seq is the whole sequencer: they never
// overlap, so changing one cannot disturb the other. Session is everything, for the host's
// project file. FxUnit covers one effect, chosen by its prefix. When it is not in its home unit, the unit's number
// follows after an @, as in "fx_dly_@0". Core is Engine Core.
enum class Kind { Patch, Osc, FxChainKind, Seq, FxUnit, Session, Core };

struct FactoryTables { std::vector<Wavetable::Ptr> tables = makeFactoryTables(); };

struct Snapshot
{
    std::vector<float> params;
    Pattern::Values pattern;
    FxOrder order;
    Wavetable::Ptr user[2];
    juce::String userName[2], presetName;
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
    double getTailLengthSeconds() const override          { return 6.0; }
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
    FxOrder getFxOrder() const;
    void setFxOrder (const FxOrder&);

    // --- The effects rack (message thread). `unit` counts from 0 and is named by its home effect; `control` indexes FxType::controls
    int fxIn (int unit) const;                            // FxId, or fxEmpty
    void setFx (int unit, int fxId);                      // one undo step. Settings are remembered per unit and effect, so changing back restores them
    void setDistortionType (int unit, int type);          // also gives the type's own controls their defaults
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
    static juce::File defaultPatchFile();
    juce::Result saveDefaultPatch();
    bool modified() const;                                // has the sound changed since it was loaded or saved?
    void markClean();
    Wavetable::Ptr tableFor (int osc) const;              // what the oscillator currently plays
    void setUserTable (int osc, Wavetable::Ptr, const juce::String& name);
    juce::String tableName (int osc) const;
    Wavetable::Ptr userTable (int osc) const              { return user[osc]; }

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
    float pitchBend() const                               { const int v = wheelBend.load(); return v >= 0 ? (float) (v - 8192) / 8192.0f : engine.pitchBend(); }        // -1..1: a move still on its way counts
    int currentStep() const                               { return sequencer.currentStep(); }
    float gainReduction (int unit) const                  { return fx.gainReduction (unit); }
    const EngineCore& engineCore() const                  { return core; }
    double cpuLoad() const                                { return loadMeter.getLoadAsProportion(); }
    double hostBpm() const                                { return bpmForUi.load(); }
    void readScope (float* dest, int num) const;
    std::atomic<float> peak { 0 };
    juce::Array<int> lastHeldNotes() const;
    juce::PropertiesFile& settings()                      { return *prefs->file; }
    juce::SharedResourcePointer<Prefs> prefs;

private:
    struct Bind { std::atomic<float>* source; float* target; bool smooth; };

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
