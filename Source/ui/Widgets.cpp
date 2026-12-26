#include "Widgets.h"
#include "../Routing.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

void Ui::timerCallback() { ++frame; tickers.call ([] (Ticking& t) { t.tick(); }); }

// ------------------------------------------------------------- Modulation
ModTarget ModTarget::forParam (const juce::String& id)
{
    static const std::map<juce::String, ModTarget> map
    {
        { "o1_pos", { { dPos1, 0 }, 0 } },            { "o2_pos", { { dPos2, 0 }, 0 } },
        { "o1_level", { { dLvl1, 0 }, 0 } },          { "o2_level", { { dLvl2, 0 }, 0 } },
        { "o1_pan", { { dPan1, 0 }, 0 } },            { "o2_pan", { { dPan2, 0 }, 0 } },
        { "o1_detune", { { dDetune1, dDetune }, 0 } }, { "o2_detune", { { dDetune2, dDetune }, 0 } },
        { "fm", { { dFm, 0 }, 0 } }, { "ring", { { dRing, 0 }, 0 } }, { "sub_level", { { dSub, 0 }, 0 } }, { "noise_level", { { dNoise, 0 }, 0 } },
        { "f1_cutoff", { { dCut1, dCut12 }, 8 } },    { "f2_cutoff", { { dCut2, dCut12 }, 8 } },
        { "f1_res", { { dRes1, 0 }, 0 } },            { "f2_res", { { dRes2, 0 }, 0 } },   { "f1_drive", { { dDrive1, 0 }, 0 } },
        { "l1_rate", { { dLfo1, 0 }, 4 } },           { "l2_rate", { { dLfo2, 0 }, 4 } },
        { "core_x", { { dCoreX, 0 }, 0 } }, { "core_y", { { dCoreY, 0 }, 0 } }, { "core_amount", { { dCoreAmt, 0 }, 0 } }, { "core_tune", { { dCoreTune, 0 }, 0 } },
    };
    const auto it = map.find (id);
    return it == map.end() ? ModTarget() : it->second;
}

ModTarget ModTarget::forFx (int unit, int id, int control)
{
    const auto& t = fxType (id); const int letter = unitLetter (unit);
    if (control == t.main) return { { dFxMain + letter, id == fxDist ? (int) dDist : id == fxFilter ? (int) dFxCut : id == fxWiden ? (int) dWidth : 0 }, id == fxFilter ? 8.0f : 0.0f };
    if (control == t.mix)  return { { dFxMix + letter, id == fxDelay ? (int) dDelayMix : id == fxReverb ? (int) dRevMix : 0 }, 0 };
    return {};
}
void Knob::beFx (int unit, int control)
{
    const int fx = ui.proc.fxIn (unit); const auto& c = fxType (fx).controls[(size_t) control];
    target = ModTarget::forFx (unit, fx, control);
    if (fx != unit) { general = &c; setDoubleClickReturnValue (true, c.to01 (c.def)); }
    if (fx == fxDist && control >= Distortion::x1)
    {
        const int which = control - Distortion::x1; const auto& info = distInfo ((int) ui.proc.fxValue (unit, Distortion::type_));
        readout = [this, unit, control, which] { return distExtraText ((int) ui.proc.fxValue (unit, Distortion::type_), which, ui.proc.fxValue (unit, control)); };
        setDoubleClickReturnValue (true, info.def[which]);
        setTooltip (info.help);
    }
    else setTooltip (helpFor (juce::String (fxType (fx).prefix) + c.id));
}

juce::String describeModulation (Processor& p, int source)
{
    juce::StringArray out;
    for (int i = 0; i < kNumMatrix; ++i)
        if (const auto r = routing::get (p, i); r.src == source && r.active() && std::abs (r.amt) > 0.001f) out.addIfNotAlreadyThere (choices::dests()[r.dst]);
    return out.joinIntoString (", ");
}

// ------------------------------------------------------------------- Knob
Knob::Knob (Ui& u, const juce::String& paramId, const juce::String& cap, Style s)
    : Ticking (u), id (paramId), ui (u), param (*u.proc.apvts.getParameter (paramId)), caption (cap), style (s),
      target (ModTarget::forParam (paramId)), attachment (u.proc.apvts, paramId, *this)
{
    setSliderStyle (RotaryVerticalDrag);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    setTooltip (helpFor (id));
    setTitle (param.getName (60));
    setMouseDragSensitivity (170);
    if (style == Bar) { setSliderStyle (RotaryHorizontalDrag); setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }
}
Knob::~Knob() = default;

void Knob::resized()
{
    Slider::resized();
    if (style == Fader) setMouseDragSensitivity (juce::jmax (60, getHeight() - 24));
    if (style == Bar)   setMouseDragSensitivity (juce::jmax (60, getWidth() - 18));                        // the handle stays under the mouse
}

float Knob::modulated (float amount) const
{
    const float v = param.getValue();
    if (target.octaves > 0 && general != nullptr) return general->to01 (general->toReal (v) * std::exp2 (juce::jlimit (-12.0f, 12.0f, amount * target.octaves)));
    if (target.octaves > 0) return param.convertTo0to1 (param.convertFrom0to1 (v) * std::exp2 (juce::jlimit (-12.0f, 12.0f, amount * target.octaves)));
    if (id.endsWith ("_pan")) amount *= 0.5f;
    return juce::jlimit (0.0f, 1.0f, v + amount);
}

bool Knob::showsValue() const
{
    if (showValueAlways) return true;
    const int rule = ui.proc.prefs->readouts.load();       // 0 under the mouse, 1 always, 2 only while turning, 3 never
    return rule == 1 || (rule == 0 && isMouseOverOrDragging()) || (rule == 2 && isMouseButtonDown());
}
void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int rule = ui.proc.prefs->doubleClick.load();    // 0 reset, 1 type a value, 2 nothing
    if (rule == 0) Slider::mouseDoubleClick (e); else if (rule == 1) typeValue();
}
void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int rule = ui.proc.prefs->wheel.load();          // 0 off, 1 normal, 2 fine
    if (rule == 0) { Component::mouseWheelMove (e, w); return; }
    auto d = w; if (rule == 2) { d.deltaX *= 0.15f; d.deltaY *= 0.15f; }
    Slider::mouseWheelMove (e, d);
}

void Knob::tick()
{
    const bool learn = ui.proc.isLearning (id);
    float newDepth = 0, newLive = 0;
    if (target.valid())
    {
        for (int i = 0; i < kNumMatrix; ++i)
            if (const auto r = routing::get (ui.proc, i); r.active() && (r.dst == target.dests[0] || r.dst == target.dests[1])) newDepth += r.amt;
        if (std::abs (newDepth) > 0.001f || std::abs (depth) > 0.001f)
            newLive = ui.proc.activeVoices() > 0 ? ui.proc.liveMod (target.dests[0]) + (target.dests[1] ? ui.proc.liveMod (target.dests[1]) : 0.0f) : 0.0f;
    }
    if (learn || learn != learning || std::abs (newDepth - depth) > 0.0005f || std::abs (newLive - live) > 0.002f)
    {
        depth = newDepth; live = newLive; learning = learn;
        repaint();
    }
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (style == Bar) { paintBar (g, r); return; }
    const auto text = r.removeFromBottom (12);
    const bool active = showsValue();
    if (style == Round) paintRound (g, r); else paintFader (g, r);
    if (entry != nullptr) return;
    if (labelPlate && caption.isNotEmpty())
    {
        const float w = std::ceil (textWidth (learning ? "Move a CC" : active ? valueText() : caption, 10)) + 7;
        const auto p = juce::Rectangle<float> (std::round (text.getCentreX() - w * 0.5f), text.getY(), w, 12);
        g.setColour (screen); g.fillRect (p);
        bevel (g, p, false);
    }
    if (learning) drawText (g, "Move a CC", text, 10, ui.frame / 8 % 2 ? notice : labelPlate ? read : wellLabel);
    else drawText (g, active ? valueText() : caption, text, 10, labelPlate ? (active ? ice : read) : active ? wellValue : wellLabel);
}

void Knob::paintRound (juce::Graphics& g, juce::Rectangle<float> r)
{
    // The cap turns after the value; the value itself, its text and the sound are already there.
    auto& feel = motion::feel (*this);
    const float shown = feel.follow (param.getValue(), isMouseButtonDown()), lag = shown - param.getValue();
    const bool bipolar = param.getNormalisableRange().start < 0 && id != "volume";
    auto along = [lag] (float x) { return juce::jlimit (0.0f, 1.0f, x + lag); };
    skin().knob (g, { std::floor (r.getCentreX()), std::floor (r.getCentreY()) }, std::floor (juce::jmin (r.getWidth(), r.getHeight())),
                 { shown, bipolar ? param.convertTo0to1 (0) : 0.0f, along (modulated (depth)), along (modulated (live)), bipolar, std::abs (depth) > 0.0005f, feel.over (isMouseOverOrDragging()), feel.down (isMouseButtonDown()), isDepth });
    if (learning) { g.setColour (notice.withAlpha (0.5f + 0.5f * std::sin ((float) ui.frame * 0.3f))); g.drawRect (getLocalBounds().toFloat(), 1.0f); }
}

void Knob::paintFader (juce::Graphics& g, juce::Rectangle<float> r)
{
    auto& feel = motion::feel (*this);
    skin().fader (g, r, { feel.follow (param.getValue(), isMouseButtonDown()), param.getNormalisableRange().start < 0, feel.over (isMouseOverOrDragging()), feel.down (isMouseButtonDown()), isDepth });
}

void Knob::paintBar (juce::Graphics& g, juce::Rectangle<float> r)
{
    auto& feel = motion::feel (*this);
    skin().bar (g, r, { feel.follow (param.getValue(), isMouseButtonDown()), param.getNormalisableRange().start < 0, feel.over (isMouseOverOrDragging()), feel.down (isMouseButtonDown()), isDepth });
    if (learning) { g.setColour (notice.withAlpha (0.5f + 0.5f * std::sin ((float) ui.frame * 0.3f))); g.drawRect (r, 1.0f); }
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (style == Round) setMouseDragSensitivity (ui.proc.prefs->dragSpeed.load() == 0 ? 320 : ui.proc.prefs->dragSpeed.load() == 2 ? 95 : 170);
    Slider::mouseDown (e);
}

void Knob::showMenu()
{
    juce::PopupMenu m, add, remove;
    m.addSectionHeader (param.getName (60));
    m.addItem ("Type a value", [this] { typeValue(); });
    m.addItem ("Reset", [this] { param.beginChangeGesture(); param.setValueNotifyingHost (param.convertTo0to1 ((float) getDoubleClickReturnValue())); param.endChangeGesture(); });
    if (target.valid())
    {
        const auto sources = choices::sources();
        const bool room = routing::freeSlot (ui.proc) >= 0;
        for (int s = 1; s < sources.size(); ++s)
            add.addItem (sources[s], room && routing::find (ui.proc, s, target.dests[0]) < 0, false, [this, s] { int slot = 0; routing::connect (ui.proc, s, target.dests[0], slot); });
        for (int i = 0; i < kNumMatrix; ++i)
            if (const auto r = routing::get (ui.proc, i); r.active() && (r.dst == target.dests[0] || r.dst == target.dests[1]))
                remove.addItem (sources[r.src] + "  (route " + juce::String (i + 1) + ")", [this, i] { routing::disconnect (ui.proc, i); });
        m.addSeparator();
        m.addSubMenu (room ? "Modulate with" : "Modulate with (all cables in use)", add, room);
        m.addSubMenu ("Remove modulation", remove, remove.getNumItems() > 0);
        m.addItem ("Show in Matrix", [this] { if (ui.openMatrix) ui.openMatrix (target.dests[0]); });
    }
    m.addSeparator();
    m.addItem (ui.proc.isLearning (id) ? "Cancel MIDI learn" : "MIDI learn", [this] { ui.proc.startLearn (id); });
    if (const int cc = ui.proc.learnedCC (id); cc >= 0) m.addItem ("Forget CC " + juce::String (cc), [this] { ui.proc.clearLearn (id); });
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

void Knob::typeValue()
{
    entry = std::make_unique<juce::TextEditor>();
    addAndMakeVisible (*entry);
    entry->setFont (text (10, true));
    entry->setJustification (juce::Justification::centred);
    entry->setBounds (style == Bar ? getLocalBounds().withSizeKeepingCentre (90, 18) : getLocalBounds().removeFromBottom (18));
    entry->setText (valueText(), false);
    entry->selectAll();
    entry->grabKeyboardFocus();
    auto close = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Knob> (this)] { if (safe != nullptr) { safe->entry.reset(); safe->repaint(); if (safe->ui.typingDone) safe->ui.typingDone(); } }); };
    entry->onReturnKey = [this, close]
    {
        param.beginChangeGesture();
        param.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, param.getValueForText (entry->getText())));
        param.endChangeGesture();
        close();
    };
    entry->onEscapeKey = close;
    entry->onFocusLost = close;
}

// ---------------------------------------------------------- Simple controls
// JUCE gives a list box the keyboard when its menu closes. After a click it goes straight back to the host.
void MenuBox::focusGained (FocusChangeType t)
{
    ComboBox::focusGained (t);
    if (std::exchange (menuOpened, false)) juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MenuBox> (this)] { if (safe != nullptr && safe->ui.typingDone) safe->ui.typingDone(); });
}
Choice::Choice (Ui& u, const juce::String& id, const juce::StringArray& items) : MenuBox (u)
{
    auto& p = *u.proc.apvts.getParameter (id); const float last = (float) juce::jmax (1, items.size() - 1);
    addItemList (items, 1);
    attach (p, last);
    setTitle (p.getName (60));
}
void Choice::attach (juce::RangedAudioParameter& p, float last)
{
    attachment = std::make_unique<juce::ParameterAttachment> (p, [this, last] (float v) { setSelectedItemIndex (juce::roundToInt (v * last), juce::dontSendNotification); });
    onChange = [this, last] { attachment->setValueAsCompleteGesture ((float) getSelectedItemIndex() / last); };
    attachment->sendInitialUpdate();
}
Choice::Choice (Ui& u, const juce::String& id) : MenuBox (u)
{
    auto* p = dynamic_cast<juce::AudioParameterChoice*> (u.proc.apvts.getParameter (id));
    jassert (p != nullptr);
    // The long modulation lists are grouped. The order, and so the parameter, stays the same.
    using Heads = std::map<int, const char*>;
    const bool route = id.startsWith ("mx"), target = route && id.endsWith ("_dst");
    const Heads heads = target ? Heads { { 1, "Oscillators" }, { dCut1, "Filters" }, { dAmp, "Amp and LFOs" }, { dDist, "Every effect of a kind" }, { dFxMain, "One effects unit" }, { dCoreX, "Engine Core" } }
                      : route  ? Heads { { 1, "LFOs" }, { 4, "Envelopes" }, { 7, "Playing" }, { 12, "Macros" }, { 16, "Other" } } : Heads();
    for (int i = 0; i < p->choices.size(); ++i)
    {
        if (target && (i == dCut1 || i == dFxMain)) getRootMenu()->addColumnBreak();
        if (const auto head = heads.find (i); head != heads.end()) addSectionHeading (head->second);
        addItem (p->choices[i], i + 1);
    }
    setTooltip (helpFor (id));
    setTitle (p->getName (60));
    attach (*p, 1);                                      // by item number: positions from 0 to 1 are not evenly spaced in lists that have grown
}

Toggle::Toggle (Ui& u, const juce::String& id, const juce::String& t) : ToggleButton (t)
{
    setMouseClickGrabsKeyboardFocus (false);
    attach (u, id);
}
void Toggle::attach (Ui& u, const juce::String& id)
{
    setTooltip (helpFor (id));
    setTitle (u.proc.apvts.getParameter (id)->getName (60));
    attachment.reset(); attachment = std::make_unique<juce::ButtonParameterAttachment> (*u.proc.apvts.getParameter (id), *this);
}

Segments::Segments (Ui& u, const juce::String& id, juce::StringArray n, bool drawShapes, int cols)
    : names (std::move (n)), shapes (drawShapes), columns (cols > 0 ? cols : names.size()),
      attachment (*u.proc.apvts.getParameter (id), [this] (float v) { current = (int) v; repaint(); })
{
    setTooltip (helpFor (id));
    setTitle (u.proc.apvts.getParameter (id)->getName (60));
    attachment.sendInitialUpdate();
}
juce::Rectangle<float> Segments::cell (int i) const
{
    const int rows = (names.size() + columns - 1) / columns;
    const float w = (float) getWidth() / (float) columns, h = (float) getHeight() / (float) rows;
    return { (float) (i % columns) * w, (float) (i / columns) * h, w, h };
}
void Segments::paint (juce::Graphics& g)
{
    if (shapes) lcd (g, getLocalBounds().toFloat());
    for (int i = 0; i < names.size(); ++i)
    {
        auto r = cell (i).toNearestIntEdges().toFloat();
        const bool on = i == current;
        if (! shapes)
        {
            // Interlocked keys: one goes down and lights as the last one comes up
            const float lamp = lights.aim (i, on ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), pressed = lights.aim (100 + i, i == held ? 1.0f : 0.0f, motion::kPressIn, motion::kPressOut);
            face (g, r, lamp, lights.aim (200 + i, i == hovered && ! on ? 1.0f : 0.0f), pressed, lights.get (300 + i));
            drawText (g, names[i], r.translated (0, std::round (pressed)), 10, segmentInk.interpolatedWith (onAccent, lamp), juce::Justification::centred, true);
            continue;
        }
        r = r.reduced (2, 3);
        const float lamp = lights.aim (i, on ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), hover = lights.aim (200 + i, i == hovered && ! on ? 1.0f : 0.0f);
        if (lamp > 0) { g.setColour (cobalt.withMultipliedAlpha (lamp)); g.fillRect (r); g.setColour (onAccent.withMultipliedAlpha (lamp)); g.fillRect (r.withHeight (1)); }
        if (hover > 0) { g.setColour (volt.withAlpha (0.22f * hover)); g.fillRect (r); }
        const auto q = r.reduced (3, 4);
        const int n = juce::jmax (4, (int) q.getWidth());
        g.setColour (volt.withAlpha (0.85f).interpolatedWith (onAccent, lamp));
        float last = 0;
        for (int k = 0; k < n; ++k)                               // plotted pixel by pixel
        {
            const double t = i >= 5 ? (double) k / n * 5 + 3 : (double) k / n * 0.9999;
            const float y = std::round (q.getCentreY() - lfoValue (i, t) * q.getHeight() * 0.5f);
            if (k == 0) last = y;
            g.fillRect (q.getX() + (float) k, juce::jmin (y, last), 1.0f, std::abs (y - last) + 1);
            last = y;
        }
    }
}
void Segments::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < names.size(); ++i) if (cell (i).contains (e.position)) { attachment.setValueAsCompleteGesture ((float) i); held = i; lights.kick (300 + i); }
}
void Segments::point (const juce::MouseEvent* e)
{
    int now = -1; if (e != nullptr) for (int i = 0; i < names.size(); ++i) if (cell (i).contains (e->position)) now = i;
    if (now != hovered) { hovered = now; repaint(); }
}
juce::String Segments::getTooltip()
{
    if (shapes)
        for (int i = 0; i < names.size(); ++i) if (cell (i).contains (getMouseXYRelative().toFloat())) return names[i];
    return SettableTooltipClient::getTooltip();
}

// ---------------------------------------------------------------- Displays
TableDisplay::TableDisplay (Ui& u, int o) : Ticking (u), ui (u), osc (o), pos (*u.proc.apvts.getParameter ("o" + juce::String (o + 1) + "_pos"))
{
    setTooltip ("Drag up or down to scan the wavetable. Double-click to edit it. Drop a WAV here to import it.");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}
void TableDisplay::tick()
{
    const float p = juce::jlimit (0.0f, 1.0f, pos.getValue() + (ui.proc.activeVoices() > 0 ? ui.proc.liveMod (dPos1 + osc) : 0.0f));
    auto t = ui.proc.tableFor (osc);
    if (t != table || std::abs (p - shown) > 0.002f) { table = t; shown = p; repaint(); }
}
void TableDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    if (table == nullptr) return;
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.reduced (2).toNearestInt());
        const int frames = table->numFrames(), detail = ui.proc.prefs->waveDetail.load(), shownFrames = juce::jmin (frames, 8 << detail), points = 48 << detail;
        const bool flat = ui.proc.prefs->waveView.load() != 0;               // only the present wave, large
        const float skew = frames > 1 && ! flat ? 26.0f : 0.0f, rise = frames > 1 && ! flat ? r.getHeight() * 0.40f : 0.0f;
        const float w = r.getWidth() - 12 - skew, amp = (r.getHeight() - rise - 10) * (frames > 1 && ! flat ? 0.34f : 0.40f);
        auto wave = [&] (float framePos, float depthPos, juce::Colour c, bool front)
        {
            const float x0 = 6 + skew * depthPos, y0 = r.getBottom() - 6 - amp - rise * depthPos;
            juce::Path p;
            for (int i = 0; i <= points; ++i)
            {
                const float v = juce::jlimit (-1.15f, 1.15f, table->read (4, framePos, juce::jmin (0.9999f, (float) i / (float) points)));
                const float x = x0 + w * (float) i / (float) points, y = y0 - v * amp;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            juce::Path f (p); f.lineTo (x0 + w, y0 + amp * 1.2f); f.lineTo (x0, y0 + amp * 1.2f); f.closeSubPath();
            g.setColour (front ? cobalt.withAlpha (0.30f) : screen.withAlpha (0.75f)); g.fillPath (f);          // each slice hides the ones behind it
            if (front) trace (g, p, c, 1.6f); else { g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.0f)); }
        };
        const float pos_ = juce::jmax (0.0f, shown);
        bool drawn = false;
        for (int i = shownFrames - 1; i >= 0 && frames > 1 && ! flat; --i)
        {
            const float t = (float) i / (float) (shownFrames - 1);
            if (! drawn && t <= pos_) { wave (pos_ * (float) (frames - 1), pos_, hot, true); drawn = true; }
            wave (t * (float) (frames - 1), t, volt.interpolatedWith (cobaltLo, t * 0.7f), false);
        }
        if (! drawn || pos_ <= 0.001f) wave (pos_ * (float) (frames - 1), flat ? 0.0f : pos_, hot, true);
        if (frames > 1)
            drawText (g, "FRM " + juce::String (juce::roundToInt (pos_ * (float) (frames - 1)) + 1).paddedLeft ('0', 3) + "/" + juce::String (frames).paddedLeft ('0', 3), r.reduced (5, 4), 10, ice, juce::Justification::topLeft);
    }
    glass (g, r);
    if (hover) { g.setColour (cobalt.withAlpha (0.8f)); g.fillRect (r.reduced (2)); drawText (g, "Drop to import", r, 10, onAccent, juce::Justification::centred, true); }
}
void TableDisplay::mouseDown (const juce::MouseEvent&) { dragStart = pos.getValue(); pos.beginChangeGesture(); }
void TableDisplay::mouseDrag (const juce::MouseEvent& e) { pos.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() / 110.0f)); }
void TableDisplay::mouseUp (const juce::MouseEvent&) { pos.endChangeGesture(); }
bool TableDisplay::isInterestedInFileDrag (const juce::StringArray& f) { return f.size() == 1 && juce::File (f[0]).hasFileExtension ("wav;aif;aiff;flac"); }
void TableDisplay::filesDropped (const juce::StringArray& f, int, int)
{
    hover = false; repaint();
    if (const auto r = importWavetable (ui.proc, osc, juce::File (f[0])); r.failed())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", r.getErrorMessage());
}

// Accepts Serum-style tables (2048 samples per frame, or the size in a "clm " chunk),
// single cycles of any length, and longer audio, which is sliced into frames.
juce::Result importWavetable (Processor& p, int osc, const juce::File& file)
{
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) return juce::Result::fail ("That file could not be read. Use WAV, AIFF or FLAC.");
    const int length = (int) std::min (reader->lengthInSamples, (juce::int64) Wavetable::kMaxFrames * 4096);
    if (length < 16) return juce::Result::fail ("That file is too short to be a waveform.");
    juce::AudioBuffer<float> audio ((int) reader->numChannels, length);
    reader->read (&audio, 0, length, 0, true, true);

    int cycle = length <= 4096 && length % Wavetable::N != 0 ? length : Wavetable::N;
    {
        juce::FileInputStream in (file);                         // look for the frame-size chunk near the start or end
        juce::MemoryBlock bytes;
        if (in.openedOk() && file.getSize() < 64 * 1024 * 1024) in.readIntoMemoryBlock (bytes);
        const auto* d = static_cast<const char*> (bytes.getData());
        for (size_t i = 0; i + 20 < bytes.getSize(); ++i)
            if (d[i] == 'c' && std::memcmp (d + i, "clm ", 4) == 0 && std::memcmp (d + i + 8, "<!>", 3) == 0)
            {
                const int size = juce::String (d + i + 11, 5).getIntValue();
                if (size >= 64 && size <= 8192) cycle = size;
                break;
            }
    }
    const int frames = juce::jlimit (1, Wavetable::kMaxFrames, length / cycle);
    std::vector<float> raw ((size_t) (frames * Wavetable::N));
    const auto* src = audio.getReadPointer (0);
    for (int f = 0; f < frames; ++f)
        for (int i = 0; i < Wavetable::N; ++i)
        {
            const double x = (double) i * cycle / Wavetable::N;
            const int a = (int) x, b = (a + 1) % cycle;
            raw[(size_t) (f * Wavetable::N + i)] = (float) (src[f * cycle + a] + (x - a) * (src[f * cycle + b] - src[f * cycle + a]));
        }
    p.beginEdit();
    p.setUserTable (osc, Wavetable::create (std::move (raw)), file.getFileNameWithoutExtension());
    p.setValue ("o" + juce::String (osc + 1) + "_table", choices::kUserTable);
    p.setValue ("o" + juce::String (osc + 1) + "_on", 1);
    return juce::Result::ok();
}

float filterMagnitude (int type, float fc, float res, float hz)
{
    using C = std::complex<float>;
    const C s (0, hz / fc), s2 = s * s;
    const float k = 2 - 1.93f * res;
    const C a = 1.0f / (s2 + k * s + 1.0f), b = 1.0f / (s2 + 1.414f * s + 1.0f);
    switch (type)
    {
        case 0:  return std::abs (a);
        case 1:  return std::abs (a * b);
        case 2:  return std::abs (s2 * a);
        case 3:  return std::abs (s2 * a * s2 * b);
        case 4:  return std::abs (k * s * a);
        case 5:  return std::abs ((s2 + 1.0f) * a);
        default: { const float f = res * 3.9f; const C q = (1.0f + s) * (1.0f + s); return std::abs ((1 + 0.45f * f) / (q * q + f)); }
    }
}

void FilterScreen::tick()
{
    juce::Array<float> now;
    const bool sounding = ui.proc.activeVoices() > 0;
    for (int f = 0; f < 2; ++f)
    {
        const auto k = "f" + juce::String (f + 1) + "_";
        const float oct = sounding ? 8 * (ui.proc.liveMod (dCut1 + f) + ui.proc.liveMod (dCut12)) + 7 * ui.proc.value (k + "env") * ui.proc.liveMod (dOff) : 0.0f;
        now.add (ui.proc.value (k + "on")); now.add (ui.proc.value (k + "type"));
        now.add (juce::jlimit (16.0f, 21000.0f, ui.proc.value (k + "cutoff") * std::exp2 (juce::jlimit (-12.0f, 12.0f, oct))));
        now.add (juce::jlimit (0.0f, 1.0f, ui.proc.value (k + "res") + (sounding ? ui.proc.liveMod (dRes1 + f) : 0.0f)));
    }
    now.add (ui.proc.value ("routing"));
    if (now != last) { last = now; repaint(); }
}
// The response as a bank of LED columns, one per third of an octave or so.
void FilterScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    if (last.isEmpty()) return;
    const bool on1 = last[0] > 0.5f, on2 = last[4] > 0.5f, parallel = last[8] > 0.5f;
    const auto q = r.reduced (4, 4);
    const int cols = (int) (q.getWidth() / 4), rows = (int) (q.getHeight() / 3);
    for (int i = 0; i < cols; ++i)
    {
        const float hz = 20 * std::pow (1000.0f, ((float) i + 0.5f) / (float) cols);
        const float a = on1 ? filterMagnitude ((int) last[1], last[2], last[3], hz) : 1, b = on2 ? filterMagnitude ((int) last[5], last[6], last[7], hz) : 1;
        const float db = juce::Decibels::gainToDecibels (on1 && on2 && parallel ? a + b : a * b, -60.0f);
        const int h = juce::roundToInt (juce::jmap (juce::jlimit (-40.0f, 22.0f, db), -40.0f, 22.0f, 0.0f, (float) rows));
        for (int k = 0; k < rows; ++k)
        {
            const float x = q.getX() + (float) i * 4, y = q.getBottom() - (float) k * 3 - 2;
            if (k > h) { if ((k + i) % 2 == 0) { g.setColour (cobaltLo.withAlpha (0.5f)); g.fillRect (x, y, 3.0f, 1.0f); } continue; }
            g.setColour (k == h ? hot : cobalt.interpolatedWith (ice, 0.8f * (float) k / (float) rows));
            g.fillRect (x, y, 3.0f, 2.0f);
        }
    }
    glass (g, r);
}

void LfoScreen::tick()
{
    const auto k = "l" + juce::String (lfo + 1) + "_";
    const float now[] = { ui.proc.value (k + "shape"), ui.proc.value (k + "sync"), ui.proc.value (k + "sync") > 0.5f ? ui.proc.value (k + "div") : ui.proc.value (k + "rate"),
                          ui.proc.value (k + "delay"), ui.proc.value (k + "sync") > 0.5f ? (float) ui.proc.hostBpm() : 0.0f };
    if (! std::equal (now, now + 5, last)) { std::copy (now, now + 5, last); repaint(); }
}
void LfoScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    const auto q = r.reduced (4, 6);
    const double hz = last[1] > 0.5f ? ui.proc.hostBpm() / (60.0 * choices::divisionBeats ((int) last[2])) : (double) last[2];
    const double span = hz > 6 ? 0.5 : hz > 0.8 ? 2 : 8;
    g.setColour (volt.withAlpha (0.45f)); g.fillRect (r.getX() + 2, std::floor (q.getCentreY()), r.getWidth() - 4, 1.0f);
    const int n = (int) q.getWidth();
    float before = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = span * i / n;
        const float fade = last[3] > 0.001f ? juce::jmin (1.0f, (float) t / last[3]) : 1.0f;
        const float y = std::round (q.getCentreY() - fade * lfoValue ((int) last[0], t * hz) * q.getHeight() * 0.5f);
        if (i == 0) before = y;
        g.setColour (cobalt.withAlpha (0.35f)); g.fillRect (q.getX() + (float) i, juce::jmin (y, q.getCentreY()), 1.0f, std::abs (y - q.getCentreY()));
        g.setColour (ice); g.fillRect (q.getX() + (float) i, juce::jmin (y, before), 1.0f, std::abs (y - before) + 1);
        before = y;
    }
    drawText (g, juce::String (span, span < 1 ? 1 : 0) + " s", r.reduced (5, 4), 10, faint, juce::Justification::bottomRight);
    glass (g, r);
}

void Scope::tick()
{
    const bool quiet = ui.proc.peak.load() < 1.0e-4f;
    if (! quiet || ! idle) repaint();
    idle = quiet;
}
void Scope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    g.setColour (volt.withAlpha (0.45f)); g.fillRect (r.getX() + 2, std::floor (r.getCentreY()), r.getWidth() - 4, 1.0f);
    float s[1600]; ui.proc.readScope (s, 1600);
    int start = 0;                                                // begin on a rising zero crossing so the trace holds still
    for (int i = 1; i < 780; ++i) if (s[i - 1] <= 0 && s[i] > 0) { start = i; break; }
    const int n = (int) (r.getWidth() - 6) / 2;
    float last_ = 0;
    for (int i = 0; i < n; ++i)
    {
        const float v = std::tanh (s[start + i * 800 / n] * 1.6f), y = std::round (r.getCentreY() - v * r.getHeight() * 0.44f);
        if (i == 0) last_ = y;
        const float x = r.getX() + 3 + (float) i * 2, t = juce::jmin (y, last_), h = std::abs (y - last_) + 2;
        g.setColour (cobalt.withAlpha (0.55f)); g.fillRect (x, juce::jmin (y, r.getCentreY()), 1.0f, std::abs (y - r.getCentreY()));
        g.setColour (volt.interpolatedWith (hot, juce::jmin (1.0f, 0.35f + std::abs (v))));
        g.fillRect (x, t, 2.0f, h);
        last_ = y;
    }
    glass (g, r);
}

std::array<float, 7> EnvScreen::read() const
{
    const auto k = "e" + juce::String (env + 1) + "_";
    auto v = [&] (const char* s) { return ui.proc.value (k + s); };
    if (env == 2) return { v ("delay"), v ("a"), v ("hold"), v ("d"), v ("s"), v ("r"), v ("loop") };
    return { 0, v ("a"), 0, v ("d"), v ("s"), v ("r"), 0 };
}
void EnvScreen::tick()
{
    const auto now = read();
    if (! std::equal (now.begin(), now.end(), last)) { std::copy (now.begin(), now.end(), last); repaint(); }
}
void EnvScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    lcd (g, r);
    const auto e = read();
    auto width = [] (float t) { return std::pow (t, 0.4f); };     // compress time so short stages stay visible
    const float w[] = { width (e[0]) * (e[0] > 0.001f ? 1.0f : 0.0f), width (e[1]), width (e[2]) * (e[2] > 0.001f ? 1.0f : 0.0f), width (e[3]), 0.5f, width (e[5]) };
    float total = 0; for (float v : w) total += v;
    const auto q = r.reduced (7, 7);
    const float scale = q.getWidth() / juce::jmax (4.2f, total);
    auto y = [&] (float v) { return q.getBottom() - v * q.getHeight(); };
    juce::Array<juce::Point<float>> nodes;
    juce::Path p; float x = q.getX();
    p.startNewSubPath (x, y (0));
    auto line = [&] (float len, float v) { p.lineTo (x += len * scale, y (v)); nodes.add ({ x, y (v) }); };
    auto curve = [&] (float len, float v) { p.quadraticTo (x + len * scale * 0.25f, y (v), x + len * scale, y (v)); x += len * scale; nodes.add ({ x, y (v) }); };
    line (w[0], 0); line (w[1], 1); line (w[2], 1); curve (w[3], e[4]); line (w[4], e[4]); curve (w[5], 0);
    juce::Path f (p); f.closeSubPath();
    area (g, f, q, 3, 1);
    trace (g, p, ice, 1.4f);
    for (const auto& n : nodes) { g.setColour (hot.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white); g.fillRect (std::round (n.x) - 3, std::round (n.y) - 3, 6.0f, 6.0f); g.setColour (hot); g.fillRect (std::round (n.x) - 2, std::round (n.y) - 2, 4.0f, 4.0f); }
    if (e[6] > 0.5f) drawText (g, "LOOP", r.reduced (6, 5), 10, violet, juce::Justification::topRight, true);
    glass (g, r);
}
} // namespace ht
