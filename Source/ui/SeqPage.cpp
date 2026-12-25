#include "SeqPage.h"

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

// -------------------------------------------------------------------- Grid
StepGrid::StepGrid (Ui& u) : Ticking (u), ui (u) {}

juce::Rectangle<float> StepGrid::lane (int l) const
{
    static constexpr float top[]    = { 0, 22, 250, 316, 368, 420, 464 };       // the pitch lane is 25 rows of 9 px
    static constexpr float height[] = { 18, 225, 62, 48, 48, 40, 66 };
    return { (float) kLabel, top[l], (float) (getWidth() - kLabel), height[l] };
}
juce::Rectangle<float> StepGrid::cell (int l, int s) const
{
    const auto r = lane (l);
    const float w = r.getWidth() / (float) columns;
    return { r.getX() + (float) s * w, r.getY(), w, r.getHeight() };
}

void StepGrid::tick()
{
    const int st = (int) ui.proc.value ("seq_steps"), m = (int) ui.proc.value ("seq_mode"), pl = ui.proc.currentStep();
    const auto v = ui.proc.pattern.values();
    if (st != steps || m != mode || pl != playing || v != shown) { steps = st; mode = m; playing = pl; shown = v; columns = st <= 16 ? 16 : 32; repaint(); }
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto& pat = ui.proc.pattern;
    for (int l = 0; l < kNumLanes; ++l)
    {
        const auto r = lane (l);
        lcd (g, r.expanded (2));
        const bool unused = l == laneNote && mode == Sequencer::Arp;
        drawText (g, laneInfo (l).name, r.withX (0).withWidth ((float) kLabel - 8), 10, unused ? dim : hoverLane == l ? ink : label, juce::Justification::centredRight);
    }
    const auto notes = lane (laneNote);
    const float rowH = notes.getHeight() / 25.0f;
    const int scale = (int) ui.proc.value ("seq_scale"), key = (int) ui.proc.value ("seq_key"), root = ui.proc.lastHeldNotes()[0] + (int) ui.proc.value ("seq_trans");
    for (int n = -12; n <= 12; ++n)
    {
        const auto row = notes.withY (notes.getY() + (float) (12 - n) * rowH).withHeight (rowH);
        if (n % 12 == 0) { g.setColour (ice.withAlpha (0.15f)); g.fillRect (row.reduced (0, 0.5f)); }
        else if (scale > 0 && quantiseToScale (root + n, key, scale) != root + n) { g.setColour (shade.withAlpha (0.35f)); g.fillRect (row); }
        g.setColour (volt.withAlpha (0.20f)); g.fillRect (row.withHeight (1));
    }

    const auto clip = g.getClipBounds().toFloat();
    for (int s = 0; s < columns; ++s)
    {
        const bool inside = s < steps, on = pat.get (laneOn, s) > 0.5f, now = s == playing;
        const float lamp = lights.aim (s, on ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), head = lights.aim (100 + s, now ? 1.0f : 0.0f, 1, motion::kTrail);      // the playhead leaves a short glow behind
        if (const auto c = cell (0, s); c.getX() > clip.getRight() + 60 || c.getRight() < clip.getX() - 60) continue;
        const float fade = ! inside ? 0.18f : juce::jmap (lamp, 0.32f, 1.0f);
        for (int l = 0; l < kNumLanes; ++l)
        {
            const auto c = cell (l, s);
            if (s % 4 == 0 && s > 0) { g.setColour (volt.withAlpha (0.75f)); g.fillRect (c.withWidth (1.0f)); }
            else if (s > 0) { g.setColour (ice.withAlpha (0.09f)); g.fillRect (c.withWidth (0.7f)); }
            if (head > 0) { g.setColour (volt.withAlpha (0.35f * head)); g.fillRect (c); }
            const auto q = c.reduced (juce::jmin (5.0f, c.getWidth() * 0.14f), 3);
            const float v = pat.get (l, s);
            const auto col = volt.interpolatedWith (ice, 0.15f).interpolatedWith (hot, on ? head : 0.0f).withMultipliedAlpha (fade);
            switch (l)
            {
                case laneOn:
                    led (g, juce::Rectangle<float> (9, 9).withCentre ({ q.getX() + 5, q.getCentreY() }), volt.interpolatedWith (hot, head), inside ? lamp : 0.0f);
                    if (c.getWidth() > 36) drawText (g, juce::String (s + 1).paddedLeft ('0', 2), q.withTrimmedLeft (14), 10, read.withMultipliedAlpha (inside ? 1.0f : 0.35f), juce::Justification::centredLeft);
                    break;
                case laneNote:
                {
                    if (mode == Sequencer::Arp) break;
                    const juce::Rectangle<float> bar (c.getX() + 2, notes.getY() + (12 - v) * rowH + 0.8f, (c.getWidth() - 3) * juce::jmax (0.2f, pat.get (laneGate, s)), rowH - 1.6f);
                    g.setColour (col.withMultipliedAlpha (juce::jmap (lamp, 0.6f, 1.0f))); g.fillRect (bar); g.setColour (hot.withAlpha (0.45f * fade)); g.fillRect (bar.withHeight (1)); g.fillRect (bar.withWidth (2));
                    if (on && c.getWidth() > 50)
                        drawText (g, juce::MidiMessage::getMidiNoteName (quantiseToScale (root + (int) v, key, scale), true, true, 4),
                                  { bar.getX() + 1, bar.getY() + (v > 10 ? rowH : -11.0f), 40, 11 }, 10, ice.withMultipliedAlpha (fade), juce::Justification::centredLeft);
                    break;
                }
                case laneRatchet:
                    for (int k = 0; k < (int) v; ++k)
                    {
                        const float w = q.getWidth() / v;
                        g.setColour (v > 1 ? col : col.withMultipliedAlpha (0.45f)); g.fillRect (juce::Rectangle<float> (q.getX() + (float) k * w, q.getY() + 4, juce::jmax (1.0f, w - 1.5f), q.getHeight() - 8));
                    }
                    break;
                case laneMod:
                    g.setColour (ice.withAlpha (0.2f)); g.fillRect (q.getX(), q.getCentreY() - 0.4f, q.getWidth(), 0.8f);
                    g.setColour (violet.withMultipliedAlpha (fade));
                    g.fillRect (v >= 0 ? juce::Rectangle<float> (q.getX(), q.getCentreY() - v * q.getHeight() * 0.5f, q.getWidth(), juce::jmax (1.5f, v * q.getHeight() * 0.5f))
                                       : juce::Rectangle<float> (q.getX(), q.getCentreY(), q.getWidth(), -v * q.getHeight() * 0.5f));
                    break;
                default:
                {
                    const float h = juce::jmax (1.5f, v * q.getHeight());
                    g.setColour (col.withMultipliedAlpha (0.25f + 0.75f * v)); for (float y = 0; y < h; y += 3) g.fillRect (q.getX(), q.getBottom() - y - 2, q.getWidth(), 2.0f);
                    g.setColour (hot.withMultipliedAlpha (fade)); g.fillRect (q.getX(), std::floor (q.getBottom() - h), q.getWidth(), 1.0f);
                }
            }
        }
    }
    if (mode == Sequencer::Arp) drawText (g, "The arpeggiator takes its pitches from the chord you hold. The other lanes shape each step.", notes, 10, hot, juce::Justification::centred, true);
    if (mode == Sequencer::Off) drawText (g, "Sequencer is off. Choose Sequencer or Arpeggiator above, then hold a key.", notes.withHeight (26), 10, hot, juce::Justification::centred, true);

    if (hoverStep >= 0 && hoverLane >= laneVel && hoverStep < columns)
    {
        const float v = pat.get (hoverLane, hoverStep);
        const auto s = hoverLane == laneRatchet ? "x" + juce::String ((int) v) : juce::String (juce::roundToInt (v * 100)) + "%";
        const auto c = cell (hoverLane, hoverStep);
        const auto tag = juce::Rectangle<float> (40, 16).withCentre ({ c.getCentreX(), c.getY() - 5 });
        g.setColour (screen); g.fillRect (tag); g.setColour (volt); g.drawRect (tag, 1.0f);
        drawText (g, s, tag, 10, hot);
    }
}

void StepGrid::edit (juce::Point<float> p)
{
    const auto r = lane (activeLane);
    const int s = juce::jlimit (0, columns - 1, (int) ((p.x - r.getX()) / r.getWidth() * (float) columns));
    auto& pat = ui.proc.pattern;
    const auto& info = laneInfo (activeLane);
    if (resetting) { pat.set (activeLane, s, activeLane == laneOn ? 0 : info.def); return; }
    const float up = juce::jlimit (0.0f, 1.0f, (r.getBottom() - 3 - p.y) / (r.getHeight() - 6));
    switch (activeLane)
    {
        case laneOn:   pat.set (laneOn, s, erasing ? 0.0f : 1.0f); break;
        case laneNote:
            if (mode == Sequencer::Arp) break;
            if (erasing) pat.set (laneOn, s, 0);
            else { pat.set (laneNote, s, 12.0f - std::floor ((p.y - r.getY()) / (r.getHeight() / 25.0f))); pat.set (laneOn, s, 1); }
            break;
        case laneMod:  { const float v = up * 2 - 1; pat.set (laneMod, s, std::abs (v) < 0.06f ? 0.0f : v); break; }
        default:       pat.set (activeLane, s, info.min + up * (info.max - info.min));
    }
    hoverStep = s; hoverLane = activeLane;
    repaint();
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    activeLane = -1;
    for (int l = 0; l < kNumLanes; ++l) if (lane (l).contains (e.position)) activeLane = l;
    if (activeLane < 0) return;
    ui.proc.beginEdit();
    resetting = e.mods.isPopupMenu();
    const auto r = lane (activeLane);
    const int s = juce::jlimit (0, columns - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) columns));
    const bool on = ui.proc.pattern.get (laneOn, s) > 0.5f;
    erasing = activeLane == laneOn ? on : activeLane == laneNote && on && juce::approximatelyEqual (ui.proc.pattern.get (laneNote, s), 12.0f - std::floor ((e.position.y - r.getY()) / (r.getHeight() / 25.0f)));
    edit (e.position);
}
void StepGrid::mouseDrag (const juce::MouseEvent& e) { if (activeLane >= 0) edit (e.position); }
void StepGrid::mouseUp (const juce::MouseEvent&)     { activeLane = -1; }
void StepGrid::mouseMove (const juce::MouseEvent& e)
{
    int l = -1, s = -1;
    for (int k = 0; k < kNumLanes; ++k) if (lane (k).contains (e.position)) { l = k; s = (int) ((e.position.x - (float) kLabel) / lane (k).getWidth() * (float) columns); }
    if (l != hoverLane || s != hoverStep) { hoverLane = l; hoverStep = s; repaint(); }
}
juce::String StepGrid::getTooltip()
{
    static const char* tips[] = { "Click to switch steps on or off. Drag to paint.", "Click or drag to place notes, relative to the key you hold. Click a note again to remove it.",
                                  "How hard each step plays.", "How long each step holds. Full height ties into the next step.", "How likely each step is to play.",
                                  "Repeats inside one step.", "Modulation sent by each step. Choose Step mod as a source in the router to use it." };
    return hoverLane >= 0 && activeLane < 0 ? juce::String (tips[hoverLane]) + " Right-click to reset." : juce::String();
}

// ---------------------------------------------------------------- Tracker
TrackerView::TrackerView (Ui& u) : Ticking (u), ui (u) { setTooltip ("The pattern as data. Click a step number to switch it on or off. Drag any value up or down to change it. Double-click to reset it."); }

juce::Rectangle<int> TrackerView::column (int l)
{
    static constexpr int x[] = { 4, 34, 84, 128, 172, 216, 256 }, w[] = { 28, 48, 42, 42, 42, 38, 55 };
    return { x[l], 0, w[l], 0 };
}
void TrackerView::find (juce::Point<int> p, int& l, int& s) const
{
    l = -1; s = (p.y - kHead) / kRow;
    if (p.y < kHead || s >= kMaxSteps) { s = -1; return; }
    for (int k = 0; k < kNumLanes; ++k) if (p.x >= column (k).getX() && p.x < column (k).getRight()) l = k;
}
void TrackerView::tick()
{
    const int st = (int) ui.proc.value ("seq_steps"), pl = ui.proc.currentStep(), m = (int) ui.proc.value ("seq_mode"), r = ui.proc.lastHeldNotes()[0] + (int) ui.proc.value ("seq_trans");
    const auto v = ui.proc.pattern.values();
    if (st != steps || pl != playing || m != mode || r != root || v != shown) { steps = st; playing = pl; mode = m; root = r; shown = v; repaint(); }
}
void TrackerView::paint (juce::Graphics& g)
{
    const auto& pat = ui.proc.pattern;
    g.fillAll (screen);
    static const char* heads[] = { "Row", "Note", "Vel", "Gate", "Prob", "Rtg", "Mod" };
    metal (g, { 0, 0, (float) getWidth(), (float) kHead }, gunHi, gunLo); bevel (g, { 0, 0, (float) getWidth(), (float) kHead }, true);
    for (int l = 0; l < kNumLanes; ++l) drawText (g, heads[l], column (l).withY (0).withHeight (kHead).toFloat(), 10, ink, juce::Justification::centred, true);

    const int key = (int) ui.proc.value ("seq_key"), scale = (int) ui.proc.value ("seq_scale");
    for (int s = 0; s < kMaxSteps; ++s)
    {
        const juce::Rectangle<float> row (0, (float) (kHead + s * kRow), (float) getWidth(), (float) kRow);
        const bool inside = s < steps, on = pat.get (laneOn, s) > 0.5f, now = s == playing;
        const float head = lights.aim (100 + s, now ? 1.0f : 0.0f, 1, motion::kTrail);
        if (! g.clipRegionIntersects (row.getSmallestIntegerContainer())) continue;
        if (s % 4 == 0 && head < 1) { g.setColour (cobalt.withAlpha (inside ? 0.30f : 0.10f)); g.fillRect (row); }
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
                default:          t = ! on ? "--" : juce::String (juce::roundToInt (v * 100)).paddedLeft ('0', 3);
            }
            auto col = l == laneOn ? (on ? rowInk : mute) : l == laneNote ? hot : l == laneMod ? violet : ice;
            if (! on && l != laneMod && l != laneOn) col = mute;
            if (l == laneMod && t == "...") col = mute;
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
    int l, s; find (e.getPosition(), l, s);
    if (l != hoverLane || s != hoverStep) { hoverLane = l; hoverStep = s; repaint(); }
    setMouseCursor (l > laneOn && s >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}
void TrackerView::mouseDown (const juce::MouseEvent& e)
{
    find (e.getPosition(), dragLane, dragStep);
    if (dragStep < 0 || dragLane < 0) { dragLane = -1; return; }
    ui.proc.beginEdit();
    auto& pat = ui.proc.pattern;
    if (dragLane == laneOn) { pat.set (laneOn, dragStep, pat.get (laneOn, dragStep) > 0.5f ? 0.0f : 1.0f); dragLane = -1; return; }
    dragStart = pat.get (dragLane, dragStep);
}
void TrackerView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLane <= laneOn || std::abs (e.getDistanceFromDragStartY()) < 3) return;
    const auto& info = laneInfo (dragLane);
    ui.proc.pattern.set (dragLane, dragStep, dragStart - (float) e.getDistanceFromDragStartY() * (info.max - info.min) / (info.whole ? 160.0f : 110.0f));
    if (dragLane != laneMod) ui.proc.pattern.set (laneOn, dragStep, 1);
}
void TrackerView::mouseDoubleClick (const juce::MouseEvent& e)
{
    int l, s; find (e.getPosition(), l, s);
    if (l > laneOn && s >= 0) ui.proc.pattern.set (l, s, laneInfo (l).def);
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

// -------------------------------------------------------------------- Page
SeqPage::SeqPage (Ui& u)
    : ui (u), mode (u, "seq_mode", { "Off", "Sequencer", "Arpeggiator" }), rate (u, "seq_rate"), direction (u, "seq_dir"), key (u, "seq_key"), scale (u, "seq_scale"),
      steps (u, "seq_steps", "Steps"), octaves (u, "seq_oct", "Octaves"), transpose (u, "seq_trans", "Transpose"), swing (u, "seq_swing", "Swing"), gate (u, "seq_gate", "Gate"),
      latch (u, "seq_latch", "Latch"),
      presets ("Pattern presets", "Save and load patterns separately from sounds.", [this] { ui.openBrowser (Kind::Seq, {}); }),
      randomise ("Randomise", "Write a new random pattern.", [this] { ui.proc.randomise (Kind::Seq); }),
      clear ("Clear", "Reset the pattern to straight steps.", [this] { ui.proc.initialise (Kind::Seq); }),
      left ("<", "Shift the pattern one step earlier.", [this] { shift (1); }),
      right (">", "Shift the pattern one step later.", [this] { shift (-1); }),
      twice ("Double", "Copy the pattern after itself, up to 32 steps.", [this]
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
      drag (u), grid (u), tracker (u)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &rate, &direction, &key, &scale, &steps, &octaves, &transpose, &swing, &gate, &latch,
                                                                       &presets, &randomise, &clear, &left, &right, &twice, &save, &drag, &grid, &tracker }) addAndMakeVisible (c);
}
void SeqPage::shift (int by)
{
    ui.proc.beginEdit();
    const int n = (int) ui.proc.value ("seq_steps");
    const auto v = ui.proc.pattern.values();
    for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < n; ++s) ui.proc.pattern.set (l, s, v[(size_t) l][(size_t) ((s + by + n) % n)]);
}
void SeqPage::resized()
{
    backdrop.invalidate();
    mode.setBounds (11, 25, 276, 22);
    presets.setBounds (11, 62, 118, 22); randomise.setBounds (131, 62, 90, 22); clear.setBounds (223, 62, 64, 22);
    rate.setBounds (302, 33, 84, 19);      direction.setBounds (392, 33, 116, 19);
    key.setBounds (302, 68, 54, 19);       scale.setBounds (362, 68, 146, 19);
    Knob* ks[] = { &steps, &octaves, &transpose, &swing, &gate };
    for (int i = 0; i < 5; ++i) ks[i]->setBounds (522 + i * 67, 22, 64, 70);
    latch.setBounds (870, 24, 70, 20);
    left.setBounds (872, 62, 34, 22); right.setBounds (908, 62, 34, 22); twice.setBounds (944, 62, 74, 22);
    drag.setBounds (1034, 24, 196, 30); save.setBounds (1034, 62, 196, 22);
    grid.setBounds (10, 121, 896, 532);
    tracker.setBounds (917, 120, 315, 531);
}
void SeqPage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        const std::pair<const char*, juce::Rectangle<float>> windows[] = { { "Pattern player", { 4, 4, 290, 92 } }, { "Clock and scale", { 298, 4, 216, 92 } }, { "Shape", { 518, 4, 344, 92 } },
            { "Edit", { 866, 4, 158, 92 } }, { "MIDI out", { 1028, 4, 208, 92 } }, { "Step grid", { 4, 100, 904, 556 } }, { "Pattern data", { 912, 100, 324, 556 } } };
        for (const auto& [n, r] : windows) window (b, r, n);
        well (b, { 522, 21, 336, 71 });
        const std::pair<const char*, juce::Point<float>> names[] = { { "Rate", { 303, 21 } }, { "Direction", { 393, 21 } }, { "Key", { 303, 56 } }, { "Scale", { 363, 56 } } };
        for (const auto& [n, at] : names) drawText (b, n, { at.x, at.y, 90, 11 }, 10, label, juce::Justification::centredLeft);
        drawText (b, "Shift", { 873, 49, 68, 11 }, 10, label); 
    });
}
} // namespace ht
