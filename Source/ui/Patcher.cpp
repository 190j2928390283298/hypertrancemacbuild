#include "Patcher.h"
#include "../Routing.h"
#include "Light.h"

namespace ht
{
using namespace theme;

Patcher::Patcher (Ui& u, std::function<void (int)> tabs) : ui (u), showTab (std::move (tabs))
{
    setInterceptsMouseClicks (false, false); setAccessible (false); setAlwaysOnTop (true); setVisible (false); ui.patcher = this;
}

void Patcher::press (int s, juce::Component& from, const juce::MouseEvent& e)
{
    if (moving) finish();
    source = s; origin = &from; start = hand = e.getEventRelativeTo (this).position; moving = false; real = false;
}
void Patcher::drag (const juce::MouseEvent& e)
{
    if (source == 0) return;
    const auto now = e.getEventRelativeTo (this).position;
    if (! moving)
    {
        if (now.getDistanceFrom (start) < 4) return;
        moving = true; done.t = 1; toFront (false); setVisible (true); offer(); startTimerHz (30);
    }
    mark(); hand = now; look(); mark();
}
void Patcher::release (const juce::MouseEvent& e)
{
    if (! moving) { source = 0; return; }
    mark(); hand = e.getEventRelativeTo (this).position; look();
    if (auto* k = over.getComponent())
    {
        int slot = 0; const int dest = k->targets().dests[0]; const auto name = choices::sources()[source], where = ui.proc.destName (dest); const auto result = routing::connect (ui.proc, source, dest, slot);
        done.ok = result == routing::Result::ok; done.t = 0; done.ring = ringOf (*k); done.colour = sourceColour (source);
        done.text = done.ok ? name + " > " + where : result == routing::Result::duplicate ? name + " already moves " + where : juce::String ("All 16 routes are in use");
        const float w = textWidth (done.text, 10, true) + 12; done.tag = juce::Rectangle<float> (w, 15).withCentre ({ done.ring.getCentreX(), done.ring.getY() - 13 }).constrainedWithin (getLocalBounds().toFloat().reduced (3));
    }
    finish();
}
void Patcher::cancel() { if (moving) finish(); source = 0; }
void Patcher::finish()
{
    point (0); moving = false; source = 0; over = nullptr; tab = -1; offers.clear(); words.clear(); repaint();
    if (done.t < 1) startTimerHz (60); else { stopTimer(); setVisible (false); }
}

juce::Rectangle<float> Patcher::ringOf (const Knob& k) const
{
    auto r = getLocalArea (&k, k.getLocalBounds()).toFloat(); if (! k.isRound()) return r.expanded (1);
    r = r.withTrimmedBottom (12); const float d = juce::jmin (r.getWidth(), r.getHeight()); return juce::Rectangle<float> (d, d).withCentre (r.getCentre());
}
void Patcher::offer()
{
    offers.clear();
    // Knobs below an open editor cannot be reached, and would only shine through it
    auto inFront = [this] (Knob& k) { auto* stage = getParentComponent(); auto layer = [stage] (juce::Component* c) { while (c != nullptr && c->getParentComponent() != stage) c = c->getParentComponent(); return c; }; auto* hit = stage->getComponentAt (stage->getLocalPoint (&k, k.getLocalBounds().getCentre())); return hit == nullptr || layer (hit) == layer (&k); };
    std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* child : c.getChildren()) if (child->isVisible()) { if (auto* k = dynamic_cast<Knob*> (child)) { if (k->targets().valid() && inFront (*k)) offers.push_back ({ k, ringOf (*k).getSmallestIntegerContainer() }); } else find (*child); } };
    if (auto* stage = getParentComponent()) find (*stage);
    repaint();
}
void Patcher::look()
{
    auto* stage = getParentComponent(); if (stage == nullptr) return;
    Knob* knob = nullptr; int page = -1;
    for (auto* c = stage->getComponentAt (hand); c != nullptr && c != stage; c = c->getParentComponent())
    {
        if (knob == nullptr) knob = dynamic_cast<Knob*> (c);
        if (const auto* t = c->getProperties().getVarPointer ("tab")) if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && ! b->getToggleState()) page = (int) *t;
    }
    auto* wanted = knob != nullptr && knob->targets().valid() ? knob : nullptr;
    if (wanted != over.getComponent()) { if (over != nullptr) repaint (ringOf (*over).expanded (26).getSmallestIntegerContainer()); over = wanted; if (wanted != nullptr) repaint (ringOf (*wanted).expanded (26).getSmallestIntegerContainer()); }
    if (page != tab) { tab = page; tabSince = juce::Time::getMillisecondCounter(); }
    const auto name = choices::sources()[source]; allowed = false;
    if (wanted != nullptr)
    {
        const auto where = ui.proc.destName (wanted->targets().dests[0]);
        if (routing::find (ui.proc, source, wanted->targets().dests[0]) >= 0) words = "Already moves " + where;
        else if (routing::freeSlot (ui.proc) < 0) words = "All 16 routes are in use";
        else { words = name + " > " + where; allowed = true; }
    }
    else words = page >= 0 ? juce::String ("Wait here to open the page") : knob != nullptr ? juce::String ("Cannot be modulated") : name;
    point (wanted != nullptr && allowed ? 2 : wanted != nullptr || (knob != nullptr) ? 3 : page >= 0 ? 1 : 3);
}
void Patcher::point (int kind)
{
    if (kind == cursor) return;
    cursor = kind; auto mouse = juce::Desktop::getInstance().getMainMouseSource(); using C = juce::MouseCursor;
    if (kind == 0) { mouse.forceMouseCursorUpdate(); return; }
    if (kind < 3) { mouse.showMouseCursor (kind == 2 ? C::CopyingCursor : C::DraggingHandCursor); return; }
    static const C no = [] { juce::Image i (juce::Image::ARGB, 22, 22, true); juce::Graphics g (i); for (const auto& [w, c] : { std::pair (5.0f, 0xff000000), std::pair (2.4f, 0xffffffff) }) { g.setColour (juce::Colour (c)); g.drawEllipse (4, 4, 14, 14, w); g.drawLine (6.2f, 6.2f, 15.8f, 15.8f, w); } return C (i, 11, 11); }();
    mouse.showMouseCursor (no);
}

void Patcher::timerCallback()
{
    if (moving)
    {
        // The button may have been let go where nobody could see it
        if (juce::ComponentPeer::getCurrentModifiersRealtime().isAnyMouseButtonDown()) real = true; else if (real) { cancel(); return; }
        if (tab >= 0 && juce::Time::getMillisecondCounter() - tabSince > 350) { const int t = std::exchange (tab, -1); showTab (t); toFront (false); offer(); look(); tab = -1; }
        return;
    }
    if (done.t < 1) { done.t = juce::jmin (1.0f, done.t + 1.0f / (done.ok ? 48 : 90)); repaint (done.ring.expanded (24).getUnion (done.tag.expanded (2)).getSmallestIntegerContainer()); }
    if (done.t >= 1) { stopTimer(); setVisible (false); }
}

juce::Point<float> Patcher::along (float t) const
{
    const auto from = start; const float sag = 14 + 0.10f * from.getDistanceFrom (hand); const juce::Point<float> a = from + (hand - from) * 0.3f + juce::Point<float> (0, sag), b = from + (hand - from) * 0.7f + juce::Point<float> (0, sag); const float u = 1 - t;
    return from * (u * u * u) + a * (3 * u * u * t) + b * (3 * u * t * t) + hand * (t * t * t);
}
juce::Rectangle<float> Patcher::label() const { return juce::Rectangle<float> (hand.x + 12, hand.y + 10, 24 + textWidth (words, 10, true) + 8, 15).constrainedWithin (getLocalBounds().toFloat().reduced (3)); }
void Patcher::mark()
{
    for (int i = 0; i < 12; ++i) repaint (juce::Rectangle<float> (along ((float) i / 12), along ((float) (i + 1) / 12)).expanded (5).getSmallestIntegerContainer());
    repaint (label().expanded (3).getSmallestIntegerContainer());
}

void Patcher::paint (juce::Graphics& g)
{
    if (moving)
    {
        const auto own = sourceColour (source);
        auto corners = [&] (juce::Rectangle<float> r, float k) { for (int i = 0; i < 4; ++i) { const float x = i & 1 ? r.getRight() : r.getX(), y = i & 2 ? r.getBottom() : r.getY(), dx = i & 1 ? -1.0f : 1.0f, dy = i & 2 ? -1.0f : 1.0f; g.fillRect (juce::Rectangle<float> ({ x, y }, { x + dx * k, y + dy * 1.5f })); g.fillRect (juce::Rectangle<float> ({ x, y }, { x + dx * 1.5f, y + dy * k })); } };
        for (const auto& [k, r] : offers) if (k != nullptr && k != over.getComponent() && g.clipRegionIntersects (r)) { g.setColour (own.withAlpha (0.55f)); corners (r.toFloat(), 5); }        // where it can go
        if (over != nullptr)
        {
            const auto r = ringOf (*over); const auto c = r.getCentre(); const auto col = allowed ? own : steel; const float R = r.getWidth() * 0.5f;
            if (over->isRound())
            {
                if (allowed) { juce::ColourGradient f (own.withAlpha (0.0f), c.x, c.y, own.withAlpha (0.0f), c.x + R + 16, c.y, true); f.addColour ((R - 4) / (R + 16), own.withAlpha (0.0f)); f.addColour (R / (R + 16), own.withAlpha (0.65f)); g.setGradientFill (f); g.fillEllipse (r.expanded (16)); }
                g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawEllipse (r.expanded (1.5f), 4.0f); g.setColour (allowed ? own.interpolatedWith (juce::Colours::white, 0.35f) : col); g.drawEllipse (r.expanded (1.5f), 2.0f);
            }
            else { g.setColour (allowed ? own : steel); g.drawRect (r, 2.0f); }
        }
        if (origin != nullptr && origin->isShowing())
        {
            juce::Path p; p.startNewSubPath (start); for (int i = 1; i <= 24; ++i) p.lineTo (along ((float) i / 24));
            g.setColour (juce::Colours::black.withAlpha (0.7f)); g.strokePath (p, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); g.setColour (own); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const auto box = label(); const auto tag = box.withWidth (20); g.setColour (juce::Colours::black); g.fillRect (box.expanded (1)); g.setColour (over != nullptr && allowed ? own : steel); g.drawRect (box, 1.0f);
        g.setColour (own); g.fillRect (tag); drawText (g, sourceTag (source), tag, 10, juce::Colours::black, juce::Justification::centred, true);
        drawText (g, words, box.withTrimmedLeft (24), 10, allowed ? juce::Colours::white : juce::Colour (0xffa9b5ca), juce::Justification::centredLeft, true);
    }
    else if (done.t < 1)
    {
        const float t = done.t, out = 1 - (1 - t) * (1 - t);
        if (done.ok) { g.setColour (done.colour.interpolatedWith (juce::Colours::white, 0.4f * (1 - t)).withAlpha ((1 - t) * 0.9f)); g.drawEllipse (done.ring.expanded (1 + (motion::reduced() ? 2.0f : 18 * out)), 2.5f * (1 - t) + 0.5f); }
        const float a = juce::jlimit (0.0f, 1.0f, (1 - t) * 4); g.setColour (juce::Colours::black.withAlpha (0.9f * a)); g.fillRect (done.tag); g.setColour ((done.ok ? done.colour : steel).withMultipliedAlpha (a)); g.drawRect (done.tag, 1.0f);
        drawText (g, done.text, done.tag, 10, juce::Colours::white.withAlpha (a), juce::Justification::centred, true);
    }
}
} // namespace ht
