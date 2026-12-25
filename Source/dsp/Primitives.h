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

// Phase is measured in cycles since start, so random shapes are reproducible.
inline float lfoValue (int shape, double cycles) noexcept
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
        default:
        {
            const float a = hash (whole), b = hash (whole + 1), t = p * p * (3 - 2 * p);
            return a + (b - a) * t;
        }
    }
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
