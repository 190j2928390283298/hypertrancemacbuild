#include "IntroSound.h"
#include <cmath>
#include <vector>

namespace ht::intro
{
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;

    // Band-limited saw step for the chord and riser.
    struct Saw
    {
        float ph = 0;
        float next (float inc)
        {
            ph += inc; if (ph >= 1) ph -= 1;
            float y = 2 * ph - 1;
            if (ph < inc)          { const float t = ph / inc;           y -= t + t - t * t - 1; }
            else if (ph > 1 - inc) { const float t = (ph - 1) / inc;     y -= t * t + t + t + 1; }
            return y;
        }
    };
    struct Svf
    {
        float a = 0, b = 0;
        float low (float x, float hz, float q, float sr, float* band = nullptr)
        {
            const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, sr * 0.45f, hz) / sr), k = 1 / q;
            const float a1 = 1 / (1 + g * (g + k)), v3 = x - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3;
            a = 2 * v1 - a; b = 2 * v2 - b;
            if (band != nullptr) *band = v1;
            return v2;
        }
    };
}

juce::AudioBuffer<float> renderSound (double sampleRate)
{
    const auto sr = (float) sampleRate;
    const int total = (int) (kSoundLength * sampleRate);
    juce::AudioBuffer<float> wet (2, total), dry (2, total);
    wet.clear(); dry.clear();
    juce::Random rng (2000);

    // fn(t, l, r) is called for each sample of the event.
    auto event = [&] (double start, double length, float send, auto fn)
    {
        const int s0 = (int) (start * sampleRate), n = juce::jmin (total - s0, (int) (length * sampleRate));
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            fn ((float) i / sr, l, r);
            const float edge = juce::jmin (1.0f, (float) i / (0.002f * sr), (float) (n - i) / (0.01f * sr));
            l *= edge; r *= edge;
            dry.addSample (0, s0 + i, l * (1 - send * 0.4f));  dry.addSample (1, s0 + i, r * (1 - send * 0.4f));
            wet.addSample (0, s0 + i, l * send);               wet.addSample (1, s0 + i, r * send);
        }
    };

    // --- Boot: power-up hum and data chatter ---------------------------------
    {
        float p1 = 0, p2 = 0;
        event (kBoot, kImpact, 0.2f, [&] (float t, float& l, float& r)
        {
            const float rise = t / (float) kImpact;
            p1 += (38.0f + 22.0f * rise * rise) / sr; p2 += (38.4f + 23.0f * rise * rise) / sr;
            const float env = 0.12f * juce::jmin (1.0f, t * 2.0f) * (0.5f + 0.5f * rise);
            l = env * std::sin (kTau * p1 + 1.4f * std::sin (kTau * p1 * 2.0f));
            r = env * std::sin (kTau * p2 + 1.4f * std::sin (kTau * p2 * 2.0f));
        });
        static constexpr float notes[] = { 1174.7f, 1760.0f, 2349.3f, 1396.9f, 2793.8f, 3520.0f };
        double at = 0.10;
        for (int k = 0; k < 17; ++k)
        {
            const float f = notes[rng.nextInt (6)] * (rng.nextInt (4) == 0 ? 2.0f : 1.0f), pan = rng.nextFloat();
            float ph = 0;
            event (at, 0.045, 0.45f, [&] (float t, float& l, float& r)
            {
                ph += f / sr;
                const float s = 0.10f * std::exp (-t * 60.0f) * (std::sin (kTau * ph) > 0 ? 1.0f : -1.0f);
                l = s * (1 - pan); r = s * pan;
            });
            at += k % 5 == 4 ? 0.13 : 0.045;
        }
        float ph = 0;                                             // reticle lock
        event (0.80, 0.30, 0.5f, [&] (float t, float& l, float& r)
        {
            ph += (t < 0.07f ? 880.0f : 1318.5f) / sr;
            l = r = 0.16f * std::exp (-std::fmod (t, 0.07f) * (t < 0.07f ? 20.0f : 9.0f)) * std::sin (kTau * ph + 0.8f * std::sin (kTau * ph * 2));
        });
    }

    // --- Flight: noise riser, climbing supersaw, ring fly-bys -----------------
    {
        Svf fl, fr; Saw saws[6];
        const auto len = (float) (kImpact - kFlight);
        event (kFlight, len, 0.35f, [&] (float t, float& l, float& r)
        {
            const float x = t / len, env = x * x;
            float bl, br;
            fl.low (rng.nextFloat() * 2 - 1, 300.0f * std::pow (28.0f, x), 2.5f, sr, &bl);
            fr.low (rng.nextFloat() * 2 - 1, 340.0f * std::pow (27.0f, x), 2.5f, sr, &br);
            float sl = 0, srr = 0;
            for (int k = 0; k < 6; ++k)
            {
                const float s = saws[k].next (146.8f * std::exp2 (x * x * 2.0f + (float) (k - 3) * 0.012f) / sr);
                (k & 1 ? sl : srr) += s;
            }
            const float gate = 0.55f + 0.45f * (std::fmod (t * 20.0f, 1.0f) < 0.5f ? 1.0f : 0.0f);
            l = env * (0.40f * bl + 0.10f * sl * gate); r = env * (0.40f * br + 0.10f * srr * gate);
        });
        for (int k = 0; k < 6; ++k)
        {
            Svf a; const bool left = k & 1;
            event (kFlight + 0.12 + k * (0.29 - k * 0.012), 0.34, 0.3f, [&] (float t, float& l, float& r)
            {
                const float x = t / 0.34f, env = std::sin (juce::MathConstants<float>::pi * x); float b;
                a.low (rng.nextFloat() * 2 - 1, 2600.0f * std::exp2 (-2.2f * x), 3.0f, sr, &b);
                const float pan = left ? 0.15f + 0.7f * x : 0.85f - 0.7f * x;
                l = 0.26f * env * env * b * (1 - pan); r = 0.26f * env * env * b * pan;
            });
        }
    }

    // --- Impact: sub drop, crash, and a gated supersaw chord ------------------
    {
        float ph = 0;
        event (kImpact, 1.5, 0.1f, [&] (float t, float& l, float& r)
        {
            ph += (36.0f + 130.0f * std::exp (-t * 26.0f)) / sr;
            l = r = 0.50f * std::exp (-t * 3.2f) * std::tanh (1.6f * std::sin (kTau * ph));
        });
        Svf a, b;
        event (kImpact, 1.4, 0.7f, [&] (float t, float& l, float& r)
        {
            const float e = 0.30f * std::exp (-t * 5.5f);
            const float cut = 9000.0f * std::exp (-t * 2.0f) + 300.0f;
            l = e * a.low (rng.nextFloat() * 2 - 1, cut, 0.7f, sr); r = e * b.low (rng.nextFloat() * 2 - 1, cut, 0.7f, sr);
        });

        static constexpr float chord[] = { 38, 50, 57, 62, 65, 69, 72, 76 };         // D minor 9
        struct V { Saw s; float inc, l, r; };
        std::vector<V> voices;
        for (float n : chord)
            for (int u = 0; u < 7; ++u)
            {
                V v; v.s.ph = rng.nextFloat();
                v.inc = 440.0f * std::exp2 ((n - 69.0f + (float) (u - 3) * 0.055f) / 12.0f) / sr;
                const float pan = 0.5f + (float) (u - 3) * (u & 1 ? 0.15f : -0.15f);
                v.l = std::sqrt (1 - pan); v.r = std::sqrt (pan);
                voices.push_back (v);
            }
        Svf cl, cr;
        event (kImpact, 2.6, 0.55f, [&] (float t, float& l, float& r)
        {
            for (auto& v : voices) { const float s = v.s.next (v.inc); l += s * v.l; r += s * v.r; }
            const float step = std::fmod (t * 10.0f, 1.0f);                        // 16ths at 150 bpm
            const float gate = t < 0.3f ? 1.0f : juce::jmin (1.0f, step * 30.0f) * (step < 0.6f ? 1.0f : std::exp (-(step - 0.6f) * 25.0f));
            const float e = 0.075f * std::exp (-t * 1.0f) * gate, cut = 700.0f + 9500.0f * std::exp (-t * 1.7f);
            l = e * cl.low (l, cut, 0.9f, sr); r = e * cr.low (r, cut, 0.9f, sr);
        });

        static constexpr float arp[] = { 74, 81, 86, 89, 84, 81, 88, 93, 86, 81, 89, 96 };
        for (int k = 0; k < 12; ++k)
        {
            float q = 0; const float f = 440.0f * std::exp2 ((arp[k] - 69.0f) / 12.0f), pan = 0.5f + 0.4f * std::sin ((float) k * 1.9f);
            event (kImpact + 0.3 + k * 0.1, 0.4, 0.75f, [&] (float t, float& l, float& r)
            {
                q += f / sr;
                const float s = 0.12f * (1.0f - (float) k * 0.05f) * std::exp (-t * 13.0f) * std::sin (kTau * q + 1.6f * std::exp (-t * 18.0f) * std::sin (kTau * q * 3));
                l = s * (1 - pan); r = s * pan;
            });
        }
    }

    // --- Doors: servo, air release, lock and confirmation chime ---------------
    {
        float ph = 0, ph2 = 0; Svf a;
        event (kDoors, 0.62, 0.25f, [&] (float t, float& l, float& r)
        {
            const float x = t / 0.62f, f = 95.0f + 210.0f * std::sin (juce::MathConstants<float>::pi * juce::jmin (1.0f, x * 1.1f));
            ph += f / sr; ph2 += f * 7.03f / sr;
            const float env = 0.17f * std::sin (juce::MathConstants<float>::pi * x);
            const float s = std::sin (kTau * ph + 2.2f * std::sin (kTau * ph2));
            float b; a.low (rng.nextFloat() * 2 - 1, 5200.0f - 3000.0f * x, 1.2f, sr, &b);
            l = env * (s + 0.9f * b); r = env * (0.8f * s - 0.9f * b);
        });
        float q = 0;
        event (kDoors + 0.60, 0.25, 0.35f, [&] (float t, float& l, float& r)
        {
            q += (60.0f + 170.0f * std::exp (-t * 60.0f)) / sr;
            l = r = 0.35f * std::exp (-t * 22.0f) * std::sin (kTau * q) + 0.10f * std::exp (-t * 120.0f) * (rng.nextFloat() * 2 - 1);
        });
        for (int k = 0; k < 3; ++k)
        {
            float c = 0; const float f = k == 0 ? 1174.7f : k == 1 ? 1760.0f : 2349.3f;
            event (kDoors + 0.66 + k * 0.075, 0.6, 0.6f, [&] (float t, float& l, float& r)
            {
                c += f / sr;
                l = r = 0.13f * std::exp (-t * 7.0f) * (std::sin (kTau * c) + 0.35f * std::exp (-t * 14.0f) * std::sin (kTau * c * 2.76f));
            });
        }
    }

    juce::Reverb reverb;
    reverb.setSampleRate (sampleRate);
    reverb.setParameters ({ 0.86f, 0.35f, 0.42f, 0.0f, 1.0f, 0.0f });
    reverb.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), total);

    for (int c = 0; c < 2; ++c)
    {
        dry.addFrom (c, 0, wet, c, 0, total);
        auto* d = dry.getWritePointer (c);
        const int tail = (int) (0.5 * sampleRate);
        for (int i = 0; i < total; ++i)
        {
            d[i] = std::tanh (d[i] * 1.1f) * 0.62f;
            if (total - i < tail) d[i] *= (float) (total - i) / (float) tail;
        }
    }
    return dry;
}
} // namespace ht::intro
