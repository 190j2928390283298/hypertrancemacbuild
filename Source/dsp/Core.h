// Engine Core: sixteen tuned resonators per channel between the voices and the effects.
//
//   input -> (+ feedback) -> 16 resonators -> each saturated on its own -> sum -> body, tone, level match -> output
//                 ^                                                       |
//                 +---------------- short delay tuned to the note <-------+
//
// X changes what the resonators are. They glide between four sets:
//   Hollow     odd harmonics of the note, with inverted half-cycle feedback, like a closed pipe
//   Vocal      five formants that move through oo, ah, eh and ee as X crosses this region
//   Metallic   the uneven partials of struck metal, with feedback that never lines up with the note
//   Resonant   the full harmonic series, very narrow, with feedback a whole cycle long, like a string
// Y changes how hard they work: narrower, louder, more saturated, more feedback, less of the untouched sound.
// Because each resonator saturates by itself, chords and stacks grow dense without turning to mud.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "../Params.h"
#include "Effects.h"

namespace ht
{
class EngineCore
{
public:
    static constexpr int kBands = 16;
    void prepare (double sampleRate);                      // allocates; not on the audio thread
    void reset();
    // Up to kFxChunk samples, in place. pitch: the sounding MIDI note. place: 0 before the effects, 1 after; the call that does not match does nothing.
    void process (float* l, float* r, int n, const Patch&, const float* mods, float pitch, double bpm, double ppq, bool playing, int place);
    std::atomic<bool> doubleRate { true };                 // resonators and saturation at twice the sample rate

    struct Band { float hz, gain, q; };
    static std::array<Band, kBands> bands (float x, float y, float amount, float rootHz, float tuneRatio) noexcept;      // also used by the display
    static float dryLevel (float y, float amount) noexcept;
    static juce::String describe (float x);                // "Vocal", "Vocal > Metallic"
    struct Spot { float x, y; };
    static Spot orbit (int shape, double cycles) noexcept;     // -1..1 each

    // For the display
    std::atomic<float> shownX { 0.5f }, shownY { 0.5f }, shownHz { 220 }, level { 0 };
    std::array<std::atomic<float>, kBands> energy {};

private:
    struct Channel { alignas (16) float ic1[kBands] = {}, ic2[kBands] = {}; float low[2] = {}, wetLow[2] = {}, tilt = 0, back = 0, dc = 0; };
    float sr = 44100, x = 0.5f, y = 0.5f, active = 0, inPower = 0, outPower = 0, match = 1, alive = 0, delayLength = 0, sideIn[2] = {}, sideOut[2] = {}, tip = 1;      // tip: evens out the two sides, left up and right down
    float gainNow[2][kBands] = {}, dryNow = 1, fbNow = 0;
    bool fresh = true, wasDouble = true; int placed = 0;
    double phase = 0;
    Channel ch[2];
    DelayLine line[2];
    juce::dsp::Oversampling<float> over { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false };
    juce::dsp::Oversampling<float> overDry { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false };        // gives the plain sound the same small delay, so Mix does not comb
};
} // namespace ht
