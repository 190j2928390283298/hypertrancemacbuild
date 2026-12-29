// What version 12 added. Part of Tests.cpp.

// A host that plays in a loop. `split`: it ends a block exactly where the loop ends, as FL Studio does. Otherwise the block runs
// over the end and the next one says where the song is. `tells`: it reports its loop points. `jitter`: samples its position is off by.
struct Looper
{
    double bpm = 140, sr = 48000, from = 0, to = 0; bool split = true, tells = false; double jitter = 0; int block = 256;
    struct Note { juce::int64 at; int note; };
    std::vector<Note> play (const Patch& p, const Pattern& pat, double startPpq, juce::int64 keyAt, juce::int64 samples, int key = 60)
    {
        Sequencer s; s.prepare (sr); std::vector<Note> out; juce::Random r (5); const double beats = bpm / (60 * sr); double ppq = startPpq; juce::int64 at = 0;
        while (at < samples)
        {
            int n = block; if (to > from && split) n = (int) juce::jlimit (1.0, (double) block, std::ceil ((to - ppq) / beats - 1.0e-6));
            juce::MidiBuffer in, o; if (keyAt >= at && keyAt < at + n) in.addEvent (juce::MidiMessage::noteOn (1, key, 0.9f), (int) (keyAt - at));
            s.process (in, o, n, bpm, ppq + (jitter > 0 ? (r.nextDouble() * 2 - 1) * jitter * beats : 0.0), true, p, pat, tells ? Sequencer::Loop { from, to } : Sequencer::Loop());
            for (const auto m : o) if (m.getMessage().isNoteOn()) out.push_back ({ at + m.samplePosition, m.getMessage().getNoteNumber() });
            at += n; ppq += n * beats; if (to > from && ppq >= to - 1.0e-9) ppq = from + (ppq - to);
        }
        return out;
    }
};
static void testClock12()
{
    Processor base; base.setValue ("seq_mode", 1); base.setValue ("seq_rate", 3); Pattern pat; for (int s = 0; s < kMaxSteps; ++s) { pat.set (laneOn, s, 1); pat.set (laneNote, s, (float) (s % 60) - 30); }
    // As in the recording from FL Studio: an empty one-bar pattern repeats, the sequence is longer, and the key comes in the middle of the bar. Retrigger
    int wrong = 0, runs = 0; juce::String first;
    for (int steps : { 5, 16, 32, 48, 64 }) for (double bars : { 0.25, 1.0, 2.0, 3.0 }) for (double bpm : { 60.0, 128.0, 140.0, 174.0, 233.7 }) for (int block : { 32, 256, 1024 }) for (int kind = 0; kind < 4; ++kind)
    {
        base.setValue ("seq_steps", (float) steps); base.setValue ("seq_retrig", 1); const auto patch = base.currentPatch(); Looper h; h.bpm = bpm; h.block = block; h.to = 4 * bars; h.split = kind != 1; h.tells = kind == 2; h.jitter = kind == 3 ? 6 : 0;
        const double step = 0.25 * 60 * h.sr / bpm; const auto key = (juce::int64) (step * 1.37); const auto all = h.play (patch, pat, 0, key, (juce::int64) (step * (steps * 2 + 12))); ++runs; bool ok = (int) all.size() >= steps * 2 + 8;
        for (int i = 0; i < (int) all.size() && ok; ++i) { const int s = i % steps; ok = all[(size_t) i].note == 60 + (s % 60) - 30 && std::abs ((double) (all[(size_t) i].at - key) - i * step) < (kind == 3 ? 90 : 2); }
        if (! ok) { ++wrong; if (first.isEmpty()) first = juce::String (steps) + " steps, " + juce::String (bars) + " bars, " + juce::String (bpm) + " BPM, blocks of " + juce::String (block) + ", kind " + juce::String (kind) + ", " + juce::String ((int) all.size()) + " notes"; }
    }
    check (wrong == 0, "Retrigger plays every step in order through any loop of the host: " + juce::String (wrong) + " of " + juce::String (runs) + " wrong. " + first); std::cout << "  " << runs << " runs with a looping host in Retrigger" << std::endl;
    // Continue follows the song: in a loop the steps of that part repeat, each once
    wrong = runs = 0; first = {};
    for (int steps : { 16, 32 }) for (double bars : { 1.0, 1.5, 2.0 }) for (double bpm : { 90.0, 140.0, 171.3 }) for (int block : { 32, 480, 1024 }) for (int kind = 0; kind < 4; ++kind)
    {
        base.setValue ("seq_steps", (float) steps); base.setValue ("seq_retrig", 0); const auto patch = base.currentPatch(); Looper h; h.bpm = bpm; h.block = block; h.to = 4 * bars; h.split = kind != 1; h.tells = kind > 0; h.jitter = kind == 3 ? 12 : 0;
        const double step = 0.25 * 60 * h.sr / bpm; const auto all = h.play (patch, pat, 0, 0, (juce::int64) (step * 100)); ++runs; bool ok = std::abs ((int) all.size() - 100) <= 1; const int loop = (int) (bars * 16);
        for (int i = 0; i < (int) all.size() && ok; ++i) { const int s = (i % loop) % steps; ok = all[(size_t) i].note == 60 + (s % 60) - 30 && std::abs ((double) all[(size_t) i].at - i * step) < (kind == 3 ? 90 : 3); }
        if (! ok) { ++wrong; if (first.isEmpty()) first = juce::String (steps) + " steps, " + juce::String (bars) + " bars, " + juce::String (bpm) + " BPM, blocks of " + juce::String (block) + ", kind " + juce::String (kind) + ", " + juce::String ((int) all.size()) + " notes"; }
    }
    check (wrong == 0, "Continue repeats what the song repeats, no step left out or doubled: " + juce::String (wrong) + " of " + juce::String (runs) + " wrong. " + first);
    // Positions that are a little off, over a long time and at every rate
    for (int retrig : { 0, 1 }) for (int rate = 0; rate < 6; ++rate) for (int block : { 17, 64, 441 })
    {
        base.setValue ("seq_steps", 64); base.setValue ("seq_retrig", (float) retrig); base.setValue ("seq_rate", (float) rate); const auto patch = base.currentPatch(); Looper h; h.block = block; h.jitter = 25; h.bpm = 151.3; const double step = Sequencer::stepBeats (rate) * 60 * h.sr / h.bpm;
        const auto all = h.play (patch, pat, 0, 0, (juce::int64) (step * 300)); bool ok = std::abs ((int) all.size() - 300) <= 1; for (int i = 0; i < (int) all.size() && ok; ++i) ok = all[(size_t) i].note == 60 + ((i % 64) % 60) - 30;
        check (ok, "300 steps with a wobbling host, rate " + juce::String (rate) + ", blocks of " + juce::String (block) + (retrig ? ", Retrigger: " : ", Continue: ") + juce::String ((int) all.size()));
    }
    // Everything at once: big chords, eight repeats a step, long notes
    {
        base.setValue ("seq_steps", 16); base.setValue ("seq_rate", 3); base.setValue ("seq_retrig", 1); Pattern dense; for (int s = 0; s < 16; ++s) { dense.set (laneOn, s, 1); dense.set (laneRatchet, s, 8); }
        Sequencer s; s.prepare (48000); int on = 0, off = 0; const auto patch = base.currentPatch(); for (int b = 0; b < 1000; ++b) { juce::MidiBuffer in, o; if (b == 0) for (int k = 0; k < 24; ++k) in.addEvent (juce::MidiMessage::noteOn (1, 40 + k * 2, 0.8f), 0); if (b == 900) in.addEvent (juce::MidiMessage::allNotesOff (1), 0); s.process (in, o, 128, 125, b * 128 * 125 / (60.0 * 48000), true, patch, dense); for (const auto m : o) { on += m.getMessage().isNoteOn(); off += m.getMessage().isNoteOff(); } }
        check (on == 24 * 8 * 20, "24 notes with eight repeats a step: none is lost, " + juce::String (on) + " of " + juce::String (24 * 8 * 20)); juce::ignoreUnused (off);
    }
    // The song is moved while a key is held, stopped and started again
    {
        base.setValue ("seq_steps", 32); base.setValue ("seq_retrig", 1); const auto patch = base.currentPatch(); Sequencer s; s.prepare (48000); std::vector<int> notes; double ppq = 7.3; const double beats = 120 / (60.0 * 48000);
        for (int b = 0; b < 1400; ++b) { juce::MidiBuffer in, o; if (b == 3) in.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 40); if (b == 300) ppq = 211.13; if (b == 700) ppq = 1.9; s.process (in, o, 128, 120, ppq, true, patch, pat); ppq += 128 * beats; for (const auto m : o) if (m.getMessage().isNoteOn()) notes.push_back (m.getMessage().getNoteNumber()); }
        bool ok = notes.size() == 30; for (size_t i = 0; i < notes.size(); ++i) ok = ok && notes[i] == 30 + (int) (i % 32); check (ok, "Retrigger goes on through a jump of the song, " + juce::String ((int) notes.size()));
    }
}

// Through the whole plugin and its window: what is heard and what the playhead shows
static void testFlLoop12()
{
    Studio b; auto& p = b.p; p.setValue ("seq_mode", 1); p.setValue ("seq_steps", 32); p.setValue ("seq_retrig", 1); for (int s = 0; s < 32; ++s) p.pattern.set (laneOn, s, 1);
    b.host.playing = true; b.host.bpm = 140; std::vector<int> seen; double ppq = 0; for (int i = 0; i < 3000; ++i) { b.host.ppq = ppq; juce::AudioBuffer<float> a (2, 128); juce::MidiBuffer m; if (i == 60) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.9f), 11); p.processBlock (a, m); if (const int s = p.currentStep(); s >= 0 && (seen.empty() || seen.back() != s)) seen.push_back (s); ppq += 128 * 140 / (60.0 * 48000); if (ppq >= 4) ppq -= 4; }
    bool ok = seen.size() > 60; for (size_t i = 0; i < seen.size(); ++i) ok = ok && seen[i] == (int) (i % 32); check (ok, "the case from the recording: 32 steps over a one-bar loop run 1 to 32 and round again, " + juce::String ((int) seen.size()) + " steps");
}

static void testView12()
{
    Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabSeq); p.setValue ("seq_mode", 1); p.setValue ("seq_steps", 64); b.look(); auto& g = findIn<SeqPage> (*b.e)->notes(); auto settled = [&] { b.look (700); };
    for (int s = 0; s < 64; s += 3) { p.pattern.set (laneOn, s, 1); p.pattern.set (laneNote, s, (float) (s % 24) - 12); } settled();
    auto view = [&] { return std::tuple (g.stepsShown(), g.firstShown(), g.topNote()); }; auto same = [] (auto a, auto c) { return std::abs (std::get<0> (a) - std::get<0> (c)) < 0.01f && std::abs (std::get<1> (a) - std::get<1> (c)) < 0.01f && std::get<2> (a) == std::get<2> (c); };
    juce::Random r (3); int bad = 0, edits = 0;
    for (int k = 0; k < 12; ++k)
    {
        g.zoom (k % 3 == 0 ? 0.6f : 2.2f, 200 + r.nextFloat() * 300); g.scrollTo (r.nextInt (39) - 7); g.pan (r.nextFloat() * 40 - 20); settled(); const auto was = view();
        Mouse m { g }; const int s = juce::jlimit (0, 63, (int) g.firstShown() + 1 + r.nextInt (juce::jmax (1, (int) g.stepsShown() - 1))); m.click (g.placeOf (s, g.topNote() - 3 - r.nextInt (18))); ++edits; b.look (80); bad += ! same (was, view());
        const auto edited = p.pattern.values(); if (! p.undo()) ++bad; settled(); bad += ! same (was, view()) || p.pattern.values() == edited; p.redo(); settled(); bad += ! same (was, view()) || p.pattern.values() != edited;
    }
    check (bad == 0, "undo and redo change the notes and never the view, zoomed and scrolled " + juce::String (edits) + " ways: " + juce::String (bad)); while (p.undo()) {} settled(); const auto was = view(); while (p.redo()) {} settled(); check (std::get<2> (view()) == std::get<2> (was), "not even through the whole history");
    // A pattern that is loaded still comes into view
    { g.scrollTo (31); settled(); b.bank.load (Kind::Seq, b.bank.list (Kind::Seq)[0]); settled(); int in = 0, out = 0; for (int s = 0; s < 64; ++s) if (p.pattern.get (laneOn, s) > 0.5f) { const int n = (int) p.pattern.get (laneNote, s); (n <= g.topNote() && n > g.topNote() - StepGrid::kRowsShown ? in : out)++; } check (in > out, "a pattern that is loaded is brought into view"); }

    // The middle button moves the picture
    p.setValue ("seq_steps", 64); settled(); g.zoom (0.01f, 300); settled(); g.zoom (4, 400); settled(); g.scrollTo (10); settled(); const auto before = p.pattern.values(); const bool could = p.canUndo(); const auto start = view(); const float width = (float) g.getWidth() - 76, one = width / g.stepsShown();
    Mouse m { g }; m.keys = juce::ModifierKeys::middleButtonModifier;
    m.press ({ 400, 150 }); check (g.draggingView(), "the middle button takes hold"); m.to ({ 400 - 5 * one, 150 }); b.look (30); check (std::abs (g.firstShown() - std::get<1> (start) - 5) < 0.05f && g.topNote() == std::get<2> (start), "sideways: five steps, " + juce::String (g.firstShown() - std::get<1> (start), 2)); m.release(); check (! g.draggingView(), "and lets go");
    m.drag ({ 400, 150 }, { 400, 150 + 6.0f * StepGrid::kRowHeight }); check (g.topNote() == std::get<2> (start) + 6, "down: six higher rows come in, " + juce::String (g.topNote() - std::get<2> (start)));
    { const auto a = view(); m.drag ({ 500, 200 }, { 500 + 3 * one, 200 - 4.0f * StepGrid::kRowHeight }); check (std::abs (g.firstShown() - std::get<1> (a) + 3) < 0.05f && g.topNote() == std::get<2> (a) - 4, "both ways at once"); }
    { const float t = g.timeAt (450); m.press ({ 450, 120 }); bool under = true; for (float x : { 440.0f, 430.0f, 445.0f }) { m.to ({ x, 121 }); under = under && std::abs (g.timeAt (x) - t) < 0.05f; } m.release(); check (under, "the place that was taken hold of stays under the mouse"); }
    m.drag ({ 300, 100 }, { 9000, 9000 }); check (juce::exactlyEqual (g.firstShown(), 0.0f) && g.topNote() == kNoteHigh, "it stops at the first step and the highest note"); m.drag ({ 300, 100 }, { -9000, -9000 }); check (std::abs (g.firstShown() + g.stepsShown() - 64) < 0.01f && g.topNote() == kNoteLow + StepGrid::kRowsShown - 1, "and at the last and the lowest");
    // over notes, over the other lanes, and as a click: nothing is edited or heard
    for (int s = 0; s < 64; ++s) { const auto n = g.noteBounds (s); if (! n.isEmpty()) { m.click (n.getCentre()); m.drag (n.getCentre(), n.getCentre() + juce::Point<float> (30, 20)); } } for (float y : { 8.0f, 280.0f, 340.0f, 380.0f, 420.0f, 460.0f }) m.drag ({ 300, y }, { 260, y + 9 });
    b.run (3); check (p.pattern.values() == before && p.canUndo() == could && p.activeVoices() == 0, "it never edits, never fills Undo and never plays a note");
    { auto& d = findIn<SeqPage> (*b.e)->data(); Mouse q { d }; q.keys = m.keys; const int row = d.firstRow(); q.drag ({ 60, 200 }, { 60, 200 - 5.0f * TrackerView::kRow }); check (d.firstRow() == juce::jmin (row + 5, kMaxSteps - (d.getHeight() - TrackerView::kHead) / TrackerView::kRow) && p.pattern.values() == before, "in the list of steps it scrolls"); }
    // left and right as before
    { p.pattern.clear(); g.scrollTo (13); g.zoom (0.01f, 300); settled(); Mouse l { g }; l.click (g.placeOf (4, 5)); check (p.pattern.get (laneOn, 4) > 0.5f && (int) p.pattern.get (laneNote, 4) == 5, "left still places"); { const auto a = g.noteBounds (4).getPosition() + juce::Point<float> (1, 4); l.drag (a, a - juce::Point<float> (0, 4.0f * StepGrid::kRowHeight)); } check ((int) p.pattern.get (laneNote, 4) == 9, "and drags, " + juce::String (p.pattern.get (laneNote, 4)) + " on " + juce::String (p.pattern.get (laneOn, 4))); Mouse x { g }; x.keys = juce::ModifierKeys::rightButtonModifier; x.click (g.noteBounds (4).getCentre()); check (p.pattern.get (laneOn, 4) < 0.5f, "right still erases"); }
}

// Every control of every effect that can turn answers to the router, in its own unit and in another one
static void testTargets12()
{
    auto shapes = std::make_shared<ShapeAsset>(); shapes->a = FilterShape::builtin (FilterShape::builtins()[1]); shapes->b = FilterShape::builtin (FilterShape::builtins()[4]);
    auto room = [] { std::vector<float> h (24000); juce::Random r (9); for (size_t i = 0; i < h.size(); ++i) h[i] = (r.nextFloat() * 2 - 1) * std::exp (-(float) i / 5000.0f); return ImpulseAsset::make ({ h, h }, {}, 48000); }();
    int tried = 0; juce::StringArray deaf, names; const auto in = saws (72000);
    auto noisy = [&] { auto a = in; juce::Random r (4); for (int i = 0; i < a.getNumSamples(); ++i) { const float g = 1.4f * std::exp (-(float) (i % 24000) / 3200.0f); for (int c = 0; c < 2; ++c) a.setSample (c, i, a.getSample (c, i) * g + 0.02f * g * (r.nextFloat() * 2 - 1)); } return a; }();
    for (int id = 0; id < kNumFx; ++id) for (int unit : { id, (id + 3) % kNumFx })
    {
        const auto& t = fxType (id);
        for (int variant = 0; variant < (id == fxDist ? kNumDist : id == fxComp ? 3 : id == fxFilter ? (int) kNumFilterFx : id == fxReverb ? (int) kNumReverbs : 1); ++variant) for (int c = 0; c < (int) t.controls.size(); ++c)
        {
            const int dest = fxDest (unitLetter (unit), id, c); if (t.controls[(size_t) c].type != FxControl::Float) { check (dest == dOff, "a switch is no target"); continue; }
            if (t.controls[(size_t) c].steady) { check (dest == dOff, "nor is something that is prepared in advance"); continue; }
            check (dest != dOff, juce::String (t.name) + " " + t.controls[(size_t) c].name + " is a target");
            if ((id == fxFilter || id == fxReverb) && controlLabel (id, variant, c) == nullptr) continue;       // not shown, does nothing there
            if (id == fxDist) { const auto& info = distInfo (variant); if (c >= Distortion::x1 && info.extra[c - Distortion::x1] == nullptr) continue; if (c == Distortion::bias && ! info.bias) continue; if (c == Distortion::thr && ! info.threshold) continue; }
            const juce::String cid (t.controls[(size_t) c].id); if (id == fxComp && variant == cmClassic && t.controls[(size_t) c].version == 6) continue; if (id == fxComp && ((variant == cmOtt && (cid == "thr" || cid == "ratio")) || (variant == cmMultiband && cid == "depth") || (variant != cmClassic && cid == "gain"))) continue;
            auto run = [&] (float amount) { Bench b; for (int u = 0; u < kNumFx; ++u) b.patch.homeOn[u] = 0; b.load (unit, id); if (id == fxDist) b.distort (unit, variant, 0.45f); if (id == fxComp) b.set (unit, t.find ("mode"), (float) variant); if (id == fxFilter) { b.set (unit, flt::type, (float) variant); b.set (unit, flt::freq, 900); b.set (unit, flt::res, 0.4f); if (variant == ffBands) for (int k = 0; k < 8; ++k) b.set (unit, flt::band1 + k, k % 2 ? -9.0f : 9.0f); b.chain.give (unit, shapes); } if (id == fxReverb) { b.set (unit, rev::type, (float) variant); b.set (unit, rev::mix, 0.4f); b.set (unit, rev::decay, 2); if (cid == "lf") b.set (unit, rev::low, 8); if (cid == "hf") b.set (unit, rev::high, 8); b.chain.give (unit, room); } if (id == fxDelay && cid == "time") b.set (unit, t.find ("sync"), 0); if (id == fxDelay) b.set (unit, t.find ("mix"), 0.5f); if (cid == "lf") b.set (unit, t.find ("lg"), 8); if (cid == "mf" || cid == "mq") b.set (unit, t.find ("mg"), 8); if (cid == "hf") b.set (unit, t.find ("hg"), 8); if (id == fxEq && cid == "mix") b.set (unit, t.find ("mg"), 8); b.mods[dest] = amount; auto a = noisy; b.run (a); return a; };
            const float def = t.controls[(size_t) c].to01 (t.controls[(size_t) c].def); const auto a = run (0), z = run (def > 0.5f ? -0.3f : 0.3f); double diff = 0, all = 0; for (int i = 6000; i < 72000; ++i) for (int k = 0; k < 2; ++k) { diff += std::pow ((double) a.getSample (k, i) - z.getSample (k, i), 2); all += std::pow ((double) a.getSample (k, i), 2); } ++tried;
            if (diff < all * 1.0e-7) deaf.add (juce::String (t.name) + (id == fxDist ? " " + juce::String (distInfo (variant).name) : id == fxComp ? " mode " + juce::String (variant) : id == fxFilter ? " " + juce::String (filterFxInfo (variant).name) : id == fxReverb ? " " + juce::String (reverbInfo (variant).name) : juce::String()) + " " + t.controls[(size_t) c].name + (unit == id ? "" : " elsewhere"));
        }
    }
    check (deaf.isEmpty(), "every control of every effect moves the sound when it is modulated: " + deaf.joinIntoString (", ").substring (0, 700)); std::cout << "  " << tried << " effect controls modulated" << std::endl;

    // On the page: each knob that is shown is offered, takes an LFO, an envelope and a macro, shows it, and names it
    Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabFx); b.look(); int knobs = 0, bad = 0; juce::StringArray which;
    for (int round = 0; round < 3; ++round)
    {
        if (round == 1) { p.setCompressorMode (fxComp, cmMultiband); } if (round == 2) { p.setCompressorMode (fxComp, cmOtt); p.setFx (fxPhaser, fxReverb); p.setFx (fxFlanger, fxEq); p.setDistortionType (fxDist, dtMultiband); } b.look (150);
        std::vector<Knob*> all; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) if (k->isVisible()) { if (auto* q = dynamic_cast<Knob*> (k)) all.push_back (q); else find (*k); } }; find (*findIn<FxPage> (*b.e));
        for (auto* k : all)
        {
            ++knobs; if (! k->targets().valid()) { ++bad; which.add (k->id); continue; } const int dest = k->targets().dests[0]; int slot = 0; const int src = std::array<int, 3> { 1, 6, 12 }[(size_t) (knobs % 3)];
            if (routing::connect (p, src, dest, slot) != routing::Result::ok) { ++bad; which.add (k->id + " did not connect"); continue; } const auto name = p.destName (dest); if (name.contains ("unused") || name.startsWith ("FX A") || ! describeModulation (p, src).contains (name)) { ++bad; which.add (name); }
            b.look (45); if (k->modulation().count < 1) { ++bad; which.add (k->id + " shows nothing"); } routing::disconnect (p, slot);
        }
    }
    check (bad == 0 && knobs > 100, juce::String (knobs) + " effect knobs on the page take modulation and show it: " + which.joinIntoString (", ").substring (0, 400));
    // EQ low, as reported, all the way: dropped with the mouse, heard, listed, saved
    auto& e = *b.e; auto* stage = e.getChildComponent (0); p.initialise (Kind::Patch); p.setValue ("fx_eq_on", 1); b.look (120); auto knob = [&] (const juce::String& id) { return findIn<Knob> (e, [&] (Knob& k) { return k.id == id && k.isShowing(); }); };
    SourceFrame* l1 = nullptr; for (auto* c : e.modulation().getChildren()) if (auto* q = dynamic_cast<SourceFrame*> (c); q != nullptr && (l1 == nullptr || q->getX() < l1->getX())) l1 = q;
    for (auto* id : { "fx_eq_lg", "fx_eq_mg", "fx_eq_hg", "fx_eq_lf", "fx_eq_mf", "fx_eq_hf", "fx_eq_mq", "fx_eq_mix", "fx_rev_lg", "fx_rev_mg", "fx_rev_hg", "fx_rev_size", "fx_dly_fb", "fx_cho_rate" })
    {
        if (juce::String (id) == "fx_rev_lg" || juce::String (id) == "fx_rev_size") { auto* card = findIn<FxCard> (e, [] (FxCard& c) { return c.unit == fxReverb; }); if (auto* page = findIn<juce::TextButton> (*card, [&] (juce::TextButton& t) { return t.getButtonText() == (juce::String (id) == "fx_rev_lg" ? "EQ" : "Main"); })) page->triggerClick(); b.look (120); }
        auto* k = knob (id); if (k == nullptr) { check (false, id); continue; } Mouse m { *l1 }; m.press (l1->label().getCentre().toFloat()); m.to (l1->getLocalPoint (stage, stage->getLocalPoint (k, juce::Point<float> ((float) k->getWidth() / 2, 18)))); check (e.patching().target() == k && e.patching().message().startsWith ("LFO 1 > "), juce::String (id) + " lights up on the way: " + e.patching().message()); m.release(); check (routing::find (p, 1, k->targets().dests[0]) >= 0, juce::String ("LFO 1 dropped on ") + id);
    }
    check (routing::count (p) == 14 && p.destName (fxDest (unitLetter (fxEq), fxEq, 0)) == "EQ low", "the name in the lists: " + p.destName (fxDest (unitLetter (fxEq), fxEq, 0))); check (e.modulation().isShowing(), "LFOs and envelopes are on the effects page");
    { const auto tree = p.saveTree (Kind::Patch); Processor q; q.loadTree (tree, Kind::Patch); bool ok = true; for (int i = 0; i < 14; ++i) ok = ok && routing::get (q, i).dst == routing::get (p, i).dst; check (ok, "and it is all saved"); }
}

static void testDeck12()
{
    Studio b (true); auto& e = *b.e; auto& deck = e.modulation(); juce::Rectangle<int> at = deck.getBounds(); for (int t : { 1, 0, 1, 2, 3, 4, 0 }) { e.showTab (t); b.look (30); check (deck.isShowing() == (t == 0 || t == 1) && deck.getBounds() == at, "tab " + juce::String (t)); }
    e.showTab (1); b.look(); auto* k = findIn<Knob> (deck, [] (Knob& q) { return q.id == "e2_d"; }); check (k != nullptr, "the faders work there"); if (k != nullptr) { const float was = b.p.value ("e2_d"); Mouse m { *k }; m.drag ({ 20, 40 }, { 20, 10 }); check (b.p.value ("e2_d") > was, "and move"); }
    // nothing lies under the deck: the rack ends above it
    int low = 0; for (auto* c : findIn<FxPage> (e)->getChildren()) if (dynamic_cast<FxCard*> (c) != nullptr) low = juce::jmax (low, c->getBottom()); check (low <= ModDeck::kTop, "the rack ends at " + juce::String (low));
    for (auto* c : findIn<FxPage> (e)->getChildren()) if (auto* card = dynamic_cast<FxCard*> (c)) for (int id = 0; id < kNumFx; ++id) for (int v = 0; v < (id == fxDist ? kNumDist : id == fxComp ? 5 : 1); ++v)
    {
        if (card->unit != fxChorus && id != card->unit) continue; b.p.setFx (card->unit, id); if (id == fxDist) b.p.setDistortionType (card->unit, v); if (id == fxComp) b.p.setCompressorMode (card->unit, v % 3); b.look (45); if (id == fxComp && v > 2) if (auto* pageButton = findIn<Action> (*card, [] (Action& a) { return a.getButtonText() == "Bands"; })) { pageButton->onClick(); b.look (45); }
        juce::StringArray wrong; for (auto* x : card->getChildren()) { if (! x->isVisible()) continue; if (! card->getLocalBounds().contains (x->getBounds())) wrong.add (x->getName() + " sticks out"); for (auto* y : card->getChildren()) if (y != x && y->isVisible() && x->getBounds().getIntersection (y->getBounds()).getWidth() > 1 && x->getBounds().getIntersection (y->getBounds()).getHeight() > 1) wrong.add (x->getTitle() + " over " + y->getTitle()); if (auto* q = dynamic_cast<Knob*> (x)) if (q->getWidth() < 40 || q->getHeight() < 50) wrong.add (q->id + " is small " + q->getBounds().toString()); }
        check (wrong.isEmpty(), juce::String (fxType (id).name) + " " + juce::String (v) + " in unit " + unitName (card->unit) + ": " + wrong.joinIntoString (", ").substring (0, 300));
    }
}

static void testMacros12()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); b.look(); std::vector<MacroTag*> tags; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<MacroTag*> (k)) tags.push_back (t); find (*k); } }; find (e); check (tags.size() == 4, "four macros"); if (tags.size() != 4) return;
    auto knob = [&] (const juce::String& id) { return findIn<Knob> (e, [&] (Knob& k) { return k.id == id && k.isShowing(); }); }; auto over = [&] (Knob& k) { return stage->getLocalPoint (&k, juce::Point<float> ((float) k.getWidth() / 2, (float) k.getHeight() / 2 - 6)); };
    auto carry = [&] (juce::Component& from, juce::Point<float> at, juce::Point<float> to, bool drop) { Mouse m { from }; m.press (at); m.to (from.getLocalPoint (stage, to)); if (drop) m.release(); return m; };
    p.initialise (Kind::Patch); b.look (260); for (auto* t : tags) check (t->moves().isEmpty(), "nothing is assigned at first");
    const char* where[4][3] = { { "f1_cutoff", "o1_level", "o1_detune" }, { "smp_level", "f2_res", "o2_pan" }, { "noise_level", "l1_rate", "f2_drive" }, { "volume", "fm", "o1_pos" } };
    for (int k = 0; k < 3; ++k) for (int i = 0; i < 4; ++i)
    {
        auto* t = tags[(size_t) i]; auto* to = knob (where[i][k]); if (to == nullptr) { check (false, where[i][k]); continue; } const int dest = to->targets().dests[0], n = routing::count (p); const auto name = "Macro " + juce::String (i + 1);
        auto m = carry (*t, { 30, 6 }, over (*to), false); check (e.patching().active() && e.patching().target() == to && e.patching().message() == name + " > " + p.destName (dest) && routing::count (p) == n, "on the way: " + e.patching().message()); m.release(); const int slot = routing::find (p, 12 + i, dest);
        check (slot >= 0 && routing::count (p) == n + 1 && std::abs (routing::get (p, slot).amt - 0.25f) < 0.001f, name + (k == 0 ? ", not used before," : " again") + " dropped on " + where[i][k]); b.look (230); check (t->moves().contains (p.destName (dest)) && to->modulation().count > 0, "both ends show it: " + t->moves());
    }
    check (routing::count (p) == 12, "each macro moves three knobs"); check (p.undo() && routing::count (p) == 11, "each is one step of Undo"); p.redo();
    // The name under the knob is a handle as well. The knob itself still turns
    { auto* k = knob ("macro1"); const float was = p.value ("macro1"); auto* to = knob ("ring"); carry (*k, { 40, (float) k->getHeight() - 5 }, over (*to), true); check (routing::find (p, 12, dRing) >= 0 && juce::approximatelyEqual (p.value ("macro1"), was), "from its name, without turning it"); Mouse m { *k }; m.drag ({ 40, 24 }, { 40, -20 }); check (p.value ("macro1") > was + 0.1f, "the cap turns it"); }
    { const auto all = p.saveTree (Kind::Patch).toXmlString(); carry (*tags[0], { 30, 6 }, { 620, 300 }, true); carry (*tags[0], { 30, 6 }, over (*knob ("glide")), false); check (e.patching().message().contains ("Cannot"), "a knob that cannot be moved says so"); e.patching().cancel(); check (p.saveTree (Kind::Patch).toXmlString() == all, "dropped elsewhere nothing changes"); }
    // On the effects page, and it is heard at once
    e.showTab (1); b.look(); { auto* to = knob ("fx_eq_lg"); carry (*tags[2], { 30, 6 }, over (*to), true); check (routing::find (p, 14, to->targets().dests[0]) >= 0, "Macro 3 on the EQ's Low, on the effects page"); }
    { Studio c; c.p.setValue ("fx_eq_on", 1); plainSine (c); int slot = 0; routing::connect (c.p, 12, fxDest (unitLetter (fxEq), fxEq, 0), slot, 0.5f); c.on (38); c.run (80); const float flat = c.run (30); c.p.setValue ("macro1", 1); c.run (60); const float up = c.run (30); check (juce::Decibels::gainToDecibels (up / flat) > 6, "macro to EQ low: " + juce::String (juce::Decibels::gainToDecibels (up / flat), 1) + " dB louder"); }
}

static void testBend12()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; b.look(); auto* r = findIn<BendReadout> (e); check (r != nullptr, "the display beside the wheel"); if (r == nullptr) return; using R = BendReadout;
    check (r->range (true) == 2 && r->range (false) == 2, "two semitones both ways at first"); plainSine (b);
    int wheel = 0; auto heardWheel = [&] { return p.pitchBend(); }; auto middle = [&] (R::Part k) { return r->area (k).getCentre().toFloat(); };
    { Mouse m { *r }; m.drag (middle (R::up), middle (R::up) - juce::Point<float> (0, 10 * 9)); check (r->range (true) == 12 && r->range (false) == 2, "up to 12, and the range down keeps its width: " + juce::String (r->range (true)) + ", " + juce::String (r->range (false))); m.drag (middle (R::up), middle (R::up) - juce::Point<float> (0, 400)); check (r->range (true) == 12, "never more"); }
    { Mouse m { *r }; m.drag (middle (R::down), middle (R::down) + juce::Point<float> (0, 5 * 9)); check (r->range (false) == 7 && r->range (true) == 12, "down on its own"); check (juce::exactlyEqual (heardWheel(), 0.0f) && wheel == 0, "the wheel stays where it is"); }
    { const float before = p.value ("bend"); p.undo(); check (r->range (false) == 2, "one step of Undo"); p.undo(); check (r->range (true) == 2 && before > 11, "and one for the other"); p.redo(); p.redo(); }
    juce::MouseWheelDetails w; w.deltaX = 0; w.deltaY = 0.3f; w.isReversed = w.isSmooth = w.isInertial = false; { Mouse m { *r }; r->mouseWheelMove (m.event (middle (R::down)), w); check (r->range (false) == 6, "the mouse wheel moves it by one"); w.deltaY = -0.3f; r->mouseWheelMove (m.event (middle (R::reading)), w); check (r->range (false) == 6 && r->range (true) == 12, "not over the reading"); }
    // What is heard
    auto pitch = [&] (int wheelAt) { b.send (juce::MidiMessage::pitchWheel (1, wheelAt)); b.run (8); return 12 * std::log2 (heardPitch (b, 60) / 440); }; b.on (69); b.run (30); check (std::abs (pitch (8192)) < 0.02, "at rest"); check (std::abs (pitch (16383) - 12) < 0.03, "all the way up is an octave"); check (std::abs (pitch (0) + 6) < 0.03, "all the way down is six"); r->setRange (true, 5); b.run (4); check (std::abs (pitch (16383) - 5) < 0.03, "a new range counts at once, on the note that is held"); r->setRange (false, 0); check (std::abs (pitch (0)) < 0.03, "0 does nothing"); pitch (8192);
    { auto* wheel_ = findIn<Wheel> (e); Mouse m { *wheel_ }; r->setRange (true, 12); m.press ({ 12, 34 }); m.to ({ 12, 0 }); b.run (6); b.look (60); check (std::abs (r->semitones() - 12) < 0.05f, "the wheel itself works as before: " + R::text (r->semitones())); m.release(); b.run (6); b.look (300); check (std::abs (r->semitones()) < 0.01f, "and springs back"); }
    { Mouse m { *r }; m.click (middle (R::up)); b.look (15); check (juce::Component::getNumCurrentlyModalComponents() == 1, "a click opens the list"); juce::PopupMenu::dismissAllActiveMenus(); b.look (200); check (r->range (true) == 12, "closing it changes nothing"); r->mouseMove (m.event (middle (R::up))); check (r->getTooltip().contains ("raises") && r->getTooltip().contains ("12"), r->getTooltip()); }
}

static double tone (const juce::AudioBuffer<float>& b, double hz, int from, int to, int channel = 0) { double re = 0, im = 0; for (int i = from; i < to; ++i) { const double a = juce::MathConstants<double>::twoPi * hz * i / 48000, w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (i - from) / (to - from)); re += w * b.getSample (channel, i) * std::cos (a); im += w * b.getSample (channel, i) * std::sin (a); } return juce::Decibels::gainToDecibels (4 * std::sqrt (re * re + im * im) / (to - from), -140.0); }
static juce::AudioBuffer<float> sines (int n, std::vector<std::pair<double, double>> what) { juce::AudioBuffer<float> b (2, n); b.clear(); for (const auto& [hz, dB] : what) { const float g = (float) std::pow (10.0, dB / 20); for (int i = 0; i < n; ++i) { const float v = g * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / 48000); b.addSample (0, i, v); b.addSample (1, i, v); } } return b; }
static void testBands12()
{
    const auto& t = fxType (fxComp); auto bench = [&] (int mode) { auto b = std::make_unique<Bench>(); b->load (fxComp, fxComp); b->set (fxComp, t.find ("mode"), (float) mode); return b; };
    // With nothing to do the bands add up to what came in, at every frequency, whatever Mix is
    for (float mix : { 1.0f, 0.5f, 0.0f }) for (double hz : { 40.0, 90.0, 120.0, 160.0, 400.0, 1500.0, 2400.0, 2600.0, 5000.0, 12000.0 }) { auto b = bench (cmMultiband); for (auto* c : { "la", "ma", "ha" }) b->set (fxComp, t.find (c), 0); b->set (fxComp, t.find ("mix"), mix); auto a = sines (48000, { { hz, -12 } }); b->run (a); const double now = tone (a, hz, 20000, 44000); check (std::abs (now + 12) < 0.15, juce::String (hz) + " Hz passes flat at mix " + juce::String (mix) + ": " + juce::String (now + 12, 2) + " dB"); }
    // Each band on its own: a loud low tone does not touch the others
    { auto b = bench (cmMultiband); b->set (fxComp, 0, -30); b->set (fxComp, 1, 8); auto a = sines (72000, { { 60, -6 }, { 700, -40 }, { 6000, -40 } }); b->run (a); const double lo = tone (a, 60, 40000, 68000), mid = tone (a, 700, 40000, 68000), hi = tone (a, 6000, 40000, 68000); check (lo < -20 && std::abs (mid + 40) < 1 && std::abs (hi + 40) < 1, "low is held down, " + juce::String (lo + 6, 1) + " dB, mid " + juce::String (mid + 40, 1) + ", high " + juce::String (hi + 40, 1)); check (b->chain.bandGain (fxComp, 0) < -12 && std::abs (b->chain.bandGain (fxComp, 1)) < 1, "and the meters say so"); }
    { auto b = bench (cmMultiband); b->set (fxComp, 0, -30); b->set (fxComp, 1, 8); b->set (fxComp, t.find ("la"), 0); auto a = sines (72000, { { 60, -6 } }); b->run (a); check (std::abs (tone (a, 60, 40000, 68000) + 6) < 0.3, "a band at 0% is left alone"); }
    for (auto [c, hz] : { std::pair ("lg", 60.0), std::pair ("mg", 700.0), std::pair ("hg", 7000.0) }) { auto b = bench (cmMultiband); for (auto* k : { "la", "ma", "ha" }) b->set (fxComp, t.find (k), 0); b->set (fxComp, t.find (c), 9); auto a = sines (48000, { { 60, -20 }, { 700, -20 }, { 7000, -20 } }); b->run (a); for (double f : { 60.0, 700.0, 7000.0 }) { const double d = tone (a, f, 20000, 44000) + 20; check (std::abs (d - (juce::approximatelyEqual (f, hz) ? 9 : 0)) < 1.2, juce::String (c) + " at " + juce::String (f) + ": " + juce::String (d, 1) + " dB"); } }
    // Up and down
    { auto level = [&] (double in, float up, float down) { auto b = bench (cmOtt); b->set (fxComp, t.find ("depth"), 1); b->set (fxComp, t.find ("up"), up); b->set (fxComp, t.find ("down"), down); auto a = sines (96000, { { 700, in } }); b->run (a); return tone (a, 700, 60000, 92000); };
      const double quiet = level (-55, 1, 1), loud = level (-10, 1, 1); check (quiet > -42 && loud < -16 && loud - quiet < 20, "OTT: 45 dB between quiet and loud become " + juce::String (loud - quiet, 1)); check (std::abs (level (-55, 0, 1) + 55 - 6.5) < 0.6, "without Upward the quiet stays quiet"); check (std::abs (level (-10, 1, 0) + 10 - 6.5) < 0.6, "without Downward the loud stays loud"); check (level (-110, 1, 1) < -100, "silence is not lifted"); }
    { auto b = bench (cmOtt); b->set (fxComp, t.find ("depth"), 0); auto a = sines (48000, { { 700, -10 } }); b->run (a); check (std::abs (tone (a, 700, 20000, 44000) + 10) < 0.2, "depth 0 does nothing"); }
    // OTT in use: denser, brighter, no runaway level
    { auto dry = saws (96000); for (int i = 0; i < 96000; ++i) { const float e = std::exp (-(float) (i % 24000) / 5000.0f); for (int c = 0; c < 2; ++c) dry.setSample (c, i, dry.getSample (c, i) * e); } auto wet = dry; auto b = bench (cmOtt); b->run (wet); auto range = [] (auto& a) { return juce::Decibels::gainToDecibels (a.getRMSLevel (0, 48500, 3000) / a.getRMSLevel (0, 66000, 5000)); }; const float gain = juce::Decibels::gainToDecibels (wet.getRMSLevel (0, 24000, 72000) / dry.getRMSLevel (0, 24000, 72000)); check (range (wet) < range (dry) - 4 && std::abs (gain) < 4, "depth 50%: from beginning to end of a note " + juce::String (range (dry), 1) + " dB become " + juce::String (range (wet), 1) + " dB, level " + juce::String (gain, 1) + " dB"); }
    // Changing mode while it plays does not click; the classic mode is what it was
    { auto a = sines (96000, { { 200, -14 } }); auto b = bench (cmClassic); b->run (a, [&] (int at) { b->set (fxComp, t.find ("mode"), (float) ((at / 9600) % 3)); }); float jump = 0; for (int i = 1; i < 96000; ++i) jump = juce::jmax (jump, std::abs (a.getSample (0, i) - a.getSample (0, i - 1))); check (jump < 0.06f, "no click between the modes: " + juce::String (jump, 3)); }
    // Cost
    { auto a = saws (48000 * 4); auto cost = [&] (int mode) { auto b = bench (mode); const auto t0 = juce::Time::getMillisecondCounterHiRes(); auto q = a; b->run (q); return (juce::Time::getMillisecondCounterHiRes() - t0) / 40; }; const double c0 = cost (cmClassic), c2 = cost (cmOtt); std::cout << "  compressor: classic " << juce::String (c0, 2) << " % of a core, OTT " << juce::String (c2, 2) << " %" << std::endl; check (c2 < 3, "OTT takes " + juce::String (c2, 2) + " % of a core"); }
    for (double sr : { 22050.0, 44100.0, 96000.0, 192000.0 }) { Bench b (sr); b.load (fxComp, fxComp); b.set (fxComp, t.find ("mode"), 2); b.set (fxComp, t.find ("depth"), 1); b.set (fxComp, t.find ("hx"), 10000); auto a = saws (40000, sr, 0.8f); b.run (a); float top = a.getMagnitude (0, 40000); check (std::isfinite (top) && top < 12, "stable at " + juce::String (sr) + ": " + juce::String (top, 2)); }
}

static void testReverbEq12()
{
    const auto& t = fxType (fxReverb); const char* ids[] = { "lg", "mg", "hg" }; const double at[] = { 150, 1000, 9000 };          // 150 Hz: the reverb leaves little below that
    auto render = [&] (int band, float dB, float mix) { Bench b; b.load (fxReverb, fxReverb); b.set (fxReverb, t.find ("mix"), mix); b.set (fxReverb, t.find ("decay"), 4); b.set (fxReverb, t.find ("damp"), 0); if (band >= 0) b.set (fxReverb, t.find (ids[band]), dB); auto a = saws (4); a.setSize (2, 96000); juce::Random r (9); for (int i = 0; i < 96000; ++i) { const float v = i < 4000 ? r.nextFloat() - 0.5f : 0.0f; a.setSample (0, i, v); a.setSample (1, i, v); } b.run (a); return a; };
    auto around = [&] (const juce::AudioBuffer<float>& a, double hz) { double p = 0; for (int k = -12; k <= 12; ++k) p += std::pow (10.0, tone (a, hz * std::pow (1.02, k), 6000, 60000) / 10); return 10 * std::log10 (p); };
    for (float mix : { 0.2f, 0.5f, 1.0f }) { const auto flat = render (-1, 0, mix); for (int k = 0; k < 3; ++k) for (float dB : { -12.0f, 12.0f }) { const auto a = render (k, dB, mix); juce::String text; bool ok = true; for (int j = 0; j < 3; ++j) { const double d = around (a, at[j]) - around (flat, at[j]); text << juce::String (d, 1) << " "; ok = ok && (j == k ? d * dB > 0 && std::abs (d) > 7 && std::abs (d) < 13 : std::abs (d) < 4.5); } check (ok, juce::String (ids[k]) + " " + juce::String (dB) + " dB at mix " + juce::String (mix) + ": " + text); } }
    // The dry sound is not touched: with an EQ the output differs from the plain one only by reverb, so before the first echo it is the same
    { const auto a = render (-1, 0, 0.3f), z = render (0, 18, 0.3f), h = render (2, 18, 0.3f); float most = 0; for (int i = 0; i < 480; ++i) most = juce::jmax (most, std::abs (a.getSample (0, i) - z.getSample (0, i)), std::abs (a.getSample (0, i) - h.getSample (0, i))); check (most < 1.0e-6f, "the dry sound stays as it is"); const auto m = render (0, 18, 0), n = render (-1, 0, 0); most = 0; for (int i = 0; i < 96000; ++i) most = juce::jmax (most, std::abs (m.getSample (0, i) - n.getSample (0, i))); check (most < 1.0e-6f, "and at mix 0 nothing changes"); }
    { Bench b; b.load (fxReverb, fxReverb); b.set (fxReverb, t.find ("mix"), 1); auto a = sines (96000, { { 500, -12 } }); b.run (a, [&] (int i) { b.mods[fxDest (unitLetter (fxReverb), fxReverb, t.find ("mg"))] = 0.4f * std::sin ((float) i * 0.0004f); }); float jump = 0; for (int i = 48001; i < 96000; ++i) jump = juce::jmax (jump, std::abs (a.getSample (0, i) - a.getSample (0, i - 1))); check (jump < 0.12f, "moving it makes no steps: " + juce::String (jump, 3)); }
}

static void testTracking12()
{
    // Single samples and zones, all three ways to play, with unison and an envelope: on, the key decides; off, it does not
    auto play = [] (Processor& p, int note) { p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); std::vector<float> all; for (int i = 0; i < 90; ++i) { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0); p.processBlock (b, m); if (i > 10) for (int k = 0; k < 256; ++k) all.push_back (b.getSample (0, k)); } juce::AudioBuffer<float> b (1, (int) all.size()); std::copy (all.begin(), all.end(), b.getWritePointer (0)); double best = -200, hz = 0; for (double f = 60; f < 4000; f *= std::exp2 (1 / 48.0)) if (const double l = tone (b, f, 0, 16384); l > best) { best = l; hz = f; } const double mid = hz; for (int k = -24; k <= 24; ++k) if (const double l = tone (b, mid * std::exp2 (k / 1152.0), 0, 16384); l > best) { best = l; hz = mid * std::exp2 (k / 1152.0); } return hz; };
    auto wave = [] (double hz) { juce::AudioBuffer<float> b (1, 96000); for (int i = 0; i < 96000; ++i) b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / 48000)); return SampleData::create (b, 48000, "tone"); };
    auto set = std::make_shared<SampleSet>(); { Zone a; a.sample = wave (300); a.root = 50; a.lo = 0; a.hi = 59; Zone c; c.sample = wave (900); c.root = 72; c.lo = 60; c.hi = 127; set->zones = { a, c }; }
    for (int mode = 0; mode < 3; ++mode) for (int uni : { 1, 3 }) for (int on : { 1, 0 })
    {
        juce::String text; bool ok = true; for (int note : { 38, 50, 55, 60, 72, 84 })
        {
            Processor p; p.initialise (Kind::Patch); p.setValue ("o1_on", 0); p.setValue ("f1_on", 0); p.setValue ("e1_s", 1); p.setValue ("smp_on", 1); p.setValue ("smp_mode", (float) mode); p.setValue ("smp_uni", (float) uni); p.setValue ("smp_detune", 0); p.setValue ("smp_spray", 0); p.setValue ("smp_grain_pan", 0); p.setValue ("smp_jitter", 0); p.setValue ("smp_dens", 100); p.setValue ("smp_size", 200); p.setValue ("smp_speed", 1); p.setValue ("smp_track", (float) on); p.setSampleSet (set);
            const bool high = note >= 60; const double want = (high ? 900 : 300) * (on ? std::exp2 ((note - (high ? 72 : 50)) / 12.0) : 1.0), got = play (p, note); text << note << ": " << juce::String (got, 1) << "/" << juce::String (want, 1) << " "; ok = ok && std::abs (12 * std::log2 (got / want)) < 0.1;
        }
        check (ok, juce::String (std::array<const char*, 3> { "One-shot", "Hold loop", "Granular" }[(size_t) mode]) + ", unison " + juce::String (uni) + (on ? ", keytracked: " : ", fixed: ") + text);
    }
    Studio b (true); auto& p = b.p; b.look(); auto* s = findIn<TrackSwitch> (*b.e); check (s != nullptr && s->isShowing() && s->getToggleState() && s->getButtonText() == "Keytracking on", "the switch on the sampler"); if (s == nullptr) return;
    s->setToggleState (false, juce::sendNotificationSync); b.look (60); check (p.value ("smp_track") < 0.001f && s->getButtonText() == "Fixed pitch", "one click: " + s->getButtonText()); p.setValue ("smp_on", 1); p.setSampleSet (samples::builtin ("Voice chop"));
    { p.setValue ("smp_track", 0); const auto tree = p.saveTree (Kind::Patch); Processor q; check (q.value ("smp_track") > 0.99f, "on by default"); q.loadTree (tree, Kind::Patch); check (q.value ("smp_track") < 0.001f && q.sampleSet() != nullptr, "saved with the sound"); juce::MemoryBlock m; p.getStateInformation (m); Processor z; z.setStateInformation (m.getData(), (int) m.getSize()); check (z.value ("smp_track") < 0.001f, "and with the project"); }
    { p.beginEdit(); s->setToggleState (true, juce::sendNotificationSync); b.look (60); check (p.value ("smp_track") > 0.99f, "and back"); }
}

static void testFiles12()
{
    const auto all = { Kind::Patch, Kind::Osc, Kind::FxChainKind, Kind::Seq, Kind::Core, Kind::Sampler, Kind::Shape }; Processor p; PresetBank bank (p); std::vector<juce::File> made; auto clean = [&] { for (auto& f : made) f.deleteFile(); }; auto find = [&] (Kind k, const juce::String& n) { for (auto& i : bank.list (k)) if (i.name == n && ! i.isFactory()) return i; return PresetInfo(); }; const juce::String name = "zz twelve";
    for (auto k : all) { check (PresetBank::extension (k) == ".hrt", "new files end in .hrt"); const auto f = PresetBank::folder (k).getChildFile (name + ".hrt"); f.deleteFile(); made.push_back (f); made.push_back (PresetBank::folder (k).getChildFile (name + PresetBank::oldExtension (k))); made.back().deleteFile(); }
    // Everything there is to a sound
    bank.load (Kind::Patch, bank.list (Kind::Patch)[0]); p.setCompressorMode (fxComp, cmOtt); p.setValue ("fx_cmp_on", 1); p.setFx (fxPhaser, fxReverb); p.setFxValue (fxPhaser, fxType (fxReverb).find ("lg"), -7.5f); p.setFx (fxFlanger, fxComp); p.setCompressorMode (fxFlanger, cmMultiband); p.setFxValue (fxFlanger, fxType (fxComp).find ("hx"), 4000); p.setValue ("smp_track", 0); p.setValue ("bend", 12); p.setValue ("bend_down", 5); int slot = 0; routing::connect (p, 12, fxDest (unitLetter (fxPhaser), fxReverb, 4), slot, -0.4f);
    p.setValue ("seq_mode", 1); p.setValue ("seq_steps", 24); for (int s = 0; s < 24; s += 2) { p.pattern.set (laneOn, s, 1); p.pattern.set (laneNote, s, (float) s - 9); }
    for (auto k : all) check (bank.save (k, name, "My things", "one, two").wasOk(), "saved"); const auto sound = p.saveTree (Kind::Patch), pattern = p.saveTree (Kind::Seq);
    { const auto f = find (Kind::Patch, name).file; const auto xml = juce::parseXML (f); check (f.hasFileExtension ("hrt") && xml != nullptr && xml->getStringAttribute ("format") == "hrt" && xml->getIntAttribute ("version") == kStateVersion && xml->getStringAttribute ("kind") == "patch" && xml->getStringAttribute ("name") == name, "the file says what it is"); }
    { Processor q; PresetBank other (q); PresetInfo i; for (auto& x : other.list (Kind::Patch)) if (x.name == name && ! x.isFactory()) i = x; check (i.category == "My things" && i.tags.size() == 2 && i.hasPattern, "another window lists it, with category, tags and its sequence"); check (other.load (Kind::Patch, i), "and loads it"); auto alike = [] (const juce::ValueTree& x, const juce::ValueTree& y) { if (x.getNumProperties() != y.getNumProperties()) return false; for (int k = 0; k < y.getNumProperties(); ++k) { const auto n = y.getPropertyName (k); const float u = x[n].toString().getFloatValue(), v = y[n].toString().getFloatValue(); if (std::abs (u - v) > 1.0e-5f * juce::jmax (1.0f, std::abs (v)) * 20) return false; } return true; }; check (alike (q.saveTree (Kind::Patch).getChildWithName ("Params"), sound.getChildWithName ("Params")) && q.saveTree (Kind::Seq).getChildWithName ("Pattern").toXmlString() == pattern.getChildWithName ("Pattern").toXmlString(), "every setting and the notes come back"); }
    // The same as earlier versions wrote it. It is found, plays the same, and is never touched
    for (auto k : all)
    {
        const auto now = find (k, name).file; const auto old = now.withFileExtension (PresetBank::oldExtension (k)); auto tree = juce::ValueTree::fromXml (*juce::parseXML (now)); for (auto* a : { "format", "kind", "name" }) tree.removeProperty (a, nullptr); tree.setProperty ("version", 1, nullptr); auto params = tree.getChildWithName ("Params"); for (int i = params.getNumProperties(); --i >= 0;) { const auto id = params.getPropertyName (i).toString(); if (id.startsWith ("fx_") && id[4] == '_' && id.substring (6).getIntValue() > kFirstFxControls) params.removeProperty (params.getPropertyName (i), nullptr); }
        tree.createXml()->writeTo (old); const auto text = old.loadFileAsString(); { int n = 0; for (auto& i : bank.list (k)) n += i.name == name; check (n == 1 && find (k, name).file == now, "with both, the new one is shown, once"); } now.deleteFile(); const auto i = find (k, name); check (i.file == old && bank.load (k, i), "an old " + PresetBank::oldExtension (k) + " file is listed and loads"); check (i.category == "My things" && i.tags.size() == 2, "with its category and tags");
        if (k == Kind::Patch)
        {
            check (i.hasPattern && (int) p.value ("seq_steps") == 24 && p.value ("bend_down") > 4.9f, "its sequence and settings"); check ((int) p.fxValue (fxFlanger, fxType (fxComp).find ("mode")) == cmClassic && std::abs (p.fxValue (fxFlanger, fxType (fxComp).find ("hx")) - 2500) < 5 && p.fxValue (fxFlanger, fxType (fxComp).find ("depth")) < 0.51f, "a compressor from before the bands is a plain one");
            p.setValue ("volume", -20); check (bank.storeSequence (i).wasOk() && old.loadFileAsString() == text && now.existsAsFile(), "writing into it makes a new file and leaves the old one"); now.deleteFile();
        }
        check (bank.save (k, name, "My things", "three").wasOk() && now.existsAsFile() && old.loadFileAsString() == text, "saving under the same name leaves the old file as it was"); check (bank.hasOlderCopy (k, find (k, name)), "and that is known"); now.deleteFile();
        check (bank.rename (k, find (k, name), name + " b").wasOk(), "it can be renamed"); const auto moved = old.getSiblingFile (name + " b" + PresetBank::oldExtension (k)); check (moved.loadFileAsString() == text, "and is the same file"); moved.moveFileTo (old);
    }
    // In and out
    const auto dir = juce::File::createTempFile ("in"); dir.createDirectory(); { const auto old = PresetBank::folder (Kind::Patch).getChildFile (name + ".htpatch"), copy = dir.getChildFile ("From a friend.htpatch"); old.copyFileTo (copy); juce::String n; Kind k = Kind::Seq; const auto text = copy.loadFileAsString(); check (bank.bringIn (copy, n, k).wasOk() && k == Kind::Patch && n == "From a friend" && copy.loadFileAsString() == text, "an old file can be imported"); const auto i = find (Kind::Patch, n); made.push_back (i.file); check (i.file.hasFileExtension ("hrt") && bank.load (Kind::Patch, i) && (int) p.fxValue (fxFlanger, fxType (fxComp).find ("mode")) == cmClassic, "and becomes a .hrt that still means the same"); juce::String n2; check (bank.bringIn (copy, n2, k).wasOk() && n2 == "From a friend 2", "never over one that is there"); made.push_back (find (Kind::Patch, n2).file);
      const auto out = dir.getChildFile ("sent.hrt"); check (bank.sendOut (Kind::Patch, i, out).wasOk() && juce::parseXML (out) != nullptr, "and exported"); check (bank.bringIn (out, n, k).wasOk() && n == "sent", "to come back in"); made.push_back (find (Kind::Patch, n).file); }
    { const auto f = PresetBank::folder (Kind::Patch).getChildFile ("zz future.hrt"); made.push_back (f); auto t = p.saveTree (Kind::Patch); t.setProperty ("version", 99, nullptr); t.createXml()->writeTo (f); const auto was = p.saveTree (Kind::Patch).toXmlString(); check (! bank.load (Kind::Patch, find (Kind::Patch, "zz future")) && bank.trouble.contains ("newer") && p.saveTree (Kind::Patch).toXmlString() == was, "a file from a later version is refused with a reason: " + bank.trouble); f.replaceWithText ("nonsense"); juce::String n; Kind k; check (bank.bringIn (f, n, k).failed(), "and so is nonsense"); }
    dir.deleteRecursively(); clean(); bank.removeCategory (Kind::Patch, "My things"); for (auto k : all) bank.removeCategory (k, "My things");
}

static void testWords12()                                   // everything a person can read, in American spelling
{
    const juce::StringArray british { "colour", "centre", "favourit", "behaviour", "organis", "optimis", "customis", "randomis", "analyse", "synchronis", "quantis", "normalis", "initialis", "recognis", "neighbour", "vapour", "aluminium", "analogue", "greyscale", "synthesiser", "harmonis", "metre", "honour", "flavour", "dialogue", "towards", "licence", "cancelled", "labelled" }; juce::StringArray bad; int seen = 0;
    auto read = [&] (const juce::String& t) { ++seen; for (auto& w : british) if (t.containsIgnoreCase (w) && t != "Favourites") bad.addIfNotAlreadyThere (t); };
    Studio b (true); auto& p = b.p; for (auto* q : p.getParameters()) { read (q->getName (200)); for (const auto& s : q->getAllValueStrings()) read (s); for (float v : { 0.0f, 0.5f, 1.0f }) read (q->getText (v, 60)); if (auto* id = dynamic_cast<juce::RangedAudioParameter*> (q)) read (helpFor (id->paramID)); }
    for (int d = 1; d < kNumDests; ++d) read (p.destName (d)); for (auto k : { Kind::Patch, Kind::Osc, Kind::FxChainKind, Kind::Seq, Kind::Core, Kind::Sampler, Kind::Shape }) for (auto& i : b.bank.list (k)) { read (i.name); read (i.category); read (i.tags.joinIntoString (" ")); } for (int i = 0; i < kNumDist; ++i) read (distInfo (i).help); for (auto& n : samples::builtins()) read (n);
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { read (c.getName()); read (c.getTitle()); if (auto* t = dynamic_cast<juce::TooltipClient*> (&c)) read (t->getTooltip()); if (auto* t = dynamic_cast<juce::Button*> (&c)) read (t->getButtonText()); if (auto* t = dynamic_cast<juce::ComboBox*> (&c)) for (int i = 0; i < t->getNumItems(); ++i) read (t->getItemText (i)); if (auto* t = dynamic_cast<Knob*> (&c)) read (t->getName()); for (auto* k : c.getChildren()) walk (*k); };
    for (int t = 0; t < 5; ++t) { b.e->showTab (t); b.look (40); walk (*b.e); } b.e->openBrowser (Kind::Patch); b.look (60); walk (*b.e); b.e->openSampleEditor(); b.look (60); walk (*b.e); b.e->openLfoEditor (0); b.look (60); walk (*b.e); b.e->openTableEditor (0); b.look (60); walk (*b.e); b.e->closeOverlay(); b.e->openSettings(); b.look (100); if (auto* s = b.e->settings()) walk (*(juce::Component*) s); b.e->closeSettings();
    check (bad.isEmpty() && seen > 3000, juce::String (seen) + " texts read: " + bad.joinIntoString (" | ").substring (0, 600));
}

static void screens12 (const juce::File& dir)
{
    dir.createDirectory(); Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); auto shot = [&] (const char* n) { png (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), dir.getChildFile (juce::String (n) + ".png")); }; b.look (300);
    auto load = [&] (const char* n) { b.bank.load (Kind::Patch, b.find (Kind::Patch, n)); b.both (12); }; auto knob = [&] (const juce::String& id) { return findIn<Knob> (e, [&] (Knob& k) { return k.id == id && k.isShowing(); }); };
    load ("Neotrance Hymn"); e.showTab (1); b.on (57); b.on (60); b.on (64); int slot = 0; routing::connect (p, 1, fxDest (unitLetter (fxEq), fxEq, 0), slot, 0.4f); routing::connect (p, 13, fxDest (unitLetter (fxReverb), fxReverb, 4), slot, 0.5f); p.setValue ("macro2", 0.6f); b.both (50);
    { MacroTag* t = nullptr; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* q = dynamic_cast<MacroTag*> (k); q != nullptr && t == nullptr) t = q; find (*k); } }; find (e); auto* to = knob ("fx_eq_hg"); Mouse m { *t }; m.press ({ 30, 6 }); m.to (t->getLocalPoint (stage, stage->getLocalPoint (to, juce::Point<float> (24, 18)))); b.both (6); shot ("1-effects-drag"); m.release(); b.look (120); }
    for (auto* c : findIn<FxPage> (e)->getChildren()) if (auto* card = dynamic_cast<FxCard*> (c); card != nullptr && card->unit == fxComp) if (auto* q = findIn<Action> (*card, [] (Action& a) { return a.getButtonText() == "Bands"; })) q->onClick(); p.setFx (fxPhaser, fxComp); p.setCompressorMode (fxPhaser, cmMultiband); p.setFx (fxFlanger, fxDist); p.setDistortionType (fxFlanger, dtMultiband); b.both (30); shot ("2-effects-bands");
    b.off (57); b.off (60); b.off (64); load ("House Piano 88"); e.showTab (0); { auto* r = findIn<BendReadout> (e); r->setRange (true, 12); r->setRange (false, 5); Mouse m { *r }; r->mouseMove (m.event (r->area (BendReadout::up).getCentre().toFloat())); } b.on (60); b.both (20); shot ("3-main-piano"); b.off (60); load ("Uplift Standard"); b.on (60); b.both (8); shot ("4-main-kick");
    e.openBrowser (Kind::Patch); b.look (500); if (auto* br = dynamic_cast<Browser*> (e.panel())) if (auto* c = br->categoryButton ("Vocal")) { c->onClick(); b.look (200); } shot ("5-browser"); e.closeOverlay(); b.look (300);
    e.openSampleEditor(); b.look (400); shot ("6-sample-editor"); e.closeOverlay(); b.look (300); e.showTab (3); load ("Angel And Saws"); routing::connect (p, 1, fxDest (unitLetter (fxEq), fxEq, 0), slot, 0.4f); b.look (400); shot ("7-matrix");
}

static void testVersion12 (const juce::String& only)
{
    const std::pair<const char*, void (*)()> all[] = { { "clock", testClock12 }, { "loop", testFlLoop12 }, { "view", testView12 }, { "targets", testTargets12 }, { "deck", testDeck12 }, { "macros", testMacros12 }, { "bend", testBend12 }, { "bands", testBands12 }, { "reverb", testReverbEq12 }, { "tracking", testTracking12 }, { "files", testFiles12 }, { "words", testWords12 } };
    for (const auto& [n, f] : all) if (only.isEmpty() || only == n) { std::cout << "Version 12: " << n << std::endl; f(); }
}
