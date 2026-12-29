#include "SamplerPanel.h"
#include "Light.h"

namespace ht
{
using namespace theme;

juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }

// ----------------------------------------------------------------- Loading
static void freshPoints (Ui& ui)                          // start, end and loop belong to the recording that was there before
{
    for (auto* id : { "smp_start", "smp_loop_from", "smp_pos" }) ui.proc.setValue (id, 0);
    for (auto* id : { "smp_end", "smp_loop_to" }) ui.proc.setValue (id, 1);
    ui.proc.setValue ("smp_on", 1);
}
bool loadSamples (Ui& ui, const juce::StringArray& paths, bool add)
{
    auto next = std::make_shared<SampleSet>(); juce::StringArray problems; std::vector<Zone> fresh; const auto old = ui.proc.sampleSet(); add = add && old != nullptr && ! old->zones.empty();
    const auto r = samples::read (paths, fresh, problems);
    if (r.wasOk() && ! fresh.empty())
    {
        if (add) { next->zones = old->zones; next->name = old->name; }
        else { const juce::File first (paths[0]); next->name = fresh.size() == 1 ? fresh[0].name : first.isDirectory() ? first.getFileName() : first.hasFileExtension ("sfz") ? first.getFileNameWithoutExtension() : first.getParentDirectory().getFileName(); }
        next->zones.insert (next->zones.end(), fresh.begin(), fresh.end());
        ui.proc.beginEdit(); ui.proc.setSampleSet (next); if (add) ui.proc.setValue ("smp_on", 1); else freshPoints (ui);
    }
    if (r.failed() || problems.size() > 0)
    {
        auto text = r.failed() ? r.getErrorMessage() : juce::String ("Some of it could not be read:"); const int most = 6;
        if (r.wasOk() || problems.size() > 1) for (int i = 0; i < juce::jmin (most, problems.size()); ++i) text << "\n" << problems[i];
        if (problems.size() > most) text << "\nand " << (problems.size() - most) << " more";
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, r.failed() ? "Nothing was loaded" : "Loaded, with gaps", text);
    }
    return r.wasOk() && ! fresh.empty();
}
void useBuiltin (Ui& ui, const juce::String& name)
{
    auto set = name.isEmpty() ? nullptr : samples::builtin (name);
    ui.proc.beginEdit(); ui.proc.setSampleSet (set); if (set != nullptr) freshPoints (ui);
}
void chooseSamples (Ui& ui, std::unique_ptr<juce::FileChooser>& chooser, bool folder, bool add, std::function<void()> then)
{
    using F = juce::FileBrowserComponent; const juce::File last (ui.proc.settings().getValue ("sampleFolder"));
    chooser = std::make_unique<juce::FileChooser> (folder ? "Load a folder of samples" : "Load samples", last.isDirectory() ? last : juce::File::getSpecialLocation (juce::File::userMusicDirectory), folder ? juce::String() : samples::wildcard() + ";*.sfz");
    chooser->launchAsync (F::openMode | (folder ? (int) F::canSelectDirectories : (int) F::canSelectFiles | F::canSelectMultipleItems), [&ui, add, then] (const juce::FileChooser& c)
    {
        juce::StringArray paths; for (const auto& f : c.getResults()) paths.add (f.getFullPathName()); if (paths.isEmpty()) return;
        ui.proc.settings().setValue ("sampleFolder", juce::File (paths[0]).getParentDirectory().getFullPathName());
        if (loadSamples (ui, paths, add) && then) then();
    });
}

SampleMenu::SampleMenu (Ui& u) : MenuBox (u), Ticking (u)
{
    setTooltip ("The sample or instrument that plays. Load your own files here, or drop them on the waveform."); setTitle ("Sampler sound");
    setTextWhenNothingSelected ("Choose a sample"); onChange = [this] { pick(); }; tick();
}
void SampleMenu::showPopup()
{
    clear (juce::dontSendNotification); int id = 0;
    addSectionHeading ("Your samples"); addItem ("Load files...", 101); addItem ("Load a folder...", 102); addItem ("Saved instruments...", 103); if (ui.proc.sampleSet() != nullptr) addItem ("Remove", 104);
    addSectionHeading ("Made by the synth"); for (const auto& n : samples::builtins()) addItem (n, ++id);
    if (const auto s = ui.proc.sampleSet(); s != nullptr && s->builtin.isNotEmpty()) setSelectedId (samples::builtins().indexOf (s->builtin) + 1, juce::dontSendNotification);
    MenuBox::showPopup();
}
void SampleMenu::pick()
{
    const int id = getSelectedId(); shown = "?";
    if (id > 0 && id <= samples::builtins().size()) useBuiltin (ui, samples::builtins()[id - 1]);
    else if (id == 101 || id == 102) chooseSamples (ui, chooser, id == 102, false);
    else if (id == 103 && ui.openBrowser) ui.openBrowser (Kind::Sampler, {});
    else if (id == 104) useBuiltin (ui, {});
    tick();
}
void SampleMenu::tick()
{
    if (isPopupActive()) return;
    const auto s = ui.proc.sampleSet(); const auto name = s == nullptr ? juce::String() : s->builtin.isNotEmpty() ? s->builtin : s->name.isNotEmpty() ? s->name : juce::String ("Samples");
    if (name != shown || getText() != name) { shown = name; setText (name, juce::dontSendNotification); }
}

PlayButton::PlayButton (Ui& u) : TextButton ("Play"), ui (u)
{
    setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); setTooltip ("Hold to hear the sampler as part of the whole sound.");
}
void PlayButton::stop() { if (sounding >= 0) ui.proc.keyboard.noteOff (1, std::exchange (sounding, -1), 0); }
void PlayButton::buttonStateChanged()
{
    if (isDown() && sounding < 0) { const auto [note, vel] = what ? what() : std::pair (60, 0.8f); sounding = note; ui.proc.keyboard.noteOn (1, note, vel); }
    else if (! isDown()) stop();
}

// ---------------------------------------------------------------- Waveform
SampleDisplay::SampleDisplay (Ui& u, bool big) : Ticking (u), ui (u), large (big) { setTitle ("Sample"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

juce::String SampleDisplay::paramOf (Handle h) const { static const char* ids[] = { "smp_start", "smp_end", "smp_loop_from", "smp_loop_to", "smp_pos" }; return h == none ? juce::String() : juce::String (ids[h]); }
bool SampleDisplay::offers (Handle h) const { return h == position || h == start || h == end || ((h == loopFrom || h == loopTo) && mode() == smpLoop); }
float SampleDisplay::valueOf (Handle h) const
{
    const auto* z = current(); const bool own = z != nullptr && z->own;
    switch (h)
    {
        case start:    return own ? z->start : ui.proc.value ("smp_start");
        case end:      return own ? z->end   : ui.proc.value ("smp_end");
        case loopFrom: return own ? z->loopA : ui.proc.value ("smp_loop_from");
        case loopTo:   return own ? z->loopB : ui.proc.value ("smp_loop_to");
        case position: { const float a = juce::jmin (valueOf (start), valueOf (end)), b = juce::jmax (valueOf (start), valueOf (end)), p = ui.proc.value ("smp_pos"); return backwards() ? b - p * (b - a) : a + p * (b - a); }
        case none: default: return 0;
    }
}
juce::Point<int> SampleDisplay::placeOf (Handle h) const { return juce::Point<float> (juce::jlimit (plot().getX(), plot().getRight(), xOf (valueOf (h))), h == loopFrom || h == loopTo ? (float) getHeight() - 7 : h == position ? (float) getHeight() * 0.5f : 7.0f).roundToInt(); }

// The flags of start and end are at the top, those of the loop at the bottom. Close to one of the lines, the line itself will do.
SampleDisplay::Handle SampleDisplay::handleAt (juce::Point<float> p) const
{
    if (current() == nullptr || current()->sample == nullptr) return none;
    Handle best = none; float d = 9;
    for (auto h : { start, end, loopFrom, loopTo })
    {
        if (! offers (h)) continue;
        const bool low = h == loopFrom || h == loopTo; const float flag = low ? (float) getHeight() - p.y : p.y, away = std::abs (p.x - xOf (valueOf (h))) + (mode() == smpLoop && flag > (float) getHeight() * 0.5f ? 5.0f : 0.0f);
        if (away < d) { d = away; best = h; }
    }
    return best;
}
void SampleDisplay::move (Handle h, float v)
{
    v = juce::jlimit (0.0f, 1.0f, v); const float gap = 0.0005f;
    if (h == position)
    {
        const float a = juce::jmin (valueOf (start), valueOf (end)), b = juce::jmax (valueOf (start), valueOf (end)); if (b - a < 1.0e-5f) return;
        auto& p = *ui.proc.apvts.getParameter ("smp_pos"); p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, backwards() ? (b - v) / (b - a) : (v - a) / (b - a))); return;
    }
    if (h == start)    v = juce::jmin (v, valueOf (end) - gap);
    if (h == end)      v = juce::jmax (v, valueOf (start) + gap);
    if (h == loopFrom) v = juce::jmin (v, valueOf (loopTo) - gap);
    if (h == loopTo)   v = juce::jmax (v, valueOf (loopFrom) + gap);
    if (const auto* z = current(); z != nullptr && z->own)
    {
        if (! std::exchange (edited, true)) ui.proc.beginEdit();
        auto next = std::make_shared<SampleSet> (*set); next->builtin = {}; auto& q = next->zones[(size_t) zone]; (h == start ? q.start : h == end ? q.end : h == loopFrom ? q.loopA : q.loopB) = v;
        ui.proc.setSampleSet (next); set = next; still.invalidate(); repaint(); return;
    }
    auto& p = *ui.proc.apvts.getParameter (paramOf (h)); p.setValueNotifyingHost (p.convertTo0to1 (v));
}
void SampleDisplay::mouseDown (const juce::MouseEvent& e)
{
    held = none; if (e.getNumberOfClicks() < 2) woke = ! state.lit();
    if (woke) { if (! state.lit()) switchSource (ui, "smp_on", true); return; }

    if (current() == nullptr || current()->sample == nullptr) return;
    held = handleAt (e.position); if (held == none) held = position;
    edited = false; grip = held == position ? 0.0f : valueOf (held) - (float) atX (e.position.x);
    if (held == position || ! current()->own) ui.proc.apvts.getParameter (paramOf (held))->beginChangeGesture();
    mouseDrag (e);
}
void SampleDisplay::mouseDrag (const juce::MouseEvent& e) { if (held != none) { move (held, (float) atX (e.position.x) + grip); tick(); } }
void SampleDisplay::mouseUp (const juce::MouseEvent&)
{
    if (held != none && (held == position || current() == nullptr || ! current()->own)) ui.proc.apvts.getParameter (paramOf (held))->endChangeGesture();
    held = none; repaint();
}
void SampleDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto h = state.lit() ? handleAt (e.position) : none;
    setMouseCursor (h != none ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
    if (h != nearest) { nearest = h; repaint(); }
}
void SampleDisplay::mouseDoubleClick (const juce::MouseEvent&) { if (! large && state.lit() && ! woke && ui.openSampleEditor) ui.openSampleEditor(); }
void SampleDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! large || current() == nullptr) { Component::mouseWheelMove (e, w); return; }
    const double at = atX (e.position.x); double span = to - from;
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown()) from -= (double) (e.mods.isShiftDown() && std::abs (w.deltaX) < 1.0e-5f ? w.deltaY : w.deltaX) * span * 0.6;
    else { const double wider = juce::jlimit (0.002, 1.0, span * std::exp2 (-2.0 * (double) w.deltaY)); from = at - (at - from) * wider / span; span = wider; }
    from = juce::jlimit (0.0, 1 - span, from); to = from + span; still.invalidate(); repaint();
}
juce::String SampleDisplay::getTooltip()
{
    if (! state.lit()) return "The sampler is off. Click to switch it on, or drop audio files here.";
    if (current() == nullptr) return "Drop audio files, a folder or an .sfz instrument here, or choose a sample from the list above.";
    switch (held != none ? held : nearest)
    {
        case start: return "Where playback starts."; case end: return "Where it ends.";
        case loopFrom: return "Start of the part that repeats."; case loopTo: return "End of the part that repeats.";
        case position: case none: default: return mode() == smpGrains ? "Click or drag to choose where grains are taken from." : "Click or drag to choose where a note begins, between the start and end markers.";
    }
}

void SampleDisplay::tick()
{
    const auto was = state.what; const auto why = state.why; const auto& v = ui.proc.sampleView(); const auto now = ui.proc.sampleSet();
    if (state.follow (ui, 2)) { if (state.what != was || state.why != why) { still.invalidate(); repaint(); } else repaint (getWidth() - 8, 0, 8, getHeight()); }
    const int count = state.lit() && ui.proc.activeVoices() > 0 ? v.count.load() : 0, zones = now != nullptr ? (int) now->zones.size() : 0; int next = zone;
    if (chosen) next = chosen(); else if (count > 0 && v.zone.load() < zones) next = v.zone.load();
    else if (next < 0 || next >= zones || now != set) { next = zones > 0 ? 0 : -1; for (int i = 0; i < zones; ++i) if (now->zones[(size_t) i].holds (60, 100)) { next = i; break; } }
    std::vector<float> all; for (auto* id : { "smp_start", "smp_end", "smp_loop_from", "smp_loop_to", "smp_pos", "smp_mode", "smp_xfade", "smp_reverse", "smp_pingpong", "smp_spray" }) all.push_back (ui.proc.value (id));
    if (now != set || next != zone) { if (next != zone || now == nullptr) { from = 0; to = 1; } set = now; zone = next; last.clear(); }
    if (all != last) { last = std::move (all); still.invalidate(); repaint(); }
    if (count > 0 || heads > 0) repaint();
    heads = count;
}

void SampleDisplay::paintStill (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(), q = plot(); const bool lit = state.lit(); const auto* z = current(); const float mid = std::floor (q.getCentreY()), half = q.getHeight() * 0.5f - 1;
    if (lit) lcd (g, r); else { g.setColour (juce::Colour (0xff030407)); g.fillRect (r); bevel (g, r, false, 2); }
    if (z == nullptr || z->sample == nullptr)
    {
        if (! lit) return;
        g.setColour (volt.withAlpha (0.45f)); g.fillRect (r.getX() + 2, mid, r.getWidth() - 4, 1.0f); glass (g, r);
        drawText (g, z != nullptr ? "The file for this zone is missing: " + z->name : juce::String ("Drop samples here"), r.withTrimmedBottom (z != nullptr ? 0 : 8), z != nullptr ? 10 : 20, z != nullptr ? notice : read, juce::Justification::centred, true);
        if (z == nullptr) drawText (g, "Files, a folder or an .sfz instrument. Several at once spread over the keys.", r.withTrimmedTop (r.getHeight() * 0.5f + 8).withHeight (12), 10, faint);
        return;
    }
    const auto& s = *z->sample; const int m = mode(), w = (int) q.getWidth(); const float a = juce::jmin (valueOf (start), valueOf (end)), b = juce::jmax (valueOf (start), valueOf (end)), la = juce::jlimit (a, b, valueOf (loopFrom)), lb = juce::jlimit (a, b, valueOf (loopTo));
    const auto wave = juce::Colour (0xff66a6ff), loopTint = violet; auto X = [&] (float at) { return juce::jlimit (q.getX(), q.getRight(), xOf (at)); };
    if (lit && m == smpLoop) { g.setColour (loopTint.withAlpha (0.17f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (X (la), r.getY() + 2, X (lb), r.getBottom() - 2)); }
    const double perPixel = (to - from) * s.frames / w; const bool exact = (to - from) * SampleData::kPeaks < w * 1.5; const float* d = s.data (0, 0);
    for (int i = 0; i < w; ++i)
    {
        const double at0 = from + (to - from) * i / w, at1 = from + (to - from) * (i + 1) / w; float lo = 1, hi = -1;
        if (exact) { const int i0 = juce::jlimit (0, s.frames - 1, (int) (at0 * s.frames)), i1 = juce::jlimit (i0, s.frames - 1, (int) (at1 * s.frames) + 1), step = juce::jmax (1, (int) (perPixel / 96)); for (int k = i0; k <= i1; k += step) { lo = juce::jmin (lo, d[k]); hi = juce::jmax (hi, d[k]); } }
        else { const int p0 = juce::jlimit (0, SampleData::kPeaks - 1, (int) (at0 * SampleData::kPeaks)), p1 = juce::jlimit (p0, SampleData::kPeaks - 1, (int) (at1 * SampleData::kPeaks)); for (int k = p0; k <= p1; ++k) { lo = juce::jmin (lo, s.peaks[(size_t) k].first); hi = juce::jmax (hi, s.peaks[(size_t) k].second); } }
        lo = juce::jlimit (-1.0f, 1.0f, lo); hi = juce::jlimit (-1.0f, 1.0f, hi); const float at = (float) at0; const bool inside = at >= a && at <= b, looped = m == smpLoop && at >= la && at <= lb;
        const float x = q.getX() + (float) i, top = mid - hi * half, bottom = mid - lo * half;
        g.setColour (! lit ? juce::Colour (0xff2a3244) : ! inside ? cobaltLo.withAlpha (0.75f) : looped ? wave.interpolatedWith (loopTint, 0.55f) : wave.withMultipliedBrightness (0.85f));
        g.fillRect (x, top, 1.0f, juce::jmax (1.0f, bottom - top));
        if (lit && inside && bottom - top > 5) { g.setColour (juce::Colours::white.withAlpha (0.28f)); g.fillRect (x, mid - (hi * 0.45f) * half, 1.0f, juce::jmax (1.0f, (hi - lo) * 0.45f * half)); }
    }
    if (! lit) return;
    if (m == smpLoop)
    {
        const float x = ui.proc.value ("smp_xfade"), len = 0.5f * x * x * (lb - la); const bool pingpong = ui.proc.value ("smp_pingpong") > 0.5f;
        if (len > 0.0005f && ! pingpong) { juce::Path p; const float y0 = r.getY() + 14, y1 = r.getBottom() - 3; p.startNewSubPath (X (lb - len), y0); p.lineTo (X (lb), y1); p.startNewSubPath (X (lb - len), y1); p.lineTo (X (lb), y0); g.setColour (hot.withAlpha (0.75f)); g.strokePath (p, juce::PathStrokeType (1.2f)); }
        g.setColour (loopTint); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (X (la), r.getBottom() - 4, X (lb), r.getBottom() - 2));
        for (auto h : { loopFrom, loopTo })
        {
            const float at = h == loopFrom ? la : lb; if (at < from - 1.0e-6 || at > to + 1.0e-6) continue;
            const float px = std::round (X (at)); g.setColour (loopTint); g.fillRect (px - 0.5f, r.getY() + 2, 1.0f, r.getHeight() - 4); juce::Path f; const float dir = h == loopFrom ? 8.0f : -8.0f; f.addTriangle (px, r.getBottom() - 12, px, r.getBottom() - 2, px + dir, r.getBottom() - 2); g.fillPath (f);
        }
        if (pingpong) drawText (g, "Back and forth", { X (la), r.getBottom() - 15, X (lb) - X (la), 10 }, 10, loopTint, juce::Justification::centred, true);
    }
    if (m == smpGrains) { const float spray = ui.proc.value ("smp_spray"), wide = spray * spray * (b - a) * 0.5f, c = valueOf (position); g.setColour (volt.withAlpha (0.20f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (X (juce::jmax (a, c - wide)), r.getY() + 2, X (juce::jmin (b, c + wide)), r.getBottom() - 2)); }
    for (auto h : { start, end })
    {
        const float at = h == start ? a : b; if (at < from - 1.0e-6 || at > to + 1.0e-6) continue;
        const float px = std::round (X (at)); g.setColour (ice); g.fillRect (px - 0.5f, r.getY() + 2, 1.0f, r.getHeight() - 4); juce::Path f; const float dir = h == start ? 8.0f : -8.0f; f.addTriangle (px, r.getY() + 2, px, r.getY() + 12, px + dir, r.getY() + 2); g.fillPath (f);
    }
    if (const float p = valueOf (position); m == smpGrains || ui.proc.value ("smp_pos") > 0.0005f) if (p >= from && p <= to) { const float px = std::round (X (p)); g.setColour (hot); for (float y = r.getY() + 3; y < r.getBottom() - 3; y += 4) g.fillRect (px - 0.5f, y, 1.5f, 2.0f); }
    juce::String text = z->name; if (set->zones.size() > 1) text << "  " << noteName (z->lo) << (z->hi != z->lo ? " to " + noteName (z->hi) : juce::String()) << "  (" << (int) set->zones.size() << " zones)";
    const auto line = [&] (const juce::String& t, juce::Justification j) { g.setColour (screen.withAlpha (0.75f)); const float tw = textWidth (t, 10) + 4; const auto box = r.reduced (14, 3).withHeight (11); g.fillRect (j == juce::Justification::topRight ? box.withTrimmedLeft (box.getWidth() - tw - 4).translated (-4, 0) : box.withWidth (juce::jmin (tw, box.getWidth()))); drawText (g, t, j == juce::Justification::topRight ? box.withTrimmedRight (6) : box.withTrimmedLeft (2), 10, read, j); };
    line (text, juce::Justification::topLeft); line (juce::String (s.frames / s.rate, 2) + " s", juce::Justification::topRight);
    glass (g, r);
}
void SampleDisplay::paint (juce::Graphics& g)
{
    still.draw (g, *this, [this] (juce::Graphics& b) { paintStill (b); });
    const auto r = getLocalBounds().toFloat(), q = plot(); const auto& v = ui.proc.sampleView();
    if (heads > 0 && current() != nullptr && (! chosen || v.zone.load() == zone))
    {
        const bool grains = mode() == smpGrains; const float mid = q.getCentreY();
        if (grains) { const float px = xOf (v.scan.load()); if (q.contains (px, mid)) { g.setColour (juce::Colours::white.withAlpha (0.85f)); g.fillRect (px - 0.5f, r.getY() + 2, 1.0f, r.getHeight() - 4); } }
        for (int i = 0; i < juce::jmin (heads, SampleView::kHeads); ++i)
        {
            const float px = xOf (v.place[(size_t) i].load()), l = juce::jlimit (0.0f, 1.0f, v.light[(size_t) i].load()); if (px < q.getX() - 1 || px > q.getRight() + 1) continue;
            if (grains) { const float h = (0.15f + 0.85f * l) * q.getHeight() * 0.42f; g.setColour (ice.withAlpha (0.25f + 0.65f * l)); g.fillRect (px - 1, mid - h, 2.0f, 2 * h); g.setColour (juce::Colours::white.withAlpha (l)); g.fillRect (px - 1.5f, mid - 1.5f, 3.0f, 3.0f); }
            else { g.setGradientFill ({ hot.withAlpha (0.0f), px - 16, 0, hot.withAlpha (0.32f), px, 0, false }); if (! backwards()) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmax (r.getX() + 2, px - 16), r.getY() + 2, px, r.getBottom() - 2)); g.setColour (juce::Colours::white); g.fillRect (px - 0.75f, r.getY() + 2, 1.5f, r.getHeight() - 4); }
        }
    }
    if (const auto h = held != none ? held : nearest; h != none && h != position && state.lit() && current() != nullptr)
    {
        const float px = xOf (valueOf (h)); const auto c = h == loopFrom || h == loopTo ? violet : ice; g.setColour (c.withAlpha (0.35f)); g.fillRect (px - 3, r.getY() + 2, 6.0f, r.getHeight() - 4); g.setColour (juce::Colours::white); g.fillRect (px - 1, r.getY() + 2, 2.0f, r.getHeight() - 4);
        if (const auto* z = current(); z->sample != nullptr) { const float tw = 52, x = juce::jlimit (r.getX() + 2, r.getRight() - tw - 10, px + 6); const juce::Rectangle<float> tag (x, r.getCentreY() - 6, tw, 12); g.setColour (juce::Colours::black); g.fillRect (tag); drawText (g, juce::String (valueOf (h) * (float) z->sample->frames / (float) z->sample->rate, 3) + " s", tag, 10, juce::Colours::white, juce::Justification::centred, true); }
    }
    state.paint (g, r);
    if (dropping > 0) { g.setColour (cobalt.withAlpha (0.85f)); g.fillRect (r.reduced (2)); drawText (g, large ? "Drop to add" : dropping > 1 ? "Drop to spread " + juce::String (dropping) + " files over the keys" : juce::String ("Drop to load"), r, large ? 20 : 10, onAccent, juce::Justification::centred, true); }
}

// ------------------------------------------------------------------- Panel
namespace
{
    struct Item { const char* id; const char* name; };
    constexpr Item kAll[] = { { "level", "Level" }, { "pan", "Pan" }, { "oct", "Octave" }, { "semi", "Semi" }, { "fine", "Fine" }, { "pos", "Position" }, { "xfade", "X-fade" }, { "size", "Size" }, { "dens", "Density" }, { "spray", "Spray" }, { "uni", "Unison" }, { "detune", "Detune" }, { "spread", "Spread" } };
    constexpr const char* kShown[3][9] = { { "level", "pan", "oct", "semi", "fine", "pos", "uni", "detune", "spread" }, { "level", "pan", "semi", "fine", "pos", "xfade", "uni", "detune", "spread" }, { "level", "semi", "pos", "size", "dens", "spray", "uni", "detune", "spread" } };
}
SamplerPanel::SamplerPanel (Ui& u)
    : Ticking (u), ui (u), on (u, "smp_on", "Sampler"), mode (u, "smp_mode", juce::StringArray { "One-shot", "Hold loop", "Granular" }), menu (u), play (u),
      presets ("Presets", "Sampler presets: the samples and every setting here.", [this] { if (ui.openBrowser) ui.openBrowser (Kind::Sampler, {}); }),
      edit ("Edit", "Open the full sampler: key and velocity zones, the large waveform, and every control.", [this] { if (ui.openSampleEditor) ui.openSampleEditor(); }),
      track (u), way (u, "smp_out", "The sampler", false), screen (u, false), division (u, "smp_div")
{
    on.getProperties().set ("power", true);
    for (auto* c : std::initializer_list<juce::Component*> { &on, &mode, &menu, &play, &presets, &edit, &track, &way, &screen }) addAndMakeVisible (c);
    addChildComponent (division);
    for (const auto& k : kAll) { auto& knob = knobs[k.id]; knob = std::make_unique<Knob> (u, "smp_" + juce::String (k.id), k.name); addChildComponent (*knob); }
    setMouseClickGrabsKeyboardFocus (false);
}
void SamplerPanel::resized()
{
    backdrop.invalidate(); const int w = getWidth();
    on.setBounds (5, 2, 104, 15); edit.setBounds (w - 46, 3, 42, 13); presets.setBounds (w - 108, 3, 60, 13); play.setBounds (w - 152, 3, 42, 13); way.setBounds (w - 234, 3, 80, 13);
    mode.setBounds (6, 19, 184, 18); menu.setBounds (193, 19, 124, 18); track.setBounds (320, 19, w - 326, 18); screen.setBounds (6, 40, w - 12, 50);
    arrange();
}
void SamplerPanel::arrange()
{
    const int m = juce::jlimit (0, 2, (int) ui.proc.value ("smp_mode")); shownMode = m; synced = ui.proc.value ("smp_sync") > 0.5f;
    for (auto& k : knobs) k.second->setVisible (false);
    division.setVisible (false);
    for (int i = 0; i < 9; ++i)
    {
        auto& k = *knobs[kShown[m][i]]; const juce::Rectangle<int> r (7 + i * 47 + (i > 5 ? 6 : 0), 95, 46, 62); k.setBounds (r); const bool menuInstead = synced && k.id == "smp_dens";
        k.setVisible (! menuInstead); if (menuInstead) { division.setBounds (r.withSizeKeepingCentre (46, 18)); division.setVisible (true); }
    }
    repaint();
}
void SamplerPanel::tick()
{
    if (! isShowing()) return;
    if ((int) ui.proc.value ("smp_mode") != shownMode || (ui.proc.value ("smp_sync") > 0.5f) != synced) arrange();
    lit = ui.proc.value ("smp_on") > 0.5f; const bool one = ui.proc.value ("smp_uni") < 1.5f;
    for (auto& [id, k] : knobs)
    {
        const float a = ! lit ? 0.30f : one && (id == "detune" || id == "spread") ? 0.5f : 1.0f;
        if (k->dormant == lit) { k->dormant = ! lit; k->repaint(); }
        if (std::abs (k->getAlpha() - a) > 0.01f) motion::fade (*k, a);
    }
    for (juce::Component* c : { (juce::Component*) &mode, (juce::Component*) &menu, (juce::Component*) &track, (juce::Component*) &way, (juce::Component*) &division }) if (const float a = lit ? 1.0f : 0.45f; std::abs (c->getAlpha() - a) > 0.01f) motion::fade (*c, a);
    lights.aim (0, lit ? 0.0f : 1.0f, motion::kLampOff, motion::kLampOn);
}
void SamplerPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    backdrop.draw (g, *this, [&] (juce::Graphics& b)
    {
        window (b, r, {}, kTitle, 112); titleSlot (b, { r.getRight() - 237, 3, 234, 13 });
        well (b, { 4, 93, 290, 67 }); well (b, { 296, 93, 144, 67 });
    });
    skin().asleep (g, r, lights.aim (0, lit ? 0.0f : 1.0f, motion::kLampOff, motion::kLampOn));
}
} // namespace ht
