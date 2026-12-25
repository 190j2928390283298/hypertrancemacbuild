#include "Effects.h"

namespace ht
{
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;
    inline float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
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

// ------------------------------------------------------------------- Chain
FxChain::FxChain() = default;

void FxChain::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    over.initProcessing (kFxChunk);
    for (auto& d : chorusLine) d.prepare ((int) (0.05f * sr));
    for (auto& d : flangeLine) d.prepare ((int) (0.02f * sr));
    for (auto& d : delayLine)  d.prepare ((int) (4.2f * sr));
    haasLine.prepare ((int) (0.03f * sr));
    for (auto& d : fdn)     d.prepare ((int) (0.16f * sr));
    for (auto& d : diffuse) d.prepare ((int) (0.02f * sr));
    reset();
}

void FxChain::reset()
{
    for (int i = 0; i < kNumFx; ++i) { resetUnit (i); active[(size_t) i] = 0; }
    swapGain = 1;
}

void FxChain::resetUnit (int id)
{
    switch (id)
    {
        case fxDist:    over.reset(); distTone[0] = distTone[1] = 0; break;
        case fxEq:      for (auto& b : eq) b.reset(); eqKey[6] = 0; break;
        case fxFilter:  filter.reset(); break;
        case fxChorus:  for (auto& d : chorusLine) d.clear(); break;
        case fxFlanger: for (auto& d : flangeLine) d.clear(); flaFb[0] = flaFb[1] = 0; break;
        case fxPhaser:  for (auto& c : phaZ) for (auto& v : c) v = 0; phaFb[0] = phaFb[1] = 0; break;
        case fxDelay:   for (auto& d : delayLine) d.clear(); delayTime = 0; for (int c = 0; c < 2; ++c) delayLp[c] = delayHp[c] = 0; break;
        case fxReverb:  for (auto& d : fdn) d.clear(); for (auto& d : diffuse) d.clear(); for (auto& v : fdnLp) v = 0; revHp[0] = revHp[1] = 0; break;
        case fxComp:    compEnv = 0; break;
        case fxWiden:   haasLine.clear(); break;
        default: break;
    }
}

void FxChain::process (float* l, float* r, int n, const Patch& patch, const float* mods, double bpm, const FxOrder& order)
{
    jassert (n <= kFxChunk);
    p = &patch; m = mods; tempo = bpm;

    static constexpr Fn units[] = { &FxChain::distortion, &FxChain::equaliser, &FxChain::filterUnit, &FxChain::chorus, &FxChain::flanger,
                                    &FxChain::phaser, &FxChain::delay, &FxChain::reverb, &FxChain::compressor, &FxChain::widener };
    const float on[] = { patch.dist.on, patch.eq.on, patch.filterFx.on, patch.chorus.on, patch.flanger.on,
                         patch.phaser.on, patch.delay.on, patch.reverb.on, patch.comp.on, patch.widen.on };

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
    for (int id : current)
    {
        auto& a = active[(size_t) id];
        const float target = on[id] > 0.5f ? 1.0f : 0.0f;
        if (a <= 0 && target <= 0) continue;

        const float a0 = a;
        a = target > 0 ? juce::jmin (1.0f, a + fade) : juce::jmax (0.0f, a - fade);
        std::copy (l, l + n, dl);
        std::copy (r, r + n, dr);
        const Fn unit = units[id];
        (this->*unit) (l, r, n);
        if (a0 < 1 || a < 1)
            for (int i = 0; i < n; ++i)
            {
                const float w = a0 + (a - a0) * (float) (i + 1) / (float) n;
                l[i] = dl[i] + w * (l[i] - dl[i]);
                r[i] = dr[i] + w * (r[i] - dr[i]);
            }
        if (a <= 0) resetUnit (id);
    }
    if (gainStart < 1 || swapGain < 1)
        for (int i = 0; i < n; ++i)
        {
            const float g = gainStart + (swapGain - gainStart) * (float) (i + 1) / (float) n;
            l[i] *= g; r[i] *= g;
        }
    if (patch.comp.on < 0.5f) gainReductionDb.store (0, std::memory_order_relaxed);
}

float FxChain::shape (int type, float drive, float x) noexcept
{
    const float g = 1.0f + drive * drive * 30.0f;
    switch (type)
    {
        case 0:  return std::tanh (x * g) / std::sqrt (g) * 1.35f;
        case 1:  return juce::jlimit (-1.0f, 1.0f, x * g) / std::sqrt (g) * 1.35f;
        case 2:  return std::sin (x * (1.0f + drive * 7.0f) * 1.5f) * 0.8f;
        default:
        {
            const float steps = std::exp2 (12.0f - drive * 9.5f);
            return std::round (x * steps) / steps;
        }
    }
}

void FxChain::distortion (float* l, float* r, int n)
{
    const auto& q = p->dist;
    const float drive = clamp01 (q.drive + m[dDist]), mix = q.mix;
    const int type = (int) q.type;
    float* ch[2] = { l, r };
    const float tone = onePole (400.0f * std::pow (50.0f, q.tone), type == 3 ? sr : sr * 4);

    if (type == 3)                                        // crush: aliasing is the point, so no oversampling
    {
        const float step = 1.0f / (1.0f + drive * drive * 24.0f);
        for (int i = 0; i < n; ++i)
        {
            crushPhase += step;
            const bool take = crushPhase >= 1.0f;
            if (take) crushPhase -= 1.0f;
            for (int c = 0; c < 2; ++c)
            {
                if (take) crushHold[c] = shape (3, drive, ch[c][i]);
                distTone[c] += tone * (crushHold[c] - distTone[c]);
                ch[c][i] += mix * (distTone[c] - ch[c][i]);
            }
        }
        return;
    }
    juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
    auto up = over.processSamplesUp (block);
    for (int c = 0; c < 2; ++c)
    {
        auto* d = up.getChannelPointer ((size_t) c);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            distTone[c] += tone * (shape (type, drive, d[i]) - distTone[c]);
            d[i] += mix * (distTone[c] - d[i]);
        }
    }
    over.processSamplesDown (block);
}

void FxChain::equaliser (float* l, float* r, int n)
{
    const auto& q = p->eq;
    const float key[7] = { q.lowGain, q.lowFreq, q.midGain, q.midFreq, q.midQ, q.highGain, q.highFreq };
    if (! std::equal (key, key + 7, eqKey))
    {
        std::copy (key, key + 7, eqKey);
        eq[0].shelf (q.lowFreq, q.lowGain, sr, false);
        eq[1].peak (q.midFreq, q.midQ, q.midGain, sr);
        eq[2].shelf (q.highFreq, q.highGain, sr, true);
    }
    float* ch[2] = { l, r };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            float x = ch[c][i];
            for (auto& b : eq) x = b.process (c, x);
            ch[c][i] += q.mix * (x - ch[c][i]);
        }
}

void FxChain::filterUnit (float* l, float* r, int n)
{
    const auto& q = p->filterFx;
    filter.set (q.freq * std::exp2 (8.0f * juce::jlimit (-1.5f, 1.5f, m[dFxCut])), q.res, sr);
    const int type = q.type > 0.5f ? 3 : 1;
    for (int i = 0; i < n; ++i)
    {
        l[i] += q.mix * (filter.process (0, type, l[i]) - l[i]);
        r[i] += q.mix * (filter.process (1, type, r[i]) - r[i]);
    }
}

void FxChain::chorus (float* l, float* r, int n)
{
    const auto& q = p->chorus;
    float* ch[2] = { l, r };
    const float step = q.rate / sr, base = 0.012f * sr, depth = q.depth * 0.006f * sr;
    for (int i = 0; i < n; ++i)
    {
        choPhase += step; if (choPhase >= 1) choPhase -= 1;
        for (int c = 0; c < 2; ++c)
        {
            float wet = 0;
            for (int v = 0; v < 3; ++v)
                wet += chorusLine[c].read (base * (1.0f + 0.25f * (float) v)
                                           + depth * std::sin (kTau * (choPhase + (float) v / 3.0f + 0.25f * (float) c)));
            wet *= 0.5f;
            chorusLine[c].push (ch[c][i] + wet * q.fb * 0.6f);
            ch[c][i] = ch[c][i] * (1 - q.mix * 0.5f) + wet * q.mix;
        }
    }
}

void FxChain::flanger (float* l, float* r, int n)
{
    const auto& q = p->flanger;
    float* ch[2] = { l, r };
    const float step = q.rate / sr;
    for (int i = 0; i < n; ++i)
    {
        flaPhase += step; if (flaPhase >= 1) flaPhase -= 1;
        for (int c = 0; c < 2; ++c)
        {
            const float s = 0.5f + 0.5f * std::sin (kTau * (flaPhase + 0.25f * (float) c));
            flangeLine[c].push (ch[c][i] + flaFb[c] * q.fb);
            const float wet = flangeLine[c].read (sr * (0.0004f + 0.006f * q.depth * s * s));
            flaFb[c] = fastTanh (wet);
            ch[c][i] += q.mix * (0.7f * (ch[c][i] + wet) - ch[c][i]);
        }
    }
}

void FxChain::phaser (float* l, float* r, int n)
{
    const auto& q = p->phaser;
    float* ch[2] = { l, r };
    phaPhase += q.rate * (float) n / sr; phaPhase -= std::floor (phaPhase);
    for (int c = 0; c < 2; ++c)
    {
        const float s = std::sin (kTau * (phaPhase + 0.2f * (float) c));
        const float f = 900.0f * std::exp2 (2.4f * q.depth * s);
        const float t = std::tan (juce::MathConstants<float>::pi * juce::jmin (f, sr * 0.4f) / sr), a = (t - 1) / (t + 1);
        for (int i = 0; i < n; ++i)
        {
            float x = ch[c][i] + phaFb[c] * q.fb * 0.85f;
            for (auto& z : phaZ[c]) { const float y = a * x + z; z = x - a * y; x = y; }
            phaFb[c] = fastTanh (x);
            ch[c][i] += q.mix * (0.7f * (ch[c][i] + x) - ch[c][i]);
        }
    }
}

void FxChain::delay (float* l, float* r, int n)
{
    const auto& q = p->delay;
    const float target = juce::jlimit (1.0f, sr * 4.0f, q.sync > 0.5f ? (float) (choices::divisionBeats ((int) q.div) * 60.0 / tempo) * sr
                                                                      : q.time * 0.001f * sr);
    if (delayTime <= 0) delayTime = target;
    const float lp = onePole (600.0f * std::pow (30.0f, q.tone), sr), hp = onePole (120, sr);
    const float mix = clamp01 (q.mix + m[dDelayMix]), dry = juce::jmin (1.0f, 2 - 2 * mix), wet = juce::jmin (1.0f, 2 * mix);
    const bool pp = q.pingpong > 0.5f;
    for (int i = 0; i < n; ++i)
    {
        delayTime += (target - delayTime) * 0.0004f;
        float d[2] = { delayLine[0].read (delayTime), delayLine[1].read (delayTime) };
        for (int c = 0; c < 2; ++c)
        {
            delayLp[c] += lp * (d[c] - delayLp[c]);
            delayHp[c] += hp * (delayLp[c] - delayHp[c]);
            d[c] = delayLp[c] - delayHp[c];
        }
        if (pp)
        {
            delayLine[0].push (0.5f * (l[i] + r[i]) + fastTanh (d[1] * q.fb));
            delayLine[1].push (d[0]);
        }
        else
        {
            delayLine[0].push (l[i] + fastTanh (d[0] * q.fb));
            delayLine[1].push (r[i] + fastTanh (d[1] * q.fb));
        }
        l[i] = l[i] * dry + d[0] * wet;
        r[i] = r[i] * dry + d[1] * wet;
    }
}

// Eight-line feedback delay network with input diffusion and slow line modulation.
void FxChain::reverb (float* l, float* r, int n)
{
    static constexpr float lineMs[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.0f, 59.9f, 67.7f, 73.1f };
    static constexpr float apMs[8]   = { 4.77f, 3.59f, 12.73f, 9.30f, 5.17f, 3.89f, 11.93f, 8.91f };
    const auto& q = p->reverb;
    const float scale = (0.35f + 1.45f * q.size) * 0.001f * sr;
    const float damp = onePole (18000.0f * std::pow (0.07f, q.damp), sr), hp = onePole (140, sr);
    const float mix = clamp01 (q.mix + m[dRevMix]), dry = juce::jmin (1.0f, 2 - 2 * mix), wet = juce::jmin (1.0f, 2 * mix) * 0.9f;

    revPhase += 0.37f * (float) n / sr; revPhase -= std::floor (revPhase);
    float len[8], g[8];
    for (int k = 0; k < 8; ++k)
    {
        len[k] = lineMs[k] * scale + 6.0f + 5.0f * std::sin (kTau * (revPhase + (float) k * 0.125f));
        g[k] = std::pow (10.0f, -3.0f * len[k] / (q.decay * sr));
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

void FxChain::compressor (float* l, float* r, int n)
{
    const auto& q = p->comp;
    const float att = std::exp (-1.0f / (q.attack * 0.001f * sr)), rel = std::exp (-1.0f / (q.release * 0.001f * sr));
    const float slope = 1.0f - 1.0f / q.ratio, knee = 6.0f;
    for (int i = 0; i < n; ++i)
    {
        const float level = juce::Decibels::gainToDecibels (juce::jmax (std::abs (l[i]), std::abs (r[i])), -100.0f) - q.thresh;
        const float overDb = level <= -knee / 2 ? 0 : level >= knee / 2 ? level : (level + knee / 2) * (level + knee / 2) / (2 * knee);
        const float gr = overDb * slope;
        compEnv = gr + (compEnv - gr) * (gr > compEnv ? att : rel);
        const float g = std::pow (10.0f, (q.makeup - compEnv) * 0.05f);
        const float k = 1.0f + q.mix * (g - 1.0f);
        l[i] *= k; r[i] *= k;
    }
    gainReductionDb.store (compEnv, std::memory_order_relaxed);
}

void FxChain::widener (float* l, float* r, int n)
{
    const auto& q = p->widen;
    const float width = juce::jlimit (0.0f, 2.0f, q.width + 2.0f * m[dWidth]), haas = q.haas * 0.001f * sr;
    for (int i = 0; i < n; ++i)
    {
        const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * width;
        haasLine.push (mid - side);
        l[i] += q.mix * (mid + side - l[i]);
        r[i] += q.mix * (haasLine.read (haas) - r[i]);
    }
}
} // namespace ht
