#include "Widgets.h"
#include "Light.h"
#include "Patcher.h"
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
        { "f1_res", { { dRes1, 0 }, 0 } },            { "f2_res", { { dRes2, 0 }, 0 } },   { "f1_drive", { { dDrive1, 0 }, 0 } }, { "f2_drive", { { dDrive2, 0 }, 0 } },
        { "l1_rate", { { dLfo1, 0 }, 4 } },           { "l2_rate", { { dLfo2, 0 }, 4 } },
        { "core_x", { { dCoreX, 0 }, 0 } }, { "core_y", { { dCoreY, 0 }, 0 } }, { "core_amount", { { dCoreAmt, 0 }, 0 } }, { "core_tune", { { dCoreTune, 0 }, 0 } },
        { "volume", { { dAmp, 0 }, 0, 0, true } },
        { "l3_rate", { { dLfo3, 0 }, 4 } }, { "o1_semi", { { dPitch1, dPitch }, 0, 24 } }, { "o2_semi", { { dPitch2, dPitch }, 0, 24 } }, { "smp_semi", { { dSmpPitch, dPitch }, 0, 24 } },
        { "smp_level", { { dSmpLevel, 0 }, 0 } }, { "smp_pan", { { dSmpPan, 0 }, 0 } }, { "smp_pos", { { dSmpPlace, 0 }, 0 } }, { "smp_size", { { dSmpSize, 0 }, 3 } }, { "smp_dens", { { dSmpDens, 0 }, 4 } }, { "smp_spray", { { dSmpSpray, 0 }, 0 } },
        { "smp_grain_pitch", { { dSmpGrainPitch, 0 }, 0 } }, { "smp_detune", { { dSmpDetune, 0 }, 0 } }, { "smp_spread", { { dSmpSpread, 0 }, 0 } }, { "smp_speed", { { dSmpSpeed, 0 }, 0 } },
    };
    const auto it = map.find (id);
    return it == map.end() ? ModTarget() : it->second;
}

ModTarget ModTarget::forFx (int unit, int id, int control)
{
    const auto& t = fxType (id); const int letter = unitLetter (unit);
    if (control == t.main) return { { dFxMain + letter, id == fxDist ? (int) dDist : id == fxFilter ? (int) dFxCut : id == fxWiden ? (int) dWidth : 0 }, id == fxFilter ? 8.0f : 0.0f };
    if (control == t.mix)  return { { dFxMix + letter, id == fxDelay ? (int) dDelayMix : id == fxReverb ? (int) dRevMix : 0 }, 0 };
    if (const int own = fxDest (letter, id, control); own != dOff) return { { own, 0 }, 0 };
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

juce::Colour sourceColour (int source) { return skin().cable (source); }
juce::String sourceTag (int s)
{
    static const juce::StringArray tags { "", "L1", "L2", "L3", "E1", "E2", "E3", "Ve", "Ky", "Wh", "At", "Pb", "M1", "M2", "M3", "M4", "St", "Rn", "Mx" };
    return tags[s];
}
juce::String describeModulation (Processor& p, int source)
{
    juce::StringArray out;
    for (int i = 0; i < kNumMatrix; ++i)
        if (const auto r = routing::get (p, i); r.src == source && r.active() && std::abs (r.amt) > 0.001f) out.addIfNotAlreadyThere (p.destName (r.dst));
    return out.joinIntoString (", ");
}

juce::String movedBy (Processor& p, int source)
{
    juce::StringArray out; if (source == 4) out.add ("Volume");
    if (source == 5) for (int f = 0; f < 2; ++f) if (const auto k = "f" + juce::String (f + 1) + "_"; p.value (k + "on") > 0.5f && std::abs (p.value (k + "env")) > 0.002f) out.add ("Cutoff " + juce::String (f + 1));
    for (const auto& t : juce::StringArray::fromTokens (describeModulation (p, source), ",", {})) if (t.trim().isNotEmpty()) out.addIfNotAlreadyThere (t.trim());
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
    motion::keepPicture (*this);                            // drawn again only when it changes, not each time something moves nearby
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
    if (target.semitones > 0) return juce::jlimit (0.0f, 1.0f, v + amount / target.semitones);
    if (target.octaves > 0) return param.convertTo0to1 (param.convertFrom0to1 (v) * std::exp2 (juce::jlimit (-12.0f, 12.0f, amount * target.octaves)));
    if (target.gain) return param.convertTo0to1 (juce::jlimit (param.getNormalisableRange().start, param.getNormalisableRange().end, param.convertFrom0to1 (v) + juce::Decibels::gainToDecibels (juce::jlimit (0.0f, 2.0f, 1 + amount), -60.0f)));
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
    if (target.valid() && style == Round)
    {
        // Everything that is patched to it: how far it can reach either way, and which two sources weigh most
        float up = 0, down = 0, first = 0, second = 0; int a = 0, b = 0, n = 0; juce::uint32 all = 0;
        for (int i = 0; i < kNumMatrix; ++i)
            if (const auto r = routing::get (ui.proc, i); r.active() && r.dst != 0 && (r.dst == target.dests[0] || r.dst == target.dests[1]) && std::abs (r.amt) > 0.001f)
            {
                const float amount = target.semitones > 0 ? r.amt * std::abs (r.amt) * 48 : r.amt, w = std::abs (amount); ++n; all |= 1u << r.src;
                if (r.isBipolar()) { up += w; down += w; } else (amount > 0 ? up : down) += w;
                if (r.src == a) first += w; else if (r.src == b) second += w; else if (w > first) { b = a; second = first; a = r.src; first = w; } else if (w > second) { b = r.src; second = w; }
            }
        // Envelope 2 is wired to both filters: the Env 2 knob next to each cutoff is its amount
        float wired = 0; if (id == "f1_cutoff" || id == "f2_cutoff") if (const float e = ui.proc.value (id.substring (0, 3) + "env"); std::abs (e) > 0.002f) { wired = e * 7 / target.octaves; const float w = std::abs (wired); ++n; all |= 1u << 5; (wired > 0 ? up : down) += w; if (a == 5) first += w; else if (w > first) { b = a; second = first; a = 5; first = w; } else if (w > second) { b = 5; second = w; } }
        const bool playing = n > 0 && ! dormant && ui.proc.activeVoices() > 0; auto now = mod;
        now.count = b != 0 ? 2 : a != 0 ? 1 : 0; now.discreet = ui.proc.prefs->modView.load() != 0; now.from = n > 0 ? modulated (-down) : 0; now.to = n > 0 ? modulated (up) : 0;
        const float at = playing ? modulated (ui.proc.liveMod (target.dests[0]) + (target.dests[1] ? ui.proc.liveMod (target.dests[1]) : 0.0f) + wired * ui.proc.liveMod (dOff)) : param.getValue();
        const float speed = std::abs (at - now.now); now.was = playing ? at + (now.was - at) * 0.62f : at; now.now = at;
        const float glow = playing ? juce::jmin (1.0f, 0.62f + 9 * speed) : 0.0f; now.glow += (glow - now.glow) * (glow > now.glow ? 0.6f : 0.16f); if (std::abs (now.glow - glow) < 0.02f) now.glow = glow;
        const float link = ui.source != 0 && (all >> ui.source & 1u) ? (motion::reduced() ? 1.0f : 0.65f + 0.35f * std::sin ((float) ui.frame * 0.35f)) : 0.0f; now.link += (link - now.link) * 0.5f; if (now.link < 0.02f) now.link = 0;
        if (a != routes[0] || b != routes[1] || now.count != mod.count) { routes[0] = a; routes[1] = b; now.colour = sourceColour (a); now.second = sourceColour (b); now.tag = sourceTag (a); now.tag2 = n > 2 && b != 0 && juce::BigInteger ((juce::int64) all).countNumberOfSetBits() > 2 ? juce::String ("+") : sourceTag (b); }
        if (all != moving) { moving = all; if (isMouseOver()) touch (true); }
        auto differs = [] (float x, float y) { return std::abs (x - y) > 0.0025f; };
        const bool changed = now.count != mod.count || now.tag != mod.tag || now.tag2 != mod.tag2 || now.discreet != mod.discreet || differs (now.from, mod.from) || differs (now.to, mod.to) || (now.count > 0 && (differs (now.now, mod.now) || differs (now.was, mod.was) || differs (now.glow, mod.glow) || differs (now.link, mod.link)));
        mod = now; if (changed) { theme::Halo::touch (*this); repaint(); }
    }
    if (learn || learn != learning) { learning = learn; repaint(); }
}
void Knob::touch (bool on) { ui.sources = on ? moving : 0; }

void Knob::paint (juce::Graphics& g)
{
    const theme::Halo::Scope beyond (*this);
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
    const float shown = feel.follow (param.getValue(), isMouseButtonDown());
    const bool bipolar = param.getNormalisableRange().start < 0 && id != "volume";
    skin().knob (g, { std::floor (r.getCentreX()), std::floor (r.getCentreY()) }, std::floor (juce::jmin (r.getWidth(), r.getHeight())),
                 { shown, bipolar ? param.convertTo0to1 (0) : 0.0f, bipolar, feel.over (isMouseOverOrDragging()), feel.down (isMouseButtonDown()), isDepth, &mod, dormant });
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
    if (e.mods.isPopupMenu()) { ContextMenu::rightClick (*this, e, menu()); return; }
    if (const int s = tagAt (e.position); s != 0 && ui.patcher != nullptr) { patching = true; ui.patcher->press (s, *this, e); return; }
    if (style == Round) setMouseDragSensitivity (ui.proc.prefs->dragSpeed.load() == 0 ? 320 : ui.proc.prefs->dragSpeed.load() == 2 ? 95 : 170);
    Slider::mouseDown (e);
}

void Knob::mouseDrag (const juce::MouseEvent& e) { if (patching) { if (ui.patcher != nullptr) ui.patcher->drag (e); } else Slider::mouseDrag (e); }
void Knob::mouseUp (const juce::MouseEvent& e)   { if (std::exchange (patching, false)) { if (ui.patcher != nullptr) ui.patcher->release (e); } else Slider::mouseUp (e); }
void Knob::mouseMove (const juce::MouseEvent& e)
{
    Slider::mouseMove (e); if (style != Round) return;
    const auto wanted = tagAt (e.position) != 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor; if (getMouseCursor() != juce::MouseCursor (wanted)) setMouseCursor (wanted);
}
int Knob::tagAt (juce::Point<float> p) const
{
    if (labelSource != 0 && entry == nullptr && p.y >= (float) getHeight() - 12) return labelSource;
    if (style != Round || mod.count == 0 || dormant || entry != nullptr) return 0;
    const auto r = getLocalBounds().toFloat().withTrimmedBottom (12); const auto q = Skin::knobTags ({ std::floor (r.getCentreX()), std::floor (r.getCentreY()) }, std::floor (juce::jmin (r.getWidth(), r.getHeight())) * 0.5f - 0.5f, mod);
    return q[0].contains (p) ? routes[0] : q[1].contains (p) && mod.tag2 != "+" ? routes[1] : 0;
}

juce::PopupMenu Knob::menu()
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
    return m;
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
    const bool route = id.startsWith ("mx"); if (route && id.endsWith ("_dst")) { setTooltip (helpFor (id)); setTitle (p->getName (60)); return; }          // TargetChoice does the rest
    const Heads heads = route ? Heads { { 1, "LFOs" }, { 4, "Envelopes" }, { 7, "Playing" }, { 12, "Macros" }, { 16, "Other" } } : Heads();
    for (int i = 0; i < p->choices.size(); ++i)
    {
        if (const auto head = heads.find (i); head != heads.end()) addSectionHeading (head->second);
        addItem (p->choices[i], i + 1);
    }
    setTooltip (helpFor (id));
    setTitle (p->getName (60));
    attach (*p, 1);                                      // by item number: positions from 0 to 1 are not evenly spaced in lists that have grown
}

void forEachTarget (const Processor& p, const std::function<void (int, const juce::String&, const juce::String&, int)>& f)
{
    static const std::map<int, const char*> heads { { 1, "Oscillators" }, { dCut1, "Filters" }, { dAmp, "Amp and LFOs" }, { dDist, "Every effect of a kind" }, { dCoreX, "Engine Core" }, { dLfo3, "LFO 3 and sampler" } };
    juce::String group; const auto names = choices::dests();
    for (int d = 1; d < dFxControl; ++d)
    {
        if (d >= dFxMain && d < dCoreX) continue;
        if (const auto h = heads.find (d); h != heads.end()) group = h->second;
        f (d, names[d], group, -1); if (d == dDrive1) f (dDrive2, names[dDrive2], group, -1);
    }
    for (int letter = 0; letter < kNumFx; ++letter)
    {
        const int u = kDefaultFxOrder[(size_t) letter], id = p.fxIn (u); const auto title = unitName (u) + "  " + fxType (id).name;
        const auto* extra = id == fxDist ? distInfo ((int) p.fxValue (u, 0)).extra : nullptr;
        for (int c = 0; c < (int) fxType (id).controls.size(); ++c) if (const int d = fxDest (letter, id, c); d != dOff && controlLabel (id, p.variantOf (u), c) != nullptr && (extra == nullptr || c < Distortion::x1 || extra[c - Distortion::x1] != nullptr)) f (d, p.destName (d), title, u);
    }
}
TargetChoice::TargetChoice (Ui& u, const juce::String& id) : Choice (u, id), Ticking (u), ui (u), param (*u.proc.apvts.getParameter (id))
{
    refresh();
    attachment = std::make_unique<juce::ParameterAttachment> (param, [this] (float) { shownFor = {}; refresh(); });
    onChange = [this] { if (const int d = getSelectedId() - 1; d >= 0) attachment->setValueAsCompleteGesture ((float) d); };
}
void TargetChoice::refresh()
{
    const int now = juce::roundToInt (param.convertFrom0to1 (param.getValue())); juce::String key (now); for (int u = 0; u < kNumFx; ++u) { const int id = ui.proc.fxIn (u); key << "," << id; if (id == fxDist) key << ":" << (int) ui.proc.fxValue (u, 0); else if (id == fxFilter || id == fxReverb) key << ":" << ui.proc.variantOf (u); }
    if (key == shownFor) return;
    shownFor = key; clear (juce::dontSendNotification); addSectionHeading ("No target"); addItem ("Off", 1);          // every column begins with a heading, so that they line up
    juce::PopupMenu part; juce::String group; int unit = -1; bool effects = false;
    auto flush = [&] { if (part.getNumItems() > 0) getRootMenu()->addSubMenu (group, part); part = {}; };
    forEachTarget (ui.proc, [&] (int d, const juce::String& name, const juce::String& head, int u)
    {
        if (u < 0) { if (head != group) { if (d == dCut1 || d == dCoreX) getRootMenu()->addColumnBreak(); addSectionHeading (head); group = head; } addItem (name, d + 1); return; }
        if (! std::exchange (effects, true)) { getRootMenu()->addColumnBreak(); addSectionHeading ("Any control of an effect"); group = {}; }
        if (u != unit) { flush(); unit = u; group = head; }
        part.addItem (d + 1, name);
    });
    flush(); setSelectedId (now + 1, juce::dontSendNotification);
    if (getSelectedId() != now + 1) setText (ui.proc.destName (now), juce::dontSendNotification);      // a control that the effect now in that unit does not have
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

RouteSwitch::RouteSwitch (Ui& u, const juce::String& id, const juce::String& name, bool isBrief)
    : source (name), brief (isBrief), attachment (*u.proc.apvts.getParameter (id), [this] (float v)
      {
          current = v > 0.5f; repaint();
          setTooltip (current ? source + " goes straight to the output, past Engine Core and all effects. Click to send it through them." : source + " goes through Engine Core and the effects. Click to send it straight to the output instead.");
      })
{
    setTitle (u.proc.apvts.getParameter (id)->getName (60)); setMouseClickGrabsKeyboardFocus (false); attachment.sendInitialUpdate();
}
void RouteSwitch::mouseDown (const juce::MouseEvent& e) { held = ! e.mods.isPopupMenu(); repaint(); }
void RouteSwitch::mouseUp (const juce::MouseEvent& e) { if (std::exchange (held, false) && getLocalBounds().contains (e.getPosition())) attachment.setValueAsCompleteGesture (current ? 0.0f : 1.0f); repaint(); }
void RouteSwitch::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const float lamp = lights.aim (0, current ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), pressed = lights.aim (1, held ? 1.0f : 0.0f, motion::kPressIn, motion::kPressOut);
    face (g, r, lamp, lights.aim (2, hovered && ! current ? 1.0f : 0.0f), pressed); const auto c = segmentInk.interpolatedWith (onAccent, lamp); const float y = std::round (pressed);
    drawText (g, brief ? (current ? "OUT" : "FX") : current ? "Direct out" : "Core + FX", r.translated (0, y).withTrimmedRight (brief ? 0.0f : 8.0f), 10, c, juce::Justification::centred, true);
    if (! brief) arrow (g, { r.getRight() - 8, r.getCentreY() + y }, current ? 1 : 2, c);          // straight on, or down into the chain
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
void switchSource (Ui& ui, const juce::String& id, bool on)
{
    auto& p = *ui.proc.apvts.getParameter (id); p.beginChangeGesture(); p.setValueNotifyingHost (on ? 1.0f : 0.0f); p.endChangeGesture();
}
bool SourceState::follow (Ui& ui, int source)
{
    const auto k = source == 2 ? juce::String ("smp_") : "o" + juce::String (source + 1) + "_"; const auto was = what; const auto said = why; const float before = level;
    const bool lit = ui.proc.value (k + "on") > 0.5f; const float raw = ui.proc.sourceLevel (source);
    level = lit && raw > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (raw) + 54) / 54) : 0.0f;
    quiet = lit && raw < 0.001f && ui.proc.activeVoices() > 0 ? quiet + 1 : 0; why = {};
    if (! lit)
    {
        const bool fm = ui.proc.value ("fm") > 0.0005f, ring = ui.proc.value ("ring") > 0.0005f;
        what = source == 1 && (fm || ring) && ui.proc.value ("o1_on") > 0.5f ? feeding : off;
        if (what == feeding) why = fm && ring ? "Still drives FM and Ring" : fm ? "Still drives FM" : "Still drives Ring";
    }
    else if (ui.proc.value (k + "level") < 0.0005f && ui.proc.liveMod (source == 2 ? dSmpLevel : dLvl1 + source) < 0.0005f) { what = silent; why = "Level is 0"; }
    else if (source == 2 && ui.proc.sampleSet() == nullptr) { what = silent; why = "No sample"; }
    else if (quiet > 12) { what = silent; why = "No output"; }
    else what = on;
    return what != was || why != said || std::abs (level - before) > 0.012f;
}
void SourceState::paint (juce::Graphics& g, juce::Rectangle<float> r) const
{
    if (lit())
    {
        const juce::Rectangle<float> strip (r.getRight() - 7, r.getY() + 4, 4, r.getHeight() - 8);
        ladder (g, strip, level, true);
        if (what != silent) return;
        const float w = std::ceil (textWidth (why, 10, true)) + 10; const juce::Rectangle<float> tag (r.getRight() - w - 10, r.getBottom() - 16, w, 12);
        g.setColour (hot); g.fillRect (tag); drawText (g, why, tag, 10, juce::Colours::black, juce::Justification::centred, true); return;
    }
    const auto c = r.getCentre(); const bool words = r.getHeight() > 60;
    const juce::Rectangle<float> plaque = juce::Rectangle<float> (60, 24).withCentre (c.translated (words || r.getWidth() < 300 ? 0.0f : -118.0f, words ? -8.0f : 0.0f));
    g.setColour (juce::Colour (0xff05070c)); g.fillRect (plaque); g.setColour (steel); g.drawRect (plaque, 1.0f);
    drawText (g, "OFF", plaque, 20, juce::Colour (0xff8a96ad), juce::Justification::centred, true);
    if (! words && r.getWidth() > 300) drawText (g, "Click to switch on, or drop a sample", { plaque.getRight() + 10, r.getY(), 300, r.getHeight() }, 10, juce::Colour (0xff66728a), juce::Justification::centredLeft, true);
    if (words) drawText (g, what == feeding ? why : "Click to switch on", { r.getX(), plaque.getBottom() + 4, r.getWidth(), 12 }, 10, what == feeding ? violet : juce::Colour (0xff66728a), juce::Justification::centred, true);
}
TableDisplay::TableDisplay (Ui& u, int o) : Ticking (u), ui (u), osc (o), pos (*u.proc.apvts.getParameter ("o" + juce::String (o + 1) + "_pos"))
{
    setTooltip ("Drag up or down to scan the wavetable. Double-click to edit it. Drop a WAV here to import it.");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}
void TableDisplay::tick()
{
    const float p = juce::jlimit (0.0f, 1.0f, pos.getValue() + (ui.proc.activeVoices() > 0 ? ui.proc.liveMod (dPos1 + osc) : 0.0f));
    auto t = ui.proc.tableFor (osc);
    const auto was = state.what; const auto why = state.why;
    if (state.follow (ui, osc)) { if (state.what != was || state.why != why) repaint(); else repaint (getWidth() - 8, 0, 8, getHeight()); }
    setMouseCursor (state.lit() ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
    if (t != table || std::abs (p - shown) > 0.002f) { table = t; shown = p; repaint(); }
}
void TableDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    if (! state.lit())                                    // off: a dark screen, with the outline of the wave that would play
    {
        g.setColour (juce::Colour (0xff030407)); g.fillRect (r); bevel (g, r, false, 2);
        if (table != nullptr)
        {
            juce::Path p; const float pos_ = juce::jmax (0.0f, shown) * (float) (table->numFrames() - 1);
            for (int i = 0; i <= 64; ++i) { const float x = r.getX() + 8 + (r.getWidth() - 16) * (float) i / 64, y = r.getCentreY() - juce::jlimit (-1.1f, 1.1f, table->read (4, pos_, juce::jmin (0.9999f, (float) i / 64))) * r.getHeight() * 0.36f; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            juce::Path broken; const float dash[] = { 3, 4 }; juce::PathStrokeType (1.0f).createDashedStroke (broken, p, dash, 2);
            g.setColour (state.what == SourceState::feeding ? violet.withAlpha (0.65f) : juce::Colour (0xff39435a)); g.fillPath (broken);
        }
        state.paint (g, r);
        if (hover) { g.setColour (cobalt.withAlpha (0.8f)); g.fillRect (r.reduced (2)); drawText (g, "Drop to import", r, 10, onAccent, juce::Justification::centred, true); }
        return;
    }
    lcd (g, r);
    if (table == nullptr) return;
    {
        const juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (r.reduced (2).toNearestInt());
        const int frames = table->numFrames(), detail = ui.proc.prefs->waveDetail.load(), shownFrames = juce::jmin (frames, 8 << detail), points = 48 << detail;
        const bool flat = ui.proc.prefs->waveView.load() != 0;               // only the present wave, large
        const float skew = frames > 1 && ! flat ? 26.0f : 0.0f, rise = frames > 1 && ! flat ? r.getHeight() * 0.40f : 0.0f;
        const float w = r.getWidth() - 18 - skew, amp = (r.getHeight() - rise - 10) * (frames > 1 && ! flat ? 0.34f : 0.40f);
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
    state.paint (g, r);
    if (hover) { g.setColour (cobalt.withAlpha (0.8f)); g.fillRect (r.reduced (2)); drawText (g, "Drop to import", r, 10, onAccent, juce::Justification::centred, true); }
}
void TableDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (e.getNumberOfClicks() < 2) woke = ! state.lit();
    if (woke) { if (! state.lit()) switchSource (ui, "o" + juce::String (osc + 1) + "_on", true); return; }
    dragStart = pos.getValue(); pos.beginChangeGesture();
}
void TableDisplay::mouseDrag (const juce::MouseEvent& e) { if (! woke) pos.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() / 110.0f)); }
void TableDisplay::mouseUp (const juce::MouseEvent&) { if (! woke) pos.endChangeGesture(); }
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

juce::Colour idle (juce::Colour c) { return c.withMultipliedSaturation (0.45f).withMultipliedBrightness (0.62f); }        // of a source that moves nothing

// ------------------------------------------------- LFO and envelope windows
SourceFrame::SourceFrame (Ui& u, int s, int titleWidth, int rightInset) : Ticking (u), ui (u), source (s), left (titleWidth), right (rightInset)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor); setMouseClickGrabsKeyboardFocus (false);
    setTooltip ("Drag this label onto a knob, and " + choices::sources()[s] + " will move it. To reach a knob on another page, wait over that page's button on the way.");
}
juce::Rectangle<int> SourceFrame::label() const
{
    const float room = (float) (getWidth() - right) - 4 - (float) left - 21; const auto text = targets.isNotEmpty() ? targets : juce::String ("not used");
    return { left, 2, 21 + (int) std::ceil (juce::jmin (room, textWidth (text, 10, true))) + 2, 15 };
}
void SourceFrame::mouseDown (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu() && ui.patcher != nullptr) ui.patcher->press (source, *this, e); }
void SourceFrame::mouseDrag (const juce::MouseEvent& e) { if (ui.patcher != nullptr) ui.patcher->drag (e); }
void SourceFrame::mouseUp (const juce::MouseEvent& e)   { if (ui.patcher != nullptr) ui.patcher->release (e); repaint (label()); }
void SourceFrame::tick()
{
    auto* page = getParentComponent(); if (page == nullptr || ! page->isShowing()) { if (ui.source == source) ui.source = 0; return; }
    if (page->isMouseOver (true) && getBounds().contains (page->getMouseXYRelative())) ui.source = source; else if (ui.source == source) ui.source = 0;
    if (const auto t = movedBy (ui.proc, source); t != targets) { targets = t; repaint(); }
    const bool on = targets.isNotEmpty() && ui.proc.activeVoices() > 0; const float v = on ? juce::jlimit (-1.0f, 1.0f, ui.proc.liveSource (source)) : 0.0f;
    const float glow = on ? juce::jmin (1.0f, 0.6f + 9 * std::abs (v - value)) : 0.0f, shine = lamp + (glow - lamp) * (glow > lamp ? 0.6f : 0.16f), wanted = (ui.sources >> source & 1u) ? 1.0f : ui.source == source && targets.isNotEmpty() ? 0.45f : 0.0f;
    if (on != playing || std::abs (v - value) > 0.004f || std::abs (shine - lamp) > 0.02f) { playing = on; value = v; lamp = shine; repaint (0, 0, getWidth(), 19); }
    if (std::abs (wanted - link) > 0.01f) { link += (wanted - link) * 0.45f; if (std::abs (wanted - link) < 0.02f) link = wanted; repaint(); }
}
void SourceFrame::paint (juce::Graphics& g)
{
    const auto own = sourceColour (source); const bool used = targets.isNotEmpty(); const float end = (float) (getWidth() - right) - 4;
    g.setColour (ground); g.fillRect ((float) left, 4.0f, end - (float) left, 11.0f);
    const juce::Rectangle<float> tag ((float) left, 4, 17, 11);
    if (used) { g.setColour (own.withMultipliedBrightness (0.55f + 0.45f * lamp)); g.fillRect (tag); } else { g.setColour (steel); g.drawRect (tag, 1.0f); }
    drawText (g, sourceTag (source), tag, 10, used ? juce::Colours::black : juce::Colour (0xff66728a), juce::Justification::centred, true);
    // What it moves: all of it, or the first and how many more
    const auto box = juce::Rectangle<float>::leftTopRightBottom (tag.getRight() + 4, 3, end, 16); auto text = used ? targets : juce::String ("not used"); const auto list = juce::StringArray::fromTokens (targets, ",", {});
    if (used && textWidth (text, 10, true) > box.getWidth() && list.size() > 1) for (int n = list.size() - 1; n > 0; --n) { text = targets; juce::StringArray some; for (int i = 0; i < n; ++i) some.add (list[i].trim()); text = some.joinIntoString (", ") + " +" + juce::String (list.size() - n); if (textWidth (text, 10, true) <= box.getWidth()) break; }
    const bool over = isMouseOver() || isMouseButtonDown();                         // it can be picked up
    if (over) { g.setColour (own); g.drawRect (tag.expanded (1), 1.0f); }
    drawText (g, text, box, 10, used ? own.interpolatedWith (juce::Colours::white, over ? 0.8f : 0.35f) : juce::Colour (over ? 0xffc4cede : 0xff66728a), juce::Justification::centredLeft, used);
    // Its value now, along the whole width of the window
    const auto rail = juce::Rectangle<float> (4, 15, (float) getWidth() - 8, 3); g.setColour (juce::Colours::black); g.fillRect (rail); if (used) { g.setColour (own.withMultipliedBrightness (0.35f)); g.fillRect (rail.reduced (0, 1)); }
    if (playing) { const bool both = sourceIsBipolar (source); const float zero = both ? rail.getCentreX() : rail.getX(), x = zero + value * rail.getWidth() * (both ? 0.5f : 1.0f); g.setColour (own); g.fillRect (juce::jmin (zero, x), rail.getY(), std::abs (x - zero), 3.0f); g.setColour (juce::Colours::white); g.fillRect (juce::jlimit (rail.getX(), rail.getRight() - 3, x - 1.5f), rail.getY(), 3.0f, 3.0f); }
    if (link > 0.01f) { g.setColour (own.withAlpha (link)); g.drawRect (getLocalBounds().toFloat(), 2.0f); g.setColour (own.withAlpha (0.35f * link)); g.drawRect (getLocalBounds().toFloat().reduced (2), 2.0f); }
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
    auto v = [&] (const char* s) { return ui.proc.value (id (s)); };
    if (env == 2) return { v ("delay"), v ("a"), v ("hold"), v ("d"), v ("s"), v ("r"), v ("loop") };
    return { 0, v ("a"), 0, v ("d"), v ("s"), v ("r"), 0 };
}
EnvScreen::Plan EnvScreen::plan() const
{
    Plan p {}; p.e = read(); const auto& e = p.e; const auto q = plot();
    auto width = [] (float t) { return std::pow (t, 0.4f); };     // compress time so short stages stay visible
    const float w[] = { width (e[0]) * (e[0] > 0.001f ? 1.0f : 0.0f), width (e[1]), width (e[2]) * (e[2] > 0.001f ? 1.0f : 0.0f), width (e[3]), 0.5f, width (e[5]) };
    float total = 0; for (float v : w) total += v;
    const float scale = q.getWidth() / juce::jmax (4.2f, total); p.x[0] = q.getX(); for (int i = 0; i < 6; ++i) p.x[i + 1] = p.x[i] + w[i] * scale;
    return p;
}
EnvScreen::EnvScreen (Ui& u, int index) : Ticking (u), ui (u), env (index)
{
    setTitle (env == 3 ? juce::String ("Sampler envelope") : "Envelope " + juce::String (env + 1)); setMouseClickGrabsKeyboardFocus (false);
    setTooltip ("Drag the square handles: sideways for the times, up and down for the sustain level. Hold Shift for fine steps, double-click a handle to reset it.");
}
juce::Point<float> EnvScreen::placeOf (Handle h) const
{
    const auto p = plan(); const auto q = plot(); const float level = h == delay || h == release ? 0.0f : h == decay || h == sustain ? p.e[4] : 1.0f;
    return { p.x[(int) h], q.getBottom() - level * q.getHeight() };
}
EnvScreen::Handle EnvScreen::handleAt (juce::Point<float> at) const
{
    Handle best = none; float d = 11;
    for (auto h : { release, sustain, decay, hold, attack, delay }) if (offers (h)) if (const float away = placeOf (h).getDistanceFrom (at); away < d - (best != none ? 0.5f : 0.0f)) { d = away; best = h; }
    return best;
}
void EnvScreen::takeOver()
{
    if (! following()) return;
    ui.proc.beginEdit(); for (auto* s : { "a", "d", "s", "r" }) ui.proc.setValue (juce::String ("smp_") + s, ui.proc.value (juce::String ("e1_") + s)); ui.proc.setValue ("smp_env", 1);
}
juce::String EnvScreen::readout (Handle h) const
{
    auto text = [this] (const char* s) { return ui.proc.apvts.getParameter (id (s))->getCurrentValueAsText(); };
    switch (h)
    {
        case delay: return "Delay " + text ("delay"); case attack: return "Attack " + text ("a"); case hold: return "Hold " + text ("hold");
        case decay: return "Decay " + text ("d") + "  Sustain " + text ("s"); case sustain: return "Sustain " + text ("s"); case release: return "Release " + text ("r"); case none: default: return {};
    }
}
void EnvScreen::mouseMove (const juce::MouseEvent& e)
{
    const auto h = handleAt (e.position); if (h != over) { over = h; repaint(); }
    setMouseCursor (h == none ? juce::MouseCursor::NormalCursor : h == decay ? juce::MouseCursor::DraggingHandCursor : h == sustain ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
}
void EnvScreen::mouseDown (const juce::MouseEvent& e)
{
    held = e.mods.isPopupMenu() ? none : handleAt (e.position); over = held; gestures = false; if (held == none) return;
    pointer = e.position; grip = placeOf (held); repaint();
}
void EnvScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (held == none || (! gestures && e.getDistanceFromDragStart() < 2)) return;
    if (! gestures) { takeOver(); gestures = true; if (held != sustain) ui.proc.apvts.getParameter (id (timeOf (held)))->beginChangeGesture(); if (held == decay || held == sustain) ui.proc.apvts.getParameter (id ("s"))->beginChangeGesture(); }
    grip += (e.position - pointer) * (e.mods.isShiftDown() ? 0.15f : 1.0f); pointer = e.position;
    const auto q = plot(); auto set = [this] (const char* s, float v) { auto& p = *ui.proc.apvts.getParameter (id (s)); const auto r = p.getNormalisableRange(); p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (r.start, r.end, v))); };
    if (held == decay || held == sustain) set ("s", (q.getBottom() - grip.y) / q.getHeight());
    if (held != sustain)
    {
        // The inverse of plan(): the width that this stage needs for its end to lie under the mouse, also while the drawing shrinks to fit
        const auto p = plan(); float total = 0, before = 0; const float now = p.x[6] - p.x[0], unit = now / juce::jmax (1.0e-3f, [&] { float t = 0; const auto& v = p.e; auto w = [] (float x) { return std::pow (x, 0.4f); }; t = (v[0] > 0.001f ? w (v[0]) : 0) + w (v[1]) + (v[2] > 0.001f ? w (v[2]) : 0) + w (v[3]) + 0.5f + w (v[5]); total = t; return t; }());
        const int k = (int) held; const float mine = (p.x[k] - p.x[k - 1]) / unit; before = (p.x[k - 1] - p.x[0]) / unit; const float rest = total - mine, X = juce::jlimit (0.0f, q.getWidth() * 0.985f, grip.x - q.getX()), W = q.getWidth();
        float w = X * 4.2f / W - before; if (rest + w > 4.2f) w = (X * rest - before * W) / (W - X);
        set (timeOf (held), std::pow (juce::jmax (0.0f, w), 2.5f));
    }
    tick(); repaint();
}
void EnvScreen::mouseUp (const juce::MouseEvent&)
{
    if (gestures) { if (held != sustain) ui.proc.apvts.getParameter (id (timeOf (held)))->endChangeGesture(); if (held == decay || held == sustain) ui.proc.apvts.getParameter (id ("s"))->endChangeGesture(); }
    gestures = false; held = none; repaint();
}
void EnvScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = handleAt (e.position); if (h == none || following()) return;
    auto reset = [this] (const char* s) { auto& p = *ui.proc.apvts.getParameter (id (s)); p.beginChangeGesture(); p.setValueNotifyingHost (p.getDefaultValue()); p.endChangeGesture(); };
    reset (h == sustain ? "s" : timeOf (h));
}
void EnvScreen::tick()
{
    const auto now = read();
    if (! std::equal (now.begin(), now.end(), last)) { std::copy (now.begin(), now.end(), last); still.invalidate(); repaint(); }
    if (const bool moves = env == 3 ? ! following() && ui.proc.value ("smp_on") > 0.5f : movedBy (ui.proc, 4 + env).isNotEmpty(); moves != used) { used = moves; still.invalidate(); repaint(); }
    // The light sits on the curve at the stage and the level that the newest note has reached
    const int stage = ui.proc.envelopeStage (env); const float level = ui.proc.envelopeLevel (env); float shine = 0; auto at = dot;
    if (used && stage != Envelope::Idle && ui.proc.activeVoices() > 0)
    {
        const auto p = plan(); const auto q = plot(); const float sustain_ = p.e[4]; shine = 1;
        auto fall = [] (float v, float from, float to) { const float u = from - to < 0.001f ? 1.0f : std::sqrt (juce::jlimit (0.0f, 1.0f, (v - to) / (from - to))), t = 1 - u; return 0.5f * u * t + t * t; };      // the inverse of the curve that paint() draws
        const float x = stage == Envelope::Delay ? 0.5f * (p.x[0] + p.x[1]) : stage == Envelope::Attack ? p.x[1] + (p.x[2] - p.x[1]) * level : stage == Envelope::Hold ? 0.5f * (p.x[2] + p.x[3])
                      : stage == Envelope::Decay ? p.x[3] + (p.x[4] - p.x[3]) * fall (level, 1, sustain_) : stage == Envelope::Sustain ? 0.5f * (p.x[4] + p.x[5]) : p.x[5] + (p.x[6] - p.x[5]) * fall (juce::jmin (level, sustain_), juce::jmax (0.001f, sustain_), 0);
        at = { x, q.getBottom() - level * q.getHeight() };
    }
    if (std::abs (shine - light) > 0.01f || at.getDistanceFrom (dot) > 0.3f) { light = shine; dot = at; repaint(); }
}
void EnvScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(), q = plot(); const auto full = env == 3 ? ice : sourceColour (4 + env), own = used ? full : idle (full);
    still.draw (g, *this, [&] (juce::Graphics& b)
    {
        lcd (b, r); const auto pl = plan(); const auto& e = pl.e;
        auto y = [&] (float v) { return q.getBottom() - v * q.getHeight(); };
        juce::Path p; p.startNewSubPath (pl.x[0], y (0));
        auto line = [&] (int k, float v) { p.lineTo (pl.x[k], y (v)); };
        auto curve = [&] (int k, float v) { p.quadraticTo (pl.x[k - 1] + (pl.x[k] - pl.x[k - 1]) * 0.25f, y (v), pl.x[k], y (v)); };
        line (1, 0); line (2, 1); line (3, 1); curve (4, e[4]); line (5, e[4]); curve (6, 0);
        juce::Path f (p); f.closeSubPath();
        b.setGradientFill ({ own.withAlpha (0.34f), 0, q.getY(), own.withAlpha (0.05f), 0, q.getBottom(), false }); b.fillPath (f);
        trace (b, p, own.interpolatedWith (juce::Colours::white, 0.15f), 1.4f);
        if (e[6] > 0.5f) drawText (b, "LOOP", r.reduced (6, 5), 10, violet, juce::Justification::topRight, true);
        if (following()) drawText (b, "Follows envelope 1. Drag a handle to give the sampler its own.", r.reduced (8, 5), 10, notice, juce::Justification::topRight, true);
        glass (b, r);
    });
    // The handles, larger and lit under the mouse, with what they are set to
    const bool aimed = over != none || held != none || isMouseOver();
    for (auto h : { delay, attack, hold, decay, sustain, release })
    {
        if (! offers (h)) continue;
        const auto at = placeOf (h); const bool lit = h == held || (held == none && h == over); const float d = lit ? 9.0f : aimed ? 7.0f : 5.0f; const auto box = juce::Rectangle<float> (d, d).withCentre ({ std::round (at.x), std::round (at.y) });
        g.setColour (juce::Colours::black); g.fillRect (box.expanded (1)); g.setColour (lit ? juce::Colours::white : hot.withAlpha (aimed ? 1.0f : 0.85f)); g.fillRect (box); if (lit) { g.setColour (full); g.drawRect (box, h == held ? 3.0f : 2.0f); }
    }
    if (const auto h = held != none ? held : over; h != none)
    {
        const auto at = placeOf (h); const auto t = readout (h); const float w = textWidth (t, 10, true) + 8; const juce::Rectangle<float> tag (juce::jlimit (3.0f, juce::jmax (3.0f, r.getRight() - w - 3), at.x - w * 0.5f), at.y > r.getCentreY() ? at.y - 21 : at.y + 9, w, 13);
        g.setColour (juce::Colours::black.withAlpha (0.92f)); g.fillRect (tag); g.setColour (full); g.drawRect (tag, 1.0f); drawText (g, t, tag, 10, juce::Colours::white, juce::Justification::centred, true);
    }
    if (light < 0.01f) return;
    g.setColour (own.withAlpha (0.5f)); g.fillRect (std::floor (dot.x), dot.y, 1.0f, q.getBottom() - dot.y);
    theme::light::bloom (g, dot, 13, own, 0.9f); g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (dot));
}
} // namespace ht
