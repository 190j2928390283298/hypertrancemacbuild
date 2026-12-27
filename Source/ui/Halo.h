// Light that reaches past the edge of its control.
//
// A component can only draw inside its own rectangle, so a glow near its edge would end in a straight line. A Halo lies
// over a whole page and draws just the part of each glow that falls outside. Controls do nothing special: while a
// Halo::Scope exists, every light::bloom that is drawn is also noted for the page.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

namespace ht::theme
{
class Halo : public juce::Component, private juce::ComponentListener
{
public:
    struct Glow
    {
        juce::Point<float> at; float radius, alpha; juce::Colour colour;
        bool operator== (const Glow& o) const { return at == o.at && juce::exactlyEqual (radius, o.radius) && juce::exactlyEqual (alpha, o.alpha) && colour == o.colour; }
        juce::Rectangle<float> area() const { return juce::Rectangle<float> (radius * 2, radius * 2).withCentre (at); }
    };
    static void attach (juce::Component& page);           // gives a page its layer, which goes when the page goes
    static Halo* of (const juce::Component&);             // the layer of the page a control is on
    static void touch (juce::Component&);                 // the control's light is about to change: draw both parts in the same frame

    // Put one of these at the start of a control's drawing.
    class Scope
    {
    public:
        explicit Scope (juce::Component& c) : owner (c), outer (current()) { current() = this; }
        ~Scope();
        void note (const Glow&);
        static Scope*& current() { static Scope* s = nullptr; return s; }        // drawing happens on one thread
    private:
        juce::Component& owner; Scope* outer; std::vector<Glow> glows;
        JUCE_DECLARE_NON_COPYABLE (Scope)
    };
    ~Halo() override;
    void paint (juce::Graphics&) override;
    void parentSizeChanged() override { if (auto* p = getParentComponent()) setBounds (p->getLocalBounds()); }
    int numLit() const { return (int) lit.size(); }
private:
    explicit Halo (juce::Component& page);
    struct Entry { juce::Component::SafePointer<juce::Component> owner; std::vector<Glow> glows; juce::Rectangle<int> area; bool touched = false; };       // area: on the page
    juce::Component& page; std::map<juce::Component*, Entry> lit;
    void set (juce::Component& owner, std::vector<Glow>&&);
    void drop (juce::Component&);
    static std::map<const juce::Component*, Halo*>& layers();
    void componentMovedOrResized (juce::Component&, bool, bool) override;
    void componentVisibilityChanged (juce::Component&) override;
    void componentBeingDeleted (juce::Component&) override;
};
} // namespace ht::theme
