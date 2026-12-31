#include "ParamEq.h"

namespace ht
{
const EqTypeInfo& eqTypeInfo (int type)
{
    static const EqTypeInfo info[kNumEqTypes] =
    {
        { "Bell",       "Lifts or cuts around the frequency. A steeper slope gives it a flat top and hard edges.", true, true, { 12, 24, 48, 96 } },
        { "Low shelf",  "Lifts or cuts everything below the frequency.", true, true, { 6, 12, 24, 48 } },
        { "High shelf", "Lifts or cuts everything above the frequency.", true, true, { 6, 12, 24, 48 } },
        { "High pass",  "Takes away what is below the frequency. Q adds a peak at the edge.", false, true, { 6, 12, 18, 24, 36, 48, 72, 96 } },
        { "Low pass",   "Takes away what is above the frequency. Q adds a peak at the edge.", false, true, { 6, 12, 18, 24, 36, 48, 72, 96 } },
        { "Notch",      "Removes the frequency itself. Q makes the gap narrower.", false, true, {} },
        { "Band pass",  "Keeps only what is around the frequency.", false, true, { 6, 12, 24, 48 } },
        { "Tilt",       "Tips the whole sound around the frequency: brighter up, darker down.", true, false, {} },
    };
    return info[juce::jlimit (0, kNumEqTypes - 1, type)];
}

// ------------------------------------------------------------------- Setup
void EqSetup::tidy()
{
    for (auto& b : band)
    {
        b.type = juce::jlimit (0, kNumEqTypes - 1, b.type); b.place = juce::jlimit (0, kNumEqPlaces - 1, b.place);
        b.threshold = juce::jlimit (-80.0f, 0.0f, b.threshold); b.attack = juce::jlimit (0.1f, 500.0f, b.attack); b.release = juce::jlimit (5.0f, 3000.0f, b.release);
        int best = 12, d = 1000; for (int s : eqTypeInfo (b.type).slopes) if (std::abs (s - b.slope) < d) { d = std::abs (s - b.slope); best = s; }      // the nearest one this type has
        b.slope = best;
    }
}
juce::String EqSetup::toString() const
{
    juce::StringArray all;
    for (int i = 0; i < kEqBands; ++i)
        if (const auto& b = band[(size_t) i]; b.used)
            all.add (juce::StringArray { juce::String (i + 1), juce::String (b.type), juce::String (b.slope), juce::String (b.place), b.on ? "1" : "0", b.automatic ? "1" : "0", juce::String (b.threshold, 2), juce::String (b.attack, 2), juce::String (b.release, 2) }.joinIntoString (","));
    return all.joinIntoString (";");
}
EqSetup EqSetup::fromString (const juce::String& s)
{
    EqSetup e;
    for (const auto& text : juce::StringArray::fromTokens (s, ";", {}))
    {
        const auto v = juce::StringArray::fromTokens (text, ",", {}); const int i = v[0].getIntValue() - 1; if (i < 0 || i >= kEqBands) continue;
        auto& b = e.band[(size_t) i]; b.used = true; auto has = [&v] (int k) { return k < v.size() && v[k].isNotEmpty(); };
        if (has (1)) b.type = v[1].getIntValue();
        if (has (2)) b.slope = v[2].getIntValue();
        if (has (3)) b.place = v[3].getIntValue();
        if (has (4)) b.on = v[4].getIntValue() != 0;
        if (has (5)) b.automatic = v[5].getIntValue() != 0;
        if (has (6)) b.threshold = v[6].getFloatValue();
        if (has (7)) b.attack = v[7].getFloatValue();
        if (has (8)) b.release = v[8].getFloatValue();
    }
    e.tidy(); return e;
}

// ------------------------------------------------------------------ Design
// Each section starts as an analog one, H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), with s = 1 at the band's frequency.
// The poles go over exactly. The zeros are then chosen so that the level is right in three places: at 0 Hz, at half the sample
// rate and at the frequency itself (after M. Vicanek, Matched Second Order Digital Filters). The usual bilinear transform would
// instead squeeze everything above half the sample rate in below it, and pinch a wide bell at 12 kHz into a narrow one.
namespace
{
constexpr double kPi = juce::MathConstants<double>::pi;
struct Analog
{
    double n2, n1, n0, d2, d1, d0;
    double power (double u) const { const double a = n0 - n2 * u * u, b = n1 * u, c = d0 - d2 * u * u, d = d1 * u; return (a * a + b * b) / juce::jmax (1.0e-30, c * c + d * d); }
};
EqSection digital (const Analog& h, double w0, double matched = 0)          // matched: another frequency to be right at, in place of w0
{
    EqSection q; const double top = h.power (kPi / w0), bottom = h.power (0);
    const double wm = juce::jmin (matched > 0 ? matched : w0, 0.92 * kPi), s = std::sin (wm / 2), f1 = s * s, f0 = 1 - f1, f2 = 4 * f0 * f1;
    if (h.d2 <= 0)                                         // first order: all three levels fix it completely
    {
        const double t = f1 / f0, mid = h.power (wm / w0), c = std::sqrt (juce::jmax (1.0e-12, (bottom - mid) / (t * (mid - top)))), x = std::sqrt (bottom), y = std::sqrt (top) * c;
        q.b0 = (x + y) / (1 + c); q.b1 = (x - y) / (1 + c); q.a1 = (1 - c) / (1 + c); return q;
    }
    const double wp = w0 * std::sqrt (h.d0 / h.d2), z = h.d1 / (2 * std::sqrt (h.d0 * h.d2)), decay = std::exp (-z * wp);
    q.a1 = z <= 1 ? -2 * decay * std::cos (juce::jmin (kPi, std::sqrt (1 - z * z) * wp)) : -(std::exp (-(z - std::sqrt (z * z - 1)) * wp) + std::exp (-(z + std::sqrt (z * z - 1)) * wp)); q.a2 = decay * decay;
    const double a0 = juce::square (1 + q.a1 + q.a2), a1 = juce::square (1 - q.a1 + q.a2), a2 = -4 * q.a2, want = h.power (wm / w0) * (a0 * f0 + a1 * f1 + a2 * f2);
    if (h.n1 <= 0 && h.n0 <= 0) { q.b0 = q.b2 = std::sqrt (want) / (4 * f1); q.b1 = -2 * q.b0; return q; }                             // high pass: both zeros at 0 Hz
    if (h.n1 <= 0 && h.n2 > 0) { const double c = std::cos (juce::jmin (w0, 0.999 * kPi)); q.b0 = q.b2 = (1 + q.a1 + q.a2) / (2 - 2 * c); q.b1 = -2 * c * q.b0; return q; }     // notch: both on the frequency itself
    const double b0 = a0 * bottom, b1 = a1 * top, b2 = (want - b0 * f0 - b1 * f1) / f2, r0 = std::sqrt (b0), r1 = std::sqrt (b1), w = 0.5 * (r0 + r1);
    q.b0 = 0.5 * (w + std::sqrt (juce::jmax (0.0, w * w + b2))); q.b1 = 0.5 * (r0 - r1); q.b2 = q.b0 > 1.0e-12 ? -b2 / (4 * q.b0) : 0.0;
    if (matched > 0 && (w * w + b2 < 0 || std::abs (q.b2) >= 0.9999 * q.b0 || std::abs (q.b1) >= 0.9999 * (q.b0 + q.b2))) return digital (h, w0);         // there is no such filter that could also be turned around
    return q;
}
// The damping of pair k of a Butterworth filter of this order; q sharpens the last pair, 0.707 leaves it alone
double damping (int order, int k, double q)
{
    const int pairs = order / 2; const double c = std::cos (kPi * (order % 2 ? (double) (k + 1) / order : (2.0 * k + 1) / (2.0 * order))); return k == pairs - 1 ? c * juce::MathConstants<double>::sqrt2 * 0.5 / q : c;
}
// The exact opposite of a section: what one lifts the other cuts, and the same goes for the phase
EqSection opposite (const EqSection& s, double gain = 1) { const double k = gain / s.b0; return { k, k * s.a1, k * s.a2, s.b1 / s.b0, s.b2 / s.b0 }; }
// A shelf of any order. Halfway between its two levels (in dB) at the frequency. Only one kind is designed, a low shelf that
// lifts, because its poles lie lowest. A low shelf that cuts is its opposite, and a high shelf is the same with everything
// moved up or down. So a boost and a cut always cancel out, and no pole gets near half the sample rate.
int shelf (bool high, int order, double w0, double q, double db, EqSection* out)
{
    if (std::abs (db) < 1.0e-6) { for (int k = 0; k < (order + 1) / 2; ++k) out[k] = {}; return (order + 1) / 2; }
    const double G = std::pow (10.0, std::abs (db) / 20 / order), a = std::sqrt (G); const bool lift = db > 0; int n = 0;
    auto add = [&] (const Analog& h, double gain, double matched)          // gain: of this section at 0 Hz
    {
        auto d = digital (h, w0, matched); if (high == lift) d = opposite (d, high ? gain : 1.0); else if (high) for (double* v : { &d.b0, &d.b1, &d.b2 }) *v /= gain;
        out[n++] = d;
    };
    for (int k = 0; k < order / 2; ++k) { const double c = damping (order, k, q); add ({ G, 2 * c * G * a, G * G, G, 2 * c * a, 1 }, G * G, k == order / 2 - 1 && q > 0.8 && w0 * a < 0.8 * kPi ? w0 * a : 0.0); }        // with a high Q, right at the bottom of its dip
    if (order % 2) add ({ 0, a, G, 0, a, 1 }, G, 0);
    return n;
}
} // namespace

double EqSection::power (double f1) const
{
    const double f0 = 1 - f1, f2 = 4 * f0 * f1; auto sum = [&] (double x, double y, double z) { return juce::square (x + y + z) * f0 + juce::square (x - y + z) * f1 - 4 * x * z * f2; };
    return juce::jmax (0.0, sum (b0, b1, b2)) / juce::jmax (1.0e-30, sum (1, a1, a2));
}
int designEqBand (int type, int slope, double hz, double q, double db, double rate, EqSection* out)
{
    const double w0 = 2 * kPi * juce::jlimit (5.0, rate * 0.49, hz) / rate; const int order = juce::jlimit (1, 16, slope / 6); q = juce::jlimit (0.05, 100.0, q);
    switch (type)
    {
        case eqBell:
        {
            if (slope < 24) { const double A = std::pow (10.0, std::abs (db) / 40); out[0] = digital ({ 1, A / q, 1, 1, 1 / (A * q), 1 }, w0); if (db < 0) out[0] = opposite (out[0]); return 1; }
            // Steep: up at the lower edge and down again at the upper one, half of the slope for each side
            const double half = std::exp2 (std::asinh (0.5 / q) / std::log (2.0)); const int each = juce::jlimit (2, 8, slope / 12), n = shelf (true, each, w0 / half, 0.70710678, db, out);
            return n + shelf (true, w0 * half > 0.85 * kPi ? 2 : each, w0 * half, 0.70710678, -db, out + n);
        }
        case eqLowShelf:  return shelf (false, order, w0, q, db, out);
        case eqHighShelf: return shelf (true, order, w0, q, db, out);
        case eqHighPass: case eqLowPass:
        {
            int n = 0; const bool high = type == eqHighPass;
            for (int k = 0; k < order / 2; ++k) out[n++] = digital ({ high ? 1.0 : 0.0, 0, high ? 0.0 : 1.0, 1, 2 * damping (order, k, q), 1 }, w0);
            if (order % 2) out[n++] = digital ({ 0, high ? 1.0 : 0.0, high ? 0.0 : 1.0, 0, 1, 1 }, w0);
            return n;
        }
        case eqNotch:     out[0] = digital ({ 1, 0, 1, 1, 1 / q, 1 }, w0); return 1;
        case eqBandPass:
        {
            const int n = juce::jlimit (1, kMostEqSections, order); const double each = q * std::sqrt (std::exp2 (1.0 / n) - 1);       // as wide as one alone would be
            for (int k = 0; k < n; ++k) out[k] = digital ({ 0, 1 / each, 0, 1, 1 / each, 1 }, w0);
            return n;
        }
        case eqTilt: default:
        {
            const int n = shelf (true, 1, w0, 0.7, db * 2, out); const double g = std::pow (10.0, -db / 20); out[0].b0 *= g; out[0].b1 *= g; out[0].b2 *= g; return n;
        }
    }
}

// ----------------------------------------------------------------- Drawing
void EqCurve::set (const EqSetup& s, const float* c, double sampleRate, const float* moved)
{
    rate = sampleRate > 0 ? sampleRate : 48000; out = c[peq::out]; split = false;
    for (int i = 0; i < kEqBands; ++i)
    {
        const auto& q = s.band[(size_t) i]; auto& b = bands[(size_t) i]; b.count = 0; b.place = q.place; if (! q.used || ! q.on) continue;
        b.count = designEqBand (q.type, q.slope, c[peq::control (i, peq::freq)], c[peq::control (i, peq::q)], c[peq::control (i, peq::gain)] * c[peq::scale] + (moved != nullptr ? moved[i] : 0.0f), rate, b.s); split = split || q.place != epStereo;
    }
}
float EqCurve::band (int i, float hz) const { const auto& b = bands[(size_t) i]; const double x = sin2 (hz); double p = 1; for (int k = 0; k < b.count; ++k) p *= b.s[k].power (x); return (float) (10 * std::log10 (juce::jmax (1.0e-14, p))); }
float EqCurve::total (float hz, bool second) const
{
    const double x = sin2 (hz); double p = 1; for (const auto& b : bands) if (b.place == epStereo || (second ? b.place == epRight || b.place == epSide : b.place == epLeft || b.place == epMid)) for (int k = 0; k < b.count; ++k) p *= b.s[k].power (x);
    return (float) (10 * std::log10 (juce::jmax (1.0e-14, p))) + out;
}

// -------------------------------------------------------------- Processing
namespace
{
// A section as a state variable filter. Its two states keep their meaning while the coefficients move, so a band can be swept and
// modulated without clicks, which a plain difference equation cannot do. The coefficients glide from sample to sample.
struct Svf
{
    float g = 0, k = 1, h = 1, b = 0, l = 0, dg = 0, dk = 0, dh = 0, db = 0, dl = 0; float s[2][2] = {};
    struct Aim { float g, k, h, b, l; };
    static Aim from (const EqSection& q)
    {
        const double down = juce::jmax (1.0e-12, 1 - q.a1 + q.a2), g2 = juce::jmax (1.0e-14, (1 + q.a1 + q.a2) / down), g = std::sqrt (g2), S = 4 / down;            // S = 1 + g k + g^2
        return { (float) g, (float) (2 * (1 - q.a2) / down / g), (float) ((q.b0 - q.b1 + q.b2) * S / 4), (float) ((q.b0 - q.b2) * S / 2 / g), (float) ((q.b0 + q.b1 + q.b2) * S / 4 / g2) };
    }
    void jump (const Aim& a) { g = a.g; k = a.k; h = a.h; b = a.b; l = a.l; hold(); }
    void hold() { dg = dk = dh = db = dl = 0; }
    void glide (const Aim& a, int n) { const float w = 1.0f / (float) n; dg = (a.g - g) * w; dk = (a.k - k) * w; dh = (a.h - h) * w; db = (a.b - b) * w; dl = (a.l - l) * w; }
    void run (float* x, int n, int ch, bool moving) noexcept
    {
        float s1 = s[ch][0], s2 = s[ch][1], G = g, K = k, H = h, B = b, L = l, c = 1 / (1 + G * (G + K));
        for (int i = 0; i < n; ++i)
        {
            if (moving) { G += dg; K += dk; H += dh; B += db; L += dl; c = 1 / (1 + G * (G + K)); }
            const float hp = (x[i] - (G + K) * s1 - s2) * c, v1 = G * hp, bp = v1 + s1, v2 = G * bp, lp = v2 + s2;
            s1 = bp + v1; s2 = lp + v2; x[i] = H * hp + B * bp + L * lp;
        }
        s[ch][0] = std::abs (s1) < 1.0e-15f ? 0.0f : s1; s[ch][1] = std::abs (s2) < 1.0e-15f ? 0.0f : s2;
    }
    void arrive (const Aim& a) { jump (a); }
};
} // namespace

struct ParamEq::Impl
{
    struct Lane
    {
        bool active = false, fresh = true, flat = true; int type = 0, slope = 0, place = 0, count = 0; double f = 0, q = 0, g = 0; Svf s[kMostEqSections];
        bool same (const EqBand& b) const { const bool on = b.used && b.on; return on == active && (! on || (type == b.type && slope == b.slope && place == b.place)); }
        void begin (const EqBand& b) { active = b.used && b.on; type = b.type; slope = b.slope; place = b.place; fresh = true; flat = true; for (auto& x : s) x = {}; }
    };
    struct Band { Lane lane[2]; int now = 0; float fade = 1; Filter ear; float env = 0, usual = -40, moved = 0; };
    std::array<Band, kEqBands> bands; EqSetup::Ptr setup = std::make_shared<const EqSetup>(); float sr = 44100, lastOut = 1, lastMix = 1; bool first = true;
    int wanted = -1, alone = -1; float aloneFade = 0; Filter window;

    void run (Lane& a, float* l, float* r, int n, double f, double q, double g)
    {
        if (! a.active) return;
        const bool leveled = eqTypeInfo (a.type).gain;
        if (leveled && std::abs (g) < 0.001 && (a.fresh || a.flat)) { a.flat = true; a.fresh = false; return; }          // a bell at 0 dB changes nothing: its sections rest until it moves
        const bool start = a.fresh || a.flat, moving = start || std::abs (f - a.f) > 1.0e-6 * f || std::abs (q - a.q) > 1.0e-6 * q || std::abs (g - a.g) > 1.0e-5; Svf::Aim aim[kMostEqSections];
        if (moving)
        {
            EqSection d[kMostEqSections];
            if (start && leveled && a.flat && ! a.fresh) { a.count = designEqBand (a.type, a.slope, f, q, 0, sr, d); for (int i = 0; i < a.count; ++i) { a.s[i] = {}; a.s[i].jump (Svf::from (d[i])); } }          // wakes up at 0 dB and goes from there
            a.count = designEqBand (a.type, a.slope, f, q, g, sr, d); for (int i = 0; i < a.count; ++i) aim[i] = Svf::from (d[i]);
            if (a.fresh) for (int i = 0; i < a.count; ++i) a.s[i].jump (aim[i]);
            if (! a.fresh) for (int i = 0; i < a.count; ++i) a.s[i].glide (aim[i], n);
            a.f = f; a.q = q; a.g = g;
        }
        const bool gliding = moving && ! a.fresh; a.fresh = false; a.flat = false;
        auto pass = [&] (float* x, int ch) { for (int i = 0; i < a.count; ++i) a.s[i].run (x, n, ch, gliding); };
        switch (a.place)
        {
            case epStereo: pass (l, 0); pass (r, 1); break;
            case epLeft:   pass (l, 0); break;
            case epRight:  pass (r, 1); break;
            default:                                       // mid or side: only the difference it makes is added, so the other one is not touched at all
            {
                float m[kFxChunk], was[kFxChunk]; const float sign = a.place == epMid ? 1.0f : -1.0f; for (int i = 0; i < n; ++i) m[i] = was[i] = 0.5f * (l[i] + sign * r[i]);
                pass (m, 0); for (int i = 0; i < n; ++i) { const float d = m[i] - was[i]; l[i] += d; r[i] += sign * d; }
            }
        }
        if (gliding) for (int i = 0; i < a.count; ++i) a.s[i].arrive (aim[i]);
        if (leveled && std::abs (g) < 0.001) a.flat = true;
    }

    // How loud is it in the region of this band, and what does that do to its gain?
    float listen (Band& b, const EqBand& q, const float* l, const float* r, int n, float f, float Q, float range)
    {
        if (std::abs (range) < 0.05f) { b.env = 0; return 0; }
        const int kind = q.type == eqLowShelf ? 0 : q.type == eqHighShelf || q.type == eqTilt ? 2 : 4; b.ear.set (juce::jlimit (20.0f, sr * 0.45f, f), juce::jlimit (0.0f, 0.95f, (2 - 1 / juce::jlimit (0.5f, 12.0f, Q)) / 1.93f), sr);
        const float rise = 1 - std::exp (-1000 / (q.attack * sr)), fall = 1 - std::exp (-1000 / (q.release * sr)); float env = b.env;
        for (int i = 0; i < n; ++i)
        {
            float x;
            if (q.place == epStereo) x = juce::jmax (std::abs (b.ear.process (0, kind, l[i])), std::abs (b.ear.process (1, kind, r[i])));
            else x = std::abs (b.ear.process (0, kind, q.place == epLeft ? l[i] : q.place == epRight ? r[i] : 0.5f * (l[i] + (q.place == epMid ? r[i] : -r[i]))));
            env += (x > env ? rise : fall) * (x - env);
        }
        b.env = env < 1.0e-9f ? 0.0f : env; const float level = juce::Decibels::gainToDecibels (b.env, -100.0f);
        if (level > -70) b.usual += (level - b.usual) * (1 - std::exp (-(float) n / (2.0f * sr)));
        const float over = level - (q.automatic ? b.usual : q.threshold); return over <= 0 ? 0.0f : range * (1 - std::exp (-over / std::abs (range)));
    }
};

ParamEq::ParamEq() : FxUnit (fxParam), impl (std::make_unique<Impl>()) {}
ParamEq::~ParamEq() = default;
void ParamEq::prepare (float r) { impl->sr = r; reset(); }
void ParamEq::reset()
{
    for (auto& b : impl->bands) { b.lane[0].begin (EqBand()); b.lane[1].begin (EqBand()); b.fade = 1; b.ear.reset(); b.env = b.moved = 0; b.usual = -40; }
    impl->first = true; impl->aloneFade = 0; impl->window.reset();
}
void ParamEq::take (FxAsset::Ptr a) { if (auto* e = static_cast<EqAsset*> (a.get()); e->setup != nullptr) std::swap (impl->setup, e->setup); }       // the old one goes back with the asset, and is deleted with it elsewhere
void ParamEq::solo (int band) { impl->wanted = band; }
float ParamEq::bandGain (int b) const { return impl->bands[(size_t) b].moved; }

void ParamEq::process (float* l, float* r, int n, const float* c, double, int)
{
    auto& m = *impl; const auto& setup = *m.setup; float dl[kFxChunk], dr[kFxChunk]; std::copy (l, l + n, dl); std::copy (r, r + n, dr);
    const float step = (float) n / (0.015f * m.sr); const bool first = std::exchange (m.first, false);
    for (int i = 0; i < kEqBands; ++i)
    {
        const auto& q = setup.band[(size_t) i]; auto& b = m.bands[(size_t) i]; auto* now = &b.lane[b.now];
        if (first && ! now->same (q)) { now->begin (q); b.fade = 1; }
        else if (b.fade >= 1 && ! now->same (q)) { b.now ^= 1; now = &b.lane[b.now]; now->begin (q); b.fade = 0; }              // another type, slope or place, or on and off: from one into the other
        auto& was = b.lane[b.now ^ 1]; if (! now->active && (b.fade >= 1 || ! was.active)) { b.moved = 0; b.fade = 1; continue; }
        const float f = c[peq::control (i, peq::freq)], Q = c[peq::control (i, peq::q)]; const bool leveled = eqTypeInfo (now->active ? now->type : was.type).gain;
        b.moved = leveled ? m.listen (b, q, dl, dr, n, f, Q, c[peq::control (i, peq::dyn)]) : 0.0f; const double g = juce::jlimit (-48.0f, 48.0f, c[peq::control (i, peq::gain)] * c[peq::scale] + b.moved);
        if (b.fade >= 1) { m.run (*now, l, r, n, f, Q, g); continue; }
        float ol[kFxChunk], or_[kFxChunk]; std::copy (l, l + n, ol); std::copy (r, r + n, or_); m.run (was, ol, or_, n, f, Q, g); m.run (*now, l, r, n, f, Q, g);
        const float w0 = b.fade; b.fade = juce::jmin (1.0f, w0 + step); for (int k = 0; k < n; ++k) { const float w = w0 + (b.fade - w0) * (float) (k + 1) / (float) n; l[k] = ol[k] + w * (l[k] - ol[k]); r[k] = or_[k] + w * (r[k] - or_[k]); }
    }
    const float out = juce::Decibels::decibelsToGain (c[peq::out], -100.0f), mix = c[peq::mix]; if (first) { m.lastOut = out; m.lastMix = mix; }
    const float o0 = std::exchange (m.lastOut, out), x0 = std::exchange (m.lastMix, mix);
    for (int k = 0; k < n; ++k) { const float t = (float) (k + 1) / (float) n, o = o0 + (out - o0) * t, x = x0 + (mix - x0) * t; l[k] = dl[k] + x * (l[k] * o - dl[k]); r[k] = dr[k] + x * (r[k] * o - dr[k]); }

    // Solo: instead of the result, the part of the sound that the band works on
    if (m.wanted >= 0 && m.wanted < kEqBands) { if (m.alone != m.wanted) { m.alone = m.wanted; if (m.aloneFade <= 0) m.window.reset(); } }
    const bool on = m.wanted >= 0; if (! on && m.aloneFade <= 0) return;
    const auto& q = setup.band[(size_t) m.alone]; const float Q = c[peq::control (m.alone, peq::q)]; const int kind = q.type == eqLowShelf || q.type == eqHighPass ? 1 : q.type == eqHighShelf || q.type == eqLowPass ? 3 : 4;
    m.window.set (c[peq::control (m.alone, peq::freq)], kind == 4 ? juce::jlimit (0.0f, 0.97f, (2 - 1 / juce::jmax (0.5f, Q)) / 1.93f) : 0.3f, m.sr);
    const float w0 = m.aloneFade; m.aloneFade = juce::jlimit (0.0f, 1.0f, w0 + (on ? step : -step));
    for (int k = 0; k < n; ++k)
    {
        const float w = w0 + (m.aloneFade - w0) * (float) (k + 1) / (float) n, mid = 0.5f * (dl[k] + dr[k]), side = 0.5f * (dl[k] - dr[k]);
        const float il = q.place == epStereo || q.place == epLeft ? dl[k] : q.place == epRight ? 0.0f : q.place == epMid ? mid : side, ir = q.place == epStereo || q.place == epRight ? dr[k] : q.place == epLeft ? 0.0f : q.place == epMid ? mid : -side;
        l[k] += w * (m.window.process (0, kind, il) - l[k]); r[k] += w * (m.window.process (1, kind, ir) - r[k]);
    }
}
} // namespace ht
