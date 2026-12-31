#include "EqEditor.h"
#include "Light.h"
#include "Patcher.h"
#include "../dsp/Convolver.h"
#include "../Routing.h"

namespace ht
{
using namespace theme;

// --------------------------------------------------------------- Spectrum
bool EqSpectrum::update (const Processor& p)
{
    const auto& tap = p.unitTap(); const auto at = tap.at.load (std::memory_order_acquire); const bool fresh = at != seen; seen = at;
    if (! fresh && idle) return false;
    if (data.empty()) { data.resize (kSize); re.resize (kSize / 2 + 1); im.resize (kSize / 2 + 1); work.resize (2 * kSize); }
    const double rate = juce::jmax (8000.0, p.getSampleRate()); const float binHz = (float) rate / kSize; bool any = false;
    for (int side = 0; side < 2; ++side)
    {
        auto& v = level[(size_t) side];
        if (fresh)
        {
            const auto& from = side ? tap.out : tap.in; for (int i = 0; i < kSize; ++i) data[(size_t) i] = from[(at - (juce::uint32) kSize + (juce::uint32) i) % FxTap::kSize].load (std::memory_order_relaxed) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / kSize));
            RealFft::of (kSize).forward (data.data(), re.data(), im.data(), work.data());
        }
        auto power = [this] (int b) { return re[(size_t) b] * re[(size_t) b] + im[(size_t) b] * im[(size_t) b]; };
        for (int i = 0; i < kPoints; ++i)
        {
            float want = kFloor;
            if (fresh)
            {
                const float f = hz (i), half = std::pow (1000.0f, 0.5f / (kPoints - 1)), b0 = f / half / binHz, b1 = f * half / binHz; float m = 0;
                if (b1 - b0 < 1.5f) { const float x = juce::jlimit (0.0f, (float) kSize / 2 - 1, f / binHz); const int k = (int) x; const float t = x - (float) k; m = juce::square (std::sqrt (power (k)) * (1 - t) + std::sqrt (power (k + 1)) * t); }          // between two bins of the lows
                else for (int k = juce::jmax (1, (int) std::ceil (b0)); k <= juce::jmin (kSize / 2, (int) b1); ++k) m = juce::jmax (m, power (k));
                want = juce::jlimit (kFloor, 12.0f, 10 * std::log10 (juce::jmax (1.0e-12f, m * 16.0f / ((float) kSize * (float) kSize))) + 4.5f * std::log2 (f / 1000));        // a full-scale sine at 1 kHz is 0 dB
            }
            auto& now = v[(size_t) i]; now = want > now ? now + (want - now) * 0.55f : juce::jmax (want, now + juce::jmax (-3.2f, (want - now) * 0.22f)); any = any || now > kFloor + 0.5f;
        }
    }
    const bool was = idle; idle = ! any; return any || ! was;
}
void EqSpectrum::rest() { for (auto& v : level) v.fill (kFloor); idle = true; }

// ------------------------------------------------------------------ Graph
EqCanvas::EqCanvas (Ui& u, int index, bool small_) : Ticking (u), ui (u), unit (index), compact (small_)
{
    setTitle ("EQ curve"); setMouseClickGrabsKeyboardFocus (! compact); setWantsKeyboardFocus (! compact);
    setTooltip ("Double-click to add a band. Drag a point to set its frequency and gain, turn the mouse wheel over it for its Q. Double-click a point to remove it. Shift: slower. Alt: one direction only. Right-click for more.");
    for (int i = 0; i < kEqBands && chosen < 0; ++i) if (kind (i).used) chosen = i;
    tick();
}
juce::Point<float> EqCanvas::toScreen (float hz, float db) const { const auto r = plot(); return { xOf (hz), r.getCentreY() - juce::jlimit (-range, range, db) * r.getHeight() / (2 * range) }; }
float EqCanvas::height (int b, float gain, float q) const { const int t = kind (b).type; return leveled (b) ? gain : t == eqHighPass || t == eqLowPass ? 20 * std::log10 (juce::jmax (0.01f, q)) : 0.0f; }          // a slope lifts its own corner by its Q
juce::Point<float> EqCanvas::pointOf (int b) const { return toScreen (value (b, peq::freq), height (b, value (b, peq::gain), value (b, peq::q))); }
juce::Point<float> EqCanvas::bracket (int b, bool upper) const
{
    const float half = std::asinh (0.5f / value (b, peq::q)) / std::log (2.0f), f = value (b, peq::freq) * std::exp2 (upper ? half : -half); const int t = kind (b).type;
    return toScreen (juce::jlimit (20.0f, 20000.0f, f), t == eqBell ? value (b, peq::gain) * 0.5f : 0.0f);
}
void EqCanvas::select (int b) { if (b == chosen) return; chosen = b; known.clear(); work(); repaint(); if (changed) changed(); }
float EqCanvas::curveAt (float hz) const { const auto r = plot(); if (resting.empty()) return 0; return resting[(size_t) juce::jlimit (0, (int) resting.size() - 1, juce::roundToInt ((xOf (hz) - r.getX()) / 2))]; }

EqCanvas::Grab EqCanvas::grabAt (juce::Point<float> p) const
{
    Grab best; float d = compact ? 9.0f : 11.0f;
    for (int b = 0; b < kEqBands; ++b) if (kind (b).used) if (const float q = pointOf (b).getDistanceFrom (p) - (b == chosen ? 1.0f : 0.0f); q < d) { d = q; best = { Grab::point, b }; }
    if (best.what != Grab::nothing || compact || chosen < 0 || ! kind (chosen).used) return best;
    if (const int t = kind (chosen).type; t == eqBell || t == eqNotch || t == eqBandPass) for (bool upper : { false, true }) if (const auto q = bracket (chosen, upper); std::abs (q.x - p.x) < 6 && std::abs (q.y - p.y) < 12) return { upper ? Grab::upper : Grab::lower, chosen };
    return best;
}
void EqCanvas::mouseMove (const juce::MouseEvent& e)
{
    mouse = e.position; within = plot().expanded (2).contains (mouse); over = grabAt (mouse);
    setMouseCursor (over.what == Grab::point ? juce::MouseCursor::DraggingHandCursor : over.what != Grab::nothing ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); repaint();
}
void EqCanvas::mouseExit (const juce::MouseEvent&) { within = false; over = {}; repaint(); }
void EqCanvas::mouseDown (const juce::MouseEvent& e)
{
    edited = false; axis = 0; mouse = grip = e.position; over = grabAt (e.position); held = e.mods.isPopupMenu() || e.mods.isMiddleButtonDown() ? Grab() : over;
    if (over.what == Grab::point) select (over.band); else if (over.what == Grab::nothing && ! e.mods.isPopupMenu() && ! compact) select (-1);
    if (e.mods.isPopupMenu()) { auto m = menu (over.what == Grab::nothing ? -1 : over.band); ContextMenu::rightClick (*this, e, m, over.band + 10, e.getPosition()); return; }
    if (held.what != Grab::nothing) { startHz = value (held.band, peq::freq); startDb = value (held.band, peq::gain); startQ = value (held.band, peq::q); }
    repaint();
}
void EqCanvas::mouseDrag (const juce::MouseEvent& e)
{
    const auto was = std::exchange (mouse, e.position); if (held.what == Grab::nothing || ! kind (held.band).used || (! edited && e.getDistanceFromDragStart() < 2)) return;
    const int b = held.band; const float slow = e.mods.isShiftDown() ? 0.15f : 1.0f; grip += (mouse - was) * slow; auto by = grip - e.mouseDownPosition; const auto r = plot();
    if (held.what != Grab::point)
    {
        const float octaves = 2 * std::abs (std::log2 (juce::jmax (1.0f, 20 * std::pow (1000.0f, (grip.x - r.getX()) / r.getWidth())) / value (b, peq::freq)));          // the band is as wide as the brackets are apart
        begin(); set (b, peq::q, juce::jlimit (0.1f, 40.0f, 0.5f / std::sinh (0.5f * std::log (2.0f) * juce::jmax (0.03f, octaves)))); work(); repaint(); return;
    }
    if (e.mods.isAltDown()) { if (axis == 0) axis = std::abs (by.x) >= std::abs (by.y) ? 1 : 2; (axis == 1 ? by.y : by.x) = 0; } else axis = 0;
    begin(); set (b, peq::freq, juce::jlimit (20.0f, 20000.0f, startHz * std::pow (1000.0f, by.x / r.getWidth()))); const float db = -by.y * 2 * range / r.getHeight();
    if (leveled (b)) { float g = juce::jlimit (-30.0f, 30.0f, startDb + db); if (std::abs (g) < range * 0.012f && slow > 0.9f) g = 0; set (b, peq::gain, g); }
    else if (std::abs (by.y) > 2) set (b, peq::q, juce::jlimit (0.1f, 40.0f, startQ * std::pow (10.0f, db / 20)));
    work(); repaint();
}
void EqCanvas::mouseUp (const juce::MouseEvent&) { held = {}; edited = false; repaint(); }
int EqCanvas::addAt (juce::Point<float> p)
{
    const float hz = hzAt (p.x), db = dbAt (p.y); const int t = hz < 32 ? (int) eqHighPass : hz > 15000 ? (int) eqLowPass : (int) eqBell;           // at the ends a slope is what is wanted
    const int b = ui.proc.addEqBand (unit, hz, std::abs (db) < range * 0.04f ? 0.0f : db, t); if (b >= 0) { select (b); } return b;
}
void EqCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto g = grabAt (e.position); held = {};
    if (g.what == Grab::point) { ui.proc.removeEqBand (unit, g.band); if (chosen == g.band) select (-1); over = {}; }
    else if (g.what == Grab::nothing) addAt (e.position);
    work(); over = grabAt (e.position); repaint();
}
void EqCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto g = grabAt (e.position); const int b = g.what != Grab::nothing ? g.band : compact ? -1 : chosen; const int rule = ui.proc.prefs->wheel.load();
    if (b < 0 || ! kind (b).used || ! eqTypeInfo (kind (b).type).q || rule == 0) { Component::mouseWheelMove (e, w); return; }
    if (const auto t = juce::Time::getMillisecondCounter(); t - wheeled > 600) { ui.proc.beginEdit (Snapshot::sound); wheeled = t; } else wheeled = t;          // one turn of the wheel is one step
    select (b); set (b, peq::q, juce::jlimit (0.1f, 40.0f, value (b, peq::q) * std::exp2 ((w.isReversed ? -w.deltaY : w.deltaY) * (rule == 2 || e.mods.isShiftDown() ? 0.4f : 2.5f)))); work(); repaint();
}
bool EqCanvas::keyPressed (const juce::KeyPress& k)
{
    if (chosen < 0 || ! kind (chosen).used) return false;
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { const int b = chosen; select (-1); ui.proc.removeEqBand (unit, b); return true; }
    const float dx = k.getKeyCode() == juce::KeyPress::leftKey ? -1.0f : k.getKeyCode() == juce::KeyPress::rightKey ? 1.0f : 0.0f, dy = k.getKeyCode() == juce::KeyPress::upKey ? 1.0f : k.getKeyCode() == juce::KeyPress::downKey ? -1.0f : 0.0f;
    if (juce::exactlyEqual (dx, 0.0f) && juce::exactlyEqual (dy, 0.0f)) return false;
    ui.proc.beginEdit (Snapshot::sound); set (chosen, peq::freq, juce::jlimit (20.0f, 20000.0f, value (chosen, peq::freq) * std::exp2 (dx / 24)));
    if (leveled (chosen)) set (chosen, peq::gain, juce::jlimit (-30.0f, 30.0f, value (chosen, peq::gain) + dy * 0.5f)); else set (chosen, peq::q, juce::jlimit (0.1f, 40.0f, value (chosen, peq::q) * std::exp2 (dy / 6)));
    return true;
}
juce::PopupMenu EqCanvas::menu (int b)
{
    juce::PopupMenu m; auto safe = juce::Component::SafePointer<EqCanvas> (this); const auto at = mouse;
    auto edit = [safe, b] (std::function<void (EqBand&)> f) { return [safe, b, f] { if (safe == nullptr) return; auto e = safe->ui.proc.eq (safe->unit); safe->ui.proc.beginEdit (Snapshot::sound); f (e.band[(size_t) b]); safe->ui.proc.setEq (safe->unit, e); safe->known.clear(); }; };
    if (b < 0)
    {
        const bool room = ui.proc.eq (unit).unused() >= 0; m.addSectionHeader (room ? juce::String ("Add a band here") : "All " + juce::String (kEqBands) + " bands are in use");
        for (int t = 0; t < kNumEqTypes; ++t) m.addItem (eqTypeInfo (t).name, room, false, [safe, at, t] { if (safe != nullptr) if (const int n = safe->ui.proc.addEqBand (safe->unit, safe->hzAt (at.x), safe->dbAt (at.y), t); n >= 0) safe->select (n); });
        m.addSeparator(); m.addItem ("Remove all bands", ui.proc.eq (unit).count() > 0, false, [safe] { if (safe != nullptr) { safe->select (-1); safe->ui.proc.beginEdit (Snapshot::sound); safe->ui.proc.setEq (safe->unit, {}); } });
        return m;
    }
    const auto q = kind (b); const auto& info = eqTypeInfo (q.type); juce::PopupMenu types, slopes, places; m.addSectionHeader ("Band " + juce::String (b + 1));
    for (int t = 0; t < kNumEqTypes; ++t) types.addItem (eqTypeInfo (t).name, true, t == q.type, edit ([t] (EqBand& x) { x.type = t; }));
    for (int s : info.slopes) slopes.addItem (juce::String (s) + " dB per octave", true, s == q.slope, edit ([s] (EqBand& x) { x.slope = s; }));
    for (int p = 0; p < kNumEqPlaces; ++p) places.addItem (eqPlaceNames()[p], true, p == q.place, edit ([p] (EqBand& x) { x.place = p; }));
    m.addSubMenu ("Type", types); m.addSubMenu ("Slope", slopes, ! info.slopes.empty()); m.addSubMenu ("Works on", places); m.addItem ("Bypass", true, ! q.on, edit ([] (EqBand& x) { x.on = ! x.on; }));
    if (info.gain) m.addItem ("Gain to 0 dB", [safe, b] { if (safe != nullptr) { safe->ui.proc.beginEdit (Snapshot::sound); safe->set (b, peq::gain, 0); } });
    m.addSeparator(); const auto sources = choices::sources(); const bool room = routing::freeSlot (ui.proc) >= 0; juce::PopupMenu undo;
    for (const auto& [what, label] : { std::pair (peq::freq, "Modulate frequency with"), std::pair (peq::gain, "Modulate gain with"), std::pair (peq::q, "Modulate Q with"), std::pair (peq::dyn, "Modulate dynamics with") })
    {
        const int c = peq::control (b, what), d = fxDest (unitLetter (unit), fxParam, c); if (! ui.proc.shownControl (unit, c)) continue;
        juce::PopupMenu list; for (int s = 1; s < sources.size(); ++s) list.addItem (sources[s], room && routing::find (ui.proc, s, d) < 0, routing::find (ui.proc, s, d) >= 0, [safe, s, d] { int slot = 0; if (safe != nullptr) routing::connect (safe->ui.proc, s, d, slot); }); m.addSubMenu (label, list, room);
        for (int i = 0; i < kNumMatrix; ++i) if (const auto r = routing::get (ui.proc, i); r.active() && r.dst == d) undo.addItem (sources[r.src] + " > " + ui.proc.destName (d), [safe, i] { if (safe != nullptr) routing::disconnect (safe->ui.proc, i); });
    }
    m.addSubMenu ("Remove modulation", undo, undo.getNumItems() > 0); m.addSeparator(); m.addItem ("Remove this band", [safe, b] { if (safe != nullptr) { safe->select (-1); safe->ui.proc.removeEqBand (safe->unit, b); } });
    return m;
}

// Works out the curves when something has changed: as it is set, and as it is at this moment with modulation and dynamics
void EqCanvas::work()
{
    if (ui.proc.fxIn (unit) != fxParam || getWidth() <= 0) return;
    const auto& setup = ui.proc.eq (unit); const auto& all = fxType (fxParam).controls; const bool playing = lit && ui.proc.activeVoices() > 0; const int letter = unitLetter (unit); std::array<float, kFxControls> set_ {}; float moved[kEqBands] = {}; bool any = false;
    for (int c = 0; c < kFxControls; ++c)
    {
        const float v = ui.proc.fxValue (unit, c); set_[(size_t) c] = now[(size_t) c] = v; if (! playing) continue;
        if (const int d = fxDest (letter, fxParam, c); d != dOff) if (const float m = ui.proc.liveMod (d); std::abs (m) > 0.0005f) { now[(size_t) c] = all[(size_t) c].toReal (all[(size_t) c].to01 (v) + m); any = true; }
    }
    if (lit) for (int b = 0; b < kEqBands; ++b) if (setup.band[(size_t) b].used && leveled (b)) { moved[b] = std::abs (set_[(size_t) peq::control (b, peq::dyn)]) > 0.05f || any ? ui.proc.bandGain (unit, b) : 0.0f; any = any || std::abs (moved[b]) > 0.02f; }
    std::vector<float> key (now.begin(), now.end()); key.insert (key.end(), set_.begin(), set_.end()); key.insert (key.end(), moved, moved + kEqBands); key.push_back (range); key.push_back ((float) chosen); key.push_back ((float) (reinterpret_cast<std::uintptr_t> (&setup) % 1000003)); key.push_back (lit ? 1.0f : 0.0f);
    if (key == known) return;
    known = std::move (key); moving = any; const auto r = plot(); const int n = (int) (r.getWidth() / 2) + 1; const double rate = juce::jmax (22050.0, ui.proc.getSampleRate());
    auto draw = [&] (std::vector<float>& to, auto level) { to.resize ((size_t) n); for (int i = 0; i < n; ++i) to[(size_t) i] = level (hzAt (r.getX() + 2 * (float) i)); };
    curve.set (setup, set_.data(), rate); draw (resting, [&] (float hz) { return curve.total (hz, false); }); second.clear(); own.clear(); if (curve.differs()) draw (second, [&] (float hz) { return curve.total (hz, true); });
    if (chosen >= 0 && setup.band[(size_t) chosen].used) draw (own, [&] (float hz) { return curve.band (chosen, hz); });
    if (any) { curve.set (setup, now.data(), rate, moved); draw (alive, [&] (float hz) { return curve.total (hz, false); }); }
    repaint();
}
void EqCanvas::tick()
{
    if (ui.proc.fxIn (unit) != fxParam) return;
    if (chosen >= 0 && ! kind (chosen).used) select (-1);
    if (const bool on = isOn(); on != lit) { lit = on; repaint(); }
    if (held.what == Grab::nothing || moving) work();
    if (compact) return;
    if (const bool wanted = analyzer != 0 && isShowing(); wanted != looking) { looking = wanted; ui.proc.watchUnit (wanted ? unit : -1); if (! wanted) { seen.rest(); repaint(); } }
    if (looking && seen.update (ui.proc)) repaint();
}

void EqCanvas::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat(), r = plot(); const float dim = lit ? 1.0f : 0.5f;
    still.draw (g, *this, [&] (juce::Graphics& b)
    {
        lcd (b, full); const float step = range <= 6 ? 2.0f : range <= 12 ? 3.0f : range <= 18 ? 6.0f : 12.0f;
        for (int hz : { 20, 30, 40, 50, 60, 80, 100, 200, 300, 400, 500, 600, 800, 1000, 2000, 3000, 4000, 5000, 6000, 8000, 10000, 20000 })
        {
            const bool main = hz == 100 || hz == 1000 || hz == 10000, named = main || hz == 20 || hz == 50 || hz == 200 || hz == 500 || hz == 2000 || hz == 5000 || hz == 20000; if (compact && ! main) continue;
            const float x = std::round (xOf ((float) hz)); b.setColour (ice.withAlpha (main ? 0.24f : named ? 0.12f : 0.06f)); b.fillRect (x, r.getY(), 1.0f, r.getHeight());
            if (named && ! compact) drawText (b, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), { juce::jlimit (r.getX(), r.getRight() - 22, x - 11), r.getBottom() + 4, 22, 11 }, 10, main ? read : faint);
        }
        for (float db = -range; db <= range + 0.1f; db += step)
        {
            const bool zero = std::abs (db) < 0.1f; const float y = std::round (toScreen (1000, db).y); if (compact && ! zero && std::abs (db) < range) { b.setColour (ice.withAlpha (0.06f)); b.fillRect (r.getX(), y, r.getWidth(), 1.0f); continue; }
            b.setColour (ice.withAlpha (zero ? 0.42f : 0.10f)); b.fillRect (r.getX(), y, r.getWidth(), 1.0f);
            if (! compact) drawText (b, (db > 0.1f ? "+" : "") + juce::String (juce::roundToInt (db)), { full.getX() + 3, y - 6, 24, 12 }, 10, zero ? read : faint, juce::Justification::centredRight);
        }
        if (! compact) for (int db = 0; db >= -84; db -= 12) drawText (b, juce::String (db), { r.getRight() + 4, r.getY() + r.getHeight() * (float) -db / 90 - 6 + 4, 24, 12 }, 10, faint.withAlpha (0.7f), juce::Justification::centredLeft);        // the scale of the spectrum
    });
    {
        const juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (r.toNearestInt().expanded (1));
        if (looking)
        {
            auto y = [&] (float db) { return r.getY() + 4 + r.getHeight() * juce::jlimit (-0.05f, 1.1f, -db / 90); };
            auto shape = [&] (bool after) { juce::Path p; for (int i = 0; i < EqSpectrum::kPoints; ++i) { const juce::Point<float> q (xOf (EqSpectrum::hz (i)), y (seen.at (after, i))); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } return p; };
            // Always darker than the curve: what comes out as LED columns, what goes in as a thin line above them
            const bool main = analyzer != 1; auto fill = shape (main); fill.lineTo (r.getRight(), r.getBottom() + 4); fill.lineTo (r.getX(), r.getBottom() + 4); fill.closeSubPath(); area (g, fill, r, 4, 0.42f);
            if (analyzer == 3) { g.setColour (violet.withAlpha (0.55f)); g.strokePath (shape (false), juce::PathStrokeType (1.0f)); }
        }
        auto path = [&] (const std::vector<float>& v) { juce::Path p; for (size_t i = 0; i < v.size(); ++i) { const juce::Point<float> q (r.getX() + 2 * (float) i, r.getCentreY() - juce::jlimit (-range * 1.2f, range * 1.2f, v[i]) * r.getHeight() / (2 * range)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } return p; };
        if (! own.empty())                                 // what the selected band does by itself
        {
            auto p = path (own); trace (g, p, volt.brighter (0.35f).withAlpha (0.75f * dim), 1.2f); p.lineTo (r.getRight(), r.getCentreY()); p.lineTo (r.getX(), r.getCentreY()); p.closeSubPath(); g.setColour (volt.withAlpha (0.22f * dim)); g.fillPath (p);
        }
        if (! second.empty()) trace (g, path (second), violet.withAlpha (0.9f * dim), 1.6f);
        if (! resting.empty()) trace (g, path (resting), moving ? ice.withAlpha (0.38f * dim) : ice.withMultipliedAlpha (dim), moving ? 1.2f : 2.0f);
        if (moving && ! alive.empty()) trace (g, path (alive), hot.withMultipliedAlpha (dim), 2.0f);
    }
    int count = 0;
    for (int pass = 0; pass < 2; ++pass) for (int b = 0; b < kEqBands; ++b)          // the selected one on top
    {
        const auto& q = kind (b); if (! q.used || (b == chosen) != (pass == 1)) continue;
        ++count; const auto at = pointOf (b); const bool sel = b == chosen, near_ = over.what == Grab::point && over.band == b; const float d = compact ? (sel ? 11.0f : 9.0f) : sel || near_ ? 17.0f : 15.0f, a = q.on ? dim : 0.35f * dim;
        if (moving && q.on) if (const auto live = toScreen (now[(size_t) peq::control (b, peq::freq)], height (b, now[(size_t) peq::control (b, peq::gain)] + (leveled (b) ? ui.proc.bandGain (unit, b) : 0.0f), now[(size_t) peq::control (b, peq::q)])); live.getDistanceFrom (at) > 1.5f)
        { g.setColour (hot.withAlpha (0.35f)); g.drawLine ({ at, live }, 1.0f); light::bloom (g, live, 14, hot, 0.6f); g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (live)); }
        if (sel && ! compact) if (q.type == eqBell || q.type == eqNotch || q.type == eqBandPass)
        {
            const auto lo = bracket (b, false), hi = bracket (b, true); g.setColour (ice.withAlpha (0.35f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (lo.x, lo.y - 0.5f, hi.x, lo.y + 0.5f));
            for (bool upper : { false, true }) { const auto h = upper ? hi : lo; const bool on = over.what == (upper ? Grab::upper : Grab::lower) || held.what == (upper ? Grab::upper : Grab::lower); g.setColour (juce::Colours::black); g.fillRect (std::round (h.x) - 3, h.y - 8, 6.0f, 16.0f); g.setColour (on ? juce::Colours::white : ice); g.fillRect (std::round (h.x) - 1.5f, h.y - 6.5f, 3.0f, 13.0f); }
        }
        const auto box = juce::Rectangle<float> (d, d).withCentre ({ std::round (at.x), std::round (at.y) }); if (sel) light::bloom (g, box.getCentre(), d * 1.3f, volt, 0.55f * dim);
        g.setColour (juce::Colours::black.withAlpha (juce::jmax (0.6f, a))); g.fillRoundedRectangle (box.expanded (1.5f), 3); g.setGradientFill (sel ? juce::ColourGradient (volt.brighter (0.35f).withMultipliedAlpha (a), 0, box.getY(), cobalt.withMultipliedAlpha (a), 0, box.getBottom(), false) : juce::ColourGradient (silver.withMultipliedAlpha (a), 0, box.getY(), gun.withMultipliedAlpha (a), 0, box.getBottom(), false)); g.fillRoundedRectangle (box, 2);
        g.setColour ((sel || near_ ? juce::Colours::white : ice).withAlpha (sel || near_ ? juce::jmax (0.6f, a) : 0.75f * a)); g.drawRoundedRectangle (box, 2, 1.0f); if (! compact) drawText (g, juce::String (b + 1), box.translated (0, 0.5f), 10, sel ? juce::Colours::white : juce::Colours::black.withAlpha (juce::jmax (0.7f, a)), juce::Justification::centred, true);
    }
    if (count == 0) drawText (g, compact ? "Double-click to add a band." : "Double-click anywhere to add a band. Near the left or right edge it becomes a high pass or a low pass.", full.withTrimmedTop (compact ? 30.0f : 60.0f), 10, faint, juce::Justification::centred);
    // Where the mouse is, or what the point under it is set to
    const auto shown = held.what != Grab::nothing ? held : over;
    auto pitch = [] (float hz) { return hz >= 1000 ? juce::String (hz / 1000, hz >= 10000 ? 1 : 2) + " kHz" : (hz < 100 ? juce::String (hz, 1) : juce::String (juce::roundToInt (hz))) + " Hz"; }; auto level = [] (float db) { return (db > 0.04f ? "+" : "") + juce::String (std::abs (db) < 0.05f ? 0.0f : db, 1) + " dB"; };
    if (shown.what != Grab::nothing && kind (shown.band).used)
    {
        const int b = shown.band; juce::String t = pitch (value (b, peq::freq)); if (leveled (b)) t << "  " << level (value (b, peq::gain)); if (eqTypeInfo (kind (b).type).q) t << "  Q " << juce::String (value (b, peq::q), 2); if (! compact) t = eqTypeInfo (kind (b).type).name + juce::String ("  ") + t;
        const float w = textWidth (t, 10, true) + 10; const auto at = pointOf (b); const juce::Rectangle<float> tag (juce::jlimit (full.getX() + 3, full.getRight() - w - 3, at.x - w / 2), at.y > r.getY() + 34 ? at.y - 28 : at.y + 14, w, 14); g.setColour (juce::Colours::black.withAlpha (0.92f)); g.fillRect (tag); g.setColour (volt); g.drawRect (tag, 1.0f); drawText (g, t, tag, 10, juce::Colours::white, juce::Justification::centred, true);
    }
    else if (within && ! compact)
    {
        const float hz = hzAt (mouse.x), on = curveAt (hz); g.setColour (ice.withAlpha (0.22f)); g.fillRect (std::round (mouse.x), r.getY(), 1.0f, r.getHeight()); const auto dot = toScreen (hz, on); g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (dot));
        const int note = juce::roundToInt (69 + 12 * std::log2 (hz / 440)); const auto t = pitch (hz) + "  " + juce::MidiMessage::getMidiNoteName (juce::jlimit (0, 127, note), true, true, 3) + "   curve " + level (on) + "   mouse " + level (dbAt (mouse.y)); const float w = textWidth (t, 10, true) + 10;
        const juce::Rectangle<float> tag (r.getRight() - w - 3, r.getY() + 3, w, 14); g.setColour (juce::Colours::black.withAlpha (0.85f)); g.fillRect (tag); drawText (g, t, tag, 10, hot, juce::Justification::centred, true);
    }
    if (compact) drawText (g, unitName (unit), r, 10, faint, juce::Justification::topLeft, true);
    glass (g, full);
}

// ------------------------------------------------------------- Number box
NumberBox::NumberBox (const juce::String& c, const juce::String& tip, float lo, float hi, float def, std::function<juce::String (float)> t) : caption (c), low (lo), high (hi), normal (def), value (def), text (std::move (t)) { setTooltip (tip + " Drag up or down, double-click to reset."); setTitle (c); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
void NumberBox::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    const float t = juce::jlimit (0.0f, 1.0f, from - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 900.0f : 180.0f)), v = ratio() ? low * std::pow (high / low, t) : low + (high - low) * t; if (moved) moved (v, std::exchange (fresh, false));
}
void NumberBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const float a = isEnabled() ? 1.0f : 0.4f; g.setOpacity (a); field (g, r, over && isEnabled() ? 1.0f : 0.0f);
    drawText (g, caption, r.withTrimmedLeft (6), 10, wellLabel.withMultipliedAlpha (a), juce::Justification::centredLeft); drawText (g, text (value), r.withTrimmedRight (6), 10, wellValue.withMultipliedAlpha (a), juce::Justification::centredRight, true);
}

// ----------------------------------------------------------------- Editor
static juce::String milliseconds (float v) { return (v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms"; }
EqEditor::EqEditor (Ui& u, int index, int band, std::function<void()> fn)
    : Ticking (u), ui (u), unit (index), close (std::move (fn)), canvas (u, index, false), type (u), slope (u), place (u), analyzer (u), range (u),
      onOff ("Bypass", "Take this band out without losing its settings.", [this] { edit ([] (EqBand& b) { b.on = ! b.on; }); }),
      solo ("Solo", "Hear only the part of the sound that this band works on. Ends when the editor closes.", [this] { alone = ! alone; tick(); }),
      remove ("Remove", "Remove this band. Double-clicking its point or pressing Delete does the same.", [this] { ui.proc.removeEqBand (unit, canvas.selected()); }),
      add ("Add band", "Add a band in the middle. Or double-click the graph where you want it.", [this] { if (const int b = ui.proc.addEqBand (unit, 1000, 0); b >= 0) canvas.select (b); }),
      clear ("Clear", "Remove all bands. Undo brings them back.", [this] { if (ui.proc.eq (unit).count() == 0) return; canvas.select (-1); ui.proc.beginEdit (Snapshot::sound); ui.proc.setEq (unit, {}); }),
      dynamics ("Dynamic", "Let the loudness of this band move its gain. Dynamics sets how far: down to tame it, up to bring it out.", [this] { const int c = peq::control (canvas.selected(), peq::dyn); ui.proc.beginEdit (Snapshot::sound); ui.proc.setFxValue (unit, c, std::abs (ui.proc.fxValue (unit, c)) > 0.05f ? 0.0f : -6.0f); }),
      automatic ("Auto", "The threshold follows the usual level of the band, so that only what stands out moves it.", [this] { edit ([] (EqBand& b) { b.automatic = ! b.automatic; }); }),
      power ("EQ on", "Switches the whole EQ on or off, as the lamp on its card does.", [this] { const auto id = ui.proc.fxOnId (unit); ui.proc.beginEdit (Snapshot::sound); ui.proc.setValue (id, ui.proc.value (id) > 0.5f ? 0.0f : 1.0f); tick(); }),
      done ("Done", "Close the editor.", [this] { close(); }),
      threshold ("Threshold", "How loud the band has to be before its dynamics act.", -80, 0, -30, [this] (float v) { return canvas.selected() >= 0 && ui.proc.eq (unit).band[(size_t) canvas.selected()].automatic ? juce::String ("Auto") : juce::String (juce::roundToInt (v)) + " dB"; }),
      attack ("Attack", "How quickly the dynamics answer.", 0.1f, 500, 10, milliseconds), release ("Release", "How quickly they let go.", 5, 3000, 120, milliseconds)
{
    for (int t = 0; t < kNumEqTypes; ++t) type.addItem (eqTypeInfo (t).name, t + 1);
    for (int p = 0; p < kNumEqPlaces; ++p) place.addItem (eqPlaceNames()[p], p + 1);
    type.setTitle ("Band type"); slope.setTitle ("Slope"); place.setTitle ("Works on"); slope.setTooltip ("How steep it is, in dB per octave."); place.setTooltip ("Which part of the stereo sound this band works on: all of it, one side, the middle or the sides.");
    type.onChange = [this] { const int t = type.getSelectedId() - 1; if (t >= 0 && canvas.selected() >= 0 && t != ui.proc.eq (unit).band[(size_t) canvas.selected()].type) edit ([t] (EqBand& b) { b.type = t; }); };
    slope.onChange = [this] { const int s = slope.getSelectedId(); if (s > 0 && canvas.selected() >= 0 && s != ui.proc.eq (unit).band[(size_t) canvas.selected()].slope) edit ([s] (EqBand& b) { b.slope = s; }); };
    place.onChange = [this] { const int p = place.getSelectedId() - 1; if (p >= 0 && canvas.selected() >= 0 && p != ui.proc.eq (unit).band[(size_t) canvas.selected()].place) edit ([p] (EqBand& b) { b.place = p; }); };
    analyzer.addItemList ({ "Off", "Before the EQ", "After the EQ", "Before and after" }, 1); analyzer.setTitle ("Spectrum"); analyzer.setTooltip ("The spectrum behind the curve: of the sound before the EQ, after it, both, or none.");
    analyzer.onChange = [this] { canvas.analyzer = analyzer.getSelectedId() - 1; ui.proc.settings().setValue ("eqSpectrum", canvas.analyzer); canvas.repaint(); }; analyzer.setSelectedId (1 + juce::jlimit (0, 3, ui.proc.settings().getIntValue ("eqSpectrum", 2)), juce::dontSendNotification); canvas.analyzer = analyzer.getSelectedId() - 1;
    for (int r : { 6, 12, 18, 36 }) range.addItem (juce::String (r) + " dB", r); range.setTitle ("Range"); range.setTooltip ("How much gain the graph shows above and below the middle. Smaller is more precise."); range.setSelectedId (ui.proc.settings().getIntValue ("eqRange", 18), juce::dontSendNotification); if (range.getSelectedId() == 0) range.setSelectedId (18, juce::dontSendNotification);
    auto ranged = [this] { canvas.range = (float) range.getSelectedId(); ui.proc.settings().setValue ("eqRange", range.getSelectedId()); canvas.resized(); canvas.repaint(); }; range.onChange = ranged; canvas.range = (float) range.getSelectedId();
    threshold.moved = [this] (float v, bool first) { change ([v] (EqBand& b) { b.threshold = v; b.automatic = false; }, first); }; attack.moved = [this] (float v, bool first) { change ([v] (EqBand& b) { b.attack = v; }, first); }; release.moved = [this] (float v, bool first) { change ([v] (EqBand& b) { b.release = v; }, first); };
    for (const auto& [c, label] : { std::pair (peq::scale, "Scale"), std::pair (peq::out, "Output"), std::pair (peq::mix, "Mix") }) { auto* k = common.add (new Knob (u, u.proc.fxId (unit, c), label)); k->beFx (unit, c); addAndMakeVisible (k); }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &canvas, &type, &slope, &place, &analyzer, &range, &onOff, &solo, &remove, &add, &clear, &dynamics, &automatic, &power, &done, &threshold, &attack, &release }) addAndMakeVisible (c);
    if (band >= 0) canvas.select (band); canvas.changed = [this] { show(); }; setWantsKeyboardFocus (true); show();
}
EqEditor::~EqEditor() { ui.proc.soloBand (-1, -1); ui.proc.watchUnit (-1); }
void EqEditor::edit (const std::function<void (EqBand&)>& f) { change (f, true); }
void EqEditor::change (const std::function<void (EqBand&)>& f, bool first)
{
    const int b = canvas.selected(); if (b < 0 || ! ui.proc.eq (unit).band[(size_t) b].used) return;
    auto e = ui.proc.eq (unit); f (e.band[(size_t) b]); if (first) ui.proc.beginEdit (Snapshot::sound); ui.proc.setEq (unit, e); tick();
}
void EqEditor::show()
{
    const int b = canvas.selected(); if (b == made) return;
    made = b; knobs.clear();
    if (b >= 0)
        for (const auto& [what, label] : { std::pair (peq::freq, "Freq"), std::pair (peq::gain, "Gain"), std::pair (peq::q, "Q"), std::pair (peq::dyn, "Dynamics") })
        { const int c = peq::control (b, what); auto* k = knobs.add (new Knob (ui, ui.proc.fxId (unit, c), label)); k->beFx (unit, c); k->showValueAlways = true; addAndMakeVisible (k); }
    madeFor = -1; resized(); tick(); repaint();
}
void EqEditor::tick()
{
    if (ui.proc.fxIn (unit) != fxParam) { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<EqEditor> (this)] { if (safe != nullptr) safe->close(); }); return; }           // the unit got another effect meanwhile
    const int b = canvas.selected(); const bool there = b >= 0 && ui.proc.eq (unit).band[(size_t) b].used; if (! there) alone = false;
    if (const int want = alone ? unit * 100 + b : -1; ui.proc.soloing() != want) ui.proc.soloBand (alone ? unit : -1, b);
    const auto q = there ? ui.proc.eq (unit).band[(size_t) b] : EqBand(); const auto& info = eqTypeInfo (q.type); const bool dynamic = there && info.gain && std::abs (ui.proc.fxValue (unit, peq::control (b, peq::dyn))) > 0.05f;
    if (! type.isPopupActive()) type.setSelectedId (there ? q.type + 1 : 0, juce::dontSendNotification); if (! place.isPopupActive()) place.setSelectedId (there ? q.place + 1 : 0, juce::dontSendNotification);
    if (const int key = there ? q.type : -1; key != madeFor) { madeFor = key; slope.clear (juce::dontSendNotification); if (there) for (int s : info.slopes) slope.addItem (juce::String (s) + " dB/oct", s); type.setTooltip (there ? juce::String (info.help) : juce::String ("What this band does.")); repaint(); }
    if (! slope.isPopupActive() && slope.getSelectedId() != (there && ! info.slopes.empty() ? q.slope : 0)) slope.setSelectedId (there && ! info.slopes.empty() ? q.slope : 0, juce::dontSendNotification);
    auto enable = [] (juce::Component& c, bool on) { if (c.isEnabled() != on) c.setEnabled (on); }; for (juce::Component* c : std::initializer_list<juce::Component*> { &type, &place, &onOff, &solo, &remove }) enable (*c, there); enable (slope, there && ! info.slopes.empty()); enable (dynamics, there && info.gain); enable (automatic, dynamic); enable (threshold, dynamic); enable (attack, dynamic); enable (release, dynamic);
    power.setToggleState (canvas.isOn(), juce::dontSendNotification); onOff.setToggleState (there && ! q.on, juce::dontSendNotification); solo.setToggleState (alone, juce::dontSendNotification); dynamics.setToggleState (dynamic, juce::dontSendNotification); automatic.setToggleState (dynamic && q.automatic, juce::dontSendNotification); add.setEnabled (ui.proc.eq (unit).unused() >= 0); clear.setEnabled (ui.proc.eq (unit).count() > 0);
    threshold.show (q.threshold); attack.show (q.attack); release.show (q.release); if (automatic.isDown() || automatic.getToggleState() != threshold.getProperties().contains ("auto")) { if (automatic.getToggleState()) threshold.getProperties().set ("auto", true); else threshold.getProperties().remove ("auto"); threshold.repaint(); }
    for (int k = 0; k < knobs.size(); ++k) { const bool on = ui.proc.shownControl (unit, peq::control (b, k)); knobs[k]->setEnabled (on); motion::fade (*knobs[k], ! on ? 0.3f : q.on ? 1.0f : 0.55f); }
}
// Escape first ends an open menu or a drag
bool EqEditor::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey) { if (ContextMenu::isOpen() || ui.patcher->active()) return false; close(); return true; } return canvas.keyPressed (k); }
void EqEditor::resized()
{
    still.invalidate(); auto r = getLocalBounds().reduced (4, 3); done.setBounds (r.getRight() - 74, r.getY() + 3, 68, 17); power.setBounds (done.getX() - 76, done.getY(), 68, 17);
    auto in = r.withTrimmedTop (24).reduced (7, 0).withTrimmedBottom (7); auto deck = in.removeFromBottom (88); in.removeFromBottom (6); canvas.setBounds (in);
    auto column = [&] (int x, int w, std::initializer_list<juce::Component*> list) { int y = deck.getY() + 8; for (auto* c : list) { if (c != nullptr) c->setBounds (x, y, w, 20); y += 26; } };
    const int x = deck.getX(); column (x + 66, 112, { &type, &slope, &place }); column (x + 186, 76, { &onOff, &solo, &remove });
    for (int k = 0; k < knobs.size(); ++k) knobs[k]->setBounds (x + 276 + k * 76, deck.getY() + 16, 72, 70);
    column (x + 592, 76, { &dynamics, &automatic }); column (x + 676, 132, { &threshold, &attack, &release });
    const int y = deck.getRight(); for (int k = 0; k < common.size(); ++k) common[k]->setBounds (y - 210 + k * 69, deck.getY() + 10, 66, 74);
    column (y - 338, 122, { &analyzer, &range, nullptr }); add.setBounds (y - 338, deck.getY() + 60, 70, 20); clear.setBounds (y - 264, deck.getY() + 60, 48, 20);
}
void EqEditor::paint (juce::Graphics& g)
{
    still.draw (g, *this, [this] (juce::Graphics& b)
    {
        const auto r = getLocalBounds().toFloat(); page (b, r); window (b, r.reduced (4, 3), "Parametric EQ  -  unit " + unitName (unit), 21); for (auto* k : { &power, &done }) titleSlot (b, { (float) k->getX() - 2, (float) k->getY() - 1, 72, 19 });
        const auto c = canvas.getBounds().toFloat(); const juce::Rectangle<float> strip (c.getX(), c.getBottom() + 6, c.getWidth(), 88); well (b, strip.withWidth (816)); well (b, strip.withTrimmedLeft (820));
        int i = 0; for (auto* t : { "Type", "Slope", "Works on" }) drawText (b, t, { strip.getX() + 4, strip.getY() + 8 + 26 * (float) i++, 56, 20 }, 10, wellLabel, juce::Justification::centredRight);
        i = 0; for (auto* t : { "Spectrum", "Range" }) drawText (b, t, { (float) analyzer.getX() - 62, strip.getY() + 8 + 26 * (float) i++, 56, 20 }, 10, wellLabel, juce::Justification::centredRight);
    });
    for (auto* k : knobs) drawText (g, k->name(), { (float) k->getX(), (float) k->getY() - 11, (float) k->getWidth(), 12 }, 10, wellLabel, juce::Justification::centred);        // the value is where the name usually is
    if (canvas.selected() < 0) { const auto c = canvas.getBounds().toFloat(); drawText (g, "Click a point to edit its band.", { c.getX() + 272, c.getBottom() + 6, 316, 88 }, 10, wellLabel, juce::Justification::centred); }
}
} // namespace ht
