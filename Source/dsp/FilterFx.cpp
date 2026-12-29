#include "FilterFx.h"

namespace ht
{
namespace
{
    constexpr float kPi = juce::MathConstants<float>::pi;

    // A state-variable filter whose output is any mix of its input, its band pass and its low pass. Every classic response is one such mix,
    // so gliding from mix to mix glides from filter to filter.
    struct Mix { float in = 1, band = 0, low = 0; };
    struct Coeffs { float g = 0, k = 2, a1 = 1, a2 = 0, a3 = 0; void set (float hz, float damping, float sr) noexcept { g = std::tan (kPi * juce::jlimit (10.0f, sr * 0.47f, hz) / sr); k = damping; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; } };
    struct Svf
    {
        float s1 = 0, s2 = 0;
        float run (float x, const Coeffs& c, const Mix& m) noexcept
        {
            const float v3 = x - s2, v1 = c.a1 * s1 + c.a2 * v3, v2 = s2 + c.a2 * s1 + c.a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
            return m.in * x + m.band * v1 + m.low * v2;
        }
    };
    std::complex<float> gain (const Coeffs& c, const Mix& m, float hz, float sr)
    {
        const std::complex<float> s (0, std::tan (kPi * juce::jmin (hz, sr * 0.499f) / sr) / c.g), d = s * s + c.k * s + 1.0f;
        return m.in + (m.band * s + m.low) / d;
    }
    float damping (float res) noexcept { return 2.0f - 1.93f * res; }
    Mix mixFor (int stop, float k, float res) noexcept
    {
        switch (stop)
        {
            case msLow:     return { 0, 0, 1 };
            case msBand:    return { 0, k * (1 + 2 * res), 0 };            // a narrow band is given some of its loudness back
            case msHigh:    return { 1, -k, -1 };
            case msNotch:   return { 1, -k, 0 };
            case msPeak:    return { 1, -k, -2 };
            case msAllPass: return { 1, -2 * k, 0 };
            default:        return { 1, 0, 0 };
        }
    }
    Mix blend (const Mix& a, const Mix& b, float t) noexcept { return { a.in + t * (b.in - a.in), a.band + t * (b.band - a.band), a.low + t * (b.low - a.low) }; }
    Mix bell (float db, float& k) noexcept { const float A = std::pow (10.0f, db / 40); k /= A; return { 1, k * (A * A - 1), 0 }; }

    // The stages of every type that is made of state-variable filters in a row
    struct Chain { int n = 0; Coeffs c[8]; Mix m[8]; void add (float hz, float k, const Mix& x, float sr) noexcept { c[n].set (hz, k, sr); m[n++] = x; } };
    float bandCentre (float freq, int b) noexcept { return freq * std::exp2 (((float) b - 3.5f) * 1.15f); }
    bool chainFor (int type, const float* c, float sr, Chain& out) noexcept
    {
        const float hz = c[flt::freq], res = c[flt::res], k = damping (res); out.n = 0;
        auto steep = [&] (int stop) { static constexpr float q[] = { 0.5098f, 0.6013f, 0.9f }; for (float v : q) out.add (hz, 1 / v, mixFor (stop, 1 / v, 0), sr); const float last = juce::jmap (std::sqrt (res), 1 / 2.5629f, 0.07f); out.add (hz, last, mixFor (stop, last, 0), sr); };
        switch (type)
        {
            case ffLow12:   out.add (hz, k, mixFor (msLow, k, res), sr); return true;
            case ffHigh12:  out.add (hz, k, mixFor (msHigh, k, res), sr); return true;
            case ffLow48:   steep (msLow); return true;
            case ffHigh48:  steep (msHigh); return true;
            case ffBand12:  out.add (hz, k, mixFor (msBand, k, res), sr); return true;
            case ffBand24:  for (int i = 0; i < 2; ++i) out.add (hz, k, mixFor (msBand, k, res), sr); return true;
            case ffNotch:   out.add (hz, k, mixFor (msNotch, k, res), sr); return true;
            case ffPeak:    out.add (hz, k, mixFor (msPeak, k, res), sr); return true;
            case ffAllPass: for (int i = 0; i < 8; ++i) out.add (hz, k, mixFor (msAllPass, k, res), sr); return true;
            case ffMorph:
            {
                const float at = juce::jlimit (0.0f, 3.0f, 3 * c[flt::morph]); const int i = juce::jmin (2, (int) at); const float t = at - (float) i; const int a = (int) c[flt::stop1 + i], b = (int) c[flt::stop1 + i + 1];
                out.add (hz, k, blend (mixFor (a, k, res), mixFor (b, k, res), t), sr);
                if (c[flt::slope] > 0.5f) out.add (hz, 1.414f, blend (mixFor (a, 1.414f, 0), mixFor (b, 1.414f, 0), t), sr);
                return true;
            }
            case ffBands:
                for (int b = 0; b < 8; ++b)
                {
                    const float f = bandCentre (hz, b), room = juce::jlimit (0.0f, 1.0f, 2 * std::log2 (sr * 0.46f / f)); float width = 1 / (0.75f * std::pow (16.0f, res)); const auto m = bell (juce::jlimit (-36.0f, 36.0f, c[flt::band1 + b] * c[flt::depth]) * room, width);
                    out.add (f, width, m, sr);
                }
                return true;
            default: return false;
        }
    }

    // --- Comb
    struct Comb { float seconds, back, damp, level; };
    Comb combFor (int type, const float* c) noexcept
    {
        const float hz = juce::jmax (20.0f, c[flt::freq]), back = 0.35f + 0.64f * std::pow (c[flt::res], 0.6f);
        return { (type == ffCombMinus ? 0.5f : 1.0f) / hz, type == ffCombMinus ? -back : back, std::pow (c[flt::smooth], 1.5f) * 0.92f, std::pow (1 - back * back, 0.35f) };
    }
    // --- Vowel: the resonances of a tenor's A, E, I, O, U, from Csound's formant tables
    struct Vowel { float hz[4], level[4], width[4]; };
    constexpr Vowel vowels[5] = {
        { { 650, 1080, 2650, 2900 }, { 0, -6, -7, -8 },    { 80, 90, 120, 130 } },
        { { 400, 1700, 2600, 3200 }, { 0, -14, -12, -14 }, { 70, 80, 100, 120 } },
        { { 290, 1870, 2800, 3250 }, { 0, -15, -18, -20 }, { 40, 90, 100, 120 } },
        { { 400, 800, 2600, 2800 },  { 0, -10, -12, -12 }, { 70, 80, 100, 130 } },
        { { 350, 600, 2700, 2900 },  { 0, -20, -17, -14 }, { 40, 60, 100, 120 } } };
    void vowelFor (const float* c, float sr, Coeffs* co, Mix* m) noexcept
    {
        const float at = juce::jlimit (0.0f, 4.0f, 4 * c[flt::morph]); const int i = juce::jmin (3, (int) at); const float t = at - (float) i, size = juce::jlimit (0.3f, 4.0f, c[flt::freq] / 1000);
        for (int f = 0; f < 4; ++f)
        {
            const auto &a = vowels[i], &b = vowels[i + 1]; const float hz = a.hz[f] * std::pow (b.hz[f] / a.hz[f], t), width = (a.width[f] + t * (b.width[f] - a.width[f])) * 3.2f * std::pow (0.12f, c[flt::res]), k = width / hz;
            co[f].set (hz * size, k, sr); m[f] = { 0, k * std::pow (10.0f, (a.level[f] + t * (b.level[f] - a.level[f])) * 0.6f / 20) * (1.9f + 1.4f * c[flt::res]), 0 };
        }
    }

    // --- Shape: a curve of 512 points becomes a filter without delay. Its phase follows from its curve (minimum phase), which a detour
    // through the logarithm of the spectrum gives. Doing so while sound runs takes three transforms, one step for each chunk of sound.
    constexpr int kTaps = 4096, kSize = 2 * kTaps;
    struct ShapeSettings
    {
        float ratio = 1, depth = 1, smooth = 0, res = 0, morph = 0; const ShapeAsset* from = nullptr;
        bool near_ (const ShapeSettings& o) const noexcept { return from == o.from && std::abs (std::log2 (ratio / o.ratio)) < 0.0015f && std::abs (depth - o.depth) < 0.003f && std::abs (smooth - o.smooth) < 0.002f && std::abs (res - o.res) < 0.002f && std::abs (morph - o.morph) < 0.002f; }
    };
    ShapeSettings settingsFor (const float* c, const ShapeAsset* a) noexcept { return { juce::jlimit (0.02f, 20.0f, c[flt::freq] / 1000), c[flt::depth], c[flt::smooth], c[flt::res], c[flt::morph], a }; }
    // Weight of ripple number n of the curve (n of them from 0 Hz to twice kTaps bins): Smooth fades out the fine ones, Reso lifts them
    float ripple (float n, float smooth, float res, float sr) noexcept
    {
        const float t = n * 48000 / sr, reach = 4096.0f * std::exp2 (-9.5f * smooth);
        return std::exp (-0.5f * juce::square (t / reach) * (smooth > 0.002f ? 1.0f : 0.0f)) * (1 + 1.6f * res * (1 - std::exp (-juce::square (t / 30))));
    }
    struct ShapeMaker
    {
        std::vector<float> curve, re, im, cep, h, work, place; float sr = 44100; int step = 0; ShapeSettings goal;
        void prepare (float r)
        {
            sr = r; RealFft::of (kSize); for (auto* v : { &curve, &re, &im, &place }) v->assign ((size_t) kTaps + 1, 0.0f); cep.assign ((size_t) kSize, 0.0f); h.assign ((size_t) kSize, 0.0f); work.assign ((size_t) 2 * kSize + 8, 0.0f); step = 0;
            for (int k = 0; k <= kTaps; ++k) place[(size_t) k] = FilterShape::point (juce::jmax (1.0f, (float) k * sr / (float) kSize));
        }
        static constexpr int kSteps = 9;
        void begin (const ShapeSettings& s) noexcept { goal = s; step = 1; }
        bool advance (Kernel& to) noexcept                     // one step; true when the filter is complete
        {
            const auto& fft = RealFft::of (kSize); const auto z = (size_t) kTaps + 1;
            switch (step++)
            {
                case 1:
                {
                    const float shift = FilterShape::point (20.0f * goal.ratio), t = goal.morph; const auto& a = *goal.from->a; const auto& b = *goal.from->b;
                    for (size_t k = 0; k < z; ++k) { const float p = place[k] - shift, x = a.at (p); curve[k] = x + t * (b.at (p) - x); }
                    break;
                }
                case 2:
                    std::fill (im.begin(), im.end(), 0.0f); fft.inverse (curve.data(), im.data(), cep.data(), work.data()); break;
                case 3:
                {
                    const float g = goal.depth * 0.1151293f;             // decibels to the natural logarithm of an amplitude
                    cep[0] *= g; for (int n = 1; n < kTaps; ++n) { cep[(size_t) n] *= 2 * g * ripple ((float) n, goal.smooth, goal.res, sr); cep[(size_t) (kSize - n)] = 0; } cep[(size_t) kTaps] *= g * ripple ((float) kTaps, goal.smooth, goal.res, sr);
                    break;
                }
                case 4: fft.forward (cep.data(), re.data(), im.data(), work.data()); break;
                case 5: turn (0, z / 2); break;
                case 6: turn (z / 2, z); break;
                case 7:
                    fft.inverse (re.data(), im.data(), h.data(), work.data());
                    for (int n = kTaps / 2; n < kTaps; ++n) h[(size_t) n] *= 0.5f + 0.5f * std::cos (kPi * (float) (n - kTaps / 2) / (float) (kTaps / 2));
                    to.setHead (h.data(), kTaps); break;
                case 8: for (int p = 0; p < to.parts[0]; ++p) to.setPart (0, p, h.data(), kTaps, work.data()); break;
                case 9: for (int p = 0; p < to.parts[1]; ++p) to.setPart (1, p, h.data(), kTaps, work.data()); step = 0; return true;
                default: step = 0; break;
            }
            return false;
        }
        void turn (size_t from, size_t to) noexcept { for (size_t k = from; k < to; ++k) { const float a = std::exp (juce::jmin (4.2f, re[k])), p = im[k]; re[k] = a * std::cos (p); im[k] = a * std::sin (p); } }
    };
}

struct FilterFx::Impl
{
    struct Lane
    {
        int type = 0; Filter plain; Svf svf[2][8]; Chain now; bool started = false; DelayLine line[2]; float length = 0, damp[2] = {}, dc[2] = {};
        void reset() { plain.reset(); for (auto& c : svf) for (auto& s : c) s = {}; started = false; for (auto& d : line) d.clear(); length = 0; damp[0] = damp[1] = dc[0] = dc[1] = 0; }
    } lane[2];
    int live = 0; float fade = 1, sr = 44100; bool fresh = true;
    std::shared_ptr<const ShapeAsset> asset;
    ShapeMaker maker; Kernel kernel[3]; int ready = -1, building = -1; ShapeSettings made; Convolver conv[2];

    void shape (float* l, float* r, int n, const float* c) noexcept
    {
        if (asset == nullptr) return;
        const auto want = settingsFor (c, asset.get());
        if (building < 0 && (ready < 0 || ! want.near_ (made)))
            for (int i = 0; i < 3 && building < 0; ++i) if (i != ready && ! conv[0].uses (&kernel[i]) && ! conv[1].uses (&kernel[i])) { building = i; maker.begin (want); }
        if (building >= 0) do { if (maker.advance (kernel[building])) { ready = building; made = maker.goal; building = -1; } } while (ready < 0 && building >= 0);       // the first one at once
        float late[kFxChunk]; float* ch[2] = { l, r }; float in[kFxChunk];
        for (int k = 0; k < 2; ++k) { std::copy (ch[k], ch[k] + n, in); conv[k].process (in, ch[k], late, n, &kernel[ready], kTaps * 2); }
    }
    void run (Lane& v, float* l, float* r, int n, const float* c) noexcept
    {
        float* ch[2] = { l, r };
        switch (v.type)
        {
            case ffLow24: case ffHigh24: case ffLadder:
                v.plain.set (c[flt::freq], c[flt::res], sr);
                for (int k = 0; k < 2; ++k) for (int i = 0; i < n; ++i) ch[k][i] = v.plain.process (k, v.type == ffLadder ? 6 : v.type == ffHigh24 ? 3 : 1, ch[k][i]);
                return;
            case ffCombPlus: case ffCombMinus:
            {
                const auto q = combFor (v.type, c); const float goal = juce::jlimit (3.0f, sr * 0.052f, q.seconds * sr); if (v.length <= 0) v.length = goal;
                const float glide = 1 - std::exp (-1 / (0.004f * sr)), start = v.length;
                for (int k = 0; k < 2; ++k)
                {
                    v.length = start; auto& d = v.line[k];
                    for (int i = 0; i < n; ++i)
                    {
                        v.length += glide * (goal - v.length); const float at = juce::jmax (1.0f, v.length - 1); const int whole = (int) at; const float t = at - (float) whole;
                        auto tap = [&d] (int j) { return d.data[(size_t) ((d.pos - 1 - j) & d.mask)]; };
                        const float a = tap (whole - 1), b = tap (whole), e = tap (whole + 1), f = tap (whole + 2);              // cubic, so that high notes ring as long as low ones
                        const float y = b + 0.5f * t * (e - a + t * (2 * a - 5 * b + 4 * e - f + t * (3 * (b - e) + f - a)));
                        v.damp[k] += (1 - q.damp) * (y - v.damp[k]); v.dc[k] += 0.0008f * (v.damp[k] - v.dc[k]);
                        const float x = ch[k][i], out = x + q.back * (v.damp[k] - v.dc[k]); d.push (out); ch[k][i] = out * q.level;
                    }
                }
                return;
            }
            case ffVowel:
            {
                Coeffs co[4]; Mix m[4]; vowelFor (c, sr, co, m);
                for (int k = 0; k < 2; ++k) for (int i = 0; i < n; ++i) { const float x = ch[k][i]; float y = 0.03f * x; for (int f = 0; f < 4; ++f) y += v.svf[k][f].run (x, co[f], m[f]); ch[k][i] = y; }
                return;
            }
            case ffShape: shape (l, r, n, c); return;
            default: break;
        }
        Chain to; if (! chainFor (v.type, c, sr, to)) return;
        if (! v.started || v.now.n != to.n) { for (int s = v.started ? v.now.n : 0; s < to.n; ++s) v.now.m[s] = v.type == ffMorph && v.started ? Mix() : to.m[s]; v.now.n = juce::jmax (v.started ? v.now.n : 0, to.n); v.started = true; }
        const float glide = v.type == ffMorph ? 1 - std::exp (-(float) n / (0.012f * sr)) : 1.0f;            // another stop is glided to as well
        for (int s = 0; s < v.now.n; ++s)
        {
            const auto from = v.now.m[s]; const auto goal = s < to.n ? to.m[s] : Mix(); v.now.m[s] = blend (from, goal, glide); if (s < to.n) v.now.c[s] = to.c[s];
            const auto step = blend ({ 0, 0, 0 }, { v.now.m[s].in - from.in, v.now.m[s].band - from.band, v.now.m[s].low - from.low }, 1.0f / (float) n);
            for (int k = 0; k < 2; ++k) { auto m = from; auto& f = v.svf[k][s]; for (int i = 0; i < n; ++i) { m.in += step.in; m.band += step.band; m.low += step.low; ch[k][i] = f.run (ch[k][i], v.now.c[s], m); } }
        }
    }
};

FilterFx::FilterFx() : FxUnit (fxFilter), impl (std::make_unique<Impl>()) {}
FilterFx::~FilterFx() = default;
void FilterFx::prepare (float r)
{
    auto& m = *impl; m.sr = r; for (auto& v : m.lane) for (auto& d : v.line) d.prepare ((int) (r * 0.055f)); m.maker.prepare (r); for (auto& k : m.kernel) k.reserve (kTaps); for (auto& c : m.conv) c.prepare (kTaps); reset();
}
void FilterFx::reset() { auto& m = *impl; for (auto& v : m.lane) v.reset(); m.fade = 1; m.fresh = true; m.ready = m.building = -1; m.maker.step = 0; for (auto& c : m.conv) c.reset(); }
void FilterFx::take (FxAsset::Ptr a) { impl->asset = std::static_pointer_cast<const ShapeAsset> (a); if (impl->building >= 0) { impl->building = -1; impl->maker.step = 0; } }

void FilterFx::process (float* l, float* r, int n, const float* c, double, int)
{
    auto& m = *impl; const int type = (int) c[flt::type]; const float mix = c[flt::mix];
    if (m.fresh) { m.lane[m.live].type = type; m.fresh = false; }
    else if (type != m.lane[m.live].type && m.fade >= 1)
    {
        const bool shape = type == ffShape; m.live ^= 1; m.lane[m.live].reset(); m.lane[m.live].type = type; m.fade = 0;
        if (shape) { for (auto& k : m.conv) k.reset(); if (m.building >= 0) { m.building = -1; m.maker.step = 0; } }
    }
    float wl[kFxChunk], wr[kFxChunk]; std::copy (l, l + n, wl); std::copy (r, r + n, wr); m.run (m.lane[m.live], wl, wr, n, c);
    if (m.fade < 1)
    {
        float ol[kFxChunk], or_[kFxChunk]; std::copy (l, l + n, ol); std::copy (r, r + n, or_); m.run (m.lane[m.live ^ 1], ol, or_, n, c);
        const float step = 1 / (0.012f * m.sr); for (int i = 0; i < n; ++i) { m.fade = juce::jmin (1.0f, m.fade + step); wl[i] = ol[i] + m.fade * (wl[i] - ol[i]); wr[i] = or_[i] + m.fade * (wr[i] - or_[i]); }
    }
    for (int i = 0; i < n; ++i) { l[i] += mix * (wl[i] - l[i]); r[i] += mix * (wr[i] - r[i]); }
}

std::vector<float> FilterFx::shapeResponse (const float* c, const FilterShape::Ptr& a, const FilterShape::Ptr& b)
{
    static ShapeMaker maker = [] { ShapeMaker m; m.prepare (48000); return m; }(); static Kernel none;
    std::vector<float> out ((size_t) FilterShape::kPoints, 0.0f); if (a == nullptr || b == nullptr) return out;
    ShapeAsset both; both.a = a; both.b = b; maker.begin (settingsFor (c, &both)); while (maker.step >= 1 && maker.step <= 4) maker.advance (none);
    for (int i = 0; i < FilterShape::kPoints; ++i) { const float k = FilterShape::hz ((float) i) * (float) kSize / 48000; const int j = juce::jmin (kTaps - 1, (int) k); const float t = k - (float) j; out[(size_t) i] = juce::jlimit (-120.0f, 36.0f, (maker.re[(size_t) j] + t * (maker.re[(size_t) j + 1] - maker.re[(size_t) j])) / 0.1151293f); }
    maker.step = 0; return out;
}
float FilterFx::bandHz (const float* c, int band) { return bandCentre (c[flt::freq], band); }
float FilterFx::response (const float* c, const FilterShape* a, const FilterShape* b, float hz, float sr)
{
    const int type = (int) c[flt::type];
    switch (type)
    {
        case ffLow24: case ffHigh24:
        {
            Coeffs one, two; one.set (c[flt::freq], damping (c[flt::res]), sr); two.set (c[flt::freq], 1.414f, sr); const int stop = type == ffLow24 ? msLow : msHigh;
            return std::abs (gain (one, mixFor (stop, one.k, 0), hz, sr) * gain (two, mixFor (stop, two.k, 0), hz, sr));
        }
        case ffLadder:
        {
            const float g = std::tan (kPi * juce::jlimit (16.0f, sr * 0.47f, c[flt::freq]) / sr), back = c[flt::res] * 3.9f; const std::complex<float> s (0, std::tan (kPi * juce::jmin (hz, sr * 0.499f) / sr) / g), pole = 1.0f / (1.0f + s), all = pole * pole * pole * pole;
            return std::abs ((1 + 0.45f * back) * all / (1.0f + back * all));
        }
        case ffCombPlus: case ffCombMinus:
        {
            const auto q = combFor (type, c); const float w = 2 * kPi * hz; const auto z = std::polar (1.0f, -w / sr); const auto loop = q.back * (1 - q.damp) / (1.0f - q.damp * z) * std::polar (1.0f, -w * q.seconds);
            return std::abs (q.level / (1.0f - loop));
        }
        case ffVowel: { Coeffs co[4]; Mix m[4]; vowelFor (c, sr, co, m); std::complex<float> sum (0.03f, 0); for (int f = 0; f < 4; ++f) sum += gain (co[f], m[f], hz, sr); return std::abs (sum); }
        case ffShape:
        {
            if (a == nullptr || b == nullptr) return 1;
            const float p = FilterShape::point (hz) - FilterShape::point (20.0f * juce::jlimit (0.02f, 20.0f, c[flt::freq] / 1000)), x = a->at (p);
            return std::pow (10.0f, c[flt::depth] * (x + c[flt::morph] * (b->at (p) - x)) / 20);                       // before Smooth and Reso: see the drawing on the screen, which adds them
        }
        default: { Chain s; if (! chainFor (type, c, sr, s)) return 1; std::complex<float> all (1, 0); for (int i = 0; i < s.n; ++i) all *= gain (s.c[i], s.m[i], hz, sr); return std::abs (all); }
    }
}
} // namespace ht
