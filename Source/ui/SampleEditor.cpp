#include "SampleEditor.h"
#include "Light.h"

namespace ht
{
using namespace theme;

// ---------------------------------------------------------------- Zone map
ZoneMap::ZoneMap (Ui& u) : Ticking (u), ui (u), set (u.proc.sampleSet())
{
    setTitle ("Zones"); setTooltip ("Each block is a sample: its keys from left to right, its velocities from bottom to top. Drag an edge or the middle. Click the keys to play; drag the marker on them to set the root. Drop files to add them.");
}
void ZoneMap::select (int i) { chosen = i; repaint(); if (changed) changed(); }
void ZoneMap::edit (const std::function<void (Zone&)>& f, bool newStep)
{
    const auto now = ui.proc.sampleSet(); if (now == nullptr || chosen < 0 || chosen >= (int) now->zones.size()) return;
    auto next = std::make_shared<SampleSet> (*now); next->builtin = {}; f (next->zones[(size_t) chosen]);
    if (newStep) ui.proc.beginEdit();
    ui.proc.setSampleSet (next); set = next; repaint(); if (changed) changed();
}
juce::Rectangle<float> ZoneMap::areaOf (const Zone& z) const
{
    auto y = [this] (float v) { return mapHeight() * (1 - v / 127.0f); };
    return juce::Rectangle<float>::leftTopRightBottom (keyX (z.lo), y ((float) z.velHi), keyX (z.hi + 1), y ((float) z.velLo - 1));
}
std::pair<int, ZoneMap::Part> ZoneMap::at (juce::Point<float> p) const
{
    if (set == nullptr) return { -1, p.y >= mapHeight() ? keys : nothing };
    const int n = (int) set->zones.size();
    if (p.y >= mapHeight()) return { chosen, chosen >= 0 && chosen < n && std::abs (p.x - keyX (set->zones[(size_t) chosen].root) - (float) getWidth() / 256) < 6 && p.y < mapHeight() + 11 ? root : keys };
    auto part = [&] (int i)
    {
        const auto r = areaOf (set->zones[(size_t) i]); if (! r.expanded (4).contains (p)) return nothing;
        const float reach = juce::jmin (6.0f, r.getWidth() * 0.3f), up = juce::jmin (6.0f, r.getHeight() * 0.3f);
        if (p.x < r.getX() + reach) return left;
        if (p.x > r.getRight() - reach) return right;
        if (p.y < r.getY() + up) return top;
        return p.y > r.getBottom() - up ? bottom : body;
    };
    if (chosen >= 0 && chosen < n) if (const auto q = part (chosen); q != nothing) return { chosen, q };                            // the selected zone lies on top
    for (int i = n; --i >= 0;) if (areaOf (set->zones[(size_t) i]).contains (p)) return { i, part (i) };
    return { -1, nothing };
}
void ZoneMap::play (juce::Point<float> p)
{
    const int note = juce::jlimit (0, 127, (int) (p.x / (float) getWidth() * 128)); if (note == sounding) return;
    quiet(); float vel = juce::jlimit (0.1f, 1.0f, (p.y - mapHeight()) / (float) kKeys * 1.1f); if (set != nullptr && chosen >= 0 && chosen < (int) set->zones.size()) { const auto& z = set->zones[(size_t) chosen]; vel = juce::jlimit ((float) z.velLo / 127, (float) z.velHi / 127, vel); }
    sounding = note; ui.proc.keyboard.noteOn (1, note, vel);
}
void ZoneMap::mouseDown (const juce::MouseEvent& e)
{
    edited = false; auto [i, part] = at (e.position); held = part;
    if (part == keys) { play (e.position); return; }
    if (i >= 0 && i == chosen && part == body && set != nullptr && e.mods.isLeftButtonDown())                                        // the same spot again: the next zone that lies there
        for (int k = 1; k < (int) set->zones.size(); ++k) if (const int j = (i + k) % (int) set->zones.size(); areaOf (set->zones[(size_t) j]).contains (e.position) && e.getNumberOfClicks() == 1 && areaOf (set->zones[(size_t) j]) == areaOf (set->zones[(size_t) i])) { i = j; break; }
    if (i != chosen) select (i);
    if (i >= 0 && set != nullptr) before = set->zones[(size_t) i];
}
void ZoneMap::mouseDrag (const juce::MouseEvent& e)
{
    if (held == keys) { play (e.position); return; }
    if (held == nothing || chosen < 0 || set == nullptr || (! edited && e.getDistanceFromDragStart() < 3)) return;
    const int key = juce::jlimit (0, 127, (int) (e.position.x / (float) getWidth() * 128)), edge = juce::jlimit (0, 128, juce::roundToInt (e.position.x / (float) getWidth() * 128)), vel = juce::jlimit (0, 127, juce::roundToInt ((1 - e.position.y / mapHeight()) * 127));
    auto z = set->zones[(size_t) chosen]; const auto old = z;
    switch (held)
    {
        case left:   z.lo = juce::jmin (edge, z.hi); break;
        case right:  z.hi = juce::jmax (edge - 1, z.lo); break;
        case top:    z.velHi = juce::jlimit (z.velLo, 127, vel); break;
        case bottom: z.velLo = juce::jlimit (1, z.velHi, vel + 1); break;
        case root:   z.root = key; break;
        case body:
        {
            const int by = juce::jlimit (-before.lo, 127 - before.hi, juce::roundToInt ((float) e.getDistanceFromDragStartX() / (float) getWidth() * 128)); z.lo = before.lo + by; z.hi = before.hi + by; z.root = juce::jlimit (0, 127, before.root + by);
            const int up = juce::jlimit (1 - before.velLo, 127 - before.velHi, juce::roundToInt ((float) -e.getDistanceFromDragStartY() / mapHeight() * 127)); z.velLo = before.velLo + up; z.velHi = before.velHi + up; break;
        }
        case nothing: case keys: default: return;
    }
    if (z.lo == old.lo && z.hi == old.hi && z.root == old.root && z.velLo == old.velLo && z.velHi == old.velHi) return;
    edit ([&z] (Zone& q) { q.lo = z.lo; q.hi = z.hi; q.root = z.root; q.velLo = z.velLo; q.velHi = z.velHi; }, ! std::exchange (edited, true));
}
void ZoneMap::mouseUp (const juce::MouseEvent&) { quiet(); held = nothing; repaint(); }
void ZoneMap::mouseMove (const juce::MouseEvent& e)
{
    const auto [i, part] = at (e.position); using C = juce::MouseCursor;
    setMouseCursor (part == left || part == right || part == root ? C::LeftRightResizeCursor : part == top || part == bottom ? C::UpDownResizeCursor : part == body ? C::DraggingHandCursor : part == keys ? C::PointingHandCursor : C::NormalCursor);
    if (const int o = part == keys || part == root ? -1 : i; o != over) { over = o; repaint(); }
}
void ZoneMap::filesDropped (const juce::StringArray& f, int, int) { dropping = false; const int n = set != nullptr ? (int) set->zones.size() : 0; if (loadSamples (ui, f, true)) { set = ui.proc.sampleSet(); select (juce::jmin (n, (int) set->zones.size() - 1)); } repaint(); }
void ZoneMap::tick()
{
    if (const auto now = ui.proc.sampleSet(); now != set) { set = now; const int n = now != nullptr ? (int) now->zones.size() : 0; select (n == 0 ? -1 : juce::jlimit (0, n - 1, chosen)); }
    juce::uint32 notes[4] = {}; for (int n = 0; n < 128; ++n) if (ui.proc.keyboard.isNoteOnForChannels (0xffff, n)) notes[n / 32] |= 1u << (n % 32);
    const int z = ui.proc.activeVoices() > 0 && ui.proc.sampleView().count.load() > 0 ? ui.proc.sampleView().zone.load() : -1;
    if (z != ringing || ! std::equal (notes, notes + 4, down)) { ringing = z; std::copy (notes, notes + 4, down); repaint(); }
}
void ZoneMap::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withHeight (mapHeight()); const float kw = (float) getWidth() / 128;
    lcd (g, r); for (int o = 0; o <= 10; ++o) { g.setColour (ice.withAlpha (0.20f)); g.fillRect (std::floor (keyX (o * 12)), r.getY() + 2, 1.0f, r.getHeight() - 4); }
    const auto tone = [] (int i) { return juce::Colour::fromHSV (0.52f + 0.045f * (float) (i % 6), 0.62f, 0.95f, 1.0f); };
    if (set == nullptr || set->zones.empty()) drawText (g, "Drop samples here, or press Add", r, 20, read, juce::Justification::centred, true);
    else
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < (int) set->zones.size(); ++i)
            {
                if ((i == chosen) != (pass == 1)) continue;
                const auto& z = set->zones[(size_t) i]; const auto a = areaOf (z).reduced (0.5f); const auto c = z.sample == nullptr ? juce::Colour (0xff6b7488) : tone (i); const bool sel = i == chosen, rings = i == ringing;
                g.setColour (c.withAlpha (rings ? 0.55f : sel ? 0.42f : i == over ? 0.32f : 0.20f)); g.fillRect (a); g.setColour (sel ? juce::Colours::white : c.withAlpha (0.9f)); g.drawRect (a, sel ? 2.0f : 1.0f);
                if (sel) { g.setColour (juce::Colours::white); for (const auto& p : { juce::Point<float> (a.getX(), a.getCentreY()), { a.getRight(), a.getCentreY() }, { a.getCentreX(), a.getY() }, { a.getCentreX(), a.getBottom() } }) g.fillRect (juce::Rectangle<float> (6, 6).withCentre (p)); }
                if (a.getWidth() > 26 && a.getHeight() > 14) drawText (g, z.sample == nullptr ? z.name + " (missing)" : z.name, a.reduced (5, 3), 10, sel || rings ? juce::Colours::white : c.brighter (0.4f), juce::Justification::topLeft, true);
            }
    for (int o = 1; o <= 10; ++o) drawText (g, noteName (o * 12), { keyX (o * 12) + 4, r.getBottom() - 14, 26, 10 }, 10, read, juce::Justification::centredLeft);
    glass (g, r);
    if (dropping) { g.setColour (cobalt.withAlpha (0.80f)); g.fillRect (r.reduced (2)); drawText (g, "Drop to add", r, 20, onAccent, juce::Justification::centred, true); }

    const float y = r.getBottom(), h = (float) kKeys; const auto* z = set != nullptr && chosen >= 0 && chosen < (int) set->zones.size() ? &set->zones[(size_t) chosen] : nullptr;
    g.setColour (juce::Colours::black); g.fillRect (0.0f, y, (float) getWidth(), h);
    for (int n = 0; n < 128; ++n)
    {
        const bool black = juce::MidiMessage::isMidiNoteBlack (n), on = (down[n / 32] >> (n % 32)) & 1u, inside = z != nullptr && n >= z->lo && n <= z->hi;
        auto c = black ? juce::Colour (0xff1a2030) : juce::Colour (0xffaab6ca); if (! inside) c = c.withMultipliedBrightness (0.55f); if (on) c = volt; g.setColour (c); g.fillRect (keyX (n) + 0.5f, y + 1, kw - 1, black ? h * 0.62f : h - 2);
    }
    if (z != nullptr) { const float x = keyX (z->root) + kw * 0.5f; juce::Path p; p.addTriangle (x - 6, y, x + 6, y, x, y + 10); g.setColour (juce::Colours::black); g.strokePath (p, juce::PathStrokeType (2)); g.setColour (hot); g.fillPath (p); }
}

// ------------------------------------------------------------------- Field
Field::Field (Ui& u, const juce::String& l, const juce::String& tip, float a, float b, float s, std::function<juce::String (float)> f, std::function<float (const juce::String&)> back) : ui (u), label (l), lo (a), hi (b), step (s), show (std::move (f)), parse (std::move (back))
{
    setTooltip (tip); setTitle (l); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setMouseClickGrabsKeyboardFocus (false);
}
void Field::to (float v, bool newStep) { v = juce::jlimit (lo, hi, std::round (v / step) * step); if (std::abs (v - value) < step * 0.4f) return; value = v; repaint(); if (change) change (v, newStep); }
void Field::mouseDrag (const juce::MouseEvent& e) { const float range = hi - lo, speed = range / step > 200 ? range / 260 : juce::jmax (step / 5, range / 220); const float was = value; to (from - (float) e.getDistanceFromDragStartY() * speed * (e.mods.isShiftDown() ? 0.2f : 1.0f), first); if (! juce::exactlyEqual (was, value)) first = false; }
void Field::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { if (ui.proc.prefs->wheel.load() == 0) { Component::mouseWheelMove (e, w); return; } owed += w.deltaY * 8; if (std::abs (owed) >= 1) { to (value + (owed > 0 ? step : -step), true); owed = 0; } }
void Field::mouseDoubleClick (const juce::MouseEvent&)
{
    entry = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*entry); entry->setFont (text (10, true)); entry->setJustification (juce::Justification::centred); entry->setBounds (getLocalBounds().withTrimmedTop (12)); entry->setText (show (value), false); entry->selectAll(); entry->grabKeyboardFocus();
    auto shut = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Field> (this)] { if (safe != nullptr) { safe->entry.reset(); safe->repaint(); if (safe->ui.typingDone) safe->ui.typingDone(); } }); };
    entry->onReturnKey = [this, shut] { const auto t = entry->getText(); const float v = parse ? parse (t) : t.retainCharacters ("0123456789.-").getFloatValue(); if (std::isfinite (v)) to (v, true); shut(); }; entry->onEscapeKey = shut; entry->onFocusLost = shut;
}
void Field::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(), box = r.withTrimmedTop (12); drawText (g, label, r.withHeight (11), 10, theme::label, juce::Justification::centredLeft); field (g, box, isMouseOverOrDragging() && isEnabled() ? 1.0f : 0.0f);
    if (entry == nullptr) drawText (g, isEnabled() ? show (value) : "--", box, 10, isEnabled() ? hot : mute, juce::Justification::centred, true);
}

// ------------------------------------------------------------------ Editor
static float noteFrom (const juce::String& t) { const int n = samples::noteFromName (t); return n >= 0 ? (float) n : t.containsOnly (" 0123456789") && t.trim().isNotEmpty() ? (float) t.getIntValue() : std::numeric_limits<float>::quiet_NaN(); }

SampleEditor::SampleEditor (Ui& u, std::function<void()> fn)
    : Ticking (u), ui (u), close (std::move (fn)), mode (u, "smp_mode", juce::StringArray { "One-shot", "Hold loop", "Granular" }), menu (u), play (u), track (u), map (u), screen (u, true), pick (u),
      done ("Done", "Close the sampler. Everything is already in place.", [this] { close(); }),
      presets ("Presets", "Load or save the samples together with every setting here.", [this] { if (ui.openBrowser) ui.openBrowser (Kind::Sampler, {}); }),
      add ("Add...", "Add samples to the ones that are here. You can also drop files on the map.", [this] { const auto now = ui.proc.sampleSet(); const int n = now != nullptr ? (int) now->zones.size() : 0; chooseSamples (ui, chooser, false, true, [safe = juce::Component::SafePointer<SampleEditor> (this), n] { if (safe != nullptr) safe->map.select (n); }); }),
      replace ("Replace...", "Put another recording in this zone. Its keys and velocities stay.", [this]
      {
          chooser = std::make_unique<juce::FileChooser> ("Replace the sample", juce::File (ui.proc.settings().getValue ("sampleFolder")), samples::wildcard());
          chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) replaceSample (c.getResult()); });
      }),
      copy ("Copy", "A second zone with the same sample, for example with another velocity range.", [this]
      {
          const auto* z = zone(); if (z == nullptr) return; auto next = std::make_shared<SampleSet> (*ui.proc.sampleSet()); next->builtin = {}; next->zones.push_back (*z); ui.proc.beginEdit(); ui.proc.setSampleSet (next); map.select ((int) next->zones.size() - 1);
      }),
      remove ("Remove", "Take this zone out.", [this]
      {
          const int i = map.selected(); if (zone() == nullptr) return; auto next = std::make_shared<SampleSet> (*ui.proc.sampleSet()); next->builtin = {}; next->zones.erase (next->zones.begin() + i); ui.proc.beginEdit(); ui.proc.setSampleSet (next->zones.empty() ? nullptr : next); map.select (juce::jmin (i, (int) next->zones.size() - 1));
      }),
      spread ("Spread over the keys", "Give every zone the keys around its root. Zones with the same root become velocity layers, in this order.", [this]
      {
          const auto now = ui.proc.sampleSet(); if (now == nullptr) return; auto next = std::make_shared<SampleSet> (*now); next->builtin = {}; samples::spread (next->zones); ui.proc.beginEdit(); ui.proc.setSampleSet (next); map.select (juce::jlimit (0, (int) next->zones.size() - 1, map.selected()));
      }),
      envelope (u, 3), envChoice (u, "smp_env", juce::StringArray { "Follow Env 1", "Own envelope" })
{
    auto whole = [] (float v) { return juce::String (juce::roundToInt (v)); }; auto note = [] (float v) { return noteName (juce::roundToInt (v)); };
    auto field_ = [this] (const char* l, const char* tip, float a, float b, float s, std::function<juce::String (float)> show, std::function<float (const juce::String&)> parse, std::function<void (Zone&, float)> put)
    {
        auto* f = fields.add (new Field (ui, l, tip, a, b, s, std::move (show), std::move (parse))); addAndMakeVisible (f); f->change = [this, put] (float v, bool fresh) { map.edit ([&] (Zone& z) { put (z, v); }, fresh); };
    };
    field_ ("Lowest key", "The lowest key that plays this zone.", 0, 127, 1, note, noteFrom, [] (Zone& z, float v) { z.lo = (int) v; z.hi = juce::jmax (z.hi, z.lo); });
    field_ ("Highest key", "The highest key that plays this zone.", 0, 127, 1, note, noteFrom, [] (Zone& z, float v) { z.hi = (int) v; z.lo = juce::jmin (z.lo, z.hi); });
    field_ ("Root key", "The key at which the sample plays at its own pitch.", 0, 127, 1, note, noteFrom, [] (Zone& z, float v) { z.root = (int) v; });
    field_ ("Tune", "Fine tuning of this zone, in cents.", -100, 100, 1, [] (float v) { return juce::String (juce::roundToInt (v)) + " ct"; }, {}, [] (Zone& z, float v) { z.tune = v; });
    field_ ("Lowest velocity", "The softest touch that plays this zone.", 1, 127, 1, whole, {}, [] (Zone& z, float v) { z.velLo = (int) v; z.velHi = juce::jmax (z.velHi, z.velLo); });
    field_ ("Highest velocity", "The hardest touch that plays this zone.", 1, 127, 1, whole, {}, [] (Zone& z, float v) { z.velHi = (int) v; z.velLo = juce::jmin (z.velLo, z.velHi); });
    field_ ("Gain", "Loudness of this zone.", -36, 18, 0.5f, [] (float v) { return juce::String (v, 1) + " dB"; }, {}, [] (Zone& z, float v) { z.gain = v; });
    field_ ("Pan", "Where this zone sits between left and right.", -1, 1, 0.02f, [] (float v) { return std::abs (v) < 0.01f ? juce::String ("Center") : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? " L" : " R"); }, [] (const juce::String& t) { const float v = std::abs (t.retainCharacters ("0123456789.").getFloatValue()) / 100; return t.containsIgnoreCase ("L") || t.contains ("-") ? -v : v; }, [] (Zone& z, float v) { z.pan = v; });
    own.setTooltip ("On: the markers on the waveform belong to this zone alone. Off: all zones share the sampler's start, end and loop."); own.setMouseClickGrabsKeyboardFocus (false);
    own.onClick = [this] { const bool on = own.getToggleState(); map.edit ([&] (Zone& z) { if (on && ! z.own) { z.start = ui.proc.value ("smp_start"); z.end = ui.proc.value ("smp_end"); z.loopA = ui.proc.value ("smp_loop_from"); z.loopB = ui.proc.value ("smp_loop_to"); } z.own = on; }); };
    pick.setTooltip ("The zone that is shown."); pick.onChange = [this] { map.select (pick.getSelectedId() - 1); };
    const std::pair<const char*, const char*> k[] = { { "level", "Level" }, { "pan", "Pan" }, { "oct", "Octave" }, { "semi", "Semi" }, { "fine", "Fine" }, { "track", "Key track" }, { "pos", "Position" }, { "xfade", "Crossfade" }, { "size", "Size" }, { "dens", "Density" }, { "spray", "Spray" }, { "speed", "Scan" }, { "jitter", "Timing" }, { "grain_pitch", "Pitch" }, { "grain_pan", "Pan" },
                                                { "uni", "Voices" }, { "detune", "Detune" }, { "spread", "Spread" }, { "blend", "Blend" }, { "uni_pos", "Position" }, { "uni_pitch", "Pitch" } };
    for (const auto& [id, n] : k) { knobs[id] = std::make_unique<Knob> (u, juce::String ("smp_") + id, n); addChildComponent (*knobs[id]); }
    for (auto* id : { "route", "layer", "tail", "window", "dir", "div" }) { choices_[id] = std::make_unique<Choice> (u, juce::String ("smp_") + id); addChildComponent (*choices_[id]); }
    for (const auto& [id, n] : { std::pair ("reverse", "Reverse"), std::pair ("pingpong", "Back and forth"), std::pair ("sync", "Sync"), std::pair ("let_go", "Stop when the key is let go") }) { toggles[id] = std::make_unique<Toggle> (u, juce::String ("smp_") + id, n); addChildComponent (*toggles[id]); }
    screen.chosen = [this] { return map.selected(); }; map.changed = [this] { sync(); };
    play.what = [this] { const auto* z = zone(); return z != nullptr ? std::pair (juce::jlimit (z->lo, z->hi, z->root), juce::jlimit ((float) z->velLo / 127, (float) z->velHi / 127, 0.8f)) : std::pair (60, 0.8f); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &menu, &play, &track, &map, &screen, &pick, &done, &presets, &add, &replace, &copy, &remove, &spread, &own }) addAndMakeVisible (c);
    for (const auto& [id, n] : { std::pair ("a", "A"), std::pair ("d", "D"), std::pair ("s", "S"), std::pair ("r", "R") }) addAndMakeVisible (faders.add (new Knob (u, juce::String ("smp_") + id, n, Knob::Fader)));
    addAndMakeVisible (envelope); addAndMakeVisible (envChoice);
    setWantsKeyboardFocus (true);
    if (const auto s = ui.proc.sampleSet(); s != nullptr) { int first = 0; for (int i = 0; i < (int) s->zones.size(); ++i) if (s->zones[(size_t) i].holds (60, 100)) { first = i; break; } map.select (first); } else map.select (-1);
}
const Zone* SampleEditor::zone() const { const auto s = ui.proc.sampleSet(); const int i = map.selected(); return s != nullptr && i >= 0 && i < (int) s->zones.size() ? &s->zones[(size_t) i] : nullptr; }
void SampleEditor::replaceSample (const juce::File& f)
{
    Zone fresh; if (const auto r = samples::read (f, fresh); r.failed()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Nothing was replaced", r.getErrorMessage()); return; }
    map.edit ([&] (Zone& z) { z.sample = fresh.sample; z.name = fresh.name; z.path = fresh.path; z.start = 0; z.end = 1; z.loopA = 0; z.loopB = 1; if (fresh.own) { z.own = true; z.loopA = fresh.loopA; z.loopB = fresh.loopB; z.start = fresh.start; z.end = fresh.end; } });
}
void SampleEditor::sync()
{
    set = ui.proc.sampleSet(); const auto* z = zone(); const bool on = z != nullptr; const int n = set != nullptr ? (int) set->zones.size() : 0; shownZone = map.selected();
    pick.clear (juce::dontSendNotification); for (int i = 0; i < n; ++i) pick.addItem (juce::String (i + 1) + "  " + set->zones[(size_t) i].name, i + 1); pick.setSelectedId (on ? shownZone + 1 : 0, juce::dontSendNotification); pick.setTextWhenNothingSelected (n > 0 ? "Choose a zone" : "No samples yet"); pick.setEnabled (n > 0);
    const float v[] = { on ? (float) z->lo : 0, on ? (float) z->hi : 0, on ? (float) z->root : 0, on ? z->tune : 0, on ? (float) z->velLo : 1, on ? (float) z->velHi : 1, on ? z->gain : 0, on ? z->pan : 0 };
    for (int i = 0; i < fields.size(); ++i) { fields[i]->setEnabled (on); fields[i]->set (v[i]); fields[i]->repaint(); }
    own.setEnabled (on); own.setToggleState (on && z->own, juce::dontSendNotification); for (auto* b : { &replace, &copy, &remove }) b->setEnabled (on); spread.setEnabled (n > 1);
    replace.setButtonText (on && z->sample == nullptr ? "Locate..." : "Replace...");
    size_t bytes = 0; std::set<const SampleData*> seen; if (set != nullptr) for (const auto& q : set->zones) if (q.sample != nullptr && seen.insert (q.sample.get()).second) bytes += (size_t) q.sample->frames * (size_t) q.sample->channels * 2;
    const int rule = ui.proc.prefs->embed.load(); summary = n == 0 ? juce::String() : juce::String (n) + (n == 1 ? " zone, " : " zones, ") + juce::String ((double) bytes / 1048576.0, 1) + " MB. " + (set->builtin.isNotEmpty() ? "Made by the synth, takes no project space." : rule == 2 || (rule == 0 && bytes > 40 * 1048576) ? "The project remembers where the files are." : "The project keeps a copy.");
    repaint();
}
void SampleEditor::arrange()
{
    const int m = juce::jlimit (0, 2, (int) ui.proc.value ("smp_mode")); shownMode = m; synced = ui.proc.value ("smp_sync") > 0.5f; for (auto& k : knobs) k.second->setVisible (false); for (auto& c : choices_) c.second->setVisible (false); for (auto& t : toggles) t.second->setVisible (false);
    const int kw = 53, kh = 64; auto place = [&] (int part, std::initializer_list<const char*> ids) { int x = (int) group[part].getX() + 5; for (auto* id : ids) { const juce::Rectangle<int> r (x, (int) group[part].getY() + 18, kw - 2, kh); if (synced && juce::String (id) == "dens") { choices_["div"]->setBounds (r.withSizeKeepingCentre (kw - 2, 18)); choices_["div"]->setVisible (true); } else { knobs[id]->setBounds (r); knobs[id]->setVisible (true); } x += kw; } };
    place (0, { "level", "pan", "oct", "semi", "fine", "track", "pos" }); place (2, { "uni", "detune", "spread", "blend", "uni_pos", "uni_pitch" });
    auto put = [] (juce::Component& c, juce::Rectangle<float> g, int x, int w) { c.setBounds ((int) g.getX() + x, (int) g.getBottom() - 23, w, 18); c.setVisible (true); };
    put (*choices_["route"], group[0], 60, 128); put (*choices_["layer"], group[0], 260, 94);
    if (m == smpGrains) { place (1, { "size", "dens", "spray", "speed", "jitter", "grain_pitch", "grain_pan" }); put (*choices_["window"], group[1], 46, 82); put (*choices_["dir"], group[1], 190, 82); put (*toggles["sync"], group[1], 288, 62); }
    if (m == smpOnce) { auto& t = *toggles["let_go"]; t.setBounds ((int) shaping.getX() + 634, (int) shaping.getBottom() - 25, 208, 18); t.setVisible (true); }
    if (m != smpGrains) { put (*toggles["reverse"], group[1], 8, 76); if (m == smpLoop) { place (1, { "xfade" }); put (*toggles["pingpong"], group[1], 88, 110); put (*choices_["tail"], group[1], 256, 98); } }
    repaint();
}
void SampleEditor::tick()
{
    if ((int) ui.proc.value ("smp_mode") != shownMode || (ui.proc.value ("smp_sync") > 0.5f) != synced) arrange();
    if (ui.proc.sampleSet() != set || map.selected() != shownZone) sync();
    if (const int mine = ui.proc.value ("smp_env") > 0.5f; mine != shownEnv) { shownEnv = mine; for (auto* f : faders) { f->dormant = mine == 0; motion::fade (*f, mine ? 1.0f : 0.35f); f->setEnabled (mine != 0); } motion::fade (*toggles["let_go"], mine ? 1.0f : 0.35f); repaint(); }
    const bool one = ui.proc.value ("smp_uni") < 1.5f; for (auto* id : { "detune", "spread", "blend", "uni_pos", "uni_pitch" }) if (auto& k = *knobs[id]; std::abs (k.getAlpha() - (one ? 0.45f : 1.0f)) > 0.01f) motion::fade (k, one ? 0.45f : 1.0f);
}
bool SampleEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && zone() != nullptr) { remove.onClick(); return true; }
    return false;
}
void SampleEditor::resized()
{
    const auto r = getLocalBounds().reduced (60, 26); done.setBounds (r.getRight() - 94, r.getY() + 15, 78, 24); auto in = r.withTrimmedTop (58).reduced (12, 0).withTrimmedBottom (12);
    auto top = in.removeFromTop (20); mode.setBounds (top.removeFromLeft (252)); top.removeFromLeft (10); menu.setBounds (top.removeFromLeft (230).reduced (0, 1)); top.removeFromLeft (10); play.setBounds (top.removeFromLeft (60)); top.removeFromLeft (4); presets.setBounds (top.removeFromLeft (74)); top.removeFromLeft (8); track.setBounds (top.removeFromLeft (112)); in.removeFromTop (8);
    auto bottom = in.removeFromBottom (110); in.removeFromBottom (8); const int gap = 6, w1 = 7 * 53 + 8, w3 = 6 * 53 + 8; group[0] = bottom.removeFromLeft (w1).toFloat(); bottom.removeFromLeft (gap); group[1] = bottom.removeFromLeft (w1).toFloat(); bottom.removeFromLeft (gap); group[2] = bottom.removeFromLeft (w3).toFloat();
    auto side = in.removeFromRight (232); in.removeFromRight (10); inspector = side.toFloat(); auto s = side.reduced (8, 0); s.removeFromTop (22); pick.setBounds (s.removeFromTop (20)); s.removeFromTop (6);
    for (int i = 0; i < fields.size(); i += 2) { auto row = s.removeFromTop (32); fields[i]->setBounds (row.removeFromLeft (105)); row.removeFromLeft (6); fields[i + 1]->setBounds (row); s.removeFromTop (6); }
    own.setBounds (s.removeFromTop (20)); s.removeFromTop (8); auto a = s.removeFromTop (22); add.setBounds (a.removeFromLeft (105)); a.removeFromLeft (6); replace.setBounds (a); s.removeFromTop (3); auto b = s.removeFromTop (22); copy.setBounds (b.removeFromLeft (105)); b.removeFromLeft (6); remove.setBounds (b); s.removeFromTop (3); spread.setBounds (s.removeFromTop (22));
    shaping = in.removeFromBottom (106).toFloat(); in.removeFromBottom (8);
    { auto e = shaping.toNearestInt().withTrimmedTop (18).reduced (4, 0).withTrimmedBottom (4); envelope.setBounds (e.removeFromLeft (438)); e.removeFromLeft (8); auto four = e.removeFromLeft (172); for (auto* f : faders) f->setBounds (four.removeFromLeft (43)); e.removeFromLeft (10); envChoice.setBounds (e.removeFromTop (20).withTrimmedRight (6)); }
    screen.setBounds (in.removeFromBottom (112)); in.removeFromBottom (8); map.setBounds (in); arrange();
}
void SampleEditor::paint (juce::Graphics& g)
{
    skin().dialog (g, getLocalBounds().toFloat().reduced (60, 26), "Sampler");
    drawText (g, summary, { (float) track.getRight() + 14, (float) presets.getY(), (float) inspector.getRight() - (float) track.getRight() - 14, 20 }, 10, label, juce::Justification::centredRight);
    window (g, inspector, "Zone"); window (g, shaping, "Volume envelope of the sampler"); well (g, juce::Rectangle<float> (shaping.getX() + 446, shaping.getY() + 18, 176, 84));
    g.setColour (shownEnv == 1 ? wellValue : label); g.setFont (text (10)); g.drawFittedText (shownEnv != 1 ? "It rises and falls with envelope 1 of the main page. A one-shot plays through at full level." : shownMode == smpOnce ? "Shapes every one-shot. The release fades out the end of the sample." : "The release begins when you let go of the key.", juce::Rectangle<float> (shaping.getX() + 634, shaping.getY() + 43, shaping.getWidth() - 640, 34).toNearestInt(), juce::Justification::topLeft, 3); const char* names[] = { "Playback", shownMode == smpGrains ? "Grains" : shownMode == smpLoop ? "Loop" : "One-shot", "Unison of the sampler" };
    for (int i = 0; i < 3; ++i) { window (g, group[i], names[i]); well (g, group[i].withTrimmedTop (17).withHeight (66).reduced (3, 0)); }
    auto tag = [&g] (const char* t, juce::Rectangle<float> r, float x, float w) { drawText (g, t, { r.getX() + x, r.getBottom() - 23, w, 18 }, 10, label, juce::Justification::centredRight); };
    tag ("Output", group[0], 4, 50); tag ("Overlaps", group[0], 192, 62);
    if (shownMode == smpGrains) { tag ("Shape", group[1], 4, 36); tag ("Plays", group[1], 138, 46); } else if (shownMode == smpLoop) tag ("Release", group[1], 202, 48);
    const auto text_ = group[1].withTrimmedTop (18).withHeight (64).reduced (12, 6); g.setColour (wellValue); g.setFont (text (10));
    if (shownMode == smpOnce) g.drawFittedText ("Each note plays the sample from start to end, however briefly you press the key. For hits, chops and loops that must run to the end.", text_.toNearestInt(), juce::Justification::centredLeft, 4);
    if (shownMode == smpLoop) g.drawFittedText ("The part between the two violet markers repeats while the key is held, and fades with the release of envelope 1.", text_.withTrimmedLeft (50).toNearestInt(), juce::Justification::centredLeft, 4);
    drawText (g, "Position and Pitch are random, different for every voice.", group[2].withTop (group[2].getBottom() - 23).withHeight (18).withTrimmedLeft (8), 10, label, juce::Justification::centredLeft);
}
} // namespace ht
