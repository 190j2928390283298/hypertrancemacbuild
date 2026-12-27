#include "Halo.h"
#include "Light.h"

namespace ht::theme
{
std::map<const juce::Component*, Halo*>& Halo::layers() { static std::map<const juce::Component*, Halo*> m; return m; }

void Halo::attach (juce::Component& page) { if (layers().find (&page) == layers().end()) page.addAndMakeVisible (new Halo (page)); }
Halo* Halo::of (const juce::Component& c)
{
    for (auto* p = c.getParentComponent(); p != nullptr; p = p->getParentComponent()) if (const auto i = layers().find (p); i != layers().end()) return i->second;
    return nullptr;
}
Halo::Halo (juce::Component& p) : page (p)
{
    setInterceptsMouseClicks (false, false); setAccessible (false); setAlwaysOnTop (true); setBounds (page.getLocalBounds()); layers()[&page] = this; page.addComponentListener (this);
}
Halo::~Halo() { layers().erase (&page); page.removeComponentListener (this); for (auto& [c, e] : lit) if (e.owner != nullptr) c->removeComponentListener (this); }

void Halo::Scope::note (const Glow& g) { if (! owner.getLocalBounds().toFloat().contains (g.area().reduced (0.5f))) glows.push_back (g); }
Halo::Scope::~Scope()
{
    current() = outer;
    if (auto* h = Halo::of (owner)) h->set (owner, std::move (glows));
}
void Halo::touch (juce::Component& c) { if (auto* h = of (c)) if (const auto i = h->lit.find (&c); i != h->lit.end()) { i->second.touched = true; h->repaint (i->second.area.expanded (8)); } }

void Halo::set (juce::Component& owner, std::vector<Glow>&& glows)
{
    const auto i = lit.find (&owner);
    if (i == lit.end())
    {
        if (glows.empty()) return;
        owner.addComponentListener (this);
    }
    else if (i->second.glows == glows && i->second.owner != nullptr) { i->second.touched = false; return; }
    auto& e = lit[&owner]; juce::Rectangle<float> r; for (const auto& g : glows) r = r.isEmpty() ? g.area() : r.getUnion (g.area());
    const auto area = r.isEmpty() ? juce::Rectangle<int>() : getLocalArea (&owner, r.getSmallestIntegerContainer().expanded (1)), before = e.area;
    const bool covered = std::exchange (e.touched, false) && before.expanded (8).contains (area);
    e.owner = &owner; e.area = area; e.glows = std::move (glows);
    if (! covered) repaint (before.getUnion (area));
    if (e.glows.empty()) drop (owner);
}
void Halo::drop (juce::Component& c)
{
    if (const auto i = lit.find (&c); i != lit.end()) { repaint (i->second.area); c.removeComponentListener (this); lit.erase (i); }
}
void Halo::componentMovedOrResized (juce::Component& c, bool, bool) { if (&c != &page) drop (c); }           // it is noted again when it is drawn in its new place
void Halo::componentVisibilityChanged (juce::Component& c) { if (&c != &page && ! c.isVisible()) drop (c); }
void Halo::componentBeingDeleted (juce::Component& c) { if (&c == &page) delete this; else drop (c); }

void Halo::paint (juce::Graphics& g)
{
    for (const auto& [c, e] : lit)
    {
        if (e.owner == nullptr || ! g.clipRegionIntersects (e.area)) continue;
        float alpha = 1; bool there = true; for (auto* p = c; p != &page && there; p = p->getParentComponent()) { there = p != nullptr && p->isVisible(); if (there) alpha *= p->getAlpha(); else break; }
        if (! there) continue;
        const juce::Graphics::ScopedSaveState state (g); const auto r = getLocalArea (c, c->getLocalBounds());
        g.excludeClipRegion (r); g.setOrigin (r.getPosition());
        for (const auto& q : e.glows) light::bloom (g, q.at, q.radius, q.colour, q.alpha * alpha);
    }
}
} // namespace ht::theme
