#include "SeqPage.h"
#include "Light.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

static juce::File writePattern (Ui& ui, const juce::File& target)
{
    const auto file = Sequencer::exportMidi (ui.proc.currentPatch(), ui.proc.pattern, ui.proc.lastHeldNotes(), ui.proc.hostBpm());
    target.deleteFile();
    juce::FileOutputStream out (target);
    return out.openedOk() && file.writeTo (out) ? target : juce::File();
}

int soundingNote (const Processor& p, int semitone)
{
    return quantiseToScale (juce::jlimit (0, 127, p.lastHeldNotes()[0] + (int) p.value ("seq_trans") + semitone), (int) p.value ("seq_key"), (int) p.value ("seq_scale"));
}

// -------------------------------------------------------------------- Grid
StepGrid::StepGrid (Ui& u) : Ticking (u), ui (u) { addAndMakeVisible (roll); roll.setTitle ("Pitch range"); }

juce::Rectangle<float> StepGrid::lane (int l) const
{
    static constexpr float y[]      = { 0, 22, 263, 319, 365, 407, 445 };
    static constexpr float height[] = { 18, kRowsShown * kRowHeight, 50, 40, 36, 32, 46 };
    return { (float) kLabel, y[l], (float) (getWidth() - kLabel - kBar - 4), height[l] };
}
juce::Rectangle<float> StepGrid::cell (int l, int s) const
{
    const auto r = lane (l);
    const float w = r.getWidth() / view;
    return { r.getX() + ((float) s - from) * w, r.getY(), w, r.getHeight() };
}
int StepGrid::stepAt (float x) const { return juce::jlimit (0, columns - 1, (int) std::floor (timeAt (x))); }

// ------ Zoom
void StepGrid::aim (float newView, float newFrom, bool atOnce)
{
    viewTo = juce::jlimit (juce::jmin (kClosest, (float) columns), (float) columns, newView); fromTo = juce::jlimit (0.0f, (float) columns - viewTo, newFrom);
    if (atOnce || motion::reduced()) { view = viewTo; from = fromTo; repaint(); return; }
    glide (16); motion_.go();                             // the first part of the way is in the very next frame
}
bool StepGrid::glide (float ms)
{
    // Both move by the same share of what is left, so the step under the mouse stays under it all the way
    const float k = 1 - std::exp (-3.0f * ms / 110); view += (viewTo - view) * k; from += (fromTo - from) * k;
    const bool there = std::abs (viewTo - view) < 0.002f * view && std::abs (fromTo - from) < 0.002f * view; if (there) { view = viewTo; from = fromTo; }
    repaint(); return ! there;
}
void StepGrid::zoom (float factor, float x)
{
    const auto r = lane (laneOn); const float at = juce::jlimit (0.0f, (float) columns, timeAt (x)), share = juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth());
    const float v = juce::jlimit (juce::jmin (kClosest, (float) columns), (float) columns, viewTo / factor); if (! juce::approximatelyEqual (v, viewTo)) aim (v, at - share * v, false);
}
void StepGrid::pan (float steps) { if (viewTo < (float) columns) aim (viewTo, fromTo + steps, false); }
void StepGrid::follow (juce::Point<float> p)
{
    if (view >= (float) columns) return;
    const auto r = lane (laneOn); const float over = p.x > r.getRight() ? p.x - r.getRight() : p.x < r.getX() ? p.x - r.getX() : 0.0f;
    if (std::abs (over) > 0) aim (view, from + juce::jlimit (-0.5f, 0.5f, over / r.getWidth() * view), true);
}
juce::Rectangle<float> StepGrid::strip() const { if (view >= (float) columns - 0.01f) return {}; const auto r = lane (laneNote); return { r.getX(), r.getBottom() + 2, r.getWidth(), 4 }; }
void StepGrid::resized() { const auto r = lane (laneNote); roll.setBounds ((int) r.getRight() + 5, (int) r.getY() - 2, kBar, (int) r.getHeight() + 4); scrollTo (top); }
void StepGrid::scrollTo (int highest)
{
    top = juce::jlimit (kNoteLow + kRowsShown - 1, kNoteHigh, highest); roll.set (kNoteRows, kRowsShown, kNoteHigh - top); repaint();
}
void StepGrid::showNotes()
{
    int lo = 99, hi = -99; for (int s = 0; s < steps; ++s) if (ui.proc.pattern.get (laneOn, s) > 0.5f) { const int n = (int) ui.proc.pattern.get (laneNote, s); lo = juce::jmin (lo, n); hi = juce::jmax (hi, n); }
    if (lo > hi) { scrollTo (13); return; }
    if (lo >= -12 && hi <= 13) scrollTo (13); else if (hi > top || lo < top - kRowsShown + 1) scrollTo (hi - lo >= kRowsShown ? hi + 1 : (lo + hi + kRowsShown) / 2);
}
juce::Rectangle<float> StepGrid::plaque() const { return juce::Rectangle<float> (250, 46).withCentre (lane (laneNote).getCentre()); }

// Notes that reach over the steps after them end where the same pitch is played again, as they do in the sound.
juce::Rectangle<float> StepGrid::noteBounds (int s) const
{
    const auto& pat = ui.proc.pattern; if (s < 0 || s >= columns || pat.get (laneOn, s) < 0.5f) return {};
    const auto notes = lane (laneNote), c = cell (laneNote, s); const float v = pat.get (laneNote, s), y = notes.getY() + ((float) top - v) * kRowHeight; float len = pat.get (laneGate, s);
    for (int k = s + 1; k < columns && (float) (k - s) < len; ++k) if (pat.get (laneOn, k) > 0.5f && juce::approximatelyEqual (pat.get (laneNote, k), v)) len = (float) (k - s);
    const float right = juce::jmin (cell (laneNote, columns - 1).getRight() - 1, c.getX() + c.getWidth() * len - 1); return juce::Rectangle<float>::leftTopRightBottom (c.getX() + 2, y + 0.8f, juce::jmax (c.getX() + juce::jmax (5.0f, c.getWidth() * 0.2f), right), y + kRowHeight - 0.8f);
}
juce::Point<float> StepGrid::placeOf (int s, int semitone) const { const auto c = cell (laneNote, s); return { c.getCentreX(), c.getY() + ((float) (top - semitone) + 0.5f) * kRowHeight }; }
int StepGrid::noteAt (juce::Point<float> p, bool* atEnd) const
{
    if (! lane (laneNote).contains (p) || mode == Sequencer::Arp) return -1;
    for (int s = columns; --s >= 0;)                       // the later note lies on top
        if (const auto b = noteBounds (s); ! b.isEmpty() && b.expanded (0, 1).withTrimmedRight (-3).contains (p))
        {
            if (atEnd != nullptr) *atEnd = p.x > b.getRight() - juce::jmin (6.0f, b.getWidth() * 0.4f);
            return s;
        }
    return -1;
}

void StepGrid::tick()
{
    const int st = (int) ui.proc.value ("seq_steps"), m = (int) ui.proc.value ("seq_mode"), pl = ui.proc.currentStep(), ro = ui.proc.lastHeldNotes()[0] + (int) ui.proc.value ("seq_trans");
    const auto v = ui.proc.pattern.values();
    if (st != steps || m != mode || pl != playing || v != shown || ro != root)
    {
        // Only a pattern that was loaded brings its own view. An edit, undo and redo leave the zoom and both scroll positions as they are
        const bool another = hold == Hold::nothing && ui.proc.patternLoads != loads; loads = ui.proc.patternLoads; steps = st; mode = m; playing = pl; shown = v; root = ro; const int had = columns; columns = st <= 16 ? 16 : st <= 32 ? 32 : 64;
        if (columns != had) aim (viewTo >= (float) had - 0.01f ? (float) columns : viewTo, fromTo, true);      // all of it stays all of it
        if (another) showNotes(); if (mode == Sequencer::Off) letGo(); repaint();
    }
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto& pat = ui.proc.pattern; const bool off = mode == Sequencer::Off;
    // Switched off it looks like an oscillator that is off: dark screens, and the notes as grey outlines
    const auto grey = [off] (juce::Colour c) { return off ? juce::Colour (0xff4a556e).withAlpha (c.getFloatAlpha()) : c; };
    for (int l = 0; l < kNumLanes; ++l)
    {
        const auto r = lane (l);
        if (off) { g.setColour (juce::Colour (0xff030407)); g.fillRect (r.expanded (2)); bevel (g, r.expanded (2), false, 2); } else lcd (g, r.expanded (2));
        const bool unused = off || (l == laneNote && mode == Sequencer::Arp);
        if (l != laneNote) drawText (g, laneInfo (l).name, r.withX (0).withWidth ((float) kLabel - 8), 10, unused ? dim.withAlpha (0.6f) : hoverLane == l ? ink : label, juce::Justification::centredRight);
    }
    const auto notes = lane (laneNote);
    const float rowH = kRowHeight;
    const int scale = (int) ui.proc.value ("seq_scale"), key = (int) ui.proc.value ("seq_key");
    const int over = hoverLane == laneNote ? noteFor (getMouseXYRelative().toFloat().y) : 999;
    g.setColour (juce::Colours::black); g.fillRect (4.0f, notes.getY() - 2, 50.0f, notes.getHeight() + 4);
    for (int k = 0; k < kRowsShown; ++k)
    {
        const int n = top - k, midi = root + n; const auto row = notes.withY (notes.getY() + (float) k * rowH).withHeight (rowH);
        if (n == 0) { g.setColour (grey (ice).withAlpha (0.20f)); g.fillRect (row.reduced (0, 0.5f)); }
        else if (midi % 12 == 0) { g.setColour (grey (ice).withAlpha (0.08f)); g.fillRect (row.reduced (0, 0.5f)); }
        else if (scale > 0 && quantiseToScale (midi, key, scale) != midi) { g.setColour (shade.withAlpha (0.35f)); g.fillRect (row); }
        g.setColour (grey (volt).withAlpha (0.20f)); g.fillRect (row.withHeight (1));
        // The keys these rows are, with the key that is held as the middle
        const bool black = juce::MidiMessage::isMidiNoteBlack (((midi % 12) + 12) % 12), there = midi >= 0 && midi < 128; const juce::Rectangle<float> keyArea (5, row.getY(), 48, rowH);
        auto c = ! there ? juce::Colour (0xff101624) : black ? juce::Colour (0xff1b2234) : juce::Colour (0xffa9b5ca); if (off) c = c.withMultipliedBrightness (0.45f); if (n == over && ! off) c = volt; else if (n == 0 && ! off) c = ice;
        g.setColour (c); g.fillRect (keyArea.withTrimmedRight (black ? 16.0f : 0.0f).withTrimmedBottom (1));
    }
    for (int k = 0; k < kRowsShown; ++k)
        if (const int n = top - k, midi = root + n; (midi % 12 == 0 && std::abs (n) > 1) || n == 0 || n == over) if (midi >= 0 && midi < 128)
            drawText (g, juce::MidiMessage::getMidiNoteName (midi, true, true, 4), { 26, notes.getY() + (float) k * rowH - 1, 26, rowH + 1 }, 10, n == over && ! off ? juce::Colours::white : juce::Colours::black, juce::Justification::centredRight, true);

    const auto clip = g.getClipBounds().toFloat();
    {
    const juce::Graphics::ScopedSaveState window_ (g); g.reduceClipRegion (juce::Rectangle<float>::leftTopRightBottom (notes.getX(), 0, notes.getRight(), (float) getHeight()).toNearestInt());
    for (int s = 0; s < columns; ++s)
    {
        const bool inside = s < steps, on = pat.get (laneOn, s) > 0.5f, now = s == playing;
        const float lamp = lights.aim (s, on ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), head = lights.aim (100 + s, now ? 1.0f : 0.0f, 1, motion::kTrail);      // the playhead leaves a short glow behind
        if (const auto c = cell (0, s); c.getX() > clip.getRight() + 60 || c.getRight() < clip.getX() - 60) continue;
        const float fade = ! inside ? 0.18f : juce::jmap (lamp, 0.32f, 1.0f);
        for (int l = 0; l < kNumLanes; ++l)
        {
            const auto c = cell (l, s);
            if (s % 4 == 0 && s > 0) { g.setColour (grey (volt).withAlpha (0.75f)); g.fillRect (c.withWidth (1.0f)); }
            else if (s > 0) { g.setColour (ice.withAlpha (0.09f)); g.fillRect (c.withWidth (0.7f)); }
            if (head > 0) { g.setColour (volt.withAlpha (0.35f * head)); g.fillRect (c); }
            const auto q = c.reduced (juce::jmin (5.0f, c.getWidth() * 0.14f), 3);
            const float v = pat.get (l, s);
            const auto col = grey (volt.interpolatedWith (ice, 0.15f).interpolatedWith (hot, on ? head : 0.0f)).withMultipliedAlpha (fade); const auto bright = grey (hot);
            switch (l)
            {
                case laneOn:
                    led (g, juce::Rectangle<float> (9, 9).withCentre ({ q.getX() + 5, q.getCentreY() }), grey (volt.interpolatedWith (hot, head)), inside ? lamp * (off ? 0.45f : 1.0f) : 0.0f);
                    if (c.getWidth() > 36) drawText (g, juce::String (s + 1).paddedLeft ('0', 2), q.withTrimmedLeft (14), 10, grey (read).withMultipliedAlpha (inside ? 1.0f : 0.35f), juce::Justification::centredLeft);
                    break;
                case laneNote: break;                      // drawn after the grid, because notes reach over several steps
                case laneRatchet:
                    for (int k = 0; k < (int) v; ++k)
                    {
                        const float w = q.getWidth() / v;
                        g.setColour (v > 1 ? col : col.withMultipliedAlpha (0.45f)); g.fillRect (juce::Rectangle<float> (q.getX() + (float) k * w, q.getY() + 4, juce::jmax (1.0f, w - 1.5f), q.getHeight() - 8));
                    }
                    break;
                case laneMod:
                    g.setColour (ice.withAlpha (0.2f)); g.fillRect (q.getX(), q.getCentreY() - 0.4f, q.getWidth(), 0.8f);
                    g.setColour (grey (violet).withMultipliedAlpha (fade));
                    g.fillRect (v >= 0 ? juce::Rectangle<float> (q.getX(), q.getCentreY() - v * q.getHeight() * 0.5f, q.getWidth(), juce::jmax (1.5f, v * q.getHeight() * 0.5f))
                                       : juce::Rectangle<float> (q.getX(), q.getCentreY(), q.getWidth(), -v * q.getHeight() * 0.5f));
                    break;
                default:
                {
                    const float part = juce::jmin (1.0f, v), h = juce::jmax (1.5f, part * q.getHeight());
                    g.setColour (col.withMultipliedAlpha (0.25f + 0.75f * part)); for (float y = 0; y < h; y += 3) g.fillRect (q.getX(), q.getBottom() - y - 2, q.getWidth(), 2.0f);
                    g.setColour (bright.withMultipliedAlpha (fade)); g.fillRect (q.getX(), std::floor (q.getBottom() - h), q.getWidth(), 1.0f);
                    if (l == laneGate && v > 1.001f && c.getWidth() > 20) drawText (g, juce::String (v, v < 10 && std::abs (v - std::round (v)) > 0.05f ? 1 : 0) + "x", q, 10, juce::Colours::black, juce::Justification::centred, true);
                }
            }
        }
    }
    }
    if (const auto bar = strip(); ! bar.isEmpty())
    {
        g.setColour (juce::Colours::black); g.fillRect (bar); const bool near_ = panning || bar.expanded (0, 2).contains (getMouseXYRelative().toFloat());
        g.setColour (off ? steel : near_ ? ice : volt); g.fillRect (bar.withX (bar.getX() + bar.getWidth() * from / (float) columns).withWidth (juce::jmax (12.0f, bar.getWidth() * view / (float) columns)).reduced (0, 1));
    }
    if (mode != Sequencer::Arp)
    {
        const juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (notes.getSmallestIntegerContainer()); int above = 0, below = 0;
        for (int s = 0; s < columns; ++s)
        {
            const auto b = noteBounds (s); if (b.isEmpty()) continue;
            const int v = (int) pat.get (laneNote, s); if (v > top) { ++above; continue; } if (v < top - kRowsShown + 1) { ++below; continue; }
            const bool inside = s < steps, near_ = s == hoverNote || (s == heldStep && hold != Hold::nothing); const float head = lights.get (100 + s), fade = inside ? 1.0f : 0.2f;
            const auto body = grey (volt.interpolatedWith (ice, near_ ? 0.45f : 0.15f).interpolatedWith (hot, head)).withMultipliedAlpha (fade * (0.45f + 0.55f * pat.get (laneVel, s)));
            g.setColour (juce::Colours::black.withAlpha (0.6f * fade)); g.fillRect (b.expanded (1)); g.setColour (body); g.fillRect (b); g.setColour (grey (hot).withAlpha (0.45f * fade)); g.fillRect (b.withHeight (1)); g.fillRect (b.withWidth (2));
            const bool grip = near_ && (hoverEnd || hold == Hold::resize); g.setColour (grey (hot).withAlpha ((grip ? 1.0f : near_ ? 0.8f : 0.35f) * fade)); g.fillRect (b.withLeft (b.getRight() - (grip ? 4.0f : 2.0f)));       // the end that is dragged
            if (near_ && ! off) { g.setColour (juce::Colours::white); g.drawRect (b.expanded (1), 1.0f); }
            if (inside && cell (0, s).getWidth() > 50) drawText (g, juce::MidiMessage::getMidiNoteName (quantiseToScale (root + v, key, scale), true, true, 4), { b.getX() + 1, b.getY() + (v > top - 2 ? rowH : -11.0f), 40, 11 }, 10, grey (ice).withMultipliedAlpha (fade), juce::Justification::centredLeft);
        }
        auto more = [&] (int n, bool up) { if (n == 0) return; const juce::Rectangle<float> t = juce::Rectangle<float> (92, 12).withPosition (notes.getRight() - 96, up ? notes.getY() + 2 : notes.getBottom() - 14); g.setColour (off ? steel : cobalt); g.fillRect (t); arrow (g, { t.getX() + 9, t.getCentreY() }, up ? 0 : 2, hot); drawText (g, juce::String (n) + (n == 1 ? " note" : " notes") + (up ? " above" : " below"), t.withTrimmedLeft (14), 10, juce::Colours::white, juce::Justification::centred, true); };
        more (above, true); more (below, false);
    }
    else drawText (g, "The arpeggiator takes its pitches from the chord you hold. The other lanes shape each step.", notes, 10, hot, juce::Justification::centred, true);
    if (off)
    {
        const auto p = plaque(); g.setColour (juce::Colour (0xff05070c).withAlpha (0.92f)); g.fillRect (p); g.setColour (steel); g.drawRect (p, 1.0f);
        drawText (g, "OFF", p.withHeight (28), 20, juce::Colour (0xff8a96ad), juce::Justification::centred, true); drawText (g, "Click here to switch the sequencer on", p.withTrimmedTop (26), 10, juce::Colour (0xff7a869e), juce::Justification::centred, true);
    }
    if ((hold == Hold::resize || (hoverEnd && hold == Hold::nothing)) && (heldStep >= 0 || hoverNote >= 0))
    {
        const int s = hold == Hold::resize ? heldStep : hoverNote; const float len = pat.get (laneGate, s); const auto b = noteBounds (s); const auto t = len > 0.995f ? juce::String (len, std::abs (len - std::round (len)) > 0.02f ? 2 : 0) + (len > 1.5f ? " steps" : " step") : juce::String (juce::roundToInt (len * 100)) + "%"; const float w = textWidth (t, 10, true) + 8;
        const juce::Rectangle<float> tag (juce::jlimit (notes.getX(), notes.getRight() - w, b.getRight() + 6), juce::jmax (notes.getY(), b.getY() - 16), w, 14); g.setColour (juce::Colours::black); g.fillRect (tag); g.setColour (volt); g.drawRect (tag, 1.0f); drawText (g, t, tag, 10, hot, juce::Justification::centred, true);
    }

    if (hoverStep >= 0 && hoverLane >= laneVel && hoverStep < columns)
    {
        const float v = pat.get (hoverLane, hoverStep);
        const auto s = hoverLane == laneRatchet ? "x" + juce::String ((int) v) : hoverLane == laneGate && v > 1 ? juce::String (v, 1) + "x" : juce::String (juce::roundToInt (v * 100)) + "%";
        const auto c = cell (hoverLane, hoverStep);
        const auto tag = juce::Rectangle<float> (40, 16).withCentre ({ c.getCentreX(), c.getY() - 5 });
        g.setColour (screen); g.fillRect (tag); g.setColour (volt); g.drawRect (tag, 1.0f);
        drawText (g, s, tag, 10, hot);
    }
}

void StepGrid::edit (juce::Point<float> p)
{
    const auto r = lane (activeLane); const int s = stepAt (p.x);
    auto& pat = ui.proc.pattern;
    const auto& info = laneInfo (activeLane);
    if (resetting) { pat.set (activeLane, s, activeLane == laneOn ? 0 : info.def); return; }
    const float up = juce::jlimit (0.0f, 1.0f, (r.getBottom() - 3 - p.y) / (r.getHeight() - 6));
    switch (activeLane)
    {
        case laneOn:   pat.set (laneOn, s, erasing ? 0.0f : 1.0f); break;
        case laneNote:
            if (mode == Sequencer::Arp) break;
            if (pat.get (laneOn, s) < 0.5f && pat.get (laneGate, s) > 1) pat.set (laneGate, s, laneInfo (laneGate).def);
            pat.set (laneNote, s, (float) noteFor (p.y)); pat.set (laneOn, s, 1); break;
        case laneGate: pat.set (laneGate, s, info.min + up * (1 - info.min)); break;                     // longer than a step: at the end of the note above
        case laneMod:  { const float v = up * 2 - 1; pat.set (laneMod, s, std::abs (v) < 0.06f ? 0.0f : v); break; }
        default:       pat.set (activeLane, s, info.min + up * (info.max - info.min));
    }
    hoverStep = s; hoverLane = activeLane;
    repaint();
}
void StepGrid::hear (int s)
{
    if (ui.proc.prefs->seqHear.load() == 0 || mode == Sequencer::Arp) return;
    const int note = soundingNote (ui.proc, (int) ui.proc.pattern.get (laneNote, s)); if (note == heard) return;
    heard = note; ui.proc.audition (note, juce::jmax (0.05f, ui.proc.pattern.get (laneVel, s)));
}
// Everything the pointer passed over since it was last heard of, so that a quick stroke misses nothing
void StepGrid::erase (juce::Point<float> a, juce::Point<float> b)
{
    const int n = juce::jmax (1, (int) (a.getDistanceFrom (b) / 3));
    for (int i = 0; i <= n; ++i) if (const int s = noteAt (a + (b - a) * ((float) i / (float) n)); s >= 0) { begin(); ui.proc.pattern.set (laneOn, s, 0); }
    repaint();
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown())                                                               // also while the sequencer is off, and never a change to the pattern
    {
        if (hold != Hold::nothing || ! inRoll (e.position)) return;
        dragging = true; dragFrom = e.position; aim (viewTo, fromTo, true); dragStart = from; dragTop = top; hoverStep = hoverLane = hoverNote = -1; hoverEnd = false; setMouseCursor (juce::MouseCursor::DraggingHandCursor); repaint(); return;
    }
    if (dragging) return;
    activeLane = -1; hold = Hold::nothing; begun = moved = false; last = press = e.position; pressTime = timeAt (e.position.x); const bool rightButton = e.mods.isPopupMenu();
    if (const auto bar = strip(); ! bar.isEmpty() && bar.expanded (0, 1.5f).contains (e.position)) { panning = true; mouseDrag (e); return; }
    if (! live() && ! rightButton && plaque().contains (e.position)) { auto& p = *ui.proc.apvts.getParameter ("seq_mode"); p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 (1)); p.endChangeGesture(); tick(); return; }
    if (! live()) return;                                                                          // switched off: nothing below this line is reached
    for (int l = 0; l < kNumLanes; ++l) if (lane (l).contains (e.position)) activeLane = l;
    if (activeLane < 0) return;
    if (activeLane == laneNote && mode != Sequencer::Arp)
    {
        if (rightButton) { hold = Hold::erase; erase (e.position, e.position); return; }
        bool end = false; const int s = noteAt (e.position, &end);
        if (s >= 0)
        {
            heldStep = s; hold = end ? Hold::resize : Hold::move; pressPitch = ui.proc.pattern.get (laneNote, s); pressGate = ui.proc.pattern.get (laneGate, s);
            if (! end) hear (s);
            repaint(); return;
        }
        hold = Hold::paint; begin(); edit (e.position); heldStep = stepAt (e.position.x); hear (heldStep); return;
    }
    if (activeLane == laneOn && rightButton) { hold = Hold::value; erasing = true; resetting = false; begin(); edit (e.position); return; }
    hold = Hold::value; begin(); resetting = rightButton;
    erasing = activeLane == laneOn && ui.proc.pattern.get (laneOn, stepAt (e.position.x)) > 0.5f;
    edit (e.position);
}
bool StepGrid::inRoll (juce::Point<float> p) const { const auto r = lane (laneNote); return p.y >= 0 && p.y < (float) getHeight() && p.x >= 0 && p.x <= r.getRight(); }
void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging)
    {
        // The place that was taken hold of stays under the mouse, as far as there is more to see
        const float w = lane (laneNote).getWidth(); const float wanted = dragStart - (e.position.x - dragFrom.x) / w * view;
        if (view < (float) columns) aim (view, wanted, true);
        scrollTo (dragTop + juce::roundToInt ((e.position.y - dragFrom.y) / (float) kRowHeight)); return;
    }
    if (panning) { const auto bar = strip(); aim (view, (e.position.x - bar.getX()) / bar.getWidth() * (float) columns - view * 0.5f, true); return; }
    if (hold != Hold::nothing && ! live()) { letGo(); return; }                                      // it was switched off in the middle of a drag
    auto& pat = ui.proc.pattern; if (hold != Hold::nothing) follow (e.position);
    switch (hold)
    {
        case Hold::erase:  erase (last, e.position); break;
        case Hold::value:  edit (e.position); break;
        case Hold::paint:  if (moved = moved || e.getDistanceFromDragStart() > 3; moved) { edit (e.position); heldStep = stepAt (e.position.x); hear (heldStep); } break;      // the note goes with the mouse, and so does its sound
        case Hold::resize:
        {
            if (e.getDistanceFromDragStart() < 2 && ! begun) break;
            float len = pressGate + timeAt (e.position.x) - pressTime; const float most = (float) (columns - heldStep);
            if (! e.mods.isAltDown()) len = len < 1 ? juce::jmax (0.25f, std::round (len * 4) / 4) : std::round (len);        // quarters of a step, then whole steps
            len = juce::jlimit (0.05f, most, len); if (! juce::approximatelyEqual (len, pat.get (laneGate, heldStep))) { begin(); pat.set (laneGate, heldStep, len); repaint(); }
            break;
        }
        case Hold::move:
        {
            if (e.getDistanceFromDragStart() < 3 && ! begun) break;
            const auto notes = lane (laneNote); if (e.position.y < notes.getY()) scrollTo (top + 1); else if (e.position.y > notes.getBottom()) scrollTo (top - 1);      // dragging over the edge brings more rows
            const int pitch = noteFor (e.position.y), wanted = juce::jlimit (0, columns - 1, heldStep + (int) std::floor (timeAt (e.position.x)) - (int) std::floor (pressTime));
            if (wanted != heldStep && pat.get (laneOn, wanted) < 0.5f)                                   // a free step takes the whole note over, with everything that belongs to it
            {
                begin(); for (int l = 0; l < kNumLanes; ++l) { const float mine = pat.get (l, heldStep); pat.set (l, heldStep, l == laneOn ? 0.0f : laneInfo (l).def); pat.set (l, wanted, mine); }
                pressTime += (float) (wanted - heldStep); heldStep = wanted; repaint();
            }
            if (pitch != (int) pat.get (laneNote, heldStep)) { begin(); pat.set (laneNote, heldStep, (float) pitch); hear (heldStep); repaint(); }
            break;
        }
        case Hold::nothing: default: break;
    }
    last = e.position;
}
void StepGrid::letGo() { quiet(); activeLane = -1; hold = Hold::nothing; heldStep = hoverStep = hoverLane = hoverNote = -1; hoverEnd = panning = false; repaint(); }
void StepGrid::mouseUp (const juce::MouseEvent& e)
{
    if (dragging) { dragging = false; mouseMove (e); repaint(); return; }
    letGo(); mouseMove (e);
}
void StepGrid::mouseMove (const juce::MouseEvent& e)
{
    int l = -1, s = -1; bool end = false; const bool on = live(), bar = ! strip().isEmpty() && strip().expanded (0, 1.5f).contains (e.position);
    for (int k = 0; k < kNumLanes && on && ! bar; ++k) if (lane (k).contains (e.position)) { l = k; s = stepAt (e.position.x); }
    const int n = l == laneNote ? noteAt (e.position, &end) : -1; const bool sign = ! on && plaque().contains (e.position);
    if (l != hoverLane || s != hoverStep || n != hoverNote || end != hoverEnd || l == laneNote || bar) { hoverLane = l; hoverStep = s; hoverNote = n; hoverEnd = end; repaint(); }
    using C = juce::MouseCursor; setMouseCursor (sign ? C::PointingHandCursor : bar || end ? C::LeftRightResizeCursor : n >= 0 ? C::DraggingHandCursor : C::NormalCursor);
}
void StepGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float up = w.isReversed ? -w.deltaY : w.deltaY;
    if (e.mods.isCtrlDown() || e.mods.isCommandDown()) { if (std::abs (up) > 0) zoom (std::exp2 (up * 1.5f), e.position.x); return; }        // one notch is about a quarter closer
    if (const float side = e.mods.isShiftDown() && std::abs (w.deltaY) > std::abs (w.deltaX) ? up : w.isReversed ? -w.deltaX : w.deltaX; view < (float) columns && (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))) { pan (-side * view); return; }
    if (! lane (laneNote).withLeft (0).contains (e.position)) { Component::mouseWheelMove (e, w); return; }
    const int by = juce::roundToInt ((w.isReversed ? -w.deltaY : w.deltaY) * 12); scrollTo (top + (by != 0 ? by : w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0));
}
juce::String StepGrid::getTooltip()
{
    if (mode == Sequencer::Off) return "The sequencer is off, so its pattern is kept as it is. Click the sign to switch it on and edit.";
    static const char* tips[] = { "Click to switch steps on or off. Drag to paint.", "Click to place a note. Click a note to hear it, drag it to move it, drag its right end to make it longer or shorter (Alt for any length). Hold the right button and drag to erase. The mouse wheel scrolls through 64 pitches. Ctrl and the wheel zoom, Shift and the wheel move sideways. Hold the middle button to drag the view.",
                                  "How hard each step plays.", "How long each step holds, up to a whole step. For longer notes drag the end of the note above.", "How likely each step is to play.",
                                  "Repeats inside one step.", "Modulation sent by each step. Choose Step mod as a source in the router to use it." };
    return hoverLane >= 0 && activeLane < 0 ? juce::String (tips[hoverLane]) + (hoverLane == laneNote || hoverLane == laneOn ? "" : " Right-click to reset.") : juce::String();
}

// ---------------------------------------------------------------- Tracker
TrackerView::TrackerView (Ui& u) : Ticking (u), ui (u) { setTooltip ("The pattern as data. Click a step number to switch it on or off. Drag any value up or down to change it. Double-click to reset it. Hold the right button and drag to switch steps off."); addAndMakeVisible (roll); roll.setTitle ("Steps shown"); }

juce::Rectangle<int> TrackerView::column (int l)
{
    static constexpr int x[] = { 4, 32, 80, 122, 164, 206, 244 }, w[] = { 26, 46, 40, 40, 40, 36, 52 };
    return { x[l], 0, w[l], 0 };
}
void TrackerView::find (juce::Point<int> p, int& l, int& s) const
{
    l = -1; s = first + (p.y - kHead) / kRow;
    if (p.y < kHead || s >= kMaxSteps || p.x > getWidth() - 14) { s = -1; return; }
    for (int k = 0; k < kNumLanes; ++k) if (p.x >= column (k).getX() && p.x < column (k).getRight()) l = k;
}
void TrackerView::resized() { roll.setBounds (getWidth() - 13, kHead + 1, 12, getHeight() - kHead - 2); scrollTo (first); }
void TrackerView::scrollTo (int row) { first = juce::jlimit (0, juce::jmax (0, kMaxSteps - rowsShown()), row); roll.set (kMaxSteps, rowsShown(), first); repaint(); }
void TrackerView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { const int by = juce::roundToInt ((w.isReversed ? w.deltaY : -w.deltaY) * 12); scrollTo (first + (by != 0 ? by : w.deltaY > 0 ? -1 : 1)); }
void TrackerView::tick()
{
    const int st = (int) ui.proc.value ("seq_steps"), pl = ui.proc.currentStep(), m = (int) ui.proc.value ("seq_mode"), r = ui.proc.lastHeldNotes()[0] + (int) ui.proc.value ("seq_trans");
    const auto v = ui.proc.pattern.values();
    if (st != steps || pl != playing || m != mode || r != root || v != shown) { if (pl >= 0 && pl != playing && steps > rowsShown() && ! isMouseOver() && (pl < first || pl >= first + rowsShown())) scrollTo (pl - pl % 16);        // follows the playhead by pages
        steps = st; playing = pl; mode = m; root = r; shown = v; repaint(); }
}
void TrackerView::paint (juce::Graphics& g)
{
    const auto& pat = ui.proc.pattern; const bool off = mode == Sequencer::Off;
    g.fillAll (off ? juce::Colour (0xff030407) : screen);
    static const char* heads[] = { "Row", "Note", "Vel", "Gate", "Prob", "Rtg", "Mod" };
    metal (g, { 0, 0, (float) getWidth(), (float) kHead }, gunHi, gunLo); bevel (g, { 0, 0, (float) getWidth(), (float) kHead }, true);
    for (int l = 0; l < kNumLanes; ++l) drawText (g, heads[l], column (l).withY (0).withHeight (kHead).toFloat(), 10, ink, juce::Justification::centred, true);

    const int key = (int) ui.proc.value ("seq_key"), scale = (int) ui.proc.value ("seq_scale");
    for (int s = first; s < juce::jmin (kMaxSteps, first + rowsShown() + 1); ++s)
    {
        const juce::Rectangle<float> row (0, (float) (kHead + (s - first) * kRow), (float) getWidth(), (float) kRow);
        const bool inside = s < steps, on = pat.get (laneOn, s) > 0.5f, now = s == playing;
        const float head = lights.aim (100 + s, now ? 1.0f : 0.0f, 1, motion::kTrail);
        if (! g.clipRegionIntersects (row.getSmallestIntegerContainer())) continue;
        if (s % 4 == 0 && head < 1) { g.setColour ((off ? steel : cobalt).withAlpha (inside ? 0.30f : 0.10f)); g.fillRect (row); }
        if (head > 0)            { g.setGradientFill ({ volt.withMultipliedAlpha (head), 0, row.getY(), accentLo.withMultipliedAlpha (head), 0, row.getBottom(), false }); g.fillRect (row); g.setColour (ice.withMultipliedAlpha (head)); g.fillRect (row.withHeight (1)); }
        for (int l = 0; l < kNumLanes; ++l)
        {
            const auto c = column (l).toFloat().withY (row.getY()).withHeight (row.getHeight());
            if (s == hoverStep && l == hoverLane && inside) { g.setColour (volt.withAlpha (0.45f)); g.fillRect (c); }
            const float v = pat.get (l, s);
            juce::String t;
            switch (l)
            {
                case laneOn:      t = juce::String (s + 1).paddedLeft ('0', 2); break;
                case laneNote:    t = ! on ? "---" : mode == Sequencer::Arp ? juce::String ("arp") : juce::MidiMessage::getMidiNoteName (quantiseToScale (root + (int) v, key, scale), true, true, 4);
                    if (t.length() == 2) t = t.substring (0, 1) + "-" + t.substring (1);
                    break;
                case laneRatchet: t = ! on ? "--" : "x" + juce::String ((int) v); break;
                case laneMod:     t = juce::approximatelyEqual (v, 0.0f) ? juce::String ("...") : (v > 0 ? "+" : "-") + juce::String (juce::roundToInt (std::abs (v) * 99)).paddedLeft ('0', 2); break;
                case laneGate:    t = ! on ? "--" : v > 1.001f ? juce::String (v, 1) + "x" : juce::String (juce::roundToInt (v * 100)).paddedLeft ('0', 3); break;
                default:          t = ! on ? "--" : juce::String (juce::roundToInt (v * 100)).paddedLeft ('0', 3);
            }
            auto col = l == laneOn ? (on ? rowInk : mute) : l == laneNote ? hot : l == laneMod ? violet : ice;
            if (! on && l != laneMod && l != laneOn) col = mute;
            if (l == laneMod && t == "...") col = mute;
            if (off) col = on ? juce::Colour (0xff6c7890) : juce::Colour (0xff39435a);
            col = col.interpolatedWith (onAccent, head);
            if (! inside) col = col.withMultipliedAlpha (0.25f);
            drawText (g, t, c, 10, col, juce::Justification::centred, l <= laneNote);
        }
    }
    g.setColour (mute.withAlpha (0.55f));
    for (int l = 1; l < kNumLanes; ++l) g.fillRect ((float) column (l).getX() - 2, (float) kHead, 1.0f, (float) (getHeight() - kHead));
    bevel (g, getLocalBounds().toFloat().withTrimmedTop (kHead), false);
}
void TrackerView::mouseMove (const juce::MouseEvent& e)
{
    int l, s; find (e.getPosition(), l, s); if (! live()) l = s = -1;
    if (l != hoverLane || s != hoverStep) { hoverLane = l; hoverStep = s; repaint(); }
    setMouseCursor (l > laneOn && s >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}
void TrackerView::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown()) { grabRow = first; dragLane = -1; return; }                  // drags the list, never a value
    find (e.getPosition(), dragLane, dragStep); if (! live()) dragLane = -1;                      // switched off: the pattern stays as it is
    if (dragStep < 0 || dragLane < 0) { dragLane = -1; return; }
    ui.proc.beginEdit();
    auto& pat = ui.proc.pattern;
    if (e.mods.isPopupMenu()) { wiping = true; pat.set (laneOn, dragStep, 0); return; }
    if (dragLane == laneNote && pat.get (laneOn, dragStep) > 0.5f) hear();
    if (dragLane == laneOn) { pat.set (laneOn, dragStep, pat.get (laneOn, dragStep) > 0.5f ? 0.0f : 1.0f); dragLane = -1; return; }
    dragStart = pat.get (dragLane, dragStep);
}
void TrackerView::hear()                                 // the note of the row that is dragged, once for each pitch
{
    if (mode == Sequencer::Arp || ui.proc.prefs->seqHear.load() == 0) return;
    const int note = soundingNote (ui.proc, (int) ui.proc.pattern.get (laneNote, dragStep)); if (note != heard) { heard = note; ui.proc.audition (note, juce::jmax (0.05f, ui.proc.pattern.get (laneVel, dragStep))); }
}
void TrackerView::mouseDrag (const juce::MouseEvent& e)
{
    if (grabRow >= 0) { scrollTo (grabRow - juce::roundToInt ((float) e.getDistanceFromDragStartY() / (float) kRow)); return; }
    if (! live()) { mouseUp (e); dragLane = -1; return; }
    if (wiping) { int l, s; find ({ 10, e.y }, l, s); if (s >= 0) for (int k = juce::jmin (s, dragStep); k <= juce::jmax (s, dragStep); ++k) ui.proc.pattern.set (laneOn, k, 0); return; }
    if (dragLane <= laneOn || std::abs (e.getDistanceFromDragStartY()) < 3) return;
    const auto& info = laneInfo (dragLane);
    ui.proc.pattern.set (dragLane, dragStep, dragLane == laneGate && dragStart <= 1 ? juce::jmin (1.0f, dragStart - (float) e.getDistanceFromDragStartY() / 110.0f) : dragStart - (float) e.getDistanceFromDragStartY() * (dragLane == laneGate ? 8.0f : dragLane == laneNote ? 24.0f : info.max - info.min) / (info.whole ? 160.0f : 110.0f));
    if (dragLane != laneMod) ui.proc.pattern.set (laneOn, dragStep, 1);
    if (dragLane == laneNote) hear();
}
void TrackerView::mouseDoubleClick (const juce::MouseEvent& e)
{
    int l, s; find (e.getPosition(), l, s);
    if (l > laneOn && s >= 0 && live()) ui.proc.pattern.set (l, s, laneInfo (l).def);
}

// -------------------------------------------------------------- MIDI drag
MidiDrag::MidiDrag (Ui& u) : ui (u)
{
    setTooltip ("Drag onto a track in your DAW to drop this pattern as a MIDI clip. It uses the keys you are holding, or C3.");
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}
void MidiDrag::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    if (const float lit = motion::feel (*this).over (isMouseOver()); lit > 0) { g.setColour (cobalt.withAlpha (0.5f * lit)); g.fillRect (r.reduced (2)); }
    g.setColour (hot);
    for (int i = 0; i < 5; ++i) g.fillRect (r.getX() + 8 + (float) i * 5, r.getCentreY() + (i % 2 ? -5.0f : 2.0f), 5.0f, 3.0f);
    drawText (g, "Drag MIDI to DAW", r.withTrimmedLeft (42), 10, hot, juce::Justification::centredLeft, true);
}
void MidiDrag::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 6) return;
    started = true;
    const auto f = writePattern (ui, juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Hypertrance pattern.mid"));
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

// ------------------------------------------------------------ Pattern menu
PatternMenu::PatternMenu (Ui& u) : MenuBox (u), Ticking (u)
{
    setTooltip ("The pattern in the sequencer. Choose another one here, or step through them with the arrows."); setTitle ("Pattern");
    onChange = [this] { const int id = getSelectedId(); shown = "?"; if (id > 0 && id <= (int) all.size()) ui.bank.load (Kind::Seq, all[(size_t) id - 1]); tick(); };
}
void PatternMenu::showPopup()
{
    clear (juce::dontSendNotification); all = ui.bank.list (Kind::Seq); juce::StringArray groups; for (const auto& p : all) groups.addIfNotAlreadyThere (p.category);
    const auto& now = ui.proc.sequenceState(); int chosen = 0;
    for (const auto& name : groups)
    {
        juce::PopupMenu m; for (size_t i = 0; i < all.size(); ++i) if (all[i].category == name) { m.addItem ((int) i + 1, all[i].name); if (now.from == SequenceFrom::library && all[i].name == now.name) chosen = (int) i + 1; }
        getRootMenu()->addSubMenu (name, m);
    }
    setSelectedId (chosen, juce::dontSendNotification); MenuBox::showPopup();
}
void PatternMenu::tick()
{
    if (isPopupActive()) return;
    const auto& s = ui.proc.sequenceState(); const bool changed = ui.proc.sequenceModified(); const auto name = s.from == SequenceFrom::nowhere || s.name.isEmpty() ? juce::String (ui.proc.sequenceEmpty() ? "Empty pattern" : "New pattern *") : s.name + (changed ? " *" : "");
    if (name != shown || getText() != name) { shown = name; setText (name, juce::dontSendNotification); }
}

// -------------------------------------------------------------------- Page
SeqPage::SeqPage (Ui& u)
    : Ticking (u), ui (u), mode (u, "seq_mode", { "Off", "Sequencer", "Arpeggiator" }), newNote (u, "seq_retrig", { "Continue", "Retrigger" }), rate (u, "seq_rate"), direction (u, "seq_dir"), key (u, "seq_key"), scale (u, "seq_scale"),
      steps (u, "seq_steps", "Steps"), octaves (u, "seq_oct", "Octaves"), transpose (u, "seq_trans", "Transpose"), swing (u, "seq_swing", "Swing"), gate (u, "seq_gate", "Gate"),
      latch (u, "seq_latch", "Latch"),
      previous ("<", "Previous pattern.", [this] { closeEntry(); ui.bank.stepPattern (-1); }), next (">", "Next pattern.", [this] { closeEntry(); ui.bank.stepPattern (1); }),
      keep ("Save", "Save this pattern. A pattern of your own is updated; anything else asks for a name.", [this] { if (entry != nullptr) entry->onReturnKey(); else savePattern (false); }),
      keepAs ("Save as...", "Save this pattern under a new name.", [this] { if (entry != nullptr) closeEntry(); else savePattern (true); }),
      withSound ("Keep with sound", "Store this pattern in the present sound preset, so that it loads with it. The sound itself is not changed. Factory sounds cannot be changed: save a copy of the sound instead, and the pattern goes with it.", [this]
      {
          for (const auto& p : ui.bank.list (Kind::Patch)) if (! p.isFactory() && p.name == ui.proc.presetName) { const auto r = ui.bank.storeSequence (p); say (r.failed() ? r.getErrorMessage() : "Stored in " + p.name + ".", r.failed()); return; }
          if (ui.openBrowser) ui.openBrowser (Kind::Patch, {});
      }),
      presets ("Browse", "All patterns, with search, favorites and categories.", [this] { ui.openBrowser (Kind::Seq, {}); }),
      randomise ("Randomize", "Write a new random pattern.", [this] { ui.proc.randomise (Kind::Seq); }),
      clear ("Clear", "Reset the pattern to straight steps.", [this] { ui.proc.initialise (Kind::Seq); }),
      left ("<", "Shift the pattern one step earlier.", [this] { shift (1); }),
      right (">", "Shift the pattern one step later.", [this] { shift (-1); }),
      twice ("Double", "Copy the pattern after itself, up to 64 steps.", [this]
      {
          const int n = (int) ui.proc.value ("seq_steps");
          if (n > kMaxSteps / 2) return;
          ui.proc.beginEdit();
          for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < n; ++s) ui.proc.pattern.set (l, s + n, ui.proc.pattern.get (l, s));
          ui.proc.setValue ("seq_steps", (float) (n * 2));
      }),
      save ("Export MIDI", "Save the pattern as a .mid file.", [this]
      {
          chooser = std::make_unique<juce::FileChooser> ("Export pattern", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (ui.proc.presetName + ".mid"), "*.mid");
          chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
          {
              if (c.getResult() == juce::File()) return;
              if (writePattern (ui, c.getResult().withFileExtension ("mid")) == juce::File())
                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", "The file could not be written. Choose another folder.");
          });
      }),
      name (u), drag (u), grid (u), tracker (u)
{
    power.getProperties().set ("power", true); power.setTooltip ("Switches the sequencer on or off."); power.setClickingTogglesState (false); power.setMouseClickGrabsKeyboardFocus (false); power.setWantsKeyboardFocus (false);
    power.onClick = [this] { auto& p = *ui.proc.apvts.getParameter ("seq_mode"); const int now = (int) ui.proc.value ("seq_mode"); p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 (now > 0 ? 0.0f : (float) lastMode)); p.endChangeGesture(); tick(); };
    hear.setTooltip ("Plays a note of the pattern when you click it, with the present sound."); hear.setMouseClickGrabsKeyboardFocus (false); hear.setWantsKeyboardFocus (false); hear.onClick = [this] { ui.proc.prefs->set ("seqHear", hear.getToggleState() ? 1 : 0); };
    previous.setTitle ("Previous pattern"); next.setTitle ("Next pattern");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &mode, &newNote, &rate, &direction, &key, &scale, &steps, &octaves, &transpose, &swing, &gate, &latch, &previous, &next, &name, &keep, &keepAs, &withSound, &hear,
                                                                       &presets, &randomise, &clear, &left, &right, &twice, &save, &drag, &grid, &tracker }) addAndMakeVisible (c);
    tick();
}
SeqPage::Working SeqPage::working() const { return ui.proc.value ("seq_mode") < 0.5f ? off : ui.proc.currentStep() < 0 ? waiting : playing; }
void SeqPage::say (const juce::String& s, bool bad) { message = s; failed = bad; messageTicks = 110; repaint (0, 100, getWidth(), 40); }
void SeqPage::closeEntry() { if (entry == nullptr) return; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SeqPage> (this)] { if (safe != nullptr) { safe->entry.reset(); safe->name.setVisible (true); safe->keep.setButtonText ("Save"); safe->keepAs.setButtonText ("Save as..."); if (safe->ui.typingDone) safe->ui.typingDone(); } }); }
void SeqPage::savePattern (bool asNew)
{
    const auto& s = ui.proc.sequenceState();
    if (! asNew && s.from == SequenceFrom::library)
        for (const auto& p : ui.bank.list (Kind::Seq)) if (! p.isFactory() && p.name == s.name) { const auto r = ui.bank.save (Kind::Seq, p.name, p.home, p.tags.joinIntoString (", ")); say (r.failed() ? r.getErrorMessage() : "Saved " + p.name + ".", r.failed()); tick(); return; }
    entry = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*entry); entry->setFont (text (10, true)); entry->setIndents (6, 4); entry->setBounds (name.getBounds()); name.setVisible (false); entry->setTextToShowWhenEmpty ("Name, then Enter", theme::faint);
    entry->setText (s.from == SequenceFrom::nowhere ? juce::String() : s.name, false); entry->selectAll(); if (isShowing()) entry->grabKeyboardFocus(); keep.setButtonText ("OK"); keepAs.setButtonText ("Cancel");
    entry->onReturnKey = [this]
    {
        const auto n = entry->getText().trim(); for (const auto& p : ui.bank.list (Kind::Seq)) if (p.isFactory() && p.name.equalsIgnoreCase (n)) { say ("A factory pattern has that name. Choose another.", true); return; }
        const auto r = ui.bank.save (Kind::Seq, n, "User", {}); say (r.failed() ? r.getErrorMessage() : "Saved " + n + ".", r.failed()); if (r.wasOk()) closeEntry(); tick();
    };
    entry->onEscapeKey = [this] { closeEntry(); };
}
void SeqPage::shift (int by)
{
    ui.proc.beginEdit();
    const int n = (int) ui.proc.value ("seq_steps");
    const auto v = ui.proc.pattern.values();
    for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < n; ++s) ui.proc.pattern.set (l, s, v[(size_t) l][(size_t) ((s + by + n) % n)]);
}
void SeqPage::tick()
{
    if (messageTicks > 0 && --messageTicks == 0) repaint (0, 100, getWidth(), 40);
    const int m = (int) ui.proc.value ("seq_mode"); if (m > 0) lastMode = m;
    if (power.getToggleState() != (m > 0)) power.setToggleState (m > 0, juce::dontSendNotification);
    if (const bool h = ui.proc.prefs->seqHear.load() != 0; hear.getToggleState() != h) hear.setToggleState (h, juce::dontSendNotification);
    const auto& s = ui.proc.sequenceState(); const bool changed = ui.proc.sequenceModified(), empty = ui.proc.sequenceEmpty();
    const auto now = empty && s.from == SequenceFrom::nowhere ? juce::String ("Empty") : s.from == SequenceFrom::nowhere ? juce::String ("Not saved") : changed ? juce::String ("Edited, not saved") : s.from == SequenceFrom::sound ? juce::String ("Part of this sound") : juce::String ("Saved");
    const bool unsaved = now == "Not saved" || now.startsWith ("Edited");
    if (now != state || unsaved != edited) { state = now; edited = unsaved; keep.setToggleState (unsaved, juce::dontSendNotification); repaint (0, 100, getWidth(), 40); }
    const int w = (int) working(), st = ui.proc.currentStep(); if (w != shownWorking || (w == playing && st != shownStep)) { const bool all = w != shownWorking; shownWorking = w; shownStep = st; if (all) repaint(); else repaint (640, 138, 270, 18); }
    const float a = m > 0 ? 1.0f : 0.40f; lights.aim (0, m > 0 ? 0.0f : 1.0f, motion::kLampOff, motion::kLampOn);
    for (auto* k : { &steps, &octaves, &transpose, &swing, &gate }) { if (k->dormant == (m > 0)) { k->dormant = m == 0; k->repaint(); } if (std::abs (k->getAlpha() - a) > 0.01f) motion::fade (*k, a); }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &newNote, &rate, &direction, &key, &scale, &latch }) if (std::abs (c->getAlpha() - a) > 0.01f) motion::fade (*c, a);
    for (auto* b : { &left, &right, &twice, &randomise, &clear }) if (b->isEnabled() != (m > 0)) b->setEnabled (m > 0);      // they change the notes too
}
void SeqPage::resized()
{
    backdrop.invalidate();
    power.setBounds (9, 6, 110, 15); mode.setBounds (11, 25, 276, 22); newNote.setBounds (97, 62, 190, 22);
    rate.setBounds (302, 33, 84, 19);      direction.setBounds (392, 33, 116, 19);
    key.setBounds (302, 68, 54, 19);       scale.setBounds (362, 68, 146, 19);
    Knob* ks[] = { &steps, &octaves, &transpose, &swing, &gate };
    for (int i = 0; i < 5; ++i) ks[i]->setBounds (522 + i * 67, 22, 64, 70);
    latch.setBounds (870, 24, 70, 20);
    left.setBounds (872, 62, 34, 22); right.setBounds (908, 62, 34, 22); twice.setBounds (944, 62, 74, 22);
    drag.setBounds (1034, 24, 196, 30); save.setBounds (1034, 62, 196, 22);
    const int y = 106; previous.setBounds (66, y, 26, 22); name.setBounds (94, y, 210, 22); next.setBounds (306, y, 26, 22);
    keep.setBounds (478, y, 58, 22); keepAs.setBounds (538, y, 74, 22); withSound.setBounds (614, y, 118, 22);
    presets.setBounds (754, y, 66, 22); randomise.setBounds (822, y, 86, 22); clear.setBounds (910, y, 54, 22); hear.setBounds (1130, y + 2, 98, 18);
    grid.setBounds (10, 159, 896, 493);
    tracker.setBounds (917, 158, 315, 494);
}
void SeqPage::paint (juce::Graphics& g)
{
    const std::pair<const char*, juce::Rectangle<float>> windows[] = { { "", { 4, 4, 290, 92 } }, { "Clock and scale", { 298, 4, 216, 92 } }, { "Shape", { 518, 4, 344, 92 } },
        { "Edit", { 866, 4, 158, 92 } }, { "MIDI out", { 1028, 4, 208, 92 } }, { "Step grid", { 4, 138, 904, 518 } }, { "Pattern data", { 912, 138, 324, 518 } } };
    backdrop.draw (g, *this, [&] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        for (const auto& [n, r] : windows) window (b, r, n, kTitle, juce::String (n).isEmpty() ? 118.0f : 0.0f);
        plate (b, { 4, 100, 1232, 34 }); titleSlot (b, { 700, 141, 204, 13 });
        well (b, { 522, 21, 336, 71 });
        const std::pair<const char*, juce::Point<float>> names[] = { { "Rate", { 303, 21 } }, { "Direction", { 393, 21 } }, { "Key", { 303, 56 } }, { "Scale", { 363, 56 } } };
        for (const auto& [n, at] : names) drawText (b, n, { at.x, at.y, 90, 11 }, 10, label, juce::Justification::centredLeft);
        drawText (b, "Shift", { 873, 49, 68, 11 }, 10, label); drawText (b, "A new note", { 13, 66, 82, 14 }, 10, label, juce::Justification::centredLeft); drawText (b, "Pattern", { 13, 110, 50, 14 }, 10, ink, juce::Justification::centredLeft, true);
        for (float x : { 744.0f, 974.0f }) { b.setColour (shade); b.fillRect (x, 105.0f, 1.0f, 24.0f); b.setColour (steel); b.fillRect (x + 1, 105.0f, 1.0f, 24.0f); }
    });
    if (const float t = lights.aim (0, ui.proc.value ("seq_mode") > 0.5f ? 0.0f : 1.0f, motion::kLampOff, motion::kLampOn); t > 0) for (int i : { 0, 1, 2, 5, 6 }) skin().asleep (g, windows[i].second, t, kTitle, i < 5 ? 0.35f : 0.0f);
    for (int i : { 5, 6 }) if (ui.proc.value ("seq_mode") < 0.5f) drawText (g, windows[i].first, windows[i].second.withHeight (kTitle + 2).withTrimmedLeft (12), 10, juce::Colour (0xff66728a), juce::Justification::centredLeft, true);
    // Is the pattern kept anywhere?
    const juce::Rectangle<float> sign (340, 108, 130, 18); g.setColour (juce::Colours::black); g.fillRect (sign); g.setColour (edited ? notice : state == "Empty" ? steel : volt); g.drawRect (sign, 1.0f); g.fillRect (sign.withWidth (4));
    drawText (g, state, sign.withTrimmedLeft (10), 10, edited ? notice : state == "Empty" ? faint : ice, juce::Justification::centredLeft, true);
    if (messageTicks > 0) drawText (g, message, { 984, 108, 144, 18 }, 10, failed ? red : ink, juce::Justification::centredLeft, true);
    // Off, on and waiting for a key, or playing: a pattern that stands still is not one that is switched off
    const auto w = working(); const juce::Rectangle<float> lamp (708, 144, 7, 7); g.setColour (w == off ? unlit : w == waiting ? ice : juce::Colours::white); g.fillRect (lamp); if (w != off) light::bloom (g, lamp.getCentre(), w == waiting ? 8.0f : 13.0f, w == waiting ? volt : ice, 0.8f);
    drawText (g, w == off ? juce::String ("Off") : w == waiting ? juce::String ("On. Hold a key to play") : "Playing step " + juce::String (ui.proc.currentStep() + 1), { 722, 141, 180, 13 }, 10, w == off ? juce::Colour (0xff66728a) : w == waiting ? ice : juce::Colours::white, juce::Justification::centredLeft, true);
}
} // namespace ht
