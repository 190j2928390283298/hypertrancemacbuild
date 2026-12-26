#include "Effects.h"

namespace ht
{
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;
    inline float onePole (float hz, float sr) noexcept { return 1.0f - std::exp (-kTau * hz / sr); }
}

// ---------------------------------------------------------------- HalfBand
HalfBand::HalfBand()
{
    auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    const double beta = 8.0, half = 2 * kPairs;
    double sum = 0;
    for (int i = 0; i < kPairs; ++i)
    {
        const double k = 2 * i + 1, w = bessel (beta * std::sqrt (1 - (k / half) * (k / half))) / bessel (beta);
        h[i] = (float) (w * std::sin (juce::MathConstants<double>::pi * k / 2) / (juce::MathConstants<double>::pi * k));
        sum += h[i];
    }
    for (auto& v : h) v *= (float) (0.25 / sum);              // unity gain at DC together with the 0.5 centre tap
}
void HalfBand::reset() { for (auto& c : buf) for (auto& v : c) v = 0; }

void HalfBand::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    const float* in[2] = { inL, inR };
    float* out[2] = { outL, outR };
    const int start = pos;
    for (int c = 0; c < 2; ++c)
    {
        pos = start;
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < 2; ++k)
            {
                buf[c][pos] = buf[c][pos + kSize] = in[c][2 * i + k];       // mirrored write: reads never wrap
                pos = (pos + 1) & (kSize - 1);
            }
            const float* mid = buf[c] + pos + kSize - 1 - 2 * kPairs;
            float y = 0.5f * mid[0];
            for (int k = 0; k < kPairs; ++k) y += h[k] * (mid[2 * k + 1] + mid[-(2 * k + 1)]);
            out[c][i] = y;
        }
    }
}

// ------------------------------------------------------------------ Biquad
void Biquad::peak (float f, float q, float db, float sr)
{
    const float A = std::pow (10.0f, db / 40.0f), w = kTau * juce::jmin (f, sr * 0.45f) / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
    const float a0 = 1 + al / A;
    b0 = (1 + al * A) / a0; b1 = a1 = -2 * c / a0; b2 = (1 - al * A) / a0; a2 = (1 - al / A) / a0;
}
void Biquad::shelf (float f, float db, float sr, bool high)
{
    const float A = std::pow (10.0f, db / 40.0f), w = kTau * juce::jmin (f, sr * 0.45f) / sr, c = std::cos (w);
    const float s = 2 * std::sqrt (A) * std::sin (w) * 0.7071f, sg = high ? -1.0f : 1.0f;
    const float a0 = (A + 1) + sg * (A - 1) * c + s;
    b0 = A * ((A + 1) - sg * (A - 1) * c + s) / a0;
    b1 = sg * 2 * A * ((A - 1) - sg * (A + 1) * c) / a0;
    b2 = A * ((A + 1) - sg * (A - 1) * c - s) / a0;
    a1 = sg * -2 * ((A - 1) + sg * (A + 1) * c) / a0;
    a2 = ((A + 1) + sg * (A - 1) * c - s) / a0;
}
float Biquad::magnitude (float f, float sr) const
{
    const std::complex<float> z1 = std::polar (1.0f, -kTau * f / sr), z2 = z1 * z1;
    return std::abs ((b0 + b1 * z1 + b2 * z2) / (1.0f + a1 * z1 + a2 * z2));
}

void DelayLine::prepare (int minSize)
{
    const int size = juce::nextPowerOfTwo (minSize + 4);
    data.assign ((size_t) size, 0.0f);
    mask = size - 1;
    pos = 0;
}

// -------------------------------------------------------------- The effects
namespace
{
struct Equaliser : FxUnit
{
    Equaliser() : FxUnit (fxEq) {}
    Biquad eq[3]; float key[7] = {}, sr = 44100;
    void prepare (float r) override { sr = r; reset(); }
    void reset() override { for (auto& b : eq) b.reset(); key[6] = 0; }
    enum { lg, lf, mg, mf, mq, hg, hf, mix };
    void process (float* l, float* r, int n, const float* c, double, int) override
    {
        if (! std::equal (key, key + 7, c))
        {
            std::copy (c, c + 7, key);
            eq[0].shelf (c[lf], c[lg], sr, false);
            eq[1].peak (c[mf], c[mq], c[mg], sr);
            eq[2].shelf (c[hf], c[hg], sr, true);
        }
        float* ch[2] = { l, r };
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < n; ++i)
            {
                float x = ch[k][i];
                for (auto& b : eq) x = b.process (k, x);
                ch[k][i] += c[mix] * (x - ch[k][i]);
            }
    }
};

struct FilterFx : FxUnit
{
    FilterFx() : FxUnit (fxFilter) {}
    Filter filter; float sr = 44100;
    void prepare (float r) override { sr = r; reset(); }
    void reset() override { filter.reset(); }
    enum { type, freq, res, mix };
    void process (float* l, float* r, int n, const float* c, double, int) override
    {
        filter.set (c[freq], c[res], sr);
        const int kind = c[type] > 0.5f ? 3 : 1;
        for (int i = 0; i < n; ++i)
        {
            l[i] += c[mix] * (filter.process (0, kind, l[i]) - l[i]);
            r[i] += c[mix] * (filter.process (1, kind, r[i]) - r[i]);
        }
    }
};

enum { mRate, mDepth, mFb, mMix };                        // controls of the three modulation effects
struct Chorus : FxUnit
{
    Chorus() : FxUnit (fxChorus) {}
    DelayLine line[2]; float phase = 0, sr = 44100;
    void prepare (float r) override { sr = r; for (auto& d : line) d.prepare ((int) (0.05f * sr)); reset(); }
    void reset() override { for (auto& d : line) d.clear(); }
    void process (float* l, float* r, int n, const float* c, double, int) override
    {
        float* ch[2] = { l, r };
        const float step = c[mRate] / sr, base = 0.012f * sr, depth = c[mDepth] * 0.006f * sr;
        for (int i = 0; i < n; ++i)
        {
            phase += step; if (phase >= 1) phase -= 1;
            for (int k = 0; k < 2; ++k)
            {
                float wet = 0;
                for (int v = 0; v < 3; ++v)
                    wet += line[k].read (base * (1.0f + 0.25f * (float) v)
                                         + depth * std::sin (kTau * (phase + (float) v / 3.0f + 0.25f * (float) k)));
                wet *= 0.5f;
                line[k].push (ch[k][i] + wet * c[mFb] * 0.6f);
                ch[k][i] = ch[k][i] * (1 - c[mMix] * 0.5f) + wet * c[mMix];
            }
        }
    }
};
struct Flanger : FxUnit
{
    Flanger() : FxUnit (fxFlanger) {}
    DelayLine line[2]; float phase = 0, back[2] = {}, sr = 44100;
    void prepare (float r) override { sr = r; for (auto& d : line) d.prepare ((int) (0.02f * sr)); reset(); }
    void reset() override { for (auto& d : line) d.clear(); back[0] = back[1] = 0; }
    void process (float* l, float* r, int n, const float* c, double, int) override
    {
        float* ch[2] = { l, r };
        const float step = c[mRate] / sr;
        for (int i = 0; i < n; ++i)
        {
            phase += step; if (phase >= 1) phase -= 1;
            for (int k = 0; k < 2; ++k)
            {
                const float s = 0.5f + 0.5f * std::sin (kTau * (phase + 0.25f * (float) k));
                line[k].push (ch[k][i] + back[k] * c[mFb]);
                const float wet = line[k].read (sr * (0.0004f + 0.006f * c[mDepth] * s * s));
                back[k] = fastTanh (wet);
                ch[k][i] += c[mMix] * (0.7f * (ch[k][i] + wet) - ch[k][i]);
            }
        }
    }
};
struct Phaser : FxUnit
{
    Phaser() : FxUnit (fxPhaser) {}
    float phase = 0, back[2] = {}, state[2][6] = {}, sr = 44100;
    void prepare (float r) override { sr = r; reset(); }
    void reset() override { for (auto& c : state) for (auto& v : c) v = 0; back[0] = back[1] = 0; }
    void process (float* l, float* r, int n, const float* c, double, int) override
    {
        float* ch[2] = { l, r };
        phase += c[mRate] * (float) n / sr; phase -= std::floor (phase);
        for (int k = 0; k < 2; ++k)
        {
            const float s = std::sin (kTau * (phase + 0.2f * (float) k));
            const float f = 900.0f * std::exp2 (2.4f * c[mDepth] * s);
            const float t = std::tan (juce::MathConstants<float>::pi * juce::jmin (f, sr * 0.4f) / sr), a = (t - 1) / (t + 1);
            for (int i = 0; i < n; ++i)
            {
                float x = ch[k][i] + back[k] * c[mFb] * 0.85f;
                for (auto& z : state[k]) { const float y = a * x + z; z = x - a * y; x = y; }
                back[k] = fastTanh (x);
                ch[k][i] += c[mMix] * (0.7f * (ch[k][i] + x) - ch[k][i]);
            }
        }
    }
};

struct Delay : FxUnit
{
    Delay() : FxUnit (fxDelay) {}
    DelayLine line[2]; float length = 0, low[2] = {}, high[2] = {}, sr = 44100;
    void prepare (float r) override { sr = r; for (auto& d : line) d.prepare ((int) (4.2f * sr)); reset(); }
    void reset() override { for (auto& d : line) d.clear(); length = 0; for (int c = 0; c < 2; ++c) low[c] = high[c] = 0; }
    enum { sync, time, div, fb, tone, pingpong, mix_ };
    void process (float* l, float* r, int n, const float* q, double tempo, int) override
    {
        const float target = juce::jlimit (1.0f, sr * 4.0f, q[sync] > 0.5f ? (float) (choices::divisionBeats ((int) q[div]) * 60.0 / tempo) * sr
                                                                          : q[time] * 0.001f * sr);
        if (length <= 0) length = target;
        const float lp = onePole (600.0f * std::pow (30.0f, q[tone]), sr), hp = onePole (120, sr);
        const float mix = q[mix_], dry = juce::jmin (1.0f, 2 - 2 * mix), wet = juce::jmin (1.0f, 2 * mix);
        const bool pp = q[pingpong] > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            length += (target - length) * 0.0004f;
            float d[2] = { line[0].read (length), line[1].read (length) };
            for (int c = 0; c < 2; ++c)
            {
                low[c] += lp * (d[c] - low[c]);
                high[c] += hp * (low[c] - high[c]);
                d[c] = low[c] - high[c];
            }
            if (pp)
            {
                line[0].push (0.5f * (l[i] + r[i]) + fastTanh (d[1] * q[fb]));
                line[1].push (d[0]);
            }
            else
            {
                line[0].push (l[i] + fastTanh (d[0] * q[fb]));
                line[1].push (r[i] + fastTanh (d[1] * q[fb]));
            }
            l[i] = l[i] * dry + d[0] * wet;
            r[i] = r[i] * dry + d[1] * wet;
        }
    }
};

// Eight-line feedback delay network with input diffusion and slow line modulation.
struct Reverb : FxUnit
{
    Reverb() : FxUnit (fxReverb) {}
    std::array<DelayLine, 8> fdn, diffuse;
    float fdnLp[8] = {}, revHp[2] = {}, revPhase = 0, sr = 44100;
    void prepare (float r) override { sr = r; for (auto& d : fdn) d.prepare ((int) (0.16f * sr)); for (auto& d : diffuse) d.prepare ((int) (0.02f * sr)); reset(); }
    void reset() override { for (auto& d : fdn) d.clear(); for (auto& d : diffuse) d.clear(); for (auto& v : fdnLp) v = 0; revHp[0] = revHp[1] = 0; }
    enum { size, decay, damping, mix_ };
    void process (float* l, float* r, int n, const float* q, double, int) override
    {
        static constexpr float lineMs[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.0f, 59.9f, 67.7f, 73.1f };
        static constexpr float apMs[8]   = { 4.77f, 3.59f, 12.73f, 9.30f, 5.17f, 3.89f, 11.93f, 8.91f };
        const float scale = (0.35f + 1.45f * q[size]) * 0.001f * sr;
        const float damp = onePole (18000.0f * std::pow (0.07f, q[damping]), sr), hp = onePole (140, sr);
        const float mix = q[mix_], dry = juce::jmin (1.0f, 2 - 2 * mix), wet = juce::jmin (1.0f, 2 * mix) * 0.9f;

        revPhase += 0.37f * (float) n / sr; revPhase -= std::floor (revPhase);
        float len[8], g[8];
        for (int k = 0; k < 8; ++k)
        {
            len[k] = lineMs[k] * scale + 6.0f + 5.0f * std::sin (kTau * (revPhase + (float) k * 0.125f));
            g[k] = std::pow (10.0f, -3.0f * len[k] / (q[decay] * sr));
        }
        for (int i = 0; i < n; ++i)
        {
            float in[2] = { l[i], r[i] };
            for (int c = 0; c < 2; ++c)
            {
                revHp[c] += hp * (in[c] - revHp[c]);
                float x = in[c] - revHp[c];
                for (int a = 0; a < 4; ++a)
                {
                    auto& d = diffuse[(size_t) (c * 4 + a)];
                    const float z = d.read (apMs[c * 4 + a] * 0.001f * sr), y = z - 0.65f * x;
                    d.push (x + 0.65f * y);
                    x = y;
                }
                in[c] = x * 0.35f;
            }
            float o[8], sum = 0;
            for (int k = 0; k < 8; ++k)
            {
                fdnLp[k] += damp * (fdn[(size_t) k].read (len[k]) - fdnLp[k]);
                o[k] = fdnLp[k] * g[k];
                sum += o[k];
            }
            sum *= 0.25f;
            for (int k = 0; k < 8; ++k) fdn[(size_t) k].push (in[k & 1] + o[k] - sum);
            l[i] = l[i] * dry + wet * (o[0] - o[2] + o[4] - o[6] + 0.4f * (o[1] - o[5]));
            r[i] = r[i] * dry + wet * (o[1] - o[3] + o[5] - o[7] + 0.4f * (o[2] - o[6]));
        }
    }
};

struct Compressor : FxUnit
{
    Compressor() : FxUnit (fxComp) {}
    float env = 0, sr = 44100;
    void prepare (float r) override { sr = r; reset(); }
    void reset() override { env = 0; }
    float gainReduction() const override { return env; }
    enum { thresh, ratio, attack, release, makeup, mix };
    void process (float* l, float* r, int n, const float* q, double, int) override
    {
        const float att = std::exp (-1.0f / (q[attack] * 0.001f * sr)), rel = std::exp (-1.0f / (q[release] * 0.001f * sr));
        const float slope = 1.0f - 1.0f / q[ratio], knee = 6.0f;
        for (int i = 0; i < n; ++i)
        {
            const float level = juce::Decibels::gainToDecibels (juce::jmax (std::abs (l[i]), std::abs (r[i])), -100.0f) - q[thresh];
            const float overDb = level <= -knee / 2 ? 0 : level >= knee / 2 ? level : (level + knee / 2) * (level + knee / 2) / (2 * knee);
            const float gr = overDb * slope;
            env = gr + (env - gr) * (gr > env ? att : rel);
            const float g = std::pow (10.0f, (q[makeup] - env) * 0.05f);
            const float k = 1.0f + q[mix] * (g - 1.0f);
            l[i] *= k; r[i] *= k;
        }
    }
};

struct Widener : FxUnit
{
    Widener() : FxUnit (fxWiden) {}
    DelayLine line; float sr = 44100;
    void prepare (float r) override { sr = r; line.prepare ((int) (0.03f * sr)); reset(); }
    void reset() override { line.clear(); }
    enum { width_, haas_, mix };
    void process (float* l, float* r, int n, const float* q, double, int) override
    {
        const float width = q[width_], haas = q[haas_] * 0.001f * sr;
        for (int i = 0; i < n; ++i)
        {
            const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * width;
            line.push (mid - side);
            l[i] += q[mix] * (mid + side - l[i]);
            r[i] += q[mix] * (line.read (haas) - r[i]);
        }
    }
};
} // namespace

std::unique_ptr<FxUnit> FxUnit::make (int id, float rate)
{
    std::unique_ptr<FxUnit> u;
    switch (id)
    {
        case fxDist:    u = std::make_unique<Distortion>(); break;
        case fxEq:      u = std::make_unique<Equaliser>(); break;
        case fxFilter:  u = std::make_unique<FilterFx>(); break;
        case fxChorus:  u = std::make_unique<Chorus>(); break;
        case fxFlanger: u = std::make_unique<Flanger>(); break;
        case fxPhaser:  u = std::make_unique<Phaser>(); break;
        case fxDelay:   u = std::make_unique<Delay>(); break;
        case fxReverb:  u = std::make_unique<Reverb>(); break;
        case fxComp:    u = std::make_unique<Compressor>(); break;
        case fxWiden:   u = std::make_unique<Widener>(); break;
        default: return nullptr;                                          // an empty unit
    }
    u->prepare (rate);
    return u;
}

// ------------------------------------------------------------------- Chain
void FxChain::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    const juce::SpinLock::ScopedLockType held (lock);
    for (auto& s : slots)
    {
        if (s.waiting) { s.unit = std::move (s.incoming); s.waiting = false; }
        if (s.unit != nullptr) s.unit->prepare (sr);
    }
    retired.clear(); retired.reserve (64);
    for (auto& s : slots) s.active = 0;
    swapGain = 1;
}

void FxChain::reset()
{
    for (auto& s : slots) { if (s.unit != nullptr) s.unit->reset(); s.active = 0; }
    swapGain = 1;
}

void FxChain::install (int unit, int fxId)
{
    auto& s = slots[(size_t) unit];
    if (s.installed == fxId) return;
    s.installed = fxId;
    auto fresh = FxUnit::make (fxId, sr);                                  // slow, so before taking the lock
    {
        const juce::SpinLock::ScopedLockType held (lock);
        std::swap (s.incoming, fresh);
        s.waiting = true;
    }
}
void FxChain::clean()
{
    std::vector<std::unique_ptr<FxUnit>> old; old.reserve (64);
    const juce::SpinLock::ScopedLockType held (lock);
    std::swap (old, retired);                                             // deleted here, after the lock is released
}

// Control values in real units with the modulation added. The router's older targets (Dist drive, FX cutoff and so on)
// reach every effect of their kind; "FX A main" and "FX A mix" reach one unit.
void FxChain::readControls (int u, const Patch& p, const float* m, float glide)
{
    auto& s = slots[(size_t) u]; const int id = s.unit->type; const auto& t = fxType (id); const auto& q = p.unit[u];
    if ((int) q.type != id + 1) return;                                    // about to be replaced: hold the last values while it fades
    const int count = (int) t.controls.size();
    if (id == u) std::copy (p.home[u], p.home[u] + count, s.value.begin());
    else
        for (int i = 0; i < count; ++i)
        {
            const auto& c = t.controls[(size_t) i]; auto& raw = s.raw[(size_t) i];
            raw = c.type == FxControl::Float ? raw + glide * (q.c[i] - raw) : q.c[i];
            s.value[(size_t) i] = c.toReal (raw);
        }
    if (t.main < 0) return;
    const int letter = unitLetter (u);
    float main = m[dFxMain + letter], mix = m[dFxMix + letter];
    switch (id) { case fxDist: main += m[dDist]; break; case fxFilter: main += m[dFxCut]; break; case fxWiden: main += m[dWidth]; break; case fxDelay: mix += m[dDelayMix]; break; case fxReverb: mix += m[dRevMix]; break; default: break; }
    auto add = [&s, &t] (int control, float amount)
    {
        const auto& c = t.controls[(size_t) control]; auto& v = s.value[(size_t) control];
        if (c.centre > 0) { if (! juce::exactlyEqual (amount, 0.0f)) v = c.toReal (c.to01 (v) + amount); }
        else v = juce::jlimit (c.min, c.max, v + (c.max - c.min) * amount);
    };
    if (id == fxFilter) s.value[(size_t) t.main] *= std::exp2 (8.0f * juce::jlimit (-1.5f, 1.5f, main));
    else add (t.main, main);
    add (t.mix, mix);
}

void FxChain::process (float* l, float* r, int n, const Patch& patch, const float* mods, double bpm, const FxOrder& order, float glide)
{
    jassert (n <= kFxChunk);
    const int maxOver = maxOversampling.load (std::memory_order_relaxed);

    // A new order takes effect at the bottom of a short dip, so dragging never clicks.
    const float fade = (float) n / (0.006f * sr);
    const float gainStart = swapGain;
    if (order != current)
    {
        swapGain = juce::jmax (0.0f, swapGain - fade);
        if (swapGain <= 0) current = order;
    }
    else swapGain = juce::jmin (1.0f, swapGain + fade);

    float dl[kFxChunk], dr[kFxChunk];
    for (int u : current)
    {
        auto& s = slots[(size_t) u]; const auto& q = patch.unit[u];
        const int wanted = (int) q.type - 1 < 0 ? (int) fxEmpty : (int) q.type - 1;
        if (s.active <= 0 && (s.unit == nullptr ? wanted != fxEmpty : s.unit->type != wanted))
        {
            const juce::SpinLock::ScopedTryLockType held (lock);          // if the other thread is just handing it over, the next chunk will do
            if (held.isLocked() && s.waiting && retired.size() < retired.capacity())
            {
                if (s.unit != nullptr) retired.push_back (std::move (s.unit));
                s.unit = std::move (s.incoming); s.waiting = false;
                for (int i = 0; i < kFxControls; ++i) s.raw[(size_t) i] = q.c[i];
            }
        }
        if (s.unit == nullptr) continue;
        const int id = s.unit->type;
        const float target = id == wanted && (id == u ? patch.homeOn[u] : q.on) > 0.5f ? 1.0f : 0.0f;
        if (s.active <= 0 && target <= 0) { s.feed = -1; reduction[(size_t) u].store (0, std::memory_order_relaxed); continue; }
        if (s.active <= 0) for (int i = 0; i < kFxControls; ++i) s.raw[(size_t) i] = q.c[i];

        // Switched on in the middle of a sound: its input fades in first. Otherwise every delay inside it would pass on
        // the sudden start as a click some milliseconds later.
        if (s.active <= 0)
        {
            if (s.feed < 0) { float peak = 0; for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i])); s.feed = peak > 1.0e-5f ? 0.0f : 1.0f; }
            if (s.feed < 1)
            {
                const float f0 = s.feed; s.feed = juce::jmin (1.0f, f0 + fade);
                for (int i = 0; i < n; ++i) { const float w = f0 + (s.feed - f0) * (float) (i + 1) / (float) n; dl[i] = l[i] * w; dr[i] = r[i] * w; }
                readControls (u, patch, mods, glide);
                s.unit->process (dl, dr, n, s.value.data(), bpm, maxOver);
                continue;                                                  // what comes out is not used yet
            }
        }

        const float a0 = s.active;
        auto& a = s.active;
        a = target > 0 ? juce::jmin (1.0f, a + fade) : juce::jmax (0.0f, a - fade);
        std::copy (l, l + n, dl);
        std::copy (r, r + n, dr);
        readControls (u, patch, mods, glide);
        s.unit->process (l, r, n, s.value.data(), bpm, maxOver);
        if (a0 < 1 || a < 1)
            for (int i = 0; i < n; ++i)
            {
                const float w = a0 + (a - a0) * (float) (i + 1) / (float) n;
                l[i] = dl[i] + w * (l[i] - dl[i]);
                r[i] = dr[i] + w * (r[i] - dr[i]);
            }
        reduction[(size_t) u].store (s.unit->gainReduction(), std::memory_order_relaxed);
        if (a <= 0) { s.unit->reset(); s.feed = -1; }
    }
    if (gainStart < 1 || swapGain < 1)
        for (int i = 0; i < n; ++i)
        {
            const float g = gainStart + (swapGain - gainStart) * (float) (i + 1) / (float) n;
            l[i] *= g; r[i] *= g;
        }
}
} // namespace ht
