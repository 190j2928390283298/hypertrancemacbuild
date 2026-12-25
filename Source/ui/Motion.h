// Movement and light for the controls that already exist.
//
//  Animation here is only a way of drawing. Controls act on the event itself; what is animated is the
//  picture catching up. Nothing in this file is read by a parameter, a gesture or the audio engine.
//
//  Value    a number easing towards a target, whatever the frame rate.
//  Feel     the hover, press, lamp and flash of one component. The drawing code tells it the state it
//           was asked to draw and gets back how far along that state is, so a control needs no new
//           events. It repaints its component until it has arrived.
//  Cells    the same for parts of one component: steps, keys, list rows, sockets.
//
// One clock serves everything. It runs only while something is moving and then stops. What is not on
// screen does not move: it is found in its final state when it appears.
// If the system asks for reduced motion, every value simply is its target.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ht::motion
{
// How long each kind of movement takes to settle, in milliseconds.
constexpr float kHoverIn = 75, kHoverOut = 200,       // light under the mouse
                kPressIn = 40, kPressOut = 150,       // a key goes down fast and comes back slower
                kLampOn = 60,  kLampOff = 210,        // lamps fade like filaments
                kFollow = 40,  kGlide = 140,          // a knob under the hand; a knob moved by something else
                kTrail = 110,                         // what the playhead leaves behind
                kFlash = 300,                         // light after a button fires
                kUnfold = 170, kFold = 140;           // menus and panels

bool reduced();                                       // does the system ask for less motion?
void overrideReduced (int);                           // for tests: 0 or 1, -1 for the system's answer
bool busy();                                          // is the clock running?

class Client
{
public:
    Client();
    virtual ~Client();
    virtual bool step (float ms) = 0;                 // returns false when there is nothing left to do
protected:
    void wake();
private:
    friend class Clock;
    juce::SharedResourcePointer<class Clock> clock;
    bool awake = false;
};

class Value
{
public:
    bool aim (float target, float rise, float fall);  // true if there is now something to do
    bool step (float ms);                             // true if it moved
    void jump (float v)     { now = target = v; fresh = false; }
    void rest()             { fresh = true; }         // take the next target at once, e.g. after being hidden
    bool moving() const     { return ! juce::exactlyEqual (now, target); }
    operator float() const  { return now; }
private:
    float now = 0, target = 0, up = 100, down = 100;
    bool fresh = true;
};

class Feel : public juce::ReferenceCountedObject, private Client
{
public:
    explicit Feel (juce::Component& c) : owner (c) {}
    float over (bool);
    float down (bool);                                // also starts the flash when a press is completed
    float on (bool);
    float follow (float value, bool held);            // for things that show a position
    float flash() const     { return glint; }         // 1 just after a click, falling to 0
    void fire();
    void fade (float alpha);                          // eases the component's opacity
    void rest();
private:
    juce::Component& owner;
    Value hover, press, lamp, place, dim;
    float glint = 0;
    bool wasDown = false, dimming = false;
    float set (Value&, float target, float rise, float fall);
    bool step (float ms) override;
};
Feel& feel (juce::Component&);                        // lives as long as the component
void fade (juce::Component&, float alpha);            // instead of setAlpha
void rest (juce::Component& root);                    // for a page that is about to be shown: start from the present state

class Cells : private Client
{
public:
    // `pause`: least time between frames, for something that goes on for as long as music plays
    Cells (juce::Component& c, std::function<void (int)> repaintCell, float pause = 0);
    ~Cells() override;
    float aim (int key, float target, float rise = kHoverIn, float fall = kHoverOut);
    float get (int key) const;
    void kick (int key, float fall = kFlash);         // full on, then fades
    void rest()  { for (auto& v : values) v.second.rest(); }
    void clear() { values.clear(); }
private:
    friend void rest (juce::Component&);
    juce::Component& owner;
    std::map<int, Value> values;
    std::function<void (int)> dirty;
    float pause, owed = 0;
    bool step (float ms) override;
};

// ---------------------------------------------------------------- Popups
// Menus unroll when they open, light up row by row under the mouse, and fade out when they close.
// JUCE builds and runs the menus exactly as before; this only watches their windows.
class Menus : private Client, private juce::ComponentListener
{
public:
    Menus();
    ~Menus() override;
    juce::Component* stage = nullptr;                 // where the picture of a closing menu is shown
    void opened (juce::Component& window);
    float lit (const void* item, bool highlighted);
    float fresh (const void* item);                   // 1 when a ticked item first appears, falling to 0
private:
    struct Unroll; struct Ghost;
    struct Window { juce::Component::SafePointer<juce::Component> component; std::unique_ptr<Unroll> effect; };
    std::vector<Window> windows;
    std::vector<std::unique_ptr<Ghost>> ghosts;
    std::map<const void*, Value> rows, ticks;
    bool step (float ms) override;
    void componentVisibilityChanged (juce::Component&) override;
    void componentBeingDeleted (juce::Component&) override;
};

// ---------------------------------------------------------------- Panels
// Shows a picture of `area` of the parent, taken once, and unrolls it over what is on screen. The real
// panel is already underneath and already works.
class Curtain : public juce::Component, private Client
{
public:
    Curtain (juce::Image before, juce::Image after, juce::Rectangle<int> panel, std::function<void()> finished);
    void paint (juce::Graphics&) override;
private:
    juce::Image from, to; juce::Rectangle<int> frame; std::function<void()> done; float t = 0; bool seen = false;
    bool step (float ms) override;
};
// The outline of a closed panel, collapsing. Only the lines are repainted.
class Collapse : public juce::Component, private Client
{
public:
    Collapse (juce::Rectangle<int> panel, std::function<void()> finished);
    void paint (juce::Graphics&) override;
private:
    juce::Rectangle<float> frame; std::function<void()> done; float t = 0; bool seen = false;
    juce::Rectangle<float> outline (float) const;
    void mark();
    bool step (float ms) override;
};
} // namespace ht::motion
