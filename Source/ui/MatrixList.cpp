#include "MatrixList.h"

namespace ht
{
using namespace theme;
namespace
{
    // Columns, in the 1240 px page: x and width
    struct Column { int x, w; const char* name; };
    constexpr Column kNumber { 14, 44, "" }, kSource { 62, 172, "Source" }, kAmount { 246, 330, "Amount" }, kReads { 584, 124, "" }, kTarget { 716, 172, "Target" },
                     kSwing { 900, 86, "Direction" }, kVia { 998, 160, "Scaled by" }, kClear { 1170, 56, "" };
}

MatrixList::MatrixList (Ui& u, MatrixSelection& s) : Ticking (u), ui (u), selection (s)
{
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& q = rows[(size_t) i];
        q.src = std::make_unique<Choice> (u, routing::id (i, "src"));
        q.dst = std::make_unique<TargetChoice> (u, routing::id (i, "dst"));
        q.via = std::make_unique<Choice> (u, routing::id (i, "via"));
        q.src->getProperties().set ("prompt", "Choose a source"); q.dst->getProperties().set ("prompt", "Choose a target");
        q.via->setTooltip ("Optional. A second source that turns this modulation up and down, such as the mod wheel.");
        q.amount = std::make_unique<Knob> (u, routing::id (i, "amt"), "", Knob::Bar);
        q.amount->isDepth = true;
        q.amount->setTooltip ("How far the source moves the target. Right raises it, left lowers it. Double-click for 0, right-click to type a value.");
        q.polarity = std::make_unique<Action> ("", "Both ways swings above and below the knob's setting. One way only pushes from the setting toward the amount.", [this, i] { routing::togglePolarity (ui.proc, i); });
        q.remove = std::make_unique<Action> ("Clear", "Empty this row. Undo brings it back.", [this, i] { routing::disconnect (ui.proc, i); });
        for (auto* c : q.all()) { addAndMakeVisible (c); c->addMouseListener (this, true); }
    }
    setMouseClickGrabsKeyboardFocus (false);
    setTitle ("Modulation matrix");
    tick();
}

void MatrixList::resized()
{
    backdrop.invalidate();
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& q = rows[(size_t) i]; const int y = row (i).getY();
        auto put = [y] (juce::Component& c, const Column& k, int h) { c.setBounds (k.x, y + (kRow - h) / 2, k.w, h); };
        put (*q.src, kSource, 20); put (*q.amount, kAmount, 26); put (*q.dst, kTarget, 20); put (*q.polarity, kSwing, 20); put (*q.via, kVia, 20); put (*q.remove, kClear, 20);
    }
}

void MatrixList::mouseDown (const juce::MouseEvent& e)
{
    wanted = 0;
    const auto p = e.getEventRelativeTo (this).getPosition();
    for (int i = 0; i < kNumMatrix; ++i) if (row (i).contains (p) && e.eventComponent != rows[(size_t) i].remove.get()) selection.set (routing::get (ui.proc, i).active() ? i : -1);
}

void MatrixList::focusDestination (int dest)
{
    wanted = dest;
    int first = -1;
    for (int i = kNumMatrix; --i >= 0;) if (const auto r = routing::get (ui.proc, i); r.active() && r.dst == dest) { first = i; lights.kick (100 + i, 900); }
    selection.set (first);
    repaint();
}

void MatrixList::tick()
{
    int count = 0;
    const int invites = routing::freeSlot (ui.proc); const bool movedOn = std::exchange (nextFree, invites) != invites;
    for (int i = 0; i < kNumMatrix; ++i)
    {
        auto& q = rows[(size_t) i]; auto& was = q.shown;
        const auto r = routing::get (ui.proc, i);
        count += r.active();
        const bool quiet = ! r.active() && r.src == 0 && r.dst == 0 && i != invites;
        if (! movedOn && q.drawn && r.src == was.src && r.dst == was.dst && r.via == was.via && r.pol == was.pol && std::abs (r.amt - was.amt) < 0.0004f) continue;
        if (! r.active() && selection.slot == i) selection.set (-1);
        // The other controls appear once there is a route for them to act on
        for (auto* c : { (juce::Component*) q.amount.get(), (juce::Component*) q.polarity.get(), (juce::Component*) q.via.get() }) c->setVisible (r.active());
        for (auto* c : { q.src.get(), q.dst.get() }) if (c->getProperties()["quiet"] != juce::var (quiet)) { c->getProperties().set ("quiet", quiet); c->repaint(); }
        q.polarity->setButtonText (r.isBipolar() ? "Both ways" : "One way");
        q.remove->setVisible (r.src > 0 || r.dst > 0 || r.via > 0 || std::abs (r.amt) > 0.0004f);
        was = r; q.drawn = true;
        repaint (row (i));
    }
    if (count != used) { used = count; repaint (0, kTop + kNumMatrix * kRow, getWidth(), 30); }
}

void MatrixList::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        const juce::Rectangle<float> all (4, 4, 1232, 652);
        window (b, all, "Modulation matrix");
        lcd (b, all.withTrimmedTop (17).reduced (4, 0).withTrimmedBottom (4));
        for (const auto& c : { kSource, kAmount, kTarget, kSwing, kVia }) drawText (b, c.name, { (float) c.x + 2, 25, (float) c.w, 12 }, 10, ice, juce::Justification::centredLeft, true);
        for (int i = 0; i < kNumMatrix; ++i)
        {
            const auto r = row (i).toFloat();
            if (i % 2 == 0) { b.setColour (cobalt.withAlpha (0.16f)); b.fillRect (r.reduced (2, 0)); }
            b.setColour (volt.withAlpha (0.30f)); b.fillRect (r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
        }
        b.setColour (volt.withAlpha (0.30f)); b.fillRect (10.0f, (float) (kTop + kNumMatrix * kRow), 1220.0f, 1.0f);
    });

    for (int i = 0; i < kNumMatrix; ++i)
    {
        const auto r = row (i).toFloat(); const auto& s = rows[(size_t) i].shown;
        if (! g.clipRegionIntersects (row (i))) continue;
        const float chosen = lights.aim (i, i == selection.slot ? 1.0f : 0.0f), call = lights.get (100 + i);
        if (chosen > 0) { g.setColour (volt.withAlpha (0.30f * chosen)); g.fillRect (r.reduced (2, 1)); g.setColour (hot.withMultipliedAlpha (0.8f * chosen)); g.fillRect (r.getX() + 2, r.getY() + 1, 2.0f, r.getHeight() - 1); }
        if (call > 0)   { g.setColour (violet.withAlpha (0.45f * call)); g.fillRect (r.reduced (2, 1)); }
        drawText (g, juce::String (i + 1).paddedLeft ('0', 2), { (float) kNumber.x, r.getY(), 18, r.getHeight() }, 10, s.active() ? hot : mute, juce::Justification::centredLeft, true);
        const juce::Rectangle<float> chip ((float) kNumber.x + 26, r.getCentreY() - 4, 8, 8);
        if (s.src > 0) { g.setColour (cableColour (s.src).withMultipliedAlpha (s.active() ? 1.0f : 0.5f)); g.fillRect (chip); }
        g.setColour (s.active() ? juce::Colours::white.withAlpha (0.8f) : unlit.brighter (0.2f)); g.drawRect (chip, 1.0f);
        if (! s.active()) continue;
        const auto span = routing::range (s.dst, s.amt); const juce::Rectangle<float> text ((float) kReads.x, r.getY(), (float) kReads.w, r.getHeight());
        drawText (g, routing::percent (s.amt), text.withWidth (46), 10, std::abs (s.amt) < 0.005f ? read : hot, juce::Justification::centredRight, true);
        drawText (g, span, text.withTrimmedLeft (54), 10, read, juce::Justification::centredLeft);
    }

    const float y = (float) (kTop + kNumMatrix * kRow) + 8;
    bool moved = false; for (const auto& q : rows) moved = moved || (q.shown.active() && q.shown.dst == wanted);
    const auto hint = wanted > 0 && ! moved ? "Nothing moves " + ui.proc.destName (wanted) + " yet. Choose a source on any free row, then " + ui.proc.destName (wanted) + " as its target."
                    : used == 0 ? juce::String ("Choose a source and a target on any row. Then drag the amount: right raises the target, left lowers it.")
                                : juce::String ("Drag an amount to the right to raise the target, or to the left to lower it. Double-click sets it to 0.");
    drawText (g, hint, { 14, y, 900, 14 }, 10, wanted > 0 && ! moved ? notice : read, juce::Justification::centredLeft);
    drawText (g, juce::String (juce::jmax (0, used)) + " of " + juce::String (kNumMatrix) + " in use", { 1026, y, 200, 14 }, 10, used == kNumMatrix ? notice : read, juce::Justification::centredRight);
}
} // namespace ht
