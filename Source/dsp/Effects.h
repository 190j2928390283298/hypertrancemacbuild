// Ten reorderable effects. Each unit processes a short stereo chunk in place;
// the chain handles ordering, bypass cross-fades and wet/dry.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>
#include "../Params.h"
#include "Primitives.h"

namespace ht
{
enum FxId { fxDist, fxEq, fxFilter, fxChorus, fxFlanger, fxPhaser, fxDelay, fxReverb, fxComp, fxWiden };
constexpr int kFxChunk = 32;

using FxOrder = std::array<int, kNumFx>;
constexpr FxOrder kDefaultFxOrder { fxDist, fxComp, fxEq, fxFilter, fxPhaser, fxFlanger, fxChorus, fxWiden, fxDelay, fxReverb };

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

class FxChain
{
public:
    FxChain();
    void prepare (double sampleRate);
    void reset();
    // n must not exceed kFxChunk. mods is indexed by Dest.
    void process (float* l, float* r, int n, const Patch&, const float* mods, double bpm, const FxOrder& order);

    std::atomic<float> gainReductionDb { 0 };

    static float shape (int type, float drive, float x) noexcept;      // also used to draw the curve

private:
    using Fn = void (FxChain::*) (float*, float*, int);
    float sr = 44100;
    const Patch* p = nullptr;
    const float* m = nullptr;
    double tempo = 140;

    std::array<float, kNumFx> active {};
    FxOrder current = kDefaultFxOrder;
    float swapGain = 1;

    juce::dsp::Oversampling<float> over { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false };
    float distTone[2] = {}, crushHold[2] = {}, crushPhase = 0;
    Biquad eq[3];
    float eqKey[7] = {};
    Filter filter;
    DelayLine chorusLine[2], flangeLine[2], delayLine[2], haasLine;
    float choPhase = 0, flaPhase = 0, phaPhase = 0, flaFb[2] = {}, phaFb[2] = {}, phaZ[2][6] = {};
    float delayTime = 0, delayLp[2] = {}, delayHp[2] = {};
    std::array<DelayLine, 8> fdn, diffuse;
    float fdnLp[8] = {}, revHp[2] = {}, revPhase = 0;
    float compEnv = 0;

    void resetUnit (int);
    void distortion (float*, float*, int);
    void equaliser (float*, float*, int);
    void filterUnit (float*, float*, int);
    void chorus (float*, float*, int);
    void flanger (float*, float*, int);
    void phaser (float*, float*, int);
    void delay (float*, float*, int);
    void reverb (float*, float*, int);
    void compressor (float*, float*, int);
    void widener (float*, float*, int);
};
} // namespace ht
