// Main tab: oscillators, sampler, filter hub, mixer and voice controls, router, LFOs and envelopes.
#pragma once
#include "LfoEditor.h"
#include "SamplerPanel.h"

namespace ht
{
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

    struct OscBay { Toggle* on; TableDisplay* display; Choice* table; Action* edit; Knob* knobs[12]; } bay[2];
    struct FilterHalf { Toggle* on; Choice* type; Knob* cutoff; Knob* res; Knob* drive; Knob* env; Knob* key; } filt[2];
    FilterScreen* response; Segments* routing;
    Knob *fm, *ring, *sub, *noise, *colour, *analog, *glide, *bend, *vel, *poly, *volume;
    Toggle* sync; Choice *subOct, *subWave, *quality; Segments* mode; Scope* scope;
    struct Slot { Choice *dst, *via, *src; Knob* amount; } slot[kNumMatrix];
    struct LfoUi { LfoScreen* screen; ShapeMenu* shape; Action* edit; Knob* rate; Choice* div; Toggle* sync; Toggle* retrig; Knob *fade, *phase; } lfo[3];
    struct EnvUi { EnvScreen* screen; juce::Array<Knob*> faders; } env[3];
    Toggle* loop;
    Action* more; int firstRoute = 0;                     // which ten routes the router shows
    Action *oscPresets, *oscRandom;
    SamplerPanel* smp; SourceFrame* frames[6];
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
