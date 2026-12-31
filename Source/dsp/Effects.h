// The effects rack: ten units in any order, each holding any effect. Every effect is a class of its own that
// processes a short stereo chunk in place, with its own state, so two of a kind never affect each other.
//
// Changing what a unit holds: the new effect is built on the calling (never the audio) thread and handed over. The
// audio thread fades the old one out, swaps, fades the new one in, and hands the old one back to be deleted.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "../Params.h"
#include "Primitives.h"

namespace ht
{
constexpr int kFxChunk = 32;

// Linear-phase 2:1 decimator (63-tap half-band), stereo.
class HalfBand
{
public:
    HalfBand();
    void reset();
    void process (const float* inL, const float* inR, float* outL, float* outR, int outSamples) noexcept;
private:
    static constexpr int kPairs = 16, kSize = 128;
    float h[kPairs] = {}, buf[2][kSize * 2] = {};
    int pos = 0;
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z[2][2] = {};
    void peak (float f, float q, float gainDb, float sr);
    void shelf (float f, float gainDb, float sr, bool high);
    float process (int ch, float x) noexcept
    {
        const float y = b0 * x + z[ch][0];
        z[ch][0] = b1 * x - a1 * y + z[ch][1];
        z[ch][1] = b2 * x - a2 * y;
        return y;
    }
    float magnitude (float f, float sr) const;
    void reset() { z[0][0] = z[0][1] = z[1][0] = z[1][1] = 0; }
};

struct DelayLine
{
    std::vector<float> data;
    int mask = 0, pos = 0;
    void prepare (int minSize);
    void clear()                       { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x) noexcept       { data[(size_t) pos] = x; pos = (pos + 1) & mask; }
    float read (float delay) const noexcept
    {
        const int i = (int) delay;
        const float t = delay - (float) i;
        const float a = data[(size_t) ((pos - 1 - i) & mask)], b = data[(size_t) ((pos - 2 - i) & mask)];
        return a + t * (b - a);
    }
};

// Something an effect works with that takes long to make: an impulse response, a filter curve. Made off the audio thread. Whoever makes
// one keeps a reference until the audio thread has dropped its own, so that memory is never freed there.
struct FxAsset
{
    using Ptr = std::shared_ptr<FxAsset>;
    explicit FxAsset (int fxId) : fx (fxId) {}
    virtual ~FxAsset() = default;
    const int fx;                                          // the effect it is meant for
};

class FxUnit
{
public:
    explicit FxUnit (int fxId) : type (fxId) {}
    virtual ~FxUnit() = default;
    virtual void prepare (float sampleRate) = 0;           // allocates; not on the audio thread
    virtual void reset() = 0;
    virtual void process (float* l, float* r, int n, const float* c, double bpm, int maxOver) = 0;      // c: control values in real units, see FxSpec.h
    virtual void take (FxAsset::Ptr) {}                    // audio thread
    virtual float gainReduction() const { return 0; }
    virtual float bandGain (int) const { return 0; }       // in dB, of a compressor that works in bands, or what the dynamics of an EQ band add
    virtual int numBands() const { return 0; }
    virtual void solo (int) {}                             // audio thread. Lets only the region of this band through; -1 for none
    const int type;
    static std::unique_ptr<FxUnit> make (int fxId, float sampleRate);
};

// All seventeen distortion types. A change of type or oversampling cross-fades between two lanes.
class Distortion : public FxUnit
{
public:
    Distortion();
    void prepare (float) override;
    void reset() override;
    void process (float*, float*, int, const float* c, double, int maxOver) override;
    static float shape (int type, float drive, float x) noexcept;                       // the first four types
    static float curve (int type, const float* c, float x, int part = 0) noexcept;      // for drawing: the static curve. part: band of the multiband type
    enum Control { type_, drive, tone, mix, bias, thr, out, os, x1, x2, x3 };
private:
    struct Channel { float tone = 0, hold = 0, dc = 0, env = 0, v = 0, lp1 = 0, lp2 = 0, lp3 = 0, lp4 = 0, hp = 0, stage = 0; };
    struct Lane
    {
        std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> over;            // 2x, 4x, 8x
        Channel ch[2]; float phase = 0, step = 1; juce::uint32 noise = 0x9e3779b9u;
        int type = 0, factor = 2; float own[3] = {};        // the character controls it last used, kept while it fades out
        void reset();
        float random() noexcept { noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5; return (float) noise / 2147483648.0f - 1.0f; }
    };
    Lane lanes[2]; int now = 0; float fade = 1, sr = 44100; bool fresh = true;
    static void run (Lane&, float* l, float* r, int n, const float* c, float sr);
    static void render (Lane&, int channel, float* d, int n, const float* c, float rate);
    static float levelMatch (int type, float drive);
};

// What goes into one unit and what comes out of it, for a spectrum on the screen. Written by the audio thread, read by the
// screen. A sample that is overwritten while it is read is only a wrong pixel.
struct FxTap
{
    static constexpr int kSize = 16384;
    std::array<std::atomic<float>, kSize> in {}, out {}; std::atomic<juce::uint32> at { 0 };
};

class FxChain
{
public:
    void prepare (double sampleRate);                      // not on the audio thread, and not while it runs
    void reset();
    // n must not exceed kFxChunk. mods is indexed by Dest. glide: how far smoothed values move this time, 0..1
    void process (float* l, float* r, int n, const Patch&, const float* mods, double bpm, const FxOrder& order, float glide);

    void install (int unit, int fxId);                     // message thread: puts an effect in a unit, if it is not there already
    void give (int unit, FxAsset::Ptr);                    // message thread: something for the effect in the unit. Goes to the effect that is installed last
    void clean();                                          // message thread: deletes effects that have been swapped out
    float bandGain (int unit, int band) const { return bands[(size_t) unit][(size_t) band].load (std::memory_order_relaxed); }
    float gainReduction (int unit) const { return reduction[(size_t) unit].load (std::memory_order_relaxed); }
    void watch (int unit)                    { watched.store (unit); }             // -1: none. One at a time, and it costs nothing while nobody looks
    int watching() const                     { return watched.load(); }
    const FxTap& tap() const                 { return listened; }
    void solo (int unit, int band)           { soloed.store (unit < 0 || band < 0 ? -1 : unit * 100 + band); }
    int soloing() const                      { return soloed.load(); }              // unit * 100 + band, or -1
    std::atomic<int> maxOversampling { 3 };                // 0..3: no effect goes above 1x, 2x, 4x, 8x

private:
    struct Slot
    {
        std::unique_ptr<FxUnit> unit, incoming;            // incoming is guarded by the lock
        bool waiting = false;
        FxAsset::Ptr asset; std::atomic<bool> delivery { false };         // guarded by the lock
        int installed = -1;                                // message thread: what was asked for last
        float active = 0, feed = -1;                       // feed: how far its input has been faded in. -1: not started
        std::array<float, kFxControls> raw {}, value {};
    };
    float sr = 44100;
    std::array<Slot, kNumFx> slots;
    std::vector<std::unique_ptr<FxUnit>> retired;          // guarded by the lock; its capacity is reserved, so the audio thread never allocates
    juce::SpinLock lock;
    std::array<std::atomic<float>, kNumFx> reduction {};
    std::array<std::array<std::atomic<float>, kEqBands>, kNumFx> bands {};
    std::atomic<int> watched { -1 }, soloed { -1 }; FxTap listened;
    FxOrder current = kDefaultFxOrder;
    float swapGain = 1;
    void readControls (int unit, const Patch&, const float* mods, float glide);
};
} // namespace ht
