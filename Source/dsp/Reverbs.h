// The reverb effect: ten algorithms built in ten different ways, and convolution with a recorded impulse response.
#pragma once
#include "Convolver.h"
#include "Effects.h"

namespace ht
{
// An impulse response, cut, turned round and leveled as the controls ask, at the sample rate it will run at. Holds its own running
// state, so each one serves a single unit.
struct ImpulseAsset : FxAsset
{
    struct Cut { float start = 0, end = 1; bool normalize = true, reverse = false; bool operator== (const Cut& o) const { return juce::exactlyEqual (start, o.start) && juce::exactlyEqual (end, o.end) && normalize == o.normalize && reverse == o.reverse; } };
    static constexpr double kLongest = 12, kMostRead = 30;  // seconds that are used, and that are looked at
    // Message thread. Takes a moment for a long one
    // data: already at the engine's rate. Null if there is nothing in it but silence
    static std::shared_ptr<ImpulseAsset> make (const std::vector<std::vector<float>>& data, const Cut&, double engineRate);
    static std::shared_ptr<ImpulseAsset> silent();
    static std::vector<float> resampled (const float* data, int frames, double rate, double newRate);          // as loud, as an impulse response, at any rate

    Kernel kernel[2]; int channels = 1, taps = 0, split = 4096;
    Convolver run[2]; float fade = 0;           // audio thread
private:
    ImpulseAsset() : FxAsset (fxReverb) {}
};

class ReverbFx : public FxUnit
{
public:
    ReverbFx();
    ~ReverbFx() override;
    void prepare (float) override;
    void reset() override;
    void process (float*, float*, int, const float* c, double, int) override;
    void take (FxAsset::Ptr) override;
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
} // namespace ht
