// Envelope, LFO and filter building blocks. No allocation, no JUCE UI code.
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

namespace ht
{
inline float fastTanh (float x) noexcept
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// Which side a unison voice goes to. x is its place from the lowest (-1) to the highest (1). Sides alternate, and the voices that mirror
// each other around the middle always get opposite sides, so any number of voices balances. (Up to version 12 even numbers leaned left.)
inline float unisonSide (int voice, int voices, float x) noexcept { return (juce::jmin (voice, voices - 1 - voice) & 1) ? -x : x; }

// Delay-Attack-Hold-Decay-Sustain-Release with optional looping.
struct Envelope
{
    enum Stage { Idle, Delay, Attack, Hold, Decay, Sustain, Release };
    Stage stage = Idle;
    float level = 0, sustain = 1, attInc = 1, decCoef = 0, relCoef = 0;
    float timer = 0, delayLen = 0, holdLen = 0;
    bool loop = false;

    void set (float delay, float a, float hold, float d, float s, float r, bool looped, float sr) noexcept
    {
        delayLen = delay * sr;
        holdLen = hold * sr;
        attInc = 1.0f / juce::jmax (1.0f, a * sr);
        decCoef = std::exp (-6.9f / juce::jmax (1.0f, d * sr));
        relCoef = std::exp (-6.9f / juce::jmax (1.0f, r * sr));
        sustain = s;
        loop = looped;
    }
    void noteOn() noexcept  { timer = 0; stage = delayLen > 0 ? Delay : Attack; }   // starts from the current level
    void noteOff() noexcept { if (stage != Idle) stage = Release; }
    void reset() noexcept   { stage = Idle; level = 0; }

    float next() noexcept
    {
        switch (stage)
        {
            case Idle:    break;
            case Delay:   if (++timer >= delayLen) { timer = 0; stage = Attack; } break;
            case Attack:  level += attInc; if (level >= 1.0f) { level = 1.0f; timer = 0; stage = Hold; } break;
            case Hold:    if (++timer >= holdLen) stage = Decay; break;
            case Decay:
                level = sustain + (level - sustain) * decCoef;
                if (std::abs (level - sustain) < 1.0e-3f) { stage = loop ? Attack : Sustain; }
                break;
            case Sustain: level += (sustain - level) * 0.002f; break;
            case Release: level *= relCoef; if (level < 1.0e-4f) reset(); break;
        }
        return level;
    }
};

// The shapes, in the order of choices::lfoShapes(). The first seven are as old as the synth; the last one is drawn by hand.
constexpr int kDrawnShape = 16, kNumLfoShapes = 17;
constexpr bool lfoIsRandom (int shape) { return shape == 5 || shape == 6; }

// Phase is measured in cycles since start, so random shapes are reproducible.
// `drawn` is the table of the drawn shape (see LfoShape.h).
inline float lfoValue (int shape, double cycles, const float* drawn = nullptr) noexcept
{
    const double whole = std::floor (cycles);
    const float p = (float) (cycles - whole);
    auto hash = [] (double n)
    {
        auto x = (juce::uint32) (juce::int64) n * 2654435761u;
        x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
        return (float) x / 2147483648.0f - 1.0f;
    };
    switch (shape)
    {
        case 0:  return std::sin (p * juce::MathConstants<float>::twoPi);
        case 1:  return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
        case 2:  return 2 * p - 1;
        case 3:  return 1 - 2 * p;
        case 4:  return p < 0.5f ? 1.0f : -1.0f;
        case 5:  return hash (whole);
        case 7:  return p < 0.25f ? 1.0f : -1.0f;
        case 8:  return 2 * (std::exp (4 * p) - 1) / 53.59815f - 1;
        case 9:  return 2 * (std::exp (4 * (1 - p)) - 1) / 53.59815f - 1;
        case 10: return std::floor (p * 6) * 0.4f - 1;
        case 11: return 1 - std::floor (p * 6) * 0.4f;
        case 12: return juce::jlimit (-1.0f, 1.0f, 2 * (p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4));
        case 13: return 2 * std::sin (p * juce::MathConstants<float>::pi) - 1;
        case 14:                                          // a ball: each bounce half as long and half as high
        {
            float start = 0, length = 0.5f, height = 1;
            for (int i = 0; i < 4 && p >= start + length; ++i) { start += length; length *= 0.5f; height *= 0.55f; }
            const float x = 2 * (p - start) / length - 1; return 2 * height * juce::jmax (0.0f, 1 - x * x) - 1;
        }
        case 15: return 1 - 2 * std::exp (-6.5f * p);     // ducks and swells back, like a compressor under a kick
        case kDrawnShape:
        {
            if (drawn == nullptr) return 0;
            const float x = p * 2048.0f; const int i = juce::jlimit (0, 2047, (int) x);
            return drawn[i] + (x - (float) i) * (drawn[i + 1] - drawn[i]);
        }
        default:
        {
            const float a = hash (whole), b = hash (whole + 1), t = p * p * (3 - 2 * p);
            return a + (b - a) * t;
        }
    }
}

// Where an LFO is in its shape. mode: 0 loops, 1 runs once and stays at the end, 2 goes back and forth.
inline double lfoPosition (int mode, float phase, double cycles, bool ownStart) noexcept
{
    const double c = cycles + (double) phase;
    if (mode == 1 && ownStart) return juce::jmin (c, 0.999999);
    if (mode != 2) return c;
    const double turn = std::floor (c * 0.5), t = c - 2 * turn;
    return turn + juce::jmin (0.999999, t > 1 ? 2 - t : t);
}

// Topology-preserving filter: 12/24 dB state variable, or a 4-pole ladder.
struct Filter
{
    float g = 0, k = 2, a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
    float G = 0, fbk = 0;
    float s[2][4] = {};

    void reset() noexcept { for (auto& c : s) for (auto& v : c) v = 0; }

    void set (float cutoff, float res, float sr) noexcept
    {
        g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (16.0f, sr * 0.47f, cutoff) / sr);
        k = 2.0f - 1.93f * res;
        a1 = 1.0f / (1.0f + g * (g + k));        a2 = g * a1; a3 = g * a2;
        b1 = 1.0f / (1.0f + g * (g + 1.414f));   b2 = g * b1; b3 = g * b2;   // second 24 dB stage
        G = g / (1.0f + g);
        fbk = res * 3.9f;
    }

    // type: 0 LP12, 1 LP24, 2 HP12, 3 HP24, 4 BP, 5 Notch, 6 Ladder24
    float process (int ch, int type, float x) noexcept
    {
        float* z = s[ch];
        if (type == 6)
        {
            const float G2 = G * G, G3 = G2 * G;
            const float S = (G3 * z[0] + G2 * z[1] + G * z[2] + z[3]) / (1.0f + g);
            float u = (x * (1.0f + fbk * 0.45f) - fbk * S) / (1.0f + fbk * G2 * G2);
            u = fastTanh (u);
            for (int i = 0; i < 4; ++i)
            {
                const float v = (u - z[i]) * G, y = v + z[i];
                z[i] = y + v;
                u = y;
            }
            return u;
        }

        auto stage = [] (float in, float* st, float c1, float c2, float c3, float damp, int mode) noexcept
        {
            const float v3 = in - st[1], v1 = c1 * st[0] + c2 * v3, v2 = st[1] + c2 * st[0] + c3 * v3;
            st[0] = 2 * v1 - st[0];
            st[1] = 2 * v2 - st[1];
            switch (mode)
            {
                case 0:  return v2;
                case 1:  return in - damp * v1 - v2;
                case 2:  return v1 * damp;
                default: return in - damp * v1;
            }
        };

        switch (type)
        {
            case 0:  return stage (x, z, a1, a2, a3, k, 0);
            case 1:  return stage (stage (x, z, a1, a2, a3, k, 0), z + 2, b1, b2, b3, 1.414f, 0);
            case 2:  return stage (x, z, a1, a2, a3, k, 1);
            case 3:  return stage (stage (x, z, a1, a2, a3, k, 1), z + 2, b1, b2, b3, 1.414f, 1);
            case 4:  return stage (x, z, a1, a2, a3, k, 2);
            default: return stage (x, z, a1, a2, a3, k, 3);
        }
    }
};
} // namespace ht
