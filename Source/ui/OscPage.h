// Main tab: oscillators, sampler, filter hub, mixer and voice controls and the router. Below them, on this page and on the effects page, the LFOs and envelopes.
#pragma once
#include "LfoEditor.h"
#include "SamplerPanel.h"

namespace ht
{
// The three LFOs and the three envelopes. One deck for the whole window: it stays in its place at the bottom while the main page
// and the effects page change above it, so that what moves things is always beside what can be moved.
class ModDeck : public juce::Component, private Ticking
{
public:
    static constexpr int kTop = 466, kTall = 194;         // where it lies on a page
    explicit ModDeck (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    juce::OwnedArray<juce::Component> owned;
    struct LfoUi { LfoScreen* screen; ShapeMenu* shape; Action* edit; Knob* rate; Choice* div; Toggle* sync; Toggle* retrig; Knob *fade, *phase; } lfo[3];
    struct EnvUi { EnvScreen* screen; juce::Array<Knob*> faders; } env[3];
    Toggle* loop; SourceFrame* frames[6];
    template <typename T, typename... Args> T* make (Args&&... args) { auto* c = new T (std::forward<Args> (args)...); owned.add (c); addAndMakeVisible (c); return c; }
    void tick() override;
};

class OscPage : public juce::Component, private Ticking
{
public:
    explicit OscPage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
    SamplerPanel& sampler() { return *smp; }
private:
    Ui& ui;
    theme::Backdrop backdrop;
    motion::Cells lights { *this, [this] (int key) { repaint (key < 2 ? juce::Rectangle<int> (4, 4 + 167 * key, 444, 163) : getLocalBounds()); } };
    juce::OwnedArray<juce::Component> owned;

    struct OscBay { Toggle* on; RouteSwitch* way; TableDisplay* display; Choice* table; Action* edit; Knob* knobs[12]; } bay[2];
    struct FilterHalf { Toggle* on; Choice* type; Knob* cutoff; Knob* res; Knob* drive; Knob* env; Knob* key; } filt[2];
    FilterScreen* response; Segments* routing;
    Knob *fm, *ring, *sub, *noise, *colour, *analog, *glide, *bend, *vel, *poly, *volume;
    Toggle* sync; Choice *subOct, *subWave, *quality; Segments* mode; Scope* scope;
    struct Slot { Choice *dst, *via, *src; Knob* amount; } slot[kNumMatrix];
    RouteSwitch *subWay, *noiseWay;
    Action* more; int firstRoute = 0;                     // which ten routes the router shows
    Action *oscPresets, *oscRandom;
    SamplerPanel* smp;
    float asleep[2] = {}, flow[10] = {};                  // how far an oscillator is switched off; how much each route shown is moving
    int from[10] = {};

    template <typename T, typename... Args> T* make (Args&&... args)
    {
        auto* c = new T (std::forward<Args> (args)...);
        owned.add (c); addAndMakeVisible (c);
        return c;
    }
    void tick() override;
    void layoutRouter();
    void paintBackground (juce::Graphics&);
};
} // namespace ht
