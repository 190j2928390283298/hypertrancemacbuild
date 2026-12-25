// Main tab: oscillators, filter hub, mixer and voice controls, router, LFOs and envelopes.
#pragma once
#include "Widgets.h"

namespace ht
{
class OscPage : public juce::Component, private Ticking
{
public:
    explicit OscPage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    juce::OwnedArray<juce::Component> owned;

    struct OscBay { Toggle* on; TableDisplay* display; Choice* table; Action* edit; Knob* knobs[12]; } bay[2];
    struct FilterHalf { Toggle* on; Choice* type; Knob* cutoff; Knob* res; Knob* drive; Knob* env; Knob* key; } filt[2];
    FilterScreen* response; Segments* routing;
    Knob *fm, *ring, *sub, *noise, *colour, *analog, *glide, *bend, *vel, *poly, *volume;
    Toggle* sync; Choice *subOct, *subWave, *quality; Segments* mode; Scope* scope;
    struct Slot { Choice *dst, *via, *src; Knob* amount; } slot[kNumMatrix];
    struct LfoUi { LfoScreen* screen; Segments* shape; Knob* rate; Choice* div; Toggle* sync; Toggle* retrig; Knob* fade; } lfo[3];
    struct EnvUi { EnvScreen* screen; juce::Array<Knob*> faders; } env[3];
    Toggle* loop;
    Action* more; int firstRoute = 0;                     // which ten routes the router shows
    Action *oscPresets, *oscRandom;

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
