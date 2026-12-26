// Mip-mapped wavetable: each frame is pre-filtered at half-octave steps so that
// playback never contains harmonics above the engine's Nyquist frequency.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

namespace ht
{
class Wavetable
{
public:
    static constexpr int N = 2048, kLevels = 21, kStride = N + 3, kMaxFrames = 256;
    using Ptr = std::shared_ptr<const Wavetable>;

    // raw = frames * N samples. With levelFrames, every frame is brought to the same
    // loudness; otherwise only the table's overall peak is normalised.
    static Ptr create (std::vector<float> raw, bool levelFrames = false)
    {
        auto t = std::make_shared<Wavetable>();
        t->frames = juce::jlimit (1, kMaxFrames, (int) raw.size() / N);
        raw.resize ((size_t) t->frames * N, 0.0f);
        for (int f = 0; levelFrames && f < t->frames; ++f)
        {
            float* d = raw.data() + (size_t) f * N;
            float sum = 0, top = 1.0e-6f;
            for (int i = 0; i < N; ++i) { sum += d[i] * d[i]; top = juce::jmax (top, std::abs (d[i])); }
            const float g = juce::jmin (0.55f / juce::jmax (1.0e-6f, std::sqrt (sum / N)), 2.2f / top);
            for (int i = 0; i < N; ++i) d[i] *= g;
        }
        t->raw = std::move (raw);
        t->build (! levelFrames);
        return t;
    }

    int numFrames() const                 { return frames; }
    const std::vector<float>& samples() const { return raw; }
    const float* frame (int f) const      { return raw.data() + (size_t) f * N; }

    // Chooses the mip level for a phase increment (cycles per sample).
    static int levelFor (float inc)
    {
        const float maxHarm = 0.5f / juce::jmax (1.0e-6f, inc);
        if (maxHarm >= (float) (N / 2)) return 0;
        return juce::jlimit (0, kLevels - 1, (int) std::ceil (2.0f * std::log2 ((float) (N / 2) / maxHarm)));
    }

    // phase in [0, 1); framePos in [0, numFrames - 1].
    float read (int level, float framePos, float phase) const noexcept
    {
        const int f0 = juce::jlimit (0, frames - 1, (int) framePos);
        const int f1 = juce::jmin (f0 + 1, frames - 1);
        const float a = hermite (level, f0, phase);
        if (f1 == f0) return a;
        return a + (framePos - (float) f0) * (hermite (level, f1, phase) - a);
    }

    // Straight lines between samples: about a third cheaper, slightly duller and noisier at the very top.
    float readDraft (int level, float framePos, float phase) const noexcept
    {
        const int f = juce::jlimit (0, frames - 1, (int) (framePos + 0.5f)); const float x = phase * (float) N; int i = (int) x; const float t = x - (float) i;
        const float* p = mip.data() + (size_t) (level * frames + f) * kStride + (i & (N - 1));
        return p[1] + t * (p[2] - p[1]);
    }

private:
    int frames = 1;
    std::vector<float> raw, mip;

    float hermite (int level, int f, float phase) const noexcept
    {
        const float x = phase * (float) N;
        int i = (int) x;
        const float t = x - (float) i;
        i &= (N - 1);
        const float* p = mip.data() + (size_t) (level * frames + f) * kStride + i;   // p[1] is sample i
        const float c1 = 0.5f * (p[2] - p[0]);
        const float c2 = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3];
        const float c3 = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
        return ((c3 * t + c2) * t + c1) * t + p[1];
    }

    void build (bool normalisePeak)
    {
        juce::dsp::FFT fft (11);
        mip.assign ((size_t) (kLevels * frames * kStride), 0.0f);
        std::vector<float> spec (2 * N), work (2 * N);
        float peak = 1.0e-6f;

        for (int f = 0; f < frames; ++f)
        {
            std::fill (spec.begin(), spec.end(), 0.0f);
            std::copy (frame (f), frame (f) + N, spec.begin());
            fft.performRealOnlyForwardTransform (spec.data());
            spec[0] = spec[1] = 0.0f;                                       // remove DC

            for (int l = 0; l < kLevels; ++l)
            {
                const int harmonics = juce::jmax (1, (int) ((N / 2) * std::pow (2.0, -0.5 * l)));
                std::copy (spec.begin(), spec.end(), work.begin());
                for (int bin = 1; bin < N; ++bin)
                {
                    const int h = bin <= N / 2 ? bin : N - bin;
                    if (h > harmonics || h == N / 2) work[(size_t) bin * 2] = work[(size_t) bin * 2 + 1] = 0.0f;
                }
                fft.performRealOnlyInverseTransform (work.data());

                float* d = mip.data() + (size_t) (l * frames + f) * kStride;
                for (int i = -1; i < N + 2; ++i) d[i + 1] = work[(size_t) ((i + N) % N)];
                if (l == 0)
                    for (int i = 0; i < N; ++i) peak = juce::jmax (peak, std::abs (work[(size_t) i]));
            }
        }
        if (normalisePeak) for (auto& v : mip) v /= peak;
    }
};

// Built-in tables, in the same order as choices::tables() (minus "User").
inline std::vector<Wavetable::Ptr> makeFactoryTables()
{
    constexpr int N = Wavetable::N;
    const double tau = juce::MathConstants<double>::twoPi;
    juce::Random rng (1999);

    // Build frames by additive synthesis from an amplitude function of (harmonic, morph 0..1).
    auto additive = [&] (int frames, int maxH, auto amp)
    {
        static std::vector<float> sine;
        if (sine.empty())
        {
            sine.resize (N);
            for (int i = 0; i < N; ++i) sine[(size_t) i] = (float) std::sin (tau * i / N);
        }
        std::vector<float> raw ((size_t) frames * N, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            const float m = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
            for (int h = 1; h <= maxH; ++h)
            {
                float s = 0, c = 0;               // sine and cosine amplitudes
                amp (h, m, s, c);
                if (std::abs (s) + std::abs (c) < 1.0e-9f) continue;
                for (int i = 0; i < N; ++i)
                    raw[(size_t) (f * N + i)] += s * sine[(size_t) ((h * i) & (N - 1))]
                                               + c * sine[(size_t) ((h * i + N / 4) & (N - 1))];
            }
        }
        return Wavetable::create (std::move (raw), true);
    };

    std::vector<Wavetable::Ptr> t;
    t.push_back (additive (1, 1023, [] (int h, float, float& s, float&) { s = 1.0f / h; }));                       // Saw
    t.push_back (additive (1, 1023, [] (int h, float, float& s, float&) { s = (h & 1) ? 1.0f / h : 0.0f; }));      // Square
    t.push_back (additive (1, 255,  [] (int h, float, float& s, float&) { s = (h & 1) ? ((h & 2) ? -1.0f : 1.0f) / (h * h) : 0.0f; }));
    t.push_back (additive (1, 1,    [] (int, float, float& s, float&) { s = 1.0f; }));                             // Sine
    t.push_back (additive (32, 256, [tau] (int h, float m, float& s, float& c)                                     // PWM
    {
        const double w = 0.5 - 0.45 * m;
        s = (float) ((1.0 - std::cos (tau * h * w)) / h);
        c = (float) (std::sin (tau * h * w) / h);
    }));
    t.push_back (additive (32, 256, [] (int h, float m, float& s, float&)                                          // Sine to Saw
    { s = h == 1 ? 1.0f : std::pow (m, 1.0f + 0.02f * h) / h; }));
    t.push_back (additive (32, 96, [] (int h, float m, float& s, float&)                                           // Vowel
    {
        auto formant = [h] (float centre, float width) { const float d = (h - centre) / width; return std::exp (-d * d); };
        const float f1 = 6.0f - 3.0f * std::sin (m * 3.14f), f2 = 10.0f + 22.0f * m;
        s = (formant (f1, 2.0f) + 0.6f * formant (f2, 3.0f) + 0.25f * formant (32.0f, 5.0f) + (h == 1 ? 0.5f : 0.0f));
    }));
    {   // Sync sweep: a saw restarted inside each cycle
        std::vector<float> raw ((size_t) 48 * N);
        for (int f = 0; f < 48; ++f)
        {
            const double ratio = 1.0 + 3.0 * f / 47.0;
            for (int i = 0; i < N; ++i)
            {
                const double x = std::fmod ((double) i / N * ratio, 1.0);
                raw[(size_t) (f * N + i)] = (float) (2.0 * x - 1.0);
            }
        }
        t.push_back (Wavetable::create (std::move (raw), true));
    }
    t.push_back (additive (32, 384, [&rng] (int h, float m, float& s, float& c)                                    // Hyper
    {
        const float boost = 1.0f + m * ((h % 2 == 0) ? 1.6f : 0.2f) + m * m * (h > 8 && h < 48 ? 1.5f : 0.0f);
        const float ph = m * (rng.nextFloat() - 0.5f) * 1.5f;
        s = boost * std::cos (ph) / h;  c = boost * std::sin (ph) / h;
    }));
    {   // FM bell: 1:3 phase modulation with rising index
        std::vector<float> raw ((size_t) 32 * N);
        for (int f = 0; f < 32; ++f)
            for (int i = 0; i < N; ++i)
            {
                const double x = tau * i / N;
                raw[(size_t) (f * N + i)] = (float) std::sin (x + 4.0 * f / 31.0 * std::sin (3.0 * x));
            }
        t.push_back (Wavetable::create (std::move (raw), true));
    }
    t.push_back (additive (32, 256, [] (int h, float m, float& s, float&)                                          // Acid
    {
        const float peak = 2.0f + 30.0f * m, d = (h - peak) / (1.0f + peak * 0.12f);
        s = (1.0f / h) * (1.0f + 9.0f * std::exp (-d * d));
    }));
    return t;
}
} // namespace ht
