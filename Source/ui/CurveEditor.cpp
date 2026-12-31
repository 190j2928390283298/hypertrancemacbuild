#include "CurveEditor.h"
#include "../Samples.h"

namespace ht
{
using namespace theme;

static void complain (const juce::String& title, const juce::String& what) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, what); }
bool loadImpulse (Ui& ui, int unit, const juce::File& f)
{
    SampleSet::Ptr s; juce::String remark; if (const auto r = Processor::readImpulse (f, s, remark); r.failed()) { complain ("No impulse response", r.getErrorMessage()); return false; }
    if (ui.proc.variantOf (unit) != rvConvolution) ui.proc.setReverbType (unit, rvConvolution); else ui.proc.beginEdit(); ui.proc.setImpulse (unit, s); ui.proc.setFxValue (unit, rev::start, 0); ui.proc.setFxValue (unit, rev::end, 1);
    if (remark.isNotEmpty()) complain (f.getFileName(), remark);
    return true;
}
bool importCurve (Ui& ui, int unit, int slot, const juce::File& f)
{
    FilterShape s; if (const auto r = Processor::readFilterShape (f, s); r.failed()) { complain ("No filter shape", r.getErrorMessage()); return false; }
    if (ui.proc.variantOf (unit) != ffShape) { ui.proc.setFilterType (unit, ffShape); ui.proc.setFxValue (unit, flt::morph, (float) slot); }        // so that it is the one that is heard
    else ui.proc.beginEdit();
    ui.proc.setFilterShape (unit, slot, s); return true;
}
void chooseSound (Ui& ui, std::unique_ptr<juce::FileChooser>& chooser, const juce::String& title, std::function<void (juce::File)> then)
{
    using F = juce::FileBrowserComponent; const juce::File last (ui.proc.settings().getValue ("sampleFolder"));
    chooser = std::make_unique<juce::FileChooser> (title, last.isDirectory() ? last : juce::File::getSpecialLocation (juce::File::userMusicDirectory), samples::wildcard());
    chooser->launchAsync (F::openMode | F::canSelectFiles, [&ui, then] (const juce::FileChooser& c) { const auto f = c.getResult(); if (! f.existsAsFile()) return; ui.proc.settings().setValue ("sampleFolder", f.getParentDirectory().getFullPathName()); then (f); });
}

// ------------------------------------------------------- The impulse response
ImpulseMenu::ImpulseMenu (Ui& u, int index) : MenuBox (u), Ticking (u), unit (index)
{
    setTooltip ("The impulse response: the recorded sound of a space or an object. Load a WAV or MP3 of your own here, or drop it on this window."); setTitle ("Impulse response"); setTextWhenNothingSelected ("Choose"); onChange = [this] { pick(); }; tick();
}
void ImpulseMenu::showPopup()
{
    const auto i = ui.proc.unitFiles (unit).impulse; clear (juce::dontSendNotification);
    addSectionHeading ("Your own"); addItem ("Load a file...", 101);
    if (i != nullptr) { const bool there = ui.proc.impulseTrouble (unit).isEmpty(); if (there) addItem ("Listen to it", 102); else addItem ("Find the missing file...", 101 + 100); addItem ("Remove", 103); }
    addSectionHeading ("Made by the synth"); int id = 0; for (const auto& n : samples::impulses()) addItem (n, ++id);
    if (i != nullptr && i->builtin.isNotEmpty()) setSelectedId (samples::impulses().indexOf (i->builtin) + 1, juce::dontSendNotification);
    MenuBox::showPopup();
}
void ImpulseMenu::pick()
{
    const int id = getSelectedId(); shown = "?"; const auto safe = juce::Component::SafePointer<ImpulseMenu> (this);
    if (id > 0 && id <= samples::impulses().size()) { ui.proc.beginEdit(); ui.proc.setImpulse (unit, samples::builtin (samples::impulses()[id - 1])); }
    else if (id == 101 || id == 201) chooseSound (ui, chooser, "Load an impulse response", [safe] (const juce::File& f) { if (safe != nullptr) loadImpulse (safe->ui, safe->unit, f); });
    else if (id == 102) ui.proc.previewImpulse (unit);
    else if (id == 103) { ui.proc.beginEdit(); ui.proc.setImpulse (unit, nullptr); }
    tick();
}
void ImpulseMenu::tick()
{
    if (isPopupActive()) return;
    const auto i = ui.proc.unitFiles (unit).impulse; const auto text = i == nullptr ? juce::String ("None") : i->builtin.isNotEmpty() ? i->builtin : i->zones.empty() ? i->name : i->zones[0].name;
    if (text != shown || getText() != text) { shown = text; setText (text, juce::dontSendNotification); }
}

// --------------------------------------------------------- The drawing board
CurveCanvas::CurveCanvas (Ui& u, int index) : Ticking (u), ui (u), unit (index) { setMouseCursor (juce::MouseCursor::CrosshairCursor); setTitle ("Filter shape"); }
juce::Point<float> CurveCanvas::toScreen (float hz, float db) const
{
    const auto r = plot(); return { r.getX() + r.getWidth() * FilterShape::point (hz) / (float) (FilterShape::kPoints - 1), r.getBottom() - r.getHeight() * (juce::jlimit (FilterShape::kLowest, FilterShape::kHighest, db) - FilterShape::kLowest) / (FilterShape::kHighest - FilterShape::kLowest) };
}
void CurveCanvas::apply (FilterShape next, const juce::String& what)
{
    const auto& was = shape(); next.name = was.name == "Flat" ? "Drawn" : was.name.endsWith (what) ? was.name : (was.name + " " + what).substring (0, 60); ui.proc.beginEdit(); ui.proc.setFilterShape (unit, slot, std::move (next)); repaint();
}
void CurveCanvas::send()
{
    auto s = now; s.name = start.name == "Flat" ? "Drawn" : start.name.endsWith ("edited") || start.name == "Drawn" ? start.name : (start.name + " edited").substring (0, 60); ui.proc.setFilterShape (unit, slot, std::move (s)); repaint();
}
void CurveCanvas::mouseDown (const juce::MouseEvent& e) { if (e.mods.isPopupMenu() || e.mods.isMiddleButtonDown()) return; ui.proc.beginEdit(); held = true; start = now = shape(); last = at = e.position; mouseDrag (e); }
void CurveCanvas::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    at = e.position; const float reach = juce::jmax (1.0f, width * 51.3f); auto& d = now.db; const int n = FilterShape::kPoints;
    if (tool == draw)
    {
        float a = pointAt (last.x), b = pointAt (at.x), ya = dbAt (last.y), yb = dbAt (at.y); if (a > b) { std::swap (a, b); std::swap (ya, yb); }
        for (int i = juce::jmax (0, (int) std::floor (a)); i <= juce::jmin (n - 1, (int) std::ceil (b)); ++i) { const float t = b - a < 0.5f ? 1.0f : juce::jlimit (0.0f, 1.0f, ((float) i - a) / (b - a)); d[(size_t) i] = ya + t * (yb - ya); }
    }
    else if (tool == lift)                                                     // from where the drag began: the whole hill follows the pointer up and down
    {
        const float c = pointAt (e.mouseDownPosition.x), by = dbAt (at.y) - dbAt (e.mouseDownPosition.y); for (int i = 0; i < n; ++i) d[(size_t) i] = juce::jlimit (FilterShape::kLowest, FilterShape::kHighest, start.db[(size_t) i] + by * std::exp (-0.5f * juce::square (((float) i - c) / (reach * 0.5f))));
    }
    else
    {
        const float c = pointAt (at.x); const auto was = d; const int k = juce::jmax (2, (int) (reach * 0.25f));
        for (int i = juce::jmax (0, (int) (c - 1.5f * reach)); i <= juce::jmin (n - 1, (int) (c + 1.5f * reach)); ++i) { float sum = 0; for (int j = -k; j <= k; ++j) sum += was[(size_t) juce::jlimit (0, n - 1, i + j)]; d[(size_t) i] += 0.7f * std::exp (-0.5f * juce::square (((float) i - c) / (reach * 0.5f))) * (sum / (float) (2 * k + 1) - d[(size_t) i]); }
    }
    last = at; send();
}
void CurveCanvas::mouseUp (const juce::MouseEvent&) { held = false; repaint(); }
void CurveCanvas::tick()
{
    if (! isShowing() || ui.proc.fxIn (unit) != fxFilter) return;
    std::vector<float> v; for (int c = 0; c < (int) fxType (fxFilter).controls.size(); ++c) v.push_back (ui.proc.fxValue (unit, c)); for (int k = 0; k < 2; ++k) v.push_back ((float) (reinterpret_cast<std::uintptr_t> (ui.proc.unitFiles (unit).shape[k].get()) % 1000003));
    if (v != seen) { seen = v; repaint(); }
}
void CurveCanvas::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat(), r = plot(); lcd (g, full); const auto& f = ui.proc.unitFiles (unit);
    for (float hz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f }) { const float x = std::round (toScreen (hz, 0).x); g.setColour (ice.withAlpha (0.13f)); g.fillRect (x, r.getY(), 1.0f, r.getHeight()); drawText (g, hz >= 1000 ? juce::String (juce::roundToInt (hz / 1000)) + "k" : juce::String ((int) hz), { juce::jlimit (r.getX(), r.getRight() - 22, x - 11), r.getBottom() + 3, 22, 11 }, 10, faint); }
    for (int db = -48; db <= 24; db += 12) { const float y = std::round (toScreen (1000, (float) db).y); g.setColour (ice.withAlpha (db == 0 ? 0.35f : 0.13f)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); drawText (g, juce::String (db > 0 ? "+" : "") + juce::String (db), { full.getX() + 3, y - 6, 24, 12 }, 10, db == 0 ? read : faint, juce::Justification::centredRight); }
    auto path = [&] (auto value) { juce::Path p; for (int i = 0; i < FilterShape::kPoints; ++i) { const auto q = toScreen (FilterShape::hz ((float) i), value (i)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } return p; };
    { const juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (r.toNearestInt()); const auto& mine = *f.shape[slot]; const auto& other = *f.shape[1 - slot];
      const auto p = path ([&] (int i) { return mine.db[(size_t) i]; }); auto under = p; under.lineTo (r.getBottomRight()); under.lineTo (r.getBottomLeft()); under.closeSubPath(); area (g, under, r, 4, 0.8f);
      if (other.name != "Flat") trace (g, path ([&] (int i) { return other.db[(size_t) i]; }), violet.withAlpha (0.55f), 1.2f);
      if (ui.proc.fxIn (unit) == fxFilter) { float c[kFxControls] = {}; for (int k = 0; k < (int) fxType (fxFilter).controls.size(); ++k) c[k] = ui.proc.fxValue (unit, k); const auto out = FilterFx::shapeResponse (c, f.shape[0], f.shape[1]); trace (g, path ([&] (int i) { return out[(size_t) i]; }), hot.withAlpha (0.8f), 1.4f); }
      trace (g, p, slot == 0 ? ice : volt.brighter (0.3f), 2.0f);
      if (over || held) { const float reach = tool == draw ? 0.0f : width * 51.3f * r.getWidth() / (float) FilterShape::kPoints, x = tool == lift && held ? toScreen (FilterShape::hz (pointAt (at.x)), 0).x : at.x; if (reach > 0) { g.setColour (ice.withAlpha (0.10f)); g.fillRect (x - reach, r.getY(), 2 * reach, r.getHeight()); } g.setColour (ice.withAlpha (0.5f)); g.fillRect (std::round (at.x), r.getY(), 1.0f, r.getHeight()); } }
    if (over || held) { const float hz = FilterShape::hz (pointAt (at.x)), db = shape().at (pointAt (at.x)); const auto t = (hz >= 1000 ? juce::String (hz / 1000, 2) + " kHz  " : juce::String (juce::roundToInt (hz)) + " Hz  ") + (db > 0 ? "+" : "") + juce::String (db, 1) + " dB"; const float w = textWidth (t, 10, true) + 8; const juce::Rectangle<float> tag (r.getRight() - w - 3, r.getY() + 3, w, 13); g.setColour (juce::Colours::black.withAlpha (0.85f)); g.fillRect (tag); drawText (g, t, tag, 10, hot, juce::Justification::centred, true); }
    glass (g, full);
}

// ---------------------------------------------------------------- The editor
static const float brushes[] = { 0.12f, 0.33f, 1.0f, 2.0f };
CurveEditor::CurveEditor (Ui& u, int index, int slot, std::function<void()> fn)
    : Ticking (u), ui (u), unit (index), close (std::move (fn)), canvas (u, index),
      tabs ({ "Shape A", "Shape B" }, "Which of the two shapes is edited. The Morph knob goes from A to B.", [this] (int i) { show (i); }),
      tool ({ "Draw", "Lift", "Smooth" }, "Draw: drag across to draw the curve. Lift: drag up or down to raise or lower a region. Smooth: brush over what is too jagged.", [this] (int i) { canvas.tool = (CurveCanvas::Tool) i; canvas.repaint(); }),
      brush ({ "Fine", "Small", "Wide", "Broad" }, "How wide Lift and Smooth reach.", [this] (int i) { canvas.width = brushes[i]; canvas.repaint(); }),
      done ("Done", "Close the editor.", [this] { close(); }),
      import ("Import a sound...", "Take the shape from the spectrum of a recording: a WAV, an MP3 or another sound file. The recording itself is not played or stored.", [this] { chooseSound (ui, chooser, "Take a filter shape from a sound", [safe = juce::Component::SafePointer<CurveEditor> (this)] (const juce::File& f) { if (safe != nullptr) safe->take (f); }); }),
      save ("Save shape", "Keep this shape under this name, for any filter and any project.", [this]
      {
          const auto n = name.getText().trim(); auto s = canvas.shape(); if (n.isNotEmpty()) { s.name = n; ui.proc.setFilterShape (unit, canvas.slot, s); }
          const auto r = ui.bank.save (Kind::FilterShape, n, "Mine", {}, slotUnit()); failed = r.failed(); status = failed ? r.getErrorMessage() : "Saved " + n + "."; refresh(); repaint();
      }),
      manage ("Manage...", "Rename, delete and find saved shapes.", [this] { if (ui.openBrowser) ui.openBrowser (Kind::FilterShape, slotUnit()); })
{
    auto add = [this] (const char* t, const char* tip, std::function<void()> f) { addAndMakeVisible (actions.add (new Action (t, tip, std::move (f)))); };
    add ("Smooth all", "Even out the whole curve a little. Click again for more.", [this] { canvas.apply (canvas.shape().smoothed (0.08f), "edited"); });
    add ("Level", "Take out the overall slope, so that lows and highs come through alike.", [this] { canvas.apply (canvas.shape().levelled(), "edited"); });
    add ("Invert", "Turn peaks into gaps and gaps into peaks.", [this] { canvas.apply (canvas.shape().inverted(), "inverted"); });
    add ("Even loudness", "Move the curve up or down so that it neither adds nor takes loudness.", [this] { auto s = canvas.shape(); s.keepLoudness(); canvas.apply (std::move (s), "edited"); });
    add ("Swap A and B", "Let the two shapes change places.", [this] { auto f = ui.proc.unitFiles (unit); std::swap (f.shape[0], f.shape[1]); ui.proc.beginEdit(); ui.proc.setUnitFiles (unit, f); });
    add ("Copy to other", "Copy this shape to the other slot.", [this] { ui.proc.beginEdit(); ui.proc.setFilterShape (unit, 1 - canvas.slot, canvas.shape()); });
    add ("Remove", "Take this shape away and start from a flat line.", [this] { ui.proc.beginEdit(); ui.proc.setFilterShape (unit, canvas.slot, *FilterShape::builtin ("Flat")); });
    for (const auto& [c, label] : { std::pair (flt::freq, "Shift"), std::pair (flt::morph, "Morph A-B"), std::pair (flt::depth, "Depth"), std::pair (flt::smooth, "Smooth"), std::pair (flt::res, "Reso"), std::pair (flt::mix, "Mix") }) { auto* k = knobs.add (new Knob (u, u.proc.fxId (unit, c), label)); k->beFx (unit, c); k->showValueAlways = false; addAndMakeVisible (k); }
    name.setFont (text (10, true)); name.setIndents (7, juce::roundToInt ((22 - text (10, true).getHeight()) * 0.5f)); name.setTextToShowWhenEmpty ("Name", theme::faint); name.onEscapeKey = [this] { close(); }; name.onReturnKey = [this] { save.onClick(); };
    list.setRowHeight (24); list.getViewport()->setScrollBarThickness (12);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &canvas, &tabs, &tool, &brush, &done, &import, &save, &manage, &name, &list }) addAndMakeVisible (c);
    brush.set (1); setWantsKeyboardFocus (true); refresh(); show (slot);
}
void CurveEditor::show (int i) { canvas.slot = i; tabs.set (i); list.deselectAllRows(); shown = {}; status = {}; tick(); canvas.repaint(); repaint(); }
void CurveEditor::refresh()
{
    saved = ui.bank.list (Kind::FilterShape); pictures.clear(); std::stable_partition (saved.begin(), saved.end(), [] (const PresetInfo& p) { return ! p.isFactory(); });
    for (const auto& p : saved)
    {
        if (p.isFactory()) { pictures.push_back (FilterShape::builtin (p.name)); continue; }
        auto s = std::make_shared<FilterShape> (p.name); if (auto xml = juce::parseXML (p.file)) FilterShape::fromString (juce::ValueTree::fromXml (*xml).getChildWithName ("FilterShape")["points"].toString(), *s); pictures.push_back (s);
    }
    list.updateContent(); list.repaint();
}
void CurveEditor::take (const juce::File& f) { failed = ! importCurve (ui, unit, canvas.slot, f); status = failed ? "Nothing was imported." : "Taken from " + f.getFileName() + "."; repaint(); }
bool CurveEditor::isInterestedInFileDrag (const juce::StringArray& f) { return f.size() == 1 && samples::readable (juce::File (f[0])) && ! juce::File (f[0]).isDirectory(); }
void CurveEditor::filesDropped (const juce::StringArray& f, int, int) { dropping = false; take (juce::File (f[0])); }
bool CurveEditor::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey && ! ContextMenu::isOpen()) { close(); return true; } return false; }
void CurveEditor::tick()
{
    if (ui.proc.fxIn (unit) != fxFilter) { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<CurveEditor> (this)] { if (safe != nullptr) safe->close(); }); return; }        // the unit got another effect meanwhile
    if (const auto n = canvas.shape().name; n != shown) { shown = n; name.setText (n == "Flat" ? juce::String() : n, false); repaint(); }
}
void CurveEditor::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel)
{
    if (row >= (int) saved.size()) return;
    if (sel) { g.setColour (cobalt); g.fillRect (0, 0, w, h); } else if (row % 2) { g.setColour (cobalt.withAlpha (0.12f)); g.fillRect (0, 0, w, h); }
    const juce::Rectangle<float> box (4, 3, 46, (float) h - 6); g.setColour (juce::Colours::black); g.fillRect (box); juce::Path p; const auto& s = *pictures[(size_t) row];
    for (int i = 0; i <= 44; ++i) { const float x = box.getX() + 1 + (float) i, y = juce::jmap (juce::jlimit (-36.0f, 18.0f, s.at ((float) i / 44 * 511)), -36.0f, 18.0f, box.getBottom() - 2, box.getY() + 2); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
    g.setColour (ice); g.strokePath (p, juce::PathStrokeType (1.2f));
    drawText (g, saved[(size_t) row].name, { 57, 0, (float) w - 118, (float) h }, 10, sel ? onAccent : ice, juce::Justification::centredLeft, true); drawText (g, saved[(size_t) row].isFactory() ? saved[(size_t) row].category : "Yours", { (float) w - 62, 0, 58, (float) h }, 10, sel ? onAccentDim : faint, juce::Justification::centredRight);
}
void CurveEditor::listBoxItemClicked (int row, const juce::MouseEvent&) { if (row < 0 || row >= (int) saved.size()) return; ui.proc.beginEdit(); ui.proc.setFilterShape (unit, canvas.slot, [&] { auto s = *pictures[(size_t) row]; s.name = saved[(size_t) row].name; return s; }()); status = {}; tick(); repaint(); }
void CurveEditor::resized()
{
    const auto r = getLocalBounds().reduced (60, 26); done.setBounds (r.getRight() - 94, r.getY() + 15, 78, 24);
    auto in = r.withTrimmedTop (58).reduced (12, 0).withTrimmedBottom (12); auto right = in.removeFromRight (232); in.removeFromRight (12);
    auto row = in.removeFromTop (22); tabs.setBounds (row.removeFromLeft (170)); row.removeFromLeft (14); tool.setBounds (row.removeFromLeft (200)); row.removeFromLeft (14); brush.setBounds (row.removeFromLeft (232)); import.setBounds (row.removeFromRight (140));
    in.removeFromTop (8); auto bottom = in.removeFromBottom (84); in.removeFromBottom (8); auto ops = in.removeFromBottom (22); in.removeFromBottom (6); canvas.setBounds (in);
    fillRow (actions, actions.size(), ops);
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (bottom.getX() + 10 + i * 72, bottom.getY() + 9, 66, 70);
    auto foot = right.removeFromBottom (74); name.setBounds (foot.removeFromTop (22)); foot.removeFromTop (4); auto two = foot.removeFromTop (22); save.setBounds (two.removeFromLeft (115)); two.removeFromLeft (2); manage.setBounds (two);
    right.removeFromBottom (6); right.removeFromTop (18); list.setBounds (right.reduced (3).withHeight ((right.getHeight() - 6) / 24 * 24));
}
void CurveEditor::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (60, 26); skin().dialog (g, r, "Filter shapes");
    drawText (g, "Unit " + unitName (unit) + "   A: " + ui.proc.unitFiles (unit).shape[0]->name + "   B: " + ui.proc.unitFiles (unit).shape[1]->name, { (float) done.getX() - 520, (float) done.getY(), 508, 24 }, 10, titleInk, juce::Justification::centredRight, true);
    const auto c = canvas.getBounds().toFloat(); const juce::Rectangle<float> strip (c.getX(), (float) knobs[0]->getY() - 9, c.getWidth(), 84); well (g, strip.withWidth (442)); well (g, strip.withTrimmedLeft (446));
    auto lines = strip.withTrimmedLeft (460).reduced (0, 12); for (const auto& [mark, t] : { std::pair (canvas.slot == 0 ? ice : volt.brighter (0.3f), "The shape you are editing"), std::pair (violet, "The other shape"), std::pair (hot, "What you hear, with all knobs") }) { const auto l = lines.removeFromTop (16); g.setColour (mark); g.fillRect (l.getX(), l.getCentreY() - 1, 16.0f, 2.0f); drawText (g, t, l.withTrimmedLeft (24), 10, wellInk, juce::Justification::centredLeft); }
    drawText (g, "Drop a sound anywhere here to take its spectrum.", lines.removeFromTop (16), 10, wellLabel, juce::Justification::centredLeft);
    drawText (g, "Shapes", { (float) name.getX(), (float) list.getY() - 21, 120, 16 }, 10, ink, juce::Justification::centredLeft, true); lcd (g, list.getBounds().toFloat().expanded (3));
    if (status.isNotEmpty()) drawText (g, status, { (float) name.getX(), (float) save.getBottom() + 6, 232, 14 }, 10, failed ? red : notice, juce::Justification::centredLeft, true);
    if (dropping) { g.setColour (volt); g.drawRect (r.reduced (4), 2.0f); }
}
} // namespace ht
