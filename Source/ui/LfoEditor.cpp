#include "LfoEditor.h"
#include "Light.h"
#include "../Routing.h"

namespace ht
{
using namespace theme;
namespace { juce::String key (int lfo, const char* what) { return "l" + juce::String (lfo + 1) + "_" + what; } }

static void setChoice (Ui& ui, const juce::String& id, float v)
{
    auto& p = *ui.proc.apvts.getParameter (id); p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 (v)); p.endChangeGesture();
}

// -------------------------------------------------------------- Shape menu
ShapeMenu::ShapeMenu (Ui& u, int i) : MenuBox (u), Ticking (u), lfo (i)
{
    setTooltip ("The shape of this LFO: a standard one, or one of your own. Edit opens the drawing."); setTitle ("LFO " + juce::String (i + 1) + " shape");
    onChange = [this] { pick(); }; tick();
}
void ShapeMenu::showPopup()
{
    clear (juce::dontSendNotification); const auto all = choices::lfoShapes(); const int now = (int) ui.proc.value (key (lfo, "shape"));
    addSectionHeading ("Standard"); for (int i = 0; i < kDrawnShape; ++i) { if (i == 5) addSectionHeading ("Random"); if (i == 7) addSectionHeading ("Rhythm and motion"); addItem (all[i], i + 1); }
    getRootMenu()->addColumnBreak(); addSectionHeading ("Drawn");
    addItem ("This LFO's drawing", kDrawnShape + 1); addItem ("Open the editor...", 500);
    saved = ui.bank.list (Kind::Shape); juce::StringArray groups; for (const auto& s : saved) groups.addIfNotAlreadyThere (s.isFactory() ? s.category : s.category + " (yours)");
    addSectionHeading ("Saved shapes");
    for (const auto& name : groups)
    {
        juce::PopupMenu m; for (size_t i = 0; i < saved.size(); ++i) if ((saved[i].isFactory() ? saved[i].category : saved[i].category + " (yours)") == name) m.addItem (1000 + (int) i, saved[i].name);
        getRootMenu()->addSubMenu (name, m);
    }
    setSelectedId (now + 1, juce::dontSendNotification); MenuBox::showPopup();
}
void ShapeMenu::pick()
{
    const int id = getSelectedId(); shown = "?";
    if (id >= 1000 && id - 1000 < (int) saved.size()) ui.bank.load (Kind::Shape, saved[(size_t) id - 1000], juce::String (lfo + 1));
    else if (id == 500) { if (ui.openLfoEditor) ui.openLfoEditor (lfo); }
    else if (id > 0) setChoice (ui, key (lfo, "shape"), (float) (id - 1));
    tick();
}
void ShapeMenu::tick()
{
    if (isPopupActive()) return;
    const int s = (int) ui.proc.value (key (lfo, "shape")); const auto& own = ui.proc.shape (lfo).name; const auto name = s == kDrawnShape && own.isNotEmpty() ? own : choices::lfoShapes()[s];
    if (name != shown || getText() != name) { shown = name; setText (name, juce::dontSendNotification); }
}

// ------------------------------------------------------------------ Picker
Picker::Picker (juce::StringArray n, const juce::String& tip, std::function<void (int)> fn) : names (std::move (n)), chosen (std::move (fn)) { setTooltip (tip); setMouseClickGrabsKeyboardFocus (false); }
void Picker::paint (juce::Graphics& g)
{
    const float w = (float) getWidth() / (float) names.size();
    for (int i = 0; i < names.size(); ++i)
    {
        const auto r = juce::Rectangle<float> ((float) i * w, 0, w, (float) getHeight()).toNearestIntEdges().toFloat(); const float lamp = lights.aim (i, i == current ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff);
        face (g, r, lamp, lights.aim (200 + i, i == over && i != current ? 1.0f : 0.0f), 0, lights.get (300 + i));
        const bool dot = tint != nullptr; if (dot) { g.setColour (juce::Colours::black); g.fillRect (r.getX() + 6, r.getCentreY() - 4, 8.0f, 8.0f); g.setColour (tint (i)); g.fillRect (r.getX() + 7, r.getCentreY() - 3, 6.0f, 6.0f); }
        drawText (g, names[i], r.withTrimmedLeft (dot ? 10.0f : 0.0f), 10, segmentInk.interpolatedWith (onAccent, lamp), juce::Justification::centred, true);
    }
}
void Picker::mouseDown (const juce::MouseEvent& e) { const int i = juce::jlimit (0, names.size() - 1, (int) (e.position.x * (float) names.size() / (float) getWidth())); set (i); lights.kick (300 + i); chosen (i); }

// ------------------------------------------------------------------ Canvas
ShapeCanvas::ShapeCanvas (Ui& u, bool onMainPage) : Ticking (u), compact (onMainPage), ui (u)
{
    if (compact) { gridX = gridY = 0; setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); }
    else setWantsKeyboardFocus (true);
    setTitle ("LFO shape");
    setTooltip ("Drag points and handles. Drag a line to bend it. Double-click adds a point or removes one. Hold Alt to ignore the grid. Right-click for more.");
}
void ShapeCanvas::show (int i) { lfo = i; chosen = -1; over = held = {}; read(); }
juce::uint32 ShapeCanvas::mark() const
{
    const int kind = (int) ui.proc.value (key (lfo, "shape")); juce::uint32 h = (juce::uint32) kind * 7919u;
    if (kind == kDrawnShape) for (const auto& p : ui.proc.shape (lfo).points) for (float v : { p.x, p.y, (float) p.join, p.ax, p.ay, p.bx, p.by }) h = h * 31u + (juce::uint32) juce::roundToInt (v * 100000);
    return h;
}
void ShapeCanvas::read()
{
    const int kind = (int) ui.proc.value (key (lfo, "shape")); s = kind == kDrawnShape ? ui.proc.shape (lfo) : LfoShape::standard (kind); known = mark();
    if (chosen >= (int) s.points.size()) chosen = -1;
    still.invalidate(); repaint(); if (changed) changed();
}
void ShapeCanvas::commit()
{
    if (! std::exchange (edited, true)) ui.proc.beginEdit();
    auto next = s; if (next.name.isEmpty() && (int) ui.proc.value (key (lfo, "shape")) != kDrawnShape) next.name = {}; else if (next.name.isNotEmpty() && ! next.name.endsWith (" (edited)")) next.name << " (edited)";
    s.name = next.name; ui.proc.setShape (lfo, next); ui.proc.setValue (key (lfo, "shape"), (float) kDrawnShape); known = mark(); still.invalidate(); repaint(); if (changed) changed();
}
void ShapeCanvas::apply (LfoShape next, const juce::String& name)
{
    next.tidy(); ui.proc.beginEdit(); edited = true; s = std::move (next); if (name.isNotEmpty()) s.name = name; chosen = -1; commit(); edited = false;
}
juce::Point<float> ShapeCanvas::toScreen (float x, float y) const { const auto q = plot(); return { q.getX() + x * q.getWidth(), q.getCentreY() - y * q.getHeight() * 0.5f }; }
juce::Point<float> ShapeCanvas::fromScreen (juce::Point<float> p) const { const auto q = plot(); return { (p.x - q.getX()) / q.getWidth(), (q.getCentreY() - p.y) / (q.getHeight() * 0.5f) }; }
juce::Point<float> ShapeCanvas::handle (int i, bool second) const
{
    const auto& p = s.points[(size_t) i]; const float w = s.points[(size_t) i + 1].x - p.x; auto q = toScreen (p.x + w * (second ? p.bx : p.ax), second ? p.by : p.ay);
    q.y = juce::jlimit (4.0f, (float) getHeight() - 4, q.y); return q;
}
ShapeCanvas::Grab ShapeCanvas::grabAt (juce::Point<float> p) const
{
    if (! editable()) return {};
    Grab best; float d = compact ? 7.0f : 10.0f; const int n = (int) s.points.size();
    for (int i = 0; i < n; ++i) if (const float q = toScreen (s.points[(size_t) i].x, s.points[(size_t) i].y).getDistanceFrom (p); q < d) { d = q; best = { Grab::point, i }; }
    for (int i = 0; i + 1 < n; ++i) if (s.points[(size_t) i].join == LfoShape::curve) for (bool second : { false, true }) if (const float q = handle (i, second).getDistanceFrom (p) + (best.what == Grab::point ? 2.0f : 0.0f); q < d) { d = q; best = { second ? Grab::second : Grab::first, i }; }
    if (best.what != Grab::nothing) return best;
    const auto v = fromScreen (p); if (v.x < 0 || v.x > 1) return {};
    int i = 0; while (i + 2 < n && v.x >= s.points[(size_t) i + 1].x) ++i;
    if (std::abs (toScreen (v.x, s.at (v.x)).y - p.y) < (compact ? 6.0f : 11.0f)) return { Grab::segment, i };
    return {};
}
void ShapeCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto g = painting ? Grab() : grabAt (e.position); if (g != over) { over = g; repaint(); }
    setMouseCursor (painting ? juce::MouseCursor::CrosshairCursor : g.what == Grab::segment ? juce::MouseCursor::UpDownResizeCursor : g.what != Grab::nothing ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void ShapeCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (! editable()) return;
    edited = false; last = e.position; held = painting && ! e.mods.isPopupMenu() ? Grab() : grabAt (e.position); over = held;
    if (painting && ! e.mods.isPopupMenu()) { paintStep (e); return; }
    chosen = held.what == Grab::nothing ? -1 : held.index; if (changed) changed(); repaint();
    if (! e.mods.isPopupMenu()) return;
    const auto grab = std::exchange (held, {}); const auto spot = e.position; juce::PopupMenu m; auto safe = juce::Component::SafePointer<ShapeCanvas> (this);
    if (grab.what == Grab::point) m.addItem ("Remove this point", grab.index > 0 && grab.index + 1 < (int) s.points.size(), false, [safe, i = grab.index] { if (safe != nullptr) { safe->edited = false; safe->removePoint (i); } });
    else m.addItem ("Add a point here", (int) s.points.size() < LfoShape::kMaxPoints, false, [safe, spot] { if (safe != nullptr) { safe->edited = false; safe->addAt (spot, false); } });
    if (chosen >= 0 && chosen + 1 < (int) s.points.size())
    {
        m.addSeparator(); m.addSectionHeader ("From here to the next point"); static const char* names[] = { "Straight line", "Curve with handles", "Smooth", "Hold, then jump" };
        for (int k = 0; k < LfoShape::numJoins; ++k) m.addItem (names[k], true, s.points[(size_t) chosen].join == k, [safe, k] { if (safe != nullptr) safe->setJoin (k); });
    }
    ContextMenu::rightClick (*this, e, m, (juce::int64) grab.what * 1000 + grab.index + 10, e.getPosition());
}
void ShapeCanvas::mouseDrag (const juce::MouseEvent& e)
{
    if (painting) { paintStep (e); return; }
    if (held.what == Grab::nothing || (! edited && e.getDistanceFromDragStart() < 2)) return;
    const bool free = e.mods.isAltDown(); const auto v = fromScreen (e.position); const size_t i = (size_t) held.index; auto& p = s.points[i];
    switch (held.what)
    {
        case Grab::point:
        {
            const bool first = i == 0, final_ = i + 1 == s.points.size(); const float dy = juce::jlimit (-1.0f, 1.0f, snapped (v.y, gridY, free)) - p.y;
            if (! first && ! final_) p.x = juce::jlimit (s.points[i - 1].x, s.points[i + 1].x, snapped (juce::jlimit (0.0f, 1.0f, v.x), gridX, free));
            p.y += dy; p.ay += dy; if (i > 0) s.points[i - 1].by += dy;          // the handles next to a point go with it
            break;
        }
        case Grab::first: case Grab::second:
        {
            const float w = juce::jmax (1.0e-5f, s.points[i + 1].x - p.x), x = juce::jlimit (0.0f, 1.0f, (v.x - p.x) / w), y = juce::jlimit (-3.0f, 3.0f, v.y);
            if (held.what == Grab::first) { p.ax = x; p.ay = y; } else { p.bx = x; p.by = y; }
            break;
        }
        case Grab::segment:
        {
            const float dy = (last.y - e.position.y) / (plot().getHeight() * 0.5f);
            if (p.join == LfoShape::hold) p.y = juce::jlimit (-1.0f, 1.0f, snapped (v.y, gridY, free));
            else
            {
                const float next = s.points[i + 1].y;
                if (p.join == LfoShape::line) LfoShape::straighten (p, next); else if (p.join == LfoShape::smooth) { p.ax = 1.0f / 3; p.bx = 2.0f / 3; p.ay = p.y; p.by = next; }
                p.join = LfoShape::curve; p.ay = juce::jlimit (-3.0f, 3.0f, p.ay + dy * 4 / 3); p.by = juce::jlimit (-3.0f, 3.0f, p.by + dy * 4 / 3);      // so that the middle keeps up with the mouse
            }
            break;
        }
        case Grab::nothing: default: break;
    }
    last = e.position; commit();
}
void ShapeCanvas::mouseUp (const juce::MouseEvent&) { held = {}; edited = false; repaint(); }

LfoShape ShapeCanvas::steps (const LfoShape& from, int n)
{
    LfoShape out; out.name = from.name; out.points.clear();
    for (int i = 0; i < n; ++i) out.points.push_back ({ (float) i / (float) n, from.at (((float) i + 0.5f) / (float) n), LfoShape::hold });
    out.points.push_back ({ 1, out.points.back().y }); return out;
}
void ShapeCanvas::paintStep (const juce::MouseEvent& e)
{
    const int n = gridX > 0 ? gridX : 16; bool ready = (int) s.points.size() == n + 1; for (int i = 0; ready && i < n; ++i) ready = s.points[(size_t) i].join == LfoShape::hold && std::abs (s.points[(size_t) i].x - (float) i / (float) n) < 1.0e-4f;
    if (! ready) s = steps (s, n);
    const auto v = fromScreen (e.position), w = fromScreen (last); const int a = juce::jlimit (0, n - 1, (int) (w.x * (float) n)), b = juce::jlimit (0, n - 1, (int) (v.x * (float) n));
    for (int k = juce::jmin (a, b); k <= juce::jmax (a, b); ++k)
    {
        const float t = a == b ? 1.0f : (float) std::abs (k - a) / (float) std::abs (b - a), y = juce::jlimit (-1.0f, 1.0f, snapped (w.y + (v.y - w.y) * t, gridY, e.mods.isAltDown()));
        s.points[(size_t) k].y = y; if (k == n - 1) s.points[(size_t) n].y = y;
    }
    last = e.position; commit();
}
// On the curve the shape stays as it was and only gains a point. Anywhere else the point goes where the mouse is.
void ShapeCanvas::addAt (juce::Point<float> at_, bool free)
{
    if ((int) s.points.size() >= LfoShape::kMaxPoints) return;
    const auto v = fromScreen (at_); const float mx = juce::jlimit (0.0f, 1.0f, v.x); const bool on = std::abs (toScreen (mx, s.at (mx)).y - at_.y) < 8;
    const float x = snapped (mx, gridX, free), y = on ? s.at (x) : juce::jlimit (-1.0f, 1.0f, snapped (v.y, gridY, free));
    size_t i = 0; while (i + 2 < s.points.size() && x >= s.points[i + 1].x) ++i;
    auto& p = s.points[i]; const auto next = s.points[i + 1]; const float w = next.x - p.x; LfoShape::Point q { x, y, join };
    if (on && p.join == LfoShape::curve && w > 1.0e-5f)
    {
        const float want = (x - p.x) / w; float lo = 0, hi = 1; for (int k = 0; k < 24; ++k) { const float m = 0.5f * (lo + hi); (LfoShape::bezier (0, p.ax, p.bx, 1, m) < want ? lo : hi) = m; }
        const float t = lo; auto mix = [t] (float a, float b) { return a + (b - a) * t; };                                         // de Casteljau: two curves that together draw the old one
        const float x1 = mix (0, p.ax), xm = mix (p.ax, p.bx), x3 = mix (p.bx, 1), x2 = mix (x1, xm), x4 = mix (xm, x3), xs = mix (x2, x4), y1 = mix (p.y, p.ay), ym = mix (p.ay, p.by), y3 = mix (p.by, next.y), y2 = mix (y1, ym), y4 = mix (ym, y3);
        q.join = LfoShape::curve; q.y = mix (y2, y4); const float l = juce::jmax (1.0e-5f, xs), r = juce::jmax (1.0e-5f, 1 - xs);
        p.ax = x1 / l; p.bx = x2 / l; p.ay = y1; p.by = y2; q.ax = (x4 - xs) / r; q.bx = (x3 - xs) / r; q.ay = y4; q.by = y3;
    }
    else { if (on && p.join != LfoShape::smooth) q.join = p.join; if (p.join == LfoShape::curve) LfoShape::straighten (p, y); LfoShape::straighten (q, next.y); }
    s.points.insert (s.points.begin() + (long) i + 1, q); chosen = (int) i + 1; commit();
}
void ShapeCanvas::removePoint (int i)
{
    if (i <= 0 || i + 1 >= (int) s.points.size()) return;
    s.points.erase (s.points.begin() + i); if (auto& p = s.points[(size_t) i - 1]; p.join == LfoShape::curve) LfoShape::straighten (p, s.points[(size_t) i].y);
    chosen = -1; over = held = {}; commit();
}
void ShapeCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (painting || e.mods.isPopupMenu() || ! editable()) return;
    const auto g = grabAt (e.position); edited = false; if (g.what == Grab::point) removePoint (g.index); else if (g.what != Grab::first && g.what != Grab::second) addAt (e.position, e.mods.isAltDown());
    held = {}; edited = false;
}
void ShapeCanvas::setJoin (int k)
{
    edited = false; auto set = [&] (size_t i) { auto& p = s.points[i]; if (p.join == k) return; if (k == LfoShape::curve) { if (p.join == LfoShape::smooth) { p.ax = 1.0f / 3; p.bx = 2.0f / 3; p.ay = p.y; p.by = s.points[i + 1].y; } else LfoShape::straighten (p, s.points[i + 1].y); } p.join = k; };
    if (chosen >= 0 && chosen + 1 < (int) s.points.size()) set ((size_t) chosen); else for (size_t i = 0; i + 1 < s.points.size(); ++i) set (i);
    commit(); edited = false;
}
bool ShapeCanvas::keyPressed (const juce::KeyPress& k)
{
    if (chosen < 0 || compact) return false;
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { edited = false; removePoint (chosen); return true; }
    const float dx = k == juce::KeyPress::leftKey ? -1.0f : k == juce::KeyPress::rightKey ? 1.0f : 0.0f, dy = k == juce::KeyPress::upKey ? 1.0f : k == juce::KeyPress::downKey ? -1.0f : 0.0f; if (juce::exactlyEqual (dx, 0.0f) && juce::exactlyEqual (dy, 0.0f)) return false;
    const size_t i = (size_t) chosen; auto& p = s.points[i]; edited = false; if (i > 0 && i + 1 < s.points.size()) p.x = juce::jlimit (s.points[i - 1].x, s.points[i + 1].x, p.x + dx * 0.005f); p.y = juce::jlimit (-1.0f, 1.0f, p.y + dy * 0.02f); commit(); edited = false; return true;
}
void ShapeCanvas::tick()
{
    if (held.what == Grab::nothing && mark() != known) read();                      // changed by the menu, undo, a preset or the host
    const bool playing = ui.proc.activeVoices() > 0; const float x = ui.proc.lfoPhase (lfo), y = ui.proc.liveSource (1 + lfo);
    if (playing != live || (playing && (std::abs (x - at) > 0.0005f || std::abs (y - now) > 0.002f))) { live = playing; at = x; now = y; repaint(); }
}
void ShapeCanvas::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(), q = plot(); const auto own = sourceColour (1 + lfo); const int n = (int) s.points.size();
    still.draw (g, *this, [&] (juce::Graphics& b)
    {
        lcd (b, r);
        const int gx = gridX > 0 ? gridX : 4, gy = gridY > 0 ? gridY : 2;
        for (int i = 0; i <= gx; ++i) { b.setColour (ice.withAlpha (gridX > 0 ? i % 4 == 0 ? 0.30f : 0.14f : 0.12f)); b.fillRect (std::round (toScreen ((float) i / (float) gx, 0).x), q.getY(), 1.0f, q.getHeight()); }
        for (int i = -gy; i <= gy; ++i) { b.setColour (ice.withAlpha (i == 0 ? 0.55f : 0.11f)); b.fillRect (q.getX(), std::round (toScreen (0, (float) i / (float) gy).y), q.getWidth(), 1.0f); }
        juce::Path p; const int w = (int) q.getWidth() * 2;
        for (int i = 0; i + 1 < n; ++i)
        {
            const auto& a = s.points[(size_t) i]; const auto& c = s.points[(size_t) i + 1]; if (i == 0) p.startNewSubPath (toScreen (a.x, a.y));
            if (a.join == LfoShape::hold) { p.lineTo (toScreen (c.x, a.y)); p.lineTo (toScreen (c.x, c.y)); }
            else if (a.join == LfoShape::line) p.lineTo (toScreen (c.x, c.y));
            else { const int k = juce::jmax (4, (int) ((c.x - a.x) * (float) w / 3)); for (int j = 1; j <= k; ++j) { const float t = (float) j / (float) k; p.lineTo (toScreen (a.x + (c.x - a.x) * t, LfoShape::segment (a, c, t))); } }
        }
        juce::Path f (p); f.lineTo (toScreen (1, 0)); f.lineTo (toScreen (0, 0)); f.closeSubPath(); b.setColour (own.withAlpha (0.20f)); b.fillPath (f);
        b.setColour (own.withAlpha (0.35f)); b.strokePath (p, juce::PathStrokeType (5, juce::PathStrokeType::curved)); b.setColour (own.interpolatedWith (juce::Colours::white, 0.25f)); b.strokePath (p, juce::PathStrokeType (2, juce::PathStrokeType::curved));
        drawText (b, "+1", { 2, q.getY() - 12, 24, 10 }, 10, faint, juce::Justification::centredLeft); drawText (b, "-1", { 2, q.getBottom() + 2, 24, 10 }, 10, faint, juce::Justification::centredLeft);
        glass (b, r);
    });
    if (const float ph = ui.proc.value (key (lfo, "phase")); ph > 0.002f) { const float x = std::round (toScreen (ph, 0).x); g.setColour (hot.withAlpha (0.8f)); for (float y = q.getY(); y < q.getBottom(); y += 5) g.fillRect (x, y, 1.0f, 3.0f); drawText (g, "Start", { x + 4, q.getY() - 12, 40, 10 }, 10, theme::read, juce::Justification::centredLeft); }
    if (live)
    {
        const bool random = lfoIsRandom ((int) ui.proc.value (key (lfo, "shape"))); const auto dot = toScreen (at, now), zero = toScreen (at, 0);
        if (! random) { g.setColour (own.withAlpha (0.45f)); g.fillRect (std::floor (dot.x), q.getY(), 1.0f, q.getHeight()); g.setColour (own.withAlpha (0.75f)); g.fillRect (dot.x - 1.5f, juce::jmin (dot.y, zero.y), 3.0f, std::abs (dot.y - zero.y)); light::bloom (g, dot, 26, own, 0.9f); g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (dot)); }
    }
    if (painting) return;
    if (const int seg = over.what == Grab::segment ? over.index : chosen; seg >= 0 && seg + 1 < n)
    {
        const auto& a = s.points[(size_t) seg]; const auto& c = s.points[(size_t) seg + 1]; juce::Path p; for (int j = 0; j <= 60; ++j) { const float t = (float) j / 60; const auto pt = toScreen (a.x + (c.x - a.x) * t, LfoShape::segment (a, c, juce::jmin (t, 0.9999f))); if (j == 0) p.startNewSubPath (pt); else p.lineTo (pt); }
        g.setColour (juce::Colours::white.withAlpha (over.what == Grab::segment ? 0.9f : 0.55f)); g.strokePath (p, juce::PathStrokeType (2.4f));
    }
    const bool busy = n > 34;
    for (int i = 0; i + 1 < n; ++i)
    {
        const auto& p = s.points[(size_t) i]; if (p.join != LfoShape::curve) continue;
        const auto& c = s.points[(size_t) i + 1]; const bool near_ = i == chosen || (over.index == i && over.what != Grab::point); if (busy && ! near_) continue;
        for (bool second : { false, true })
        {
            const auto h = handle (i, second), root = second ? toScreen (c.x, c.y) : toScreen (p.x, p.y); const bool lit = (over.what == (second ? Grab::second : Grab::first) && over.index == i);
            g.setColour (hot.withAlpha (near_ ? 0.75f : 0.32f)); g.drawLine ({ root, h }, 1.0f); const auto box = juce::Rectangle<float> (lit ? 11.0f : 8.0f, lit ? 11.0f : 8.0f).withCentre (h); g.setColour (juce::Colours::black); g.fillEllipse (box.expanded (1)); g.setColour (lit ? juce::Colours::white : hot.withAlpha (near_ ? 1.0f : 0.6f)); g.drawEllipse (box, 2);
        }
    }
    for (int i = 0; i < n; ++i)
    {
        const bool lit = over.what == Grab::point && over.index == i, sel = i == chosen; const float d = lit || sel ? 11.0f : busy ? 5.0f : 8.0f; const auto box = juce::Rectangle<float> (d, d).withCentre (toScreen (s.points[(size_t) i].x, s.points[(size_t) i].y));
        g.setColour (juce::Colours::black); g.fillRect (box.expanded (1.5f)); g.setColour (sel ? own : juce::Colours::white); g.fillRect (box); if (sel) { g.setColour (juce::Colours::white); g.drawRect (box, 2); }
    }
    if (const auto h = held.what != Grab::nothing ? held : over; h.what == Grab::point)
    {
        const auto& p = s.points[(size_t) h.index]; const auto at_ = toScreen (p.x, p.y); const auto text = juce::String (juce::roundToInt (p.x * 100)) + "%  " + (p.y >= 0 ? "+" : "") + juce::String (p.y, 2); const float w = textWidth (text, 10, true) + 8;
        const juce::Rectangle<float> tag (juce::jlimit (4.0f, r.getRight() - w - 4, at_.x + 12), juce::jlimit (4.0f, r.getBottom() - 18, at_.y - 20), w, 14); g.setColour (juce::Colours::black); g.fillRect (tag); g.setColour (own); g.drawRect (tag, 1.0f); drawText (g, text, tag, 10, juce::Colours::white, juce::Justification::centred, true);
    }
}

// ---------------------------------------------------- On the main page
LfoScreen::LfoScreen (Ui& u, int index) : ShapeCanvas (u, true)
{
    show (index); setTitle ("LFO " + juce::String (lfo + 1) + " shape");
    setTooltip ("One cycle of this LFO. Drag its points and handles, or a line to bend it. Double-click adds a point or removes one, right-click offers more. Edit opens the large editor.");
}
void LfoScreen::mouseExit (const juce::MouseEvent& e) { ShapeCanvas::mouseExit (e); if (held.what == Grab::nothing) chosen = -1; repaint(); }
void LfoScreen::tick()
{
    if (held.what == Grab::nothing && mark() != known) read();                      // changed by the menu, the large editor, undo, a preset or the host
    const auto k = "l" + juce::String (lfo + 1) + "_"; const bool sync = ui.proc.value (k + "sync") > 0.5f;
    float drawn = 0; if ((int) ui.proc.value (k + "shape") == kDrawnShape) { const auto& form = ui.proc.shape (lfo); drawn = (float) form.points.size(); const auto* t = ui.proc.shapeTable (lfo); for (int i = 0; i < LfoShape::kTable; i += 61) drawn = drawn * 1.013f + t[i]; }
    const float set[] = { ui.proc.value (k + "shape"), (float) sync, sync ? ui.proc.value (k + "div") : ui.proc.value (k + "rate"), sync ? (float) ui.proc.hostBpm() : 0.0f, ui.proc.value (k + "mode"), ui.proc.value (k + "phase"), drawn };
    if (! std::equal (set, set + 7, set_)) { std::copy (set, set + 7, set_); still.invalidate(); repaint(); }
    if (const bool moves = describeModulation (ui.proc, 1 + lfo).isNotEmpty(); moves != used) { used = moves; still.invalidate(); repaint(); }
    const bool playing = used && ui.proc.activeVoices() > 0; const float x = ui.proc.lfoPhase (lfo), y = ui.proc.liveSource (1 + lfo);          // an LFO that moves nothing stands still
    if (playing) { std::copy (trail.begin() + 1, trail.end(), trail.begin()); trail.back() = y; }
    if (playing != live || (playing && (std::abs (x - at) > 0.002f || std::abs (y - now) > 0.004f))) { live = playing; at = x; now = y; repaint(); }
}
void LfoScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(), q = plot(); const int shape = (int) set_[0]; const bool random = lfoIsRandom (shape); const auto full = sourceColour (1 + lfo), own = used ? full : idle (full);
    const float mid = std::floor (q.getCentreY()), half = q.getHeight() * 0.5f; auto yOf = [&] (float v) { return mid - juce::jlimit (-1.0f, 1.0f, v) * half; };
    still.draw (g, *this, [&] (juce::Graphics& b)
    {
        lcd (b, r);
        b.setColour (volt.withAlpha (0.45f)); b.fillRect (r.getX() + 2, mid, r.getWidth() - 4, 1.0f);
        const int n = (int) q.getWidth(); float before = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = random ? (double) i / n * 7 + 3 : (double) i / n * 0.9999; const float y = std::round (yOf (lfoValue (shape, t, ui.proc.shapeTable (lfo)))); if (i == 0) before = y;
            b.setColour (own.withAlpha (random ? 0.10f : 0.22f)); b.fillRect (q.getX() + (float) i, juce::jmin (y, mid), 1.0f, std::abs (y - mid));
            b.setColour (own.withMultipliedBrightness (random ? 0.3f : 0.95f)); b.fillRect (q.getX() + (float) i, juce::jmin (y, before), 1.0f, std::abs (y - before) + 1.4f); before = y;
        }
        if (set_[5] > 0.002f && ! random) { const float x = std::floor (q.getX() + set_[5] * q.getWidth()); b.setColour (hot.withAlpha (0.8f)); for (float y = r.getY() + 3; y < r.getBottom() - 3; y += 4) b.fillRect (x, y, 1.0f, 2.0f); }        // where a note starts
        const double hz = set_[1] > 0.5f ? ui.proc.hostBpm() / (60.0 * choices::divisionBeats ((int) set_[2])) : (double) set_[2];
        const auto text = set_[1] > 0.5f ? choices::divisions()[(int) set_[2]] : hz < 1 ? juce::String (1 / hz, 1) + " s" : juce::String (hz, hz < 10 ? 2 : 1) + " Hz";
        drawText (b, text, r.reduced (5, 4), 10, faint, juce::Justification::bottomRight);
        if (const int m = (int) set_[4]; m > 0) drawText (b, m == 1 ? "Once" : "Back and forth", r.reduced (5, 4), 10, notice, juce::Justification::bottomLeft);
        glass (b, r);
    });
    if (live)
    {
        if (random)
        {
            juce::Path p; for (size_t i = 0; i < trail.size(); ++i) { const float x = q.getX() + (float) i * (q.getWidth() - 6) / (float) (trail.size() - 1), y = yOf (trail[i]); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            g.setColour (own); g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        const juce::Point<float> dot (random ? q.getRight() - 6 : q.getX() + at * q.getWidth(), yOf (now));
        if (! random) { g.setColour (own.withAlpha (0.35f)); g.fillRect (std::floor (dot.x), r.getY() + 2, 1.0f, r.getHeight() - 4); g.setColour (own.withAlpha (0.65f)); g.fillRect (dot.x - 1, juce::jmin (dot.y, mid), 2.0f, std::abs (dot.y - mid)); }
        light::bloom (g, dot, 13, own, 0.9f); g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (dot));
    }
    if (random) return;
    // What can be dragged. The handles of the curves come out when the mouse is here; many points at once stay small
    const int n = (int) s.points.size(); const bool aimed = isMouseOver() || held.what != Grab::nothing, busy = n > 14; const auto grabbed = held.what != Grab::nothing ? held : over;
    if (grabbed.what == Grab::segment && grabbed.index + 1 < n)
    {
        const auto& a = s.points[(size_t) grabbed.index]; const auto& c = s.points[(size_t) grabbed.index + 1]; juce::Path p; for (int j = 0; j <= 24; ++j) { const float t = (float) j / 24; const auto pt = toScreen (a.x + (c.x - a.x) * t, LfoShape::segment (a, c, juce::jmin (t, 0.9999f))); if (j == 0) p.startNewSubPath (pt); else p.lineTo (pt); }
        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.strokePath (p, juce::PathStrokeType (1.8f));
    }
    if (aimed)
        for (int i = 0; i + 1 < n; ++i)
        {
            if (s.points[(size_t) i].join != LfoShape::curve || (busy && i != grabbed.index && i != chosen)) continue;
            for (bool second : { false, true })
            {
                const auto& root = s.points[(size_t) i + (second ? 1 : 0)]; const auto h = handle (i, second); const bool lit = grabbed.index == i && grabbed.what == (second ? Grab::second : Grab::first); const float d = lit ? 7.0f : 4.0f;
                g.setColour (hot.withAlpha (lit ? 0.8f : 0.35f)); g.drawLine ({ toScreen (root.x, root.y), h }, 1.0f); const auto box = juce::Rectangle<float> (d, d).withCentre (h); g.setColour (juce::Colours::black); g.fillEllipse (box.expanded (1)); g.setColour (lit ? juce::Colours::white : hot.withAlpha (0.8f)); g.fillEllipse (box);
            }
        }
    for (int i = 0; i < n; ++i)
    {
        const bool lit = grabbed.what == Grab::point && grabbed.index == i; const float d = lit ? 7.0f : aimed && ! busy ? 5.0f : 3.0f; const auto box = juce::Rectangle<float> (d, d).withCentre (toScreen (s.points[(size_t) i].x, s.points[(size_t) i].y));
        g.setColour (juce::Colours::black); g.fillRect (box.expanded (1)); g.setColour (lit ? juce::Colours::white : hot.withAlpha (aimed ? 1.0f : 0.8f)); g.fillRect (box); if (lit) { g.setColour (full); g.drawRect (box, 1.5f); }
    }
    if (grabbed.what == Grab::point && held.what != Grab::nothing)
    {
        const auto& p = s.points[(size_t) grabbed.index]; const auto at_ = toScreen (p.x, p.y); const auto text = juce::String (juce::roundToInt (p.x * 100)) + "% " + (p.y >= 0 ? "+" : "") + juce::String (p.y, 2); const float w = textWidth (text, 10, true) + 6;
        const juce::Rectangle<float> tag (juce::jlimit (2.0f, r.getRight() - w - 2, at_.x - w * 0.5f), at_.y > r.getCentreY() ? 3.0f : r.getBottom() - 15, w, 12); g.setColour (juce::Colours::black.withAlpha (0.9f)); g.fillRect (tag); drawText (g, text, tag, 10, juce::Colours::white, juce::Justification::centred, true);
    }
}


// ------------------------------------------------------------------ Editor
LfoEditor::LfoEditor (Ui& u, int first, std::function<void()> fn)
    : Ticking (u), ui (u), lfo (first), close (std::move (fn)), canvas (u),
      tabs ({ "LFO 1", "LFO 2", "LFO 3" }, "Which LFO is shown.", [this] (int i) { show (i); }),
      tool ({ "Points", "Paint steps" }, "Points: move, add and bend. Paint steps: drag across to draw a stepped pattern on the grid.", [this] (int i) { canvas.painting = i == 1; canvas.repaint(); }),
      join ({ "Line", "Curve", "Smooth", "Hold" }, "How the selected point is joined to the next one. With no point selected it changes every segment.", [this] (int i) { canvas.join = i; canvas.setJoin (i); }),
      across (u), up (u),
      done ("Done", "Close the editor.", [this] { close(); }),
      assign ("Assign to...", "Choose what this LFO moves. The amount starts at 25% and is set in the router or the Matrix.", [this]
      {
          juce::PopupMenu m, part; const bool room = routing::freeSlot (ui.proc) >= 0; const int src = lfo + 1; juce::String head; auto flush = [&] { if (part.getNumItems() > 0) m.addSubMenu (head, part); part = {}; }; bool units = false;
          forEachTarget (ui.proc, [&] (int d, const juce::String& name, const juce::String& group, int unit)
          {
              if (group != head) { flush(); head = group; if (unit >= 0 && ! std::exchange (units, true)) m.addSectionHeader ("Any control of an effect"); }
              part.addItem (name, room && routing::find (ui.proc, src, d) < 0, routing::find (ui.proc, src, d) >= 0, [this, src, d] { int slot = 0; routing::connect (ui.proc, src, d, slot); });
          });
          flush(); m.setLookAndFeel (&getLookAndFeel()); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&assign));
      }),
      save ("Save shape", "Keep this shape under this name, for any LFO and any project.", [this]
      {
          const auto n = name.getText().trim(); auto shape = canvas.shape(); shape.name = n; ui.proc.setShape (lfo, shape); ui.proc.setValue (key (lfo, "shape"), (float) kDrawnShape);
          const auto r = ui.bank.save (Kind::Shape, n, "Mine", {}, juce::String (lfo + 1)); failed = r.failed(); status = failed ? r.getErrorMessage() : "Saved " + n + "."; refresh(); canvas.show (lfo); repaint();
      }),
      manage ("Manage...", "Rename, delete and find saved shapes.", [this] { if (ui.openBrowser) ui.openBrowser (Kind::Shape, juce::String (lfo + 1)); })
{
    tabs.tint = [] (int i) { return sourceColour (1 + i); };
    auto add = [this] (const char* t, const char* tip, std::function<LfoShape (LfoShape)> f) { addAndMakeVisible (actions.add (new Action (t, tip, [this, f] { const auto was = canvas.shape(); const auto next = f (was); const bool full = next.points == was.points && was.points.size() > 30; failed = full; status = full ? juce::String ("No room: a shape holds ") + juce::String (LfoShape::kMaxPoints) + " points." : juce::String(); if (! full) canvas.apply (next); repaint(); }))); };
    add ("Reverse", "Play the shape from right to left.", [] (LfoShape s)
    {
        LfoShape o = s; const size_t n = s.points.size(); for (size_t i = 0; i < n; ++i) { auto& p = o.points[i]; const auto& q = s.points[n - 1 - i]; p.x = 1 - q.x; p.y = q.y; p.join = LfoShape::line; if (i + 1 < n) { const auto& c = s.points[n - 2 - i]; p.join = c.join; p.ax = 1 - c.bx; p.bx = 1 - c.ax; p.ay = c.by; p.by = c.ay; if (c.join == LfoShape::hold) p.y = c.y; } }
        return o;
    });
    add ("Invert", "Turn the shape upside down.", [] (LfoShape s) { for (auto& p : s.points) { p.y = -p.y; p.ay = -p.ay; p.by = -p.by; } return s; });
    add ("Fill range", "Stretch the shape so that it reaches the top and the bottom.", [] (LfoShape s)
    {
        float lo = 1, hi = -1; for (int i = 0; i <= 1000; ++i) { const float v = s.at ((float) i / 1000); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } if (hi - lo < 0.01f) return s;
        auto f = [&] (float v) { return (v - lo) / (hi - lo) * 2 - 1; }; for (auto& p : s.points) { p.y = f (p.y); p.ay = f (p.ay); p.by = f (p.by); } return s;
    });
    add ("Double", "Fit two copies of the shape into one cycle.", [] (LfoShape s)
    {
        const size_t n = s.points.size(); if (2 * n - 1 > (size_t) LfoShape::kMaxPoints) return s; LfoShape o = s; const bool jump = std::abs (s.points.front().y - s.points.back().y) > 0.001f; if (jump && 2 * n > (size_t) LfoShape::kMaxPoints) return s;
        o.points.clear(); for (auto p : s.points) { p.x *= 0.5f; o.points.push_back (p); } if (! jump) o.points.pop_back(); else o.points.back().join = LfoShape::line; for (auto p : s.points) { p.x = 0.5f + p.x * 0.5f; o.points.push_back (p); } return o;
    });
    add ("Shift", "Move the shape one grid step to the right. What leaves on the right comes in on the left.", [this] (LfoShape s)
    {
        const float by = 1.0f / (float) (canvas.gridX > 0 ? canvas.gridX : 16); LfoShape o = s; o.points.clear();
        const float cut = 1 - by; const LfoShape c = s; size_t at = 0; while (at + 2 < c.points.size() && cut >= c.points[at + 1].x) ++at;                        // cut in two, change places
        const auto a = c.points[at], b = c.points[at + 1]; const float w = b.x - a.x, t = w > 1.0e-6f ? (cut - a.x) / w : 0.0f, y = c.at (cut); LfoShape::Point m { cut, y, a.join }; auto left = a;
        if (a.join == LfoShape::curve || a.join == LfoShape::smooth)
        {
            auto z = a; if (a.join == LfoShape::smooth) { z.join = LfoShape::curve; z.ax = 1.0f / 3; z.bx = 2.0f / 3; z.ay = a.y; z.by = b.y; }
            float lo = 0, hi = 1; for (int k = 0; k < 24; ++k) { const float q = 0.5f * (lo + hi); (LfoShape::bezier (0, z.ax, z.bx, 1, q) < t ? lo : hi) = q; }
            auto mix = [lo] (float p, float q) { return p + (q - p) * lo; }; const float x1 = mix (0, z.ax), xm = mix (z.ax, z.bx), x3 = mix (z.bx, 1), x2 = mix (x1, xm), x4 = mix (xm, x3), xs = mix (x2, x4), y1 = mix (z.y, z.ay), ym = mix (z.ay, z.by), y3 = mix (z.by, b.y), l = juce::jmax (1.0e-5f, xs), r = juce::jmax (1.0e-5f, 1 - xs);
            left = z; left.ax = x1 / l; left.bx = x2 / l; left.ay = y1; left.by = mix (y1, ym); m = { cut, y, LfoShape::curve, (x4 - xs) / r, mix (ym, y3), (x3 - xs) / r, y3 };
        }
        auto put = [&o, by] (LfoShape::Point p, float turn) { p.x += by - turn; o.points.push_back (p); };
        put (m, 1); for (size_t i = at + 1; i < c.points.size(); ++i) put (c.points[i], 1);
        if (std::abs (c.points.front().y - o.points.back().y) < 0.001f) o.points.pop_back(); else o.points.back().join = LfoShape::line;
        for (size_t i = 0; i < at; ++i) put (c.points[i], 0);
        put (left, 0); put ({ cut, y }, 0); o.simplify(); return o.points.size() <= (size_t) LfoShape::kMaxPoints ? o : s;
    });
    add ("To steps", "Turn the shape into steps, one for each column of the grid.", [this] (LfoShape s) { return ShapeCanvas::steps (s, canvas.gridX > 0 ? canvas.gridX : 16); });
    add ("Random", "A new shape on the grid, joined the way chosen above.", [this] (LfoShape s)
    {
        auto& r = juce::Random::getSystemRandom(); const int n = canvas.gridX > 0 ? juce::jmin (16, canvas.gridX) : 8; const float steps_ = canvas.gridY > 0 ? (float) canvas.gridY : 100.0f; s.points.clear(); s.name = {};
        for (int i = 0; i <= n; ++i) { LfoShape::Point p { (float) i / (float) n, std::round ((r.nextFloat() * 2 - 1) * steps_) / steps_, canvas.join }; if (i == n) p.y = canvas.join == LfoShape::hold ? s.points.back().y : s.points.front().y; if (i > 0) LfoShape::straighten (s.points.back(), p.y); s.points.push_back (p); }
        if (canvas.join == LfoShape::curve) for (size_t i = 0; i + 1 < s.points.size(); ++i) { auto& p = s.points[i]; const float bend = (r.nextFloat() * 2 - 1) * 0.8f; p.ay = juce::jlimit (-1.0f, 1.0f, p.ay + bend); p.by = juce::jlimit (-1.0f, 1.0f, p.by + bend * r.nextFloat()); }
        return s;
    });
    add ("Start over", "One line up and one down.", [] (LfoShape) { return LfoShape(); });

    auto grid = [this] (MenuBox& b, std::initializer_list<int> values, bool levels, const char* tip) { for (int v : values) b.addItem (v == 0 ? juce::String ("Off") : juce::String (v), v + 1); b.setTooltip (tip); b.onChange = [this, &b, levels] { if (const int id = b.getSelectedId(); id > 0) ui.proc.keepLfoGrid (lfo, levels, id - 1); showGrid(); }; };
    grid (across, { 0, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64 }, false, "Columns that points snap to. Each LFO remembers its own.");
    grid (up, { 0, 1, 2, 4, 6, 8, 12, 24 }, true, "Levels that points snap to, above and below the middle. Each LFO remembers its own.");
    canvas.changed = [this]
    {
        const auto& s = canvas.shape(); const int i = canvas.selected(); if (i >= 0 && i + 1 < (int) s.points.size()) join.set (s.points[(size_t) i].join); else join.set (canvas.join);
        repaint (0, 0, getWidth(), 84);
    };
    for (int i = 0; i < 3; ++i)
    {
        auto& c = controls[i]; c.mode = std::make_unique<Segments> (u, key (i, "mode"), juce::StringArray { "Loop", "Once", "Back and forth" }); c.rate = std::make_unique<Knob> (u, key (i, "rate"), "Rate"); c.fade = std::make_unique<Knob> (u, key (i, "delay"), "Fade in"); c.phase = std::make_unique<Knob> (u, key (i, "phase"), "Phase");
        c.div = std::make_unique<Choice> (u, key (i, "div")); c.sync = std::make_unique<Toggle> (u, key (i, "sync"), "Tempo sync"); c.retrig = std::make_unique<Toggle> (u, key (i, "retrig"), "Restart with each note");
        for (juce::Component* k : { (juce::Component*) c.mode.get(), (juce::Component*) c.rate.get(), (juce::Component*) c.fade.get(), (juce::Component*) c.phase.get(), (juce::Component*) c.div.get(), (juce::Component*) c.sync.get(), (juce::Component*) c.retrig.get() }) addChildComponent (k);
        for (auto* k : { c.rate.get(), c.fade.get(), c.phase.get() }) k->showValueAlways = true;
    }
    name.setFont (text (10, true)); name.setIndents (7, juce::roundToInt ((22 - text (10, true).getHeight()) * 0.5f)); name.setTextToShowWhenEmpty ("Name", theme::faint); name.onEscapeKey = [this] { close(); }; name.onReturnKey = [this] { save.onClick(); };
    list.setRowHeight (24); list.getViewport()->setScrollBarThickness (12);
    across.setTitle ("Grid across"); up.setTitle ("Grid up");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &canvas, &tabs, &tool, &join, &across, &up, &done, &assign, &save, &manage, &name, &list }) addAndMakeVisible (c);
    setWantsKeyboardFocus (true); refresh(); show (first);
}
// The grid is the LFO's own. The editor only shows it, so it is the same whenever and wherever it is opened again
void LfoEditor::showGrid()
{
    const int x = ui.proc.lfoGrid (lfo, false), y = ui.proc.lfoGrid (lfo, true);
    if (across.getSelectedId() != x + 1) across.setSelectedId (x + 1, juce::dontSendNotification);
    if (up.getSelectedId() != y + 1) up.setSelectedId (y + 1, juce::dontSendNotification);
    if (canvas.gridX != x || canvas.gridY != y) { canvas.gridX = x; canvas.gridY = y; canvas.resized(); canvas.repaint(); }
}
void LfoEditor::show (int i)
{
    lfo = i; showGrid(); tabs.set (i); canvas.show (i); targets = "?"; status = {}; list.deselectAllRows(); list.repaint();
    for (int k = 0; k < 3; ++k) { auto& c = controls[k]; const bool on = k == i; c.mode->setVisible (on); c.fade->setVisible (on); c.phase->setVisible (on); c.sync->setVisible (on); c.retrig->setVisible (on); c.rate->setVisible (false); c.div->setVisible (false); }
    tick(); repaint();
}
void LfoEditor::refresh()
{
    saved = ui.bank.list (Kind::Shape); names.clear(); groups.clear(); pictures.clear();
    std::stable_partition (saved.begin(), saved.end(), [] (const PresetInfo& p) { return ! p.isFactory(); });                    // the person's own come first
    for (const auto& p : saved)
    {
        juce::ValueTree t; if (p.isFactory()) t = PresetBank::factoryTree (Kind::Shape, p.factoryIndex, {}); else if (auto xml = juce::parseXML (p.file)) t = juce::ValueTree::fromXml (*xml);
        names.add (p.name); groups.add (p.isFactory() ? p.category : "Yours"); pictures.push_back (LfoShape::fromString (t.getChildWithName ("LfoShape")["points"].toString()));
    }
    const auto standard = choices::lfoShapes(); for (int i = 0; i < kDrawnShape; ++i) { names.add (standard[i]); groups.add ("Standard"); pictures.push_back (LfoShape::standard (i)); }
    list.updateContent(); list.repaint();
}
void LfoEditor::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel)
{
    if (row >= names.size()) return;
    if (sel) { g.setColour (cobalt); g.fillRect (0, 0, w, h); } else if (row % 2) { g.setColour (cobalt.withAlpha (0.12f)); g.fillRect (0, 0, w, h); }
    const juce::Rectangle<float> box (4, 3, 46, (float) h - 6); g.setColour (juce::Colours::black); g.fillRect (box); const auto& s = pictures[(size_t) row]; juce::Path p;
    for (int i = 0; i <= 44; ++i) { const float x = box.getX() + 1 + (float) i, y = box.getCentreY() - s.at ((float) i / 44) * (box.getHeight() * 0.5f - 2); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
    g.setColour (sourceColour (1 + lfo)); g.strokePath (p, juce::PathStrokeType (1.2f));
    drawText (g, names[row], { 57, 0, (float) w - 118, (float) h }, 10, sel ? onAccent : ice, juce::Justification::centredLeft, true); drawText (g, groups[row], { (float) w - 62, 0, 58, (float) h }, 10, sel ? onAccentDim : faint, juce::Justification::centredRight);
}
void LfoEditor::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (row < (int) saved.size()) { ui.bank.load (Kind::Shape, saved[(size_t) row], juce::String (lfo + 1)); name.setText (saved[(size_t) row].name, false); }
    else setChoice (ui, key (lfo, "shape"), (float) (row - (int) saved.size()));
    canvas.show (lfo); status = {}; repaint();
}
bool LfoEditor::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey && ! ContextMenu::isOpen()) { close(); return true; } return false; }
void LfoEditor::tick()
{
    if (! across.isPopupActive() && ! up.isPopupActive()) showGrid();                 // a sound may have been loaded, or a step undone
    auto& c = controls[lfo]; const bool sync = ui.proc.value (key (lfo, "sync")) > 0.5f; if (c.rate->isVisible() == sync) c.rate->setVisible (! sync); if (c.div->isVisible() != sync) c.div->setVisible (sync);
    if (const auto t = describeModulation (ui.proc, lfo + 1); t != targets) { targets = t; repaint(); }
}
void LfoEditor::resized()
{
    const auto r = getLocalBounds().reduced (60, 26); done.setBounds (r.getRight() - 94, r.getY() + 15, 78, 24);
    auto in = r.withTrimmedTop (58).reduced (12, 0).withTrimmedBottom (12); auto right = in.removeFromRight (232); in.removeFromRight (12);
    auto row = in.removeFromTop (22); tabs.setBounds (row.removeFromLeft (222)); row.removeFromLeft (14); tool.setBounds (row.removeFromLeft (170)); row.removeFromLeft (14); join.setBounds (row.removeFromLeft (232));
    up.setBounds (row.removeFromRight (56).withSizeKeepingCentre (56, 18)); row.removeFromRight (44); across.setBounds (row.removeFromRight (56).withSizeKeepingCentre (56, 18));
    in.removeFromTop (8); auto bottom = in.removeFromBottom (84); in.removeFromBottom (8); auto ops = in.removeFromBottom (22); in.removeFromBottom (6); canvas.setBounds (in);
    fillRow (actions, actions.size(), ops);
    for (auto& c : controls)
    {
        const int x = bottom.getX(), y = bottom.getY(); c.rate->setBounds (x + 8, y + 9, 62, 70); c.div->setBounds (x + 8, y + 33, 62, 18); c.fade->setBounds (x + 76, y + 9, 62, 70); c.phase->setBounds (x + 144, y + 9, 62, 70);
        c.mode->setBounds (x + 230, y + 12, 288, 20); c.sync->setBounds (x + 230, y + 46, 110, 20); c.retrig->setBounds (x + 346, y + 46, 170, 20);
    }
    assign.setBounds (bottom.getRight() - 120, bottom.getBottom() - 34, 108, 22);
    auto foot = right.removeFromBottom (74); name.setBounds (foot.removeFromTop (22)); foot.removeFromTop (4); auto two = foot.removeFromTop (22); save.setBounds (two.removeFromLeft (115)); two.removeFromLeft (2); manage.setBounds (two);
    right.removeFromBottom (6); right.removeFromTop (18); list.setBounds (right.reduced (3));
}
void LfoEditor::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (60, 26); skin().dialog (g, r, "LFO shapes");
    const auto& s = canvas.shape(); const int kind = (int) ui.proc.value (key (lfo, "shape")); const auto title = kind == kDrawnShape ? s.name.isNotEmpty() ? s.name : juce::String ("Drawn") : choices::lfoShapes()[kind] + (lfoIsRandom (kind) ? " (never repeats; drawing starts from eight points)" : "");
    drawText (g, title, { (float) done.getX() - 420, (float) done.getY(), 408, 24 }, 10, titleInk, juce::Justification::centredRight, true);
    auto tag = [&g] (const juce::String& t, juce::Rectangle<int> next) { drawText (g, t, { (float) next.getX() - 44, (float) next.getY(), 38, 18 }, 10, label, juce::Justification::centredRight); }; tag ("Grid", across.getBounds()); tag ("Levels", up.getBounds());
    const auto c = canvas.getBounds(); const auto& k = controls[lfo]; const juce::Rectangle<float> strip ((float) c.getX(), (float) k.rate->getY() - 9, (float) c.getWidth(), 84); well (g, strip.withWidth (218)); well (g, strip.withTrimmedLeft (222)); 
    const float x = (float) k.mode->getRight() + 22; g.setColour (sourceColour (1 + lfo)); g.fillRect (x, strip.getY() + 14, 17.0f, 12.0f); drawText (g, sourceTag (1 + lfo), { x, strip.getY() + 14, 17, 12 }, 10, juce::Colours::black, juce::Justification::centred, true);
    drawText (g, targets.isEmpty() ? juce::String ("Not assigned to anything yet") : "Moves", { x + 24, strip.getY() + 14, 260, 12 }, 10, targets.isEmpty() ? wellLabel : wellValue, juce::Justification::centredLeft, true);
    if (targets.isNotEmpty()) { g.setColour (sourceColour (1 + lfo).interpolatedWith (juce::Colours::white, 0.4f)); g.setFont (text (10, true)); g.drawFittedText (targets, juce::Rectangle<float> (x, strip.getY() + 32, strip.getRight() - x - 130, 46).toNearestInt(), juce::Justification::topLeft, 3); }
    drawText (g, "Shapes", { (float) name.getX(), (float) list.getY() - 21, 120, 16 }, 10, ink, juce::Justification::centredLeft, true); lcd (g, list.getBounds().toFloat().expanded (3));
    if (status.isNotEmpty()) drawText (g, status, { (float) name.getX(), (float) save.getBottom() + 6, 232, 14 }, 10, failed ? red : notice, juce::Justification::centredLeft, true);
}
} // namespace ht
