// Dragging a source of modulation onto a knob. It starts on the label of an LFO or envelope, used or not, or on one of the
// small tags on a knob, and ends in routing::connect, the same call the knob menus and the cables make.
#pragma once
#include "Widgets.h"

namespace ht
{
class Patcher : public juce::Component, private juce::Timer
{
public:
    Patcher (Ui&, std::function<void (int)> showTab);
    // The component that was pressed passes its mouse on. Nothing happens before the mouse has moved a few pixels.
    void press (int source, juce::Component& from, const juce::MouseEvent&);
    void drag (const juce::MouseEvent&);
    void release (const juce::MouseEvent&);
    void cancel();
    bool active() const { return moving; }
    Knob* target() const { return over.getComponent(); }  // what would be connected if the button were let go now
    juce::String message() const { return words; }
    int numOffered() const { return (int) offers.size(); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; std::function<void (int)> showTab;
    int source = 0; bool moving = false, allowed = false, real = false; juce::Component::SafePointer<juce::Component> origin; juce::Point<float> start, hand, grip;
    juce::Component::SafePointer<Knob> over; juce::String words; std::vector<std::pair<juce::Component::SafePointer<Knob>, juce::Rectangle<int>>> offers;       // the knobs on this page that can be moved
    int tab = -1; juce::uint32 tabSince = 0; int cursor = -1;
    struct Done { juce::Rectangle<float> ring, tag; juce::Colour colour; juce::String text; float t = 1; bool ok = false; } done;     // after letting go: a ring that opens around the knob, and what was done
    void look();                                          // what is under the mouse now
    void offer();
    void finish();
    void point (int kind);                                // the mouse pointer: 0 as usual, 1 a hand, 2 can be dropped, 3 cannot
    juce::Point<float> along (float t) const;             // the cable from where it began to the mouse
    juce::Rectangle<float> label() const;
    void mark();                                          // repaints what is drawn for the drag, and no more
    juce::Rectangle<float> ringOf (const Knob&) const;
    void timerCallback() override;
};
} // namespace ht
