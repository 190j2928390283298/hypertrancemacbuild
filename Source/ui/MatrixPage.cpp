#include "MatrixPage.h"
#include "Skin.h"
#include "Light.h"

namespace ht
{
using namespace theme;
using Point = juce::Point<float>;
namespace
{
    constexpr float kBayHeight = 413, kFloor = 404;       // cables come to rest on the lower rail
    const juce::Rectangle<float> kSources { 4, 4, 228, kBayHeight }, kWork { 236, 4, 386, kBayHeight }, kDests { 626, 4, 610, kBayHeight };
    const juce::Rectangle<float> kStrip { 241, 22, 376, 68 };                           // its tallest, with a cable selected
    constexpr float kJack = 30, kGrab = 16;

    // Three columns of outputs, reading order.
    constexpr int kOutputs[18] = { 1, 2, 3, 4, 5, 6, 7, 8, 17, 9, 10, 11, 12, 13, 14, 15, 16, 18 };
    // Four columns of inputs, grouped by the part of the synth they feed.
    constexpr int kInputs[4][8] = { { dPitch1, dPos1, dLvl1, dPan1, dDetune1, dFm, dRing, dSub }, { dPitch2, dPos2, dLvl2, dPan2, dDetune2, dNoise, dPitch, dDetune },
                                    { dCut1, dRes1, dDrive1, dCut2, dRes2, dCut12, dAmp, dPan }, { dLfo1, dLfo2, dLfo3, dDist, dFxCut, dDelayMix, dRevMix, dWidth } };
    // Then four narrow ones: the main control and the mix of each effects unit, Engine Core, and the sampler.
    constexpr const char* kInputHeads[8] = { "Oscillator 1", "Oscillator 2", "Filter, amp", "LFO, effects", "FX unit", "FX mix", "Core", "Sampler" };
    constexpr float kColumnX[8] = { 630, 718, 806, 894, 982, 1030, 1075, 1153 };
    constexpr bool narrow (int d) { return d >= dFxMain && d < dCoreX; }
    juce::String shortName (int d)
    {
        if (d >= dSmpLevel) return juce::StringArray { "Level", "Pan", "Pitch", "Pos", "Size", "Density", "Spray", "Random", "Detune", "Spread", "Scan" }[d - dSmpLevel];
        if (d >= dCoreX && d < dLfo3) return juce::StringArray { "X", "Y", "Amount", "Tune" }[d - dCoreX];
        switch (d) { case dLfo3: return "LFO 3"; case dLfo1: return "LFO 1"; case dLfo2: return "LFO 2"; case dDist: return "Dist"; case dFxCut: return "Cutoff"; case dDelayMix: return "Delay"; case dRevMix: return "Reverb"; case dCut12: return "Cut 1+2"; case dDetune: return "Detune"; case dPitch: return "Pitch"; case dSub: return "Sub"; default: break; }
        return narrow (d) ? juce::String::charToString ((juce::juce_wchar) ('A' + (d - dFxMain) % 10)) : choices::dests()[d];
    }
    // The controls of an effects unit share one socket, the one marked with its letter, and Drive 2 sits with Drive 1
    constexpr int jackOf (int d) { return d == dDrive2 ? (int) dDrive1 : fxPlaceOf (d).letter >= 0 ? dFxMain + fxPlaceOf (d).letter : d; }
    constexpr int kNumJacks = dFxControl;

    float smoothTowards (float now, float target) { return std::abs (target - now) < 0.004f ? target : now + (target - now) * 0.5f; }
}

juce::Colour cableColour (int source) { return skin().cable (source); }

int PatchBay::socketOf (int d) { return jackOf (d); }
Point PatchBay::outputJack (int source)
{
    for (int i = 0; i < 18; ++i) if (kOutputs[i] == source) return { kSources.getX() + 40 + (float) (i % 3) * 74, 60 + (float) (i / 3) * 64 };
    return {};
}
Point PatchBay::inputJack (int dest)
{
    dest = jackOf (dest);
    if (dest >= dSmpLevel) return { kColumnX[7] + 18, 57 + (float) (dest - dSmpLevel) * 33.5f };
    if (dest >= dCoreX && dest < dLfo3)  return { kColumnX[6] + 18, 59 + (float) (dest - dCoreX) * 46 };
    if (narrow (dest)) return { kColumnX[4 + (dest - dFxMain) / 10] + 18, 57 + (float) ((dest - dFxMain) % 10) * 37 };
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 8; ++r) if (kInputs[c][r] == dest && dest > 0) return { kColumnX[c] + 18, 59 + (float) r * 46 };
    return {};
}

PatchBay::PatchBay (Ui& u, MatrixSelection& s)
    : Ticking (u), ui (u), selection (s),
      invert ("Invert", "Flip the direction of this modulation.", [this] { routing::invert (ui.proc, selection.slot); }),
      polarity ("Bipolar", "Bipolar swings both ways around the knob. Unipolar only pushes one way.", [this] { routing::togglePolarity (ui.proc, selection.slot); }),
      remove ("Unplug", "Remove this cable. The Delete key does the same.", [this] { routing::disconnect (ui.proc, selection.slot); }),
      vblank (this, [this] { frame(); })
{
    for (auto* b : { &invert, &polarity, &remove }) addChildComponent (b);
    setWantsKeyboardFocus (true);
    setTitle ("Patch bay");
    sync (true);
}

void PatchBay::resized()
{
    backdrop.invalidate();
    invert.setBounds (250, 65, 56, 20); polarity.setBounds (309, 65, 72, 20); remove.setBounds (384, 65, 60, 20);
}

void PatchBay::setActive (bool on)
{
    if (on == active) return;
    active = on; lastMs = 0;
    if (on) { sync (true); settle(); } else cancelPlugging();
}

// ------------------------------------------------------ Keeping in step
std::pair<Point, Point> PatchBay::endsOf (int slot) const
{
    // Cables that share a socket fan out slightly inside it, so each one can be seen and grabbed.
    const auto r = routing::get (ui.proc, slot);
    auto fan = [&] (bool output)
    {
        int n = 0, mine = 0;
        for (int i = 0; i < kNumMatrix; ++i)
            if (const auto q = routing::get (ui.proc, i); q.active() && (output ? q.src == r.src : jackOf (q.dst) == jackOf (r.dst))) { if (i == slot) mine = n; ++n; }
        const float gap = n > 1 ? juce::jmin (5.0f, 14.0f / (float) (n - 1)) : 0.0f;
        return ((float) mine - (float) (n - 1) * 0.5f) * gap;
    };
    return { outputJack (r.src) + Point (fan (true), 0), inputJack (r.dst) + Point (0, fan (false)) };
}

// Longer cables hang lower, neighbours hang by different amounts, and cables near the bottom
// are cut shorter so they do not all end up lying on the rail.
float PatchBay::slackOf (int slot) const
{
    const auto [a, b] = endsOf (slot);
    const float d = juce::jmax (30.0f, a.getDistanceFrom (b)), low = juce::jmax (a.y, b.y), room = kFloor - 6 - (0.7f * low + 0.15f * (a.y + b.y));
    const float spread = (float) ((slot * 5) % 8);
    const float sag = juce::jmin (30.0f + 0.10f * d + spread * 9.0f, juce::jmax (8.0f, room - spread * 5.0f));
    return juce::jmin (110.0f, 8.0f * sag * sag / (3.0f * d) + 1.0f);
}

// Brings the cables in line with the routes, whoever changed them: this page, the router,
// a preset, undo, a knob menu or the host.
void PatchBay::sync (bool settled)
{
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& c = cables[(size_t) i];
        const auto r = routing::get (ui.proc, i);
        if (! r.active())
        {
            if (c.on)
            {
                c.on = false;
                if (! settled && ! (mode == Mode::plugging && grabbed == i)) dropGhost (c.rope, cableColour (c.src), true);
                dirty (c.drawn.toFloat());
                if (selection.slot == i) selection.set (-1);
                if (grabbed == i) { mode = Mode::idle; grabbed = -1; }
            }
            continue;
        }
        const auto [a, b] = endsOf (i);
        if (! c.on || settled) { c.rope.reset (a, b, slackOf (i), settled); c.on = true; }
        else { c.rope.setSlack (slackOf (i)); c.rope.setEnds (a, b); }
        if (c.src != r.src || c.dst != r.dst) { c.src = r.src; c.dst = r.dst; repaint(); }
        if (! juce::approximatelyEqual (c.amt, r.amt)) { c.amt = r.amt; amountMoved (i); }
        if (c.pol != r.pol || c.via != r.via) { c.pol = r.pol; c.via = r.via; dirty (c.rope.bounds().expanded (3)); if (i == selection.slot) dirty (kStrip); }
    }
}

juce::Rectangle<float> PatchBay::tagArea (int i) const { return juce::Rectangle<float> (54, 30).withCentre (cables[(size_t) i].rope.at (tagAt (i)) + Point (1, 1)); }
void PatchBay::amountMoved (int i)
{
    dirty (tagArea (i)); if (i == selection.slot) dirty (kStrip);
    if (const int s = cables[(size_t) i].src; std::abs (sourceLevel[(size_t) s]) > 0.003f) dirty (cables[(size_t) i].rope.bounds().expanded (3));      // the light in it is scaled by the amount
}

void PatchBay::settle()
{
    ghosts.clear();
    for (auto& c : cables) if (c.on) { for (int k = 0; k < 900 && ! c.rope.asleep(); ++k) c.rope.step (kFloor); c.drawn = areaOf (c.rope); }
    repaint();
}
bool PatchBay::atRest() const
{
    for (const auto& c : cables) if (c.on && ! c.rope.asleep()) return false;
    return ghosts.empty() && mode == Mode::idle;
}
Point PatchBay::cablePoint (int slot, float t) const { return cables[(size_t) slot].rope.at (t); }

juce::Rectangle<int> PatchBay::areaOf (const Rope& r) const { return r.bounds().expanded (34, 30).getSmallestIntegerContainer(); }
void PatchBay::dirty (juce::Rectangle<float> r) { repaint (r.getSmallestIntegerContainer()); }

// Physics runs once per display frame, in fixed steps, and only for cables that are awake.
void PatchBay::frame()
{
    if (! active) return;
    const double ms = juce::Time::getMillisecondCounterHiRes();
    if (lastMs <= 0) lastMs = ms;
    owed = juce::jmin (0.05, owed + (ms - lastMs) * 0.001);
    lastMs = ms;
    int steps = 0;
    while (owed >= Rope::kStep) { owed -= Rope::kStep; ++steps; }
    if (steps > 0) advance (steps);
}

void PatchBay::run (double seconds)
{
    for (double t = 0; t < seconds; t += 1.0 / 30) { advance (4); tick(); }
}

void PatchBay::advance (int steps)
{
    for (auto& c : cables)
    {
        if (! c.on || c.rope.asleep()) continue;
        for (int k = 0; k < steps; ++k) c.rope.step (kFloor);
        const auto now = areaOf (c.rope);
        front.repaint (now.getUnion (c.drawn));
        c.drawn = now;
    }
    if (mode == Mode::plugging)
    {
        const auto before = areaOf (hand);
        for (int k = 0; k < steps; ++k) hand.step (kFloor);
        front.repaint (before.getUnion (areaOf (hand)));
    }
    for (auto& g : ghosts)
    {
        for (int k = 0; k < steps; ++k) g.rope.step (g.falling ? 700.0f : kFloor);
        g.life -= (float) steps * Rope::kStep * (g.falling ? 2.4f : 3.6f);
        const auto now = areaOf (g.rope);
        front.repaint (now.getUnion (g.drawn)); g.drawn = now;
    }
    ghosts.erase (std::remove_if (ghosts.begin(), ghosts.end(), [] (auto& g) { return g.life <= 0; }), ghosts.end());
}

// Thirty times a second: follow the routes, and sample the live signals for the activity display.
void PatchBay::tick()
{
    if (! active) return;
    sync (false);
    refreshStrip();
    if (mode == Mode::idle && isMouseOver() && ! (jackAt (mouse, kGrab) == hover)) { hover = jackAt (mouse, kGrab); repaint(); }
    if (messageTicks > 0 && --messageTicks == 0) dirty (kStrip);

    const bool sounding = ui.proc.activeVoices() > 0;
    bool moving[kNumSources] = {};
    for (int s = 1; s < kNumSources; ++s)
    {
        const float v = sounding || (s >= 9 && s <= 15) ? juce::jlimit (-1.0f, 1.0f, ui.proc.liveSource (s)) : s == 18 ? 1.0f : 0.0f;
        auto& h = history[(size_t) s];
        std::copy_backward (h.begin(), h.end() - 1, h.end());
        h[0] = v;
        const auto [lo, hi] = std::minmax_element (h.begin(), h.end());
        moving[s] = *hi - *lo > 0.01f;
        const float shown = smoothTowards (sourceLevel[(size_t) s], v);
        if (std::abs (shown - sourceLevel[(size_t) s]) > 0.003f) { sourceLevel[(size_t) s] = shown; dirty (juce::Rectangle<float> (60, 8).withCentre (outputJack (s) + Point (0, 22))); }
    }
    float shared[kNumJacks]; for (int d = 1; d < kNumJacks; ++d) shared[d] = ui.proc.liveMod (d);
    for (int d = dFxControl; d < kNumDests; ++d) if (const float v = ui.proc.liveMod (d); std::abs (v) > std::abs (shared[jackOf (d)])) shared[jackOf (d)] = v;
    for (int d = 1; d < kNumJacks; ++d)
    {
        const float scale = d <= dPitch2 ? 1.0f / 12.0f : 1.0f;
        const float v = smoothTowards (destLevel[(size_t) d], sounding ? juce::jlimit (-1.0f, 1.0f, shared[d] * scale) : 0.0f);
        if (std::abs (v - destLevel[(size_t) d]) > 0.003f) { destLevel[(size_t) d] = v; dirty (juce::Rectangle<float> (70, 8).withPosition (inputJack (d) + Point (18, 5))); }
    }
    for (const auto& c : cables) if (c.on && moving[c.src]) repaint (c.rope.bounds().expanded (3).getSmallestIntegerContainer());
}

// ----------------------------------------------------------- Finding things
PatchBay::Jack PatchBay::jackAt (Point p, float radius) const
{
    Jack best; float d = radius;
    for (int s = 1; s < kNumSources; ++s) if (const float q = outputJack (s).getDistanceFrom (p); q < d) { d = q; best = { true, s }; }
    for (int t = 1; t < kNumJacks; ++t)   if (const float q = inputJack (t).getDistanceFrom (p); q < d) { d = q; best = { false, t }; }
    return best;
}

// Tags win, then the nearest cable. Clicking the same crossing again moves on to the next cable there.
int PatchBay::cableAt (Point p, float& t) const
{
    for (int i = kNumMatrix; --i >= 0;)
        if (cables[(size_t) i].on && juce::Rectangle<float> (34, 13).withCentre (cables[(size_t) i].rope.at (tagAt (i))).contains (p)) { t = tagAt (i); return i; }
    int best = -1; float d = 7.0f;
    for (int i = 0; i < kNumMatrix; ++i)
        if (float at = 0; cables[(size_t) i].on)
            if (const float q = cables[(size_t) i].rope.distanceTo (p, at), bias = i == selection.slot ? 2.0f : 0.0f; q < 7.0f && q - bias < d) { d = q - bias; best = i; t = at; }
    return best;
}

// The sleeve of a plug, outside the socket itself.
int PatchBay::plugAt (Point p, bool& output) const
{
    int best = -1; float d = 8;
    for (int i = 0; i < kNumMatrix; ++i)
    {
        if (! cables[(size_t) i].on) continue;
        const auto& n = cables[(size_t) i].rope.nodes();
        for (int end = 0; end < 2; ++end)
        {
            const auto a = end == 0 ? n.front() : n.back(), towards = cables[(size_t) i].rope.at (end == 0 ? 0.09f : 0.91f), dir = (towards - a) / juce::jmax (1.0f, towards.getDistanceFrom (a));
            Point on;
            const float q = juce::Line<float> (a + dir * 13.0f, a + dir * 32.0f).getDistanceFromPoint (p, on), bias = i == selection.slot ? 4.0f : 0.0f;   // the selected plug is easier to grab
            if (q < 8.0f && q - bias < d) { d = q - bias; best = i; output = end == 0; }
        }
    }
    return best;
}

int PatchBay::topCableAt (Jack j) const
{
    if (selection.slot >= 0 && touches (selection.slot, j)) return selection.slot;
    for (int i = kNumMatrix; --i >= 0;) if (touches (i, j)) return i;
    return -1;
}

bool PatchBay::accepts (Jack j) const
{
    if (! j.valid() || j.output != movingOutput) return false;
    const auto r = routing::get (ui.proc, grabbed);
    const int src = movingOutput ? j.index : grabbed >= 0 ? r.src : pressed.index, dst = movingOutput ? (grabbed >= 0 ? r.dst : pressed.index) : j.index;
    const int other = routing::find (ui.proc, src, dst);
    return other < 0 || other == grabbed;
}

float PatchBay::emphasis (int i) const
{
    if (mode == Mode::plugging) return 0.4f;
    const Jack j = hover.valid() ? hover : focus;
    if (j.valid()) return touches (i, j) ? 1.0f : 0.35f;
    if (selection.slot >= 0) return i == selection.slot || i == hoverCable ? 1.0f : 0.62f;
    return 1.0f;
}

// ------------------------------------------------------------- Plugging
void PatchBay::beginPlugging (int slot, bool output, Point at)
{
    grabbed = slot; movingOutput = output; mode = Mode::plugging; mouse = at; snap = {};
    if (slot >= 0)
    {
        hand = cables[(size_t) slot].rope;
        selection.set (slot);
    }
    else
    {
        selection.set (-1);
        const auto from = pressed.output ? outputJack (pressed.index) : inputJack (pressed.index);
        hand.reset (output ? at : from, output ? from : at, 10, false);
    }
    hover = {}; hoverCable = -1;
    refreshStrip();
    repaint();
}

void PatchBay::finishPlugging()
{
    const int slot = grabbed;
    const auto r = routing::get (ui.proc, slot);
    const Jack to = snap.valid() ? snap : jackAt (mouse, 24);
    const auto colour = cableColour (slot >= 0 ? r.src : pressed.output ? pressed.index : to.valid() && to.output ? to.index : 0);
    mode = Mode::idle; grabbed = -1; snap = {}; front.repaint (areaOf (hand));
    hover = to; refreshStrip();
    auto explain = [this] (routing::Result why)
    {
        if (why == routing::Result::duplicate) say ("Those two are already patched together.");
        else if (why == routing::Result::full) say ("All " + juce::String (kNumMatrix) + " cables are in use. Unplug one first.");
        else say (movingOutput ? "That end belongs in an output socket." : "That end belongs in an input socket.");
    };

    if (slot < 0)                                                          // a new cable
    {
        const int src = movingOutput ? (to.output ? to.index : 0) : pressed.index, dst = movingOutput ? pressed.index : (! to.output ? to.index : 0);
        int made = -1;
        const auto result = to.valid() ? routing::connect (ui.proc, src, dst, made) : routing::Result::invalid;
        if (result == routing::Result::ok)
        {
            cables[(size_t) made].rope = hand;                             // the cable in the hand becomes the patched one
            const auto [a, b] = endsOf (made);
            cables[(size_t) made].rope.setSlack (slackOf (made));
            cables[(size_t) made].rope.setEnds (a, b);
            cables[(size_t) made].rope.nudge ({ 0, 2 });
            cables[(size_t) made].on = true; cables[(size_t) made].src = src; cables[(size_t) made].dst = dst;
            focus = {}; selection.set (made); contact (made);
            say ("Patched " + choices::sources()[src] + " to " + ui.proc.destName (dst) + ".");
        }
        else
        {
            if (to.valid()) explain (result);
            if (result == routing::Result::duplicate) selection.set (made);
            dropGhost (hand, colour, false, pressed.output ? outputJack (pressed.index) : inputJack (pressed.index));
        }
        repaint(); return;
    }

    auto& c = cables[(size_t) slot];
    c.rope = hand;                                                         // an existing cable, being moved
    if (! to.valid())
    {
        dropGhost (hand, colour, true);
        c.on = false;
        routing::disconnect (ui.proc, slot);
        selection.set (-1);
        say ("Unplugged " + choices::sources()[r.src] + " from " + ui.proc.destName (r.dst) + ". Undo brings it back.");
        repaint(); return;
    }
    if (! to.output && ! movingOutput && jackOf (r.dst) == to.index) { contact (slot); return; }        // back into the socket it came from
    const auto result = to.output != movingOutput ? routing::Result::invalid : routing::reroute (ui.proc, slot, movingOutput ? to.index : r.src, movingOutput ? r.dst : to.index);
    if (result != routing::Result::ok) explain (result);
    sync (false);                                                          // new sockets, new length
    c.rope.nudge ({ 0, 2 });
    if (const auto now = routing::get (ui.proc, slot); result == routing::Result::ok && (now.src != r.src || now.dst != r.dst))
        { contact (slot); say ("Moved to " + (movingOutput ? choices::sources()[now.src] : ui.proc.destName (now.dst)) + "."); }
    repaint();
}
void PatchBay::contact (int slot)                     // both sockets of a cable light up as it is pushed home
{
    const auto& c = cables[(size_t) slot];
    lights.kick (200 + socketKey ({ true, c.src })); lights.kick (200 + socketKey ({ false, jackOf (c.dst) }));
}
void PatchBay::lightMoved (int key)
{
    if (key >= 500) { if (cables[(size_t) key - 500].on) front.repaint (areaOf (cables[(size_t) key - 500].rope)); return; }
    const Jack j { key % 200 < 100, key % 100 };
    dirty (juce::Rectangle<float> (kJack * 2, kJack * 2).withCentre (j.output ? outputJack (j.index) : inputJack (j.index)));
}

void PatchBay::cancelPlugging()
{
    if (mode == Mode::plugging && grabbed >= 0) { cables[(size_t) grabbed].rope = hand; const auto [a, b] = endsOf (grabbed); cables[(size_t) grabbed].rope.setEnds (a, b); }
    else if (mode == Mode::plugging) dropGhost (hand, cableColour (pressed.output ? pressed.index : 0), false, pressed.output ? outputJack (pressed.index) : inputJack (pressed.index));
    if (mode == Mode::depth) { ui.proc.apvts.getParameter (routing::id (grabbed, "amt"))->endChangeGesture(); cables[(size_t) grabbed].rope.letGo(); }
    if (mode == Mode::plugging) front.repaint (areaOf (hand));             // it may have been held over another part of the page
    mode = Mode::idle; grabbed = -1; snap = {}; repaint();
}

void PatchBay::dropGhost (const Rope& r, juce::Colour c, bool falling, Point home)
{
    Ghost g { r, c, 1.0f, falling, home, areaOf (r) };
    if (falling) { g.rope.release (true); g.rope.release (false); g.rope.wake(); }
    else g.rope.setEnds (home, home);                                      // slips back into the socket it came from
    ghosts.push_back (g);
}

void PatchBay::say (const juce::String& s) { message = s; messageTicks = 110; dirty (kStrip); }

// ------------------------------------------------------------------ Mouse
void PatchBay::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing()) grabKeyboardFocus();
    mouse = e.position;
    if (mode != Mode::idle) { cancelPlugging(); return; }
    float t = 0.5f; bool output = false;
    pressed = jackAt (mouse, kGrab);
    grabbed = -1;

    if (e.mods.isPopupMenu())
    {
        const int c = pressed.valid() ? topCableAt (pressed) : cableAt (mouse, t);
        if (c >= 0) { selection.set (c); ContextMenu::rightClick (*this, e, menu (c), 1 + c, e.getPosition()); }
        return;
    }
    if (pressed.valid()) { mode = Mode::armed; return; }

    focus = {};
    if (const int plug = plugAt (mouse, output); plug >= 0)
    {
        selection.set (plug); grabbed = plug; movingOutput = output; mode = Mode::armed; repaint(); return;
    }
    const int c = cableAt (mouse, t);
    if (c < 0) { selection.set (-1); repaint(); return; }

    int pick = c;
    if (c == selection.slot && e.getNumberOfClicks() == 1)                 // cycle through cables that overlap here
        for (int k = 1; k < kNumMatrix; ++k)
        {
            const int i = (c + k) % kNumMatrix; float at = 0;
            if (cables[(size_t) i].on && cables[(size_t) i].rope.distanceTo (mouse, at) < 5.0f) { hoverCable = i; break; }
        }
    selection.set (pick);
    grabbed = pick; grabT = t; mode = Mode::armed; pressed = {};
    depthStart = routing::get (ui.proc, pick).amt;
    repaint();
}

void PatchBay::mouseDrag (const juce::MouseEvent& e)
{
    mouse = e.position;
    if (mode == Mode::armed && e.getDistanceFromDragStart() >= 4)
    {
        if (pressed.valid())
        {
            // An output always starts a new cable. A patched input hands you the plug that is in it.
            const int existing = pressed.output ? -1 : topCableAt (pressed);
            if (existing >= 0) beginPlugging (existing, false, mouse);
            else if (routing::freeSlot (ui.proc) < 0) { say ("All " + juce::String (kNumMatrix) + " cables are in use. Unplug one first."); mode = Mode::idle; }
            else beginPlugging (-1, ! pressed.output, mouse);
        }
        else if (grabbed >= 0 && plugAt (e.mouseDownPosition, movingOutput) == grabbed) beginPlugging (grabbed, movingOutput, mouse);
        else if (grabbed >= 0) { mode = Mode::depth; ui.proc.apvts.getParameter (routing::id (grabbed, "amt"))->beginChangeGesture(); }
    }
    if (mode == Mode::plugging)
    {
        const Jack closest = jackAt (mouse, 28);
        const Jack was = snap;
        snap = accepts (closest) ? closest : Jack();
        if (! (snap == was)) repaint();
        const auto r = routing::get (ui.proc, grabbed);
        const auto anchor = grabbed >= 0 ? (movingOutput ? inputJack (r.dst) : outputJack (r.src)) : (pressed.output ? outputJack (pressed.index) : inputJack (pressed.index));
        const auto tip = snap.valid() ? (snap.output ? outputJack (snap.index) : inputJack (snap.index)) : Point (juce::jlimit (6.0f, 1234.0f, mouse.x), juce::jlimit (6.0f, kFloor, mouse.y));
        hand.setSlack (juce::jmin (70.0f, 8.0f + 0.07f * anchor.getDistanceFrom (tip)));                 // more cable is paid out as you pull
        if (snap.valid()) hand.setEnds (movingOutput ? tip : anchor, movingOutput ? anchor : tip);
        else              hand.snapEnds (movingOutput ? tip : anchor, movingOutput ? anchor : tip);
        dirty (kStrip);
    }
    if (mode == Mode::depth)
    {
        auto* p = ui.proc.apvts.getParameter (routing::id (grabbed, "amt"));
        const float amt = juce::jlimit (-1.0f, 1.0f, depthStart - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 700.0f : 140.0f));
        // Most movements of the mouse are smaller than a step, or go sideways: the host only hears of an amount that is new
        if (const float to = p->convertTo0to1 (std::abs (amt) < 0.012f ? 0.0f : amt); ! juce::approximatelyEqual (to, p->getValue())) { p->setValueNotifyingHost (to); cables[(size_t) grabbed].amt = routing::get (ui.proc, grabbed).amt; amountMoved (grabbed); }
        auto& c = cables[(size_t) grabbed];                                // the cable gives a little under the finger
        const int node = juce::jlimit (2, Rope::kNodes - 3, juce::roundToInt (grabT * (Rope::kNodes - 1)));
        const float give = juce::jlimit (-26.0f, 26.0f, (float) e.getDistanceFromDragStartY() * 0.30f);
        c.rope.pull (node, e.mouseDownPosition + Point (0, give));
    }
}

void PatchBay::mouseUp (const juce::MouseEvent&)
{
    if (mode == Mode::plugging) { finishPlugging(); return; }
    if (mode == Mode::depth)
    {
        ui.proc.apvts.getParameter (routing::id (grabbed, "amt"))->endChangeGesture();
        cables[(size_t) grabbed].rope.letGo();
    }
    else if (mode == Mode::armed && pressed.valid())                       // a click on a socket lights up everything patched to it
    {
        focus = focus == pressed ? Jack() : pressed;
        const int c = topCableAt (pressed);
        if (! pressed.output || c < 0) selection.set (focus.valid() ? c : -1);
    }
    else if (mode == Mode::armed && hoverCable >= 0 && hoverCable != grabbed) selection.set (hoverCable);
    mode = Mode::idle; grabbed = -1;
    repaint();
}

void PatchBay::mouseMove (const juce::MouseEvent& e)
{
    mouse = e.position;
    float t = 0; bool output = false;
    const Jack j = jackAt (mouse, kGrab);
    const int plug = j.valid() ? -1 : plugAt (mouse, output), c = j.valid() ? -1 : plug >= 0 ? plug : cableAt (mouse, t);
    if (! (j == hover) || c != hoverCable) { hover = j; hoverCable = c; repaint(); }
    setMouseCursor (j.valid() || plug >= 0 ? juce::MouseCursor::DraggingHandCursor : c >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}
void PatchBay::mouseExit (const juce::MouseEvent&) { hover = {}; hoverCable = -1; repaint(); }

void PatchBay::mouseDoubleClick (const juce::MouseEvent& e)
{
    float t = 0;
    if (jackAt (e.position, kGrab).valid()) return;
    if (const int c = cableAt (e.position, t); c >= 0) routing::invert (ui.proc, c);
}

bool PatchBay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (mode != Mode::idle) cancelPlugging(); else { focus = {}; selection.set (-1); repaint(); } return true; }
    const int s = selection.slot;
    if (s < 0) return false;
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { routing::disconnect (ui.proc, s); return true; }
    if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey)
    {
        ui.proc.beginEdit();
        ui.proc.setValue (routing::id (s, "amt"), juce::jlimit (-1.0f, 1.0f, routing::get (ui.proc, s).amt + (k.getKeyCode() == juce::KeyPress::upKey ? 0.01f : -0.01f) * (k.getModifiers().isShiftDown() ? 10.0f : 1.0f)));
        return true;
    }
    return false;
}

juce::String PatchBay::getTooltip()
{
    if (mode != Mode::idle) return {};
    if (hoverCable >= 0) return routing::describe (ui.proc, routing::get (ui.proc, hoverCable)) + "\nDrag up or down for depth. Double-click inverts.";
    if (hover.valid())
    {
        juce::StringArray to;
        for (int i = 0; i < kNumMatrix; ++i) if (touches (i, hover)) to.add (hover.output ? ui.proc.destName (cables[(size_t) i].dst) : choices::sources()[cables[(size_t) i].src]);
        const auto name = hover.output ? choices::sources()[hover.index] : ui.proc.destName (hover.index);
        return name + (to.isEmpty() ? ". Nothing patched. Drag to connect." : (hover.output ? " feeds " : " is moved by ") + to.joinIntoString (", ") + ".");
    }
    return {};
}

juce::PopupMenu PatchBay::menu (int slot)
{
    const auto r = routing::get (ui.proc, slot);
    juce::PopupMenu m, via;
    m.addSectionHeader (choices::sources()[r.src] + " > " + ui.proc.destName (r.dst));
    m.addItem ("Invert", [this, slot] { routing::invert (ui.proc, slot); });
    m.addItem (r.isBipolar() ? "Make unipolar" : "Make bipolar", [this, slot] { routing::togglePolarity (ui.proc, slot); });
    const auto names = choices::sources();
    for (int s = 0; s < names.size(); ++s) via.addItem (names[s], true, s == r.via, [this, slot, s] { ui.proc.beginEdit(); ui.proc.setValue (routing::id (slot, "via"), (float) s); });
    m.addSubMenu ("Scale with (via)", via);
    m.addSeparator();
    m.addItem ("Unplug", [this, slot] { routing::disconnect (ui.proc, slot); });
    return m;
}

void PatchBay::selectionChanged()
{
    depth.reset();
    if (const int s = selection.slot; s >= 0)
    {
        depth = std::make_unique<Knob> (ui, routing::id (s, "amt"), "Depth");
        depth->isDepth = true;
        depth->showValueAlways = true;
        addAndMakeVisible (*depth);
        depth->setBounds (561, 29, 50, 52);
    }
    refreshStrip();
    repaint();
}
void PatchBay::refreshStrip()
{
    const bool show = selection.slot >= 0 && mode != Mode::plugging;
    for (auto* b : { &invert, &polarity, &remove }) b->setVisible (show);
    if (depth != nullptr) depth->setVisible (show);
    if (selection.slot < 0) return;
    const auto r = routing::get (ui.proc, selection.slot);
    polarity.setButtonText (r.isBipolar() ? "Bipolar" : "Unipolar");
    invert.setToggleState (r.amt < 0, juce::dontSendNotification);
}
void PatchBay::focusDestination (int dest) { focus = { false, jackOf (dest) }; selection.set (topCableAt (focus)); repaint(); }

// ---------------------------------------------------------------- Painting
void PatchBay::paintBackground (juce::Graphics& g)
{
    page (g, getLocalBounds().toFloat());
    window (g, kSources, "Modulation sources");
    window (g, kWork, "Cable workspace");
    window (g, kDests, "Destinations");
    well (g, kSources.withTrimmedTop (18).reduced (4, 0).withTrimmedBottom (4));
    well (g, kDests.withTrimmedTop (18).reduced (4, 0).withTrimmedBottom (4));

    const auto field = kWork.withTrimmedTop (18).reduced (4, 0).withTrimmedBottom (4);
    drawPane (g, Pane::workspace, field);
    bevel (g, field, false, 2);

    for (int i = 0; i < 18; ++i)
    {
        const int s = kOutputs[i];
        const auto c = outputJack (s);
        drawArt (g, Art::jack, juce::Rectangle<float> (kJack, kJack).withCentre (c));
        g.setColour (cableColour (s)); g.fillRect (c.x - 30, c.y - 4, 3.0f, 8.0f);                 // cable family
        if (i % 3 == 0 && i > 0) { g.setColour (shade); g.fillRect (kSources.getX() + 8, c.y - 32, 212.0f, 1.0f); g.setColour (steel.withAlpha (0.4f)); g.fillRect (kSources.getX() + 8, c.y - 31, 212.0f, 1.0f); }
    }
    for (int c = 0; c < 8; ++c)
    {
        const float x = kColumnX[c];
        drawText (g, kInputHeads[c], { x, 24, c < 4 ? 88.0f : 72.0f, 12 }, 10, wellInk, juce::Justification::centredLeft, true);
        if (c > 0) { g.setColour (shade); g.fillRect (x - 3, 23.0f, 1.0f, 386.0f); g.setColour (steel.withAlpha (0.4f)); g.fillRect (x - 2, 23.0f, 1.0f, 386.0f); }
    }
    for (int d = 1; d < kNumJacks; ++d) drawArt (g, Art::jack, juce::Rectangle<float> (kJack, kJack).withCentre (inputJack (d)));
}

void PatchBay::paintJacks (juce::Graphics& g)
{
    const Jack lit = hover.valid() ? hover : focus;
    const auto chosen = selection.slot >= 0 ? cables[(size_t) selection.slot] : Cable();
    auto ring = [&g] (Point c, juce::Colour col, float thick) { g.setColour (col); g.drawEllipse (juce::Rectangle<float> (kJack - 3, kJack - 3).withCentre (c), thick); };
    auto meter = [&g] (juce::Rectangle<float> r, float v, bool both)
    {
        if (! g.clipRegionIntersects (r.expanded (2).getSmallestIntegerContainer())) return;
        g.setColour (shade); g.fillRect (r.expanded (1));
        g.setColour (cobaltLo.withAlpha (0.8f)); g.fillRect (r);
        const float zero = both ? r.getCentreX() : r.getX(), w = v * (both ? r.getWidth() * 0.5f : r.getWidth());
        g.setColour (ice); if (std::abs (w) > 0.5f) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zero, zero + w), r.getY(), juce::jmax (zero, zero + w), r.getBottom()));
        if (both) { g.setColour (hot); g.fillRect (std::floor (zero), r.getY(), 1.0f, r.getHeight()); }
    };
    // While a cable is in the hand, sockets it can go into light up and the rest stay dark.
    const float pulse = 0.55f + 0.25f * std::sin ((float) ui.frame * 0.22f);
    auto state = [&] (Jack j, Point c, bool patched, juce::Colour col)
    {
        if (mode == Mode::plugging)
        {
            if (j == snap) { ring (c, wellInk, 3); g.setColour (volt.withAlpha (0.45f)); g.fillEllipse (juce::Rectangle<float> (kJack + 10, kJack + 10).withCentre (c)); }
            else if (accepts (j)) ring (c, volt.withAlpha (pulse), 2);
            else if (j.output == movingOutput) ring (c, red.withAlpha (0.5f), 1.5f);
            return;
        }
        const float over = lights.aim (socketKey (j), j == lit ? 1.0f : 0.0f), spark = lights.get (200 + socketKey (j));
        if (! g.clipRegionIntersects (juce::Rectangle<float> (kJack * 2, kJack * 2).withCentre (c).getSmallestIntegerContainer())) return;
        if (patched) ring (c, col, 2.2f);
        if (over > 0) ring (c, wellInk.withMultipliedAlpha (over), 2);
        if (spark > 0) { light::bloom (g, c, kJack * 0.9f, col, 0.8f * spark); g.setColour (col.withAlpha (spark)); g.drawEllipse (juce::Rectangle<float> (kJack, kJack).withCentre (c).expanded (kJack * 0.4f * (1 - spark)), 2.0f); }      // contact
        if (j == lit) return;
        if (chosen.on && (j.output ? chosen.src : jackOf (chosen.dst)) == j.index) ring (c, wellValue, 2.4f);
    };
    bool srcUsed[kNumSources] = {}; int dstUsed[kNumDests] = {};
    for (int i = 0; i < kNumMatrix; ++i) if (cables[(size_t) i].on) { srcUsed[cables[(size_t) i].src] = true; ++dstUsed[jackOf (cables[(size_t) i].dst)]; }

    for (int i = 0; i < 18; ++i)
    {
        const int s = kOutputs[i]; const auto c = outputJack (s);
        state ({ true, s }, c, srcUsed[s], cableColour (s));
        meter ({ c.x - 26, c.y + 20, 52, 3 }, sourceLevel[(size_t) s], sourceIsBipolar (s));
    }
    for (int d = 1; d < kNumJacks; ++d)
    {
        const auto c = inputJack (d);
        juce::Colour col = volt;
        for (const auto& k : cables) if (k.on && jackOf (k.dst) == d) col = cableColour (k.src);
        state ({ false, d }, c, dstUsed[d] > 0, dstUsed[d] > 1 ? wellInk : col);
        const bool on = dstUsed[d] > 0; const float w = narrow (d) ? 10.0f : d >= dCoreX && d != dLfo3 ? 34.0f : 46.0f;
        if (on) meter ({ c.x + 19, c.y + 5, w, 3 }, destLevel[(size_t) d], true);
        if (dstUsed[d] > 1) drawText (g, "x" + juce::String (dstUsed[d]), { c.x + 19, c.y + 10, w, 10 }, 10, notice, juce::Justification::centredLeft, true);
    }
}

void PatchBay::paintCable (juce::Graphics& g, const Rope& r, juce::Colour c, float strength, bool lit, float alpha) const { skin().cableBody (g, r.path(), c, strength, lit, alpha); }

void PatchBay::paintPlug (juce::Graphics& g, Point at, Point towards, juce::Colour c, float strength, float alpha) const { skin().plug (g, at, towards, c, strength, alpha); }

// The modulation signal itself, travelling from source to destination: brightness is the source's
// recent output, scaled by how much of it this cable passes on.
void PatchBay::paintSignal (juce::Graphics& g, int i, float strength) const
{
    const auto& c = cables[(size_t) i];
    const auto& h = history[(size_t) c.src];
    const auto r = routing::get (ui.proc, i);
    const float depth_ = 0.30f + 0.70f * std::abs (r.amt);
    if (std::abs (r.amt) < 0.001f || strength < 0.5f) return;
    auto last = c.rope.at (0.05f);
    for (int k = 1; k < kHistory; ++k)
    {
        const auto next = c.rope.at (0.05f + 0.90f * (float) k / (kHistory - 1));
        const float v = std::abs (applyPolarity (h[(size_t) k], c.src, r.pol)) * depth_;
        if (v > 0.03f) { g.setColour (juce::Colours::white.interpolatedWith (ice, 0.4f).withAlpha (juce::jmin (0.85f, v * 0.9f) * strength)); g.drawLine ({ last.translated (0, -0.7f), next.translated (0, -0.7f) }, 1.7f); }
        last = next;
    }
}

// A small depth gauge clipped to every cable: fill to the right is positive, to the left negative.
void PatchBay::paintTag (juce::Graphics& g, int i, float strength) const
{
    const auto r = routing::get (ui.proc, i);
    const auto at = cables[(size_t) i].rope.at (tagAt (i));
    const bool big = i == selection.slot || i == hoverCable;
    const auto box = juce::Rectangle<float> (big ? 46.0f : 30.0f, big ? 22.0f : 9.0f).withCentre ({ std::round (at.x), std::round (at.y) });
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (box.translated (2, 3));
    g.setColour (screen); g.fillRect (box);
    g.setColour (i == selection.slot ? hot : silver.withAlpha (0.4f + 0.6f * strength)); g.drawRect (box, 1.0f);
    const auto bar = big ? box.withTop (box.getBottom() - 7).reduced (3, 2) : box.reduced (3);
    const float zero = std::floor (bar.getCentreX()), w = r.amt * bar.getWidth() * 0.5f;
    g.setColour (cobaltLo); g.fillRect (bar);
    g.setColour (violet.withMultipliedAlpha (0.4f + 0.6f * strength)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zero, zero + w), bar.getY(), juce::jmax (zero, zero + w), bar.getBottom()));
    g.setColour (hot.withAlpha (0.4f + 0.6f * strength)); g.fillRect (zero, bar.getY() - 1, 1.0f, bar.getHeight() + 2);
    if (big) drawText (g, routing::percent (r.amt), box.withTrimmedBottom (7), 10, hot, juce::Justification::centred, true);
}

void PatchBay::paintStrip (juce::Graphics& g)
{
    const auto text = kStrip.reduced (9, 5).withWidth (selection.slot >= 0 && mode != Mode::plugging ? 308.0f : 358.0f);
    const auto top = text.withHeight (16), low = text.withTop (text.getY() + 18).withHeight (16);
    // A dark edge keeps the words readable where a cable passes behind them
    auto drawText = [] (juce::Graphics& to, const juce::String& s, juce::Rectangle<float> r, float size, juce::Colour c, juce::Justification j, bool bold = false)
    {
        for (const auto& o : { Point (1, 0), Point (-1, 0), Point (0, 1), Point (0, -1), Point (1, 1), Point (-1, -1) }) theme::drawText (to, s, r + o, size, screen, j, bold);
        theme::drawText (to, s, r, size, c, j, bold);
    };
    if (mode == Mode::plugging)
    {
        const auto r = routing::get (ui.proc, grabbed);
        const int src = grabbed >= 0 ? r.src : pressed.output ? pressed.index : 0, dst = grabbed >= 0 ? r.dst : pressed.output ? 0 : pressed.index;
        const auto a = movingOutput ? (snap.valid() ? choices::sources()[snap.index] : juce::String ("...")) : choices::sources()[src];
        const auto b = movingOutput ? ui.proc.destName (dst) : (snap.valid() ? ui.proc.destName (snap.index) : juce::String ("..."));
        drawText (g, a + " > " + b, top, 10, hot, juce::Justification::centredLeft, true);
        drawText (g, snap.valid() ? "Release to patch." : grabbed >= 0 ? "Drop on another socket, or on empty space to unplug." : "Drop on a lit socket.", low, 10, ice, juce::Justification::centredLeft);
        return;
    }
    if (const int s = selection.slot; s >= 0)
    {
        const auto r = routing::get (ui.proc, s);
        g.setColour (cableColour (r.src)); g.fillRect (top.getX(), top.getY() + 3, 9.0f, 9.0f); g.setColour (juce::Colours::white); g.drawRect (top.getX(), top.getY() + 3, 9.0f, 9.0f, 1.0f);
        drawText (g, juce::String (s + 1).paddedLeft ('0', 2) + "  " + choices::sources()[r.src] + " > " + ui.proc.destName (r.dst), top.withTrimmedLeft (15), 10, hot, juce::Justification::centredLeft, true);
        const auto span = routing::range (r.dst, r.amt);
        drawText (g, messageTicks > 0 ? message : (span.isEmpty() ? routing::percent (r.amt) : span) + (r.isBipolar() ? ", swings both ways" : ", pushes one way") + (r.via > 0 ? ", via " + choices::sources()[r.via] : juce::String()),
                  low, 10, messageTicks > 0 ? violet : ice, juce::Justification::centredLeft);
        return;
    }
    const int n = routing::count (ui.proc);
    drawText (g, focus.valid() ? (focus.output ? choices::sources()[focus.index] + " output" : ui.proc.destName (focus.index) + " input") : "Cables " + juce::String (n).paddedLeft ('0', 2) + "/" + juce::String (kNumMatrix),
              top, 10, hot, juce::Justification::centredLeft, true);
    drawText (g, messageTicks > 0 ? message : "Drag from an output to an input. Click a cable to select it.", low, 10, messageTicks > 0 ? violet : ice, juce::Justification::centredLeft);
}

// ------ Pictures of what does not change from one frame to the next
// They are made for the pixels of the screen, corner included, so that a copy looks exactly like drawing it again.
float PatchBay::pixels (const juce::Graphics& g, Point& phase) const
{
    const float s = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); auto* top = getTopLevelComponent();
    const auto corner = top->getLocalPoint (this, Point()); const float across = top->getLocalPoint (this, Point (1000, 0)).x - corner.x, k = across > 0 ? s * 1000 / across : s;
    auto part = [k] (float v) { const float x = v * k, f = x - std::floor (x); return f < 0.002f || f > 0.998f ? 0.0f : f; };
    phase = { part (corner.x), part (corner.y) }; return s;
}
void PatchBay::paintPieces (juce::Graphics& g, const std::vector<Still::Piece>& pieces, float scale, juce::Rectangle<int> clip)
{
    g.setOpacity (1); for (const auto& p : pieces) if (clip.intersects (p.area)) g.drawImageTransformed (p.image, juce::AffineTransform::translation (p.at).scaled (1 / scale));
}
void PatchBay::makeStill (int slot, juce::Colour colour, float e, bool lit, float s, Point phase)
{
    const auto& rope = cables[(size_t) slot].rope; auto& q = stills[(size_t) slot];
    q.body.clear(); q.plugs.clear(); q.shape = rope.nodes(); q.colour = colour; q.strength = e; q.lit = lit; q.scale = s; q.phase = phase;
    // Pixels of the screen that belong to an area of ours, and back
    auto grid = [&] (juce::Rectangle<float> r) { return (r * s + phase).getSmallestIntegerContainer(); };
    auto draw = [&] (juce::Rectangle<int> px, const std::function<void (juce::Graphics&)>& f)
    {
        juce::Image i (juce::Image::ARGB, px.getWidth(), px.getHeight(), true); juce::Graphics g (i);
        g.addTransform (juce::AffineTransform::scale (s).translated (phase.x - (float) px.getX(), phase.y - (float) px.getY())); f (g); return i;
    };
    auto keep = [&] (std::vector<Still::Piece>& to, const juce::Image& i, juce::Rectangle<int> px)
    {
        const auto at = px.getPosition().toFloat() - phase; to.push_back ({ i, at, (juce::Rectangle<float> (at.x, at.y, (float) px.getWidth(), (float) px.getHeight()) / s).getSmallestIntegerContainer() });
    };
    // The cable, cut into upright strips that are only as high as the cable is there. Shadow and glow reach a few pixels further
    const auto all = grid (rope.path().getBounds().expanded (9, 9).withTrimmedRight (-4).withTrimmedBottom (-6)); const auto whole = draw (all, [&] (juce::Graphics& g) { paintCable (g, rope, colour, e, lit); });
    constexpr int kWide = 48; const int columns = (all.getWidth() + kWide - 1) / kWide; std::vector<juce::Range<float>> reach ((size_t) columns); std::vector<bool> used ((size_t) columns, false);
    for (int k = 0; k <= 400; ++k)
    {
        const auto at = rope.at ((float) k / 400) * s + phase; const int from = juce::jlimit (0, columns - 1, (int) std::floor (at.x - 10 * s - (float) all.getX()) / kWide), to = juce::jlimit (0, columns - 1, (int) std::floor (at.x + 14 * s - (float) all.getX()) / kWide);
        const juce::Range<float> high (at.y - 12 * s, at.y + 18 * s); for (int c = from; c <= to; ++c) { reach[(size_t) c] = used[(size_t) c] ? reach[(size_t) c].getUnionWith (high) : high; used[(size_t) c] = true; }
    }
    for (int c = 0; c < columns; ++c) if (used[(size_t) c])
    {
        const auto px = juce::Rectangle<int> (all.getX() + c * kWide, (int) std::floor (reach[(size_t) c].getStart()), kWide, (int) std::ceil (reach[(size_t) c].getLength()) + 1).getIntersection (all); if (px.isEmpty()) continue;
        juce::Image i (juce::Image::ARGB, px.getWidth(), px.getHeight(), true); { juce::Graphics g (i); g.drawImageAt (whole, all.getX() - px.getX(), all.getY() - px.getY()); } keep (q.body, i, px);
    }
    const std::pair<Point, Point> ends[] = { { rope.nodes().front(), rope.at (0.09f) }, { rope.nodes().back(), rope.at (0.91f) } };
    for (const auto& [at, towards] : ends)
    {
        const auto tip = at + (towards - at) * (33.0f / juce::jmax (1.0f, towards.getDistanceFrom (at))); const auto px = grid (juce::Rectangle<float> (at, tip).expanded (12));
        keep (q.plugs, draw (px, [&, from = at, to = towards] (juce::Graphics& g) { paintPlug (g, from, to, colour, e); }), px);
    }
}
// Socket names are printed again over the cables, so a busy bay stays readable
void PatchBay::paintNames (juce::Graphics& g, float s, Point phase)
{
    std::bitset<kNumSources + kNumDests> on; for (const auto& c : cables) if (c.on) { on.set ((size_t) c.src); on.set ((size_t) (kNumSources + jackOf (c.dst))); }
    if (labels.image.isNull() || on != labels.on || ! juce::approximatelyEqual (labels.scale, s) || labels.phase != phase)
    {
        labels = { juce::Image (juce::Image::ARGB, juce::roundToInt ((float) getWidth() * s) + 1, juce::roundToInt ((float) getHeight() * s) + 1, true), s, phase, on };
        juce::Graphics to (labels.image); to.addTransform (juce::AffineTransform::scale (s).translated (phase));
        auto name = [&to] (const juce::String& t, juce::Rectangle<float> r, bool lit, juce::Justification j)
        {
            for (const auto& o : { Point (1, 0), Point (-1, 0), Point (0, 1), Point (0, -1), Point (1, 1) }) drawText (to, t, r + o, 10, wellHalo, j, lit);
            drawText (to, t, r, 10, lit ? wellInk : wellLabel, j, lit);
        };
        for (int k = 1; k < kNumSources; ++k) name (choices::sources()[k], juce::Rectangle<float> (74, 12).withCentre (outputJack (k) - Point (0, 24)), on[(size_t) k], juce::Justification::centred);
        for (int d = 1; d < kNumJacks; ++d)   name (shortName (d), juce::Rectangle<float> (narrow (d) ? 18.0f : d >= dCoreX && d != dLfo3 ? 44.0f : 56.0f, 12).withPosition (inputJack (d) + Point (19, narrow (d) ? -7.0f : -11.0f)), on[(size_t) (kNumSources + d)], juce::Justification::centredLeft);
    }
    g.setOpacity (1); g.drawImageTransformed (labels.image, juce::AffineTransform::translation (-phase).scaled (1 / s));
}

void PatchBay::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b) { paintBackground (b); });
    paintJacks (g);

    // The strip is part of the back wall of the workspace. Cables always pass in front of it, and in front of the controls on it.
    if (const auto strip = stripArea(); g.getClipBounds().toFloat().intersects (strip)) { lcd (g, strip); glass (g, strip); }
    if (nothingPatched())
    {
        skin().emptyBay (g, kWork);
        drawText (g, "Nothing is patched yet. Drag from any output to any input.", kWork.withTrimmedTop (170).withHeight (20), 10, juce::Colours::white, juce::Justification::centred, true);
    }
}
juce::Rectangle<float> PatchBay::stripArea() const { return kStrip.withHeight (selection.slot >= 0 && mode != Mode::plugging ? kStrip.getHeight() : 44.0f); }
bool PatchBay::nothingPatched() const { return mode != Mode::plugging && ghosts.empty() && std::none_of (cables.begin(), cables.end(), [] (const Cable& c) { return c.on; }); }

void PatchBay::paintFront (juce::Graphics& g)
{
    const auto clip = g.getClipBounds(); const auto strip = stripArea();
    Point phase; const float scale = pixels (g, phase); int made = 0;

    // Selected and hovered cables are drawn last, so they sit on top of the bundle.
    std::array<int, kNumMatrix> order; int n = 0;
    for (int i = 0; i < kNumMatrix; ++i) if (cables[(size_t) i].on && i != selection.slot && i != hoverCable) order[(size_t) n++] = i;
    for (int i : { hoverCable, selection.slot }) if (i >= 0 && cables[(size_t) i].on && std::find (order.begin(), order.begin() + n, i) == order.begin() + n) order[(size_t) n++] = i;

    for (int k = 0; k < n; ++k)
    {
        const int i = order[(size_t) k];
        const auto& c = cables[(size_t) i];
        if ((mode == Mode::plugging && i == grabbed) || ! clip.intersects (areaOf (c.rope))) continue;
        const float e = lights.aim (500 + i, emphasis (i), motion::kHoverIn, motion::kHoverOut);
        const auto col = cableColour (c.src);
        const bool lit = i == selection.slot || i == hoverCable; auto& still = stills[(size_t) i]; bool ready = ! drawAlways && still.shows (c.rope, col, e, lit, scale, phase);
        // Its picture is made when it neither moves nor changes its light. A few in each frame, so that no frame waits for all of them
        if (! ready && ! drawAlways && c.rope.asleep() && juce::approximatelyEqual (e, emphasis (i)) && made < 3) { makeStill (i, col, e, lit, scale, phase); ++made; ready = true; }
        if (ready) paintPieces (g, still.body, scale, clip); else paintCable (g, c.rope, col, e, lit);
        paintSignal (g, i, e);
        if (ready) { paintPieces (g, still.plugs, scale, clip); continue; }
        paintPlug (g, c.rope.nodes().front(), c.rope.at (0.09f), col, e);
        paintPlug (g, c.rope.nodes().back(), c.rope.at (0.91f), col, e);
    }
    paintNames (g, scale, phase);

    for (int k = 0; k < n; ++k) if (mode != Mode::plugging && clip.toFloat().intersects (tagArea (order[(size_t) k]))) paintTag (g, order[(size_t) k], lights.get (500 + order[(size_t) k]));

    if (clip.toFloat().intersects (strip)) paintStrip (g);

    // Whatever is in the hand or on its way is in front of everything
    for (const auto& q : ghosts)
    {
        const float a = juce::jlimit (0.0f, 1.0f, q.life * 1.4f);
        paintCable (g, q.rope, q.colour, 1, false, a);
        paintPlug (g, q.rope.nodes().front(), q.rope.at (0.09f), q.colour, 1, a);
        paintPlug (g, q.rope.nodes().back(), q.rope.at (0.91f), q.colour, 1, a);
    }
    if (mode == Mode::plugging)
    {
        const auto col = cableColour (grabbed >= 0 ? routing::get (ui.proc, grabbed).src : pressed.output ? pressed.index : snap.valid() ? snap.index : 0);
        paintCable (g, hand, col, 1, true);
        paintPlug (g, hand.nodes().front(), hand.at (0.09f), col, 1);
        paintPlug (g, hand.nodes().back(), hand.at (0.91f), col, 1);
    }
}

// ------------------------------------------------------------------ Router
RouterPanel::RouterPanel (Ui& u, MatrixSelection& s) : Ticking (u), ui (u), selection (s)
{
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& q = slot[i];
        q.dst = std::make_unique<TargetChoice> (u, routing::id (i, "dst"));
        q.via = std::make_unique<Choice> (u, routing::id (i, "via"));
        q.src = std::make_unique<Choice> (u, routing::id (i, "src"));
        q.amount = std::make_unique<Knob> (u, routing::id (i, "amt"), "", Knob::Fader);
        q.amount->showValueAlways = true;
        q.polarity = std::make_unique<Action> ("+/-", "Polarity. +/- swings both ways around the knob, 0/+ only pushes one way.", [this, i] { routing::togglePolarity (ui.proc, i); });
        q.invert = std::make_unique<Action> ("Inv", "Flip the direction of this modulation.", [this, i] { routing::invert (ui.proc, i); });
        q.remove = std::make_unique<Action> ("Del", "Remove this route and its cable.", [this, i] { routing::disconnect (ui.proc, i); });
        for (juce::Component* c : { (juce::Component*) q.dst.get(), (juce::Component*) q.via.get(), (juce::Component*) q.src.get(), (juce::Component*) q.amount.get(),
                                    (juce::Component*) q.polarity.get(), (juce::Component*) q.invert.get(), (juce::Component*) q.remove.get() })
        {
            addAndMakeVisible (c);
            c->addMouseListener (this, true);
        }
    }
}
juce::Rectangle<int> RouterPanel::cell (int i) const { return { 7 + (i % kColumns) * 153, 19 + (i / kColumns) * 106, 150, 103 }; }

void RouterPanel::resized()
{
    backdrop.invalidate();
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto r = cell (i);
        auto& q = slot[i];
        q.amount->setBounds (r.removeFromRight (32));
        r.removeFromRight (1);
        auto side = r.removeFromRight (26);
        r.removeFromRight (2);
        for (auto* c : { q.dst.get(), q.via.get(), q.src.get() }) { auto row = r.removeFromTop (34); c->setBounds (row.withTrimmedTop (12).withHeight (18)); }
        for (auto* c : { q.polarity.get(), q.invert.get(), q.remove.get() }) { auto row = side.removeFromTop (34); c->setBounds (row.withTrimmedTop (12).withHeight (18)); }
    }
}

void RouterPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getEventRelativeTo (this).getPosition();
    if (e.eventComponent != this) for (int i = 0; i < kNumMatrix; ++i) if (e.eventComponent == slot[i].remove.get()) return;
    for (int i = 0; i < kNumMatrix; ++i) if (cell (i).expanded (1).contains (p)) selection.set (routing::get (ui.proc, i).active() ? i : -1);
}

void RouterPanel::tick()
{
    if (const auto* page = getParentComponent(); page == nullptr || ! page->isVisible() || ! isVisible()) return;
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& q = slot[i];
        const auto r = routing::get (ui.proc, i);
        const float a = r.active() ? 1.0f : 0.5f;
        if (std::abs (q.amount->getAlpha() - a) > 0.01f)
            for (juce::Component* c : { (juce::Component*) q.dst.get(), (juce::Component*) q.via.get(), (juce::Component*) q.src.get(), (juce::Component*) q.amount.get(),
                                        (juce::Component*) q.polarity.get(), (juce::Component*) q.invert.get(), (juce::Component*) q.remove.get() }) motion::fade (*c, a);
        q.polarity->setButtonText (r.isBipolar() ? "+/-" : "0/+");
        q.invert->setToggleState (r.active() && r.amt < 0, juce::dontSendNotification);
        if (const int s = r.active() ? r.src : 0; s != q.shownSource) { q.shownSource = s; repaint (cell (i)); }
    }
}

void RouterPanel::paint (juce::Graphics& g)
{
    // The router from the oscillator page, two rows deep so that all sixteen routes show at once
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        const auto strip = getLocalBounds().toFloat();
        window (b, strip, "Modulation router");
        const auto grid = strip.withTrimmedTop (17).reduced (4, 0).withTrimmedBottom (4);
        lcd (b, grid);
        for (int i = 0; i < kNumMatrix; ++i)
        {
            const auto c = cell (i).toFloat();
            const float x = c.getX(), y = c.getY();
            if ((i + i / kColumns) % 2) { b.setColour (cobalt.withAlpha (0.16f)); b.fillRect (x - 2, y - 1, 153.0f, 106.0f); }
            if (i % kColumns) { b.setColour (volt.withAlpha (0.7f)); b.fillRect (x - 2, y - 1, 1.0f, 106.0f); }
            else if (i > 0)   { b.setColour (volt.withAlpha (0.7f)); b.fillRect (grid.getX() + 2, y - 2, grid.getWidth() - 4, 1.0f); }
            const char* names[] = { "Target", "Via", "Source" };
            for (int k = 0; k < 3; ++k) drawText (b, names[k], { x + 1, y + 1 + 34 * (float) k, 60, 10 }, 10, k == 0 ? ice : faint, juce::Justification::centredLeft);
        }
    });
    for (int i = 0; i < kNumMatrix; ++i)
    {
        const auto c = cell (i).toFloat();
        const float chosen = lights.aim (i, i == selection.slot ? 1.0f : 0.0f);
        if (! g.clipRegionIntersects (cell (i).expanded (3))) continue;
        if (chosen > 0) { g.setColour (volt.withAlpha (0.42f * chosen)); g.fillRect (c.expanded (1)); g.setColour (hot.withMultipliedAlpha (chosen)); g.drawRect (c.expanded (2), 1.0f); }
        if (slot[i].shownSource > 0) { g.setColour (cableColour (slot[i].shownSource)); g.fillRect (c.getX() + 78, c.getY() + 2, 8.0f, 8.0f); g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawRect (c.getX() + 78, c.getY() + 2, 8.0f, 8.0f, 1.0f); }
        drawText (g, juce::String (i + 1).paddedLeft ('0', 2), { c.getX() + 90, c.getY() + 1, 26, 10 }, 10, hot, juce::Justification::centred, true);
    }
}

// -------------------------------------------------------------------- Page
MatrixPage::MatrixPage (Ui& u) : list (u, selection), bay (u, selection), router (u, selection), ui (u),
    listView ("List", "Show the routes as rows with menus.", [this] { showCables (false); }), cableView ("Cables", "Show the same routes as patch cables.", [this] { showCables (true); })
{
    for (juce::Component* c : { (juce::Component*) &list, (juce::Component*) &bay, (juce::Component*) &router }) addChildComponent (c);
    addAndMakeVisible (listView); addAndMakeVisible (cableView);
    addChildComponent (bay.front);                        // after everything else, so that it lies in front of it
    selection.changed = [this] { list.selectionChanged(); bay.selectionChanged(); router.selectionChanged(); };
    router.setMouseClickGrabsKeyboardFocus (false);
    showCables (ui.proc.settings().getValue ("matrixView") == "cables");
}
void MatrixPage::resized()
{
    list.setBounds (0, 0, 1240, 660); bay.setBounds (0, 0, 1240, 419); bay.front.setBounds (getLocalBounds()); router.setBounds (4, 421, 1232, 235);
    listView.setBounds (1122, 5, 46, 14); cableView.setBounds (1169, 5, 60, 14);
}
void MatrixPage::showCables (bool cables)
{
    list.setVisible (! cables); bay.setVisible (cables); bay.front.setVisible (cables); router.setVisible (cables);
    listView.setToggleState (! cables, juce::dontSendNotification); cableView.setToggleState (cables, juce::dontSendNotification);
    ui.proc.settings().setValue ("matrixView", cables ? "cables" : "list");
    wake();
}
void MatrixPage::focusDestination (int dest) { if (bay.isVisible()) bay.focusDestination (dest); else list.focusDestination (dest); }
} // namespace ht
