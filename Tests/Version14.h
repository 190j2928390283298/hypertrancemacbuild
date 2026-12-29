// Version 14: Direct Out, more filters and reverbs, curves and impulse responses, and tidier menus.
#include "../Source/dsp/Convolver.h"
#include "../Source/dsp/FilterFx.h"
#include "../Source/dsp/Reverbs.h"
#include "../Source/Samples.h"

using Sound2 = std::array<std::vector<float>, 2>;
static std::vector<float> controlsOf (int fx) { std::vector<float> c; for (const auto& q : fxType (fx).controls) c.push_back (q.def); c.resize ((size_t) kFxControls); return c; }
template <typename Move> static Sound2 throughUnit (FxUnit& u, std::vector<float> c, const Sound2& in, Move move)          // move (sample, controls): called before every chunk
{
    Sound2 out = in; const int n = (int) in[0].size(); juce::Random r (4);
    for (int at = 0; at < n;) { const int k = juce::jmin (n - at, 1 + r.nextInt (kFxChunk)); move (at, c); u.process (out[0].data() + at, out[1].data() + at, k, c.data(), 140, 3); at += k; }
    return out;
}
static Sound2 throughUnit (FxUnit& u, const std::vector<float>& c, const Sound2& in) { return throughUnit (u, c, in, [] (int, std::vector<float>&) {}); }
static Sound2 click (int n) { Sound2 s; for (auto& c : s) { c.assign ((size_t) n, 0.0f); c[0] = 1; } return s; }
static Sound2 hiss (int n, float level = 0.2f, bool same = false) { Sound2 s; juce::Random r (9); for (auto& c : s) c.resize ((size_t) n); for (int i = 0; i < n; ++i) { s[0][(size_t) i] = level * (r.nextFloat() * 2 - 1); s[1][(size_t) i] = same ? s[0][(size_t) i] : level * (r.nextFloat() * 2 - 1); } return s; }
static double energyOf (const std::vector<float>& x, size_t from = 0, size_t to = ~size_t()) { double e = 0; for (size_t i = from; i < juce::jmin (to, x.size()); ++i) e += (double) x[i] * x[i]; return e; }
// Size of the spectrum of a response, in dB, at any frequency
struct Spectrum
{
    std::vector<float> re, im; int size; float sr;
    Spectrum (std::vector<float> x, float rate = 48000) : sr (rate) { size = 1024; while (size < (int) x.size()) size *= 2; size = juce::jmin (32768, size); x.resize ((size_t) size); re.resize ((size_t) size); im.resize ((size_t) size); std::vector<float> w ((size_t) size * 2 + 8); RealFft::of (size).forward (x.data(), re.data(), im.data(), w.data()); }
    float db (float hz) const { const float k = hz * (float) size / sr; const auto i = (size_t) k; const float t = k - (float) i; const float a = std::hypot (re[i], im[i]), b = std::hypot (re[i + 1], im[i + 1]); return juce::Decibels::gainToDecibels (a + t * (b - a), -200.0f); }
};

static void reportReverbs()
{
    std::cout << "type          level  t60(meas)  first(ms)  peak(ms)  center(Hz)  density@30ms  corr   cpu%" << std::endl;
    for (int t = 0; t < rvConvolution; ++t)
    {
        auto u = FxUnit::make (fxReverb, 48000); auto c = controlsOf (fxReverb); c[rev::type] = (float) t; c[rev::mix] = 1; c[rev::character] = reverbInfo (t).def; c[rev::decay] = 2.5f;
        auto in = click (48000 * 6); const auto out = throughUnit (*u, c, in); double all = energyOf (out[0]) + energyOf (out[1]);
        double rest = all, t5 = 0, t35 = 0; for (size_t i = 0; i < out[0].size(); ++i) { rest -= (double) out[0][i] * out[0][i] + (double) out[1][i] * out[1][i]; if (t5 == 0 && rest < all * 0.316) t5 = (double) i / 48000; if (t35 == 0 && rest < all * 3.16e-4) t35 = (double) i / 48000; }
        size_t first = 0; float top = 0; for (float v : out[0]) top = juce::jmax (top, std::abs (v)); while (first < out[0].size() && std::abs (out[0][first]) < 0.02f * top) ++first;
        double best = 0; size_t loud = 0; for (size_t i = 0; i + 960 < out[0].size(); i += 240) if (const double e = energyOf (out[0], i, i + 960); e > best) { best = e; loud = i; }
        const Spectrum s (out[0]); double a = 0, b = 0; for (float hz = 50; hz < 16000; hz *= 1.03f) { const double p = std::pow (10, s.db (hz) / 10) * hz; a += p * std::log2 (hz); b += p; }
        int dense = 0; double rms = std::sqrt (energyOf (out[0], 1440, 2400) / 960); for (size_t i = 1440; i < 2400; ++i) dense += std::abs (out[0][i]) > rms; double x = 0; for (size_t i = 0; i < out[0].size(); ++i) x += out[0][i] * out[1][i];
        auto n = hiss (48000 * 4); const auto t0 = juce::Time::getHighResolutionTicks(); throughUnit (*u, c, n); const double cpu = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / 4 * 100;
        std::cout << juce::String (reverbInfo (t).name).paddedRight (' ', 13) << juce::String (10 * std::log10 (all / 2), 1).paddedRight (' ', 8) << juce::String ((t35 - t5) * 2, 2).paddedRight (' ', 11) << juce::String ((double) first / 48, 1).paddedRight (' ', 11) << juce::String ((double) loud / 48, 0).paddedRight (' ', 10) << juce::String (std::exp2 (a / b), 0).paddedRight (' ', 12) << juce::String (dense / 960.0 / 0.317, 2).paddedRight (' ', 14) << juce::String (x / std::sqrt (energyOf (out[0]) * energyOf (out[1])), 2).paddedRight (' ', 7) << juce::String (cpu, 2) << std::endl;
    }
}

static void testFilterTypes()
{
    std::map<juce::String, float> worst;
    for (int t = 0; t < ffShape; ++t) for (float res : { 0.1f, 0.6f }) for (float hz : { 300.0f, 2500.0f })
    {
        auto c = controlsOf (fxFilter); c[flt::type] = (float) t; c[flt::freq] = hz; c[flt::res] = res; c[flt::morph] = 0.37f; c[flt::smooth] = 0.3f; for (int b = 0; b < 8; ++b) c[(size_t) (flt::band1 + b)] = b % 2 ? 12.0f : -9.0f;
        auto u = FxUnit::make (fxFilter, 48000); auto in = click (32768); for (auto& x : in) x[0] = 0.01f;                  // small: the ladder saturates
        const auto out = throughUnit (*u, c, in); const Spectrum s (out[0]); float off = 0;
        for (float f = 60; f < 15000; f *= 1.13f) { const float want = juce::Decibels::gainToDecibels (FilterFx::response (c.data(), nullptr, nullptr, f), -200.0f), got = s.db (f) + 40; if (want > -45 && (f < 7000 || (t != ffCombPlus && t != ffCombMinus))) off = juce::jmax (off, std::abs (want - got)); }
        auto& w = worst[filterFxInfo (t).name]; w = juce::jmax (w, off);
    }
    for (const auto& [n, w] : worst) check (w < (n.startsWith ("Comb") ? 2.0f : 1.0f), n + " does what its curve shows, within " + juce::String (w, 2) + " dB");
}
static float leap (const std::vector<float>& x, size_t from, size_t to) { float m = 0; for (size_t i = juce::jmax ((size_t) 2, from); i < juce::jmin (to, x.size()); ++i) m = juce::jmax (m, std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return m; }
static float rough (const std::vector<float>& x, float hz) { float top = 0; for (float v : x) top = juce::jmax (top, std::abs (v)); return leap (x, 4000, x.size()) / (top * juce::square (juce::MathConstants<float>::twoPi * hz / 48000)); }        // 1: a steady tone
static Sound2 tone (int n, float hz, float level = 0.3f) { Sound2 s; for (auto& c : s) { c.resize ((size_t) n); for (int i = 0; i < n; ++i) c[(size_t) i] = level * std::sin (juce::MathConstants<float>::twoPi * hz * (float) i / 48000) * juce::jmin (1.0f, (float) i / 500); } return s; }
static std::shared_ptr<ShapeAsset> curves (const juce::String& a, const juce::String& b) { auto s = std::make_shared<ShapeAsset>(); s->a = FilterShape::builtin (a); s->b = FilterShape::builtin (b); return s; }

static void testMorph()
{
    // At the four stops it is exactly the filter of that name, in between it is something else
    const int same[] = { ffLow12, ffBand12, ffHigh12, ffNotch };
    for (int k = 0; k < 4; ++k)
    {
        auto c = controlsOf (fxFilter); c[flt::freq] = 900; c[flt::res] = 0.5f; c[flt::slope] = 0; auto d = c; c[flt::type] = ffMorph; c[flt::morph] = (float) k / 3; d[flt::type] = (float) same[k]; float off = 0, apart = 0; auto e = c; e[flt::morph] = juce::jmin (1.0f, (float) k / 3 + 0.16f);
        for (float hz = 50; hz < 15000; hz *= 1.2f) { off = juce::jmax (off, std::abs (FilterFx::response (c.data(), nullptr, nullptr, hz) - FilterFx::response (d.data(), nullptr, nullptr, hz))); apart = juce::jmax (apart, std::abs (FilterFx::response (c.data(), nullptr, nullptr, hz) - FilterFx::response (e.data(), nullptr, nullptr, hz))); }
        check (off < 1e-4f, "Morph at stop " + juce::String (k + 1) + " is the " + filterFxInfo (same[k]).name); if (k < 3) check (apart > 0.1f, "and moves on from there");
    }
    // A sweep through all of it, and a change of a stop, leave a tone without a step
    for (int slope = 0; slope < 2; ++slope)
    {
        auto u = FxUnit::make (fxFilter, 48000); auto c = controlsOf (fxFilter); c[flt::type] = ffMorph; c[flt::freq] = 700; c[flt::res] = 0.4f; c[flt::slope] = (float) slope; const auto in = tone (96000, 330);
        const auto out = throughUnit (*u, c, in, [] (int at, std::vector<float>& q) { q[flt::morph] = juce::jlimit (0.0f, 1.0f, (float) (at - 10000) / 40000); if (at > 70000) q[flt::stop4] = msPeak; if (at > 80000) q[flt::slope] = 1 - q[flt::slope]; });
        const float smooth = leap (in[0], 4000, 90000); check (leap (out[0], 4000, 95000) < 5 * smooth, "a morph is smooth: " + juce::String (leap (out[0], 4000, 95000) / smooth, 2));
    }
}

// The Shape type: is the sound really given the curve that is drawn?
static void testCurves()
{
    for (const auto& name : { "Vowel ah", "Canyon", "Telephone", "Octave ladder", "Smile" }) for (float smooth : { 0.0f, 0.4f })
    {
        auto c = controlsOf (fxFilter); c[flt::type] = ffShape; c[flt::freq] = 1400; c[flt::smooth] = smooth; c[flt::morph] = 0.3f; c[flt::depth] = 0.8f; c[flt::res] = 0.2f; auto u = FxUnit::make (fxFilter, 48000); auto a = curves (name, "Twin peaks"); u->take (a);
        const auto out = throughUnit (*u, c, click (32768)); const Spectrum s (out[0]); const auto want = FilterFx::shapeResponse (c.data(), a->a, a->b); float off = 0; for (float hz = 100; hz < 14000; hz *= 1.07f) { const float w = want[(size_t) juce::roundToInt (FilterShape::point (hz))]; if (w > -35) off = juce::jmax (off, std::abs (s.db (hz) - w)); }
        check (off < 1.6f, juce::String (name) + ": the sound follows the curve, within " + juce::String (off, 2) + " dB");
        size_t first = 0; while (std::abs (out[0][first]) < 1e-3f) ++first; check (first < 3, "without any delay");
    }
    { auto u = FxUnit::make (fxFilter, 48000); u->take (curves ("Flat", "Flat")); auto c = controlsOf (fxFilter); c[flt::type] = ffShape; c[flt::freq] = 1000; const auto in = hiss (24000), out = throughUnit (*u, c, in); double d = 0; for (size_t i = 0; i < in[0].size(); ++i) d = juce::jmax (d, (double) std::abs (in[0][i] - out[0][i])); check (d < 1e-4, "a flat curve changes nothing: " + juce::String (d, 6)); }
    {
        auto u = FxUnit::make (fxFilter, 48000); u->take (curves ("Vowel oo", "Vowel ee")); auto c = controlsOf (fxFilter); c[flt::type] = ffShape; c[flt::freq] = 1000; const auto in = tone (120000, 330);
        const auto out = throughUnit (*u, c, in, [&u] (int at, std::vector<float>& q) { const float t = (float) at / 48000; q[flt::morph] = 0.5f + 0.5f * std::sin (t * 9); q[flt::freq] = 1000 * std::exp2 (std::sin (t * 5)); q[flt::depth] = 1 + 0.8f * std::sin (t * 3); static bool swapped = false; if (at < 100) swapped = false; if (at > 60000 && ! swapped) { swapped = true; u->take (curves ("Sieve", "Canyon")); } });
        const float ratio = rough (out[0], 330); bool ok = true; for (float v : out[0]) ok = ok && std::isfinite (v) && std::abs (v) < 12; check (ok && ratio < 8, "moved fast and swapped while it runs, it stays smooth: " + juce::String (ratio, 1));
    }
    // Taken from a recording: noise with a known color, at another sample rate, comes back as that color
    {
        const double rate = 44100; juce::AudioBuffer<float> b (2, (int) rate * 6); juce::Random r (3); Biquad q; q.peak (1500, 2.0f, 15, (float) rate); double p[3] = {};
        for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) { const float w = r.nextFloat() * 2 - 1; if (c == 0) { p[0] = .99765 * p[0] + w * .0990460; p[1] = .963 * p[1] + w * .2965164; p[2] = .57 * p[2] + w * 1.0526913; } b.setSample (c, i, q.process (c, c == 0 ? (float) (p[0] + p[1] + p[2] + w * .1848) * 0.05f : b.getSample (0, i) * 0)); }          // Paul Kellet's pink noise
        FilterShape s; check (FilterShape::analyse (b, rate, s).wasOk(), "a recording is measured"); const auto m = s.smoothed (0.12f); const float peak = m.at (FilterShape::point (1500)), low = m.at (FilterShape::point (200)), high = m.at (FilterShape::point (9000));
        check (std::abs (peak - low - 14) < 2.5f && std::abs (low - high) < 2.5f, "pink noise with a peak gives a flat curve with that peak: " + juce::String (peak - low, 1) + ", " + juce::String (low - high, 1));
        FilterShape t; check (FilterShape::fromString (s.toString(), t) && t.db == s.db && s.toString().length() < 900, "a curve is stored exactly"); juce::AudioBuffer<float> none (1, 5000); none.clear(); check (FilterShape::analyse (none, 44100, t).failed(), "silence is refused");
    }
}

static void testReverbTypes()
{
    std::vector<std::array<float, 40>> prints; 
    for (int t = 0; t < rvConvolution; ++t)
    {
        const juce::String name (reverbInfo (t).name); auto c = controlsOf (fxReverb); c[rev::type] = (float) t; c[rev::mix] = 1; c[rev::character] = reverbInfo (t).def; c[rev::decay] = 1.5f;
        auto u = FxUnit::make (fxReverb, 48000); const auto out = throughUnit (*u, c, click (48000 * 5)); double all = energyOf (out[0]); check (all > 1e-3 && energyOf (out[0], 48000 * 4) < all * 1e-3, name + " sounds and dies away");
        std::array<float, 40> p {}; for (int i = 0; i < 24; ++i) { const int a = i < 12 ? i * 480 : 5760 + (i - 12) * 4800, b = i < 12 ? a + 480 : a + 4800; p[(size_t) i] = (float) (10 * std::log10 (energyOf (out[0], (size_t) a, (size_t) b) / all + 1e-7)); } const Spectrum s (out[0]); for (int i = 0; i < 16; ++i) { double e = 0; for (int k = 0; k < 20; ++k) e += std::pow (10.0, s.db (60 * std::exp2 (((float) i + (float) k / 20) * 0.5f)) / 10); p[(size_t) (24 + i)] = (float) (10 * std::log10 (e / all / 20 + 1e-7)); } prints.push_back (p);
        // Longer decay is longer, more damping is darker
        auto len = [&] (float decay) { c[rev::decay] = decay; auto v = FxUnit::make (fxReverb, 48000); const auto o = throughUnit (*v, c, click (48000 * 6)); double rest = energyOf (o[0]), e = rest; size_t i = 0; while (i < o[0].size() && rest > e * 1e-3) { rest -= (double) o[0][i] * o[0][i]; ++i; } return (double) i / 48000; }; const double a = len (0.6f), b = len (3); check (b > a * 1.5, name + ": Decay from " + juce::String (a, 2) + " to " + juce::String (b, 2) + " s"); c[rev::decay] = 1.5f;
        auto top = [&] (float damp) { c[rev::damp] = damp; auto v = FxUnit::make (fxReverb, 48000); const auto o = throughUnit (*v, c, click (48000 * 3)); const Spectrum q (o[0]); double hi = 0, lo = 0; for (float hz = 6000; hz < 14000; hz += 60) hi += std::pow (10.0, q.db (hz) / 10); for (float hz = 300; hz < 900; hz += 6) lo += std::pow (10.0, q.db (hz) / 10); return 10 * std::log10 (hi / lo); }; check (top (0) > top (1) + 4, name + ": Damping darkens"); c[rev::damp] = 0.4f;
        // The worst that the knobs allow, and all of them moving: it stays in bounds and still dies away
        for (float size : { 0.0f, 1.0f }) { auto w = c; w[rev::size] = size; w[rev::decay] = 15; w[rev::character] = 1; w[rev::damp] = 0; auto v = FxUnit::make (fxReverb, 48000); auto in = hiss (48000 * 12, 0.5f); for (auto& x : in) std::fill (x.begin() + 48000 * 8, x.end(), 0.0f); const auto o = throughUnit (*v, w, in); float most = 0; for (float x : o[0]) most = juce::jmax (most, std::isfinite (x) ? std::abs (x) : 1e9f); check (most < 12 && energyOf (o[0], 48000 * 11) < energyOf (o[0], 48000 * 7, 48000 * 8) * 1.05, name + " never runs away: " + juce::String (most, 2)); }
        { auto v = FxUnit::make (fxReverb, 48000); juce::Random r (8); const auto o = throughUnit (*v, c, hiss (96000), [&r] (int, std::vector<float>& q) { q[rev::size] = r.nextFloat(); q[rev::decay] = 0.2f + 14 * r.nextFloat(); q[rev::character] = r.nextFloat(); q[rev::damp] = r.nextFloat(); q[rev::pitch] = (float) r.nextInt (6); q[rev::pre] = 250 * r.nextFloat(); q[rev::width] = 2 * r.nextFloat(); q[rev::balance] = 2 * r.nextFloat() - 1; }); bool ok = true; for (float x : o[1]) ok = ok && std::isfinite (x) && std::abs (x) < 20; check (ok, name + " bears any movement of its knobs"); }
    }
    float nearest = 1e9f; juce::String pair; for (size_t a = 0; a < prints.size(); ++a) for (size_t b = a + 1; b < prints.size(); ++b) { float d = 0; for (size_t i = 0; i < 40; ++i) d += juce::square (juce::jlimit (-40.0f, 0.0f, prints[a][i]) - juce::jlimit (-40.0f, 0.0f, prints[b][i])); d = std::sqrt (d / 40); if (d < nearest) { nearest = d; pair = juce::String (reverbInfo ((int) a).name) + " and " + reverbInfo ((int) b).name; } }
    check (nearest > 2.0f, "every type has a sound of its own; the closest are " + pair + ", " + juce::String (nearest, 1) + " dB apart");
    // Shimmer answers with the note it is asked for
    const float up[] = { 2, 1.4983f, 2, 4, 0.5f, 0.7492f };
    for (int k = 0; k < 6; ++k) { auto c = controlsOf (fxReverb); c[rev::type] = rvShimmer; c[rev::mix] = 1; c[rev::character] = 1; c[rev::decay] = 4; c[rev::pitch] = (float) k; auto u = FxUnit::make (fxReverb, 48000); const auto o = throughUnit (*u, c, tone (48000 * 4, 600)); const Spectrum s (std::vector<float> (o[0].begin() + 48000 * 3, o[0].begin() + 48000 * 3 + 32768)); auto near_ = [&s] (float hz) { float m = -200; for (float f = hz * 0.98f; f < hz * 1.02f; f += 1.5f) m = juce::jmax (m, s.db (f)); return m; }; check (near_ (600 * up[k]) > near_ (600 * up[k] * 1.2f) + 15, "Shimmer, " + fxType (fxReverb).controls[rev::pitch].items[k]); }
}

static std::vector<std::vector<float>> bufferOf (const SampleSet::Ptr& s, double rate) { std::vector<std::vector<float>> d; const auto& x = *s->zones[0].sample; for (int c = 0; c < x.channels; ++c) d.push_back (ImpulseAsset::resampled (x.data (c, 0), x.frames, x.rate, rate)); return d; }
static void testConvolution()
{
    // Against the sum written out, through the whole effect
    juce::Random r (2); std::vector<std::vector<float>> ir (2, std::vector<float> (30000)); for (auto& c : ir) for (size_t i = 0; i + 200 < c.size(); ++i) c[i] = (r.nextFloat() * 2 - 1) * std::exp (-(float) i / 6000);
    auto c = controlsOf (fxReverb); c[rev::type] = rvConvolution; c[rev::mix] = 1; c[rev::damp] = 0; const auto in = hiss (60000);
    auto run = [&] (ImpulseAsset::Cut cut, std::vector<float> q, const Sound2& x) { auto u = FxUnit::make (fxReverb, 48000); u->take (ImpulseAsset::make (ir, cut, 48000)); return throughUnit (*u, q, x); };
    { const auto out = run ({ 0, 1, false, false }, c, in); double off = 0; for (int ch = 0; ch < 2; ++ch) for (size_t i = 100; i < 60000; i += 997) { double y = 0; for (size_t k = 0; k <= juce::jmin (i, ir[0].size() - 1); ++k) y += (double) ir[(size_t) ch][k] * in[(size_t) ch][i - k]; off = juce::jmax (off, std::abs (0.9 * y - out[(size_t) ch][i])); } check (off < 1e-4, "the convolution is exact: " + juce::String (off, 7)); }
    { const auto out = run ({ 0, 1, false, false }, c, click (40000)); double e = 0; for (size_t i = 0; i < 29000; ++i) e = juce::jmax (e, (double) std::abs (out[0][i] - 0.9f * ir[0][i])); check (e < 1e-4, "a click gives back the impulse response, from its first sample on: " + juce::String (e, 6)); }
    { const auto a = run ({ 0.25f, 0.5f, false, false }, c, click (40000)); check (std::abs (a[0][1000] - 0.9f * ir[0][8500]) < 1e-4f && energyOf (a[0], 7600) < 1e-6, "it is cut at both ends"); const auto b = run ({ 0, 1, false, true }, c, click (40000)); check (std::abs (b[0][10000] - 0.9f * ir[0][19999]) < 1e-4f, "and turned round"); }
    { auto quiet = ir; for (auto& x : quiet) for (auto& v : x) v *= 0.01f; auto loud = [&] (const std::vector<std::vector<float>>& d, bool norm) { auto u = FxUnit::make (fxReverb, 48000); u->take (ImpulseAsset::make (d, { 0, 1, norm, false }, 48000)); return 10 * std::log10 (energyOf (throughUnit (*u, c, in)[0], 30000)); }; check (std::abs (loud (ir, true) - loud (quiet, true)) < 0.1 && std::abs (loud (ir, false) - loud (quiet, false) - 40) < 0.1, "Normalize evens out quiet and loud recordings; without it they stay as they are"); }
    { auto q = c; q[rev::balance] = -1; const auto early = run ({ 0, 1, false, false }, q, click (40000)); q[rev::balance] = 1; const auto tail = run ({ 0, 1, false, false }, q, click (40000)); check (energyOf (early[0], 4200) < 1e-9 && energyOf (tail[0], 0, 3500) < 1e-9 && energyOf (tail[0], 5000) > 1e-2, "early reflections and tail can be told apart"); }
    { auto q = c; q[rev::pre] = 100; const auto o = run ({ 0, 1, false, false }, q, click (40000)); check (energyOf (o[0], 0, 4795) < 1e-6 && energyOf (o[0], 4795, 4900) > 1e-3, "Pre-delay holds it back"); q[rev::pre] = 0; q[rev::width] = 0; const auto m = run ({ 0, 1, false, false }, q, in); double d = 0; for (size_t i = 0; i < m[0].size(); ++i) d = juce::jmax (d, (double) std::abs (m[0][i] - m[1][i])); check (d < 1e-6, "Width at 0 is mono"); }
    { const auto x = ImpulseAsset::resampled (ir[0].data(), 30000, 48000, 96000); std::vector<std::vector<float>> up { x, x }; auto u = FxUnit::make (fxReverb, 96000); u->take (ImpulseAsset::make (up, { 0, 1, false, false }, 96000)); auto tn = [&] (double rate, FxUnit& v) { Sound2 s; for (auto& ch : s) { ch.resize ((size_t) rate); for (size_t i = 0; i < ch.size(); ++i) ch[i] = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000 * (double) i / rate); } const auto o = throughUnit (v, c, s); return 10 * std::log10 (energyOf (o[0], (size_t) (rate * 0.7)) / (rate * 0.3)); }; auto v = FxUnit::make (fxReverb, 48000); v->take (ImpulseAsset::make ({ ir[0], ir[0] }, { 0, 1, false, false }, 48000)); const double a = tn (48000, *v), b = tn (96000, *u); check (std::abs (a - b) < 0.3, "it sounds the same at another sample rate: " + juce::String (a - b, 3) + " dB"); }
    // Another response while sound runs, and another type
    {
        auto u = FxUnit::make (fxReverb, 48000); std::vector<std::shared_ptr<ImpulseAsset>> keep; for (const auto& n : samples::impulses()) { keep.push_back (ImpulseAsset::make (bufferOf (samples::builtin (n), 48000), {}, 48000)); check (keep.back() != nullptr, n + " is there"); } u->take (keep[0]); size_t next = 1; const auto s = tone (48000 * 6, 330); auto q = c; q[rev::mix] = 0.5f;
        const auto o = throughUnit (*u, q, s, [&] (int at, std::vector<float>&) { if (at / 26000 >= (int) next && next < keep.size()) u->take (keep[next++]); }); check (rough (o[0], 330) < 5, "swapping it does not click: " + juce::String (rough (o[0], 330), 2));
        auto w = FxUnit::make (fxReverb, 48000); w->take (keep[1]); const auto p = throughUnit (*w, controlsOf (fxReverb), s, [] (int at, std::vector<float>& z) { z[rev::type] = (float) ((at / 9000) % kNumReverbs); z[rev::character] = 0.5f; }); check (rough (p[0], 330) < 5, "nor does going through all the types: " + juce::String (rough (p[0], 330), 2));
    }
    check (ImpulseAsset::make ({ std::vector<float> (1000, 0.0f) }, {}, 48000) == nullptr, "silence is no impulse response");
    // The EQ works on what the reverb adds and on nothing else, in every type
    for (int t = 0; t < kNumReverbs; ++t)
    {
        const juce::String name (reverbInfo (t).name); auto q = c; q[rev::type] = (float) t; q[rev::damp] = 0.2f; q[rev::character] = 0.5f; auto spectrum = [&] (float mix, float lo, float mid, float hi) { q[rev::mix] = mix; q[rev::low] = lo; q[rev::mid] = mid; q[rev::high] = hi; auto u = FxUnit::make (fxReverb, 48000); u->take (ImpulseAsset::make (ir, {}, 48000)); const Spectrum s (throughUnit (*u, q, click (32768))[0]); auto band = [&s] (float a, float b) { double e = 0; for (float hz = a; hz < b; hz *= 1.004f) e += std::pow (10.0, s.db (hz) / 10); return 10 * std::log10 (e); }; return std::array<double, 3> { band (60, 120), band (900, 1100), band (9000, 14000) }; };
        const auto a = spectrum (1, 0, 0, 0), b = spectrum (1, 12, 0, 0), m = spectrum (1, 0, -12, 0), h = spectrum (1, 0, 0, 12); check (std::abs (b[0] - a[0] - 12) < 1.5 && std::abs (b[2] - a[2]) < 0.6 && std::abs (m[1] - a[1] + 12) < 1.5 && std::abs (h[2] - a[2] - 12) < 1.8 && std::abs (h[0] - a[0]) < 0.6, name + ": the EQ shapes the reverb");
        const auto d = spectrum (0, 18, 18, 18); check (std::abs (d[0] - d[1]) < 60 && std::abs (d[2] - spectrum (0, 0, 0, 0)[2]) < 1e-6, name + ": and leaves the dry sound alone");
    }
}
// ------------------------------------------------------------- Direct Out
// A sound whose every source gives the same thing each time, with Core and a heavy chain behind it
static void steady (Processor& p, bool processed)
{
    p.initialise (Kind::Patch); p.setValue ("quality", 1);
    for (auto* o : { "o1_", "o2_" }) { const juce::String k (o); p.setValue (k + "on", 0); p.setValue (k + "rand", 0); p.setValue (k + "uni", 3); p.setValue (k + "level", 0.6f); }
    p.setValue ("o2_table", 1); p.setValue ("o2_oct", 1); p.setValue ("analog", 0); p.setValue ("f1_on", 1); p.setValue ("f1_cutoff", 3000); p.setValue ("volume", -12); p.setValue ("e1_r", 0.05f); p.setSampleSet (samples::builtin ("Struck glass"));
    p.setValue ("fx_rev_mix", 1); p.setValue ("fx_dist_drive", 0.7f); p.setValue ("core_x", 0.6f); p.setValue ("core_amount", 1);
    for (auto* id : { "fx_rev_on", "fx_dist_on", "core_on" }) p.setValue (id, processed);
}
static void use (Processor& p, const juce::String& source, bool on)
{
    if (source == "o1" || source == "o2" || source == "smp") p.setValue (source + "_on", on); else p.setValue (source + "_level", on ? 0.5f : 0.0f);
}
static double apart (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) { double m = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i) m = juce::jmax (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return m; }
static juce::AudioBuffer<float> played (const Processor& of)          // by a new synth every time, so that nothing left to chance differs
{
    juce::MemoryBlock m; const_cast<Processor&> (of).getStateInformation (m); Processor p; p.setStateInformation (m.getData(), (int) m.getSize()); p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); return render (p, { 57, 64 }, 0.5, 1.0, 48000, 256, 0.85f, 0.02).audio; }

static void testRoutes()
{
    Processor p; const juce::StringArray sources { "o1", "o2", "sub", "noise", "smp" }; std::map<juce::String, juce::AudioBuffer<float>> dry, wet;
    // Each source alone: straight out it is what comes out with Core and the effects switched off, to within rounding
    for (float quality : { 0.0f, 1.0f, 2.0f }) for (const auto& s : sources)
    {
        steady (p, false); p.setValue ("quality", quality); use (p, s, true); const auto plain = played (p); p.setValue (s + "_out", 1); const auto same = played (p);
        steady (p, true); p.setValue ("quality", quality); use (p, s, true); const auto through = played (p); p.setValue (s + "_out", 1); const auto direct = played (p);
        check (plain.getMagnitude (0, plain.getNumSamples()) > 0.01f && apart (plain, same) < 1e-6, s + ": the level is the same either way"); check (apart (plain, direct) < 1e-6 && apart (plain, through) > 0.02, s + ": Direct Out passes Core and the effects by, at quality " + juce::String (quality));
        if (juce::exactlyEqual (quality, 1.0f)) { dry[s] = direct; wet[s] = through; }
    }
    // The combinations asked for. Each has to be the sum of its parts, each part through its own way. (Noise and what follows it draw from one source of chance, so those are compared by what each way holds.)
    auto combined = [&] (const juce::StringArray& on, const juce::StringArray& straight) { steady (p, true); for (const auto& s : on) use (p, s, true); for (const auto& s : straight) p.setValue (s + "_out", 1); return played (p); };
    auto only = [&] (const juce::StringArray& on) { steady (p, true); for (const auto& s : on) use (p, s, true); return played (p); };
    auto sum = [] (juce::AudioBuffer<float> a, const juce::AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) a.addFrom (c, 0, b, c, 0, a.getNumSamples()); return a; };
    check (apart (combined ({ "o1", "o2" }, { "o1" }), sum (dry["o1"], wet["o2"])) < 1e-5, "oscillator 1 direct, oscillator 2 through Core and the effects");
    check (apart (combined ({ "o1", "o2" }, { "o2" }), sum (dry["o2"], wet["o1"])) < 1e-5, "and the other way round");
    check (apart (combined ({ "o1", "o2", "smp" }, { "smp" }), sum (dry["smp"], only ({ "o1", "o2" }))) < 1e-5, "sampler direct, both oscillators through Core and the effects");
    check (apart (combined ({ "noise", "smp" }, { "noise" }), sum (dry["noise"], wet["smp"])) < 1e-5, "noise direct, sampler through the effects");
    check (apart (combined ({ "o1", "o2", "sub", "smp" }, { "o1", "sub" }), sum (sum (dry["o1"], dry["sub"]), only ({ "o2", "smp" }))) < 2e-5, "oscillator 1 and sub direct, oscillator 2 and sampler processed");
    { const auto a = combined ({ "o1", "o2", "sub", "noise", "smp" }, { "o1", "o2", "sub", "noise", "smp" }); steady (p, false); for (const auto& x : sources) use (p, x, true); const double d = apart (a, played (p)); check (d < 2e-5, "all five direct: Core and the effects might as well be off: " + juce::String (d, 8)); }
    // Panning, unison and stereo noise survive the other way
    steady (p, false); use (p, "o1", true); use (p, "noise", true); p.setValue ("noise_width", 0.7f); p.setValue ("o1_pan", -0.6f); p.setValue ("routing", 1); p.setValue ("f2_on", 1); { const auto a = played (p); p.setValue ("o1_out", 1); p.setValue ("noise_out", 1); check (apart (a, played (p)) < 1e-6, "with pan, wide noise and parallel filters as well"); }
    // Switching while a note sounds: with nothing in the chain it cannot be heard at all, and with effects there is no step
    for (bool processed : { false, true })
    {
        steady (p, processed); if (processed) { p.setValue ("fx_dist_on", 0); p.setValue ("core_on", 0); p.setValue ("fx_rev_mix", 0.5f); } p.setValue ("o1_on", 1); p.setValue ("o1_table", 3); p.setValue ("o1_uni", 1); p.setValue ("sub_level", 0.4f); p.setRateAndBufferSizeDetails (48000, 128); p.prepareToPlay (48000, 128); std::vector<float> out[2]; juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer m;
        for (int pass = 0; pass < 2; ++pass) { p.reset(); p.setValue ("o1_out", 0); p.setValue ("sub_out", 0); for (int k = 0; k < 20; ++k) { m.clear(); p.processBlock (b, m); } for (int k = 0; k < 400; ++k) { m.clear(); if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0); if (k == 390) m.addEvent (juce::MidiMessage::noteOff (1, 57), 0); if (pass == 1 && k > 100 && k % 23 == 0) { p.setValue ("o1_out", (float) ((k / 23) % 2)); p.setValue ("sub_out", (float) ((k / 46) % 2)); } p.processBlock (b, m); for (int i = 0; i < 128; ++i) out[pass].push_back (b.getSample (0, i)); } }
        const float still = leap (out[0], 10000, 48000), switched = leap (out[1], 10000, 48000); if (! processed) { float d = 0; size_t w = 0; for (size_t i = 0; i < out[0].size(); ++i) if (const float x = std::abs (out[0][i] - out[1][i]); x > d) { d = x; w = i; } if (d > 1e-5f) for (size_t i = 0; i < out[0].size(); i += 736) std::cout << i / 128 << ":" << juce::String (out[0][i] - out[1][i], 6) << " "; check (d < 1e-5f, "switching ways under a held note leaves no mark: " + juce::String (d, 7) + " at " + juce::String ((int) w)); } else check (switched < 4 * still, "nor a click with effects on: " + juce::String (switched / still, 2));
    }
    // Saved with sounds and projects; older files go the old way
    steady (p, true); p.setValue ("o2_out", 1); p.setValue ("smp_out", 1); const auto tree = p.saveTree (Kind::Patch); juce::MemoryBlock whole; p.getStateInformation (whole); Processor q; q.loadTree (tree, Kind::Patch); check (q.value ("o2_out") > 0.5f && q.value ("smp_out") > 0.5f && q.value ("o1_out") < 0.5f, "routes are saved with a sound"); Processor w; w.setStateInformation (whole.getData(), (int) whole.getSize()); check (w.value ("o2_out") > 0.5f && w.value ("sub_out") < 0.5f, "and with a project"); PresetBank bank (w); bank.load (Kind::Patch, bank.list (Kind::Patch)[3]); check (w.value ("o2_out") < 0.5f, "a sound that says nothing about them uses Core and the effects");
}

// ------------------------------------------------------------- Files of the units
static juce::File madeFile (const juce::String& name, const juce::AudioBuffer<float>& b, double rate, int bits = 24)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name); f.deleteFile(); juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> o (f.createOutputStream().release());
    if (auto w = wav.createWriterFor (o, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (bits))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}
static juce::AudioBuffer<float> decaying (double seconds, double rate, int channels = 2) { juce::AudioBuffer<float> b (channels, (int) (seconds * rate)); juce::Random r (5); for (int c = 0; c < channels; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.8f * (r.nextFloat() * 2 - 1) * (float) std::exp (-6.9 * i / (seconds * rate))); return b; }
static juce::File asMp3 (const juce::File& wav) { const auto f = wav.withFileExtension ("mp3"); f.deleteFile(); juce::ChildProcess c; if (c.start (juce::StringArray { "ffmpeg", "-y", "-loglevel", "error", "-i", wav.getFullPathName(), "-b:a", "256k", f.getFullPathName() })) c.waitForProcessToFinish (20000); return f; }

static void testUnitFiles()
{
    const auto wav = madeFile ("ht impulse.wav", decaying (1.2, 44100), 44100), mono = madeFile ("ht mono 96k.wav", decaying (0.4, 96000, 1), 96000), mp3 = asMp3 (wav); auto broken = wav.getSiblingFile ("ht broken.wav"); broken.replaceWithText ("this is no sound"); juce::AudioBuffer<float> none (2, 4000); none.clear(); const auto silent = madeFile ("ht silent.wav", none, 48000);
    Processor p; p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); SampleSet::Ptr s; juce::String remark;
    check (Processor::readImpulse (wav, s, remark).wasOk() && s->zones[0].sample->channels == 2 && remark.isEmpty(), "a WAV is read"); const auto fromWav = s; check (Processor::readImpulse (mono, s, remark).wasOk() && s->zones[0].sample->channels == 1, "in mono at 96 kHz too"); const auto fromMono = s;
    check (mp3.existsAsFile() && Processor::readImpulse (mp3, s, remark).wasOk() && std::abs (s->zones[0].sample->frames / s->zones[0].sample->rate - 1.2) < 0.1, "an MP3 is read"); const auto fromMp3 = s;
    { const auto bad = Processor::readImpulse (broken, s, remark); check (bad.failed() && bad.getErrorMessage().contains ("could not be read"), bad.getErrorMessage()); const auto quiet = Processor::readImpulse (silent, s, remark); check (quiet.failed() && quiet.getErrorMessage().contains ("silent"), quiet.getErrorMessage()); }
    { const auto longer = madeFile ("ht long.wav", decaying (45, 22050), 22050, 16); check (Processor::readImpulse (longer, s, remark).wasOk() && remark.isNotEmpty() && s->zones[0].sample->frames <= 30 * 22050, remark); longer.deleteFile(); }
    // Heard through the synth, saved, and heard again
    auto sound = [] (Processor& x) { return render (x, { 60 }, 0.2, 1.6, 48000, 256, 0.85f, 0.02).audio; };
    p.initialise (Kind::Patch); p.setValue ("o1_rand", 0); p.setValue ("analog", 0); p.setReverbType (fxReverb, rvConvolution); p.setValue ("fx_rev_on", 1); p.setValue ("fx_rev_mix", 1); check (p.unitFiles (fxReverb).impulse != nullptr && p.impulseTrouble (fxReverb).isEmpty(), "Convolution starts with a built-in response");
    const auto stairs = sound (p); p.setImpulse (fxReverb, fromWav); const auto a = sound (p); check (apart (stairs, a) > 0.01, "an imported one is heard"); p.setImpulse (fxReverb, fromMp3); const auto m = sound (p); { double worst = 0; auto part = [] (const juce::AudioBuffer<float>& x, int k) { double e = 0; for (int i = k * 7200; i < (k + 1) * 7200; ++i) e += juce::square (x.getSample (0, i)); return 10 * std::log10 (e + 1e-9); }; for (int k = 1; k < 7; ++k) worst = juce::jmax (worst, std::abs (part (a, k) - part (m, k))); check (worst < 4, "the MP3 of it sounds much the same: " + juce::String (worst, 1) + " dB apart"); }
    p.setImpulse (fxReverb, fromWav); p.setValue ("fx_rev_start", 0.1f); p.setValue ("fx_rev_end", 0.6f); p.setValue ("fx_rev_rev", 1); p.setValue ("fx_rev_norm", 0); p.setValue ("fx_rev_lg", 6); p.setValue ("fx_rev_pre", 30);
    p.setFilterType (fxFilter, ffShape); p.setValue ("fx_flt_on", 1); { FilterShape f; check (Processor::readFilterShape (mp3, f).wasOk() && f.name == "ht impulse", "a curve is taken from an MP3"); p.setFilterShape (fxFilter, 0, f); FilterShape g; check (Processor::readFilterShape (wav, g).wasOk(), "and from a WAV"); float d = 0; const auto x = f.smoothed (0.2f), y = g.smoothed (0.2f); for (int i = 60; i < 480; ++i) d = juce::jmax (d, std::abs (x.db[(size_t) i] - y.db[(size_t) i])); check (d < 2.5f, "which agree: " + juce::String (d, 2)); check (Processor::readFilterShape (broken, g).failed(), "a broken file is refused"); }
    const auto before = sound (p); juce::MemoryBlock whole; p.getStateInformation (whole);
    { Processor q; q.setRateAndBufferSizeDetails (48000, 256); q.prepareToPlay (48000, 256); q.setStateInformation (whole.getData(), (int) whole.getSize()); check (apart (before, sound (q)) < 3e-3, "a project brings back the response, its cut and the curves: " + juce::String (apart (before, sound (q)), 5)); }
    { Processor q; q.setStateInformation (whole.getData(), (int) whole.getSize()); q.setRateAndBufferSizeDetails (48000, 256); q.prepareToPlay (48000, 256); check (apart (before, sound (q)) < 3e-3, "also when it is loaded before the sample rate is known"); }
    const auto sha = p.unitFiles (fxFilter).shape[0]->db;
    for (auto kind : { Kind::Patch, Kind::FxChainKind }) { Processor q; q.loadTree (p.saveTree (kind), kind); check (q.unitFiles (fxReverb).impulse != nullptr && q.unitFiles (fxReverb).impulse->zones[0].sample != nullptr && q.unitFiles (fxFilter).shape[0]->db == sha && (int) q.value ("fx_rev_type") == rvConvolution, "so does a preset"); }
    // In a unit that holds the effect as a guest, as the preset of one effect, and as a curve of its own
    p.setFx (fxChorus, fxReverb); p.setReverbType (fxChorus, rvConvolution); p.setImpulse (fxChorus, fromMono); { Processor q; q.setFx (fxPhaser, fxReverb); q.loadTree (p.saveTree (Kind::FxUnit, p.fxPresetUnit (fxChorus)), Kind::FxUnit, q.fxPresetUnit (fxPhaser)); check (q.variantOf (fxPhaser) == rvConvolution && q.unitFiles (fxPhaser).impulse != nullptr && q.unitFiles (fxPhaser).impulse->zones[0].name == "ht mono 96k", "a preset of one effect carries its response into any unit"); }
    { PresetBank bank (p); check (bank.save (Kind::FilterShape, "__v14 curve", "User", {}, "2:0").wasOk(), "a curve is saved"); Processor q; PresetBank other (q); PresetInfo mine; for (const auto& i : other.list (Kind::FilterShape)) if (i.name == "__v14 curve") mine = i; check (other.load (Kind::FilterShape, mine, "2:1") && q.unitFiles (fxFilter).shape[1]->db == sha && q.unitFiles (fxFilter).shape[1]->name == "__v14 curve", "and found again, for either slot"); other.remove (Kind::FilterShape, mine); }
    // Undo, and a file that is gone
    p.beginEdit(); p.setImpulse (fxReverb, nullptr); check (p.impulseTrouble (fxReverb).isNotEmpty(), "taken away"); const auto dry = sound (p); bool fine = true; for (int i = 0; i < dry.getNumSamples(); ++i) fine = fine && std::isfinite (dry.getSample (0, i)); check (fine, "without one the synth plays on"); p.undo(); check (p.unitFiles (fxReverb).impulse == fromWav, "Undo brings it back");
    { const int rule = p.prefs->embed.load(); p.prefs->embed = 2; juce::MemoryBlock linked; p.getStateInformation (linked); p.prefs->embed = rule; check (linked.getSize() * 2 < whole.getSize(), "a response can be left out of the project"); const auto away = wav.getSiblingFile ("ht away.wav"); wav.moveFileTo (away); Processor q; q.setRateAndBufferSizeDetails (48000, 256); q.prepareToPlay (48000, 256); q.setStateInformation (linked.getData(), (int) linked.getSize()); check (q.impulseTrouble (fxReverb).startsWith ("Missing: ht impulse"), q.impulseTrouble (fxReverb)); const auto o = sound (q); check (std::isfinite (o.getMagnitude (0, o.getNumSamples())), "a missing file does no harm"); away.moveFileTo (wav); Processor r; r.setStateInformation (linked.getData(), (int) linked.getSize()); check (r.impulseTrouble (fxReverb).isEmpty(), "and is found when it is there"); }
    for (auto f : { wav, mono, mp3, broken, silent }) f.deleteFile();
    // Every built-in preset of the two effects, and the lists that have grown
    juce::StringArray problems; for (auto k : { Kind::FxUnit, Kind::FxChainKind, Kind::FilterShape }) for (int i = 0; i < PresetBank::factoryCount (k); ++i) PresetBank::factoryTree (k, i, {}, &problems); check (problems.isEmpty(), "the built-in presets are sound: " + problems.joinIntoString ("; "));
    for (int id : { (int) fxFilter, (int) fxReverb }) for (const auto& c : fxType (id).controls) if (c.type == FxControl::Choice) for (int i = 0; i < c.items.size(); ++i) check ((int) c.toReal (c.to01 ((float) i)) == i, juce::String (c.id) + " " + c.items[i] + " keeps its place"); const auto& kinds = fxType (fxFilter).controls[flt::type]; check ((int) kinds.toReal (0) == ffLow24 && (int) kinds.toReal (1) == ffHigh24, "automation from before still finds low pass and high pass");
}
// The panels as they are used: the switches, the editor, files dropped on them, and every menu measured
static void testPanels()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); b.look (300);
    // Switches
    e.showTab (0); b.look (200); int seen = 0;
    for (auto* id : { "o1_out", "o2_out", "sub_out", "noise_out", "smp_out" })
    {
        const juce::String title = p.apvts.getParameter (id)->getName (60); auto* s = findIn<RouteSwitch> (e, [&] (RouteSwitch& q) { return q.getTitle() == title; }); check (s != nullptr, juce::String (id) + " has a switch"); if (s == nullptr) continue;
        check (! s->direct() && p.value (id) < 0.5f && s->getWidth() >= 24 && s->getHeight() >= 12, juce::String (id) + " starts with the effects"); seen += s->isShowing() ? 1 : 0;
        const auto off = s->createComponentSnapshot (s->getLocalBounds()); Mouse m { *s }; m.click (s->getLocalBounds().getCentre().toFloat()); b.look (400); check (s->direct() && p.value (id) > 0.5f && s->getTooltip().contains ("straight to the output"), juce::String (id) + " switches with a click and says so");
        const auto on = s->createComponentSnapshot (s->getLocalBounds()); int differ = 0; for (int y = 0; y < on.getHeight(); ++y) for (int x = 0; x < on.getWidth(); ++x) differ += on.getPixelAt (x, y) != off.getPixelAt (x, y) ? 1 : 0; check (differ > on.getWidth() * on.getHeight() / 2, juce::String (id) + " looks different when it is direct");
        p.undo(); b.look (100); check (! s->direct() && p.value (id) < 0.5f, "Undo takes it back"); p.redo(); b.look (100); check (s->direct(), "Redo brings it again"); m.click (s->getLocalBounds().getCentre().toFloat()); b.look (100); check (! s->direct(), "and a second click ends it");
    }
    check (seen >= 4, "the switches are on the main screen, " + juce::String (seen));
    // A file on a card
    const auto wav = madeFile ("ht drop.wav", decaying (0.8, 48000), 48000); const auto wrong = wav.getSiblingFile ("ht drop.txt"), broken = wav.getSiblingFile ("ht drop broken.wav"); wrong.replaceWithText ("x"); broken.replaceWithText ("not a sound");
    e.showTab (1); b.look (200); auto card = [&] (int u) { return findIn<FxCard> (e, [&] (FxCard& c) { return c.unit == u; }); }; auto* rev = card (fxReverb); auto* flt = card (fxFilter);
    check (rev->isInterestedInFileDrag ({ wav.getFullPathName() }) && ! rev->isInterestedInFileDrag ({ wrong.getFullPathName() }) && ! card (fxChorus)->isInterestedInFileDrag ({ wav.getFullPathName() }), "only the right card takes only the right file");
    rev->filesDropped ({ wav.getFullPathName() }, 20, 20); b.look (200); check (p.variantOf (fxReverb) == rvConvolution && p.unitFiles (fxReverb).impulse != nullptr && p.impulseTrouble (fxReverb).isEmpty(), "a sound dropped on the reverb becomes its impulse response");
    juce::String said; auto pressOk = [&] { juce::Timer::callAfterDelay (300, [&said] { if (auto* w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent())) { said = w->getName(); w->exitModalState (0); } }); };
    { const auto was = p.unitFiles (fxReverb).impulse; pressOk(); rev->filesDropped ({ broken.getFullPathName() }, 20, 20); b.look (500); check (said.isNotEmpty(), "a broken file is explained: " + said); check (p.unitFiles (fxReverb).impulse == was, "a broken file changes nothing"); }
    p.undo(); b.look (100); check (p.unitFiles (fxReverb).impulse == nullptr && p.variantOf (fxReverb) == rvClassic, "one Undo takes the drop back"); p.redo(); b.look (100); check (p.unitFiles (fxReverb).impulse != nullptr, "Redo brings it again");
    flt->filesDropped ({ wav.getFullPathName() }, flt->getWidth() - 20, 20); b.look (200); check (p.variantOf (fxFilter) == ffShape && p.unitFiles (fxFilter).shape[1]->name == "ht drop", "on the right half of the filter it becomes shape B, " + p.unitFiles (fxFilter).shape[1]->name + " as type " + juce::String (p.variantOf (fxFilter))); check (p.fxValue (fxFilter, flt::morph) > 0.99f, "and is the one that is heard"); p.undo(); b.look (60); check (p.variantOf (fxFilter) == ffLow24, "in one step"); p.redo(); b.look (60);
    // The editor
    e.openCurveEditor (fxFilter, 0); b.look (500); auto* ed = findIn<CurveEditor> (e); check (ed != nullptr, "the editor opens"); if (ed != nullptr)
    {
        auto& c = ed->drawing(); Mouse m { c }; auto level = [&] (float hz) { return c.shape().at (FilterShape::point (hz)); }; auto of = [&] { return *p.unitFiles (fxFilter).shape[0]; };
        p.setFilterShape (fxFilter, 0, FilterShape()); b.look (100); c.tool = CurveCanvas::draw; m.press (c.toScreen (200, -20)); m.to (c.toScreen (2000, -20)); m.release(); b.look (100); check (std::abs (level (630) + 20) < 1.5f && std::abs (level (6000)) < 1.0f, "a line is drawn where the mouse goes, " + juce::String (level (630), 1) + " dB");
        c.tool = CurveCanvas::lift; const float was = level (6000); m.press (c.toScreen (6000, 0)); m.to (c.toScreen (6000, 10)); m.release(); b.look (60); check (level (6000) > was + 5 && std::abs (level (630) + 20) < 1.5f, "Lift raises what is under the brush, " + juce::String (level (6000), 1));
        c.tool = CurveCanvas::smooth; const float edge = std::abs (level (2080) - level (1920)); m.press (c.toScreen (1900, -5)); for (int i = 0; i < 12; ++i) m.to (c.toScreen (i % 2 ? 1800.0f : 2200.0f, -5)); m.release(); b.look (60); check (std::abs (level (2080) - level (1920)) < edge, "Smooth rounds an edge");
        const auto smooth = of(); p.undo(); p.undo(); p.undo(); b.look (60); check (std::abs (level (630)) < 0.1f, "each stroke is one step of Undo"); p.redo(); p.redo(); p.redo(); b.look (60); check (of().toString() == smooth.toString(), "and of Redo");
        ed->filesDropped ({ wav.getFullPathName() }, 5, 5); b.look (100); check (of().name == "ht drop", "a file dropped on the editor is taken in"); pressOk(); ed->filesDropped ({ broken.getFullPathName() }, 5, 5); b.look (500); check (of().name == "ht drop", "a broken one is not");
        std::vector<Action*> row; std::function<void (juce::Component&)> each = [&] (juce::Component& k) { for (auto* q : k.getChildren()) if (auto* a = dynamic_cast<Action*> (q); a != nullptr && a->isShowing() && a->getY() > c.getBottom() - 4 && a->getRight() <= c.getRight() + 2) row.push_back (a); }; each (*ed);
        std::sort (row.begin(), row.end(), [] (auto* x, auto* y) { return x->getX() < y->getX(); }); check (row.size() > 3, juce::String ((int) row.size()) + " buttons under the curve");
    }
    e.closeOverlay(); b.look (300);
    // Every menu: rows and headings share both edges and one height, and nothing leaves the window
    int menus = 0, rows = 0; juce::StringArray bad;
    auto measure = [&] (juce::ComboBox& q, const juce::String& where)
    {
        q.showPopup(); b.look (350); auto* m = juce::Component::getCurrentlyModalComponent(); if (m == nullptr) return; ++menus; const auto name = where + " " + q.getTitle(); if (! stage->getScreenBounds().contains (m->getScreenBounds())) bad.add (name + " leaves the window");
        std::map<int, int> widths; std::map<int, int> bottoms; for (auto* c : m->getChildren()) { const auto r = c->getBounds(); if (r.isEmpty()) continue; ++rows; if (r.getHeight() != theme::Look::kMenuRow && r.getHeight() != theme::Look::kMenuRow / 2) bad.add (name + " row " + r.toString()); if (widths.count (r.getX()) && widths[r.getX()] != r.getWidth()) bad.add (name + " width " + r.toString()); widths[r.getX()] = r.getWidth(); if (bottoms.count (r.getX()) && bottoms[r.getX()] != r.getY()) bad.add (name + " gap at " + r.toString()); bottoms[r.getX()] = r.getBottom(); }
        q.hidePopup(); if (auto* left = juce::Component::getCurrentlyModalComponent()) left->exitModalState (0); b.look (150);
    };
    for (int tab = 0; tab < 5; ++tab) { e.showTab (tab); b.look (300); std::vector<juce::Component::SafePointer<juce::ComboBox>> all; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) if (k->isVisible()) { if (auto* q = dynamic_cast<juce::ComboBox*> (k)) { if (q->isShowing() && q->isEnabled()) all.push_back (q); } else find (*k); } }; find (*stage); for (auto& q : all) if (q != nullptr) measure (*q, "tab " + juce::String (tab)); }
    check (menus > 30 && bad.isEmpty(), juce::String (menus) + " menus with " + juce::String (rows) + " rows are straight: " + bad.joinIntoString (", ").substring (0, 700));
    for (auto f : { wav, wrong, broken }) f.deleteFile();
}
// Everything new changed while it plays: nothing may ask for memory on the audio thread, or leave it with nonsense
static void testSwaps()
{
    auto arm = [] (Processor& p) { p.initialise (Kind::Patch); p.setValue ("o2_on", 1); p.setValue ("sub_level", 0.4f); p.setValue ("noise_level", 0.2f); p.setValue ("fx_flt_on", 1); p.setValue ("fx_rev_on", 1); p.setFx (fxChorus, fxReverb); p.setValue (p.fxOnId (fxChorus), 1); p.setFx (fxPhaser, fxFilter); p.setValue (p.fxOnId (fxPhaser), 1); };
    const char* ways[] = { "o1_out", "o2_out", "sub_out", "noise_out", "smp_out" }; const auto shapes = FilterShape::builtins(), rooms = samples::impulses();
    auto change = [&] (Processor& p, juce::Random& r)
    {
        const int fu = r.nextBool() ? fxFilter : fxPhaser, ru = r.nextBool() ? fxReverb : fxChorus;
        switch (r.nextInt (7))
        {
            case 0: p.setFilterType (fu, r.nextInt (kNumFilterFx)); break;            case 1: p.setReverbType (ru, r.nextInt (kNumReverbs)); break;
            case 2: p.setReverbType (ru, rvConvolution); p.setImpulse (ru, samples::builtin (rooms[r.nextInt (rooms.size())])); break;
            case 3: p.setFilterType (fu, ffShape); p.setFilterShape (fu, r.nextInt (2), *FilterShape::builtin (shapes[r.nextInt (shapes.size())])); break;
            case 4: p.setValue (ways[r.nextInt (5)], r.nextBool() ? 1.0f : 0.0f); break;            case 5: p.setFxValue (fu, r.nextBool() ? flt::morph : flt::freq, r.nextFloat() * (r.nextBool() ? 1.0f : 8000.0f)); break;
            default: p.setFxValue (ru, r.nextBool() ? rev::start : rev::decay, r.nextFloat() * 0.4f + 0.2f); break;
        }
    };
    {
        Processor p; arm (p); p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); juce::AudioBuffer<float> b (2, 256); int count = 0, worst = 0; juce::Random r (14); bool fine = true;
        for (int i = 0; i < 3000; ++i) { if (i % 6 == 0) change (p, r); juce::MidiBuffer m; if (i % 40 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + i % 24, 0.8f), 3); if (i % 40 == 30) m.addEvent (juce::MidiMessage::allNotesOff (1), 5); { Watch w; p.processBlock (b, m); } worst = juce::jmax (worst, Watch::count()); count += Watch::count(); fine = fine && finite (b) && b.getMagnitude (0, 256) < 8; if (i % 50 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1); }
        check (count == 0, "500 changes, and the audio thread never asks for memory: " + juce::String (count) + " requests"); check (fine, "and stays in range");
    }
    Processor p; arm (p); p.setRateAndBufferSizeDetails (48000, 128); p.prepareToPlay (48000, 128); std::atomic<bool> stop { false }, bad { false }; std::atomic<int> blocks { 0 };
    std::thread audio ([&] { juce::AudioBuffer<float> a (2, 128); int k = 0; while (! stop) { juce::MidiBuffer m; if (++k % 30 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + k % 24, 0.8f), 0); if (k % 30 == 15) m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (a, m); if (! finite (a) || a.getMagnitude (0, 128) > 8) bad = true; ++blocks; } });
    juce::Random r (15); const auto until = juce::Time::getMillisecondCounter() + 4000; int n = 0; while (juce::Time::getMillisecondCounter() < until) { change (p, r); ++n; if (n % 9 == 0) p.undo(); if (n % 40 == 0) { juce::MemoryBlock m; p.getStateInformation (m); p.setStateInformation (m.getData(), (int) m.getSize()); } juce::MessageManager::getInstance()->runDispatchLoopUntil (3); }
    stop = true; audio.join(); check (! bad && blocks > 50, juce::String (n) + " changes from another thread while it plays");
}
static void testVersion14 (const juce::String& only)
{
    const std::pair<const char*, void (*)()> all[] = { { "filters", testFilterTypes }, { "morph", testMorph }, { "shapes", testCurves }, { "reverbs", testReverbTypes }, { "convolution", testConvolution }, { "routes", testRoutes }, { "files", testUnitFiles }, { "swaps", testSwaps }, { "panels", testPanels } };
    for (const auto& [n, f] : all) if (only.isEmpty() || only == n) { std::cout << "Version 14: " << n << std::endl; f(); }
}

// Pictures of every menu there is
static void menuPictures (const juce::File& dir)
{
    dir.createDirectory(); Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); b.look (300); int n = 0;
    auto save = [&] (juce::Rectangle<int> r, const juce::String& name) { png (stage->createComponentSnapshot (r.expanded (10).getIntersection (stage->getLocalBounds()), true, 1.0f), dir.getChildFile (juce::String (n++).paddedLeft ('0', 2) + "-" + name + ".png")); };
    auto open = [&] () -> juce::Component* { return dynamic_cast<juce::Component*> (juce::Component::getCurrentlyModalComponent()); };
    auto combo = [&] (juce::ComboBox* q, const juce::String& name) { if (q == nullptr) { std::cout << "no " << name << std::endl; return; } q->showPopup(); b.look (500); if (auto* m = open()) { save (m->getBounds(), name); } else std::cout << "no menu for " << name << std::endl; q->hidePopup(); juce::PopupMenu::dismissAllActiveMenus(); b.look (300); };
    auto shown = [] (juce::ComboBox& q) { return q.isShowing(); };
    e.showTab (0); b.look (200); for (auto* id : { "Osc 1 Wave", "Filter 1 Type", "Router 1 Source" }) combo (findIn<juce::ComboBox> (e, [&] (juce::ComboBox& q) { return q.isShowing() && q.getTitle() == id; }), juce::String (id).replaceCharacter (' ', '-'));
    combo (findIn<TargetChoice> (e, [&] (TargetChoice& q) { return q.isShowing(); }), "target"); combo (findIn<SampleMenu> (e), "samples"); combo (findIn<ShapeMenu> (e), "lfo-shapes");
    e.showTab (1); b.look (200); for (auto* t : { "Distortion type", "Compressor mode", "Effect in unit A" }) combo (findIn<juce::ComboBox> (e, [&] (juce::ComboBox& q) { return q.isShowing() && q.getTitle() == t; }), juce::String (t).replaceCharacter (' ', '-'));
    for (int u : { (int) fxFilter, (int) fxReverb }) if (auto* card = findIn<FxCard> (e, [&] (FxCard& c) { return c.unit == u; })) { auto boxes = 0; std::function<void (juce::Component&)> each = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* q = dynamic_cast<juce::ComboBox*> (k); q != nullptr && ! q->getTitle().startsWith ("Effect")) combo (q, "card-" + juce::String (u) + "-" + juce::String (boxes++)); each (*k); } }; each (*card); }
    e.showTab (Editor::tabSeq); b.look (300); combo (findIn<PatternMenu> (e, [&] (PatternMenu& q) { return q.isShowing(); }), "patterns"); e.showTab (0); b.look (200);
    auto context = [&] (juce::Component* c, const juce::String& name) { if (c == nullptr) { std::cout << "no " << name << std::endl; return; } Mouse m { *c }; m.keys = juce::ModifierKeys::rightButtonModifier; const auto ev = m.event (c->getLocalBounds().toFloat().getCentre()); c->mouseDown (ev); c->mouseUp (ev); b.look (500); if (auto* q = ContextMenu::open()) { juce::Rectangle<int> r; for (const auto& t : q->texts()) r = r.getUnion (q->itemBounds (t)); save (r.expanded (6), name); if (const auto t = q->texts(); t.size() > 0) for (const auto& w : t) if (w.contains ("Modulate") || w.contains ("Move to")) { q->choose (w); b.look (300); r = {}; for (const auto& k : q->texts()) r = r.getUnion (q->itemBounds (k)); save (r.expanded (6), name + "-sub"); break; } } else std::cout << "no context for " << name << std::endl; ContextMenu::dismiss(); b.look (300); };
    context (findIn<Knob> (e, [] (Knob& k) { return k.id == "f1_cutoff"; }), "knob"); context (findIn<BendReadout> (e), "bend"); context (findIn<Knob> (e, [] (Knob& k) { return k.id == "macro1"; }), "macro");
    e.openLfoEditor (0); b.look (400); png (stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f), dir.getChildFile ("80-lfo-editor.png")); if (auto* a = findIn<Action> (e, [] (Action& q) { return q.isShowing() && q.getButtonText().startsWith ("Assign"); })) { a->onClick(); b.look (500); if (auto* m = open()) save (m->getBounds(), "assign"); juce::PopupMenu::dismissAllActiveMenus(); b.look (200); } e.closeOverlay(); b.look (300);
    e.openBrowser (Kind::Patch); b.look (500); png (stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f), dir.getChildFile ("81-browser.png")); e.closeOverlay(); b.look (300); juce::ignoreUnused (p, shown);
}
static void screens14 (const juce::File& dir)
{
    dir.createDirectory(); Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0); auto shot = [&] (const char* n) { png (stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f), dir.getChildFile (juce::String (n) + ".png")); }; b.look (300);
    p.setValue ("o1_out", 1); p.setValue ("sub_out", 1); p.setValue ("sub_level", 0.5f); p.setValue ("noise_level", 0.2f); p.setValue ("o2_on", 1); useBuiltin (*[&] { static std::unique_ptr<Ui> u; u = std::make_unique<Ui> (p); return u.get(); }(), "Choir"); b.on (57); b.both (30); shot ("1-main");
    e.showTab (1); int unit = 0; for (int t : { (int) ffCombPlus, (int) ffVowel, (int) ffMorph, (int) ffBands, (int) ffShape }) { const int u = kDefaultFxOrder[(size_t) unit++]; p.setFx (u, fxFilter); p.setFilterType (u, t); p.setFxValue (u, flt::res, 0.45f); p.setFxValue (u, flt::morph, 0.4f); if (t == ffBands) for (int k = 0; k < 8; ++k) p.setFxValue (u, flt::band1 + k, k % 2 ? 12.0f : -8.0f); p.setValue (p.fxOnId (u), 1); }
    for (int t : { (int) rvRoom, (int) rvShimmer, (int) rvBloom, (int) rvConvolution, (int) rvSpring }) { const int u = kDefaultFxOrder[(size_t) unit++]; p.setFx (u, fxReverb); p.setReverbType (u, t); p.setValue (p.fxOnId (u), 1); } b.both (60); shot ("2-cards");
    for (int u : { (int) kDefaultFxOrder[3], (int) kDefaultFxOrder[6], (int) kDefaultFxOrder[8] }) if (auto* card = findIn<FxCard> (e, [&] (FxCard& c) { return c.unit == u; })) if (auto* q = findIn<Action> (*card, [] (Action& a) { return a.getButtonText() == "EQ" || a.getButtonText() == "Bands"; })) q->onClick(); p.setReverbType (kDefaultFxOrder[5], rvClassic); p.setReverbType (kDefaultFxOrder[9], rvHall); p.setFilterType (kDefaultFxOrder[0], ffLow24); p.setFilterType (kDefaultFxOrder[1], ffAllPass); b.both (60); shot ("3-pages");
    e.openCurveEditor (kDefaultFxOrder[4], 0); b.look (500); shot ("4-curve"); e.closeOverlay(); b.look (300); e.openSettings(); b.look (600); { auto& d = juce::Desktop::getInstance(); for (int i = 0; i < d.getNumComponents(); ++i) if (auto* w = dynamic_cast<SettingsWindow*> (d.getComponent (i))) { png (w->createComponentSnapshot (w->getLocalBounds()), dir.getChildFile ("5-options.png")); int k = 0; std::function<void (juce::Component&)> each = [&] (juce::Component& c) { for (auto* q : c.getChildren()) { if (auto* box = dynamic_cast<juce::ComboBox*> (q); box != nullptr && box->isShowing() && k++ == 0) { box->showPopup(); b.look (400); png (w->createComponentSnapshot (w->getLocalBounds()), dir.getChildFile ("5-options-menu.png")); box->hidePopup(); b.look (200); } else each (*q); } }; each (*w); } } b.look (200); e.showTab (0); e.openSampleEditor(); b.look (500); shot ("6-sample-editor"); e.closeOverlay(); b.look (300); e.openTableEditor (0); b.look (500); shot ("7-table-editor"); e.closeOverlay(); b.look (300);
}
