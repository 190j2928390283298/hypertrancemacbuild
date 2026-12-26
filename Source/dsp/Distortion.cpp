// Seventeen distortions. The first four are unchanged since version 1. The rest are separate methods, not variations
// of one curve: circuits with memory (tube, diode), polynomials (harmonics), number formats (bits, overflow),
// split bands (multiband, grind) and so on.
#include "Effects.h"

namespace ht
{
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;
    inline float clip (float v, float lim = 1.0f) noexcept { return juce::jlimit (-lim, lim, v); }
    inline float sign (float v) noexcept { return v < 0 ? -1.0f : 1.0f; }
    inline float pole (float hz, float sr) noexcept { return 1.0f - std::exp (-kTau * juce::jmin (hz, sr * 0.45f) / sr); }
    inline float sq (float v) noexcept { return v * v; }

    // A triode: the top saturates softly as the grid starts to conduct, the bottom cuts off sooner.
    inline float triode (float u) noexcept { return u > 0 ? 1.0f - std::exp (-u) : (std::exp (1.8f * u) - 1.0f) * (1.0f / 1.8f); }

    // Push-pull transistors: a dead zone around zero where neither conducts, a hard knee, and halves that do not quite match.
    inline float pushPull (float u, float dead) noexcept
    {
        const float open = dead > 1.0e-5f ? u - dead * std::tanh (u / dead) : u, a = std::abs (open);
        const float y = u > 0 ? a / std::sqrt (std::sqrt (1.0f + sq (sq (a)))) : 0.88f * a / std::pow (1.0f + a * a * a, 1.0f / 3.0f);
        return y * sign (open);
    }

    // One hard side, one soft side
    inline float asymmetric (float u, float balance) noexcept
    {
        const float b = balance * 2 - 1, v = b < 0 ? -u : u, w = std::abs (b), soft = std::tanh (u);
        const float lop = v > 0 ? juce::jmin (v, 0.55f) : std::tanh (v * 0.8f) * 1.15f;
        return soft + w * ((b < 0 ? -lop : lop) - soft);
    }

    // Chebyshev polynomials: T_n turns a sine at full level into its n-th harmonic, and nothing else.
    inline float harmonics (float u, float which, float spread) noexcept
    {
        float t[15]; t[0] = 1; t[1] = u;
        for (int i = 2; i < 15; ++i) t[i] = 2 * u * t[i - 1] - t[i - 2];
        const int n = juce::jlimit (2, 12, (int) which); const float f = which - (float) n;
        auto at = [&t] (int k) { return (k & 1) ? t[k] : t[k] - ((k / 2) & 1 ? -1.0f : 1.0f); };                 // even ones shifted so that silence stays silent
        const float a = at (n) + spread * 0.7f * (at (n + 1) + (n > 2 ? at (n - 1) : 0.0f)), b = at (n + 1) + spread * 0.7f * (at (n + 2) + at (n));
        return (a + f * (b - a)) / (1.0f + spread);
    }

    // Two's complement overflow, then bits scrambled among themselves. Zero stays zero.
    inline float overflow (float u, float mangle) noexcept
    {
        const float w = u - 2.0f * std::floor ((u + 1.0f) * 0.5f);
        if (mangle < 0.004f) return w;
        int m = (int) (std::abs (w) * 32767.0f); const int mask = (int) (sq (mangle) * 0x7fff);
        m ^= ((m >> 2) ^ (m << 1)) & mask;
        return sign (w) * (float) (m & 0x7fff) / 32767.0f;
    }
}

Distortion::Distortion() : FxUnit (fxDist)
{
    for (auto& l : lanes)
        for (size_t k = 0; k < 3; ++k)
        {
            l.over[k] = std::make_unique<juce::dsp::Oversampling<float>> (2, k + 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
            l.over[k]->initProcessing (kFxChunk);
        }
    levelMatch (dtTube, 0);                                               // works out its table now, not on the audio thread
}
void Distortion::Lane::reset() { for (auto& o : over) o->reset(); for (auto& c : ch) c = {}; phase = 0; step = 1; }
void Distortion::prepare (float rate) { sr = rate; reset(); }
void Distortion::reset()
{
    // The crusher's clock runs on, as it always did
    const float clock[2] = { lanes[0].phase, lanes[1].phase };
    for (int i = 0; i < 2; ++i) { lanes[i].reset(); lanes[i].phase = clock[i]; }
    fade = 1; fresh = true;
}

float Distortion::shape (int type, float amount, float x) noexcept
{
    const float g = 1.0f + amount * amount * 30.0f;
    switch (type)
    {
        case dtSoft: return std::tanh (x * g) / std::sqrt (g) * 1.35f;
        case dtHard: return juce::jlimit (-1.0f, 1.0f, x * g) / std::sqrt (g) * 1.35f;
        case dtFold: return std::sin (x * (1.0f + amount * 7.0f) * 1.5f) * 0.8f;
        default:
        {
            const float steps = std::exp2 (12.0f - amount * 9.5f);
            return std::round (x * steps) / steps;
        }
    }
}

// d is one channel, at `rate`. Replaces it with the processed sound, before tone, output and mix.
void Distortion::render (Lane& lane, int index, float* d, int n, const float* c, float rate)
{
    auto& s = lane.ch[index];
    const float amount = c[drive], sqd = amount * amount, b = c[bias] * 0.6f, a = c[x1], p2 = c[x2];
    const float ceiling = juce::Decibels::decibelsToGain (c[thr]), dcCoef = pole (9.0f, rate);
    const bool biased = std::abs (b) > 1.0e-4f, lowered = c[thr] < -0.01f;
    const float match = lane.type > dtCrush ? levelMatch (lane.type, amount) : 1.0f, make = lowered ? 1.0f / std::sqrt (ceiling) : 1.0f;
    auto block = [&] (float y) { s.dc += dcCoef * (y - s.dc); return y - s.dc; };       // removes the offset that lopsided curves leave
    switch (lane.type)
    {
        case dtSoft: case dtHard: case dtFold:
            if (! biased && ! lowered) { for (int i = 0; i < n; ++i) d[i] = shape (lane.type, amount, d[i]); break; }
            for (int i = 0; i < n; ++i) d[i] = block (make * ceiling * shape (lane.type, amount, (d[i] + b) / ceiling));
            break;

        case dtTube:
        {
            const float g = 1 + sqd * 34, follow = pole (14, rate), couple = pole (24, rate);
            for (int i = 0; i < n; ++i)
            {
                const float u = d[i] * g;
                s.env += follow * (juce::jmin (3.0f, std::abs (u)) - s.env);
                const float bend = 0.22f + b * 2 - s.env * a * 0.9f, one = triode (u * (1 - 0.25f * a * juce::jmin (1.0f, s.env)) + bend) - triode (bend);
                s.stage += couple * (one - s.stage);                     // the coupling capacitor between the two stages
                const float two = -triode (-(one - s.stage) * 1.9f + 0.12f) + triode (0.12f);
                d[i] = match * block (two);
            }
            break;
        }
        case dtTransistor:
        {
            const float g = 1 + sqd * 46, dead = a * a * 0.9f;
            for (int i = 0; i < n; ++i) d[i] = match * block (pushPull (d[i] * g + b * g * 0.35f, dead));
            break;
        }
        case dtDiode:
        {
            // Backward Euler on  C dV/dt = (Vin - V)/R - 2 Is sinh (V / nVt),  solved by Newton's method each sample
            const float volts = 0.5f + sqd * 26, R = 2200, C = 2.0e-9f * std::pow (60.0f, a), Is = 2.52e-9f, vt = 0.0453f;
            const float h = 1 / (rate * C), k1 = h / R, k2 = 2 * Is * h, shift = b * 0.5f;
            for (int i = 0; i < n; ++i)
            {
                const float in = d[i] * volts + shift, base = s.v + k1 * in;
                float v = s.v;
                for (int it = 0; it < 8; ++it)
                {
                    const float e = std::exp (juce::jlimit (-26.0f, 26.0f, v / vt)), q = 1 / e;
                    const float move = (v * (1 + k1) - base + k2 * 0.5f * (e - q)) / (1 + k1 + k2 * 0.5f * (e + q) / vt);
                    v -= juce::jlimit (-0.12f, 0.12f, move);
                    if (std::abs (move) < 1.0e-5f) break;
                }
                s.v = v = clip (v, 1.2f);
                d[i] = match * block (v * 1.7f);
            }
            break;
        }
        case dtAsym:
        {
            const float g = (1 + sqd * 38) / ceiling;
            for (int i = 0; i < n; ++i) d[i] = match * make * block (ceiling * asymmetric ((d[i] + b * 0.5f) * g, a));
            break;
        }
        case dtHalf: case dtFull:
        {
            const float g = 1 + sqd * 14, other = lane.type == dtHalf ? 0.0f : -1.0f, w = 1 + a * (other - 1);
            for (int i = 0; i < n; ++i)
            {
                const float u = d[i] * g, v = u > 0 ? u : u * w;
                d[i] = match * make * block (ceiling * fastTanh (v / ceiling));
            }
            break;
        }
        case dtHarmonics:
        {
            const float which = 2 + a * 10, up = pole (900, rate), down = pole (7, rate), depth = juce::jmin (1.0f, amount * 1.25f);
            for (int i = 0; i < n; ++i)
            {
                const float level = std::abs (d[i]);
                s.env += (level > s.env ? up : down) * (level - s.env);   // the curve needs a full-scale wave, so the level is taken out and put back
                const float e = juce::jmax (s.env, 1.0e-5f), y = harmonics (clip (d[i] / (e * 1.05f)), which, p2) * e;
                d[i] = match * block (d[i] * (1 - 0.75f * depth) + y * depth * 1.3f);
            }
            break;
        }
        case dtBits:
        {
            const float g = 1 + sqd * 22, q = std::exp2 (-11.0f * a);     // size of a step
            for (int i = 0; i < n; ++i)
            {
                s.env = juce::jmax (std::abs (d[i]), s.env * 0.9995f);
                const float u = clip (d[i] * g + lane.random() * q * p2), y = q * (std::floor (u / q) + 0.5f);
                d[i] = match * block (y * juce::jmin (1.0f, s.env * 300));       // no idle tone in the gaps
            }
            break;
        }
        case dtRate:
        {
            const float g = 1 + sqd * 12, hz = 400.0f * std::pow (55.0f, a);
            if (index == 0) lane.step = juce::jmin (1.0f, hz / rate);
            float ph = lane.phase; juce::uint32 seed = lane.noise;
            for (int i = 0; i < n; ++i)
            {
                ph += lane.step * (1 + p2 * 0.9f * lane.random());
                if (ph >= 1) { ph -= std::floor (ph); s.hold = fastTanh (d[i] * g); }
                d[i] = match * s.hold;
            }
            if (index == 0) lane.noise = seed; else lane.phase = ph;       // both channels sample at the same moments
            break;
        }
        case dtMultiband:
        {
            const float lo = pole (180, rate), hi = pole (2200, rate), g1 = 1 + sq (amount * c[x1]) * 60, g2 = 1 + sq (amount * c[x2]) * 160, g3 = 1 + sq (amount * c[x3]) * 200;
            const float m1 = 1 / std::pow (g1, 0.62f), m2 = 1.1f / std::pow (g2, 0.62f), m3 = 1 / std::pow (g3, 0.55f);
            for (int i = 0; i < n; ++i)
            {
                s.lp1 += lo * (d[i] - s.lp1); s.lp2 += lo * (s.lp1 - s.lp2);
                const float low = 2 * s.lp1 - s.lp2, rest = d[i] - low;   // the three parts add up to exactly the input
                s.lp3 += hi * (rest - s.lp3); s.lp4 += hi * (s.lp3 - s.lp4);
                const float mid = 2 * s.lp3 - s.lp4, high = rest - mid;
                const float y = std::tanh (low * g1) * m1 + pushPull (mid * g2, 0.0f) * m2 + std::sin (1.4f * fastTanh (high * g3)) * m3;
                d[i] = match * y;
            }
            break;
        }
        case dtDigital:
        {
            const float g = 1 + sqd * 14;
            for (int i = 0; i < n; ++i) d[i] = match * block (overflow (d[i] * g, a));
            break;
        }
        case dtGrind:
        {
            const float split = pole (60.0f * std::pow (5.0f, a), rate), g = 1 + sqd * 70, scoop = pole (380, rate), wide = pole (900, rate), g2 = 1 + p2 * 9;
            for (int i = 0; i < n; ++i)
            {
                s.lp1 += split * (d[i] - s.lp1); s.lp2 += split * (s.lp1 - s.lp2);
                const float sub = 2 * s.lp1 - s.lp2, rest = d[i] - sub;
                const float one = asymmetric (rest * g, 0.72f);
                s.lp3 += wide * (one - s.lp3); s.lp4 += scoop * (one - s.lp4);
                const float cut = one - 0.75f * (s.lp3 - s.lp4);           // takes some of the middle out before the second stage
                const float two = clip (std::sin (1.2f * fastTanh (cut * g2)) * 1.1f, 0.92f);
                d[i] = match * (fastTanh (sub * 1.6f) * 0.72f * (1 + amount) + block (two) * 0.55f);
            }
            break;
        }
        case dtFuzz:
        {
            const float g = 6 + sqd * 320, open = a * a * 0.12f + 1.0e-5f, up = pole (400, rate), down = pole (12, rate);
            for (int i = 0; i < n; ++i)
            {
                const float level = std::abs (d[i]); s.env += (level > s.env ? up : down) * (level - s.env);
                const float gate = juce::jlimit (0.0f, 1.0f, (s.env / open - 0.6f) * 2.5f), u = d[i] * g * gate + b * 1.2f;
                const float sqr = fastTanh (u) * 0.8f + 0.2f * clip (u * 0.2f), oct = 2 * std::abs (sqr) - 1;
                d[i] = match * block (sqr + p2 * gate * (oct - 0.4f * sqr));
            }
            break;
        }
        default: break;
    }
}

void Distortion::run (Lane& lane, float* l, float* r, int n, const float* c, float rate)
{
    float* ch[2] = { l, r };
    const float amount = c[drive], mixing = c[mix], gain = std::abs (c[out]) < 0.01f ? 1.0f : juce::Decibels::decibelsToGain (c[out]);
    if (lane.type == dtCrush)                             // aliasing is the point, so no oversampling
    {
        const float step = 1.0f / (1.0f + amount * amount * 24.0f), tn = 1.0f - std::exp (-kTau * (400.0f * std::pow (50.0f, c[tone])) / rate);
        for (int i = 0; i < n; ++i)
        {
            lane.phase += step;
            const bool take = lane.phase >= 1.0f;
            if (take) lane.phase -= 1.0f;
            for (int k = 0; k < 2; ++k)
            {
                auto& s = lane.ch[k];
                if (take) s.hold = shape (dtCrush, amount, ch[k][i]);
                s.tone += tn * (s.hold - s.tone);
                ch[k][i] += mixing * (gain * s.tone - ch[k][i]);
            }
        }
        return;
    }
    auto finish = [&] (float** io, int count, float at)
    {
        const float tn = 1.0f - std::exp (-kTau * (400.0f * std::pow (50.0f, c[tone])) / at);
        float dry[kFxChunk * 8];
        for (int k = 0; k < 2; ++k)
        {
            auto* d = io[k]; auto& s = lane.ch[k];
            std::copy (d, d + count, dry);
            render (lane, k, d, count, c, at);
            for (int i = 0; i < count; ++i)
            {
                s.tone += tn * (d[i] - s.tone);
                d[i] = dry[i] + mixing * (gain * s.tone - dry[i]);
            }
        }
    };
    if (lane.factor == 0) { finish (ch, n, rate); return; }
    juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
    auto& over = *lane.over[(size_t) lane.factor - 1];
    auto up = over.processSamplesUp (block);
    float* io[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };
    finish (io, (int) up.getNumSamples(), rate * (float) (1 << lane.factor));
    over.processSamplesDown (block);
}

void Distortion::process (float* l, float* r, int n, const float* c, double, int maxOver)
{
    const int kind = (int) c[type_], factor = kind == dtRate ? 0 : juce::jmin (maxOver, (int) c[os]);
    if (fresh) { lanes[now].type = kind; lanes[now].factor = factor; fresh = false; }
    else if (fade >= 1 && (kind != lanes[now].type || factor != lanes[now].factor))
    {
        now ^= 1; lanes[now].reset(); lanes[now].type = kind; lanes[now].factor = factor; fade = 0;       // the new sound starts in the other lane and takes over
    }
    std::copy (c + x1, c + x1 + 3, lanes[now].own);
    if (fade >= 1) { run (lanes[now], l, r, n, c, sr); return; }
    float before[kFxControls]; std::copy (c, c + kFxControls, before); std::copy (lanes[now ^ 1].own, lanes[now ^ 1].own + 3, before + x1);       // the old type keeps its own settings

    float ol[kFxChunk], or_[kFxChunk];
    std::copy (l, l + n, ol); std::copy (r, r + n, or_);
    run (lanes[now ^ 1], ol, or_, n, before, sr);
    run (lanes[now], l, r, n, c, sr);
    const float step = 1 / (0.012f * sr);
    for (int i = 0; i < n; ++i)
    {
        fade = juce::jmin (1.0f, fade + step);
        l[i] = ol[i] + fade * (l[i] - ol[i]); r[i] = or_[i] + fade * (r[i] - or_[i]);
    }
}

// How much each of the newer types must be turned up or down to be as loud as Soft clip at the same drive, measured
// once by running them on a chord of saws. So changing the type changes the character and not the volume.
float Distortion::levelMatch (int type, float amount)
{
    constexpr int kPoints = 17; using Table = std::array<std::array<float, kPoints>, kNumDist>;
    static thread_local bool measuring = false;
    if (measuring) return 1.0f;
    static const Table table = []
    {
        Table t {}; measuring = true;
        constexpr int n = 4800, skip = 1600; const float rate = 48000;
        std::vector<float> in ((size_t) n), out ((size_t) n);
        for (int i = 0; i < n; ++i) { float v = 0; for (float hz : { 55.0f, 110.4f, 164.8f, 221.0f }) { const float ph = hz * (float) i / rate; v += 2 * (ph - std::floor (ph)) - 1; } in[(size_t) i] = v * 0.17f; }
        auto level = [&] (int kind, float dr)
        {
            Lane lane; lane.type = kind; lane.factor = 0;
            float c[kFxControls] = {}; c[drive] = dr; for (int k = 0; k < 3; ++k) c[x1 + k] = distInfo (kind).def[k];
            std::copy (in.begin(), in.end(), out.begin()); for (int at = 0; at < n; at += 32) render (lane, 0, out.data() + at, juce::jmin (32, n - at), c, rate);
            double e = 0; for (int i = skip; i < n; ++i) e += out[(size_t) i] * out[(size_t) i];
            return (float) std::sqrt (e / (n - skip));
        };
        for (int p = 0; p < kPoints; ++p)
        {
            const float dr = (float) p / (kPoints - 1), goal = level (dtSoft, dr);
            for (int k = dtTube; k < kNumDist; ++k) t[(size_t) k][(size_t) p] = goal / juce::jmax (1.0e-4f, level (k, dr));
        }
        measuring = false;
        return t;
    }();
    const float x = juce::jlimit (0.0f, 1.0f, amount) * (kPoints - 1); const int i = juce::jmin (kPoints - 2, (int) x);
    const auto& row = table[(size_t) type]; return row[(size_t) i] + (x - (float) i) * (row[(size_t) i + 1] - row[(size_t) i]);
}

float Distortion::curve (int type, const float* c, float x, int part) noexcept
{
    const float amount = c[drive], sqd = amount * amount, b = c[bias] * 0.6f, t = juce::Decibels::decibelsToGain (c[thr]), a = c[x1];
    switch (type)
    {
        case dtSoft: case dtHard: case dtFold: return t * shape (type, amount, (x + b) / t) - t * shape (type, amount, b / t);
        case dtCrush:      return shape (type, amount, x);
        case dtTube:       { const float g = 1 + sqd * 34, bend = 0.22f + b * 2 - a * 0.4f; const float one = triode (x * g + bend) - triode (bend); return -triode (-one * 1.9f + 0.12f) + triode (0.12f); }
        case dtTransistor: return pushPull (x * (1 + sqd * 46) + b * (1 + sqd * 46) * 0.35f, a * a * 0.9f) * 0.95f;
        case dtDiode:      { const float v = (x * (0.5f + sqd * 26) + b * 0.5f); return std::asinh (v * 60) * 0.0453f / 0.35f; }
        case dtAsym:       return t * asymmetric ((x + b * 0.5f) * (1 + sqd * 38) / t, a);
        case dtHalf: case dtFull: { const float u = x * (1 + sqd * 14), w = 1 + a * ((type == dtHalf ? 0.0f : -1.0f) - 1); return t * fastTanh ((u > 0 ? u : u * w) / t); }
        case dtHarmonics:  { const float d = juce::jmin (1.0f, amount * 1.25f); return x * (1 - 0.75f * d) + harmonics (x, 2 + a * 10, c[x2]) * d; }
        case dtBits:       { const float q = std::exp2 (-11.0f * a); return q * (std::floor (clip (x * (1 + sqd * 22)) / q) + 0.5f); }
        case dtRate:       { const float steps = 3 + 37 * a, at = std::floor ((x * 0.5f + 0.5f) * steps) / steps; return fastTanh (std::sin (kTau * at * 1.5f) * (0.8f + sqd * 6)); }      // against time
        case dtMultiband:  return part == 0 ? std::tanh (x * (1 + sq (amount * a) * 60)) : part == 1 ? pushPull (x * (1 + sq (amount * c[x2]) * 160), 0) : std::sin (1.4f * fastTanh (x * (1 + sq (amount * c[x3]) * 200)));
        case dtDigital:    return overflow (x * (1 + sqd * 14), a);
        case dtGrind:      return clip (std::sin (1.2f * fastTanh (asymmetric (x * (1 + sqd * 70), 0.72f) * (1 + c[x2] * 9))) * 1.1f, 0.92f);
        case dtFuzz:       { const float u = x * (6 + sqd * 320) + b * 1.2f, s = fastTanh (u) * 0.8f + 0.2f * clip (u * 0.2f); return s + c[x2] * (2 * std::abs (s) - 1 - 0.4f * s) * 0.7f; }
        default:           return x;
    }
}
} // namespace ht
