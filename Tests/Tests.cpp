// Console test runner.
//   HypertranceTests                 run every check (exit code 1 on failure)
//   HypertranceTests --levels        print loudness for each factory patch
//   HypertranceTests --bank <dir> [category]   render each factory patch to its own WAV
//   HypertranceTests --demos <dir>   render two short pieces made from factory sounds and patterns
//   HypertranceTests --shots <dir>    render each screen to PNG
//   HypertranceTests --paint [parts] print how long each page takes to draw, or its slowest parts
//   HypertranceTests --intro <dir> <fps>   render the intro frames to PNG
//   HypertranceTests --use           only the tests of the host's keyboard, the bend readout and the matrix list
//   HypertranceTests --matrix <dir>  render a patching session on the Matrix page to PNG and WAV
//   HypertranceTests --v8            only the tests of what version 8 added
//   HypertranceTests --new <dir>     render the screens of version 8 to PNG
//   HypertranceTests --core <dir>    measure the Engine Core presets and render them to WAV
//   HypertranceTests --threads       only the tests that play and edit at the same time
//   HypertranceTests --refcheck <dir>   compare projects written by version 7 with their recorded sound
//   HypertranceTests --midi <dir>    write every factory pattern as a MIDI file
//   HypertranceTests --wav <dir>     render the intro sound and a tour of factory patches
#include "../Source/FactoryPresets.h"
#include "../Source/IntroSound.h"
#include "../Source/PluginProcessor.h"
#include "../Source/Presets.h"
#include "../Source/Routing.h"
#include "../Source/ui/PluginEditor.h"
#include "../Source/ui/SampleEditor.h"
#include <iostream>
#include <thread>

using namespace ht;
static int failures = 0, passes = 0;
static void check (bool ok, const juce::String& what)
{
    if (ok) { ++passes; return; }
    ++failures;
    std::cout << "FAIL  " << what << std::endl;
}

struct FakeHost : juce::AudioPlayHead
{
    double bpm = 145, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p;
    }
};

// Turns the intro off for a render and puts the user's own settings back afterwards.
struct QuietIntro
{
    explicit QuietIntro (Processor& p) : s (p.settings()), intro (s.getValue ("intro", "session")), scale (s.getDoubleValue ("scale", 1.0)), view (s.getValue ("matrixView", "list")) { s.setValue ("intro", "never"); s.setValue ("scale", 1.0); s.setValue ("matrixView", "list"); }
    ~QuietIntro() { s.setValue ("intro", intro); s.setValue ("scale", scale); s.setValue ("matrixView", view); s.saveIfNeeded(); }
    juce::PropertiesFile& s; juce::String intro; double scale; juce::String view;
};

struct Rendered { juce::AudioBuffer<float> audio; float peak = 0, rms = 0; double seconds = 0; };   // rms: loudest 100 ms

// Plays `notes` for holdSeconds, then lets them ring. `leadIn` runs the synth first, so that effects have finished fading in.
static Rendered render (Processor& p, juce::Array<int> notes, double hold, double total, double sr = 48000, int block = 256, float vel = 0.85f, double leadIn = 0)
{
    Rendered r;
    FakeHost host;
    p.setPlayHead (&host);
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    const int n = (int) (total * sr);
    r.audio.setSize (2, n); r.audio.clear();
    for (int pos = 0; pos < (int) (leadIn * sr); pos += block) { juce::AudioBuffer<float> b (2, block); juce::MidiBuffer m; p.processBlock (b, m); }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = juce::jmin (block, n - pos);
        juce::AudioBuffer<float> b (2, len);
        juce::MidiBuffer m;
        if (pos == 0) for (int note : notes) m.addEvent (juce::MidiMessage::noteOn (1, note, vel), 0);
        const int off = (int) (hold * sr);
        if (off >= pos && off < pos + len) for (int note : notes) m.addEvent (juce::MidiMessage::noteOff (1, note), off - pos);
        host.ppq = pos * host.bpm / (60.0 * sr);
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) r.audio.copyFrom (c, pos, b, c, 0, len);
    }
    r.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000;
    r.peak = r.audio.getMagnitude (0, n);
    const int window = juce::jmin (n, (int) (0.1 * sr));
    for (int i = 0; i + window <= n; i += window / 2)
        r.rms = juce::jmax (r.rms, 0.5f * (r.audio.getRMSLevel (0, i, window) + r.audio.getRMSLevel (1, i, window)));
    p.setPlayHead (nullptr);
    return r;
}

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

static float maxStep (const juce::AudioBuffer<float>& b, int from, int to)
{
    float m = 0;
    for (int i = from + 1; i < to; ++i) m = juce::jmax (m, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
    return m;
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
    juce::WavAudioFormat wav;
    if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static bool isDrum (const juce::String& category) { return category.startsWith (kPercussion); }
static juce::Array<int> notesFor (const juce::String& category)
{
    if (isDrum (category)) return { 60 };
    if (category == "Bass" || category == "Acid") return { 41 };
    if (category == "Pad" || category == "Chord" || category == "Arp") return { 57, 60, 64 };
    if (category == "Pluck") return { 69, 72, 76 };
    return { 69 };
}

static double holdFor (const juce::String& c) { return isDrum (c) ? 0.05 : c == "FX" ? 6.5 : c == "Pad" || c == "Chord" ? 4.5 : 3.0; }     // long enough for slow attacks and slow beating

static Rendered play (Processor& p, const juce::String& category, double tail)
{
    const double hold = holdFor (category);
    return render (p, notesFor (category), hold, hold + tail, 48000, 256, 0.85f, isDrum (category) ? 0.1 : 0.0);
}

static void testPresets()
{
    Processor p; PresetBank bank (p);
    for (auto kind : { Kind::Patch, Kind::Osc, Kind::FxChainKind, Kind::Seq, Kind::FxUnit })
        for (int i = 0; i < PresetBank::factoryCount (kind); ++i)
        {
            juce::StringArray problems;
            PresetBank::factoryTree (kind, i, {}, &problems);
            check (problems.isEmpty(), "factory preset text: " + problems.joinIntoString ("; "));
        }
    for (const auto& info : bank.list (Kind::Patch))
    {
        if (! info.isFactory()) continue;
        check (bank.load (Kind::Patch, info), "load " + info.name);
        const auto r = play (p, info.category, 0.3);
        check (finite (r.audio), info.name + " has only finite samples");
        check (r.rms > (isDrum (info.category) ? 0.01f : 0.03f), info.name + " is audible, rms " + juce::String (r.rms, 4));
        check (r.peak < 1.0f, info.name + " does not clip, peak " + juce::String (r.peak, 2));
    }
}

static double tailFor (const juce::String& c) { return isDrum (c) ? 1.5 : 0.5; }
static void loadWithPattern (PresetBank& bank, Processor& p, const PresetInfo& info)      // arps are judged playing their own sequence
{
    bank.load (Kind::Patch, info);
    if (info.category != "Arp" || ! bank.loadPattern (info)) p.setValue ("seq_mode", 0);
}

// Every factory sound must be its own sound: unique names, and no two patches with nearly the same settings.
static void testVariety()
{
    Processor p;
    for (auto kind : { Kind::Patch, Kind::Osc, Kind::FxChainKind, Kind::Seq })
    {
        const int n = PresetBank::factoryCount (kind);
        std::vector<std::vector<float>> all; juce::StringArray names;
        PresetBank bank (p);
        for (const auto& info : bank.list (kind))
        {
            if (! info.isFactory()) continue;
            check (! names.contains (info.name), "unique name: " + info.name); names.add (info.name);
            p.initialise (Kind::Patch); bank.load (kind, info);
            std::vector<float> v; for (auto* q : p.getParameters()) v.push_back (q->getValue());
            for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) v.push_back (p.pattern.get (l, s));
            all.push_back (v);
        }
        for (int a = 0; a < n; ++a) for (int b = 0; b < a; ++b)
        {
            int different = 0;
            for (size_t i = 0; i < all[0].size(); ++i) different += std::abs (all[(size_t) a][i] - all[(size_t) b][i]) > 0.02f;
            check (different >= (kind != Kind::Patch ? 2 : bank.list (kind)[(size_t) a].category.containsIgnoreCase ("kicks") ? 5 : 10), names[a] + " differs from " + names[b] + ", only by " + juce::String (different));
        }
        std::cout << "  " << n << " distinct" << std::endl;
    }
    // Every pattern plays something, and its MIDI file is well formed.
    PresetBank bank (p);
    for (const auto& info : bank.list (Kind::Seq))
    {
        if (! info.isFactory()) continue;
        p.initialise (Kind::Patch); bank.load (Kind::Seq, info);
        const auto f = Sequencer::exportMidi (p.currentPatch(), p.pattern, info.category == "Arp" ? juce::Array<int> { 57, 60, 64 } : juce::Array<int> { 57 }, 140);
        int notes = 0; bool ends = true;
        for (auto* e : *f.getTrack (0)) if (e->message.isNoteOn()) { ++notes; ends = ends && e->noteOffObject != nullptr; }
        check (notes >= 2 && ends, info.name + " exports " + juce::String (notes) + " notes");
    }
}

// Drums must behave as one-shots: a tap and a long hold give the same hit.
static void testDrums()
{
    Processor p; PresetBank bank (p); juce::StringArray groups;
    for (const auto& info : bank.list (Kind::Patch))
    {
        if (! info.isFactory() || ! isDrum (info.category)) continue;
        groups.addIfNotAlreadyThere (info.category);
        bank.load (Kind::Patch, info);
        const auto tap = render (p, { 60 }, 0.045, 1.2, 48000, 256, 0.85f, 0.1), held = render (p, { 60 }, 1.0, 1.2, 48000, 256, 0.85f, 0.1);
        float worst = 0;
        for (int from = 0; from < 48000; from += 4800)
        {
            auto level = [from] (const Rendered& r) { return juce::Decibels::gainToDecibels (r.audio.getRMSLevel (0, from, 4800) + r.audio.getRMSLevel (1, from, 4800), -100.0f); };
            const float a = level (tap), b = level (held);
            if (juce::jmax (a, b) > -45) worst = juce::jmax (worst, std::abs (a - b));
        }
        check (worst < 4, info.name + " sounds the same tapped or held, differs by " + juce::String (worst, 1) + " dB");
        check (tap.audio.getMagnitude (0, 1200) > 0.02f || info.tags.contains ("reversed"), info.name + " starts at once");
        const auto up = render (p, { 72 }, 0.05, 0.5, 48000, 256, 1.0f, 0.1);
        check (finite (up.audio) && up.peak > 0.05f && up.peak < 1.4f, info.name + " plays an octave up at full velocity, peak " + juce::String (up.peak, 2));
    }
    check (groups.size() == 7, "seven kinds of percussion");
}

// Changing the sound must never disturb the sequence, and the reverse.
static void testSequencerKeepsPlaying()
{
    auto seqState = [] (const Processor& p)
    {
        juce::StringArray v;
        for (auto* q : p.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q); w->paramID.startsWith ("seq_")) v.add (juce::String (w->getValue(), 5));
        const auto cells = p.pattern.values();
        for (const auto& l : cells) for (float c : l) v.add (juce::String (c, 4));
        return v.joinIntoString (" ");
    };
    auto soundState = [] (const Processor& p)
    {
        juce::StringArray v;
        for (auto* q : p.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q); ! w->paramID.startsWith ("seq_")) v.add (juce::String (w->getValue(), 5));
        return v.joinIntoString (" ");
    };
    // A distinctive 16-step sequence with every kind of setting away from its default
    auto compose = [] (Processor& p, int mode)
    {
        p.randomise (Kind::Seq);
        for (const auto& [id, v] : { std::pair ("seq_mode", (float) mode), std::pair ("seq_rate", 3.0f), std::pair ("seq_steps", 16.0f), std::pair ("seq_swing", 0.3f), std::pair ("seq_dir", 2.0f), std::pair ("seq_oct", 2.0f), std::pair ("seq_trans", 5.0f),
                                     std::pair ("seq_key", 9.0f), std::pair ("seq_scale", 2.0f), std::pair ("seq_latch", 1.0f), std::pair ("seq_gate", 0.8f) }) p.setValue (id, v);
    };
    // Two synths play the same sequence. One changes sound every few blocks, through the whole library. Their steps must match throughout.
    for (int mode : { 1, 2 }) for (bool hostRuns : { true, false })
    {
        Processor a, b; PresetBank bank (a); compose (a, mode); b.pattern.assign (a.pattern.values());
        for (auto* q : a.getParameters()) b.getParameters()[q->getParameterIndex()]->setValueNotifyingHost (q->getValue());
        const auto before = seqState (a); std::vector<PresetInfo> library; for (auto& i : bank.list (Kind::Patch)) if (! bank.hasPattern (i)) library.push_back (i); int next = 0, moves = 0, last = -2; bool same = true, sane = true, kept = true;
        FakeHost host; host.playing = hostRuns;
        for (auto* p : { &a, &b }) { p->setPlayHead (&host); p->setRateAndBufferSizeDetails (48000, 256); p->prepareToPlay (48000, 256); }
        for (int k = 0; k < (int) library.size() * 6; ++k)
        {
            if (k % 6 == 3) { bank.load (Kind::Patch, library[(size_t) next++ % library.size()]); kept = kept && seqState (a) == before; }
            host.ppq = k * 256 * host.bpm / (60.0 * 48000);
            for (auto* p : { &a, &b })
            {
                juce::AudioBuffer<float> out (2, 256); juce::MidiBuffer m;
                if (k == 0) for (int n : { 45, 57, 60 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0);
                if (k == 2) for (int n : { 45, 57, 60 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);        // Latch keeps it going
                p->processBlock (out, m); sane = sane && finite (out) && out.getMagnitude (0, 256) < 4;
            }
            same = same && a.currentStep() == b.currentStep();
            if (a.currentStep() != last) { last = a.currentStep(); ++moves; }
        }
        const auto what = juce::String (mode == 1 ? "sequencer" : "arpeggiator") + (hostRuns ? ", host running" : ", free running");
        check (kept, "every preset leaves the sequence alone: " + what); check (same && moves > 60, "steps stay in time through " + juce::String (next) + " preset changes: " + what);
        check (sane, "changing presets while playing is safe: " + what);
        bank.load (Kind::Patch, library[0]); a.setValue ("seq_latch", 0); a.setValue ("e1_r", 0.02f);
        for (int k = 0; k < 400; ++k) { juce::AudioBuffer<float> out (2, 256); juce::MidiBuffer m; a.processBlock (out, m); }
        check (a.activeVoices() == 0, "no notes hang after all those changes: " + what);
        a.setPlayHead (nullptr); b.setPlayHead (nullptr);
    }
    // Every other way to change the sound
    Processor p; PresetBank bank (p); compose (p, 1); const auto mine = seqState (p); check (! bank.hasPattern (bank.list (Kind::Patch)[0]) && ! bank.hasPattern (bank.list (Kind::Patch)[5]), "the first sounds have no sequence of their own");
    bank.step (1); bank.step (1); bank.step (-1); check (seqState (p) == mine, "previous and next keep the sequence");
    p.initialise (Kind::Patch); check (seqState (p) == mine, "Init keeps the sequence");
    p.randomise (Kind::Patch); check (seqState (p) == mine, "Randomise keeps the sequence");
    for (auto k : { Kind::Osc, Kind::FxChainKind }) bank.load (k, bank.list (k)[0]);
    check (seqState (p) == mine, "oscillator and effect presets keep the sequence");
    // Undoing a sound change goes back to the old sound, without touching a sequence that moved on in the meantime
    bank.load (Kind::Patch, bank.list (Kind::Patch)[0]); const auto first = soundState (p); bank.load (Kind::Patch, bank.list (Kind::Patch)[5]);
    p.setValue ("seq_trans", -7); p.pattern.set (laneNote, 3, 11); const auto edited = seqState (p);
    check (p.undo() && soundState (p) == first && p.presetName == bank.list (Kind::Patch)[0].name && seqState (p) == edited, "undoing a preset change leaves the sequence alone");
    check (p.redo() && soundState (p) != first && seqState (p) == edited, "so does redo");
    // Pattern presets are the mirror image
    const auto sound = soundState (p); for (const auto& i : bank.list (Kind::Seq)) if (i.isFactory()) bank.load (Kind::Seq, i);
    check (soundState (p) == sound && seqState (p) != edited, "patterns change the sequence and nothing else"); p.undo();
    check (soundState (p) == sound, "undoing a pattern leaves the sound alone");

    // The sequence that belongs to a sound comes with it
    int arps = 0;
    for (const auto& i : bank.list (Kind::Patch))
    {
        if (i.category != "Arp") continue;
        ++arps; compose (p, 1); const auto was = seqState (p); bank.load (Kind::Patch, i); const auto now = seqState (p);
        check (bank.hasPattern (i) && now != was && p.value ("seq_mode") > 0.5f && p.sequenceState().owned && ! p.sequenceModified(), i.name + " brings its pattern");
        p.pattern.set (laneNote, 2, 9); check (p.sequenceModified() && bank.loadPattern (i) && seqState (p) == now, i.name + ": and can restore it");
    }
    check (arps >= 20, "arps found");
    for (const auto& [patch, pattern] : factory::patternFor) { bool a = false, b = false; for (const auto& i : bank.list (Kind::Patch)) a = a || i.name == patch; for (const auto& i : bank.list (Kind::Seq)) b = b || i.name == pattern; check (a && b, juce::String (patch) + " is linked to a pattern that exists"); }

    // Files: new ones hold only the sound. Old ones, which also held a sequence, still load, and can still give up their pattern.
    const auto name = "zz seq " + juce::String (juce::Random::getSystemRandom().nextInt (100000)); compose (p, 2); const auto live = seqState (p);
    check (bank.save (Kind::Patch, name, "Bass", "x").wasOk(), "save");
    auto find = [&bank, &name] { for (auto& i : bank.list (Kind::Patch)) if (i.name == name) return i; return PresetInfo(); };
    const auto text = find().file.loadFileAsString();
    check (text.contains ("seq_") && text.contains ("Pattern") && find().hasPattern, "a saved patch holds the sequence");
    check (bank.save (Kind::Patch, name, "Bass", "x", {}, false).wasOk() && ! find().hasPattern && ! find().file.loadFileAsString().contains ("seq_"), "unless it is not wanted"); compose (p, 2); p.setSequenceOwned (false);
    Processor q; q.randomise (Kind::Patch); q.setValue ("volume", -13); q.randomise (Kind::Seq); q.setValue ("seq_mode", 1); q.setValue ("seq_steps", 11);
    auto old = q.saveTree (Kind::Session); old.setProperty ("category", "Bass", nullptr);                // the layout of a version 2 patch file
    old.createXml()->writeTo (find().file); q.loadTree (old, Kind::Seq);                          // files round to three decimals
    check (find().hasPattern && bank.load (Kind::Patch, find()) && std::abs (p.value ("volume") + 13) < 0.01f && seqState (p) != live && seqState (p).fromFirstOccurrenceOf (" ", false, false) == seqState (q).fromFirstOccurrenceOf (" ", false, false), "an older patch file loads its sound and its sequence");
    find().file.deleteFile();
}

// Switching sounds under held notes must not jump out: the moment of the change stays near the louder of the two sounds.
static void testSwitching()
{
    Processor p; PresetBank bank (p); std::vector<PresetInfo> all; for (auto& i : bank.list (Kind::Patch)) if (i.isFactory()) all.push_back (i);
    p.setRateAndBufferSizeDetails (48000, 256); juce::Random rng (5); float worst = 0; int bad = 0; juce::String what; constexpr int pairs = 240;
    for (int k = 0; k < pairs; ++k)
    {
        const auto& from = all[(size_t) rng.nextInt ((int) all.size())]; const auto& to = all[(size_t) k % all.size()];
        auto run = [&] (int blocks, bool start) { float top = 0; for (int i = 0; i < blocks; ++i) { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; if (i == 0 && start) for (int n : { 45, 57, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0); p.processBlock (b, m); top = juce::jmax (top, b.getMagnitude (0, 256)); } return top; };
        bank.load (Kind::Patch, to); p.prepareToPlay (48000, 256); run (20, false); const float after = run (to.category == "FX" ? 1400 : 200, true);         // long enough for a slow attack, or for a riser to arrive
        bank.load (Kind::Patch, from); p.prepareToPlay (48000, 256); run (20, false); const float before = run (60, true);
        bank.load (Kind::Patch, to); const float jump = juce::Decibels::gainToDecibels (run (8, false) / juce::jmax (0.05f, before, after));
        if (jump > 3) { ++bad; std::cout << "    " << jump << " dB: " << from.name << " to " << to.name << std::endl; }
        if (jump > worst && to.category != "FX" && from.category != "FX") { worst = jump;             // one-shot effects are made loud and short, and after a held siren they are: they count below but not here
                     what = from.name + " to " + to.name; }
    }
    std::cout << "  worst jump " << worst << " dB, " << what << "; over 3 dB: " << bad << " of " << pairs << std::endl;
    check (worst < 6 && bad < 8, "changing sounds never jumps in level: " + juce::String (worst, 1) + " dB, " + what);
}

// As in a DAW: one thread renders audio while another loads presets, patterns and undoes them.
static void testThreads()
{
    Processor p; PresetBank bank (p); p.randomise (Kind::Seq); p.setValue ("seq_mode", 1); p.setValue ("seq_latch", 1);
    p.setRateAndBufferSizeDetails (48000, 128); p.prepareToPlay (48000, 128);
    std::atomic<bool> stop { false }, sane { true }; std::atomic<int> blocks { 0 };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> b (2, 128);
        for (int k = 0; ! stop; ++k) { juce::MidiBuffer m; if (k % 200 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + k / 200 % 12, 0.9f), 0); p.processBlock (b, m); if (! finite (b) || b.getMagnitude (0, 128) > 4) sane = false; ++blocks; }
    });
    const auto patches = bank.list (Kind::Patch), patterns = bank.list (Kind::Seq); int k = 0;
    for (const auto& i : patches) { bank.load (Kind::Patch, i); if (++k % 9 == 0) bank.load (Kind::Seq, patterns[(size_t) k % patterns.size()]); if (k % 7 == 0) p.undo(); juce::Thread::sleep (4); }
    stop = true; audio.join();
    check (sane && blocks > 100, "loading presets while audio runs is safe, " + juce::String (blocks.load()) + " blocks");
}

static void testState()
{
    Processor a; PresetBank bank (a);
    a.randomise (Kind::Patch); a.randomise (Kind::Seq);
    a.setFxOrder ({ 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 });
    std::vector<float> wave ((size_t) Wavetable::N * 3);
    for (size_t i = 0; i < wave.size(); ++i) wave[i] = std::sin (0.01f * (float) i) * 0.7f;
    a.setUserTable (1, Wavetable::create (wave), "Mine");
    a.setValue ("o2_table", choices::kUserTable);
    juce::MemoryBlock state; a.getStateInformation (state);

    Processor b; b.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (int i = 0; i < a.getParameters().size(); ++i)
        if (std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) > 1.0e-4f) { same = false; std::cout << a.getParameters()[i]->getName (40) << " "; }
    check (same, "session restores every parameter");
    check (a.getFxOrder() == b.getFxOrder(), "session restores effect order");
    bool cells = true;
    for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) cells = cells && std::abs (a.pattern.get (l, s) - b.pattern.get (l, s)) < 0.002f;
    check (cells, "session restores the pattern");
    check (b.userTable (1) != nullptr && b.userTable (1)->numFrames() == 3 && std::abs (b.userTable (1)->samples()[100] - wave[100]) < 1.0e-3f, "session restores user wavetable");
    check (b.tableName (1) == "Mine" && b.presetName == a.presetName, "session restores names");

    // Undo and redo
    b.setValue ("volume", -6); b.beginEdit(); b.setValue ("volume", -20);
    check (b.undo() && std::abs (b.value ("volume") + 6) < 0.01f, "undo");
    check (b.redo() && std::abs (b.value ("volume") + 20) < 0.01f, "redo");

    // Garbage must not crash or change anything
    const char junk[] = "not a preset"; b.setStateInformation (junk, sizeof (junk));
    check (std::abs (b.value ("volume") + 20) < 0.01f, "damaged state is ignored");

    // Partial presets leave other sections alone
    a.setValue ("volume", -11); a.setValue ("f1_cutoff", 1234);
    for (const auto& i : bank.list (Kind::Osc)) if (i.isFactory()) bank.load (Kind::Osc, i);
    check (std::abs (a.value ("f1_cutoff") - 1234) < 1 && std::abs (a.value ("volume") + 11) < 0.01f, "oscillator presets do not touch the filter");

    // User files: save, find, rename, favourite, delete
    const auto name = "zz test " + juce::String (juce::Random::getSystemRandom().nextInt (100000));
    check (bank.save (Kind::Patch, name, "Lead", "a, b").wasOk(), "save preset");
    auto find = [&bank] (const juce::String& n) { for (auto& i : bank.list (Kind::Patch)) if (i.name == n) return i; return PresetInfo(); };
    check (find (name).tags.size() == 2, "saved preset keeps its tags");
    a.setValue ("volume", -30); bank.load (Kind::Patch, find (name));
    check (std::abs (a.value ("volume") + 11) < 0.01f, "saved preset loads back");
    check (bank.rename (Kind::Patch, find (name), name + "x").wasOk() && find (name + "x").name.isNotEmpty(), "rename preset");
    bank.toggleFavourite (Kind::Patch, name); check (bank.isFavourite (Kind::Patch, name), "favourite on");
    bank.toggleFavourite (Kind::Patch, name); check (! bank.isFavourite (Kind::Patch, name), "favourite off");
    const auto file = find (name + "x").file; check (file.deleteFile(), "delete preset");

    // Text entry matches the display
    auto* pan = a.apvts.getParameter ("o1_pan");
    check (std::abs (pan->getValueForText ("50 L") - 0.25f) < 0.001f, "pan text entry");
    auto* cut = a.apvts.getParameter ("f1_cutoff");
    check (std::abs (cut->convertFrom0to1 (cut->getValueForText ("2.5 kHz")) - 2500) < 5, "cutoff text entry");
    auto* att = a.apvts.getParameter ("e1_a");
    check (std::abs (att->convertFrom0to1 (att->getValueForText ("250 ms")) - 0.25f) < 0.002f, "time text entry");
}

static float energyAt (const juce::AudioBuffer<float>& b, double hz, double sr, int start, int n)
{
    double re = 0, im = 0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n), x = juce::MathConstants<double>::twoPi * hz * i / sr;
        re += w * b.getSample (0, start + i) * std::cos (x); im += w * b.getSample (0, start + i) * std::sin (x);
    }
    return (float) (std::sqrt (re * re + im * im) * 4 / n);
}

static void testSound()
{
    // Tuning and aliasing: a high saw must have energy at its harmonics and almost none elsewhere.
    for (int q = 0; q < 3; ++q)
    {
        Processor p; p.setValue ("quality", (float) q); p.setValue ("analog", 0); p.setValue ("f1_on", 0); p.setValue ("e1_s", 1);
        const auto r = render (p, { 93 }, 1.0, 1.0);             // A6, 1760 Hz
        const float f0 = energyAt (r.audio, 1760, 48000, 12000, 24000);
        float worst = 0;
        for (double f = 300; f < 15000; f += 97)
            if (std::abs (std::remainder (f, 1760.0)) > 60) worst = juce::jmax (worst, energyAt (r.audio, f, 48000, 12000, 24000));
        const float db = juce::Decibels::gainToDecibels (worst / f0);
        std::cout << "  aliasing at quality " << (1 << q) << "x: " << db << " dB below the fundamental" << std::endl;
        check (db < -65, "aliasing stays low at quality " + juce::String (q));
    }
    // Pitch bend, mono/legato, polyphony limit
    {
        Processor p; p.setValue ("polyphony", 4);
        juce::Array<int> many; for (int i = 0; i < 12; ++i) many.add (48 + i);
        render (p, many, 0.5, 0.4);
        check (p.activeVoices() == 4, "polyphony limit holds, got " + juce::String (p.activeVoices()));
        p.setValue ("voice_mode", 1); render (p, many, 0.5, 0.4);
        check (p.activeVoices() == 1, "mono plays one voice");
    }
    // Rates and block sizes, including one-sample blocks
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int block : { 1, 32, 441, 2048 })
        {
            Processor p; PresetBank bank (p); bank.load (Kind::Patch, bank.list (Kind::Patch)[0]);
            const auto r = render (p, { 60, 67 }, 0.1, 0.2, sr, block);
            check (finite (r.audio) && r.peak > 0.02f && r.peak < 1.2f, "stable at " + juce::String (sr) + " Hz, block " + juce::String (block));
        }
    // Every effect alone, at extreme settings
    for (int fx = 0; fx < kNumFx; ++fx)
    {
        static const char* ids[] = { "fx_dist_", "fx_eq_", "fx_flt_", "fx_cho_", "fx_fla_", "fx_pha_", "fx_dly_", "fx_rev_", "fx_cmp_", "fx_wid_" };
        for (float extreme : { 0.0f, 1.0f })
        {
            Processor p;
            for (auto* q : p.getParameters())
                if (auto* w = dynamic_cast<juce::RangedAudioParameter*> (q); w->paramID.startsWith (ids[fx])) w->setValueNotifyingHost (extreme);
            p.setValue (juce::String (ids[fx]) + "on", 1);
            const auto r = render (p, { 48, 60 }, 0.5, 2.0);
            check (finite (r.audio) && r.peak < 16, juce::String (ids[fx]) + " survives extreme settings, peak " + juce::String (r.peak));
        }
    }
    // Moving a level or cutoff hard must not click: compare the largest sample step with a static note.
    {
        Processor p; p.setValue ("o1_table", 3); p.setValue ("analog", 0); p.setValue ("e1_s", 1);
        const auto still = render (p, { 48 }, 1, 0.5);
        p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> all (2, 512 * 60);
        for (int k = 0; k < 60; ++k)
        {
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.85f), 0);
            p.setValue ("o1_level", k % 2 ? 0.2f : 0.8f);
            p.setValue ("fx_cho_on", k % 8 < 4);
            p.processBlock (b, m);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, k * 512, b, c, 0, 512);
        }
        const float a = maxStep (still.audio, 9600, 24000), b = maxStep (all, 2048, 512 * 60);
        check (b < a * 2.5f, "parameter jumps are smoothed: step " + juce::String (b, 4) + " against " + juce::String (a, 4));
    }
    // Hard sync should stay band-limited enough to be smooth
    {
        Processor p; PresetBank bank (p);
        for (auto& i : bank.list (Kind::Osc)) if (i.name == "Hard Sync") bank.load (Kind::Osc, i);
        const auto r = render (p, { 60 }, 0.5, 0.5);
        check (finite (r.audio) && r.rms > 0.02f, "hard sync sounds");
    }
}

static void testSequencer()
{
    auto notes = [] (const juce::MidiFile& f) { juce::Array<int> n; for (auto* e : *f.getTrack (0)) if (e->message.isNoteOn()) n.add (e->message.getNoteNumber()); return n; };
    Patch p; forEachParam (p, [] (const ParamDef& d, float& v) { v = d.def; });
    Pattern pat;
    for (int s = 0; s < 32; ++s) pat.set (laneOn, s, 1);
    p.seq.mode = Sequencer::Steps; p.seq.steps = 16; p.seq.rate = 3;
    auto f = Sequencer::exportMidi (p, pat, { 60 }, 140);
    check (notes (f).size() == 16, "16 steps make 16 notes, got " + juce::String (notes (f).size()));
    double worst = 0; int k = 0;
    for (auto* e : *f.getTrack (0)) if (e->message.isNoteOn()) { worst = juce::jmax (worst, std::abs (e->message.getTimeStamp() - 240.0 * k++)); check (e->noteOffObject != nullptr, "every note ends"); }
    check (worst < 0.1, "steps land on the grid, worst " + juce::String (worst) + " ticks");

    p.seq.swing = 1; f = Sequencer::exportMidi (p, pat, { 60 }, 140); k = 0;
    for (auto* e : *f.getTrack (0)) if (e->message.isNoteOn()) if (k++ == 1) check (std::abs (e->message.getTimeStamp() - 360) < 1, "swing delays off steps");
    p.seq.swing = 0;

    pat.set (laneRatchet, 0, 4); check (notes (Sequencer::exportMidi (p, pat, { 60 }, 140)).size() == 19, "ratchet repeats"); pat.set (laneRatchet, 0, 1);
    for (int s = 0; s < 32; ++s) pat.set (laneProb, s, 0);
    check (notes (Sequencer::exportMidi (p, pat, { 60 }, 140)).isEmpty(), "0% chance never plays");
    for (int s = 0; s < 32; ++s) pat.set (laneProb, s, 1);

    p.seq.mode = Sequencer::Arp; p.seq.steps = 4; p.seq.dir = 0;
    check (notes (Sequencer::exportMidi (p, pat, { 64, 57, 60 }, 140)) == juce::Array<int> ({ 57, 60, 64, 57 }), "arp up");
    p.seq.dir = 1; check (notes (Sequencer::exportMidi (p, pat, { 64, 57, 60 }, 140)) == juce::Array<int> ({ 64, 60, 57, 64 }), "arp down");
    p.seq.dir = 2; p.seq.steps = 5; check (notes (Sequencer::exportMidi (p, pat, { 64, 57, 60 }, 140)) == juce::Array<int> ({ 57, 60, 64, 60, 57 }), "arp up/down");
    p.seq.dir = 4; p.seq.steps = 3; check (notes (Sequencer::exportMidi (p, pat, { 64, 57, 60 }, 140)) == juce::Array<int> ({ 64, 57, 60 }), "arp as played");

    for (int scale = 0; scale < 8; ++scale) for (int n = 24; n < 100; ++n) { const int q = quantiseToScale (n, 9, scale); check (std::abs (q - n) <= 2 && quantiseToScale (q, 9, scale) == q, "scale snap is stable"); }
    check (quantiseToScale (61, 0, 1) == 60, "C# snaps to C in C major");

    // Live: no hanging notes after release, for every mode and block size
    for (int mode : { 0, 1, 2 }) for (int block : { 32, 480, 1024 })
    {
        Processor pr; pr.randomise (Kind::Seq); pr.setValue ("seq_mode", (float) mode); pr.setValue ("e1_r", 0.01f);
        const auto r = render (pr, { 60, 64 }, 1.0, 2.0, 48000, block);
        check (r.audio.getMagnitude (0, 1000, 40000) > 0.01f, "mode " + juce::String (mode) + " makes sound");
        check (pr.activeVoices() == 0, "no hanging notes, mode " + juce::String (mode) + " block " + juce::String (block));
    }
}

static void testLearnAndIntro()
{
    Processor p; p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);
    p.startLearn ("f1_cutoff");
    juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
    m.addEvent (juce::MidiMessage::controllerEvent (1, 74, 0), 0); p.processBlock (b, m);
    check (p.learnedCC ("f1_cutoff") == 74 && p.value ("f1_cutoff") < 21, "MIDI learn assigns and controls");

    p.playIntroSound(); m.clear(); p.processBlock (b, m); float top = 0;
    for (int i = 0; i < 700; ++i) { b.clear(); m.clear(); p.processBlock (b, m); top = juce::jmax (top, b.getMagnitude (0, 256)); }
    check (top > 0.1f && top < 0.9f, "intro sound plays at a safe level, peak " + juce::String (top));
    FakeHost host; p.setPlayHead (&host); p.playIntroSound();
    for (int i = 0; i < 40; ++i) { m.clear(); p.processBlock (b, m); }
    check (b.getMagnitude (0, 256) < 0.001f, "intro is silent while the transport runs");
    p.setPlayHead (nullptr);
    p.setNonRealtime (true); p.playIntroSound(); m.clear(); p.processBlock (b, m);
    check (b.getMagnitude (0, 256) <= 0, "intro never reaches an offline render");
}

// Drives the real patch bay with synthetic mouse events.
struct Hand
{
    PatchBay& bay; juce::Point<float> down {}, at {}; bool dragged = false;
    juce::MouseEvent event (juce::Point<float> p, int clicks = 1, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, mods, 0, 0, 0, 0, 0, &bay, &bay, now, down, now, clicks, dragged };
    }
    void press (juce::Point<float> p) { down = at = p; dragged = false; bay.mouseMove (event (p)); bay.mouseDown (event (p)); }
    void drag (juce::Point<float> p)  { const auto from = at; dragged = true; for (int i = 1; i <= 8; ++i) { at = from + (p - from) * (i / 8.0f); bay.mouseDrag (event (at)); } }
    void release()                    { bay.mouseUp (event (at)); }
    void plug (juce::Point<float> a, juce::Point<float> b) { press (a); drag (b); release(); }
    void click (juce::Point<float> p) { press (p); release(); }
};

static void testRouting()
{
    // Routing functions and polarity
    Processor p; int slot = -1;
    using routing::Result;
    check (kNumMatrix == 16 && routing::count (p) == 0, "init patch has no routes");
    check (routing::connect (p, 1, dCut1, slot) == Result::ok && slot == 0 && routing::count (p) == 1, "connect uses the first free route");
    check (routing::connect (p, 1, dCut1, slot) == Result::duplicate && slot == 0, "the same pair is refused twice");
    check (routing::connect (p, 0, dCut1, slot) == Result::invalid && routing::connect (p, 1, 999, slot) == Result::invalid, "nonsense is refused");
    check (routing::connect (p, 1, dPitch, slot) == Result::ok && routing::connect (p, 4, dCut1, slot) == Result::ok, "one source to many, many to one");
    check (routing::reroute (p, 0, 1, dPitch) == Result::duplicate && routing::reroute (p, 0, 1, dRes1) == Result::ok && routing::get (p, 0).dst == dRes1, "reroute");
    check (p.undo() && routing::get (p, 0).dst == dCut1, "undo puts the plug back");
    routing::invert (p, 0); check (std::abs (routing::get (p, 0).amt + 0.25f) < 1.0e-4f, "invert");
    check (routing::get (p, 0).isBipolar() && ! routing::get (p, 2).isBipolar(), "LFOs are bipolar, envelopes unipolar");
    routing::togglePolarity (p, 0); check (! routing::get (p, 0).isBipolar(), "LFO made unipolar");
    routing::togglePolarity (p, 0); check (routing::get (p, 0).pol == asSource, "toggling back returns to the source's own polarity");
    routing::disconnect (p, 0); check (routing::count (p) == 2 && routing::freeSlot (p) == 0, "disconnect frees the route");
    for (int d = 1; routing::freeSlot (p) >= 0; ++d) routing::connect (p, 5, d, slot);
    check (routing::count (p) == 16 && routing::connect (p, 7, dAmp, slot) == Result::full, "a full bay refuses politely");
    check (std::abs (applyPolarity (-1, 1, unipolar)) < 1.0e-6f && std::abs (applyPolarity (0, 4, bipolar) + 1) < 1.0e-6f && std::abs (applyPolarity (0.3f, 1, asSource) - 0.3f) < 1.0e-6f, "polarity arithmetic");

    // All sixteen survive a session, polarity included
    routing::togglePolarity (p, 15);
    juce::MemoryBlock state; p.getStateInformation (state);
    Processor q; q.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (int i = 0; i < kNumMatrix; ++i) { const auto a = routing::get (p, i), b = routing::get (q, i); same = same && a.src == b.src && a.dst == b.dst && a.pol == b.pol && std::abs (a.amt - b.amt) < 1.0e-4f; }
    check (same, "sessions restore every cable");

    // A version 1 session knows nothing of the new parameters
    auto old = p.saveTree (Kind::Session); auto params = old.getChildWithName ("Params");
    for (int i = 0; i < kNumMatrix; ++i) { params.removeProperty (routing::id (i, "pol"), nullptr); if (i >= kFirstRoutes) for (auto* f : { "src", "via", "dst", "amt" }) params.removeProperty (routing::id (i, f), nullptr); }
    q.loadTree (old, Kind::Session);
    check (routing::count (q) == kFirstRoutes && routing::get (q, 15).pol == asSource, "older sessions load with their ten routes");

    // The engine really uses the last route, and really sums routes to one target
    {
        Processor r; r.setValue ("e1_s", 1); r.setValue ("analog", 0);
        for (int i = 0; i < 15; ++i) routing::connect (r, 12, dPitch1 + i, slot, 0.0f);
        routing::connect (r, 18, dPitch, slot, 0.5f);                          // constant * 0.5^2 * 48 = +12 semitones
        check (slot == 15, "last route is in use");
        const auto a = render (r, { 57 }, 0.5, 0.5);
        check (energyAt (a.audio, 440, 48000, 6000, 12000) > 0.05f && energyAt (a.audio, 220, 48000, 6000, 12000) < 0.005f, "route 16 moves the pitch by an octave");
        check (std::abs (r.liveMod (dPitch) - 12.0f) < 0.01f, "and the display reads the same value");
        Processor t; routing::connect (t, 18, dRevMix, slot, 0.3f); routing::connect (t, 7, dRevMix, slot, 0.2f);
        render (t, { 60 }, 0.2, 0.1, 48000, 256, 1.0f);
        check (std::abs (t.liveMod (dRevMix) - 0.5f) < 0.02f, "two routes to one target add up, got " + juce::String (t.liveMod (dRevMix)));
    }

    // Cable physics: ends stay attached, it sags, it settles quickly, and it cannot explode
    {
        Rope r; const juce::Point<float> a (50, 60), b (700, 200);
        r.reset (a, b, 60, false);
        int n = 0; for (; n < 2000 && ! r.asleep(); ++n) r.step (400);
        check (r.asleep() && n < 600, "a cable settles within five seconds, took " + juce::String (n / 120.0, 1) + " s");
        check (r.at (0).getDistanceFrom (a) < 0.5f && r.at (1).getDistanceFrom (b) < 0.5f, "both ends are in their sockets");
        check (r.at (0.5f).y > 130 + 40, "it hangs below the straight line, by " + juce::String (r.at (0.5f).y - 130, 0));
        r.setEnds (a, { 200, 380 }); for (n = 0; n < 2000 && ! r.asleep(); ++n) r.step (400);
        check (r.asleep() && r.bounds().getBottom() <= 400.5f && r.at (1).getDistanceFrom ({ 200, 380 }) < 0.5f, "it follows a moved plug and rests on the rail");
        juce::Random rng (3); bool sane = true;
        for (n = 0; n < 3000; ++n) { if (n % 7 == 0) r.snapEnds (a, { rng.nextFloat() * 1200, rng.nextFloat() * 400 }); r.step (400); for (const auto& q2 : r.nodes()) sane = sane && std::isfinite (q2.x) && std::abs (q2.x) < 2500 && q2.y > -900 && q2.y < 401; }
        check (sane, "violent shaking stays sane");
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (n = 0; n < 16 * 120; ++n) { r.wake(); r.step (400); }
        std::cout << "  physics: " << (juce::Time::getMillisecondCounterHiRes() - t0) / 10 << "% of one core with all 16 cables moving" << std::endl;
    }
}

static void testPatchBay()
{
    Processor p; const QuietIntro quiet (p); Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight); e.setVisible (true); e.showTab (3);
    e.matrix().showCables (true); auto& bay = e.matrix().bay; auto& sel = e.matrix().selection;
    Hand hand { bay };
    auto out = [] (int s) { return PatchBay::outputJack (s); }; auto in = [] (int d) { return PatchBay::inputJack (d); };
    auto turn = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); };

    // Every source and every destination has its own socket
    std::vector<juce::Point<float>> all;
    for (int s = 1; s < kNumSources; ++s) all.push_back (out (s));
    for (int d = 1; d < dFxControl; ++d) all.push_back (in (d));
    bool apart = true;
    for (size_t i = 0; i < all.size(); ++i) for (size_t k = 0; k < i; ++k) apart = apart && all[i].x > 0 && all[i].getDistanceFrom (all[k]) > 33;
    check (apart, "every source and destination has a socket of its own");

    hand.plug (out (1), in (dCut1));
    auto r = routing::get (p, 0);
    check (r.src == 1 && r.dst == dCut1 && r.amt > 0.2f && sel.slot == 0, "dragging output to input patches and selects");
    hand.plug (in (dPitch), out (2)); check (routing::find (p, 2, dPitch) == 1, "it also works from input to output");
    hand.plug (out (1), in (dRevMix)); check (routing::find (p, 1, dRevMix) == 2, "a second cable from the same output");
    hand.plug (out (4), in (dCut1)); check (routing::find (p, 4, dCut1) == 3, "a second cable into the same input");
    hand.plug (out (1), in (dCut1)); check (routing::count (p) == 4 && sel.slot == 0, "patching the same pair again just selects it");
    hand.plug (out (1), out (5)); check (routing::count (p) == 4, "output to output is refused");
    hand.plug (out (5), { 500, 200 }); check (routing::count (p) == 4, "letting go in mid air makes nothing");

    turn(); bay.settle();
    // A spot on cable 3 that is clear of sockets and of the other cables
    auto clear = [&] (int slot) { for (float t = 0.2f; t < 0.8f; t += 0.01f) { const auto q = bay.cablePoint (slot, t); bool ok = q.x > 250 && q.x < 770; for (int i = 0; i < 4; ++i) for (float k = 0; k <= 1; k += 0.005f) ok = ok && (i == slot || bay.cablePoint (i, k).getDistanceFrom (q) > 9); if (ok) return q; } return juce::Point<float>(); };
    const auto grab = clear (2);
    check (grab.x > 0, "test found a clear spot"); hand.click (grab); check (sel.slot == 2 && routing::count (p) == 4, "clicking a cable selects it and nothing else");
    hand.press (grab); hand.drag (grab - juce::Point<float> (0, 70)); hand.release();
    check (std::abs (routing::get (p, 2).amt - 0.75f) < 0.02f, "dragging a cable up raises its depth, got " + juce::String (routing::get (p, 2).amt));
    check (std::abs (p.apvts.getParameter ("mx3_amt")->getValue() - 0.875f) < 0.01f, "the automatable parameter is what moved");
    p.undo(); check (std::abs (routing::get (p, 2).amt - 0.25f) < 0.01f, "a depth drag is one undo step");

    hand.plug (in (dRevMix), in (dDelayMix)); check (routing::get (p, 2).src == 1 && routing::get (p, 2).dst == dDelayMix, "pulling a plug to another input reroutes");
    hand.plug (in (dDelayMix), out (7)); check (routing::get (p, 2).dst == dDelayMix && routing::count (p) == 4, "a plug dropped on the wrong kind of socket goes back");
    hand.press (in (dDelayMix)); hand.drag (in (dDelayMix) + juce::Point<float> (2, 1)); hand.release(); check (routing::count (p) == 4, "a tiny movement does not unplug");
    turn(); bay.settle();
    {   // the output end, by its sleeve
        const auto a = bay.cablePoint (2, 0), d = bay.cablePoint (2, 0.09f) - a; const auto sleeve = a + d / d.getDistanceFromOrigin() * 24.0f;
        hand.plug (sleeve, out (12)); check (routing::get (p, 2).src == 12 && routing::get (p, 2).dst == dDelayMix, "the output end can be moved by its sleeve, src " + juce::String (routing::get (p, 2).src));
    }
    hand.plug (in (dDelayMix), { 500, 120 }); check (routing::count (p) == 3, "pulling a plug out unplugs it");
    p.undo(); check (routing::count (p) == 4, "undo plugs it back in");
    turn();
    sel.set (3); bay.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); check (routing::count (p) == 3 && routing::find (p, 4, dCut1) < 0, "Delete removes the selected cable");
    turn(); check (sel.slot < 0, "and clears the selection");

    // Outside changes: a router menu, a preset, a missing source
    p.setValue ("mx9_src", 6); p.setValue ("mx9_dst", dPan); p.setValue ("mx9_amt", 0.5f); turn(); bay.settle();
    check (bay.cablePoint (8, 1).getDistanceFrom (in (dPan)) < 8, "a route made in the router grows a cable");
    PresetBank bank (p);
    for (const auto& i : bank.list (Kind::Patch)) if (i.name == "Turbine Spin-up") bank.load (Kind::Patch, i);
    turn(); bay.settle();
    bool attached = true;
    for (int i = 0; i < kNumMatrix; ++i) if (const auto q = routing::get (p, i); q.active()) attached = attached && bay.cablePoint (i, 0).getDistanceFrom (out (q.src)) < 9 && bay.cablePoint (i, 1).getDistanceFrom (in (q.dst)) < 9;
    check (routing::count (p) >= 9 && attached, "factory routes appear as cables, all attached");
    e.setSize (Editor::kWidth / 2, Editor::kHeight / 2); turn(); check (bay.cablePoint (0, 0).getDistanceFrom (out (routing::get (p, 0).src)) < 9, "cables stay attached when the window is resized");
    p.initialise (Kind::Patch); turn(); check (routing::count (p) == 0, "init clears the bay");
    e.showTab (0); e.showTab (3); turn();
}

static void levels()
{
    Processor p; PresetBank bank (p);
    for (const auto& info : bank.list (Kind::Patch))
    {
        if (! info.isFactory()) continue;
        loadWithPattern (bank, p, info);
        auto r = play (p, info.category, tailFor (info.category));
        for (int again = 0; again < 4; ++again)                    // random phases: keep the worst peak of several takes
        {
            const auto q = play (p, info.category, tailFor (info.category));
            r.peak = juce::jmax (r.peak, q.peak); r.rms = juce::jmax (r.rms, q.rms);
        }
        std::cout << info.name << "|" << info.category << "|" << p.value ("volume") << "|" << juce::Decibels::gainToDecibels (r.peak) << "|"
                  << juce::Decibels::gainToDecibels (r.rms) << "|" << 100 * r.seconds / (r.audio.getNumSamples() / 48000.0) << std::endl;
    }
}

// Presets still on the drawing board: lines of name|category|body. Each is levelled, rendered and measured.
static void design (const juce::File& text, const juce::File& dir)
{
    Processor p; dir.createDirectory();
    for (const auto& line : juce::StringArray::fromLines (text.loadFileAsString()))
    {
        const auto part = juce::StringArray::fromTokens (line, "|", {}); if (part.size() < 3) continue;
        juce::StringArray problems; const auto tree = PresetBank::treeFor (Kind::Patch, part[0], part[1], part[2], {}, &problems); for (const auto& q : problems) std::cout << "PROBLEM " << q << std::endl;
        p.initialise (Kind::Patch); p.clearSequence(); p.loadTree (tree, Kind::Patch); p.setValue ("volume", -12); if (part.size() > 3) { p.loadTree (PresetBank::treeFor (Kind::Seq, part[0], {}, part[3], {}, &problems), Kind::Seq); }
        const bool drum = isDrum (part[1]); auto take = [&] { return play (p, part[1], drum ? 1.5 : 0.5); }; auto r = take(); float quiet = r.rms; for (int k = 0; k < (drum ? 2 : 5); ++k) { const auto q = take(); quiet = juce::jmin (quiet, q.rms); r.peak = juce::jmax (r.peak, q.peak); r.rms = juce::jmax (r.rms, q.rms); }
        const float peak = juce::Decibels::gainToDecibels (r.peak), rms = juce::Decibels::gainToDecibels (r.rms), want = part[1].startsWith ("Pluck") ? -18.5f : part[1].startsWith ("Arp") ? -18.0f : part[1].startsWith ("FX") ? -17.6f : drum ? -13.0f : -17.0f;
        const float volume = juce::jlimit (-48.0f, 6.0f, std::floor ((-12 + juce::jmin (want - rms, (drum ? -5.0f : -4.5f) - peak)) * 10) / 10); p.setValue ("volume", volume);
        writeWav (dir.getChildFile (part[0] + ".wav"), play (p, part[1], drum ? 2.2 : 1.5).audio, 48000);
        std::cout << part[0] << "|" << part[1] << "|" << volume << "|" << peak + 12 + volume << "|" << rms + 12 + volume << "|" << 100 * r.seconds / (r.audio.getNumSamples() / 48000.0) << "|" << rms - juce::Decibels::gainToDecibels (quiet) << std::endl;
    }
}

// For sound design: "name|category|body|60:0:0.5 64:0:0.5|seconds|bpm|sequence". Notes are key:start:length:velocity, in seconds. Reports level and time.
static void trySounds (const juce::File& text, const juce::File& dir)
{
    dir.createDirectory();
    for (const auto& line : juce::StringArray::fromLines (text.loadFileAsString()))
    {
        const auto part = juce::StringArray::fromTokens (line, "|", {}); if (part.size() < 5) continue; Processor p; FakeHost host; host.playing = false; host.bpm = part.size() > 5 && part[5].isNotEmpty() ? part[5].getDoubleValue() : 140; p.setPlayHead (&host); juce::StringArray problems;
        p.initialise (Kind::Patch); p.clearSequence(); p.loadTree (PresetBank::treeFor (Kind::Patch, part[0], part[1], part[2], {}, &problems), Kind::Patch); if (part.size() > 6 && part[6].isNotEmpty()) p.loadTree (PresetBank::treeFor (Kind::Seq, part[0], {}, part[6], {}, &problems), Kind::Seq);
        for (const auto& q : problems) std::cout << "PROBLEM " << q << std::endl;
        const int n = (int) (part[4].getDoubleValue() * 44100); juce::AudioBuffer<float> out (2, n); p.setRateAndBufferSizeDetails (44100, 128); p.prepareToPlay (44100, 128); std::vector<std::pair<int, juce::MidiMessage>> notes;
        for (const auto& t : juce::StringArray::fromTokens (part[3], " ", {})) { const auto c = juce::StringArray::fromTokens (t, ":", {}); if (c.size() < 3) continue; const int on = (int) (c[1].getDoubleValue() * 44100); notes.push_back ({ on, juce::MidiMessage::noteOn (1, c[0].getIntValue(), c.size() > 3 ? c[3].getFloatValue() : 0.85f) }); notes.push_back ({ on + (int) (c[2].getDoubleValue() * 44100), juce::MidiMessage::noteOff (1, c[0].getIntValue()) }); }
        { juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer m; for (int i = 0; i < 30; ++i) p.processBlock (b, m); } const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int at = 0; at < n; at += 128) { juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer m; for (const auto& [t, e] : notes) if (t >= at && t < at + 128) m.addEvent (e, t - at); p.processBlock (b, m); for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, juce::jmin (128, n - at)); }
        const double cost = (juce::Time::getMillisecondCounterHiRes() - t0) / 10 / part[4].getDoubleValue(); writeWav (dir.getChildFile (part[0] + ".wav"), out, 44100); p.setPlayHead (nullptr);
        std::cout << part[0].paddedRight (' ', 26) << " peak " << juce::String (juce::Decibels::gainToDecibels (out.getMagnitude (0, n)), 1) << "  rms " << juce::String (juce::Decibels::gainToDecibels (juce::jmax (out.getRMSLevel (0, 0, n), out.getRMSLevel (1, 0, n))), 1) << "  cpu " << juce::String (cost, 1) << "%" << std::endl;
    }
}

// One WAV per factory patch, for listening and measuring.
static void renderBank (const juce::File& dir, const juce::String& category)
{
    Processor p; PresetBank bank (p);
    for (const auto& info : bank.list (Kind::Patch))
    {
        if (! info.isFactory() || ! info.category.startsWith (category)) continue;
        loadWithPattern (bank, p, info);
        const auto f = dir.getChildFile (info.category.replaceCharacter ('/', '-')).getChildFile (info.name + ".wav"); f.getParentDirectory().createDirectory();
        writeWav (f, play (p, info.category, 3 * tailFor (info.category)).audio, 48000);
    }
}

static void png (const juce::Image& i, const juce::File& f) { f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (i, o); }

static void testLook()
{
    using namespace theme; Look look;
    auto light = [] (juce::Colour c) { auto f = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); }; return 0.2126f * f (c.getFloatRed()) + 0.7152f * f (c.getFloatGreen()) + 0.0722f * f (c.getFloatBlue()); };
    auto contrast = [&] (juce::Colour a, juce::Colour b) { const float x = light (a), y = light (b); return (juce::jmax (x, y) + 0.05f) / (juce::jmin (x, y) + 0.05f); };
    for (int i = 0; i < (int) Art::count; ++i) check (art ((Art) i).getWidth() > 32, "artwork " + juce::String (i) + " is built in");
    for (const auto& [name, a, b, least] : { std::tuple ("panel text", ink, gun, 7.0f), std::tuple ("panel labels", label, gun, 4.5f), std::tuple ("quiet panel text", dim, gun, 3.0f), std::tuple ("display text", hot, screen, 7.0f), std::tuple ("display values", ice, screen, 4.5f),
                                             std::tuple ("display labels", theme::read, screen, 4.5f), std::tuple ("quiet display text", faint, screen, 3.0f), std::tuple ("lit buttons", onAccent, cobalt, 4.5f), std::tuple ("modulation", violet, screen, 3.0f) })
        check (contrast (a, b) >= least, juce::String (name) + " contrast " + juce::String (contrast (a, b), 1));
}

// Animation may only ever change the picture: never when a control acts, what it does, or where the picture ends up.
static void testMotion()
{
    auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto settle = [&wait] { for (int k = 0, still = 0; k < 200 && still < 4; ++k) { wait (50); still = motion::busy() ? 0 : still + 1; } };      // the mouse may enter the new window a little late
    auto find = [] (juce::Component& root, auto&& wanted) { std::function<juce::Component* (juce::Component&)> go = [&] (juce::Component& c) -> juce::Component* { if (wanted (c)) return &c; for (auto* k : c.getChildren()) if (k->isVisible()) if (auto* f = go (*k)) return f; return nullptr; }; return go (root); };
    auto same = [] (const juce::Image& a, const juce::Image& b) { if (a.getBounds() != b.getBounds()) return 1 << 30; juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly); int n = 0; for (int j = 0; j < a.getHeight(); ++j) for (int i = 0; i < a.getWidth(); ++i) if (x.getPixelColour (i, j) != y.getPixelColour (i, j)) ++n; return n; };
    auto picture = [] (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); };
    Processor p; PresetBank bank (p); const QuietIntro quiet (p); p.initialise (Kind::Patch); motion::overrideReduced (0);
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);

    {
        const juce::String who ("Controls");
        auto e = std::make_unique<Editor> (p); e->setSize (Editor::kWidth, Editor::kHeight); e->addToDesktop (0); e->setVisible (true); settle();
        int stirs = 0; for (int i = 0; i < 20; ++i) { wait (50); stirs += motion::busy(); } check (stirs == 0, who + ": nothing runs while nothing moves");

        auto* knob = dynamic_cast<Knob*> (find (*e, [] (juce::Component& c) { auto* q = dynamic_cast<Knob*> (&c); return q != nullptr && q->id == "volume"; }));
        auto* sync = dynamic_cast<juce::Button*> (find (*e, [] (juce::Component& c) { auto* b = dynamic_cast<juce::Button*> (&c); return b != nullptr && b->getButtonText() == "Sync"; }));
        check (knob != nullptr && sync != nullptr, "found the controls to test");
        const auto low = picture (*knob); const float was = p.value ("volume");
        knob->setValue (6, juce::sendNotificationSync);
        check (std::abs (p.value ("volume") - 6) < 0.01f, who + ": a knob acts at once");
        const auto start = picture (*knob); wait (40); const auto middle = picture (*knob); settle(); const auto end = picture (*knob);
        check (same (start, end) > 20 && same (middle, end) > 20 && same (middle, low) > 20, who + ": its picture turns there");
        check (! motion::busy(), who + ": and then stops");
        knob->setValue (was, juce::sendNotificationSync); picture (*knob); settle();
        check (same (picture (*knob), low) == 0, who + ": back at the start it looks as it did, to the pixel");

        const auto off = picture (*sync); const bool before = p.value ("sync") > 0.5f; sync->triggerClick(); wait (30);
        check ((p.value ("sync") > 0.5f) != before, who + ": a switch acts at once");
        sync->setToggleState (before, juce::sendNotificationSync); picture (*sync); settle(); check (same (picture (*sync), off) == 0, who + ": and its lamp goes fully out");

        // Panels and menus: usable from the first moment, and safe to interrupt at any point
        for (int round = 0; round < 3; ++round) for (int gap : { 0, 20, 70, 260 }) { e->openBrowser (Kind::Patch); wait (gap); check (find (*e, [] (juce::Component& c) { return dynamic_cast<Browser*> (&c) != nullptr && c.isShowing(); }) != nullptr, who + ": the browser is there at once"); e->closeOverlay(); wait (gap); }
        settle(); check (! motion::busy(), who + ": panels settle");
        auto* menu = dynamic_cast<juce::ComboBox*> (find (*e, [] (juce::Component& c) { return dynamic_cast<Choice*> (&c) != nullptr && c.isShowing(); }));
        for (int gap : { 10, 60, 300 }) { menu->showPopup(); wait (gap); check (juce::PopupMenu::dismissAllActiveMenus(), who + ": the menu opened"); wait (gap); }
        settle(); check (! motion::busy(), who + ": menus settle");
        menu->showPopup(); wait (30); e->openSettings(); wait (20); e->openTableEditor (0); wait (20); e.reset(); wait (60); juce::PopupMenu::dismissAllActiveMenus(); wait (60);      // the window goes away in the middle of everything
        check (! motion::busy(), who + ": nothing is left running after the window closes");
    }

    {   // Reduced motion: every change is drawn in its final state straight away
        motion::overrideReduced (1);
        Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight); e.addToDesktop (0); e.setVisible (true); wait (300);
        auto* knob = dynamic_cast<Knob*> (find (e, [] (juce::Component& c) { auto* q = dynamic_cast<Knob*> (&c); return q != nullptr && q->id == "volume"; }));
        knob->setValue (6, juce::sendNotificationSync); const auto now = picture (*knob); wait (300);
        check (same (now, picture (*knob)) == 0 && ! motion::busy(), "with reduced motion a knob is simply where it is");
        e.openBrowser (Kind::Patch); check (! motion::busy(), "with reduced motion panels simply open"); e.closeOverlay(); wait (100); check (! motion::busy(), "and close");
        motion::overrideReduced (0);
    }
    {   // Sound: the same with a window full of moving controls as with no window at all
        auto play = [&] (bool shown)
        {
            Processor q; PresetBank b (q); for (auto& i : b.list (Kind::Patch)) if (i.name == "Uplift Sequence") { b.load (Kind::Patch, i); b.loadPattern (i); }
            const QuietIntro hush (q); std::unique_ptr<Editor> e; if (shown) { e = std::make_unique<Editor> (q); e->addToDesktop (0); e->setVisible (true); }
            q.setRateAndBufferSizeDetails (48000, 256); FakeHost host; q.setPlayHead (&host); q.prepareToPlay (48000, 256); juce::AudioBuffer<float> out (2, 256 * 400);
            for (int k = 0; k < 400; ++k)
            {
                if (k % 25 == 0) q.setValue ("f1_cutoff", 400.0f + (float) (k * 7 % 900) * 5);
                if (e != nullptr && k % 5 == 0) { if (k % 100 == 0) e->showTab (k / 100); wait (6); }
                juce::AudioBuffer<float> a (2, 256); juce::MidiBuffer m; if (k == 0) for (int n : { 57, 60, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0);
                host.ppq = k * 256 * host.bpm / (60.0 * 48000); q.processBlock (a, m); for (int c = 0; c < 2; ++c) out.copyFrom (c, k * 256, a, c, 0, 256);
            }
            q.setPlayHead (nullptr); return out;
        };
        const auto a = play (false), b = play (true); float apart = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) apart = juce::jmax (apart, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        check (a.getMagnitude (0, a.getNumSamples()) > 0.05f && apart < 1.0e-9f, "the sound is identical, sample for sample, while the window animates: " + juce::String (apart, 6));
    }
    motion::overrideReduced (-1); p.setValue ("volume", -6);
}

static void screenshots (const juce::File& dir)
{
    dir.createDirectory();
    Processor p; PresetBank bank (p);
    const QuietIntro quiet (p);
    bank.load (Kind::Patch, bank.list (Kind::Patch)[0]);
    Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight); e.setVisible (true);
    // Hold a chord with the patch running so the displays have something to show.
    p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    auto run = [&] (int blocks, bool noteOn)
    {
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && noteOn) for (int n : { 57, 60, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0); p.processBlock (b, m); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    };
    auto shot = [&] (const char* name) { png (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), dir.getChildFile (name)); };
    run (30, true); shot ("1-oscillators.png");
    e.showTab (1); run (10, false); shot ("2-effects.png");
    for (auto& i : bank.list (Kind::Patch)) if (i.name == "Uplift Sequence") { bank.load (Kind::Patch, i); bank.loadPattern (i); }
    e.showTab (2); run (40, true); shot ("3-sequencer.png");
    e.showTab (0); e.openBrowser (Kind::Patch); run (4, false); shot ("4-browser.png"); e.closeOverlay();
    std::function<void (juce::Component&, const juce::String&)> press = [&] (juce::Component& c, const juce::String& id) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::Button*> (k); b != nullptr && b->getComponentID() == id && b->onClick) { b->onClick(); return; } press (*k, id); } };
    p.presetName = "Hardstyle Anthem Kick"; e.openBrowser (Kind::Patch); press (e, "Percussion"); run (4, false); shot ("4b-percussion.png"); press (e, "Percussion/Snares"); run (4, false); shot ("4c-snares.png"); e.closeOverlay();
    e.openBrowser (Kind::Seq); press (e, "Drums"); run (4, false); shot ("4d-patterns.png"); e.closeOverlay();
    p.setValue ("o1_table", 7); e.openTableEditor (0); run (4, false); shot ("5-wavetable.png"); e.closeOverlay();
    for (auto& i : bank.list (Kind::Patch)) if (i.name == "Liquid Chrome") bank.load (Kind::Patch, i);
    e.showTab (3); e.matrix().showCables (false); run (60, true); shot ("7-matrix-list.png"); e.matrix().showCables (true); run (4, false); e.matrix().bay.settle(); run (40, false); shot ("7-matrix.png");
    int slot = 0; for (auto [src, dst, amt] : { std::tuple (4, (int) dFm, -0.4f), std::tuple (9, (int) dPitch, 0.1f), std::tuple (5, (int) dRes1, 0.35f), std::tuple (7, (int) dAmp, 0.3f), std::tuple (16, (int) dPan1, 0.6f), std::tuple (17, (int) dPan2, 0.5f), std::tuple (3, (int) dDist, -0.7f) }) routing::connect (p, src, dst, slot, amt);
    e.matrix().selection.set (0); run (40, false); e.matrix().bay.settle(); run (40, false); shot ("8-matrix-busy.png");
    { Hand h { e.matrix().bay }; h.press (PatchBay::outputJack (6)); h.drag (PatchBay::inputJack (dNoise) + juce::Point<float> (6, 4)); run (4, false); shot ("9-matrix-drag.png"); h.release(); } e.matrix().showCables (false); run (10, false); shot ("9b-matrix-list-busy.png");
    e.showTab (0); run (10, false); shot ("10-router-first-ten.png");
    { std::function<void (juce::Component&)> later = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::Button*> (k); b != nullptr && b->getButtonText() == "11-16" && b->isVisible()) { b->onClick(); return; } later (*k); } }; later (e); }
    run (10, false); shot ("11-router-later.png");
    p.initialise (Kind::Patch); e.showTab (3); run (20, false); shot ("12-matrix-empty.png"); e.showTab (0);
    for (auto& i : bank.list (Kind::Patch)) if (i.name == "Skybox Pad") bank.load (Kind::Patch, i);
    e.setSize (Editor::kWidth * 3 / 4, Editor::kHeight * 3 / 4); run (20, true); shot ("6-small.png");
}

// The screens that are new in version 8, on a real window because they only move while they can be seen.
// Pictures of what version 10 added
static void newestScreens (const juce::File& dir)
{
    dir.createDirectory(); Processor p; PresetBank bank (p); const QuietIntro quiet (p); Editor e (p); e.addToDesktop (0); e.setVisible (true); e.setSize (Editor::kWidth, Editor::kHeight);
    p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    auto run = [&] (int blocks, bool noteOn) { juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && noteOn) for (int n : { 45 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0); p.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (11); } };
    auto shot = [&] (const char* name) { png (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), dir.getChildFile (name)); };
    auto load = [&] (Kind k, const char* name, const juce::String& unit = {}) { for (auto& i : bank.list (k)) if (i.name == name) { bank.load (k, i, unit); return; } check (false, juce::String ("no preset ") + name); };
    e.showTab (Editor::tabSeq); run (30, false); shot ("80-seq-off.png");
    load (Kind::Seq, "Uplifting Hook"); run (30, false); shot ("81-seq-waiting.png"); p.pattern.set (laneGate, 2, 4); p.pattern.set (laneNote, 5, 24); p.pattern.set (laneOn, 5, 1); p.pattern.set (laneNote, 7, -20); p.pattern.set (laneOn, 7, 1); run (60, true); shot ("82-seq-playing.png");
    p.setValue ("seq_steps", 64); run (20, false); shot ("83-seq-64.png"); p.setValue ("seq_mode", 0); run (30, false); shot ("84-seq-off-full.png");
    e.showTab (Editor::tabFx); run (30, false); p.setValue (p.fxOnId (0), 1); p.setValue (p.fxOnId (3), 1); run (30, false); shot ("85-effects.png");
    e.showTab (Editor::tabOsc); load (Kind::Patch, "Velocity Keys"); e.openSampleEditor(); run (30, true); shot ("86-sampler-follows.png"); p.setValue ("smp_env", 1); p.setValue ("smp_s", 0.5f); p.setValue ("smp_a", 0.05f); run (30, true); shot ("87-sampler-own.png"); e.closeOverlay(); load (Kind::Patch, "Liquid Chrome"); run (30, true); shot ("88-main.png");
}
// Pictures of what version 9 added
static void newerScreens (const juce::File& dir)
{
    dir.createDirectory(); Processor p; PresetBank bank (p); const QuietIntro quiet (p); Editor e (p); e.addToDesktop (0); e.setVisible (true); e.setSize (Editor::kWidth, Editor::kHeight);
    p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    auto run = [&] (int blocks, bool noteOn) { juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && noteOn) for (int n : { 45, 57, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0); p.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (11); } };
    auto shot = [&] (const char* name) { png (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), dir.getChildFile (name)); };
    auto load = [&] (Kind k, const char* name, const juce::String& unit = {}) { for (auto& i : bank.list (k)) if (i.name == name) { bank.load (k, i, unit); return; } check (false, juce::String ("no preset ") + name); };
    e.showTab (Editor::tabOsc); run (20, false); shot ("60-init.png");
    p.setValue ("o1_on", 0); run (20, false); shot ("61-osc-off.png"); p.setValue ("o1_on", 1); p.setValue ("o2_on", 0); p.setValue ("fm", 0.3f); run (30, true); shot ("62-fm-only.png"); p.setValue ("o1_level", 0); run (40, true); shot ("63-silent.png");
    for (const char* n : { "Cathedral Choir", "Vocal Gate", "Frozen Glass", "Machine Garden", "Velocity Keys" }) { load (Kind::Patch, n); run (50, true); shot (("64-" + juce::String (n).replaceCharacter (' ', '-').toLowerCase() + ".png").toRawUTF8()); }
    load (Kind::Patch, "Liquid Chrome"); run (50, true); shot ("65-liquid.png");
    load (Kind::Patch, "Vocal Gate"); run (20, true); e.openLfoEditor (0); run (30, true); shot ("66-lfo-editor.png"); load (Kind::Shape, "Mountains", "1"); run (30, true); shot ("67-lfo-editor-curve.png");
    load (Kind::Patch, "Velocity Keys"); e.openSampleEditor(); run (40, true); shot ("68-sampler-keys.png"); load (Kind::Patch, "Dust in the Beam"); run (30, true); shot ("69-sampler-grains.png"); load (Kind::Patch, "Cathedral Choir"); run (30, true); shot ("70-sampler-loop.png");
    e.closeOverlay(); load (Kind::Patch, "Liquid Chrome"); e.showTab (Editor::tabMatrix); e.matrix().showCables (true); p.setValue ("mx9_src", 3); p.setValue ("mx9_dst", dSmpSpread); p.setValue ("mx9_amt", 0.4f); run (20, true); e.matrix().bay.settle(); run (40, false); shot ("73-cables.png"); e.showTab (Editor::tabOsc); e.openSampleEditor();
    p.setSampleSet (nullptr); run (20, false); shot ("71-sampler-empty.png"); e.openBrowser (Kind::Sampler, {}); run (30, false); shot ("72-browser.png");
}
static void newScreens (const juce::File& dir)
{
    dir.createDirectory(); Processor p; PresetBank bank (p); const QuietIntro quiet (p); Editor e (p); e.addToDesktop (0); e.setVisible (true); e.setSize (Editor::kWidth, Editor::kHeight);
    p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    auto run = [&] (int blocks, bool noteOn) { juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && noteOn) for (int n : { 45, 57, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0); p.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (16); } };
    auto shot = [&] (const char* name) { png (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), dir.getChildFile (name)); };
    auto load = [&] (const char* name) { for (auto& i : bank.list (Kind::Patch)) if (i.name == name) { bank.load (Kind::Patch, i); return; } check (false, juce::String ("no patch ") + name); };
    e.openSettings(); run (20, false);
    for (int i = 0; i < SettingsPanel::numPages; ++i) { auto& w = *e.settings(); w.panel.show (i); run (12, false); png (w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f), dir.getChildFile ("40-settings-" + juce::String (i) + ".png")); }
    e.closeSettings();
    {   // the long menus
        auto menuOf = [&] (juce::Component& from, std::function<bool (juce::ComboBox&)> want, const char* name)
        {
            std::function<juce::ComboBox* (juce::Component&)> find = [&] (juce::Component& c) -> juce::ComboBox* { for (auto* k : c.getChildren()) { if (! k->isVisible()) continue; if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && want (*b)) return b; if (auto* f = find (*k)) return f; } return nullptr; };
            auto* box = find (from); check (box != nullptr, name); if (box == nullptr) return; box->showPopup(); run (25, false); auto& d = juce::Desktop::getInstance(); auto* top = d.getComponent (d.getNumComponents() - 1); png (top->createComponentSnapshot (top->getLocalBounds()), dir.getChildFile (name)); juce::PopupMenu::dismissAllActiveMenus(); run (15, false);
        };
        e.showTab (Editor::tabMatrix); e.matrix().showCables (false); run (5, false); menuOf (e, [] (juce::ComboBox& b) { return b.getTitle().contains ("Target"); }, "50-menu-targets.png");
        e.showTab (Editor::tabFx); run (5, false); menuOf (e, [] (juce::ComboBox& b) { return b.getTitle() == "Distortion type"; }, "51-menu-distortion.png"); menuOf (e, [] (juce::ComboBox& b) { return b.getTitle().startsWith ("Effect in unit"); }, "52-menu-effects.png");
    }
    e.showTab (Editor::tabCore); run (20, false); shot ("20-core-off.png");
    load ("Orbital Throat"); run (50, true); shot ("21-core-vocal.png");
    load ("Hollow Cathedral"); run (90, true); shot ("22-core-hollow.png");
    load ("Steel Sun Lead"); run (50, true); shot ("23-core-metal.png");
    load ("String Theory"); run (14, true); shot ("24-core-string.png");
    load ("Meltdown Protocol"); run (60, true); shot ("25-core-extreme.png");
    e.showTab (Editor::tabFx);
    for (auto& i : bank.list (Kind::FxChainKind)) if (i.name == "Reese Rack") bank.load (Kind::FxChainKind, i);
    run (40, true); shot ("26-effects-rack.png");
    const int kinds[] = { dtTube, dtMultiband, dtRate, dtGrind, dtBits, dtFuzz, dtHalf, dtHarmonics, dtDiode, dtDigital };
    for (int i = 0; i < kNumFx; ++i) { const int u = kDefaultFxOrder[(size_t) i]; p.setFx (u, fxDist); p.setDistortionType (u, kinds[i]); p.setFxValue (u, Distortion::drive, 0.45f); p.setValue (p.fxOnId (u), 1); }
    p.setFx (fxReverb, fxEmpty); run (20, true); shot ("27-effects-ten-distortions.png");
    load ("Liquid Chrome"); e.showTab (Editor::tabMatrix); e.matrix().showCables (true); run (20, true); e.matrix().bay.settle(); run (10, false); shot ("28-cables.png");
    { Hand h { e.matrix().bay }; h.press (PatchBay::outputJack (3)); h.drag ({ 470, 50 }); run (14, false); shot ("29-cable-in-front.png"); h.drag (PatchBay::inputJack (dCoreX)); run (14, false); h.release(); run (30, false); shot ("30-cable-core.png"); }
    e.matrix().showCables (false);
}

// A window on the screen that is clicked and typed into through the operating system's side of JUCE, as a host would.
struct Seat
{
    Editor& e;
    juce::ComponentPeer& peer() { return *e.getPeer(); }
    static void wait (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    void mouse (juce::Point<float> p, bool down, int mods = 0)      // p is in window pixels
    {
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (mods | (down ? juce::ModifierKeys::leftButtonModifier : 0)); const auto t = juce::Time::currentTimeMillis();
        peer().handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p, juce::ModifierKeys (mods | (down ? juce::ModifierKeys::leftButtonModifier : 0)), 0.5f, 0, t);
    }
    void click (juce::Point<float> p) { mouse (p, false); mouse (p, true); mouse (p, false); }
    juce::Point<float> middle (juce::Component& c) { return e.getLocalPoint (&c, c.getLocalBounds().toFloat().getCentre()); }
    bool key (int code, juce::juce_wchar c = 0, int mods = 0) { return peer().handleKeyPress (juce::KeyPress (code, juce::ModifierKeys (mods), c)); }
    template <typename T> T* find (std::function<bool (T&)> want = [] (T&) { return true; }, juce::Component* in = nullptr)
    {
        for (auto* k : (in != nullptr ? in : &e)->getChildren()) { if (! k->isVisible()) continue; if (auto* t = dynamic_cast<T*> (k); t != nullptr && want (*t)) return t; if (auto* f = find<T> (want, k)) return f; }
        return nullptr;
    }
};
static bool anyNote (Processor& p) { for (int n = 0; n < 128; ++n) if (p.keyboard.isNoteOnForChannels (0xffff, n)) return true; return false; }

// The computer keyboard belongs to the host unless something here is being typed into, or it was switched on.
static void testHostKeyboard()
{
    Processor p; const QuietIntro quiet (p); PresetBank bank (p); auto& s = p.settings(); const auto kept = s.getValue ("typeToPlay"); s.removeValue ("typeToPlay");
    auto e = std::make_unique<Editor> (p); e->addToDesktop (0); e->setVisible (true); Seat seat { *e }; seat.wait (300);
    const juce::String letters ("awsedftgyhujkolp;zxcvbnmqri1234567890-=[],./ ");
    auto taken = [&] { juce::String out; for (auto c : letters) if (seat.key (c, c)) out << (c == ' ' ? juce::String ("space") : juce::String::charToString (c)); for (int c : { juce::KeyPress::returnKey, juce::KeyPress::leftKey, juce::KeyPress::rightKey, juce::KeyPress::upKey, juce::KeyPress::downKey, juce::KeyPress::deleteKey, juce::KeyPress::escapeKey, juce::KeyPress::F5Key }) if (seat.key (c)) out << " #" << c; for (int c : { 's', 'a', 'c', 'x' }) if (seat.key (c, 0, juce::ModifierKeys::ctrlModifier)) out << " ctrl+" << juce::String::charToString ((juce::juce_wchar) c); return out; };
    check (taken().isEmpty(), "a window that has just opened takes no keys");

    // Click everywhere, on every tab, except on buttons that open something
    for (int tab = 0; tab < 4; ++tab)
    {
        e->showTab (tab); seat.wait (60); juce::String wrong; int clicks = 0;
        for (float y = 9; y < Editor::kHeight; y += 23) for (float x = 7; x < Editor::kWidth; x += 31)
        {
            auto* c = e->getComponentAt (juce::Point<float> (x, y)); if (c == nullptr) continue;
            if (dynamic_cast<juce::TextButton*> (c) != nullptr || dynamic_cast<LfoScreen*> (c) != nullptr || (y < 64 && x < 320)) continue;
            seat.click ({ x, y }); ++clicks; juce::PopupMenu::dismissAllActiveMenus();
            if (auto* f = juce::Component::getCurrentlyFocusedComponent()) wrong << typeid (*f).name() << " ";
        }
        seat.wait (120); juce::PopupMenu::dismissAllActiveMenus(); seat.wait (60);
        check (clicks > 900 && wrong.isEmpty(), "tab " + juce::String (tab + 1) + ": no click anywhere takes the keyboard, " + juce::String (clicks) + " clicks " + wrong.substring (0, 200));
        check (taken().isEmpty(), "tab " + juce::String (tab + 1) + ": and every key goes on to the host " + taken());
    }
    check (! anyNote (p), "nothing was played"); bank.load (Kind::Patch, bank.list (Kind::Patch)[0]); e->showTab (0);

    // Menus still open, stay open and work, although nothing here has the focus
    { auto* c = seat.find<Choice>(); seat.click (seat.middle (*c)); seat.wait (900); check (c->isPopupActive() && juce::PopupMenu::dismissAllActiveMenus(), "a menu stays open without the keyboard"); seat.wait (150); check (taken().isEmpty(), "and when it closes the host has every key, " + taken()); }

    // Text boxes get their typing, and give the keyboard back afterwards
    e->openBrowser (Kind::Patch); seat.wait (250);
    check (! seat.key ('a', 'a') && ! seat.key (' ', ' '), "an open browser leaves letters and space to the host");
    auto* search = seat.find<juce::TextEditor> ([] (juce::TextEditor& t) { return t.getTextToShowWhenEmpty().startsWith ("Search"); }); seat.click (seat.middle (*search));
    check (seat.key ('k', 'k') && seat.key ('i', 'i') && search->getText() == "ki" && ! anyNote (p), "typing in the search box searches, got '" + search->getText() + "'");
    auto* list = seat.find<juce::ListBox>(); seat.click (e->getLocalPoint (list, juce::Point<float> (120, 50))); seat.wait (30);
    check (! seat.key ('k', 'k') && ! seat.key (' ', ' ') && search->getText() == "ki", "after choosing a preset the letters are the host's again"); const int was = list->getSelectedRow(); check (seat.key (juce::KeyPress::downKey) && list->getSelectedRow() == was + 1, "the arrow keys still step through the presets");
    check (seat.key (juce::KeyPress::escapeKey), "Escape closes the browser"); seat.wait (300); check (taken().isEmpty(), "closing it gives the keyboard back " + taken());
    auto* knob = seat.find<Knob> ([] (Knob& k) { return k.id == "volume"; }); (void) knob;

    // Switched on: letters play, everything else still goes through, and it can be switched off again
    auto* button = seat.find<juce::TextButton> ([] (juce::TextButton& b) { return b.getTitle().startsWith ("Play from"); });
    check (button != nullptr && button->getButtonText() == "Off", "it starts switched off"); seat.click (seat.middle (*button)); seat.wait (350);
    check (button->getButtonText() == "On" && s.getBoolValue ("typeToPlay"), "one click switches it on and it is remembered");
    juce::String missing, extra; for (auto c : juce::String ("awsedftgyhujkolp;")) if (! seat.key (c, c)) missing << juce::String::charToString (c); for (auto c : juce::String ("zxcvbnm1234567890 ")) if (seat.key (c, c)) extra << juce::String::charToString (c);
    check (missing.isEmpty() && extra.isEmpty(), "then the note keys are taken and no others " + missing + extra); check (! seat.key ('s', 0, juce::ModifierKeys::ctrlModifier) && ! seat.key ('a', 0, juce::ModifierKeys::commandModifier), "shortcuts are never notes");
    e->showTab (1); seat.click ({ 700, 500 }); check (seat.key ('a', 'a'), "it still works after clicking something else");
    seat.click (seat.middle (*button)); seat.wait (350); check (button->getButtonText() == "Off" && taken().isEmpty() && ! anyNote (p), "switched off, the host has every key again");
    p.setValue ("f1_cutoff", 5000); p.beginEdit(); p.setValue ("f1_cutoff", 800); check (seat.key ('z', 0, juce::ModifierKeys::ctrlModifier) && std::abs (p.value ("f1_cutoff") - 5000) < 5, "except Ctrl+Z, which undoes what was done here");
    s.setValue ("typeToPlay", true); e.reset(); { Editor again (p); Seat other { again }; auto* b = other.find<juce::TextButton> ([] (juce::TextButton& t) { return t.getTitle().startsWith ("Play from"); }); again.addToDesktop (0); again.setVisible (true); other.wait (350); check (b->getButtonText() == "On", "a new window keeps the choice"); }
    if (kept.isEmpty()) s.removeValue ("typeToPlay"); else s.setValue ("typeToPlay", kept);
}

// The number beside the pitch wheel against the pitch that comes out.
static void testBendReadout()
{
    static int slowest = 0;
    Processor p; const QuietIntro quiet (p); Editor e (p); e.addToDesktop (0); e.setVisible (true); Seat seat { e }; seat.wait (200);
    auto* wheel = seat.find<Wheel>(); auto* number = seat.find<BendReadout>(); check (wheel != nullptr && number != nullptr, "the wheel has a readout"); if (wheel == nullptr || number == nullptr) return;
    for (auto [id, v] : { std::pair ("o1_table", 3.0f), std::pair ("analog", 0.0f), std::pair ("f1_on", 0.0f), std::pair ("e1_s", 1.0f), std::pair ("e1_a", 0.001f), std::pair ("quality", 1.0f) }) p.setValue (id, v);
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);
    juce::AudioBuffer<float> b (2, 256); std::vector<float> out; auto play = [&] (int blocks, bool on = false) { out.clear(); for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (on && i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 69, 0.8f), 0); p.processBlock (b, m); for (int k = 0; k < 256; ++k) out.push_back (b.getSample (0, k)); } };
    auto hertz = [&] { double first = -1, lastAt = 0; int n = 0; for (size_t i = 1; i < out.size(); ++i) if (out[i - 1] < 0 && out[i] >= 0) { const double at = (double) i - out[i] / (out[i] - out[i - 1]); if (first < 0) first = at; else ++n; lastAt = at; } return n / (lastAt - first) * 48000; };
    play (40, true); play (200); const double centre = hertz(); check (std::abs (centre - 440) < 0.1, "the test tone is A4, " + juce::String (centre, 2)); check (BendReadout::text (number->semitones()) == "0.00", "at rest it reads 0.00");
    double worst = 0; int n = 0; const auto at = [&] (float v) { return e.getLocalPoint (wheel, juce::Point<float> (12, 68 * (1 - v))); };
    for (int range : { 0, 1, 2, 7, 12, 24 })
    {
        p.setValue ("bend", (float) range); seat.mouse (at (0.5f), false); seat.mouse (at (0.5f), true);
        for (float v : { 0.0f, 0.13f, 0.25f, 0.41f, 0.5f, 0.62f, 0.75f, 0.93f, 1.0f })
        {
            seat.mouse (at (v), true); play (30); play (200); const double heard = 12 * std::log2 (hertz() / centre); worst = juce::jmax (worst, std::abs (heard - number->semitones())); ++n;
            const float want = (v * 2 - 1) * (float) range; check (std::abs (number->semitones() - want) < 0.03f * (float) range + 0.001f, "range " + juce::String (range) + ", wheel at " + juce::String (v) + " reads " + BendReadout::text (number->semitones()));
            if (v > 0.99f || v < 0.01f) check (BendReadout::text (number->semitones()) == (range == 0 ? juce::String ("0.00") : (v > 0 ? "+" : "-") + juce::String (range) + ".00"), "at the end it reads the full range, " + BendReadout::text (number->semitones()));
        }
        if (range == 12) seat.wait (900);                       // the audio stops for a moment, just as the wheel is let go
        seat.mouse (at (1), false); if (range == 12) seat.wait (900); play (1); check (BendReadout::text (number->semitones()) == "0.00" && std::abs (p.pitchBend()) < 1.0e-6f, "let go, it springs back to 0.00");
    }
    check (worst < 0.01, "the number and the sounding pitch agree within a cent over " + juce::String (n) + " positions, worst " + juce::String (worst * 100, 2) + " cents");
    p.setValue ("bend", 2); seat.mouse (at (0.5f), false); seat.mouse (at (0.5f), true); seat.mouse (at (0.5f) - juce::Point<float> (0, 20), true, juce::ModifierKeys::shiftModifier); check (std::abs (number->semitones() - 0.1176f) < 0.03f, "Shift bends ten times finer, " + BendReadout::text (number->semitones()));
    seat.mouse (at (0.5f), false); play (20); seat.wait (400);
    auto reads = [&] (const char* t) { int ms = 0; for (; ms < 1500 && BendReadout::text (number->semitones()) != t; ms += 20) seat.wait (20); slowest = juce::jmax (slowest, ms); };
    { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::pitchWheel (1, 8192 - 2048), 0); p.processBlock (b, m); const auto justAfter = p.pitchBend(); reads ("-0.50"); for (int k = 0; k < 12; ++k) { seat.wait (20); if (BendReadout::text (number->semitones()) != "-0.50") { std::cout << "  lost after " << k * 20 << " ms, engine " << p.pitchBend() << " was " << justAfter << std::endl; break; } } check (BendReadout::text (number->semitones()) == "-0.50", "a bend from a real keyboard shows too, " + BendReadout::text (number->semitones())); m.clear(); m.addEvent (juce::MidiMessage::pitchWheel (1, 8192), 0); p.processBlock (b, m); reads ("0.00"); check (BendReadout::text (number->semitones()) == "0.00", "and returns, " + BendReadout::text (number->semitones()) + " engine " + juce::String (p.pitchBend())); }
    check (BendReadout::text (-0.004f) == "0.00" && BendReadout::text (-0.05f) == "-0.05" && BendReadout::text (1.996f) == "+2.00" && BendReadout::text (-11.5f) == "-11.50", "number format"); std::cout << "  an outside bend shows within " << slowest << " ms" << std::endl;
}

static void testMatrixList()
{
    Processor p; const QuietIntro quiet (p); PresetBank bank (p); p.settings().removeValue ("matrixView"); auto e = std::make_unique<Editor> (p); e->addToDesktop (0); e->setVisible (true); e->showTab (3); Seat seat { *e }; seat.wait (250);
    auto* list = seat.find<MatrixList>(); check (list != nullptr && list->isShowing(), "the matrix opens as a list"); if (list == nullptr) return;
    auto box = [&] (int row, const char* what) -> Choice* { for (auto* c : list->getChildren()) if (auto* b = dynamic_cast<Choice*> (c); b != nullptr && b->getTitle() == "Router " + juce::String (row) + " " + what) return b; return nullptr; };
    auto pick = [&] (int row, const char* what, int item) { box (row, what)->setSelectedId (item + 1, juce::sendNotificationSync); seat.wait (50); };
    auto button = [&] (int row, const juce::String& text) { juce::Component* found = nullptr; for (auto* c : list->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->isVisible() && b->getButtonText() == text && b->getY() > 42 + (row - 1) * 36 && b->getBottom() < 42 + row * 36) found = b; return found; };
    bool order = true; for (const char* w : { "Source", "Via" }) { const auto names = choices::sources(); auto* c = box (3, w); order = order && c->getNumItems() == names.size(); for (int i = 0; i < names.size(); ++i) order = order && c->getItemText (i) == names[i]; } check (order, "the grouped menus keep every entry in the parameter's order");

    pick (1, "Source", 2); check (routing::get (p, 0).src == 2 && std::abs (routing::get (p, 0).amt) < 1.0e-6f && ! routing::get (p, 0).active(), "a source on its own does nothing yet"); check (! box (1, "Via")->isVisible(), "and shows no controls that would do nothing");
    pick (1, "Target", dCut1); auto r = routing::get (p, 0); check (r.active() && r.dst == dCut1 && std::abs (r.amt - 0.25f) < 1.0e-4f, "source and target make a working route, amount " + juce::String (r.amt)); seat.wait (80); check (box (1, "Via")->isVisible() && button (1, "Both ways") != nullptr && button (1, "Clear") != nullptr, "and its other controls appear");
    p.undo(); check (! routing::get (p, 0).active() && std::abs (routing::get (p, 0).amt) < 1.0e-6f, "one undo takes that back"); p.redo(); check (routing::get (p, 0).active() && routing::get (p, 0).amt > 0.2f, "and redo returns it"); seat.wait (60);
    pick (1, "Target", dRevMix); check (routing::get (p, 0).dst == dRevMix && std::abs (routing::get (p, 0).amt - 0.25f) < 1.0e-4f, "the target can be changed and the amount stays"); pick (1, "Via", 9); check (routing::get (p, 0).via == 9, "it can be scaled by a second source");
    auto* bar = seat.find<Knob> ([] (Knob& k) { return k.id == "mx1_amt"; }, list); const auto grip = e->getLocalPoint (bar, juce::Point<float> (9 + 312 * 0.625f, 13));
    seat.mouse (grip, false); seat.mouse (grip, true); for (int i = 1; i <= 8; ++i) seat.mouse (grip - juce::Point<float> ((float) i * 312 * 0.05f, 0), true); seat.mouse (grip - juce::Point<float> (312 * 0.4f, 0), false);
    check (std::abs (routing::get (p, 0).amt + 0.55f) < 0.02f, "the amount follows the mouse, " + routing::percent (routing::get (p, 0).amt)); p.undo(); check (std::abs (routing::get (p, 0).amt - 0.25f) < 0.01f, "as one undo step"); seat.wait (60);
    seat.click (seat.middle (*button (1, "Both ways"))); check (! routing::get (p, 0).isBipolar(), "one click changes the direction"); seat.wait (450);
    p.setValue ("mx1_amt", 0); pick (1, "Source", 5); check (std::abs (routing::get (p, 0).amt) < 1.0e-6f, "an amount set to 0 on purpose stays 0"); p.setValue ("mx1_amt", -0.3f);
    p.setValue ("mx5_src", 3); p.setValue ("mx5_dst", dPan); check (std::abs (routing::get (p, 4).amt) < 1.0e-6f, "automation never sets an amount by itself");

    juce::MemoryBlock state; p.getStateInformation (state); Processor q; q.setStateInformation (state.getData(), (int) state.getSize()); bool same = true; for (int i = 0; i < kNumMatrix; ++i) { const auto a = routing::get (p, i), b = routing::get (q, i); same = same && a.src == b.src && a.dst == b.dst && a.via == b.via && a.pol == b.pol && std::abs (a.amt - b.amt) < 1.0e-4f; } check (same, "a session brings the list back");
    seat.wait (60); seat.click (seat.middle (*button (1, "Clear"))); check (routing::get (p, 0).src == 0 && routing::get (p, 0).dst == 0 && routing::get (p, 0).via == 0, "Clear empties the row"); p.undo(); r = routing::get (p, 0); check (r.src == 5 && r.dst == dRevMix && r.via == 9 && std::abs (r.amt + 0.3f) < 0.001f, "undo brings it back whole");
    for (const auto& i : bank.list (Kind::Patch)) if (i.name == "Turbine Spin-up") bank.load (Kind::Patch, i);
    seat.wait (100); bool shows = true; for (int i = 0; i < kNumMatrix; ++i) { r = routing::get (p, i); shows = shows && box (i + 1, "Source")->getSelectedItemIndex() == r.src && box (i + 1, "Target")->getSelectedId() == r.dst + 1 && box (i + 1, "Via")->getSelectedItemIndex() == r.via; } check (shows && routing::count (p) >= 9, "a preset's routes appear in the list");

    // The same routes as cables, and back
    seat.click (seat.middle (*seat.find<juce::TextButton> ([] (juce::TextButton& b) { return b.getButtonText() == "Cables"; }))); check (e->matrix().bay.isShowing() && ! list->isVisible(), "the cables are one click away"); seat.wait (100); e->matrix().bay.settle();
    bool attached = true; for (int i = 0; i < kNumMatrix; ++i) if (r = routing::get (p, i); r.active()) attached = attached && e->matrix().bay.cablePoint (i, 1).getDistanceFrom (PatchBay::inputJack (r.dst)) < 9; check (attached, "and show the same routes");
    e.reset(); e = std::make_unique<Editor> (p); check (e->matrix().bay.isVisible(), "the view is remembered"); e->matrix().showCables (false); p.settings().removeValue ("matrixView");
}

// Milliseconds to draw each page, and the panels that open over it.
static void paintCosts (bool parts)
{
    Processor p; PresetBank bank (p); const QuietIntro quiet (p); bank.load (Kind::Patch, bank.list (Kind::Patch)[0]);
    Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight); e.setVisible (true);
    auto cost = [&] (float scale) { double best = 1.0e9; for (int k = 0; k < 6; ++k) { const auto t = juce::Time::getMillisecondCounterHiRes(); e.createComponentSnapshot (e.getLocalBounds(), true, scale); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t); } return juce::String (best, 1).paddedLeft (' ', 7); };
    {
        for (float scale : { 1.0f, 2.0f })
        {
            for (int t = 0; t < 5; ++t) { e.showTab (t); std::cout << cost (scale); }
            {   // one picture of the sphere with what is behind it
                p.setValue ("core_on", 1); auto& ball = e.core().sphere; double best = 1.0e9; const auto area = e.core().getLocalArea (&ball, ball.getLocalBounds());
                for (int k = 0; k < 20; ++k) { ball.advance (0.033f); const auto t = juce::Time::getMillisecondCounterHiRes(); e.core().createComponentSnapshot (area, true, scale); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t); } std::cout << "  sphere" << juce::String (best, 1).paddedLeft (' ', 6); p.setValue ("core_on", 0);
            }
            if (parts)                                 // which components take the time
            {
                e.showTab (0); std::vector<std::pair<double, juce::String>> rows;
                std::function<void (juce::Component&)> each = [&] (juce::Component& c)
                {
                    double best = 1.0e9; for (int k = 0; k < 4; ++k) { juce::Image i (juce::Image::ARGB, juce::jmax (1, (int) ((float) c.getWidth() * scale)), juce::jmax (1, (int) ((float) c.getHeight() * scale)), true); juce::Graphics g (i); g.addTransform (juce::AffineTransform::scale (scale)); const auto t = juce::Time::getMillisecondCounterHiRes(); c.paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t); }
                    rows.push_back ({ best, juce::String (typeid (c).name()) + " " + c.getTitle() + " " + c.getBounds().toString() }); for (auto* k : c.getChildren()) if (k->isVisible()) each (*k);
                };
                each (e); std::sort (rows.rbegin(), rows.rend()); std::cout << std::endl; for (size_t i = 0; i < 12; ++i) std::cout << "    " << juce::String (rows[i].first, 2) << "  " << rows[i].second << std::endl;
            }
            e.showTab (0); e.openBrowser (Kind::Patch); std::cout << "  browser" << cost (scale); e.closeOverlay(); juce::MessageManager::getInstance()->runDispatchLoopUntil (300); std::cout << "  |";
        }
        std::cout << std::endl;
    }
}

static void introFrames (const juce::File& dir, double fps)
{
    dir.createDirectory();
    Processor p; const QuietIntro quiet (p); Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight);
    PresetBank bank (p); bank.load (Kind::Patch, bank.list (Kind::Patch)[0]);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const auto ui = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f);
    double worst = 0, sum = 0; int n = 0;
    for (; n / fps < intro::kSoundLength; ++n)
    {
        juce::Image img (juce::Image::ARGB, Editor::kWidth, Editor::kHeight, true);
        juce::Graphics g (img);
        g.drawImageAt (ui, 0, 0);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (n / fps < intro::kDoors + 0.70) Intro::draw (g, Editor::kWidth, Editor::kHeight, n / fps);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0; worst = juce::jmax (worst, ms); sum += ms;
        png (img, dir.getChildFile (juce::String (n).paddedLeft ('0', 4) + ".png"));
    }
    std::cout << n << " frames, average " << sum / n << " ms, worst " << worst << " ms" << std::endl;
}

// A scripted patching session, rendered frame by frame with the sound it makes.
static void matrixDemo (const juce::File& dir)
{
    dir.createDirectory();
    Processor p; const QuietIntro quiet (p); PresetBank bank (p); Editor e (p); e.setSize (Editor::kWidth, Editor::kHeight); e.setVisible (true);
    p.initialise (Kind::Patch);
    for (auto [id, v] : { std::pair ("o1_uni", 7.0f), std::pair ("o2_on", 1.0f), std::pair ("o2_uni", 5.0f), std::pair ("o2_oct", -1.0f), std::pair ("f1_cutoff", 900.0f), std::pair ("f1_res", 0.35f), std::pair ("e1_s", 0.9f), std::pair ("e1_r", 0.5f),
                          std::pair ("l1_sync", 1.0f), std::pair ("l1_div", 5.0f), std::pair ("l1_shape", 3.0f), std::pair ("l2_rate", 0.4f), std::pair ("e2_d", 0.35f), std::pair ("fx_rev_on", 1.0f), std::pair ("fx_dly_on", 1.0f), std::pair ("fx_dly_mix", 0.15f), std::pair ("volume", -11.0f) }) p.setValue (id, v);
    p.presetName = "Patch bay demo";
    e.showTab (3);
    e.matrix().showCables (true); auto& bay = e.matrix().bay; Hand h { bay }; const auto out = PatchBay::outputJack; const auto in = PatchBay::inputJack;
    constexpr int fps = 30, spf = 48000 / fps; FakeHost host; host.bpm = 140; p.setPlayHead (&host);
    p.setRateAndBufferSizeDetails (48000, spf); p.prepareToPlay (48000, spf);
    juce::AudioBuffer<float> sound (2, spf * fps * 24); sound.clear(); int frame = 0; juce::Point<float> cursor (560, 380);
    const int chords[4][4] = { { 45, 57, 60, 64 }, { 41, 57, 60, 65 }, { 48, 55, 60, 64 }, { 43, 55, 59, 62 } };
    auto roll = [&] (int frames, std::function<void (float)> act = {})
    {
        for (int k = 0; k < frames && (frame + 1) * spf <= sound.getNumSamples(); ++k, ++frame)
        {
            if (act) act (k == frames - 1 ? 1.0f : 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (k + 1) / (float) frames));
            juce::AudioBuffer<float> b (2, spf); juce::MidiBuffer m;
            const int bar = 51, c = frame / bar % 4, was = (c + 3) % 4;
            if (frame % bar == 0) { if (frame) for (int n : chords[was]) m.addEvent (juce::MidiMessage::noteOff (1, n), 0); for (int n : chords[c]) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.85f), 1); }
            host.ppq = frame * spf * host.bpm / (60 * 48000.0);
            p.processBlock (b, m); for (int ch = 0; ch < 2; ++ch) sound.copyFrom (ch, frame * spf, b, ch, 0, spf);
            bay.run (1.0 / fps); juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
            auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f); juce::Graphics g (img);
            juce::Path a; const auto q = cursor + juce::Point<float> (0, Editor::kHeader); a.startNewSubPath (q); a.lineTo (q.x, q.y + 17); a.lineTo (q.x + 4, q.y + 13); a.lineTo (q.x + 7, q.y + 19); a.lineTo (q.x + 10, q.y + 18); a.lineTo (q.x + 7, q.y + 12); a.lineTo (q.x + 12, q.y + 12); a.closeSubPath();
            g.setColour (juce::Colours::white); g.fillPath (a); g.setColour (juce::Colours::black); g.strokePath (a, juce::PathStrokeType (1));
            png (img, dir.getChildFile (juce::String (frame).paddedLeft ('0', 4) + ".png"));
        }
    };
    auto move = [&] (juce::Point<float> to, int n) { const auto from = cursor; roll (n, [&, from, to] (float t) { cursor = from + (to - from) * t; bay.mouseMove (h.event (cursor)); }); };
    auto carry = [&] (juce::Point<float> to, int n, float arc) { const auto from = cursor; roll (n, [&, from, to, arc] (float t) { cursor = from + (to - from) * t + juce::Point<float> (0, arc * std::sin (t * juce::MathConstants<float>::pi)); h.at = cursor; h.dragged = true; bay.mouseDrag (h.event (cursor)); }); };
    auto patch = [&] (juce::Point<float> a, juce::Point<float> b, int n, float arc) { move (a, 14); h.press (a); roll (3); carry (b, n, arc); roll (4); h.release(); roll (22); };
    roll (20);
    patch (out (1), in (dCut1), 36, 90);
    move (bay.cablePoint (0, 0.45f), 14); h.press (cursor); carry (cursor - juce::Point<float> (0, 60), 30, 0); roll (10); h.release(); roll (30);
    patch (out (2), in (dPan), 34, 70);
    patch (out (5), in (dPos2), 26, -40);
    patch (out (13), in (dRevMix), 34, 40);
    patch (in (dCut1), in (dDist), 26, 60);
    p.setValue ("fx_dist_on", 1); roll (24);
    move (in (dPos2), 14); h.press (cursor); roll (3); carry ({ 540, 250 }, 20, 0); h.release(); roll (30);
    move ({ 80, 480 }, 14); e.matrix().selection.set (0); roll (400);
    juce::AudioBuffer<float> cut (2, frame * spf); for (int ch = 0; ch < 2; ++ch) { cut.copyFrom (ch, 0, sound, ch, 0, frame * spf); cut.applyGainRamp (ch, frame * spf - 24000, 24000, 1, 0); }
    writeWav (dir.getChildFile ("sound.wav"), cut, 48000); p.setPlayHead (nullptr);
}

// Two pieces of music made only with factory sounds and factory patterns.
static void demos (const juce::File& dir)
{
    dir.createDirectory();
    constexpr double sr = 48000, bpm = 142; constexpr int block = 256; const double bar = 4 * 60 / bpm;
    auto find = [] (PresetBank& b, Kind k, const juce::String& n) { for (auto& i : b.list (k)) if (i.name == n) return i; jassertfalse; return PresetInfo(); };
    struct Part { const char* sound; const char* pattern; float db; int from, to; std::vector<std::vector<int>> keys; };       // one chord per two bars
    const std::vector<std::vector<int>> middle { { 60 } }, bass { { 33 }, { 33 }, { 29 }, { 31 } }, chords { { 57, 60, 64 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
    auto play = [&] (juce::AudioBuffer<float>& mix, const Part& part, std::vector<const char*> sounds)
    {
        Processor p; PresetBank bank (p); FakeHost host; host.bpm = bpm; p.setPlayHead (&host); p.setRateAndBufferSizeDetails (sr, block); p.prepareToPlay (sr, block);
        bank.load (Kind::Patch, find (bank, Kind::Patch, part.sound)); if (part.pattern != nullptr) bank.load (Kind::Seq, find (bank, Kind::Seq, part.pattern));
        int step = -1, shown = 0; std::vector<int> down; const float g = juce::Decibels::decibelsToGain (part.db);
        for (int pos = 0; pos + block <= mix.getNumSamples(); pos += block)
        {
            const double t = pos / sr / bar; juce::MidiBuffer m; juce::AudioBuffer<float> b (2, block); host.ppq = pos * bpm / (60 * sr);
            if (const int want = t < part.from || t >= part.to ? -1 : (int) t / 2; want != step)
            {
                for (int n : down) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                down.clear(); step = want;
                if (step >= 0) for (int n : down = part.keys[(size_t) step % part.keys.size()]) m.addEvent (juce::MidiMessage::noteOn (1, n, 1.0f), 0);
            }
            if (! sounds.empty() && (int) t / 2 != shown && (size_t) t / 2 < sounds.size()) bank.load (Kind::Patch, find (bank, Kind::Patch, sounds[(size_t) (shown = (int) t / 2)]));
            p.processBlock (b, m); for (int c = 0; c < 2; ++c) mix.addFrom (c, pos, b, c, 0, block, g);
        }
        p.setPlayHead (nullptr);
    };
    auto finish = [&] (juce::AudioBuffer<float>& mix, const char* name) { mix.applyGain (0.89f / juce::jmax (0.01f, mix.getMagnitude (0, mix.getNumSamples()))); mix.applyGainRamp (mix.getNumSamples() - 24000, 24000, 1, 0); writeWav (dir.getChildFile (name), mix, sr); };
    {
        juce::AudioBuffer<float> mix (2, (int) (17 * bar * sr)); mix.clear();
        for (const auto& part : std::vector<Part> { { "Hard Trance Four", "Kick with Pickup", 0, 0, 16, middle }, { "Offbeat Sizzle", "Offbeat Hats", -9, 2, 16, middle }, { "Closed Nine", "Rolling Hats", -13, 4, 16, middle },
                                                     { "Trance Layer Clap", "Clap on Two and Four", -6, 4, 16, middle }, { "Offbeat Hammer", "Rolling 16ths", -4, 4, 16, bass }, { "Conga Byte", "Tribal Percussion", -12, 8, 16, middle },
                                                     { "Crash Nova", nullptr, -9, 8, 9, middle }, { "Cascade 99", "Cascade 99", -5, 8, 16, chords } }) play (mix, part, {});
        finish (mix, "Drum kit demo.wav");
    }
    {
        juce::AudioBuffer<float> mix (2, (int) (17 * bar * sr)); mix.clear();
        play (mix, { "Cobalt Pluck", "Skyline Hook", 0, 0, 16, { { 57 } } }, { "Cobalt Pluck", "Nitro Hardcore", "Robot Tongue", "Vector Pizzicato", "Steel Cable Slap", "Mainstage Hyper", "Pixel Garden", "Sync Cathedral" });
        play (mix, { "Rolling Trance Kick", "Four on the Floor", -4, 0, 16, middle }, {});
        finish (mix, "Same pattern changing sounds.wav");
    }
}

// Projects saved by version 7 must sound exactly the same in this one. `write` ran in version 7.
static juce::uint64 fingerprint (const juce::AudioBuffer<float>& b) { juce::uint64 h = 1469598103934665603ull; for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) { juce::uint32 u; const float v = b.getSample (c, i); std::memcpy (&u, &v, 4); h = (h ^ u) * 1099511628211ull; } return h; }
static Rendered refRender (const juce::MemoryBlock& state)
{
    Processor p; p.setStateInformation (state.getData(), (int) state.getSize());
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);
    return render (p, { 45, 57, 64 }, 0.7, 1.1, 48000, 256, 0.85f, 0.02);
}
static void referenceProjects (const juce::File& dir, bool write)
{
    int byVoices = 0, byNoise = 0, byCore = 0;
    auto list = dir.getChildFile ("list.txt"); int same = 0, n = 0; juce::String out;
    if (write)
    {
        dir.createDirectory(); Processor p; PresetBank bank (p); juce::Random r (99);
        auto keep = [&] (const juce::String& name) { juce::MemoryBlock m; p.getStateInformation (m); const auto f = dir.getChildFile (juce::String (n++).paddedLeft ('0', 4) + ".bin"); f.replaceWithData (m.getData(), m.getSize()); out << f.getFileName() << "|" << juce::String::toHexString ((juce::int64) fingerprint (refRender (m).audio)) << "|" << name << "\n"; };
        for (const auto& i : bank.list (Kind::Patch)) if (i.isFactory()) { bank.load (Kind::Patch, i); p.setValue ("quality", (float) (n % 3)); keep (i.name); }
        for (const auto& i : bank.list (Kind::FxChainKind)) if (i.isFactory()) { bank.load (Kind::FxChainKind, i); keep ("chain " + i.name); }
        for (int k = 0; k < 80; ++k)
        {
            bank.load (Kind::Patch, bank.list (Kind::Patch)[(size_t) r.nextInt (200)]);
            for (auto* q : p.getParameters()) if (auto* w = dynamic_cast<juce::RangedAudioParameter*> (q); w->paramID.startsWith ("fx_")) w->setValueNotifyingHost (w->paramID.endsWith ("_on") ? (r.nextFloat() < 0.7f) : w->convertTo0to1 (w->convertFrom0to1 (r.nextFloat())));
            FxOrder o = kDefaultFxOrder; for (int i = 9; i > 0; --i) std::swap (o[(size_t) i], o[(size_t) r.nextInt (i + 1)]); p.setFxOrder (o); keep ("random chain " + juce::String (k));
        }
        for (int k = 0; k < 90; ++k)                             // what version 8 added: Core, effects in any unit, voicing
        {
            p.randomise (Kind::Patch); for (int u = 0; u < kNumFx; ++u) if (r.nextFloat() < 0.5f) { p.setFx (u, r.nextInt (kNumFx + 1)); if (p.fxIn (u) != fxEmpty) p.setValue (p.fxOnId (u), r.nextFloat() < 0.6f); if (p.fxIn (u) == fxDist) p.setDistortionType (u, r.nextInt (kNumDist)); }
            for (auto* id : { "voice_steal", "voice_alloc", "mono_priority", "uni_curve", "uni_stereo", "glide_mode", "glide_type", "noise_width", "o1_track", "o2_track", "glide", "voice_mode", "core_place" }) if (r.nextFloat() < 0.4f) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (q->convertFrom0to1 (r.nextFloat()))); }
            for (int i = 4; i < 9; ++i) { const auto m = "mx" + juce::String (i) + "_"; p.setValue (m + "src", (float) r.nextInt (kNumSources)); p.setValue (m + "dst", (float) r.nextInt (56)); p.setValue (m + "amt", r.nextFloat() * 0.8f - 0.4f); p.setValue (m + "pol", (float) r.nextInt (3)); }
            keep ("random version 8 sound " + juce::String (k));
        }
        list.replaceWithText (out); std::cout << n << " projects written" << std::endl; return;
    }
    for (const auto& line : juce::StringArray::fromLines (list.loadFileAsString()))
    {
        const auto bits = juce::StringArray::fromTokens (line, "|", {}); if (bits.size() < 3) continue;
        juce::MemoryBlock m; dir.getChildFile (bits[0]).loadFileAsData (m); ++n;
        const bool ok = juce::String::toHexString ((juce::int64) fingerprint (refRender (m).audio)) == bits[1]; same += ok; if (ok) { check (true, ""); continue; }
        Processor q; q.setStateInformation (m.getData(), (int) m.getSize());                      // version 13 centered three things. Anything else has to be as it was
        auto even = [&] (const char* id) { return juce::roundToInt (q.value (id)) % 2 == 0; }; const bool voices = (q.value ("o1_on") > 0.5f && even ("o1_uni")) || (q.value ("o2_on") > 0.5f && even ("o2_uni")) || (q.value ("smp_on") > 0.5f && even ("smp_uni")), noise = q.value ("noise_width") > 0.001f && q.value ("noise_width") < 0.999f, core = q.value ("core_on") > 0.5f;
        byVoices += voices; byNoise += noise; byCore += core; check (voices || noise || core, "older project sounds the same, or was off center: " + bits[2]);
    }
    std::cout << "  " << same << " of " << n << " older projects are identical to the last bit" << "; changed by even voices " << byVoices << ", noise width " << byNoise << ", Core " << byCore << std::endl;
}
static void dumpParams() { Patch d; forEachParam (d, [] (const ParamDef& q, float&) { std::cout << q.id << "|" << q.name << "|" << (int) q.type << "|" << q.min << "|" << q.max << "|" << q.def << "|" << q.centre << "|" << q.items.joinIntoString (",") << "|" << q.version << std::endl; }); }

#include "Version8.h"
#include "Version9.h"
#include "Version10.h"
#include "Version11.h"
#include "Version12.h"
#include "Version13.h"
#include "Version14.h"
#include "Version15.h"
#include "Version16.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    if (args[0] == "--new") { newScreens (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return failures; }
    if (args[0] == "--v10") { testVersion10 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--new12") { screens12 (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--v12") { testVersion12 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--v14") { testVersion14 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--dragcost") { testCableCost (args[1].isEmpty() ? juce::File() : juce::File (args[1])); return 0; }
    if (args[0] == "--v16") { testVersion16 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--v15") { testVersion15 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--menus") { menuPictures (juce::File (args[1])); return 0; }
    if (args[0] == "--new14") { screens14 (juce::File (args[1])); return 0; }
    if (args[0] == "--new16") { screens16 (juce::File (args[1])); return 0; }
    if (args[0] == "--reverbs") { reportReverbs(); return 0; }
    if (args[0] == "--v13") { testVersion13 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--sphere") { sphereCosts(); return 0; }
    if (args[0] == "--ball") { spherePicture (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--v11") { testVersion11 (args[1]); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--glow") { glowScreens (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--try") { trySounds (juce::File (args[1]), juce::File (args[2])); return 0; }
    if (args[0] == "--design") { design (juce::File (args[1]), juce::File::getCurrentWorkingDirectory().getChildFile (args[2])); return 0; }
    if (args[0] == "--browse") { browserScreens (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return failures; }
    if (args[0] == "--new10") { newestScreens (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return failures; }
    if (args[0] == "--new9") { newerScreens (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return failures; }
    if (args[0] == "--uicost")                                     // how much of a core the window takes while a sound plays
    {
        for (const char* name : { "Init", "Liquid Chrome", "Dust in the Beam", "Vocal Gate" })
        {
            Processor p; PresetBank bank (p); const QuietIntro quiet (p); for (auto& i : bank.list (Kind::Patch)) if (i.name == name) bank.load (Kind::Patch, i); p.setRateAndBufferSizeDetails (48000, 1600); p.prepareToPlay (48000, 1600);
            auto part = [&] (bool window) { std::unique_ptr<Editor> e; if (window) { e = std::make_unique<Editor> (p); e->setSize (Editor::kWidth, Editor::kHeight); e->addToDesktop (0); e->setVisible (true); juce::MessageManager::getInstance()->runDispatchLoopUntil (900); } const auto from = std::clock(); const double start = juce::Time::getMillisecondCounterHiRes();
                for (int k = 0; k < 90; ++k) { juce::AudioBuffer<float> b (2, 1600); juce::MidiBuffer m; if (k % 30 == 0) for (int n : { 45, 57, 64, 69 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0); if (k % 30 == 22) m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) juce::jmax (1.0, start + (k + 1) * 33.33 - juce::Time::getMillisecondCounterHiRes())); }
                return 100.0 * (double) (std::clock() - from) / CLOCKS_PER_SEC / (0.001 * (juce::Time::getMillisecondCounterHiRes() - start)); };
            const double without = part (false), with = part (true); std::cout << juce::String (name).paddedRight (' ', 20) << juce::String (without, 1) << "% sound, " << juce::String (with - without, 1) << "% window" << std::endl;
        }
        return 0;
    }
    if (args[0] == "--ui9") { testNewInterface(); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--v8")                                         // only what version 8 added
    {
        std::cout << "Distortion" << std::endl; testDistortion(); std::cout << "Rack" << std::endl; testRack(); std::cout << "Engine Core" << std::endl; testCore(); std::cout << "Real time" << std::endl; testRealTime(); std::cout << "Settings" << std::endl; testSettings();
        std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures;
    }
    if (args[0] == "--threads") { testThreads(); testRealTime(); testSamplerRealTime(); testSwaps(); testEqThreads(); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--core") { listenCore (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--v9")                                         // only what version 9 added
    {
        std::cout << "LFO shapes" << std::endl; testShapes(); std::cout << "Sampler" << std::endl; testSampler(); std::cout << "Sample files" << std::endl; testSampleFiles(); std::cout << "Sampler in real time" << std::endl; testSamplerRealTime(); std::cout << "New interface" << std::endl; testNewInterface();
        std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures;
    }
    if (args[0] == "--refwrite") { referenceProjects (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), true); return 0; }
    if (args[0] == "--refcheck") { referenceProjects (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), false); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--stages") { stageLeans(); return 0; }
    if (args[0] == "--balance") { reportBalance (args.size() > 1 ? args[1].getIntValue() : 4, args.size() > 2 ? args[2] : juce::String()); return 0; }
    if (args[0] == "--params") { dumpParams(); return 0; }
    if (args.contains ("--levels")) { levels(); return 0; }
    if (args[0] == "--bank") { renderBank (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), args[2]); return 0; }
    if (args[0] == "--demos") { demos (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--switching") { testSwitching(); return failures; }
    if (args[0] == "--shots") { screenshots (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--motion") { testMotion(); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--bend") { for (int i = 0; i < 25; ++i) testBendReadout(); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--use") { testHostKeyboard(); testBendReadout(); testMatrixList(); std::cout << passes << " passed, " << failures << " failed" << std::endl; return failures; }
    if (args[0] == "--paint") { paintCosts (args[1] == "parts"); return 0; }
    if (args[0] == "--intro") { introFrames (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), args[2].getDoubleValue()); return 0; }
    if (args[0] == "--matrix") { matrixDemo (juce::File::getCurrentWorkingDirectory().getChildFile (args[1])); return 0; }
    if (args[0] == "--midi")                                       // writes every factory pattern as a .mid file
    {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]);
        Processor p; PresetBank bank (p);
        for (const auto& info : bank.list (Kind::Seq))
        {
            if (! info.isFactory()) continue;
            p.initialise (Kind::Patch); bank.load (Kind::Seq, info);
            const bool low = info.category == "Bass" || info.category == "Acid";
            const auto held = info.category == "Drums" ? juce::Array<int> { 60 } : info.category == "Arp" ? juce::Array<int> { 57, 60, 64 } : low ? juce::Array<int> { 33 } : info.category == "Rhythm" ? juce::Array<int> { 57, 60, 64 } : juce::Array<int> { p.value ("seq_key") < 0.5f && p.value ("seq_scale") > 0.5f ? 60 : 57 };
            const auto f = dir.getChildFile (info.category).getChildFile (juce::File::createLegalFileName (info.name.replaceCharacter ('/', '-')) + ".mid");
            f.getParentDirectory().createDirectory(); f.deleteFile();
            juce::FileOutputStream out (f); Sequencer::exportMidi (p.currentPatch(), p.pattern, held, 145).writeTo (out);
        }
        return 0;
    }
    if (args[0] == "--wav")
    {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]); dir.createDirectory();
        writeWav (dir.getChildFile ("intro.wav"), intro::renderSound (48000), 48000);
        Processor p; PresetBank bank (p); int n = 0;
        for (const auto* name : { "Night Drive 138", "Chrome Dominator", "Cobalt Pluck", "Phrygian Machine", "Solar Flare 01", "Tracker Module 04", "Liquid Mercury", "Glass Staircase", "Euphoric Break", "Liquid Chrome" })
            for (const auto& info : bank.list (Kind::Patch))
                if (info.name == name)
                {
                    bank.load (Kind::Patch, info);
                    auto notes = info.category == "Lead" ? juce::Array<int> { 69 } : info.category == "Pluck" ? juce::Array<int> { 69, 72, 76 } : notesFor (info.category);
                    if (info.name == "Phrygian Machine" || info.name == "Liquid Mercury") notes = { 45 };
                    if (info.name == "Night Drive 138") notes = { 57 };
                    writeWav (dir.getChildFile ("demo" + juce::String (++n).paddedLeft ('0', 2) + ".wav"), render (p, notes, holdFor (info.category) > 2 ? 4.0 : 3.3, holdFor (info.category) > 2 ? 5.5 : 4.2).audio, 48000);
                }
        return 0;
    }
    std::cout << "Presets" << std::endl;            testPresets();
    std::cout << "Variety" << std::endl;            testVariety();
    std::cout << "Drums" << std::endl;              testDrums();
    std::cout << "Sequencer and presets" << std::endl; testSequencerKeepsPlaying();
    std::cout << "Switching" << std::endl;          testSwitching();
    std::cout << "Threads" << std::endl;            testThreads();
    std::cout << "State" << std::endl;              testState();
    std::cout << "Sound" << std::endl;              testSound();
    std::cout << "Sequencer" << std::endl;          testSequencer();
    std::cout << "Routing" << std::endl;            testRouting();
    std::cout << "Patch bay" << std::endl;          testPatchBay();
    std::cout << "MIDI learn and intro" << std::endl; testLearnAndIntro();
    std::cout << "Look" << std::endl;               testLook();
    std::cout << "Motion" << std::endl;             testMotion();
    std::cout << "Host keyboard" << std::endl;      testHostKeyboard();
    std::cout << "Bend readout" << std::endl;       testBendReadout();
    std::cout << "Matrix list" << std::endl;        testMatrixList();
    std::cout << "Distortion" << std::endl;         testDistortion();
    std::cout << "Effects rack" << std::endl;       testRack();
    std::cout << "Engine Core" << std::endl;        testCore();
    std::cout << "Real time" << std::endl;          testRealTime();
    std::cout << "Settings" << std::endl;           testSettings();
    std::cout << "LFO shapes" << std::endl;         testShapes();
    std::cout << "Sampler" << std::endl;            testSampler();
    std::cout << "Sample files" << std::endl;       testSampleFiles();
    std::cout << "Sampler in real time" << std::endl; testSamplerRealTime(); std::cout << "New interface" << std::endl; testNewInterface(); testVersion10 ({}); testVersion11 ({}); testVersion12 ({}); testVersion13 ({}); testVersion14 ({}); testVersion15 ({}); testVersion16 ({});
    std::cout << passes << " passed, " << failures << " failed" << std::endl;
    return failures == 0 ? 0 : 1;
}
