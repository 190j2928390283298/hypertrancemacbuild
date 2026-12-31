#include "PluginEditor.h"
#include "Halo.h"
#include "LfoEditor.h"
#include "SampleEditor.h"
#include "Skin.h"
#include "Light.h"

namespace ht
{
using namespace theme;

// ------------------------------------------------------------------ Wheel
void Wheel::send (float v)
{
    value = juce::jlimit (0.0f, 1.0f, v);
    if (pitch) proc.movePitchWheel (juce::roundToInt (value * 16384)); else proc.moveModWheel (juce::roundToInt (value * 127));
    repaint();
    if (moved) moved();
}
void Wheel::mouseDrag (const juce::MouseEvent& e)
{
    const float travel = (lastY - e.position.y) / (float) juce::jmax (1, getHeight());
    lastY = e.position.y;
    send (e.mods.isShiftDown() ? value + travel * 0.1f : fine ? value + travel : 1.0f - e.position.y / (float) juce::jmax (1, getHeight()));
    fine = e.mods.isShiftDown() || (fine && std::abs (value - (1.0f - e.position.y / (float) juce::jmax (1, getHeight()))) > 0.02f);     // no jump when Shift is let go
}
void Wheel::follow()
{
    // Only a change the engine reports is news. Just after our own wheel is let go, it is still catching up with that.
    if (! pitch || (! isMouseButtonDown() && juce::Time::getMillisecondCounter() - let < 250)) return;
    const float now = proc.pitchBend(); const bool news = ! juce::exactlyEqual (std::exchange (heard, now), now);
    if (isMouseButtonDown() || ! news) return;
    value = 0.5f + 0.5f * now; repaint();
}
// Worked out from the MIDI value that is sent, so it is what the synth really does with it
float Wheel::bend() const { return (float) (juce::jlimit (0, 16383, juce::roundToInt (value * 16384)) - 8192) / 8192.0f; }
void Wheel::paint (juce::Graphics& g)
{
    auto& feel = motion::feel (*this); const auto r = getLocalBounds().toFloat();
    skin().wheel (g, r, feel.follow (value, isMouseButtonDown()));
    light::glint (g, light::box (r.reduced (3)), 0.5f, r.getWidth() * 1.6f, juce::Colours::white, 0.16f * feel.over (isMouseOverOrDragging()) + 0.12f * feel.down (isMouseButtonDown()));
}

// ----------------------------------------------------------- Bend readout
BendReadout::BendReadout (Ui& u, Wheel& w) : Ticking (u), ui (u), wheel (w)
{
    setTitle ("Pitch bend range"); setMouseClickGrabsKeyboardFocus (false);
    wheel.moved = [this] { tick(); };
}
float BendReadout::semitones() const { const float b = wheel.bend(); return b * ui.proc.bendRange (b >= 0); }
juce::String BendReadout::text (float st)
{
    const int cents = juce::roundToInt (st * 100);
    return (cents > 0 ? "+" : cents < 0 ? "-" : "") + juce::String (std::abs (cents) / 100) + "." + juce::String (std::abs (cents) % 100).paddedLeft ('0', 2);
}
int BendReadout::range (bool isUp) const { return juce::roundToInt (ui.proc.bendRange (isUp)); }
void BendReadout::setRange (bool isUp, int st)
{
    st = juce::jlimit (0, kMost, st); if (st == range (isUp)) return;
    auto put = [this] (const char* id, int v) { auto& p = *ui.proc.apvts.getParameter (id); p.setValueNotifyingHost (p.convertTo0to1 ((float) v)); };
    if (isUp && ui.proc.value ("bend_down") < -0.5f) put ("bend_down", range (false));       // until now it went by the range up. It keeps the width it had
    put (isUp ? "bend" : "bend_down", st); tick();
}
juce::Rectangle<int> BendReadout::area (Part p) const { return p == up ? juce::Rectangle<int> (0, 0, getWidth(), 19) : p == down ? juce::Rectangle<int> (0, getHeight() - 19, getWidth(), 19) : p == reading ? getLocalBounds().reduced (0, 19) : juce::Rectangle<int>(); }
BendReadout::Part BendReadout::partAt (juce::Point<int> p) const { for (auto k : { up, down }) if (area (k).contains (p)) return k; return none; }
juce::String BendReadout::getTooltip()
{
    const auto k = held != none ? held : over; if (k == up || k == down) return juce::String ("How far the wheel raises the pitch: ").replace ("raises", k == up ? "raises" : "lowers") + juce::String (range (k == up)) + " semitones. Drag " + (k == up ? "up" : "down") + " for more, or click for a list. The two ranges are independent.";
    return "How far the wheel is bending the pitch, in semitones. 0.50 is half a semitone, or 50 cents. Above and below are the furthest it can go.";
}
void BendReadout::mouseMove (const juce::MouseEvent& e)
{
    const auto now = partAt (e.getPosition()); if (now == over) return;
    over = now; setMouseCursor (now == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::UpDownResizeCursor); repaint();
}
void BendReadout::mouseDown (const juce::MouseEvent& e)
{
    const auto k = partAt (e.getPosition()); if (k == none) return;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m; m.addSectionHeader ("Pitch bend range"); const auto safe = juce::Component::SafePointer<BendReadout> (this);
        for (int st : { 1, 2, 5, 7, 12 }) m.addItem ("Both ways " + juce::String (st), true, range (true) == st && range (false) == st, [safe, st] { if (safe != nullptr) { safe->ui.proc.beginEdit(); safe->setRange (true, st); safe->setRange (false, st); } });
        ContextMenu::rightClick (*this, e, m, 0, e.getPosition()); return;
    }
    held = k; grabbed = range (k == up); turned = false; repaint();
}
void BendReadout::mouseDrag (const juce::MouseEvent& e)
{
    if (held == none) return;
    e.source.enableUnboundedMouseMovement (true, true);                                                         // the lower one often sits near the bottom of the screen: the drag goes on past the edge
    const float away = (float) e.getDistanceFromDragStartY() * (held == up ? -1.0f : 1.0f);                    // each range grows the way it bends: up for the upper, down for the lower
    const int st = juce::jlimit (0, kMost, grabbed + juce::roundToInt (away / 9.0f)); if (st == range (held == up)) return;
    if (! std::exchange (turned, true)) ui.proc.beginEdit();
    setRange (held == up, st);
}
void BendReadout::mouseUp (const juce::MouseEvent& e)
{
    const auto k = std::exchange (held, none); repaint();
    if (k != none && ! turned && e.getDistanceFromDragStart() < 4) choose (k == up);
}
void BendReadout::choose (bool isUp)
{
    juce::PopupMenu m; m.addSectionHeader (isUp ? "Bend up by" : "Bend down by"); const auto safe = juce::Component::SafePointer<BendReadout> (this);
    for (int st = kMost; st >= 0; --st) m.addItem (juce::String (st) + (st == 1 ? " semitone" : " semitones"), true, st == range (isUp), [safe, isUp, st] { if (safe != nullptr && st != safe->range (isUp)) { safe->ui.proc.beginEdit(); safe->setRange (isUp, st); } });
    m.setLookAndFeel (&getLookAndFeel()); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (area (isUp ? up : down))));
}
void BendReadout::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto k = partAt (e.getPosition()); if (k == none || held != none || ui.proc.prefs->wheel.load() == 0 || std::abs (w.deltaY) < 1.0e-4f) return;
    const int st = range (k == up) + (((w.isReversed ? -w.deltaY : w.deltaY) > 0) == (k == up) ? 1 : -1); if (st < 0 || st > kMost) return;
    if (wheelAge <= 0) ui.proc.beginEdit();                                                         // a turn of the wheel is one step to undo
    wheelAge = 20; setRange (k == up, st);
}
void BendReadout::tick()
{
    wheel.follow(); if (wheelAge > 0) --wheelAge;
    const float now = semitones(); const int u = range (true), d = range (false);
    if (u != shownUp || d != shownDown || std::abs (now - shown) > 0.0005f) { shown = now; shownUp = u; shownDown = d; repaint(); }
}
void BendReadout::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(); const int cents = juce::roundToInt (shown * 100);
    for (auto k : { up, down })
    {
        const auto r = area (k).toFloat(); const bool lit = k == up ? cents > 0 : cents < 0, near_ = k == (held != none ? held : over);
        g.setColour ((near_ ? volt : cobalt).withAlpha (near_ ? 0.75f : 0.45f)); g.fillRect (r.reduced (2, 1)); if (near_) { g.setColour (ice); g.drawRect (r.reduced (2, 1), 1.0f); }
        arrow (g, { 11, r.getCentreY() }, k == up ? 0 : 2, lit ? hot : near_ ? juce::Colours::white : ice);
        drawText (g, (k == up ? "+" : "-") + juce::String (k == up ? shownUp : shownDown), r.withTrimmedLeft (18).withTrimmedRight (4), 10, lit ? hot : juce::Colours::white, juce::Justification::centredRight, true);
    }
    drawText (g, text (shown), { 0, h * 0.5f - 13, w, 13 }, 10, cents == 0 ? read : hot, juce::Justification::centred, true);
    drawText (g, "semi", { 0, h * 0.5f, w, 12 }, 10, faint, juce::Justification::centred);
    glass (g, { 0, 0, w, h });
}

// --------------------------------------------------------------- Analyser
void Analyser::tick()
{
    ui.proc.readScope (data.data(), 2048);
    for (int i = 0; i < 2048; ++i) data[(size_t) i] *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 2048);
    std::fill (data.begin() + 2048, data.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (data.data(), true);
    bool any = false;
    const float binHz = (float) juce::jmax (1.0, ui.proc.getSampleRate()) / 2048;
    for (int b = 0; b < kBars; ++b)
    {
        const float f0 = 40 * std::pow (400.0f, (float) b / kBars), f1 = 40 * std::pow (400.0f, (float) (b + 1) / kBars);
        float m = 0;
        for (int i = juce::jmax (1, (int) (f0 / binHz)); i <= juce::jmin (1023, juce::jmax ((int) (f0 / binHz), (int) (f1 / binHz))); ++i) m = juce::jmax (m, data[(size_t) i]);
        const float level = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (m / 512, -90.0f) + 58 + 8 * (float) b / kBars) / 58);
        auto& v = bars[(size_t) b]; auto& c = caps[(size_t) b]; auto& f = fall[(size_t) b];
        v = juce::jmax (level, v - 0.07f);
        if (v >= c) { c = v; f = 0; } else { f += 0.0022f; c = juce::jmax (0.0f, c - f); }
        any = any || c > 0;
    }
    if (any || ! idle) repaint();
    idle = ! any;
}
void Analyser::paint (juce::Graphics& g)
{
    const int rows = getHeight() / 3;
    for (int b = 0; b < kBars; ++b)
    {
        const float x = (float) b * 5;
        const int h = juce::roundToInt (bars[(size_t) b] * (float) rows);
        for (int k = 0; k < rows; ++k)
        {
            g.setColour (k < h ? cobalt.interpolatedWith (ice, (float) k / (float) rows) : cobaltLo.withAlpha (0.55f));
            g.fillRect (x, (float) (getHeight() - k * 3 - 2), 4.0f, k < h ? 2.0f : 1.0f);
        }
        if (caps[(size_t) b] > 0.01f) { g.setColour (hot); g.fillRect (x, (float) (getHeight() - juce::jmin (rows - 1, juce::roundToInt (caps[(size_t) b] * (float) rows)) * 3 - 2), 4.0f, 1.0f); }
    }
}

// --------------------------------------------------------------- Keyboard
Keyboard::Keyboard (juce::MidiKeyboardState& s, Orientation o) : MidiKeyboardComponent (s, o) { setWantsKeyboardFocus (false); setTyping (false); }
void Keyboard::setTyping (bool on)
{
    clearKeyMappings();                                   // also stops the notes that are down
    typing = on;
    if (on) for (int i = 0; i < 16; ++i) setKeyPressForNote ({ "awsedftgyhujkolp"[i], 0, 0 }, i);
    if (on) setKeyPressForNote ({ ';', 0, 0 }, 16);
}
template <typename Draw>
static void glow (juce::Graphics& g, juce::Rectangle<float> r, float lamp, Draw&& draw)
{
    if (lamp < 1) draw (false);
    if (lamp <= 0) return;
    if (lamp >= 1) { draw (true); return; }
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (r.toNearestInt()); g.beginTransparencyLayer (lamp); draw (true); g.endTransparencyLayer();
}
void Keyboard::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour)
{
    const auto name = note % 12 == 0 ? juce::MidiMessage::getMidiNoteName (note, true, true, 4) : juce::String(); const auto k = r.toNearestIntEdges().toFloat();
    glow (g, k, lights.aim (note, down ? 1.0f : 0.0f, 1, motion::kLampOff), [&] (bool lit) { skin().whiteKey (g, k, lit, over, name); });
}
void Keyboard::drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour)
{
    const auto k = r.toNearestIntEdges().toFloat();
    glow (g, k, lights.aim (note, down ? 1.0f : 0.0f, 1, motion::kLampOff), [&] (bool lit) { skin().blackKey (g, k, lit, over); });
}

// ----------------------------------------------------------------- Header
Header::Header (Ui& u, std::function<void (int)> showTab, std::function<void()> replayIntro, std::function<void()> showOptions)
    : Ticking (u), ui (u), replay (std::move (replayIntro)),
      osc ("Oscillators", "", [showTab] { showTab (0); }), core ("Core", "Engine Core: a sphere of tuned resonators between the oscillators and the effects.", [showTab] { showTab (4); }), fx ("Effects", "", [showTab] { showTab (1); }), seq ("Sequencer", "", [showTab] { showTab (2); }), matrix ("Matrix", "Choose what moves what.", [showTab] { showTab (3); }),
      previous ("<", "Previous patch.", [this] { ui.replacing ([this] { ui.bank.step (-1); }); }), next (">", "Next patch.", [this] { ui.replacing ([this] { ui.bank.step (1); }); }),
      preset ("", "Browse patches.", [this] { ui.openBrowser (Kind::Patch, {}); }),
      save ("Save", "Save this patch under a new name.", [this] { ui.openBrowser (Kind::Patch, {}); }),
      undo ("Undo", juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX ? "Undo the last change. Cmd+Z does the same." : "Undo the last change. Ctrl+Z does the same.", [this] { ui.proc.undo(); }), redo ("Redo", juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX ? "Bring back what was undone. Cmd+Shift+Z does the same." : "Bring back what was undone. Ctrl+Shift+Z and Ctrl+Y do the same.", [this] { ui.proc.redo(); }),
      random ("Randomize", "Create a new random patch. The sequence stays, and Undo brings the old sound back.", [this] { ui.replacing ([this] { ui.proc.randomise (Kind::Patch); }); }),
      init ("Init", "Start from a plain patch. A sequence of your own stays; one that belongs to the present sound goes with it.", [this] { ui.replacing ([this] { ui.proc.initialise (Kind::Patch); }); }),
      options ("Options", "Opens the settings window. Click again to close it.", std::move (showOptions)), analyser (u)
{
    for (auto* b : { &osc, &core, &fx, &seq, &matrix, &previous, &next, &preset, &save, &undo, &redo, &random, &init, &options }) addAndMakeVisible (b);
    addAndMakeVisible (analyser);
    preset.getProperties().set ("bare", true);
    for (const auto& [b, t] : { std::pair (&osc, 0), std::pair (&core, 4), std::pair (&fx, 1), std::pair (&seq, 2), std::pair (&matrix, 3) }) b->getProperties().set ("tab", t);      // a source that is dragged over one opens its page
    setTab (0);
}
void Header::setTab (int t) { osc.setToggleState (t == 0, juce::dontSendNotification); fx.setToggleState (t == 1, juce::dontSendNotification); seq.setToggleState (t == 2, juce::dontSendNotification); matrix.setToggleState (t == 3, juce::dontSendNotification); core.setToggleState (t == 4, juce::dontSendNotification); }
void Header::resized()
{
    backdrop.invalidate();
    int x = 322;
    const std::pair<juce::Component*, int> tabs[] = { { &osc, 78 }, { &core, 42 }, { &fx, 54 }, { &seq, 69 }, { &matrix, 47 } };
    for (const auto& [c, w] : tabs) { c->setBounds (x, 7, w, 25); x += w + 1; }
    x = 322;
    const std::pair<juce::Component*, int> row[] = { { &undo, 46 }, { &redo, 46 }, { &init, 42 }, { &random, 88 }, { &options, 67 } };
    for (const auto& [c, w] : row) { c->setBounds (x, 36, w, 21); x += w + 1; }
    analyser.setBounds (632, 13, 130, 39);
    preset.setBounds (822, 10, 326, 24);
    previous.setBounds (1158, 8, 35, 23); next.setBounds (1194, 8, 35, 23); save.setBounds (1158, 33, 71, 23);
}
void Header::mouseDown (const juce::MouseEvent& e) { if (e.x < 314) replay(); }
void Header::tick()
{
    // A lamp on the Sequencer tab: off, on and waiting, or on and playing
    if (const int now = ui.proc.value ("seq_mode") < 0.5f ? 0 : ui.proc.currentStep() < 0 ? 1 : 2; now != seqLamp) { seqLamp = now; seq.getProperties().set ("lamp", now); seq.repaint(); }
    preset.setButtonText (ui.proc.presetName);
    undo.setEnabled (ui.proc.canUndo()); redo.setEnabled (ui.proc.canRedo());
    const float m = juce::jmax (ui.proc.peak.load(), meter * 0.86f);
    if (ui.frame % 6 == 0) { cpu = juce::roundToInt (ui.proc.cpuLoad() * 100); voices = ui.proc.activeVoices(); }
    if (ui.frame % 6 == 0 || std::abs (m - meter) > 0.002f) repaint (766, 8, 388, 48);
    meter = m;
}
void Header::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b) { skin().header (b, getLocalBounds().toFloat()); });
    const int number = ui.bank.numberOf (ui.proc.presetName);
    drawText (g, number > 0 ? juce::String (number).paddedLeft ('0', 3) : juce::String ("---"), { 772, 10, 40, 24 }, 20, volt, juce::Justification::centredLeft, true);
    const float db = juce::Decibels::gainToDecibels (meter, -60.0f);
    auto field = [&g] (const char* name, const juce::String& v, float x) { drawText (g, name, { x, 41, 60, 12 }, 10, faint, juce::Justification::centredLeft); drawText (g, v, { x + textWidth (name, 10) + 4, 41, 60, 12 }, 10, hot, juce::Justification::centredLeft, true); };
    field ("BPM", juce::String (ui.proc.hostBpm(), 1), 772);
    field ("Voices", juce::String (voices).paddedLeft ('0', 2) + "/" + juce::String ((int) ui.proc.value ("polyphony")).paddedLeft ('0', 2), 844);
    field ("CPU", juce::String (cpu).paddedLeft ('0', 2) + "%", 936);
    field ("Peak", db <= -59 ? juce::String ("-inf") : juce::String (db, 1), 998);
    ladder (g, { 1064, 43, 84, 8 }, juce::jlimit (0.0f, 1.0f, (db + 48) / 51), false);
    glass (g, { 624, 4, 532, 56 });
}

// ----------------------------------------------------------------- Footer
MacroTag::MacroTag (Ui& u, int s) : Ticking (u), ui (u), source (s)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor); setMouseClickGrabsKeyboardFocus (false); setTitle (choices::sources()[s] + " targets");
    setTooltip ("Drag this onto a knob, and " + choices::sources()[s] + " will move it. One macro can move many knobs. To reach a knob on another page, wait over that page's button on the way.");
}
void MacroTag::tick()
{
    const float wanted = (ui.sources >> source & 1u) ? 1.0f : isMouseOver() ? 0.6f : 0.0f; if (std::abs (wanted - link) > 0.01f) { link += (wanted - link) * 0.45f; if (std::abs (wanted - link) < 0.02f) link = wanted; repaint(); }
    if (ui.frame % 5 == 0) if (const auto t = describeModulation (ui.proc, source); t != targets) { targets = t; repaint(); }
}
void MacroTag::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const auto own = sourceColour (source); const bool used = targets.isNotEmpty(), over = isMouseOver() || isMouseButtonDown();
    g.setColour (used ? own : steel); g.fillRect (1.0f, 1.0f, 3.0f, 10.0f);
    const auto box = r.withTrimmedLeft (7); auto text = used ? targets : juce::String ("not used"); const auto list = juce::StringArray::fromTokens (targets, ",", {});
    if (used && list.size() > 1) { const auto more = " +" + juce::String (list.size() - 1); auto first = list[0].trim(); while (first.length() > 3 && textWidth (first + more, 10, true) > box.getWidth()) first = first.dropLastCharacters (1).trimEnd(); text = first + more; }
    drawText (g, text, box, 10, used ? own.interpolatedWith (juce::Colours::white, over ? 0.8f : 0.35f) : juce::Colour (over ? 0xffc4cede : 0xff66728a), juce::Justification::centredLeft, used);
    if (link > 0.01f) { g.setColour (own.withAlpha (link)); g.drawRect (r, 1.0f); }
}

Footer::Footer (Ui& u) : Ticking (u), ui (u), pitch (u.proc, true), mod (u.proc, false), bend (u, pitch),
      typing ("Off", "Plays notes from the computer keyboard: A to ; are the white keys, W to P the black ones. Leave it off to keep your DAW's shortcuts and its own virtual keyboard working while this window is in front.", [this] { ui.playFromKeyboard (! ui.keysOn); }),
      keys (u.proc.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    addAndMakeVisible (pitch); addAndMakeVisible (mod); addAndMakeVisible (bend); addAndMakeVisible (typing);
    typing.setTitle ("Play from the computer keyboard");
    setMouseClickGrabsKeyboardFocus (false);
    for (int i = 1; i <= 4; ++i)
    {
        auto* k = macros.add (new Knob (u, "macro" + juce::String (i), "Macro " + juce::String (i)));
        k->setTooltip ("Moves everything the router assigns to this macro. Drag its name, or the line below that lists its targets, onto a knob to add that knob."); k->labelSource = 11 + i;
        addAndMakeVisible (k); addAndMakeVisible (tags.add (new MacroTag (u, 11 + i)));
    }
    using K = juce::MidiKeyboardComponent;
    keys.setAvailableRange (24, 96); keys.setBlackNoteLengthProportion (0.62f); keys.setOctaveForMiddleC (4); keys.setScrollButtonsVisible (false);
    keys.setColour (K::shadowColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (keys);
}
void Footer::resized()
{
    backdrop.invalidate();
    pitch.setBounds (12, 10, 24, 68); bend.setBounds (38, 10, 47, 68); mod.setBounds (88, 10, 24, 68);
    typing.setBounds (467, 36, 46, 21);
    for (int i = 0; i < 4; ++i) { macros[i]->setBounds (126 + i * 84, 7, 80, 60); tags[i]->setBounds (126 + i * 84, 69, 77, 12); }
    keys.setBounds (526, 9, 700, 70);
    keys.setKeyWidth (700.0f / 43.0f);
}
void Footer::tick()
{
    if (const int now = ui.keysOn ? ui.keysLive ? 2 : 1 : 0; now != shownTyping)
    {
        shownTyping = now; typing.setButtonText (now ? "On" : "Off"); typing.setToggleState (now > 0, juce::dontSendNotification); repaint (461, 5, 58, 78);
    }
}
void Footer::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b) { skin().footer (b, getLocalBounds().toFloat()); });
    drawText (g, "Type to", { 461, 10, 58, 12 }, 10, wellLabel); drawText (g, "play", { 461, 21, 58, 12 }, 10, wellLabel);
    if (ui.keysOn) drawText (g, ui.keysLive ? "A to ;" : "Click me", { 461, 63, 58, 12 }, 10, ui.keysLive ? wellValue : wellLabel);
}

// ----------------------------------------------------------------- Editor
Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p), ui (p), oscPage (ui), deck (ui), corePage (ui), fxPage (ui), seqPage (ui), matrixPage (ui)
{
    if (! proc.settings().needsToBeSaved()) { proc.settings().reload(); proc.prefs->reload(); }      // another program may have saved since
    setLookAndFeel (&look);
    ui.openBrowser = [this] (Kind k, juce::String unit) { openBrowser (k, unit); };
    ui.openTableEditor = [this] (int osc) { openTableEditor (osc); };
    ui.openLfoEditor = [this] (int lfo) { openLfoEditor (lfo); };
    ui.openSampleEditor = [this] { openSampleEditor(); };
    ui.openCurveEditor = [this] (int unit, int slot) { openCurveEditor (unit, slot); };
    ui.openEqEditor = [this] (int unit, int band) { openEqEditor (unit, band); };
    ui.openMatrix = [this] (int dest) { closeOverlay(); showTab (3); matrixPage.focusDestination (dest); };
    ui.typingDone = [this] { settleKeyboard(); };
    ui.replacing = [this] (std::function<void()> go)
    {
        if (proc.prefs->confirmLoad.load() == 0 || ! proc.modified()) { go(); return; }
        if (question != nullptr) return;
        question = new juce::AlertWindow ({}, proc.presetName + " has changes that are not saved.", juce::MessageBoxIconType::NoIcon, this);
        question->setComponentID ("Replace this sound?"); question->setTitle ("Replace this sound?"); question->setLookAndFeel (&look);
        question->addButton ("Replace", 1, juce::KeyPress (juce::KeyPress::returnKey)); question->addButton ("Keep it", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        question->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Editor> (this), go] (int answer) { if (safe != nullptr && answer == 1) go(); }), true);
    };
    ui.confirm = [this] (const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()> go)
    {
        if (question != nullptr) return;
        question = new juce::AlertWindow ({}, message, juce::MessageBoxIconType::NoIcon, this); question->setComponentID (title); question->setTitle (title); question->setLookAndFeel (&look);
        question->addButton (yes, 1, juce::KeyPress (juce::KeyPress::returnKey)); question->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        question->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Editor> (this), go] (int answer) { if (safe != nullptr && answer == 1) go(); }), true);
    };
    ui.playFromKeyboard = [this] (bool on) { proc.settings().setValue (standalone() ? "typeToPlayApp" : "typeToPlay", on); proc.settings().saveIfNeeded(); setTyping (on); settleKeyboard(); };
    header = std::make_unique<Header> (ui, [this] (int t) { closeOverlay(); showTab (t); }, [this] { playIntro(); }, [this] { toggleSettings(); });
    footer = std::make_unique<Footer> (ui);

    addAndMakeVisible (content);
    content.setBounds (0, 0, kWidth, kHeight); content.getProperties().set ("menuStage", true);
    content.addAndMakeVisible (*header); header->setBounds (0, 0, kWidth, kHeader);
    content.addAndMakeVisible (*footer); footer->setBounds (0, kHeight - kFooter, kWidth, kFooter);
    for (juce::Component* c : { (juce::Component*) &oscPage, (juce::Component*) &corePage, (juce::Component*) &fxPage, (juce::Component*) &seqPage, (juce::Component*) &matrixPage }) { content.addChildComponent (c); c->setBounds (0, kHeader, kWidth, kPage); theme::Halo::attach (*c); }
    content.addChildComponent (deck); deck.setBounds (0, kHeader + ModDeck::kTop, kWidth, ModDeck::kTall); theme::Halo::attach (deck); deck.setMouseClickGrabsKeyboardFocus (false);
    theme::Halo::attach (*header); theme::Halo::attach (*footer);
    content.addChildComponent (patcher); patcher.setBounds (content.getLocalBounds());
    const int start = proc.prefs->startTab.load(); showTab (start == 5 ? juce::jlimit (0, 4, proc.settings().getIntValue ("lastTab", 0)) : juce::jlimit (0, 4, start));

    // The keyboard belongs to the host. Only what is typed into, or steered with keys, takes it on a click: text boxes,
    // the preset list, an open panel and the cables. The keys those do not use themselves go on to the host.
    setWantsKeyboardFocus (true);                          // so if the host hands over the focus, it lands here and not on a control
    setMouseClickGrabsKeyboardFocus (false);
    for (juce::Component* c : { (juce::Component*) &content, (juce::Component*) header.get(), (juce::Component*) &oscPage, (juce::Component*) &corePage, (juce::Component*) &fxPage, (juce::Component*) &seqPage, (juce::Component*) &matrixPage }) c->setMouseClickGrabsKeyboardFocus (false);
    addMouseListener (this, true);
    setTyping (proc.settings().getBoolValue (standalone() ? "typeToPlayApp" : "typeToPlay", standalone()));

    setResizable (true, true);
    double scale = proc.prefs->rememberSize.load() != 0 ? proc.settings().getDoubleValue ("scale", 1.0) : 1.0;
    if (const auto area = juce::Desktop::getInstance().getDisplays().getTotalBounds (true); ! area.isEmpty())
        scale = juce::jmin (scale, 0.94 * area.getWidth() / kWidth, 0.88 * area.getHeight() / kHeight);
    scale = juce::jlimit (0.5, 2.0, scale);
    applyPrefs();
    setSize (juce::roundToInt (kWidth * scale), juce::roundToInt (bottom() * scale));
    startTimerHz (10);

    // "session" plays the intro once per DAW launch, however many instances are opened.
    static bool playedThisSession = false;
    const auto when = proc.settings().getValue ("intro", "session");
    if (when == "always" || (when == "session" && ! playedThisSession))
    {
        playedThisSession = true;
        playIntro();
    }
    undoKeys = std::make_unique<UndoKeys> (*this, [this] (bool redo) { return undoKey (redo); });
}
Editor::~Editor()
{
    undoKeys.reset();
    stopTimer(); ContextMenu::dismiss(); options.reset(); question.deleteAndZero();
    proc.stopIntroSound();
    if (proc.prefs->startTab.load() == 5) proc.settings().setValue ("lastTab", tab);
    proc.settings().setValue ("scale", (double) getWidth() / kWidth);
    proc.settings().saveIfNeeded();
    juce::PopupMenu::dismissAllActiveMenus();
    curtain.reset(); collapse.reset(); intro.reset(); overlay.reset();
    ui.typingDone = nullptr;
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}
void Editor::resized() { content.setTransform (juce::AffineTransform::scale ((float) getWidth() / kWidth, (float) getHeight() / (float) bottom())); }

void Editor::showTab (int t)
{
    juce::Component* pages[] = { &oscPage, &fxPage, &seqPage, &matrixPage, &corePage };
    if (! pages[t]->isVisible()) motion::rest (*pages[t]);
    oscPage.setVisible (t == 0); fxPage.setVisible (t == 1); seqPage.setVisible (t == 2); matrixPage.setVisible (t == 3); corePage.setVisible (t == 4); deck.setVisible (t == tabOsc || t == tabFx);
    header->setTab (t); tab = t;
}
void Editor::closeOverlay()
{
    if (overlay == nullptr) return;
    curtain.reset();
    overlay->setVisible (false);
    matrixPage.wake();
    if (isShowing() && ! motion::reduced())
    {
        collapse = std::make_unique<motion::Collapse> (overlay->getHeight() < kPage ? overlay->getBounds().reduced (4, 3) : juce::Rectangle<int> (0, kHeader, kWidth, kPage).reduced (60, 26), [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->collapse.reset(); });
        content.addAndMakeVisible (*collapse); collapse->setBounds (0, 0, kWidth, bottom());
    }
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::Component> (overlay.release())] {});    // may be called from inside the overlay
    settleKeyboard();
}

// --------------------------------------------------------------- Computer keyboard
void Editor::setTyping (bool on)
{
    ui.keysOn = on;
    footer->keyboard().setTyping (on);
    focusMoved();
}
bool Editor::writing() const { return dynamic_cast<juce::TextInputTarget*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr; }
void Editor::settleKeyboard()
{
    if (ui.keysOn && isShowing()) grabKeyboardFocus(); else giveKeyboardToHost (*this);
}
void Editor::mouseDown (const juce::MouseEvent& e)
{
    // By now a text box, list or panel that was clicked has taken the focus. If anything else was clicked, nobody needs it.
    auto* f = juce::Component::getCurrentlyFocusedComponent();
    if (f == nullptr || ! isParentOf (f) || ! (f == e.eventComponent || f->isParentOf (e.eventComponent))) settleKeyboard();
}
bool Editor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && patcher.active()) { patcher.cancel(); return true; }
    if (k == juce::KeyPress::escapeKey && ContextMenu::isOpen()) { ContextMenu::dismiss(); return true; }
    if (intro != nullptr && (standalone() || k == juce::KeyPress::escapeKey)) return intro->keyPressed (k);
    return ! writing() && footer->keyboard().typed (k);
}
bool Editor::undoKey (bool redo)
{
    if (writing() || intro != nullptr || ! isShowing() || ! (proc.canUndo() || proc.canRedo())) return false;      // a text box has an undo of its own, and without a history the key is the host's
    if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown() || juce::Component::getCurrentlyModalComponent() != nullptr) return true;      // not in the middle of a drag or a menu
    if (redo) proc.redo(); else proc.undo();
    return true;
}
bool Editor::keyStateChanged (bool down) { return ! writing() && footer->keyboard().typedStateChanged (down); }
void Editor::focusMoved()
{
    const bool live = ui.keysOn && hasKeyboardFocus (true) && ! writing();
    if (! live && ui.keysLive && footer != nullptr) footer->keyboard().letGo();                        // no note may hang when the window loses the keys
    ui.keysLive = live;
}
void Editor::openBrowser (Kind k, const juce::String& unit)
{
    closeOverlay();
    present (std::make_unique<Browser> (ui, k, unit, [this] { closeOverlay(); }));
}
// The panel is there and working from the first moment. For its first sixth of a second a picture of it
// unrolls on top, which passes every click through.
void Editor::present (std::unique_ptr<juce::Component> panel, int tall)
{
    collapse.reset();
    const juce::Rectangle<int> area (0, kHeader, kWidth, tall); const bool animate = isShowing() && ! motion::reduced();
    const float scale = juce::Component::getApproximateScaleFactorForComponent (&content);
    const auto before = animate ? content.createComponentSnapshot (area, true, scale) : juce::Image();
    overlay = std::move (panel);
    matrixPage.wake (true);                     // no cables swinging behind a panel: each one would redraw all of it
    content.addAndMakeVisible (*overlay); overlay->setBounds (area); theme::Halo::attach (*overlay);
    if (overlay->isShowing()) overlay->grabKeyboardFocus();
    if (! animate) return;
    curtain = std::make_unique<motion::Curtain> (before, content.createComponentSnapshot (area, true, scale), tall < kPage ? area.withZeroOrigin().reduced (4, 3) : area.withZeroOrigin().reduced (60, 26), [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->curtain.reset(); });
    content.addAndMakeVisible (*curtain); curtain->setBounds (area);
}
void Editor::openTableEditor (int osc)
{
    closeOverlay();
    present (std::make_unique<TableEditor> (ui, osc, [this] { closeOverlay(); }));
}
void Editor::openLfoEditor (int lfo)
{
    closeOverlay();
    present (std::make_unique<LfoEditor> (ui, lfo, [this] { closeOverlay(); }));
}
void Editor::openSampleEditor()
{
    closeOverlay();
    present (std::make_unique<SampleEditor> (ui, [this] { closeOverlay(); }));
}
void Editor::openCurveEditor (int unit, int slot)
{
    closeOverlay();
    present (std::make_unique<CurveEditor> (ui, unit, slot, [this] { closeOverlay(); }));
}
void Editor::openEqEditor (int unit, int band)
{
    closeOverlay(); if (tab != tabFx) showTab (tabFx);
    present (std::make_unique<EqEditor> (ui, unit, band, [this] { closeOverlay(); }), EqEditor::kTall);        // over the cards only: the LFOs and envelopes below stay in reach
}
void Editor::playIntro()
{
    if (intro != nullptr) return;
    if (proc.settings().getBoolValue ("introSound", true)) proc.playIntroSound();
    intro = std::make_unique<Intro> ([this] { proc.stopIntroSound(); }, [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->intro.reset(); });
    content.addAndMakeVisible (*intro);
    intro->setBounds (0, 0, kWidth, bottom());
}

// --------------------------------------------------------------- Settings
void Editor::openSettings()
{
    if (options != nullptr) { options->toFront (true); return; }
    SettingsPanel::Host h;
    h.close = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->closeSettings(); }); };        // its own buttons call this
    h.playIntro = [this] { closeOverlay(); playIntro(); };
    h.scale = [this] { return (double) getWidth() / kWidth; };
    h.setScale = [this] (double z) { setSize (juce::roundToInt (kWidth * z), juce::roundToInt (bottom() * z)); };
    options = std::make_unique<SettingsWindow> (ui, h, *this, (double) getWidth() / kWidth); header->setOptions (true);
}
void Editor::toggleSettings() { if (options != nullptr) closeSettings(); else openSettings(); }
void Editor::closeSettings() { options.reset(); header->setOptions (false); if (isShowing()) settleKeyboard(); }

// Preferences may change in this window's settings or in those of another instance.
void Editor::timerCallback() { if (const int now = proc.prefs->changes.load(); now != seenPrefs) applyPrefs(); }
void Editor::applyPrefs()
{
    const auto& p = *proc.prefs; const bool first = seenPrefs < 0; seenPrefs = p.changes.load();
    tooltips.wanted = p.tooltips.load() != 0;
    static constexpr int waits[] = { 250, 600, 1400 }; tooltips.setMillisecondsBeforeTipAppears (waits[juce::jlimit (0, 2, p.tooltipDelay.load())]);
    static int animation = 0;                              // left alone until somebody chooses something else than the system's answer
    if (const int wanted = p.animation.load(); wanted != animation) { animation = wanted; motion::overrideReduced (wanted == 0 ? -1 : wanted == 2 ? 1 : 0); }
    auto& keys = footer->keyboard();
    keys.setKeyPressBaseOctave (juce::jlimit (0, 10, p.typeOctave.load())); const int v = p.keyVelocity.load(); keys.setVelocity (v > 0 ? (float) v / 127.0f : 1.0f, v == 0);
    matrixPage.showCables (proc.settings().getValue ("matrixView") == "cables");
    const bool bar = p.showFooter.load() != 0;
    if (first || footer->isVisible() != bar)
    {
        footer->setVisible (bar); content.setBounds (0, 0, kWidth, bottom());
        const double z = (double) getWidth() / kWidth;
        getConstrainer()->setFixedAspectRatio ((double) kWidth / bottom()); setResizeLimits (kWidth / 2, bottom() / 2, kWidth * 2, bottom() * 2);
        if (! first) setSize (getWidth(), juce::roundToInt (bottom() * z));
    }
    if (! first) content.repaint();
}
} // namespace ht
