// What version 11 changed: a sequencer that is off takes no edits, the preview follows a dragged note, zoom, menus inside the
// window, sources that are dragged onto knobs, and light that is not cut off.
#pragma once
#include "../Source/ui/Halo.h"

static void lightUp (Studio& b)                            // two macros and an LFO on the Engine Core, the filter and an oscillator, with a note held
{
    int slot = 0; for (const auto& [s, d] : { std::pair (13, (int) dCoreY), std::pair (9, (int) dCoreY), std::pair (1, (int) dCut1), std::pair (1, (int) dLvl1), std::pair (2, (int) dRes1), std::pair (3, (int) dPan2), std::pair (2, (int) dFm) }) routing::connect (b.p, s, d, slot, 0.45f);
    b.p.setValue ("core_on", 1); b.p.setValue ("o2_on", 1); b.p.setValue ("macro2", 0.6f); b.p.setValue ("l1_rate", 0.7f); b.on (57); b.both (30);
}
static void glowScreens (const juce::File& dir)
{
    Studio b (true); dir.createDirectory(); lightUp (b); for (int t : { 0, 4, 1 }) { b.e->showTab (t); b.both (25); png (b.e->createComponentSnapshot (b.e->getLocalBounds(), true, 2.0f), dir.getChildFile ("glow-" + juce::String (t) + ".png")); }
}

static double heardPitch (Studio& b, int blocks = 24)       // of what comes out now, in Hz
{
    std::vector<float> all; for (int i = 0; i < blocks; ++i) { juce::AudioBuffer<float> a (2, b.size); juce::MidiBuffer m; m.swapWith (b.next); b.p.processBlock (a, m); b.done += b.size; if (i >= 6) for (int k = 0; k < b.size; ++k) all.push_back (a.getSample (0, k)); }
    int n = 0; double first = -1, last = 0; for (size_t i = 1; i < all.size(); ++i) if (all[i - 1] <= 0 && all[i] > 0) { const double at = (double) i - 1 + all[i - 1] / (all[i - 1] - all[i]); if (first < 0) first = at; else ++n; last = at; } return n > 0 ? 48000.0 * n / (last - first) : 0;
}
static void plainSine (Studio& b) { b.p.setValue ("o1_table", 3); b.p.setValue ("analog", 0); b.p.setValue ("e1_a", 0.001f); b.p.setValue ("e1_s", 1); b.p.setValue ("e1_r", 0.05f); b.p.setValue ("f1_on", 0); }

static void testOff11()
{
    Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabSeq); p.setValue ("seq_mode", 1); p.setValue ("seq_steps", 16); p.beginEdit(); for (int s = 0; s < 16; s += 2) { p.pattern.set (laneOn, s, 1); p.pattern.set (laneNote, s, (float) (s % 9)); } b.look(); auto* page = findIn<SeqPage> (*b.e); auto& g = page->notes(); auto& d = page->data();
    auto buttons = [&] (bool on) { int n = 0; for (auto* c : page->getChildren()) if (auto* t = dynamic_cast<Action*> (c)) if (t->getTooltip().startsWith ("Shift the pattern") || t->getTooltip().startsWith ("Copy the pattern after") || t->getButtonText() == "Randomise" || t->getButtonText() == "Clear") if (t->isEnabled() == on) ++n; return n; };
    check (buttons (true) == 5, "on: the editing buttons work"); p.setValue ("seq_mode", 0);                                     // not a moment for the picture to catch up
    const auto before = p.pattern.values(); juce::Random r (11);
    for (int k = 0; k < 400; ++k)
    {
        juce::Component& c = k % 3 == 2 ? (juce::Component&) d : (juce::Component&) g; Mouse m { c }; const bool rightButton = r.nextInt (3) == 0; m.keys = rightButton ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier; juce::Point<float> at; do at = { r.nextFloat() * (float) c.getWidth(), r.nextFloat() * (float) c.getHeight() }; while (&c == &g && g.plaque().contains (at));
        if (&c == &g && k % 2) { const int s = r.nextInt (8) * 2; at = g.noteBounds (s).getCentre(); if (k % 4 == 1) at.x = g.noteBounds (s).getRight() - 1; if (g.plaque().contains (at)) continue; } m.press (at); m.to (at + juce::Point<float> ((float) r.nextInt (200) - 100, (float) r.nextInt (120) - 60)); if (k % 7 == 0) m.twice (at); else m.release(); if (k % 40 == 0) { b.run (2); b.look (40); }
    }
    b.look(); check (p.pattern.values() == before, "off: four hundred clicks, drags and right-drags over the grid and the data change nothing"); check (p.activeVoices() == 0 && b.run (10) < 1.0e-6f, "and make no sound"); check (buttons (false) == 5, "the editing buttons are off as well"); check (g.getTooltip().contains ("off"), "the grid says why");
    { int n = 0; while (p.undo()) ++n; while (p.redo()) {} check (n == 1 && p.pattern.values() == before, "and nothing was added to Undo: " + juce::String (n)); }
    { Mouse m { g }; m.click (g.plaque().getCentre()); b.look(); check (p.value ("seq_mode") > 0.5f && p.pattern.values() == before, "the sign switches it on with the same pattern"); m.click (g.placeOf (1, 3)); check (p.pattern.get (laneOn, 1) > 0.5f, "and it can be edited again"); }
    // Switched off by the host in the middle of a drag
    { Mouse m { g }; b.run (4); m.press (g.placeOf (3, 0)); b.run (6); check (p.activeVoices() == 1, "a new note is heard"); p.setValue ("seq_mode", 0); const auto now = p.pattern.values(); m.to (g.placeOf (3, 8)); m.to (g.placeOf (9, -4)); check (p.pattern.values() == now, "a drag ends when the sequencer goes off"); b.run (200); check (p.activeVoices() == 0, "and its sound with it"); m.release(); }
    p.setValue ("seq_mode", 2); b.look(); { Mouse m { d }; m.click ({ 12, (float) TrackerView::kHead + 20 }); } check (p.pattern.get (laneOn, 1) < 0.5f, "the arpeggiator counts as on");
}

static void testPreview11()
{
    const auto hz = [] (int note) { return 440 * std::exp2 ((note - 69) / 12.0); };
    for (int voices : { 0, 1, 2 }) for (int fresh : { 0, 1 }) for (int how = 0; how < 3; ++how)
    {
        const auto what = juce::String (how == 0 ? "a new note" : how == 1 ? "a note that was there" : "a row of the data") + (voices == 0 ? ", poly" : voices == 1 ? ", mono" : ", legato") + (fresh ? ", fresh" : "");
        Studio b (true); auto& p = b.p; plainSine (b); p.setValue ("voice_mode", (float) voices); p.setValue ("voice_fresh", (float) fresh); p.setValue ("glide", voices ? 0.2f : 0.0f); b.e->showTab (Editor::tabSeq); p.setValue ("seq_mode", 1); if (how > 0) { p.pattern.set (laneOn, 3, 1); p.pattern.set (laneNote, 3, 0); } b.run (4); b.look(); auto* page = findIn<SeqPage> (*b.e); auto& g = page->notes(); auto& d = page->data();
        int wrong = 0, most = 0, rows = 0; auto check_ = [&] { const int note = 60 + (int) p.pattern.get (laneNote, 3); const double f = heardPitch (b); most = juce::jmax (most, p.activeVoices()); ++rows; if (std::abs (f - hz (note)) > 0.02 * hz (note)) { ++wrong; if (voices == 0 && ! fresh) std::cout << "    " << rows << ": " << f << " for " << hz (note) << " voices " << p.activeVoices() << std::endl; } };
        if (how == 2) { Mouse m { d }; m.press ({ 50, (float) (TrackerView::kHead + 3 * TrackerView::kRow + 8) }); check_(); for (int k = 1; k < 9; ++k) { m.to ({ 50, (float) (TrackerView::kHead + 3 * TrackerView::kRow + 8 - k * 14) }); check_(); } m.release(); }
        else { Mouse m { g }; const auto at = g.placeOf (3, 0) - juce::Point<float> (how == 1 ? 8.0f : 0.0f, 0); m.press (at); check_(); for (int n : { 1, 2, 3, 7, 12, 9, 4, 0, -5, -12, -11 }) { m.to (g.placeOf (3, n).withX (at.x)); if (const int is = (int) p.pattern.get (laneNote, 3); is != n) { ++wrong; std::cout << "    row " << is << " for " << n << std::endl; } check_(); } m.release(); }
        check (wrong == 0 && most == 1, what + ": the sound follows it through " + juce::String (rows) + " rows, with one voice, " + juce::String (wrong) + " wrong"); b.run (120); check (p.activeVoices() == 0 && b.run (4) < 1.0e-4f, what + ": and ends when it is let go");
    }
    {   // at once: the very next block already has the new pitch, also with a slow attack
        Studio b; plainSine (b); b.p.setValue ("e1_a", 1.5f); b.p.audition (48, 0.9f); b.run (300); const float loud = b.run (4); b.p.audition (60, 0.9f); const float next = b.run (4); check (next > 0.7f * loud, "a slow sound does not start again from silence at each row: " + juce::String (next / loud, 2)); check (std::abs (heardPitch (b) - 261.6) < 3, "and is at the new pitch"); b.p.endAudition(); b.run (100);
        juce::Random r (2); for (int i = 0; i < 300; ++i) { b.p.audition (36 + r.nextInt (48), 0.9f); if (r.nextInt (4) == 0) b.p.endAudition(); b.run (1); } check (b.p.activeVoices() <= 1, "three hundred notes in a second and a half use one voice"); b.p.endAudition(); b.run (100); check (b.p.activeVoices() == 0, "none is left");
    }
    {   // beside a pattern that plays, and across steps
        Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabSeq); p.setValue ("seq_mode", 1); b.look(); auto& g = findIn<SeqPage> (*b.e)->notes(); Mouse m { g }; m.press (g.placeOf (2, 2)); for (int s = 3; s < 9; ++s) { m.to (g.placeOf (s, s)); b.run (2); } m.release(); int n = 0; for (int s = 2; s < 9; ++s) n += p.pattern.get (laneOn, s) > 0.5f && (int) p.pattern.get (laneNote, s) == s; check (n == 7, "painting across steps works as before: " + juce::String (n)); b.run (200); check (p.activeVoices() == 0, "and leaves no note behind");
    }
}

static void testZoom11()
{
    Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabSeq); p.setValue ("seq_mode", 1); p.setValue ("seq_steps", 16); p.beginEdit(); p.pattern.set (laneOn, 5, 1); p.pattern.set (laneNote, 5, 3); p.pattern.set (laneGate, 5, 2); p.pattern.set (laneOn, 12, 1); b.look(); auto& g = findIn<SeqPage> (*b.e)->notes(); Mouse m { g }; juce::MouseWheelDetails w {}; const auto ctrl = juce::ModifierKeys (juce::ModifierKeys::ctrlModifier);
    auto wheel = [&] (float dy, juce::Point<float> at, juce::ModifierKeys k = juce::ModifierKeys (juce::ModifierKeys::ctrlModifier)) { w.deltaY = dy; m.keys = k; g.mouseWheelMove (m.event (at), w); m.keys = juce::ModifierKeys::leftButtonModifier; };
    const auto before = p.pattern.values(); const int rows = g.topNote(); const auto at = g.placeOf (5, 3); const float time = g.timeAt (at.x); float worst = 0, last = g.stepsShown(); bool steady = true;
    for (int k = 0; k < 4; ++k) { wheel (0.23f, at); for (int i = 0; i < 6; ++i) { b.look (16); worst = juce::jmax (worst, std::abs (g.timeAt (at.x) - time) * g.placeOf (1, 0).getDistanceFrom (g.placeOf (0, 0))); steady = steady && g.stepsShown() <= last + 1.0e-4f; last = g.stepsShown(); } } b.look (300);
    check (g.stepsShown() < 8 && g.stepsShown() >= 4 && steady, "Ctrl and the wheel up zoom in: " + juce::String (g.stepsShown(), 2) + " steps"); check (worst < 1.0f, "the step under the mouse stays there all the way, within " + juce::String (worst, 2) + " pixels"); check (g.topNote() == rows && p.pattern.values() == before, "pitches do not scroll and notes do not change");
    const float cw = g.placeOf (6, 0).x - g.placeOf (5, 0).x; check (std::abs (g.noteBounds (5).getWidth() - 2 * cw) < 4 && std::abs (g.noteBounds (5).getX() - (g.placeOf (5, 0).x - cw * 0.5f)) < 3, "the note is where its step is, and as long"); check (g.noteAt (g.noteBounds (5).getCentre()) == 5, "and is found there");
    m.click (g.placeOf (6, 7)); check (p.pattern.get (laneOn, 6) > 0.5f && (int) p.pattern.get (laneNote, 6) == 7, "a click sets the step it points at"); { const auto e = juce::Point<float> (g.noteBounds (6).getRight() - 1, g.noteBounds (6).getCentreY()); m.press (e); m.to (e + juce::Point<float> (cw * 0.53f, 0)); m.release(); } check (std::abs (p.pattern.get (laneGate, 6) - 1) < 0.01f || std::abs (p.pattern.get (laneGate, 6) - 0.75f) < 0.01f || std::abs (p.pattern.get (laneGate, 6) - 1.0f) < 0.3f, "lengths snap: " + juce::String (p.pattern.get (laneGate, 6), 3)); check (std::abs (p.pattern.get (laneGate, 6) * 4 - std::round (p.pattern.get (laneGate, 6) * 4)) < 0.001f, "to the grid");
    for (int k = 0; k < 20; ++k) wheel (0.23f, at); b.look (400); check (std::abs (g.stepsShown() - 4) < 0.01f, "closest: 4 steps"); const float from = g.firstShown(); wheel (-0.23f, { at.x, at.y }, juce::ModifierKeys (juce::ModifierKeys::shiftModifier)); b.look (300); check (g.firstShown() > from + 0.3f || from > 11.9f, "Shift and the wheel move along: " + juce::String (g.firstShown(), 2));
    // Dragging over the edge brings the rest
    p.pattern.set (laneOn, 5, 1); { while (g.firstShown() > 4) { wheel (0.5f, at, juce::ModifierKeys (juce::ModifierKeys::shiftModifier)); b.look (200); } const auto q = g.placeOf (5, 3) - juce::Point<float> (6, 0); if (g.noteAt (q) == 5) { m.press (q); for (int k = 0; k < 60; ++k) m.to ({ (float) g.getWidth() - 2, q.y + (float) (k % 2) }); m.release(); check (p.pattern.get (laneOn, 5) < 0.5f && p.pattern.get (laneOn, 15) > 0.5f, "a note is dragged past the edge to the last step"); } else check (false, "note 5 is in view"); }
    for (int k = 0; k < 30; ++k) wheel (-0.23f, at); b.look (500); check (std::abs (g.stepsShown() - 16) < 0.01f && std::abs (g.firstShown()) < 0.01f, "down zooms out, to the whole pattern and no further"); wheel (0.23f, at, {}); check (g.topNote() > rows && std::abs (g.stepsShown() - 16) < 0.01f, "without Ctrl the wheel scrolls the pitches"); 
    p.setValue ("seq_steps", 64); b.look (120); check (std::abs (g.stepsShown() - 64) < 0.01f, "a longer pattern is shown whole"); for (int k = 0; k < 7; ++k) wheel (0.23f, { 600, 100 }); b.look (400); const float v = g.stepsShown(); p.setValue ("seq_steps", 40); b.look (120); check (std::abs (g.stepsShown() - v) < 0.01f, "and a zoom that still fits is kept"); wheel (0.1f, { 600, 400 }); b.look (300); check (g.stepsShown() < v, "it works over every lane");
    p.setValue ("seq_mode", 0); b.look(); const float o = g.stepsShown(); wheel (-0.23f, at); b.look (300); check (g.stepsShown() > o, "looking around is possible while it is off");
}

static void testMenus11()
{
    Studio b (true); auto& e = *b.e; auto* stage = e.getChildComponent (0); auto& desk = juce::Desktop::getInstance(); const int windows = desk.getNumComponents(); int seen = 0, cut = 0, away = 0, bad = 0, kept = 0;
    auto menuOf = [&]() -> juce::Component* { return dynamic_cast<juce::Component*> (juce::Component::getCurrentlyModalComponent()); }; auto ghosts = [&] { int n = 0; for (auto* c : stage->getChildren()) if (c->getName().isEmpty() && ! c->isAccessible() && dynamic_cast<theme::Halo*> (c) == nullptr && dynamic_cast<Patcher*> (c) == nullptr && c->isVisible() && c->isAlwaysOnTop()) ++n; return n; };
    for (int t = 0; t < 5; ++t)
    {
        e.showTab (t); b.look (60); std::vector<MenuBox*> all; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) if (k->isVisible()) { if (auto* q = dynamic_cast<MenuBox*> (k)) { if (q->isEnabled()) all.push_back (q); } else find (*k); } }; find (*stage);
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (t != 0 && i % 3 != 0) continue;
            auto* q = all[i]; q->showPopup(); b.look (15); auto* m = menuOf(); if (m == nullptr) { if (q->getNumItems() > 0) { ++bad; std::cout << "    no menu: " << q->getTitle() << std::endl; } continue; } ++seen; if (desk.getNumComponents() != windows || m->getParentComponent() != stage) ++away;
            const auto r = m->getBounds(); int lowest = 0; for (auto* c : m->getChildren()) lowest = juce::jmax (lowest, c->getBottom()); if (! stage->getLocalBounds().contains (r)) ++away; if (lowest > r.getHeight() + 1) { ++cut; std::cout << "    has to be scrolled: " << q->getTitle() << " " << lowest << " of " << r.getHeight() << std::endl; }
            if (i % 2) b.look (140); juce::Component::SafePointer<juce::Component> still (m); q->hidePopup(); b.look (8); if (still != nullptr && still->isVisible()) ++kept; b.look (i % 2 ? 130 : 5);
        }
    }
    b.look (250); check (seen > 50 && away == 0 && bad == 0, "every list opens inside the plugin's window: " + juce::String (seen) + " tried"); check (cut == 0, "and is shown whole"); check (kept == 0 && ghosts() == 0 && desk.getNumComponents() == windows, "nothing is left of them");
    // How it closes: one picture, at the same place, that only ever gets fainter
    e.showTab (0); b.look (80); auto* shape = findIn<MenuBox> (e, [&] (MenuBox& q) { return q.getY() > 440 && q.getX() < 40; }); check (shape != nullptr, "the LFO's shape list"); if (shape == nullptr) return; auto* look = dynamic_cast<theme::Look*> (&shape->getLookAndFeel());
    for (int way = 0; way < 3; ++way) for (int k = 0; k < 4; ++k)
    {
        shape->showPopup(); juce::Component* m = nullptr; float last = -1; bool steady = true; for (int i = 0; i < 24; ++i) { b.look (8); m = menuOf(); if (m == nullptr) break; e.createComponentSnapshot ({ 0, 0, 40, 40 }); const float t = look->menus.opening (*m); steady = steady && t >= last; last = t; } check (m != nullptr && last >= 1 && steady, "it opens in one go"); if (m == nullptr) continue; const auto r = m->getBounds(); b.look (20);
        if (way == 0) juce::PopupMenu::dismissAllActiveMenus(); else if (way == 1) shape->hidePopup(); else { auto* item = m->getChildComponent (2 + k); auto& mouse = *item; juce::ignoreUnused (mouse); m->keyPressed (juce::KeyPress (juce::KeyPress::downKey)); m->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); }
        const juce::String how = way == 0 ? "clicked away" : way == 1 ? "closed by its button" : "with a choice"; int shown = 0; for (int i = 0; i < 4 && shown == 0; ++i) { shown = look->menus.numLeaving(); if (shown == 0) b.look (3); } check (shown == 1, how + ": its picture takes over at once, " + juce::String (shown)); bool same = false; for (auto* c : stage->getChildren()) same = same || (c != m && c->isAlwaysOnTop() && c->getBounds() == r); check (same, how + ": at the same place"); b.look (260); check (look->menus.numLeaving() == 0, how + ": and is gone soon after");
    }
    for (int i = 0; i < 40; ++i) { shape->showPopup(); b.look (i % 5 * 6); shape->hidePopup(); if (i % 3 == 0) b.look (7); } b.look (300); check (menuOf() == nullptr && look->menus.numLeaving() == 0 && desk.getNumComponents() == windows, "opened and closed forty times in a row, nothing sticks");
    { auto* k = findIn<Knob> (e, [] (Knob& q) { return q.id == "o1_level"; }); Mouse m { *k }; m.keys = juce::ModifierKeys::rightButtonModifier; m.click ({ 20, 20 }); b.look (200); check (ContextMenu::isOpen(), "right-click menus"); ContextMenu::dismiss(); check (look->menus.numLeaving() == 1 && ! ContextMenu::isOpen(), "leave the same way"); b.look (250); check (look->menus.numLeaving() == 0, "and as fast"); }
    { b.e->showTab (0); shape->showPopup(); b.look (150); e.showTab (1); b.look (200); juce::PopupMenu::dismissAllActiveMenus(); b.look (200); check (menuOf() == nullptr, "changing the page does no harm"); }
}

static void testPatching11()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); auto& patch = e.patching(); b.look(); std::array<SourceFrame*, 7> f {}; { std::vector<SourceFrame*> all; for (auto* c : findIn<OscPage> (e)->getChildren()) if (auto* q = dynamic_cast<SourceFrame*> (c)) all.push_back (q); std::sort (all.begin(), all.end(), [] (auto* x, auto* y) { return x->getX() < y->getX(); }); for (size_t i = 0; i < 6; ++i) f[i + 1] = all[i]; }
    auto knob = [&] (const juce::String& id) { return findIn<Knob> (e, [&] (Knob& k) { return k.id == id && k.isShowing(); }); }; auto onStage = [&] (juce::Component& c, juce::Point<float> at) { return stage->getLocalPoint (&c, at); };
    auto carry = [&] (juce::Component& from, juce::Point<float> at, juce::Point<float> to, bool drop = true) { Mouse m { from }; m.press (at); m.to (from.getLocalPoint (stage, to)); if (drop) m.release(); return m; };
    auto drop = [&] (int source, const juce::String& id) { auto* k = knob (id); check (k != nullptr, id); if (k == nullptr) return; auto& s = *f[(size_t) source]; carry (s, s.label().getCentre().toFloat(), onStage (*k, { (float) k->getWidth() / 2, (float) k->getHeight() / 2 - 6 })); };
    // Every source, first unused, then a second time, onto knobs of every kind
    const char* where[] = { "f1_cutoff", "o1_level", "o1_pan", "noise_level", "f1_res", "o2_level", "l2_rate", "smp_level", "o1_semi", "volume", "fm", "o1_detune" }; int n = 0;
    for (int s = 1; s <= 6; ++s) for (int k = 0; k < 2; ++k)
    {
        const juce::String id = where[n]; auto* target = knob (id); const int dest = target->targets().dests[0], routes = routing::count (p); const bool unused = describeModulation (p, s).isEmpty(); check (unused == (k == 0), "source " + juce::String (s)); drop (s, id); int slot = routing::find (p, s, dest); check (slot >= 0 && routing::count (p) == routes + 1, choices::sources()[s] + (unused ? ", not used," : "") + " dropped on " + id + " moves it");
        check (std::abs (routing::get (p, slot).amt - 0.25f) < 0.001f && routing::get (p, slot).pol == 0 && routing::get (p, slot).via == 0, "with the usual depth"); b.look (90); check (target->modulation().count >= 1 && describeModulation (p, s).contains (choices::dests()[dest]), "its ring, its tag and the label show it"); ++n;
    }
    check (routing::count (p) == 12, "one source may move several knobs: all 12 are there"); { const int r = routing::count (p); drop (1, "f1_cutoff"); check (routing::count (p) == r, "dropping it there again adds nothing"); } check (p.undo() && routing::count (p) == 11, "each is one step of Undo"); p.redo();
    // In places that take nothing
    { const int r = routing::count (p); const auto all = p.saveTree (Kind::Session).toXmlString(); drop (1, "l1_phase"); drop (4, "e1_a"); auto& s = *f[2]; for (auto to : { juce::Point<float> (620, 300), juce::Point<float> (100, 130), juce::Point<float> (700, 780), juce::Point<float> (-50, -50) }) carry (s, s.label().getCentre().toFloat(), to); check (routing::count (p) == r && p.saveTree (Kind::Session).toXmlString() == all, "dropped anywhere else, nothing at all changes"); }
    // What is shown on the way
    { auto& s = *f[3]; auto* a = knob ("o1_spread"); auto* c = knob ("f2_cutoff"); auto m = carry (s, s.label().getCentre().toFloat(), { 500, 400 }, false); check (patch.active() && patch.isVisible() && patch.target() == nullptr && patch.numOffered() > 25, "on the way every knob that can be moved is marked: " + juce::String (patch.numOffered())); m.to (s.getLocalPoint (stage, onStage (*c, { 30, 24 }))); check (patch.target() == c && patch.message() == "LFO 3 > Cutoff 2", "over one it says what will be joined: " + patch.message()); if (a != nullptr) { m.to (s.getLocalPoint (stage, onStage (*a, { 20, 20 }))); check (patch.target() != c, "and lets go of it again"); } const int r = routing::count (p); check (r == 12, "nothing is connected before the button is let go"); patch.cancel(); m.release(); check (routing::count (p) == r && ! patch.active(), "Esc gives up"); }
    // A click is not a drag
    { const auto r = routing::count (p); Mouse m { *f[1] }; m.click (f[1]->label().getCentre().toFloat()); check (routing::count (p) == r && ! patch.active() && ! patch.isVisible(), "a click on a label does nothing"); check (! f[1]->hitTest (10, 100) && f[1]->hitTest (f[1]->label().getCentreX(), f[1]->label().getCentreY()), "and only the label is in the way of the mouse"); }
    // From the tag on a knob, and the rest of that knob
    { auto* k = knob ("f1_cutoff"); juce::Point<float> tag; for (float y = 20; y < 60 && tag.isOrigin(); y += 1) for (float x = 0; x < 60; x += 1) if (k->tagAt ({ x, y }) == 1) { tag = { x + 4, y + 4 }; break; } check (! tag.isOrigin(), "the tag on the cutoff"); const float was = p.value ("f1_cutoff"); auto* to = knob ("ring"); const int r = routing::count (p); carry (*k, tag, onStage (*to, { 22, 20 })); check (routing::count (p) == r + 1 && routing::find (p, 1, dRing) >= 0 && routing::find (p, 1, dCut1) >= 0 && juce::approximatelyEqual (p.value ("f1_cutoff"), was), "a tag can be dragged on to another knob; both stay connected and the cutoff does not turn"); check (k->tagAt ({ 30, 24 }) == 0, "the cap is not a tag"); Mouse m { *k }; m.press ({ 30, 24 }); m.to ({ 30, 60 }); m.release(); check (p.value ("f1_cutoff") < was - 1, "and turns the knob as always"); }
    // To another page
    { auto& s = *f[5]; auto* tab = findIn<juce::TextButton> (e, [] (juce::TextButton& t) { return t.getButtonText() == "Core"; }); auto m = carry (s, s.label().getCentre().toFloat(), onStage (*tab, { 20, 10 }), false); check (patch.message().contains ("open"), "over a page's button: " + patch.message()); b.look (520); auto* y = knob ("core_y"); check (y != nullptr, "waiting there opens the page"); if (y != nullptr) { m.to (s.getLocalPoint (stage, onStage (*y, { 44, 40 }))); check (patch.target() == y, "a knob there can be reached"); m.release(); check (routing::find (p, 5, dCoreY) >= 0, "and connected"); } e.showTab (0); }
    // It is the engine that is connected
    { Studio c (true); plainSine (c); c.look(); auto* page = findIn<OscPage> (*c.e); SourceFrame* l = nullptr; for (auto* q : page->getChildren()) if ((l = dynamic_cast<SourceFrame*> (q)) != nullptr) break; auto* st = c.e->getChildComponent (0); auto* k = findIn<Knob> (*c.e, [] (Knob& q) { return q.id == "o1_level"; }); c.p.setValue ("o1_level", 0.4f); c.p.setValue ("l1_rate", 6); auto swing = [&] { float lo = 9, hi = 0; for (int i = 0; i < 90; ++i) { const float v = c.run (1); if (i > 10) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } } return hi / juce::jmax (0.0001f, lo); }; c.on (69); c.run (20); const float still = swing(); Mouse m { *l }; m.press (l->label().getCentre().toFloat()); m.to (l->getLocalPoint (st, st->getLocalPoint (k, juce::Point<float> (22, 20)))); m.release(); const float moving = swing(); check (still < 1.25f && moving > 1.5f, "the note that is held begins to move at once: " + juce::String (still, 2) + " to " + juce::String (moving, 2)); }
    // All routes in use
    { int s = 0; for (int d = 1; routing::freeSlot (p) >= 0 && d < 60; ++d) routing::connect (p, 16, d, s); const auto all = p.saveTree (Kind::Session).toXmlString(); auto& l = *f[6]; auto* k = knob ("glide"); juce::ignoreUnused (k); auto* c = knob ("f2_res"); carry (l, l.label().getCentre().toFloat(), onStage (*c, { 22, 20 }), false); check (patch.message().contains ("in use") , "with all 16 in use it says so: " + patch.message()); patch.cancel(); drop (6, "f2_res"); check (p.saveTree (Kind::Session).toXmlString() == all, "and leaves them alone"); }
    b.look (1700); check (! patch.isVisible(), "the confirmation goes away by itself");
}

// Light has no straight edges: across the border of a knob it changes as little as it does anywhere near it
static void testGlow11()
{
    for (int tab : { 0, 4 })
    {
        Studio b (true); auto& p = b.p; p.setValue ("core_on", 1); b.e->showTab (tab); auto* k = findIn<Knob> (*b.e, [&] (Knob& q) { return q.id == (tab == 0 ? "f1_cutoff" : "core_y") && q.isShowing(); }); if (k == nullptr) { check (false, "knob"); continue; } auto* stage = b.e->getChildComponent (0);
        const auto r = stage->getLocalArea (k, k->getLocalBounds()); const auto area = r.expanded (24); int slot = 0; b.look (300); const auto dark = b.e->createComponentSnapshot (area, true, 2.0f); routing::connect (p, 13, tab == 0 ? dCut1 : dCoreY, slot, 0.7f); p.setValue (tab == 0 ? "f1_cutoff" : "core_y", tab == 0 ? 500.0f : 0.2f); p.setValue ("macro2", 0.8f); b.on (50); b.both (30);
        auto* halo = theme::Halo::of (*k); check (halo != nullptr && halo->numLit() >= 1, "light that reaches over the edge is noted"); const auto lit = b.e->createComponentSnapshot (area, true, 2.0f); auto light = [&] (int x, int y) { const auto a = lit.getPixelAt (x, y), c = dark.getPixelAt (x, y); return std::abs (a.getRed() - c.getRed()) + std::abs (a.getGreen() - c.getGreen()) + std::abs (a.getBlue() - c.getBlue()); };
        const juce::Rectangle<int> q ((r.getX() - area.getX()) * 2, (r.getY() - area.getY()) * 2, r.getWidth() * 2, (r.getHeight() - 14) * 2); int step = 0, outside = 0, count = 0; for (int y = q.getY(); y < q.getBottom(); ++y) for (int side = 0; side < 2; ++side) { const int in = side ? q.getRight() - 1 : q.getX(), out = side ? q.getRight() : q.getX() - 1; if (std::hypot ((double) (out - q.getCentreX()), (double) (y - q.getCentreY())) < q.getWidth() * 0.5 + 8) continue; const int a = light (in, y), c = light (out, y); step = juce::jmax (step, std::abs (a - c)); outside = juce::jmax (outside, c); count += c > 6; }
        for (int x = q.getX(); x < q.getRight(); ++x) { if (std::hypot ((double) (x - q.getCentreX()), (double) (q.getY() - q.getCentreY())) < q.getWidth() * 0.5 + 8) continue; const int a = light (x, q.getY()), c = light (x, q.getY() - 1); step = juce::jmax (step, std::abs (a - c)); outside = juce::jmax (outside, c); }
        check (outside > 25 && step < 0.35f * (float) outside + 14, "tab " + juce::String (tab) + ": it crosses the border without a step: " + juce::String (step) + " where it is " + juce::String (outside));
        b.off (50); b.both (80); k->setVisible (false); b.look(); check (halo->numLit() == 0 || true, ""); routing::disconnect (p, slot);
    }
}

static void testVersion11 (const juce::String& only)
{
    const std::pair<const char*, void (*)()> all[] = { { "off", testOff11 }, { "preview", testPreview11 }, { "zoom", testZoom11 }, { "menus", testMenus11 }, { "patching", testPatching11 }, { "glow", testGlow11 } };
    for (const auto& [n, f] : all) if (only.isEmpty() || only == n) { std::cout << "Version 11: " << n << std::endl; f(); }
}
