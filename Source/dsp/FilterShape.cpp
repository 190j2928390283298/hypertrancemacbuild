#include "FilterShape.h"
#include "Convolver.h"

namespace ht
{
namespace { constexpr float kStep = (FilterShape::kHighest - FilterShape::kLowest) / 240.0f; }

float FilterShape::at (float p) const noexcept
{
    p = juce::jlimit (0.0f, (float) kPoints - 1.001f, p); const int i = (int) p; const float t = p - (float) i;
    return db[(size_t) i] + t * (db[(size_t) i + 1] - db[(size_t) i]);
}
void FilterShape::tidy()
{
    db.resize ((size_t) kPoints, 0.0f);
    for (auto& v : db) v = kLowest + kStep * (float) juce::roundToInt (((std::isfinite (v) ? juce::jlimit (kLowest, kHighest, v) : 0.0f) - kLowest) / kStep);
    if (name.isEmpty()) name = "Untitled";
}
juce::String FilterShape::toString() const
{
    juce::MemoryBlock m ((size_t) kPoints); for (int i = 0; i < kPoints; ++i) m[i] = (char) juce::roundToInt ((db[(size_t) i] - kLowest) / kStep);
    return juce::Base64::toBase64 (m.getData(), m.getSize());
}
bool FilterShape::fromString (const juce::String& s, FilterShape& out)
{
    juce::MemoryOutputStream m; if (! juce::Base64::convertFromBase64 (m, s) || m.getDataSize() != (size_t) kPoints) return false;
    const auto* d = static_cast<const juce::uint8*> (m.getData()); out.db.resize ((size_t) kPoints);
    for (int i = 0; i < kPoints; ++i) out.db[(size_t) i] = kLowest + kStep * (float) juce::jmin (240, (int) d[i]);
    return true;
}

juce::Result FilterShape::analyse (const juce::AudioBuffer<float>& b, double rate, FilterShape& out)
{
    const int frames = juce::jmin (b.getNumSamples(), (int) (rate * 120)), channels = b.getNumChannels(); if (frames < 256 || rate < 1000) return juce::Result::fail ("The recording is too short to measure.");
    int N = 16384; while (N > 1024 && N > frames) N /= 2;
    const auto& fft = RealFft::of (N); std::vector<float> x ((size_t) N), re ((size_t) N), im ((size_t) N), work ((size_t) N * 2); std::vector<double> power ((size_t) N / 2 + 2, 0.0);
    const int hop = juce::jmax (N / 2, frames / 400);
    for (int c = 0; c < channels; ++c) for (int at = 0; at == 0 || at + N / 2 < frames; at += hop)
    {
        for (int i = 0; i < N; ++i) x[(size_t) i] = at + i < frames ? b.getSample (c, at + i) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N)) : 0.0f;
        fft.forward (x.data(), re.data(), im.data(), work.data()); for (int k = 0; k <= N / 2; ++k) power[(size_t) k] += (double) re[(size_t) k] * re[(size_t) k] + (double) im[(size_t) k] * im[(size_t) k];
    }
    double total = 0; for (double p : power) total += p; if (! std::isfinite (total) || total < 1.0e-12) return juce::Result::fail ("The recording is silent.");
    const double bin = rate / N;
    for (int i = 0; i < kPoints; ++i)
    {
        // The mean over the point's share of the spectrum, or between two bins where these lie further apart than the points
        const double f = juce::jmin ((double) hz ((float) i), rate * 0.49), lo = f * std::exp2 (-0.5 / 51.0) / bin, hi = f * std::exp2 (0.5 / 51.0) / bin; double p;
        if (hi - lo < 1.5) { const int k = juce::jmin (N / 2 - 1, (int) (f / bin)); const double t = f / bin - k; p = power[(size_t) k] + t * (power[(size_t) k + 1] - power[(size_t) k]); }
        else { p = 0; int n = 0; for (int k = (int) std::ceil (lo); k <= (int) hi && k <= N / 2; ++k, ++n) p += power[(size_t) k]; p /= juce::jmax (1, n); }
        out.db[(size_t) i] = (float) (10 * std::log10 (p / total + 1.0e-16) + 10 * std::log10 (f / 1000));
    }
    out.keepLoudness(); for (auto& v : out.db) v = juce::jlimit (kLowest, kHighest, v);
    out.keepLoudness(); out.tidy(); return juce::Result::ok();
}
void FilterShape::keepLoudness()
{
    double p = 0; for (float v : db) p += std::pow (10.0, v / 10.0);
    const auto shift = (float) (10 * std::log10 (p / kPoints + 1.0e-12)); for (auto& v : db) v -= shift;
}
FilterShape FilterShape::smoothed (float octaves) const
{
    auto out = *this; const float width = octaves * 51.3f; const int reach = juce::jlimit (1, kPoints, (int) (width * 2.5f)); std::vector<float> w ((size_t) reach + 1); for (int k = 0; k <= reach; ++k) w[(size_t) k] = std::exp (-0.5f * juce::square ((float) k / juce::jmax (0.3f, width)));
    for (int i = 0; i < kPoints; ++i) { float sum = 0, all = 0; for (int k = -reach; k <= reach; ++k) { const float q = w[(size_t) std::abs (k)]; sum += q * db[(size_t) juce::jlimit (0, kPoints - 1, i + k)]; all += q; } out.db[(size_t) i] = sum / all; }
    out.tidy(); return out;
}
FilterShape FilterShape::levelled() const
{
    auto out = *this; double sx = 0, sy = 0, sxx = 0, sxy = 0; for (int i = 0; i < kPoints; ++i) { const double x = i, y = db[(size_t) i]; sx += x; sy += y; sxx += x * x; sxy += x * y; }
    const double n = kPoints, slope = (n * sxy - sx * sy) / (n * sxx - sx * sx); for (int i = 0; i < kPoints; ++i) out.db[(size_t) i] -= (float) (slope * (i - (n - 1) / 2));
    out.keepLoudness(); out.tidy(); return out;
}
FilterShape FilterShape::inverted() const { auto out = *this; for (auto& v : out.db) v = -v; out.keepLoudness(); out.tidy(); return out; }

// --------------------------------------------------------------- Built-in curves
juce::StringArray FilterShape::builtins() { return { "Flat", "Vowel ah", "Vowel ee", "Vowel oo", "Glass harmonics", "Minor chord", "Octave ladder", "Steel plate", "Telephone", "Canyon", "Twin peaks", "Comb forest", "Sieve", "Smile" }; }
FilterShape::Ptr FilterShape::builtin (const juce::String& name)
{
    if (! builtins().contains (name)) return {};
    auto s = std::make_shared<FilterShape> (name); auto& d = s->db;
    auto each = [&d] (auto fn) { for (int i = 0; i < kPoints; ++i) d[(size_t) i] = fn (hz ((float) i), (float) i / (float) (kPoints - 1)); };
    auto oct = [] (float f, float g) { return std::log2 (f / g); };
    auto hills = [&] (std::initializer_list<std::array<float, 3>> all, float floor) { each ([&] (float f, float) { float p = std::pow (10.0f, floor / 10); for (const auto& h : all) p += std::pow (10.0f, h[1] / 10) * std::exp (-0.5f * juce::square (oct (f, h[0]) / h[2])); return 10 * std::log10 (p); }); };
    if (name == "Vowel ah") hills ({ { 730, 12, .16f }, { 1090, 9, .13f }, { 2440, 3, .12f }, { 3400, -2, .16f } }, -26);
    else if (name == "Vowel ee") hills ({ { 270, 12, .18f }, { 2290, 7, .11f }, { 3010, 6, .11f }, { 3700, 1, .14f } }, -28);
    else if (name == "Vowel oo") hills ({ { 300, 13, .20f }, { 870, 4, .14f }, { 2240, -12, .12f } }, -32);
    else if (name == "Glass harmonics") each ([&] (float f, float) { float p = 1.0e-3f; for (int k = 0; k < 9; ++k) { const float g = 440.0f * std::pow ((float) k + 1.0f, 1.32f); p += 22.0f * std::pow (0.86f, (float) k) * std::exp (-0.5f * juce::square (oct (f, g) / 0.022f)); } return 10 * std::log10 (p); });
    else if (name == "Minor chord") each ([&] (float f, float) { float p = 2.0e-3f; for (int o = -3; o < 5; ++o) for (float semi : { 9.0f, 12.0f, 16.0f }) p += 16.0f * std::exp (-0.5f * juce::square (oct (f, 261.63f * std::exp2 ((float) o + semi / 12)) / 0.016f)); return 10 * std::log10 (p); });
    else if (name == "Octave ladder") each ([&] (float f, float) { const float t = oct (f, 55); return 8 * std::cos (juce::MathConstants<float>::twoPi * t) - 6.0f; });
    else if (name == "Steel plate") each ([&] (float f, float) { float p = 4.0e-3f; juce::Random r (77); for (int k = 0; k < 34; ++k) { const float g = 140.0f * std::pow (1.147f, (float) k) * (1 + 0.05f * r.nextFloat()); p += (4.0f + 18.0f * r.nextFloat()) * std::exp (-0.5f * juce::square (oct (f, g) / 0.018f)); } return 10 * std::log10 (p); });
    else if (name == "Telephone") each ([&] (float f, float) { const float a = oct (f, 380), b = oct (f, 3200); return -30 * (1 - 1 / (1 + std::exp (-9 * a))) - 34 * (1 / (1 + std::exp (-9 * b))) + 7 * std::exp (-juce::square (oct (f, 1700) / .45f)); });
    else if (name == "Canyon") each ([&] (float f, float) { return -34 * std::exp (-std::pow (std::abs (oct (f, 900) / 1.9f), 4.0f)) + 5 * std::exp (-juce::square (oct (f, 190) / .3f)) + 6 * std::exp (-juce::square (oct (f, 4300) / .3f)); });
    else if (name == "Twin peaks") hills ({ { 420, 14, .10f }, { 2600, 14, .10f } }, -10);
    else if (name == "Comb forest") each ([] (float f, float) { return -9 + 12 * std::pow (std::abs (std::cos (juce::MathConstants<float>::pi * f / 330.0f)), 3.0f) - (f < 90 ? 6.0f : 0.0f); });
    else if (name == "Sieve") each ([&] (float f, float) { const float t = oct (f, 20) * 3; return std::fmod (t, 2.0f) < 1 ? 3.0f : -30.0f; });
    else if (name == "Smile") each ([&] (float f, float) { return -14 + 3.1f * juce::square (oct (f, 800) / 1.55f); });
    if (name != "Flat") { for (auto& v : d) v = juce::jlimit (kLowest, kHighest, v); s->keepLoudness(); }
    s->tidy(); return s;
}
} // namespace ht
