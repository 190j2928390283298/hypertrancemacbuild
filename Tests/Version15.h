// Version 15: dragging the amount of a cable, and Undo in the sequencer.
#pragma once

// What a frame costs: everything that asks to be drawn again is collected, and then drawn once with a renderer that counts.
// Strokes and shaped text are what a graphics card driver is slow at; copying a finished picture is what it is fast at.
struct FrameCost
{
    struct Counts { double ms = 0, handling = 0, area = 0; int strokes = 0, fills = 0, texts = 0, images = 0, frames = 0; };
    struct Collector : juce::CachedComponentImage
    {
        juce::Component& c; juce::RectangleList<int> area; explicit Collector (juce::Component& x) : c (x) {}
        void paint (juce::Graphics& g) override { c.paintEntireComponent (g, true); }
        bool invalidateAll() override { area = c.getLocalBounds(); return false; }
        bool invalidate (const juce::Rectangle<int>& r) override { area.add (r.getIntersection (c.getLocalBounds())); return false; }
        void releaseResources() override {}
    };
    struct Counter : juce::LowLevelGraphicsSoftwareRenderer
    {
        Counts& n; Counter (const juce::Image& i, const juce::RectangleList<int>& clip, Counts& x) : LowLevelGraphicsSoftwareRenderer (i, {}, clip), n (x) {}
        void strokePath (const juce::Path& p, const juce::PathStrokeType& s, const juce::AffineTransform& t) override { ++n.strokes; LowLevelGraphicsSoftwareRenderer::strokePath (p, s, t); }
        void fillPath (const juce::Path& p, const juce::AffineTransform& t) override { ++n.fills; LowLevelGraphicsSoftwareRenderer::fillPath (p, t); }
        void drawGlyphs (juce::Span<const uint16_t> a, juce::Span<const juce::Point<float>> b, const juce::AffineTransform& t) override { ++n.texts; LowLevelGraphicsSoftwareRenderer::drawGlyphs (a, b, t); }
        void drawImage (const juce::Image& i, const juce::AffineTransform& t) override { ++n.images; LowLevelGraphicsSoftwareRenderer::drawImage (i, t); }
    };
    static double cpu() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec * 1000 + (double) t.tv_nsec / 1.0e6; }

    juce::Component& root; Collector* collector; juce::Image picture; Counts now;
    explicit FrameCost (juce::Component& c) : root (c), collector (new Collector (c)), picture (juce::Image::ARGB, c.getWidth(), c.getHeight(), true) { c.setCachedComponentImage (collector); }
    ~FrameCost() { root.setCachedComponentImage (nullptr); }
    void draw()
    {
        if (collector->area.isEmpty()) return;
        const auto area = collector->area; collector->area.clear(); double a = 0; for (const auto& r : area) a += (double) r.getWidth() * r.getHeight();
        now.area += a; ++now.frames; const double t = cpu(); { Counter r (picture, area, now); juce::Graphics g (r); root.paintEntireComponent (g, true); } now.ms += cpu() - t;
    }
    void frame (const std::function<void()>& act, int ms = 16) { const double t = cpu(); act(); juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); now.handling += cpu() - t; draw(); }
    void clear() { now = {}; }
    juce::String text (int n) const { auto q = [n] (double v, int d = 1) { return juce::String (v / n, d); }; return "drawing " + q (now.ms, 2) + " ms, other work " + q (now.handling, 2) + " ms, strokes " + q (now.strokes) + ", shapes " + q (now.fills) + ", texts " + q (now.texts) + ", pictures " + q (now.images) + ", area " + juce::String (juce::roundToInt (now.area / n / 1000)) + "k px"; }
};

static void loadCables (Studio& b, int cables)
{
    b.bank.load (Kind::Patch, b.find (Kind::Patch, "Glide Over Water")); b.e->showTab (Editor::tabMatrix);
    const int to[] = { dCut1, dRes1, dPos1, dPan1, dPitch, dDelayMix, dRevMix, dLvl2, dCut2, dWidth, dAmp, dNoise, dPos2, dDetune, dFxCut, dSub };
    for (int i = 0; routing::count (b.p) < cables && i < 16; ++i) { int made; routing::connect (b.p, 1 + (i * 5) % 16, to[i], made); }
}

static void testCableCost (const juce::File& dir)
{
    for (int cables : { 0, 16 }) for (bool playing : { false, true })
    {
        Studio b (true); auto* page = findIn<MatrixPage> (*b.e, {}); b.e->showTab (Editor::tabMatrix); page = findIn<MatrixPage> (*b.e, {}); page->showCables (true); loadCables (b, cables); b.look (300);
        auto& bay = page->bay; bay.settle(); FrameCost f (*b.e); f.collector->invalidateAll(); f.draw();
        int slot = 0; while (! routing::get (b.p, slot).active()) ++slot; Mouse m { bay }; const auto at = bay.cablePoint (slot, 0.62f);
        if (playing) { for (int n : { 45, 57, 64, 69 }) b.on (n); b.run (20); }
        for (int i = 0; i < 40; ++i) f.frame ([&] { if (playing) b.run (3); }); const auto idle = f.text (40); f.clear();
        m.press (at); m.c.mouseDrag (m.event (at + juce::Point<float> (0, 6))); for (int i = 0; i < 20; ++i) f.frame ([&] { if (playing) b.run (3); }); const auto first = f.text (20); f.clear();
        for (int i = 0; i < 90; ++i) f.frame ([&] { if (playing) b.run (3); m.at = at + juce::Point<float> (0, 6 + 50 * std::sin ((float) i * 0.11f)); m.dragged = true; bay.mouseDrag (m.event (m.at)); });
        std::cout << routing::count (b.p) << " cables, " << (playing ? "a chord sounding" : "silent") << "\n   nothing touched: " << idle << "\n   the first third of a second: " << first << "\n   dragging:        " << f.text (90) << std::endl;
        if (dir != juce::File()) png (f.picture, dir.getChildFile ("drag-" + juce::String (cables) + (playing ? "-playing" : "") + ".png"));
        m.release();
    }
    // The same amount moved in the other places that show it
    for (int where = 0; where < 2; ++where)
    {
        Studio b (true); loadCables (b, 0); b.e->showTab (where ? Editor::tabMatrix : Editor::tabOsc); if (where) findIn<MatrixPage> (*b.e, {})->showCables (false); b.look (400); FrameCost f (*b.e); f.collector->invalidateAll(); f.draw(); f.clear(); auto* p = b.p.apvts.getParameter ("mx1_amt");
        for (int i = 0; i < 60; ++i) f.frame ([&] { p->setValueNotifyingHost (0.5f + 0.4f * std::sin ((float) i * 0.1f)); }); std::cout << (where ? "the list" : "the router on the main screen") << ": " << f.text (60) << std::endl;
    }
}

// Cables that hang still are copied from pictures. They have to look exactly like cables that are drawn.
static void testStillCables()
{
    auto worst = [] (const juce::Image& x, const juce::Image& y, int& many) { int top = 0; many = 0; const juce::Image::BitmapData a (x, juce::Image::BitmapData::readOnly), b (y, juce::Image::BitmapData::readOnly); for (int j = 0; j < a.height; ++j) for (int i = 0; i < a.width; ++i) { const auto p = a.getPixelColour (i, j), q = b.getPixelColour (i, j); const int d = juce::jmax (std::abs (p.getRed() - q.getRed()), std::abs (p.getGreen() - q.getGreen()), std::abs (p.getBlue() - q.getBlue())); top = juce::jmax (top, d); many += d > 4 ? 1 : 0; } return top; };
    for (float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        Studio b (true); b.e->showTab (Editor::tabMatrix); auto& page = *findIn<MatrixPage> (*b.e, {}); page.showCables (true); loadCables (b, 16); b.look (400); auto& bay = page.bay; bay.settle(); b.look (50); page.selection.set (2); b.look (500);
        auto picture = [&] { return b.e->createComponentSnapshot (b.e->getLocalBounds(), true, scale); };
        for (int i = 0; i < 100 && bay.stillCables() < 16; ++i) { b.look (100); picture(); }        // until its lights have come to rest
        bay.drawAlways = true; const auto drawn = picture(); bay.drawAlways = false; for (int i = 0; i < 8; ++i) picture(); const auto copied = picture(); int many = 0; const int d = worst (drawn, copied, many);
        check (bay.stillCables() == 16 && many < 1000 && d < 40, "at " + juce::String (scale, 2) + "x a copied cable looks like a drawn one: largest difference " + juce::String (d) + " of 255, " + juce::String (many) + " pixels over 4, " + juce::String (bay.stillCables()) + " pictures");
    }
}

// The sequencer as a note editor: every edit is one step, and nothing but the notes goes back
static void testSequencerUndo (bool running)
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; e.showTab (Editor::tabSeq); b.look (200); auto& g = *findIn<StepGrid> (e, {}); auto& t = *findIn<TrackerView> (e, {}); auto& pat = p.pattern; const juce::String when = running ? " (playing)" : "";
    auto* power = findIn<juce::ToggleButton> (e, [] (juce::ToggleButton& q) { return q.getButtonText() == "Sequencer"; }); auto on = [&] { return p.value ("seq_mode") > 0.5f; };
    if (running) { b.host.playing = true; b.on (57); } auto pass = [&] { if (running) b.run (8); b.look (45); };
    auto notes = [&] { int n = 0; for (int s = 0; s < kMaxSteps; ++s) n += pat.get (laneOn, s) > 0.5f ? 1 : 0; return n; }; auto depth = [&] { int n = 0; while (p.undo()) ++n; for (int i = 0; i < n; ++i) p.redo(); return n; };
    // The example of the request, with the keys: key presses go to the window, as they do on a Mac and in the standalone app
    auto key = [&] (int k, int mods) { return e.getPeer()->handleKeyPress (juce::KeyPress (k, juce::ModifierKeys (mods), 0)); }; const int ctrl = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier;
    p.clearSequence(); for (int s = 0; s < kMaxSteps; ++s) pat.set (laneOn, s, 0); g.scrollTo (13); pass(); check (! key ('z', ctrl), "without a history Ctrl+Z is left to the host" + when);
    power->onClick(); pass(); check (on() && notes() == 0, "on, and empty" + when); Mouse m { g };
    m.click (g.placeOf (2, 0)); pass(); m.click (g.placeOf (5, 4)); pass(); check (notes() == 2, "two notes" + when);
    check (key ('Z', ctrl) && notes() == 1 && pat.get (laneOn, 2) > 0.5f && on(), "Ctrl+Z takes the second note away and leaves the sequencer on" + when); pass(); check (key ('z', ctrl) && notes() == 0 && on(), "then the first" + when); pass();
    check (key ('z', ctrl | shift) && notes() == 1 && pat.get (laneOn, 2) > 0.5f && on(), "Ctrl+Shift+Z brings the first back" + when); pass(); check (key ('y', ctrl) && notes() == 2 && (int) pat.get (laneNote, 5) == 4 && on(), "and Ctrl+Y the second" + when); pass();
    check (! key ('z', 0) && ! key ('z', ctrl | juce::ModifierKeys::altModifier) && ! key (juce::KeyPress::spaceKey, 0) && notes() == 2, "other keys stay with the host" + when);
    // Every kind of edit, each undone and redone by itself, zoomed in and scrolled
    p.setValue ("seq_steps", 64); pass(); g.zoom (2.2f, 500); b.look (500); g.scrollTo (20); g.pan (3 - g.firstShown()); b.look (500); const auto view = [&] { return std::make_tuple (g.stepsShown(), g.firstShown(), g.topNote()); }; const auto seen = view(); const float stepWidth = ((float) g.getWidth() - 76) / g.stepsShown();
    auto place = [&] (int s, int n) { return g.placeOf (s, n); }; auto laneAt = [&] (int l, int s, float up) { static constexpr float y[] = { 0, 22, 263, 319, 365, 407, 445 }, h[] = { 18, 234, 50, 40, 36, 32, 46 }; return juce::Point<float> (place (s, 0).x, y[l] + h[l] * (1 - up)); };
    for (int s : { 8, 12, 16 }) { m.click (place (s, 6)); pass(); }
    auto step = [&] (const char* what, const std::function<void()>& act)
    {
        const auto before = pat.values(); const int had = depth(); const float cutoff = p.value ("f1_cutoff"); act(); pass(); const auto after = pat.values(); const int now = depth();
        p.setValue ("f1_cutoff", cutoff > 9000 ? 3000.0f : 12000.0f); const float moved = p.value ("f1_cutoff"), swing = p.value ("seq_swing");        // the host moves something in between
        const bool changed = after != before, back = p.undo() && pat.values() == before && on(); pass(); const bool still = view() == seen; const bool again = p.redo() && pat.values() == after && on(); pass();
        check (changed && now == had + 1 && back && again && still && view() == seen && juce::approximatelyEqual (p.value ("f1_cutoff"), moved) && juce::approximatelyEqual (p.value ("seq_swing"), swing), juce::String (what) + " is one step, and only the notes go back" + when + (changed ? "" : ", nothing changed") + ", steps " + juce::String (now - had) + (back ? "" : ", undo") + (again ? "" : ", redo") + (still ? "" : ", view"));
    };
    step ("placing a note", [&] { m.click (place (10, 9)); });
    step ("changing its pitch", [&] { m.drag (g.noteBounds (10).getCentre(), g.noteBounds (10).getCentre() + juce::Point<float> (0, -27)); });
    step ("moving it sideways", [&] { const auto c = g.noteBounds (10).getCentre(); m.drag (c, c + juce::Point<float> (stepWidth, 0)); });
    step ("making it longer", [&] { const auto n = g.noteBounds (11); const juce::Point<float> end (n.getRight() - 1, n.getCentreY()); m.drag (end, end + juce::Point<float> (stepWidth * 2, 0)); });
    step ("deleting it", [&] { m.keys = juce::ModifierKeys::rightButtonModifier; m.click (g.noteBounds (11).getCentre()); m.keys = juce::ModifierKeys::leftButtonModifier; });
    step ("wiping several away", [&] { m.keys = juce::ModifierKeys::rightButtonModifier; m.drag (place (7, 6), place (13, 6)); m.keys = juce::ModifierKeys::leftButtonModifier; });
    step ("drawing with the mouse held", [&] { m.drag (place (8, 3), place (11, 8)); });
    step ("a velocity", [&] { m.click (laneAt (laneVel, 9, 0.3f)); }); step ("a probability", [&] { m.click (laneAt (laneProb, 9, 0.3f)); }); step ("a ratchet", [&] { m.click (laneAt (laneRatchet, 9, 0.8f)); }); step ("a modulation", [&] { m.click (laneAt (laneMod, 9, 0.9f)); });
    step ("a step switch", [&] { m.click (laneAt (laneOn, 9, 0.5f)); }); step ("resetting a value", [&] { m.keys = juce::ModifierKeys::rightButtonModifier; m.click (laneAt (laneVel, 9, 0.5f)); m.keys = juce::ModifierKeys::leftButtonModifier; });
    Mouse d { t }; t.scrollTo (0); b.look (50); auto row = [] (int s) { return (float) (TrackerView::kHead + s * TrackerView::kRow + 8); };
    step ("a switch in the list", [&] { t.scrollTo (0); d.click ({ 12, row (3) }); }); step ("a value dragged in the list", [&] { t.scrollTo (0); d.drag ({ 98, row (3) }, { 98, row (3) + 40 }); }); step ("a double-click in the list", [&] { t.scrollTo (0); d.twice ({ 98, row (3) }); });
    if (auto* later = findIn<juce::TextButton> (e, [] (juce::TextButton& q) { return q.getTooltip().contains ("one step later"); })) step ("shifting the pattern", [&] { later->onClick(); }); else check (false, "the shift button");
    { const int had = depth(); m.click (g.noteBounds (5).getCentre()); t.scrollTo (0); d.click ({ 55, row (3) }); m.click (juce::Point<float> (20, 100)); pass(); check (depth() == had, "clicking a note to hear it is not a step" + when); }
    // Long runs, there and back
    { const auto start = pat.values(); std::vector<Pattern::Values> all; juce::Random r (15); for (int i = 0; i < 40; ++i) { m.click (place (4 + r.nextInt (20), 2 + r.nextInt (16))); if (pat.values() != (all.empty() ? start : all.back())) all.push_back (pat.values()); if (i % 8 == 0) pass(); }
      bool good = true; for (size_t i = all.size(); i-- > 0;) { good = good && pat.values() == all[i] && on(); p.undo(); if (i % 9 == 0) pass(); } good = good && pat.values() == start; for (auto& v : all) { p.redo(); good = good && pat.values() == v && on(); } check (good && view() == seen, juce::String ((int) all.size()) + " edits undone and redone in order" + when); }
    // During a drag the keys do nothing, and a text box keeps its own undo
    p.setValue ("seq_steps", 16); pass();
    // Other patterns and sounds are steps of their own, so no note ends up in the wrong pattern
    const auto mine = pat.values(); const auto list = b.bank.list (Kind::Seq); b.bank.load (Kind::Seq, list[3]); pass(); const auto theirs = pat.values(); const bool was = on(); g.showNotes(); b.look (60); { bool begun = false; p.editPattern (laneNote, 1, pat.get (laneNote, 1) + 3, begun); } const auto edited = pat.values();
    b.bank.load (Kind::Patch, b.find (Kind::Patch, "Glide Over Water")); pass(); const auto sound = p.presetName; const auto during = pat.values(); check (p.undo() && p.presetName != sound && pat.values() == edited && on() == was, "undo leaves the new sound first" + when);
    check (p.undo() && pat.values() == theirs, "then the edit in the loaded pattern" + when); check (p.undo() && pat.values() == mine && on(), "then the pattern itself" + when); check (p.redo() && pat.values() == theirs && p.redo() && pat.values() == edited && p.redo() && pat.values() == during && p.presetName == sound, "and forward again" + when);
    juce::MemoryBlock project; p.getStateInformation (project); check (p.canUndo(), "a history"); p.setStateInformation (project.getData(), (int) project.getSize()); check (! p.canUndo() && ! p.canRedo() && ! p.undo() && pat.values() == during, "a project that the host loads starts a new one" + when);
    if (running) { b.off (57); b.host.playing = false; b.run (600); check (p.activeVoices() == 0, "no note is left hanging, " + juce::String (p.activeVoices())); }
}

// Undo while it plays: the clock goes on as if nothing had happened, and every note that starts also ends
static void testUndoInTime()
{
    std::vector<int> path[2];
    for (int edits = 0; edits < 2; ++edits)
    {
        Studio b; auto& p = b.p; p.initialise (Kind::Seq); p.setValue ("seq_mode", 1); p.setValue ("e1_r", 0.01f); b.host.playing = true; b.on (57); juce::Random r (4); float jump = 0, last = 0; int depth = 0;
        for (int i = 0; i < 900; ++i)
        {
            if (edits && i % 3 == 0) { if (depth > 0 && r.nextBool()) { if (r.nextInt (3)) { p.undo(); --depth; } else { p.redo(); } } else { bool begun = false; const int s = r.nextInt (16); p.editPattern (laneOn, s, r.nextBool() ? 1.0f : 0.0f, begun); p.editPattern (laneNote, s, (float) r.nextInt (12), begun); p.editPattern (laneGate, s, 0.2f + 3 * r.nextFloat(), begun); depth += begun ? 1 : 0; } }
            b.run (1); path[edits].push_back (p.currentStep()); juce::ignoreUnused (jump, last);
        }
        b.off (57); b.run (400); check (p.activeVoices() == 0, juce::String (edits ? "with" : "without") + " edits and undos no note is left hanging"); check (p.value ("seq_mode") > 0.5f, "and it is still on");
    }
    check (path[0] == path[1], "the playhead takes the same path, block for block");
}

// Moving one amount draws one cable, one gauge and two readouts, and tells the host only what is new
static void testCableWork()
{
    Studio b (true); b.e->showTab (Editor::tabMatrix); auto& page = *findIn<MatrixPage> (*b.e, {}); page.showCables (true); loadCables (b, 14); auto& bay = page.bay; bay.settle(); b.look (500);
    FrameCost f (*b.e); f.collector->invalidateAll(); f.draw(); auto& p = b.p; for (int i = 0; i < 30; ++i) f.frame ([] {}); f.clear();
    struct Count : juce::AudioProcessorParameter::Listener { int n = 0, starts = 0, ends = 0; void parameterValueChanged (int, float) override { ++n; } void parameterGestureChanged (int, bool s) override { ++(s ? starts : ends); } } heard;
    const auto at = bay.cablePoint (3, 0.62f); auto* amt = p.apvts.getParameter ("mx4_amt"); const auto was = routing::get (p, 3); amt->addListener (&heard); Mouse m { bay }; m.press (at); m.c.mouseDrag (m.event (at + juce::Point<float> (0, -5))); for (int i = 0; i < 40; ++i) f.frame ([] {}); f.clear(); heard.n = 0;
    bay.mouseDrag (m.event (at + juce::Point<float> (0, -20))); const int one = heard.n; for (int i = 0; i < 30; ++i) bay.mouseDrag (m.event (at + juce::Point<float> ((float) i, -20))); check (one == 1 && heard.n == 1, "moving sideways sends nothing to the host, " + juce::String (heard.n)); f.clear();
    for (int i = 0; i < 60; ++i) f.frame ([&] { bay.mouseDrag (m.event (at + juce::Point<float> (0, -20 - 30 * std::sin ((float) i * 0.2f)))); });
    check (f.now.strokes <= 60 * 12 && f.now.texts <= 60 * 45 && f.now.area < 60 * 420000.0, "a frame of a drag: " + f.text (60)); const float shown = was.amt + 20.0f / 140; bay.mouseDrag (m.event (at + juce::Point<float> (0, -20))); const auto now = routing::get (p, 3);
    check (std::abs (now.amt - juce::jlimit (-1.0f, 1.0f, shown)) < 0.001f && now.src == was.src && now.dst == was.dst && now.pol == was.pol && now.via == was.via, "the amount is exact and nothing else of the route moved, " + juce::String (now.amt, 3)); m.release();
    check (heard.starts == 1 && heard.ends == 1 && p.undo() && juce::approximatelyEqual (routing::get (p, 3).amt, was.amt) && p.redo(), "one gesture for the host, and one step of Undo"); amt->removeListener (&heard);
    // Whoever moves it, its gauge follows, also when it is not the selected one
    page.selection.set (3); for (int i = 0; i < 60; ++i) f.frame ([] {}); f.clear(); const auto before = f.picture.createCopy(); p.setValue ("mx8_amt", -0.9f); b.look (120); const auto dirty = f.collector->area; f.draw(); int changed = 0; const auto tag = b.e->getLocalPoint (&bay, bay.cablePoint (7, 0.40f + 0.05f * (float) ((7 * 7) % 5))).roundToInt();
    for (int y = -8; y <= 8; ++y) for (int x = -18; x <= 18; ++x) changed += before.getPixelAt (tag.x + x, tag.y + y) != f.picture.getPixelAt (tag.x + x, tag.y + y) ? 1 : 0; double a = 0; for (const auto& r : dirty) a += (double) r.getWidth() * r.getHeight();
    check (changed > 20 && a < 150000, "an amount moved by the host shows on its cable and costs little: " + juce::String (changed) + " pixels, " + juce::String (a / 1000, 0) + "k redrawn");
    page.selection.set (-1); for (int i = 0; i < 60; ++i) f.frame ([] {}); check (bay.stillCables() == 14, "at rest every cable is a picture");
}
static void testVersion15 (const juce::String& only)
{
    const std::pair<const char*, std::function<void()>> parts[] = { { "still", testStillCables }, { "work", testCableWork }, { "undo", [] { testSequencerUndo (false); testSequencerUndo (true); } }, { "time", testUndoInTime } };
    for (const auto& [name, f] : parts) if (only.isEmpty() || only == name) { std::cout << "Version 15: " << name << std::endl; f(); }
}
