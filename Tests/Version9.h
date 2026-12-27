// Checks for what version 9 added: drawn LFO shapes, the sampler, and displays that tell the truth.
#pragma once
#include "../Source/Samples.h"

static SampleSet::Ptr setOf (std::vector<Zone> z) { auto s = std::make_shared<SampleSet>(); s->zones = std::move (z); s->name = "test"; return s; }
static Zone sineZone (double hz, double seconds, int root = 60, float gain = 0.5f, double rate = 44100)
{
    juce::AudioBuffer<float> b (1, (int) (seconds * rate)); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, gain * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate));
    Zone z; z.name = "sine"; z.sample = SampleData::create (b, rate, "sine"); z.root = root; return z;
}
// A processor with nothing but the sampler sounding
struct Bare
{
    Processor p;
    explicit Bare (SampleSet::Ptr s, int mode = 0) { p.initialise (Kind::Patch); p.setSampleSet (std::move (s)); for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "o1_on", 0 }, { "f1_on", 0 }, { "smp_on", 1 }, { "smp_level", 1 }, { "analog", 0 }, { "vel_amp", 0 }, { "e1_a", 0.001f }, { "e1_s", 1 }, { "e1_r", 0.02f }, { "volume", 0 }, { "smp_xfade", 0 } }) p.setValue (k, v); p.setValue ("smp_mode", (float) mode); }
    Rendered play (juce::Array<int> notes, double held, double total, float vel = 1, int block = 256) { return render (p, notes, held, total, 48000, block, vel); }
};
static double pitchOf (const juce::AudioBuffer<float>& b, int from, int n)              // by upward zero crossings
{
    int first = -1, last = -1, count = 0; for (int i = from + 1; i < from + n; ++i) if (b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0) { if (first < 0) first = i; else ++count; last = i; }
    return count > 0 ? 48000.0 * count / (last - first) : 0;
}
static float loudAt (const juce::AudioBuffer<float>& b, double seconds, double length = 0.03) { const int from = (int) (seconds * 48000), n = juce::jmin ((int) (length * 48000), b.getNumSamples() - from); return n > 0 ? 0.5f * (b.getRMSLevel (0, from, n) + b.getRMSLevel (1, from, n)) : 0; }

static void testShapes()
{
    LfoShape s; s.points = { { 0, -1, LfoShape::curve, 0.3f, 1, 0.6f, 0.9f }, { 0.4f, 0.8f, LfoShape::smooth }, { 0.6f, -0.2f, LfoShape::hold }, { 0.8f, 0.5f, LfoShape::line }, { 1, -0.5f } };
    check (std::abs (s.at (0) + 1) < 1e-4f && std::abs (s.at (0.4f) - 0.8f) < 1e-3f && std::abs (s.at (0.79f) + 0.2f) < 1e-4f && std::abs (s.at (0.9f)) < 1e-4f && std::abs (s.at (1) + 0.5f) < 1e-4f, "a drawn shape goes through its points");
    auto other = s; other.points[0].ay = -1; check (std::abs (other.at (0.1f) - s.at (0.1f)) > 0.2f && juce::approximatelyEqual (other.at (0.5f), s.at (0.5f)), "a handle bends its own segment only"); auto second = s; second.points[0].by = -1; check (std::abs (second.at (0.1f) - other.at (0.1f)) > 0.05f, "the two handles are independent");
    const auto t = s.table(); float worst = 0; for (int i = 0; i < 997; ++i) { const float x = (float) i / 997; if (std::abs (x - 0.8f) > 0.002f) worst = juce::jmax (worst, std::abs (lfoValue (kDrawnShape, x, t->data()) - s.at (x))); } check (worst < 0.01f, "the engine's table is the shape on the screen: " + juce::String (worst, 5));
    auto back = LfoShape::fromString (s.toString(), s.name); check (back == LfoShape::fromString (back.toString(), s.name) && std::abs (back.at (0.13f) - s.at (0.13f)) < 1e-3f, "a shape survives being stored");
    auto broken = LfoShape::fromString ("0.7,9 nan,1 0.2,-4,7 junk 0.1"); check (broken.points.front().x == 0 && broken.points.back().x == 1 && std::isfinite (broken.at (0.5f)), "nonsense becomes a valid shape");
    for (int k = 0; k < kNumLfoShapes; ++k) { float lo = 9, hi = -9; for (int i = 0; i < 4000; ++i) { const float v = lfoValue (k, i / 1000.0, t->data()); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } check (lo >= -1.0001f && hi <= 1.0001f && hi - lo > 1, choices::lfoShapes()[k] + " fills its range"); }
    juce::StringArray problems; for (int i = 0; i < PresetBank::factoryCount (Kind::Shape); ++i) PresetBank::factoryTree (Kind::Shape, i, {}, &problems); for (int i = 0; i < PresetBank::factoryCount (Kind::Sampler); ++i) PresetBank::factoryTree (Kind::Sampler, i, {}, &problems); check (problems.isEmpty(), "factory shapes and sampler presets are well formed: " + problems.joinIntoString ("; "));

    // Heard, not only seen: a drawn gate on the volume
    Processor p; p.initialise (Kind::Patch); p.setValue ("o1_table", 3); p.setValue ("f1_on", 0); p.setValue ("e1_s", 1); p.setValue ("analog", 0); p.setValue ("mx1_src", 1); p.setValue ("mx1_dst", dAmp); p.setValue ("mx1_amt", 1); p.setValue ("l1_rate", 2);
    LfoShape gate; gate.points = { { 0, 0, LfoShape::hold }, { 0.5f, -1, LfoShape::hold }, { 1, -1 } }; p.setShape (0, gate); p.setValue ("l1_shape", (float) kDrawnShape);
    auto a = render (p, { 60 }, 1.2, 1.3).audio; const float on = loudAt (a, 0.12), off = loudAt (a, 0.37); check (on > 0.05f && off < on * 0.02f, "a drawn gate opens and closes the sound: " + juce::String (on, 3) + ", " + juce::String (off, 4));
    p.setValue ("l1_phase", 0.5f); a = render (p, { 60 }, 1.2, 1.3).audio; check (loudAt (a, 0.12) < on * 0.02f && loudAt (a, 0.37) > on * 0.8f, "Phase starts it halfway"); p.setValue ("l1_phase", 0);
    p.setValue ("l1_mode", 1); a = render (p, { 60 }, 1.2, 1.3).audio; check (loudAt (a, 0.12) > on * 0.8f && loudAt (a, 0.62) < on * 0.02f && loudAt (a, 1.1) < on * 0.02f, "Once stays at the end");
    p.setValue ("l1_mode", 2); a = render (p, { 60 }, 1.2, 1.3).audio; check (loudAt (a, 0.37) < on * 0.02f && loudAt (a, 0.62) < on * 0.02f && loudAt (a, 0.87) > on * 0.8f, "Back and forth turns round"); p.setValue ("l1_mode", 0);
    p.setValue ("l1_sync", 1); p.setValue ("l1_div", 4); a = render (p, { 60 }, 1.2, 1.3).audio; check (loudAt (a, 0.10) > on * 0.8f && loudAt (a, 0.30) < on * 0.02f && loudAt (a, 0.53) > on * 0.8f, "tempo sync works with a drawn shape");

    // Stored with sounds and projects, on its own, and part of undo
    { juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); check (q.shape (0).points == p.shape (0).points, "a project keeps the drawn shape"); q.beginEdit(); q.setShape (0, s); q.undo(); check (q.shape (0).points == gate.points, "undo brings the shape back"); q.initialise (Kind::Patch); check (q.shape (0) == LfoShape(), "Init starts from the plain shape"); q.undo(); check (q.shape (0).points == gate.points, "and that can be undone too"); }
    { PresetBank bank (p); p.setShape (1, s); check (bank.save (Kind::Shape, "__v9 shape", "User", "", "2").wasOk(), "a shape is saved"); p.setShape (2, {}); bool found = false; for (const auto& i : bank.list (Kind::Shape, "3")) if (i.name == "__v9 shape") { found = true; bank.load (Kind::Shape, i, "3"); i.file.deleteFile(); } check (found && std::abs (p.shape (2).at (0.13f) - s.at (0.13f)) < 1e-3f && (int) p.value ("l3_shape") == kDrawnShape && p.shape (2).name == "__v9 shape", "and loads into another LFO"); }

    // Automation from versions 7 and 8 for the lists that grew
    {
        using W = juce::AudioProcessor::WrapperType; juce::AudioProcessor::setTypeOfNextNewPlugin (W::wrapperType_VST3); juce::PluginHostType::jucePlugInClientCurrentWrapperType = W::wrapperType_VST3; Processor v; juce::PluginHostType::jucePlugInClientCurrentWrapperType = W::wrapperType_Undefined; juce::AudioProcessor::setTypeOfNextNewPlugin (W::wrapperType_Undefined);
        auto put = [&v] (const char* id, float x) { v.apvts.getParameter (id)->setValueNotifyingHost (x); return (int) v.value (id); }; bool same = true;
        for (int i = 0; i < 32; ++i) same = same && put ("mx3_dst", (float) i / 31) == i;
        std::vector<int> eight (56, -1); for (int i = 0; i < 32; ++i) eight[(size_t) juce::roundToInt (i / 31.0 * 55)] = i; { int next = 32; for (auto& i : eight) if (i < 0) i = next++; } for (int k = 0; k < 56; ++k) same = same && put ("mx3_dst", (float) k / 55) == eight[(size_t) k];
        for (int i = 0; i < 7; ++i) same = same && put ("l2_shape", (float) i / 6) == i;
        for (int i = 0; i < 4; ++i) same = same && put ("fx_dist_type", (float) i / 3) == i; check (same, "automation from versions 7 and 8 still means the same");
        bool all = true; for (int i = 0; i < kNumDests; ++i) { v.setValue ("mx3_dst", (float) i); all = all && (int) v.value ("mx3_dst") == i; } for (int i = 0; i < kNumLfoShapes; ++i) { v.setValue ("l2_shape", (float) i); all = all && (int) v.value ("l2_shape") == i; } check (all, "and every item can be reached");
    }
}

static void testSampler()
{
    // Pitch, trigger, hold
    {
        Bare b (setOf ({ sineZone (440, 1.0, 69) })); auto r = b.play ({ 69 }, 0.05, 1.3); check (std::abs (pitchOf (r.audio, 4800, 24000) - 440) < 1, "a sample at its root plays at its own pitch: " + juce::String (pitchOf (r.audio, 4800, 24000), 2));
        check (loudAt (r.audio, 0.8) > 0.1f && loudAt (r.audio, 1.15) < 1e-4f, "One-shot plays to its end after the key is up, and then stops"); check (b.p.activeVoices() == 0, "and frees its voice");
        check (std::abs (pitchOf (b.play ({ 81 }, 0.05, 0.6).audio, 4800, 14000) - 880) < 2, "an octave up"); b.p.setValue ("smp_semi", -5); check (std::abs (pitchOf (b.play ({ 69 }, 0.05, 0.9).audio, 4800, 24000) - 329.63) < 1, "Semi"); b.p.setValue ("smp_semi", 0); b.p.setValue ("smp_track", 0); check (std::abs (pitchOf (b.play ({ 50 }, 0.05, 0.9).audio, 4800, 24000) - 440) < 1, "without key tracking every key plays the root"); b.p.setValue ("smp_track", 1);
        b.p.setValue ("smp_mode", 1); r = b.play ({ 69 }, 2.0, 2.4); check (loudAt (r.audio, 1.9) > 0.1f && loudAt (r.audio, 2.2) < 1e-3f, "Hold loop repeats while the key is down and stops when it is let go");
        b.p.setValue ("smp_mode", 0); b.p.setValue ("smp_start", 0.5f); r = b.play ({ 69 }, 0.05, 0.9); check (loudAt (r.audio, 0.4) > 0.1f && loudAt (r.audio, 0.6) < 1e-4f, "Start"); b.p.setValue ("smp_start", 0); b.p.setValue ("smp_end", 0.25f); check (loudAt (b.play ({ 69 }, 0.05, 0.9).audio, 0.35) < 1e-4f, "End");
        b.p.setValue ("smp_end", 1); b.p.setValue ("smp_level", 0.5f); const float half = loudAt (b.play ({ 69 }, 0.05, 0.5).audio, 0.2); b.p.setValue ("smp_level", 1); check (std::abs (loudAt (b.play ({ 69 }, 0.05, 0.5).audio, 0.2) / half - 2) < 0.03f, "Level");
        const auto x = b.play ({ 69 }, 0.05, 0.5, 1, 32).audio, y = b.play ({ 69 }, 0.05, 0.5, 1, 1024).audio; float d = 0; for (int i = 0; i < 20000; ++i) d = juce::jmax (d, std::abs (x.getSample (0, i) - y.getSample (0, i))); check (d < 1e-4f, "the same at any buffer size: " + juce::String (d, 6));
    }
    // Loops: a clean one stays clean, an unclean one is smoothed by the crossfade
    {
        auto z = sineZone (441, 1.0, 69); z.own = true; z.loopA = 0.25f; z.loopB = 0.75f; z.sample = SampleData::create ([] { juce::AudioBuffer<float> b (1, 44100); for (int i = 0; i < 44100; ++i) b.setSample (0, i, 0.5f * std::sin (juce::MathConstants<float>::twoPi * (float) (i % 100) / 100)); return b; }(), 44100, "s"); z.loopA = 11000 / 44100.0f; z.loopB = 33000 / 44100.0f;
        Bare b (setOf ({ z }), 1); auto edge = [] (const juce::AudioBuffer<float>& a, double from, double to) { float m = 0; for (int i = (int) (from * 48000); i < (int) (to * 48000); ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - 2 * a.getSample (0, i - 1) + a.getSample (0, i - 2))); return m; };
        const auto clean = b.play ({ 69 }, 2.4, 2.5).audio; const float calm = edge (clean, 0.1, 0.4), wrap = edge (clean, 0.6, 2.3); check (wrap < calm * 1.3f, "a loop on whole cycles has no seam: " + juce::String (wrap, 5) + " against " + juce::String (calm, 5));
        auto bad = z; bad.loopB = 33051 / 44100.0f; b.p.setSampleSet (setOf ({ bad })); const float click = edge (b.play ({ 69 }, 2.4, 2.5).audio, 0.6, 2.3); b.p.setValue ("smp_xfade", 0.6f); const float smoothed = edge (b.play ({ 69 }, 2.4, 2.5).audio, 0.6, 2.3); check (click > calm * 10 && smoothed < calm * 2, "the crossfade removes a click: " + juce::String (click, 4) + " to " + juce::String (smoothed, 5));
        auto whole = bad; whole.loopA = 0; b.p.setSampleSet (setOf ({ whole })); check (edge (b.play ({ 69 }, 2.4, 2.5).audio, 0.6, 2.3) < calm * 2, "also when the loop starts at the very beginning"); b.p.setValue ("smp_pingpong", 1); const auto bounce = b.play ({ 69 }, 2.4, 2.5).audio; check (finite (bounce) && loudAt (bounce, 2.2) > 0.1f, "back and forth keeps going");
        b.p.setValue ("smp_pingpong", 0); b.p.setValue ("smp_tail", 1); b.p.setValue ("e1_r", 3); const auto out = b.play ({ 69 }, 1.0, 3.0).audio; check (loudAt (out, 1.1) > 0.05f && loudAt (out, 2.4) < 1e-4f, "Play to the end leaves the loop when the key is let go");
    }
    // Reverse plays the same recording from the other side
    {
        juce::AudioBuffer<float> up (1, 24000); for (int i = 0; i < 24000; ++i) up.setSample (0, i, 0.6f * (float) i / 24000 * std::sin ((float) i * 0.06f)); Zone z; z.sample = SampleData::create (up, 48000, "ramp"); Bare b (setOf ({ z })); const auto f = b.play ({ 60 }, 0.6, 0.7).audio; b.p.setValue ("smp_reverse", 1); const auto r = b.play ({ 60 }, 0.6, 0.7).audio;
        check (loudAt (f, 0.05) < 0.3f * loudAt (f, 0.45) && loudAt (r, 0.45) < 0.3f * loudAt (r, 0.05), "Reverse");
    }
    // Zones: keys, velocities, layers, taking turns
    {
        auto low = sineZone (200, 1, 40), high = sineZone (600, 1, 80), hard = sineZone (1000, 1, 80); low.lo = 0; low.hi = 59; high.lo = hard.lo = 60; high.velHi = 90; hard.velLo = 91; low.root = 50; high.root = hard.root = 70; Bare b (setOf ({ low, high, hard }));
        auto hz = [&] (int note, float vel) { return pitchOf (b.play ({ note }, 0.05, 0.5, vel).audio, 4800, 12000); }; check (std::abs (hz (50, 0.5f) - 200) < 1 && std::abs (hz (70, 0.5f) - 600) < 2 && std::abs (hz (70, 1.0f) - 1000) < 3, "keys and velocity choose the sample");
        auto a = sineZone (300, 1), c = sineZone (900, 1); b.p.setSampleSet (setOf ({ a, c })); auto both = b.play ({ 60 }, 0.05, 0.6).audio; check (energyAt (both, 300, 48000, 4800, 9600) > 20 * energyAt (both, 500, 48000, 4800, 9600) && energyAt (both, 900, 48000, 4800, 9600) > 20 * energyAt (both, 500, 48000, 4800, 9600), "overlapping zones sound together");
        b.p.setValue ("smp_layer", 1); b.p.setRateAndBufferSizeDetails (48000, 256); b.p.prepareToPlay (48000, 256); std::vector<double> heard; for (int k = 0; k < 4; ++k) { juce::AudioBuffer<float> all (2, 256 * 40); for (int i = 0; i < 40; ++i) { juce::AudioBuffer<float> q (2, 256); juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); if (i == 2) m.addEvent (juce::MidiMessage::noteOff (1, 60), 0); if (i == 39) m.addEvent (juce::MidiMessage::allSoundOff (1), 200); b.p.processBlock (q, m); for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, i * 256, q, ch, 0, 256); } heard.push_back (pitchOf (all, 2400, 6000)); }
        check (std::abs (heard[0] - heard[2]) < 3 && std::abs (heard[1] - heard[3]) < 3 && std::abs (heard[0] - heard[1]) > 300, "or take turns"); b.p.setValue ("smp_layer", 0); check (b.play ({ 60 }, 0.05, 0.3).rms > 0, "zones"); Zone missing; missing.name = "gone"; b.p.setSampleSet (setOf ({ missing })); check (b.play ({ 60 }, 0.05, 0.3).peak < 1e-5f, "a zone without its file is silent");
    }
    // Played high, nothing folds back
    {
        juce::Random r (2); juce::AudioBuffer<float> b1 (1, 88200); for (int i = 0; i < 88200; ++i) b1.setSample (0, i, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 9000 * i / 44100)); Zone z; z.sample = SampleData::create (b1, 44100, "top"); Bare b (setOf ({ z })); const auto up = b.play ({ 60 + 22 }, 0.3, 0.4); check (up.rms < 0.01f, "a tone that would land above hearing is gone, not folded: " + juce::String (up.rms, 5)); check (b.play ({ 60 }, 0.3, 0.4).rms > 0.1f, "and is there at its own pitch");
    }
    // Unison
    {
        Bare b (setOf ({ sineZone (440, 2, 69) }), 1); const auto one = b.play ({ 69 }, 1.0, 1.1); b.p.setValue ("smp_uni", 6); b.p.setValue ("smp_detune", 0.6f); b.p.setValue ("smp_spread", 1); const auto six = b.play ({ 69 }, 1.0, 1.1); auto width = [] (const juce::AudioBuffer<float>& a) { double d = 0, s = 0; for (int i = 9600; i < 48000; ++i) { d += std::pow (a.getSample (0, i) - a.getSample (1, i), 2); s += std::pow (a.getSample (0, i) + a.getSample (1, i), 2); } return d / s; };
        check (width (one.audio) < 1e-6 && width (six.audio) > 0.05, "unison spreads across the speakers"); double least = 9, most = 0; for (int i = 0; i < 40; ++i) { const double l = loudAt (six.audio, 0.1 + i * 0.022, 0.02); least = juce::jmin (least, l); most = juce::jmax (most, l); } check (most > 1.4 * least, "and beats"); check (std::abs (db (six.rms, one.rms)) < 4, "without getting much louder");
        const auto before = fingerprint (b.play ({ 69 }, 0.3, 0.4).audio); b.p.setValue ("smp_uni_pos", 0.6f); const auto moved = fingerprint (b.play ({ 69 }, 0.3, 0.4).audio); b.p.setValue ("smp_uni_pitch", 0.8f); const auto pitched = fingerprint (b.play ({ 69 }, 0.3, 0.4).audio); check (before != moved && moved != pitched, "position and pitch variation change the stack"); b.p.setValue ("o1_uni", 4); check (b.p.value ("smp_uni") > 5, "and it is independent of the oscillators");
    }
    // Grains
    {
        auto sweep = [] { juce::AudioBuffer<float> a (1, 96000); double ph = 0; for (int i = 0; i < 96000; ++i) { ph += (300 + 900.0 * i / 96000) / 48000; a.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * ph)); } Zone z; z.sample = SampleData::create (a, 48000, "sweep"); return z; }();
        Bare b (setOf ({ sweep }), 2); auto set = [&] (const char* k, float v) { b.p.setValue (k, v); }; for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "smp_speed", 0 }, { "smp_spray", 0 }, { "smp_jitter", 0 }, { "smp_grain_pan", 0 }, { "smp_dens", 40 }, { "smp_size", 100 }, { "smp_pos", 0.5f } }) set (k, v);
        auto centre = [&] (double from) { const auto a = b.play ({ 60 }, 1.9, 2.0).audio; double best = 0, hz = 0; for (double f = 280; f < 1300; f += 10) if (const double e = energyAt (a, f, 48000, (int) (from * 48000), 14000); e > best) { best = e; hz = f; } return hz; };
        check (std::abs (centre (0.5) - 750) < 45 && std::abs (centre (1.4) - 750) < 45, "frozen grains stay at their place"); set ("smp_pos", 0.1f); check (std::abs (centre (0.5) - 390) < 45, "Position moves them"); set ("smp_speed", 1); set ("smp_pos", 0); const double early = centre (0.3), late = centre (1.4); check (std::abs (early - 500) < 90 && late > early + 350, "at speed 1 they follow the recording: " + juce::String (early) + ", " + juce::String (late)); set ("smp_speed", -1); set ("smp_pos", 0.99f); check (centre (0.3) > centre (1.4) + 350, "and backwards");
        set ("smp_speed", 0); set ("smp_pos", 0.5f); { b.p.setValue ("smp_semi", 12); const double up = centre (0.5); check (std::abs (up - 1300) < 260 || up > 1200, "pitch does not depend on speed"); b.p.setValue ("smp_semi", 0); }
        auto holes = [&] { const auto a = b.play ({ 60 }, 1.5, 1.6).audio; int quiet = 0, n = 0; for (double t = 0.3; t < 1.3; t += 0.005) { ++n; if (loudAt (a, t, 0.004) < 0.01f) ++quiet; } return (double) quiet / n; }; set ("smp_dens", 5); set ("smp_size", 40); const double sparse = holes(); set ("smp_dens", 60); set ("smp_size", 90); const double dense = holes(); check (sparse > 0.5 && dense < 0.25, "Density and Size: " + juce::String (sparse, 2) + ", " + juce::String (dense, 2));
        auto prints = [&] { return fingerprint (b.play ({ 60 }, 0.5, 0.6).audio); }; const std::vector<std::pair<const char*, float>> each { { "smp_spray", 0.6f }, { "smp_grain_pitch", 0.7f }, { "smp_grain_pan", 1 }, { "smp_jitter", 1 }, { "smp_window", 3 }, { "smp_dir", 1 }, { "smp_sync", 1 }, { "smp_reverse", 0 } };
        for (auto& [k, v] : each) { const auto was = prints(); const float old = b.p.value (k); set (k, v); if (! juce::approximatelyEqual (old, v)) check (prints() != was, juce::String (k) + " does something"); set (k, old); }
        set ("smp_uni", 8); set ("smp_dens", 200); set ("smp_size", 500); set ("smp_spray", 1); const auto thick = b.play ({ 48, 52, 55, 60, 64, 67, 72, 76, 79, 84 }, 1.5, 1.8); check (finite (thick.audio) && thick.peak < 8 && thick.peak > 0.05f, "ten notes of the densest cloud"); std::cout << "  densest cloud, ten notes: " << juce::String (100 * thick.seconds / 1.8, 1) << "% CPU" << std::endl; check (thick.seconds < 1.0, "and it is affordable");
    }
    // Every modulation target of the sampler moves something, and only while something is patched to it
    {
        auto noise = [] { juce::Random r (8); juce::AudioBuffer<float> a (2, 96000); float low = 0; for (int i = 0; i < 96000; ++i) { low += 0.2f * (r.nextFloat() * 2 - 1 - low); a.setSample (0, i, low * 2); a.setSample (1, i, low * 1.6f); } Zone z; z.sample = SampleData::create (a, 48000, "noise"); return z; }();
        Bare b (setOf ({ noise }), 2); b.p.setValue ("smp_uni", 3); b.p.setValue ("mx1_src", 18); auto prints = [&] { return fingerprint (b.play ({ 64 }, 0.4, 0.5).audio); };
        for (int d = dSmpLevel; d <= dSmpSpeed; ++d) { b.p.setValue ("mx1_dst", (float) d); b.p.setValue ("mx1_amt", 0); const auto was = prints(); b.p.setValue ("mx1_amt", d == dSmpLevel ? -0.5f : 0.4f); check (prints() != was, choices::dests()[d] + " can be modulated"); }
        b.p.setValue ("mx1_dst", dLfo3); b.p.setValue ("mx2_src", 3); b.p.setValue ("mx2_dst", dSmpPan); b.p.setValue ("mx2_amt", 1); b.p.setValue ("mx1_amt", 0); const auto was = prints(); b.p.setValue ("mx1_amt", 1); check (prints() != was, "LFO 3 rate can be modulated");
    }
    // Filters, one-shots beside oscillators, stealing, switching off
    {
        Bare b (setOf ({ sineZone (2000, 1.5, 60) })); const float open = b.play ({ 60 }, 0.05, 0.6).rms; b.p.setValue ("f1_on", 1); b.p.setValue ("f1_cutoff", 200); const float shut = b.play ({ 60 }, 0.05, 0.6).rms; b.p.setValue ("smp_route", 1); check (shut < 0.05f * open && b.play ({ 60 }, 0.05, 0.6).rms > 0.8f * open, "through the filters, or past them"); b.p.setValue ("smp_route", 0); b.p.setValue ("f1_on", 0);
        b.p.setValue ("polyphony", 3); juce::Array<int> many; for (int i = 0; i < 9; ++i) many.add (50 + i); check (finite (b.play (many, 0.05, 0.5).audio) && b.p.activeVoices() <= 3, "one-shots give up their voices when they run out"); b.p.setValue ("o1_on", 1); const auto both = b.play ({ 60 }, 0.2, 1.8); check (loudAt (both.audio, 1.0) > 0.05f, "the sample outlives the oscillator's envelope");
        b.p.setRateAndBufferSizeDetails (48000, 256); b.p.prepareToPlay (48000, 256); auto go = [&] (int n, bool on) { float m = 0; for (int i = 0; i < n; ++i) { juce::AudioBuffer<float> q (2, 256); juce::MidiBuffer mm; if (on && i == 0) { mm.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); mm.addEvent (juce::MidiMessage::noteOff (1, 60), 100); } b.p.processBlock (q, mm); m = q.getMagnitude (0, 256); } return m; }; go (100, true); check (go (1, false) > 0.05f, "sounding"); b.p.setSampleSet (setOf ({ sineZone (500, 1, 60) })); check (go (10, false) > 0.05f, "a note keeps its sample when the set is changed"); for (int i = 0; i < 4; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (120); check (go (4, false) > 0.05f, "also after the old set was tidied away"); b.p.setValue ("smp_on", 0); go (3, false); check (go (2, false) < 0.01f && b.p.activeVoices() == 0, "switching the sampler off ends it");
    }
}

static void testSampleFiles()
{
    using samples::noteFromName; check (noteFromName ("Piano C4") == 60 && noteFromName ("pad_F#2_loud") == 42 && noteFromName ("Bass-Bb1") == 34 && noteFromName ("Gs3 take 2") == 56 && noteFromName ("str_A-1") == 9 && noteFromName ("note_64") == 64, "note names in file names"); check (noteFromName ("Kick heavy") == -1 && noteFromName ("Clap3") == -1 && noteFromName ("FX 7") == -1, "and none where there is none");
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ht_v9"); dir.deleteRecursively(); dir.createDirectory();
    auto write = [&dir] (const juce::String& name, double hz, double seconds, int bits = 16, int channels = 1)
    {
        const auto f = dir.getChildFile (name); juce::AudioBuffer<float> b (channels, (int) (seconds * 44100)); for (int c = 0; c < channels; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.7f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / 44100 + c));
        std::unique_ptr<juce::OutputStream> out = f.createOutputStream(); juce::WavAudioFormat wav; if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (channels).withBitsPerSample (bits))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return f.getFullPathName();
    };
    juce::StringArray problems; std::vector<Zone> z; const juce::StringArray notes { write ("Keys C3.wav", 130.8, 0.5), write ("Keys C5.wav", 523.3, 0.5), write ("Keys C4 soft.wav", 261.6, 0.5), write ("Keys C4 xloud.wav", 261.6, 0.5, 24, 2) };
    check (samples::read (notes, z, problems).wasOk() && z.size() == 4 && problems.isEmpty(), "several files are read"); bool covered = true; for (int n = 0; n < 128; ++n) for (int v : { 1, 64, 127 }) { int hits = 0; for (auto& q : z) hits += q.holds (n, v); covered = covered && hits == 1; } check (covered, "and share the keyboard without gaps or overlaps");
    std::vector<Zone> kit; samples::read ({ write ("Kick.wav", 60, 0.2), write ("Snare.wav", 200, 0.2), write ("Hat.wav", 6000, 0.1) }, kit, problems); check (kit.size() == 3 && kit[0].lo == 48 && kit[0].hi == 48 && kit[2].lo == 50, "files without notes become a kit from C3 up");
    dir.getChildFile ("inst.sfz").replaceWithText ("// test\n<control> default_path=\n<global> volume=-3\n<group> lovel=1 hivel=64\n<region> sample=Keys C4 soft.wav lokey=c3 hikey=72 pitch_keycenter=60 loop_start=100 loop_end=5000 tune=-10\n<group> lovel=65 hivel=127\n<region> sample=Keys C4 xloud.wav key=62\n<region> sample=nothere.wav key=70\n");
    std::vector<Zone> sfz; problems.clear(); check (samples::read ({ dir.getChildFile ("inst.sfz").getFullPathName() }, sfz, problems).wasOk() && sfz.size() == 2 && problems.size() == 1, "an SFZ file is read, and what is missing is named"); if (sfz.size() == 2) check (sfz[0].lo == 48 && sfz[0].hi == 72 && sfz[0].root == 60 && sfz[0].velHi == 64 && sfz[0].own && std::abs (sfz[0].gain + 3) < 0.01f && std::abs (sfz[0].tune + 10) < 0.01f && sfz[1].lo == 62 && sfz[1].root == 62 && sfz[1].velLo == 65, "with keys, velocities, tuning, volume and loop");
    { dir.getChildFile ("text.wav").replaceWithText ("not audio"); Zone q; check (samples::read (dir.getChildFile ("text.wav"), q).failed(), "a file that is no audio is refused"); }

    // Projects carry the audio
    Processor p; p.setSampleSet (setOf (z)); p.setValue ("smp_on", 1); juce::MemoryBlock m; p.getStateInformation (m); dir.deleteRecursively(); Processor q; q.setStateInformation (m.getData(), (int) m.getSize());
    check (q.sampleSet() != nullptr && q.sampleSet()->zones.size() == 4, "a project keeps every zone"); if (q.sampleSet() != nullptr && q.sampleSet()->zones.size() == 4) { float worst = 0; bool same = true; for (size_t i = 0; i < 4; ++i) { const auto& a = p.sampleSet()->zones[i]; const auto& b = q.sampleSet()->zones[i]; same = same && b.sample != nullptr && a.lo == b.lo && a.hi == b.hi && a.root == b.root && a.velLo == b.velLo && a.sample->frames == b.sample->frames && a.sample->channels == b.sample->channels; if (b.sample != nullptr) for (int k = 0; k < juce::jmin (a.sample->frames, b.sample->frames); k += 7) worst = juce::jmax (worst, std::abs (a.sample->data (0, 0)[k] - b.sample->data (0, 0)[k])); } check (same && worst < 1.0f / 30000, "with its sound, even after the files are gone: " + juce::String (worst, 7)); }
    p.prefs->set ("embed", 2); { Processor t; auto zz = setOf ({ sineZone (300, 0.2) }); t.setSampleSet (zz); juce::MemoryBlock mm; t.getStateInformation (mm); Processor u; u.setStateInformation (mm.getData(), (int) mm.getSize()); check (u.sampleSet() != nullptr && u.sampleSet()->zones[0].sample != nullptr, "audio that has no file is stored whatever the setting"); } p.prefs->set ("embed", 0);
    p.beginEdit(); p.setSampleSet (nullptr); p.undo(); check (p.sampleSet() != nullptr && p.sampleSet()->zones.size() == 4, "undo brings samples back");
    // Sets made by the synth
    for (const auto& name : samples::builtins()) { const auto start = juce::Time::getMillisecondCounterHiRes(); const auto s = samples::builtin (name); const double ms = juce::Time::getMillisecondCounterHiRes() - start; check (s != nullptr && ! s->zones.empty(), name); if (s == nullptr) continue; float top = 0; bool ok = true; for (const auto& w : s->zones) { for (int i = 0; i < w.sample->frames; ++i) { const float v = w.sample->data (0, 0)[i]; ok = ok && std::isfinite (v); top = juce::jmax (top, std::abs (v)); } } bool whole = true; for (int n = 0; n < 128; ++n) for (int v : { 1, 127 }) { int hits = 0; for (const auto& w : s->zones) hits += w.holds (n, v); whole = whole && hits == 1; } std::cout << "  " << name << ": " << s->zones.size() << " samples, made in " << juce::roundToInt (ms) << " ms" << std::endl; check (ok && top > 0.3f && top < 1 && whole, name + " is complete"); }
    { Processor a; PresetBank bank (a); for (const auto& i : bank.list (Kind::Sampler)) if (i.isFactory()) { check (bank.load (Kind::Sampler, i), i.name); a.setValue ("smp_on", 1); a.setValue ("o1_on", 0); const auto r = render (a, { 60 }, 0.8, 1.0); check (finite (r.audio) && r.rms > 0.004f && r.peak < 3, "sampler preset " + i.name + " sounds: " + juce::String (r.rms, 4)); } juce::MemoryBlock mm; a.getStateInformation (mm); check (mm.getSize() < 200000, "a set made by the synth takes no room in a project: " + juce::String ((int) mm.getSize() / 1000) + " kB"); }
}

static void testSamplerRealTime()
{
    Processor p; PresetBank bank (p); p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); int count = 0;
    auto go = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; if (i % 12 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + (i * 7) % 40, 0.8f), 3); if (i % 12 == 5) m.addEvent (juce::MidiMessage::allNotesOff (1), 9); { Watch w; p.processBlock (b, m); } count += Watch::count(); } };
    for (const auto& i : bank.list (Kind::Sampler)) if (i.isFactory()) { bank.load (Kind::Sampler, i); p.setValue ("smp_on", 1); go (60); } LfoShape s; for (int i = 0; i < 30; ++i) { s.points[1].y = (float) i / 30; p.setShape (i % 3, s); p.setValue ("l1_shape", kDrawnShape); go (2); } check (count == 0, "the audio thread asks for no memory: " + juce::String (count));
    std::atomic<bool> stop { false }, bad { false }; std::thread audio ([&] { juce::AudioBuffer<float> a (2, 128); int k = 0; while (! stop) { juce::MidiBuffer m; if (++k % 20 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + k % 40, 0.8f), 0); if (k % 200 == 15) m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (a, m); if (! finite (a)) bad = true; } });
    juce::Random r (4); const auto until = juce::Time::getMillisecondCounter() + 2500; int swaps = 0; const auto all = bank.list (Kind::Sampler), forms = bank.list (Kind::Shape);
    while (juce::Time::getMillisecondCounter() < until) { bank.load (Kind::Sampler, all[(size_t) r.nextInt (PresetBank::factoryCount (Kind::Sampler))]); if (r.nextBool()) bank.load (Kind::Shape, forms[(size_t) r.nextInt (20)], juce::String (1 + r.nextInt (3))); if (r.nextInt (4) == 0) p.undo(); if (r.nextInt (6) == 0) p.setSampleSet (setOf ({ sineZone (300 + r.nextInt (500), 0.4) })); ++swaps; juce::MessageManager::getInstance()->runDispatchLoopUntil (3); }
    stop = true; audio.join(); check (! bad, "samples and shapes can be swapped " + juce::String (swaps) + " times while it plays");
}

// ---------------------------------------------------------------- The interface
struct Mouse
{
    juce::Component& c; juce::Point<float> down {}, at {}; bool dragged = false; juce::ModifierKeys keys { juce::ModifierKeys::leftButtonModifier };
    juce::MouseEvent event (juce::Point<float> p, int clicks = 1) { const auto now = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), p, keys, 0, 0, 0, 0, 0, &c, &c, now, down, now, clicks, dragged }; }
    void press (juce::Point<float> p, int clicks = 1) { down = at = p; dragged = false; c.mouseMove (event (p)); c.mouseDown (event (p, clicks)); }
    void to (juce::Point<float> p) { const auto from = at; dragged = true; for (int i = 1; i <= 6; ++i) { at = from + (p - from) * (i / 6.0f); c.mouseDrag (event (at)); } }
    void release() { c.mouseUp (event (at)); }
    void drag (juce::Point<float> a, juce::Point<float> b) { press (a); to (b); release(); }
    void click (juce::Point<float> p) { press (p); release(); }
    void twice (juce::Point<float> p) { click (p); press (p, 2); c.mouseDoubleClick (event (p, 2)); release(); }
};
template <typename T> static T* findIn (juce::Component& root, std::function<bool (T&)> want = {})
{
    for (auto* k : root.getChildren()) { if (! k->isVisible()) continue; if (auto* t = dynamic_cast<T*> (k); t != nullptr && (! want || want (*t))) return t; if (auto* t = findIn<T> (*k, want)) return t; }
    return nullptr;
}
static bool near9 (float a, float b, float d = 0.02f) { return std::abs (a - b) < d; }

static void testNewInterface()
{
    Processor p; const QuietIntro quiet (p); PresetBank bank (p); p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    Editor e (p); e.addToDesktop (0); e.setVisible (true); e.setSize (Editor::kWidth, Editor::kHeight);
    auto run = [&] (int blocks, int note = 0) { juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && note > 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0); if (i == 0 && note < 0) m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (11); } };
    auto knob = [&] (const juce::String& id) { return findIn<Knob> (e, [&] (Knob& k) { return k.id == id; }); };
    run (10);

    // Nothing on the main page covers anything else, in any mode of the sampler
    auto* page = findIn<OscPage> (e); check (page != nullptr, "the main page is there");
    for (int m = 0; m < 3; ++m) for (int sync = 0; sync < 2; ++sync)
    {
        p.setValue ("smp_mode", (float) m); p.setValue ("smp_sync", (float) sync); for (int i = 1; i < 4; ++i) p.setValue ("l" + juce::String (i) + "_sync", (float) sync); run (12); juce::StringArray wrong;
        std::function<void (juce::Component&)> look = [&] (juce::Component& c)
        {
            juce::Array<juce::Component*> all; for (auto* k : c.getChildren()) if (k->isVisible() && k->isAccessible() && dynamic_cast<SourceFrame*> (k) == nullptr && dynamic_cast<juce::Label*> (k) == nullptr) all.add (k);
            for (int i = 0; i < all.size(); ++i) { if (! c.getLocalBounds().contains (all[i]->getBounds())) wrong.add (all[i]->getTitle() + " sticks out"); for (int k = 0; k < i; ++k) { const auto over = all[i]->getBounds().getIntersection (all[k]->getBounds()); if (over.getWidth() > 2 && over.getHeight() > 12 && ! (dynamic_cast<Knob*> (all[i]) != nullptr && dynamic_cast<Knob*> (all[k]) != nullptr && over.getHeight() < 24)) wrong.add (all[i]->getTitle() + " over " + all[k]->getTitle()); } if (dynamic_cast<SamplerPanel*> (all[i]) != nullptr) look (*all[i]); }
        };
        look (*page); look (e.modulation()); check (wrong.isEmpty(), "sampler mode " + juce::String (m) + ": nothing overlaps on the main page: " + wrong.joinIntoString (", ").substring (0, 300));
    }
    p.setValue ("smp_mode", 0); p.setValue ("smp_sync", 0); for (int i = 1; i < 4; ++i) p.setValue ("l" + juce::String (i) + "_sync", 0);

    // On, off, silent, and off but still used
    {
        auto* one = findIn<TableDisplay> (*page); juce::Array<TableDisplay*> both; for (auto* c : page->getChildren()) if (auto* t = dynamic_cast<TableDisplay*> (c)) both.add (t); check (both.size() == 2 && one == both[0], "two oscillator displays");
        auto& smp = page->sampler().display(); using S = SourceState; p.initialise (Kind::Patch); p.setValue ("o2_on", 0); run (16);
        check (both[0]->source().what == S::on && both[1]->source().what == S::off && smp.source().what == S::off, "after Init only oscillator 1 is on");
        run (30, 57); check (both[0]->source().what == S::on && both[0]->source().level > 0.3f && both[1]->source().level < 0.01f, "the meter of the one that plays moves: " + juce::String (both[0]->source().level, 2));
        check (! knob ("o1_level")->dormant && knob ("o2_level")->dormant && page->sampler().isVisible(), "the knobs of the other are dark");
        p.setValue ("fm", 0.4f); run (10); check (both[1]->source().what == S::feeding && ! knob ("o2_semi")->dormant && knob ("o2_level")->dormant, "switched off, but driving FM"); p.setValue ("fm", 0);
        p.setValue ("o1_level", 0); run (10); check (both[0]->source().what == S::silent && both[0]->source().why == "Level is 0", "on at level 0 is not the same as off"); p.setValue ("o1_level", 0.8f);
        p.setValue ("smp_on", 1); run (10); check (smp.source().what == S::silent && smp.source().why == "No sample", "a sampler without a sample says so");
        p.setValue ("o1_on", 0); run (10); check (both[0]->source().what == S::off && knob ("o1_level")->dormant, "off is off"); Mouse { *both[0] }.click ({ 40, 40 }); run (10); check (p.value ("o1_on") > 0.5f, "a click on the dark display switches it on"); p.undo(); run (10); check (p.value ("o1_on") < 0.5f, "as one undo step");
        Mouse { *both[1] }.twice ({ 40, 40 }); run (10); check (p.value ("o2_on") > 0.5f && e.panel() == nullptr, "a double-click on it does not open the editor as well");
        // The filter is still open, so an oscillator that is on with everything closed after it is not called silent
        run (10, -1);
    }

    // Modulation: assigned is not the same as moving, and what is shown is what the engine does
    {
        p.initialise (Kind::Patch); int slot = 0; routing::connect (p, 1, dCut1, slot, 0.2f); p.setValue ("f1_cutoff", 900); p.setValue ("l1_rate", 2); run (120); auto* k = knob ("f1_cutoff"); const auto idle_ = k->modulation();
        check (idle_.count == 1 && idle_.tag == "L1" && idle_.colour == sourceColour (1) && idle_.glow < 0.01f, "an assigned knob is marked, and still while nothing plays");
        check (idle_.from < idle_.to && near9 (0.5f * (idle_.from + idle_.to), k->valueToProportionOfLength (900), 0.03f), "a source that swings both ways shows its range on both sides"); run (10, 57); float lo = 1, hi = 0, worst = 0, glow = 0;
        for (int i = 0; i < 60; ++i) { run (1); const auto& m = k->modulation(); lo = juce::jmin (lo, m.now); hi = juce::jmax (hi, m.now); glow = juce::jmax (glow, m.glow); const float real = (float) k->valueToProportionOfLength (juce::jlimit (20.0, 20000.0, 900 * std::exp2 (8.0 * p.liveMod (dCut1)))); worst = juce::jmax (worst, std::abs (m.now - real)); }
        check (glow > 0.6f && hi - lo > 0.2f && lo > idle_.from - 0.01f && hi < idle_.to + 0.01f, "while it plays the light runs through the range: " + juce::String (lo, 2) + " to " + juce::String (hi, 2) + " of " + juce::String (idle_.from, 2) + " to " + juce::String (idle_.to, 2)); check (worst < 0.12f, "and shows what the engine does, at most " + juce::String (worst, 3) + " behind");
        p.setValue ("mx" + juce::String (slot + 1) + "_pol", 1); routing::connect (p, 5, dCut1, slot, -0.3f); run (12); check (k->modulation().count == 2 && k->modulation().tag == "E2" && k->modulation().tag2 == "L1", "two sources, the stronger first: " + k->modulation().tag + " " + k->modulation().tag2); check (k->modulation().from < idle_.from + 0.02f, "the range covers both");
        p.initialise (Kind::Patch); p.setValue ("f1_env", 0.5f); p.setValue ("f1_cutoff", 900); run (10); check (k->modulation().count == 1 && k->modulation().tag == "E2" && k->modulation().to > k->modulation().from + 0.1f, "the Env 2 knob counts as modulation of the cutoff"); check (movedBy (p, 5).contains ("Cutoff 1") && movedBy (p, 4) == "Volume", "and envelope 2 says so");
        p.setValue ("f1_env", 0); run (10); check (k->modulation().count == 0, "nothing assigned, nothing shown"); run (10, -1);
    }

    // Drawing an LFO
    {
        p.initialise (Kind::Patch); e.openLfoEditor (0); run (10); auto* ed = dynamic_cast<LfoEditor*> (e.panel()); check (ed != nullptr, "the LFO editor opens"); if (ed == nullptr) return;
        auto& c = ed->drawing(); Mouse m { c }; auto at = [&] (float x, float y) { return c.toScreen (x, y); }; auto shape = [&] { return p.shape (0); };
        const auto sine = c.shape(); check (p.value ("l1_shape") < 0.5f && near9 (sine.at (0.25f), 1) && near9 (sine.at (0.125f), 0.7071f, 0.01f), "a standard shape is shown as a drawing and not changed by looking at it");
        c.apply (LfoShape()); check ((int) p.value ("l1_shape") == kDrawnShape && shape().points.size() == 3, "drawing switches the LFO to the drawing"); p.undo(); run (10); check (p.value ("l1_shape") < 0.5f, "undo brings the standard shape back"); c.apply (LfoShape()); run (10);
        m.drag (at (0.5f, 1), at (0.26f, 0.48f)); check (near9 (shape().points[1].x, 0.25f, 0.001f) && near9 (shape().points[1].y, 0.5f, 0.001f), "a dragged point snaps to the grid"); m.keys = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier); m.drag (at (0.25f, 0.5f), at (0.41f, 0.33f)); check (near9 (shape().points[1].x, 0.41f, 0.01f) && near9 (shape().points[1].y, 0.33f, 0.02f), "and with Alt it does not"); m.keys = juce::ModifierKeys::leftButtonModifier;
        m.drag (at (0.41f, 0.33f), at (1.4f, 0)); check (shape().points[1].x <= 1 && shape().points.back().x >= 1 && near9 (shape().points.back().y, -1), "points stay in order");
        c.apply (LfoShape()); m.twice (at (0.25f, 0.6f)); check (shape().points.size() == 4 && near9 (shape().at (0.25f), 0.625f, 0.01f), "a double-click adds a point"); m.twice (at (0.25f, 0.625f)); check (shape().points.size() == 3, "and removes it");
        // Bending, then each handle on its own
        m.drag (at (0.25f, 0), at (0.25f, 0.6f)); check (shape().points[0].join == LfoShape::curve && shape().at (0.25f) > 0.45f, "dragging a line bends it: " + juce::String (shape().at (0.25f), 2)); const auto bent = shape().points[0];
        m.drag (c.handle (0, false), c.handle (0, false) + juce::Point<float> (40, 60)); const auto after = shape().points[0]; check (std::abs (after.ax - bent.ax) > 0.05f && std::abs (after.ay - bent.ay) > 0.1f && near9 (after.bx, bent.bx, 1.0e-5f) && near9 (after.by, bent.by, 1.0e-5f), "one handle moves and the other stays");
        // A point added on a curve keeps the curve
        { const auto was = shape(); m.keys = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier); m.twice (at (0.2f, was.at (0.2f))); m.keys = juce::ModifierKeys::leftButtonModifier; float d = 0; for (int i = 0; i <= 500; ++i) d = juce::jmax (d, std::abs (was.at ((float) i / 500) - shape().at ((float) i / 500))); check (shape().points.size() == was.points.size() + 1 && d < 0.01f, "a point added on a curve does not change it, by " + juce::String (d, 4)); }
        c.setJoin (LfoShape::hold); check (shape().points[(size_t) c.selected()].join == LfoShape::hold, "the type of the chosen segment changes");
        // Every button, on several shapes
        auto press = [&] (const char* t) { auto* b = findIn<Action> (*ed, [&] (Action& a) { return a.getButtonText() == t; }); check (b != nullptr, t); if (b != nullptr) b->onClick(); };
        auto apart = [] (const LfoShape& a, const LfoShape& b, float by = 0) { float d = 0; int far_ = 0; for (int i = 0; i < 1000; ++i) { const float x = ((float) i + 0.5f) / 1000, y = x + by; if (std::abs (a.at (x) - b.at (y - std::floor (y))) > 0.02f) ++far_; d = juce::jmax (d, 0.0f); } return far_; };
        juce::Array<LfoShape> forms; for (int i = 0; i < kDrawnShape; ++i) forms.add (LfoShape::standard (i)); for (const auto& i : bank.list (Kind::Shape)) if (i.isFactory()) forms.add (LfoShape::fromString (PresetBank::factoryTree (Kind::Shape, i.factoryIndex, {}).getChildWithName ("LfoShape")["points"].toString()));
        juce::String bad; for (int k = 0; k < forms.size(); ++k)
        {
            const auto f = forms[k]; auto fail = [&] (const char* what, int n) { if (n > 12 + (int) f.points.size()) bad << what << " " << k << " (" << n << "), "; };
            c.apply (f); press ("Reverse"); { auto turned = f; int n = 0; for (int i = 0; i < 1000; ++i) if (std::abs (shape().at (((float) i + 0.5f) / 1000) - f.at (1 - ((float) i + 0.5f) / 1000)) > 0.02f) ++n; fail ("reverse", n); } press ("Reverse"); fail ("reverse twice", apart (f, shape()));
            c.apply (f); press ("Invert"); { int n = 0; for (int i = 0; i < 1000; ++i) if (std::abs (shape().at ((float) i / 1000) + f.at ((float) i / 1000)) > 0.02f) ++n; fail ("invert", n); }
            c.apply (f); press ("Shift"); fail ("shift", f.points.size() > 60 ? 0 : apart (shape(), f, -1.0f / (float) c.gridX));
            c.apply (f); press ("Fill range"); { float lo = 1, hi = -1; for (int i = 0; i <= 1000; ++i) { lo = juce::jmin (lo, shape().at ((float) i / 1000)); hi = juce::jmax (hi, shape().at ((float) i / 1000)); } if (lo > -0.99f || hi < 0.99f) bad << "range " << k << ", "; }
            c.apply (f); press ("Double"); if (f.points.size() < 32) { int n = 0; for (int i = 0; i < 1000; ++i) { const float x = ((float) i + 0.5f) / 1000, y = 2 * x - std::floor (2 * x); if (std::abs (shape().at (x) - f.at (y)) > 0.02f) ++n; } fail ("double", n); }
            c.apply (f); press ("To steps"); for (size_t i = 0; i + 1 < shape().points.size(); ++i) if (shape().points[i].join != LfoShape::hold) { bad << "steps " << k << ", "; break; }
        }
        check (bad.isEmpty(), "the shape buttons do what they say on " + juce::String (forms.size()) + " shapes: " + bad.substring (0, 300)); press ("Random"); press ("Start over"); check (shape().points.size() == 3, "start over");
        // Standard shapes as points match the standard shapes
        for (int k : { 0, 1, 2, 3, 4, 7, 8, 9, 10, 11, 12, 13, 14, 15 }) { const auto s = LfoShape::standard (k); int n = 0; for (int i = 0; i < 1000; ++i) { const float x = ((float) i + 0.5f) / 1000; if (std::abs (s.at (x) - lfoValue (k, x)) > 0.06f) ++n; } check (n < 40, "shape " + choices::lfoShapes()[k] + " as points matches, " + juce::String (n) + " of 1000 off"); }
        c.painting = true; m.press (at (0.01f, 0.5f)); m.to (at (0.99f, -0.5f)); m.release(); c.painting = false; check (shape().points.size() == 9 && shape().points[0].join == LfoShape::hold && shape().at (0.05f) > 0.3f && shape().at (0.95f) < -0.3f, "painting draws steps");
        for (int i = 0; i < LfoShape::kTable; i += 97) check (near9 (p.shapeTable (0)[i], shape().at ((float) i / LfoShape::kTable), 0.001f), "the engine plays what is drawn");
        // Save, use on another LFO, and in another instance
        auto* name = findIn<juce::TextEditor> (*ed); const juce::String own ("ht test shape"); name->setText (own); press ("Save shape"); const auto kept = shape(); PresetInfo mine; for (const auto& i : bank.list (Kind::Shape)) if (i.name == own) mine = i; check (mine.name == own && ! mine.isFactory(), "a drawn shape is saved");
        { Processor q; PresetBank other (q); check (other.load (Kind::Shape, mine, "3") && q.shape (2).points == kept.points && (int) q.value ("l3_shape") == kDrawnShape && q.shape (2).name == own, "and loads into another LFO of another instance"); } bank.remove (Kind::Shape, mine);
        { juce::MemoryBlock d; p.getStateInformation (d); Processor q; q.setStateInformation (d.getData(), (int) d.getSize()); check (q.shape (0) == shape(), "and is kept in the project"); }
        e.closeOverlay(); run (10);
    }

    // The sampler: waveform, zones, files
    {
        p.initialise (Kind::Patch); auto* bell = &page->sampler().display(); const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ht_v9ui"); dir.deleteRecursively(); dir.createDirectory(); juce::StringArray files;
        for (const char* n : { "Tone C3.wav", "Tone C4.wav", "Tone C5.wav" }) { const auto f = dir.getChildFile (n); juce::AudioBuffer<float> b (1, 44100); for (int i = 0; i < 44100; ++i) b.setSample (0, i, 0.6f * std::sin ((float) i * 0.05f)); std::unique_ptr<juce::OutputStream> out = f.createOutputStream(); juce::WavAudioFormat wav; if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (16))) w->writeFromAudioSampleBuffer (b, 0, 44100); files.add (f.getFullPathName()); }
        check (bell->isInterestedInFileDrag (files) && ! bell->isInterestedInFileDrag ({ "/x/readme.txt" }), "audio files can be dropped on it, others cannot"); bell->filesDropped (files, 10, 10); run (10); check (p.value ("smp_on") > 0.5f && p.sampleSet() != nullptr && p.sampleSet()->zones.size() == 3, "dropping files loads them and switches it on");
        p.setValue ("o1_on", 0); run (30, 60); check (bell->source().level > 0.2f && p.sampleView().count.load() > 0, "and it plays"); run (10, -1);
        p.setValue ("smp_mode", smpLoop); run (10); Mouse m { *bell }; const float w = (float) bell->getWidth(); auto grab = [&] (SampleDisplay::Handle h, float x) { m.press (bell->placeOf (h).toFloat()); m.to ({ x, bell->placeOf (h).toFloat().y }); m.release(); run (10); };
        grab (SampleDisplay::start, w * 0.2f); check (near9 (p.value ("smp_start"), 0.2f), "the start marker is dragged: " + juce::String (p.value ("smp_start"), 3)); grab (SampleDisplay::end, w * 0.8f); check (near9 (p.value ("smp_end"), 0.8f), "the end marker: " + juce::String (p.value ("smp_end"), 3));
        p.setValue ("smp_loop_from", 0.3f); p.setValue ("smp_loop_to", 0.7f); run (10); grab (SampleDisplay::loopFrom, w * 0.4f); grab (SampleDisplay::loopTo, w * 0.6f); check (near9 (p.value ("smp_loop_from"), 0.4f) && near9 (p.value ("smp_loop_to"), 0.6f), "both loop markers"); grab (SampleDisplay::loopFrom, w * 0.9f); check (p.value ("smp_loop_from") < p.value ("smp_loop_to"), "they cannot cross");
        m.click ({ w * 0.35f, 25 }); run (10); check (near9 (p.value ("smp_pos"), 0.25f, 0.03f), "a click elsewhere moves the position, " + juce::String (p.value ("smp_pos"), 2)); p.undo(); run (10); check (p.value ("smp_pos") < 0.01f, "as one undo step");
        e.openSampleEditor(); run (10); auto* ed = dynamic_cast<SampleEditor*> (e.panel()); check (ed != nullptr, "the sampler editor opens"); if (ed == nullptr) return; auto& map = ed->zones(); map.select (1); run (10); auto zone = [&] (int i) { return p.sampleSet()->zones[(size_t) i]; }; const auto first = zone (1); Mouse z { map };
        check (first.root == 60 && first.lo <= 60 && first.hi >= 60, "zones are spread around their roots"); auto area = map.areaOf (first); z.drag ({ area.getX() + 1, 60 }, { map.keyX (58) + 1, 60 }); check (zone (1).lo == 58 && zone (1).hi == first.hi, "the left edge sets the lowest key: " + juce::String (zone (1).lo));
        area = map.areaOf (zone (1)); z.drag ({ area.getRight() - 1, 60 }, { map.keyX (71), 60 }); check (zone (1).hi == 70, "the right edge the highest: " + juce::String (zone (1).hi)); area = map.areaOf (zone (1)); z.drag ({ area.getCentreX(), area.getY() + 1 }, { area.getCentreX(), area.getHeight() * 0.5f }); check (std::abs (zone (1).velHi - 63) < 4 && zone (1).velLo == 1, "the top edge the velocity: " + juce::String (zone (1).velHi));
        area = map.areaOf (zone (1)); const auto was = zone (1); z.drag (area.getCentre(), area.getCentre() + juce::Point<float> (map.keyX (12), 0)); check (zone (1).lo == was.lo + 12 && zone (1).hi == was.hi + 12 && zone (1).root == was.root + 12, "the middle moves the whole zone"); z.drag ({ map.keyX (zone (1).root) + 3, (float) map.getHeight() - ZoneMap::kKeys + 4 }, { map.keyX (64) + 3, (float) map.getHeight() - ZoneMap::kKeys + 4 }); check (zone (1).root == 64, "the marker on the keys sets the root: " + juce::String (zone (1).root));
        { int undos = 0; while (undos < 8 && zone (1).lo != first.lo) { p.undo(); ++undos; } check (undos == 5 && zone (1).root == first.root && zone (1).velHi == first.velHi, "each of those drags is one undo step, " + juce::String (undos)); } run (10);
        z.press ({ map.keyX (40) + 2, (float) map.getHeight() - 10 }); check (p.keyboard.isNoteOn (1, 40), "the keys below the map play"); z.release(); check (! p.keyboard.isNoteOn (1, 40), "and let go");
        auto press = [&] (const char* t) { auto* b = findIn<Action> (*ed, [&] (Action& a) { return a.getButtonText() == t; }); check (b != nullptr && b->isEnabled(), t); if (b != nullptr) b->onClick(); run (10); }; press ("Copy"); check (p.sampleSet()->zones.size() == 4 && map.selected() == 3, "a zone is copied"); press ("Remove"); check (p.sampleSet()->zones.size() == 3, "and removed"); map.filesDropped ({ files[0] }, 5, 5); run (10); check (p.sampleSet()->zones.size() == 4, "files dropped on the map are added"); press ("Spread over the keys");
        // Its own points: dragging the marker changes the zone and leaves the others alone
        map.select (0); map.edit ([] (Zone& q) { q.own = true; q.start = 0; q.end = 1; }); run (10); { auto& s = ed->display(); Mouse d { s }; const float before = p.value ("smp_start"); d.press (s.placeOf (SampleDisplay::start).toFloat()); d.to ({ (float) s.getWidth() * 0.3f, 7 }); d.release(); check (near9 (zone (0).start, 0.3f) && near9 (zone (1).start, 0) && near9 (p.value ("smp_start"), before, 1.0e-5f), "a zone can have points of its own: " + juce::String (zone (0).start, 3)); }
        for (int k = 0; k < 4; ++k) { map.select (0); if (p.sampleSet() != nullptr) press ("Remove"); } check (p.sampleSet() == nullptr, "removing every zone empties it"); run (12); e.closeOverlay(); run (10); dir.deleteRecursively();
    }
    // Every knob shown anywhere has a help text
    for (const auto* q : p.getParameters()) if (const auto* r = dynamic_cast<const juce::RangedAudioParameter*> (q)) if (const auto id = r->getParameterID(); id.startsWith ("smp_") || id.startsWith ("l1_")) check (helpFor (id).isNotEmpty(), id + " has a help text");
}
