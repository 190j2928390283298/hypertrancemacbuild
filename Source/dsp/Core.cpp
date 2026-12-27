#include "Core.h"

namespace ht
{
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;
    constexpr int K = EngineCore::kBands;
    inline float mixf (float a, float b, float t) noexcept { return a + (b - a) * t; }
    inline float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
    inline float smooth (float t) noexcept  { t = clamp01 (t); return t * t * (3 - 2 * t); }
    inline float fold (float v) noexcept    { v = std::abs (v); v = std::fmod (v, 2.0f); return v > 1 ? 2 - v : v; }        // turns back at the edges instead of sticking to them

    constexpr float kOdd[K]    = { 1, 3, 5, 7, 9, 11, 13, 17, 21, 27, 33, 41, 51, 63, 79, 99 };
    constexpr float kMetal[K]  = { 1, 1.483f, 2.297f, 2.756f, 3.404f, 4.181f, 5.404f, 6.277f, 7.711f, 8.933f, 11.34f, 13.82f, 17.1f, 22.3f, 28.7f, 37.9f };
    constexpr float kSeries[K] = { 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 16, 20, 24, 32, 40, 56 };
    constexpr float kVowel[4][5] = { { 310, 830, 2240, 3300, 4300 }, { 740, 1130, 2500, 3400, 4600 }, { 540, 1850, 2550, 3500, 4700 }, { 285, 2300, 3050, 3750, 4950 } };     // oo ah eh ee
    constexpr float kVowelLevel[4][5] = { { 1.0f, 0.60f, 0.22f, 0.12f, 0.06f }, { 1.0f, 0.85f, 0.42f, 0.25f, 0.12f }, { 0.9f, 0.80f, 0.60f, 0.35f, 0.18f }, { 0.8f, 0.75f, 0.70f, 0.50f, 0.25f } };

    inline float trimFor (float own, float other) noexcept { return own > 1.0e-9f ? std::sqrt (0.5f * (own + other) / own) : 1.0f; }

    // The feedback of each character: delay in cycles of the note, and its sign and strength
    constexpr float kLoop[4] = { 0.5f, 0.25f, 0.618f, 1.0f }, kLoopGain[4] = { -0.95f, 0.35f, 0.75f, 1.0f };
}

float EngineCore::dryLevel (float y, float amount) noexcept { return 1 - amount * smooth (y * 1.25f); }

std::array<EngineCore::Band, K> EngineCore::bands (float x, float y, float amount, float root, float shift) noexcept
{
    const float pos = clamp01 (x) * 3; const int a = juce::jmin (2, (int) pos); const float raw = pos - (float) a, t = mixf (raw, smooth (raw), 0.7f);     // rests a little on each character
    const float vowelPos = juce::jlimit (0.0f, 2.999f, (clamp01 (x) - 0.06f) / 0.54f * 3); const int va = (int) vowelPos; const float vt = vowelPos - (float) va;
    const float narrow = 0.35f * std::pow (6.5f, y), strength = amount * (0.55f + 2.3f * y);
    auto of = [&] (int kind, int k) -> Band
    {
        switch (kind)
        {
            case 0:  return { root * kOdd[k], std::pow (kOdd[k], -0.22f), juce::jlimit (2.0f, 34.0f, kOdd[k] * 2.2f) };
            case 1:
            {
                if (k == 0) return { root, 0.55f, 2.5f };
                const int f = (k - 1) / 3, side = (k - 1) % 3 - 1;      // each formant is three neighbours, for a broad and slightly uneven peak
                const float hz = kVowel[va][f] * std::pow (kVowel[va + 1 > 3 ? 3 : va + 1][f] / kVowel[va][f], vt), lev = mixf (kVowelLevel[va][f], kVowelLevel[juce::jmin (3, va + 1)][f], vt);
                return { hz * std::sqrt (shift) * (1 + 0.085f * (float) side), lev * (side == 0 ? 1.25f : 0.75f), 7.0f + (float) f * 2.5f };
            }
            case 2:  return { root * kMetal[k], 0.55f + 0.35f * std::sin ((float) k * 2.4f), 16.0f + (float) k * 2.6f };
            default: return { root * kSeries[k], 0.85f * std::pow (kSeries[k], -0.12f), juce::jlimit (6.0f, 70.0f, kSeries[k] * 5.5f) };
        }
    };
    std::array<Band, K> out;
    for (int k = 0; k < K; ++k)
    {
        const auto p = of (a, k), q = of (a + 1, k);
        auto& b = out[(size_t) k];
        b.hz = p.hz * std::pow (q.hz / p.hz, t);
        b.q = p.q * std::pow (q.q / p.q, t) * narrow;
        b.gain = mixf (p.gain, q.gain, t) * strength * clamp01 ((19000 - b.hz) / 5000);
    }
    return out;
}

juce::String EngineCore::describe (float x)
{
    static const char* names[] = { "Hollow", "Vocal", "Metallic", "Resonant" };
    const float pos = clamp01 (x) * 3; const int a = juce::jmin (2, (int) pos); const float t = pos - (float) a;
    if (t < 0.18f) return names[a];
    if (t > 0.82f) return names[a + 1];
    return juce::String (names[a]) + " > " + names[a + 1];
}

EngineCore::Spot EngineCore::orbit (int shape, double c) noexcept
{
    const float p = (float) (c - std::floor (c)) * kTau;
    switch (shape)
    {
        case 0:  return { std::cos (p), std::sin (p) };
        case 1:  return { std::sin (p), std::sin (2 * p) * 0.8f };
        case 2:  return { lfoValue (1, c), 0 };
        default: return { lfoValue (6, c), lfoValue (6, c * 0.83 + 41.7) };
    }
}

void EngineCore::prepare (double rate)
{
    sr = (float) rate;
    over.initProcessing (kFxChunk); overDry.initProcessing (kFxChunk);
    for (auto& d : line) d.prepare ((int) (0.09f * sr * 2));               // a whole cycle of the lowest note, at twice the rate
    reset();
}
void EngineCore::reset()
{
    over.reset(); overDry.reset();
    for (auto& c : ch) c = {};
    for (auto& d : line) d.clear();
    active = inPower = outPower = alive = delayLength = 0; match = tip = 1; for (int c = 0; c < 2; ++c) sideIn[c] = sideOut[c] = 0; fresh = true;
    for (auto& e : energy) e = 0;
    level = 0;
}

void EngineCore::process (float* l, float* r, int n, const Patch& patch, const float* m, float pitch, double bpm, double ppq, bool playing, int place)
{
    const auto& p = patch.core;
    const int wanted = p.place > 0.5f ? 1 : 0;
    if (active <= 0) placed = wanted;
    if (place != placed) return;
    const bool on = p.on > 0.5f && wanted == placed;                       // moving it fades it out here and in again there
    if (active <= 0 && ! on)
    {
        shownX.store (clamp01 (p.x), std::memory_order_relaxed); shownY.store (clamp01 (p.y), std::memory_order_relaxed);
        return;
    }
    const bool twice = doubleRate.load (std::memory_order_relaxed);
    if (twice != wasDouble) { reset(); wasDouble = twice; }

    // --- where we are -------------------------------------------------------
    const float dt = (float) n / sr;
    const double beats = choices::divisionBeats ((int) p.div);
    if (p.sync > 0.5f && playing) phase = ppq / beats;
    else phase += (double) dt * (p.sync > 0.5f ? bpm / (60.0 * beats) : (double) p.rate);
    const auto o = orbit ((int) p.orbit, phase);
    const float swing = p.motion * 0.5f, tx = fold (clamp01 (p.x + m[dCoreX]) + o.x * swing), ty = fold (clamp01 (p.y + m[dCoreY]) + o.y * swing);
    const float k = fresh ? 1.0f : 1 - std::exp (-dt / 0.025f);            // positions glide over about 25 ms
    x += k * (tx - x); y += k * (ty - y);
    const float amount = clamp01 (p.amount + m[dCoreAmt]), tune = std::exp2 ((p.tune + 24 * m[dCoreTune]) / 12);
    const float root = juce::jlimit (24.0f, 3000.0f, 440 * std::exp2 ((57 + (pitch - 57) * p.track - 69) / 12) * tune);
    const float rate = twice ? sr * 2 : sr;

    // --- coefficients -------------------------------------------------------
    const auto set = bands (x, y, amount, root, tune);
    alignas (16) float a1[2][K], a2[2][K], a3[2][K], kk[2][K], from[2][K], step[2][K];
    const int total = twice ? n * 2 : n;
    // The strongest resonator leans right and the next ones cannot quite make up for it, so both sides are trimmed to carry the same: the width stays, the lean goes.
    float carried[2] = {};
    for (int c = 0; c < 2; ++c) for (int b = 0; b < K; ++b) { const float w = b == 0 ? 0.0f : ((b & 1) != 0) == (c == 1) ? p.spread : -p.spread; const auto& s = set[(size_t) b]; carried[c] += juce::square (s.gain * (1 + 0.45f * w)) * 1.0f / s.q; }
    const float trim[2] = { trimFor (carried[0], carried[1]), trimFor (carried[1], carried[0]) };
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < K; ++b)
        {
            const float side = ((b & 1) != 0) == (c == 1) ? 1.0f : -1.0f, w = b == 0 ? 0.0f : p.spread;           // neighbours lean to opposite sides; the lowest stays in the middle
            const float hz = juce::jlimit (20.0f, rate * 0.40f, set[(size_t) b].hz * (1 + 0.028f * w * side));
            const float g = std::tan (juce::MathConstants<float>::pi * hz / rate), damp = 1 / juce::jlimit (0.7f, 140.0f, set[(size_t) b].q);
            a1[c][b] = 1 / (1 + g * (g + damp)); a2[c][b] = g * a1[c][b]; a3[c][b] = g * a2[c][b]; kk[c][b] = damp;
            const float goal = set[(size_t) b].gain * (1 + 0.45f * w * side) * trim[c];
            from[c][b] = fresh ? goal : gainNow[c][b]; step[c][b] = (goal - from[c][b]) / (float) total; gainNow[c][b] = goal;
        }
    const float pos = clamp01 (x) * 3; const int ia = juce::jmin (2, (int) pos); const float it = pos - (float) ia;
    const float loopGoal = juce::jlimit (4.0f, (float) line[0].mask - 4, rate / root * mixf (kLoop[ia], kLoop[ia + 1], it));
    if (delayLength <= 0) delayLength = loopGoal;
    const float heat = clamp01 (p.drive * 0.8f + p.drive * y * 0.7f + y * y * 0.25f), push = 1 + heat * heat * 26, back = 1 / std::pow (push, 0.72f);
    const float fbGoal = p.feedback * amount * (0.35f + 0.75f * y) * mixf (kLoopGain[ia], kLoopGain[ia + 1], it) * 1.15f, dryGoal = dryLevel (y, amount);
    const float dry0 = fresh ? dryGoal : dryNow, fb0 = fresh ? fbGoal : fbNow; dryNow = dryGoal; fbNow = fbGoal; fresh = false;
    const float lowCoef = 1 - std::exp (-kTau * 115 / rate), tiltCoef = 1 - std::exp (-kTau * 900 / rate), backCoef = 1 - std::exp (-kTau * juce::jmin (9000.0f, root * 14 + 1200) / rate), dcCoef = 1 - std::exp (-kTau * 18 / rate);
    const float bright = std::exp2 (p.tone * 1.6f), dark = 1 / bright;

    float dl[kFxChunk], dr[kFxChunk]; std::copy (l, l + n, dl); std::copy (r, r + n, dr);
    float inSide[2] = {}; for (int i = 0; i < n; ++i) { inSide[0] += l[i] * l[i]; inSide[1] += r[i] * r[i]; }
    const float inSum = inSide[0] + inSide[1];
    alive = inSum > 2.0e-8f * (float) n ? 1.0f : alive * std::exp (-dt / 0.25f);       // feedback dies away once nothing comes in, so it never drones on

    // --- sound --------------------------------------------------------------
    float* io[2] = { l, r };
    float* outer[2] = { l, r };                                            // the block keeps a pointer to this array, so it must not be io
    juce::dsp::AudioBlock<float> block (outer, 2, (size_t) n);
    if (twice) { auto up = over.processSamplesUp (block); io[0] = up.getChannelPointer (0); io[1] = up.getChannelPointer (1); }
    float peak[K] = {};
    const float len0 = delayLength; delayLength += (loopGoal - delayLength) * (1 - std::exp (-dt / 0.02f));
    for (int c = 0; c < 2; ++c)
    {
        auto& s = ch[c]; auto* d = io[c]; alignas (16) float gain[K], v[K];
        std::copy (from[c], from[c] + K, gain);
        const float* A1 = a1[c]; const float* A2 = a2[c]; const float* A3 = a3[c]; const float* D = kk[c]; const float* S = step[c];
        for (int i = 0; i < total; ++i)
        {
            const float t = (float) (i + 1) / (float) total, in = d[i];
            const float u = in + (fb0 + (fbGoal - fb0) * t) * alive * line[c].read (len0 + (delayLength - len0) * t);
            float sum = 0;
            for (int b = 0; b < K; ++b)
            {
                const float v3 = u - s.ic2[b], v1 = A1[b] * s.ic1[b] + A2[b] * v3, v2 = s.ic2[b] + A2[b] * s.ic1[b] + A3[b] * v3;
                s.ic1[b] = 2 * v1 - s.ic1[b]; s.ic2[b] = 2 * v2 - s.ic2[b];
                const float w = v1 * D[b] * push;                          // peak gain 1, whatever the width
                const float size = std::abs (w), more = 1 + size;
                v[b] = w * more / (more + w * w);          // saturates smoothly at 1; simple enough for the compiler to do four at a time
            }
            for (int b = 0; b < K; ++b) { gain[b] += S[b]; v[b] *= gain[b]; }
            for (int b = 0; b < K; ++b) sum += v[b];
            sum *= back;
            if ((i & 7) == 0) for (int b = 0; b < K; ++b) peak[b] = juce::jmax (peak[b], std::abs (v[b]) * back);

            s.back += backCoef * (sum - s.back); s.dc += dcCoef * (s.back - s.dc);
            line[c].push (fastTanh ((s.back - s.dc) * 1.1f));

            float out = in * (dry0 + (dryGoal - dry0) * t) + sum;
            // Body: below about 115 Hz the untouched low end takes over from the processed one
            s.low[0] += lowCoef * (in - s.low[0]);      s.low[1] += lowCoef * (s.low[0] - s.low[1]);
            s.wetLow[0] += lowCoef * (out - s.wetLow[0]); s.wetLow[1] += lowCoef * (s.wetLow[0] - s.wetLow[1]);
            out += p.body * (s.low[1] - s.wetLow[1]);
            s.tilt += tiltCoef * (out - s.tilt);
            d[i] = s.tilt * dark + (out - s.tilt) * bright;
        }
    }
    if (twice) over.processSamplesDown (block);
    if (twice && p.mix < 0.9999f) { float* plain[2] = { dl, dr }; juce::dsp::AudioBlock<float> b (plain, 2, (size_t) n); overDry.processSamplesUp (b); overDry.processSamplesDown (b); }

    // --- level --------------------------------------------------------------
    // Whatever the resonators do to the volume is taken out again slowly, so moving across the sphere changes the character and not the loudness.
    float outSide[2] = {}; for (int i = 0; i < n; ++i) { outSide[0] += l[i] * l[i]; outSide[1] += r[i] * r[i]; }
    const float outSum = outSide[0] + outSide[1];
    const float follow = 1 - std::exp (-dt / 0.12f);
    inPower += follow * (inSum / (float) n - inPower); outPower += follow * (outSum / (float) n - outPower);
    // The two sides are evened out as well. Which harmonics meet a resonator differs from side to side and note to note, so a sound that comes in centered goes out centered, and one that is panned stays panned.
    const float slow = 1 - std::exp (-dt / 0.2f), tip0 = tip;
    for (int c = 0; c < 2; ++c) { sideIn[c] += slow * (inSide[c] / (float) n - sideIn[c]); sideOut[c] += slow * (outSide[c] / (float) n - sideOut[c]); }
    if (inPower > 1.0e-7f) tip += (1 - std::exp (-dt / 0.03f)) * (juce::jlimit (0.25f, 4.0f, std::pow ((sideIn[0] + 1.0e-9f) * (sideOut[1] + 1.0e-9f) / ((sideIn[1] + 1.0e-9f) * (sideOut[0] + 1.0e-9f)), 0.25f)) - tip);
    const float match0 = match;
    const float even = (sideOut[0] * tip * tip + sideOut[1] / (tip * tip) + 1.0e-9f) / (sideOut[0] + sideOut[1] + 1.0e-9f);      // what that does to the loudness
    if (inPower > 1.0e-7f) match += (1 - std::exp (-dt / 0.03f)) * (juce::jlimit (0.05f, 3.5f, std::sqrt (inPower / juce::jmax (1.0e-9f, outPower * even))) - match);
    const float fade = (float) n / (0.008f * sr), active0 = active;
    active = on ? juce::jmin (1.0f, active + fade) : juce::jmax (0.0f, active - fade);
    const float gain = juce::Decibels::decibelsToGain (p.out);
    float top = 0, check = 0;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) (i + 1) / (float) n, g = gain * (match0 + (match - match0) * t), w = p.mix * (active0 + (active - active0) * t), k = tip0 + (tip - tip0) * t;
        auto soft = [] (float v) { const float a = std::abs (v); return a < 0.8f ? v : (v < 0 ? -1.0f : 1.0f) * (0.8f + 0.7f * fastTanh ((a - 0.8f) / 0.7f)); };       // sudden peaks round off before they get far
        l[i] = dl[i] + w * (soft (l[i] * g * k) - dl[i]); r[i] = dr[i] + w * (soft (r[i] * g / k) - dr[i]);
        top = juce::jmax (top, std::abs (l[i]), std::abs (r[i])); check += l[i] + r[i];
    }
    if (! std::isfinite (check)) { std::copy (dl, dl + n, l); std::copy (dr, dr + n, r); reset(); return; }

    shownX.store (x, std::memory_order_relaxed); shownY.store (y, std::memory_order_relaxed); shownHz.store (root, std::memory_order_relaxed);
    level.store (juce::jmax (top, level.load (std::memory_order_relaxed) * std::exp (-dt / 0.15f)), std::memory_order_relaxed);
    for (int b = 0; b < K; ++b)
    {
        auto& e = energy[(size_t) b]; e.store (juce::jmax (peak[b], e.load (std::memory_order_relaxed) * std::exp (-dt / 0.12f)), std::memory_order_relaxed);
    }
    if (active <= 0) reset();
}
} // namespace ht
