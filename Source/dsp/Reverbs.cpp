#include "Reverbs.h"

namespace ht
{
namespace
{
constexpr float kTau = juce::MathConstants<float>::twoPi;
inline float onePole (float hz, float sr) noexcept { return 1.0f - std::exp (-kTau * juce::jmin (hz, sr * 0.45f) / sr); }
inline float decayGain (float samples, float seconds, float sr) noexcept { return std::pow (10.0f, -3.0f * samples / (seconds * sr)); }       // 60 dB down after that time

// What the algorithms are told. Each fills `early` and `tail`, two channels of each; some leave `early` at zero.
struct Ask { float size, decay, damp, character; int pitch; };
struct Out { float early[2][kFxChunk], tail[2][kFxChunk]; };
struct Space
{
    float sr = 44100;
    virtual ~Space() = default;
    virtual void prepare (float rate) = 0;
    virtual void reset() = 0;
    virtual void run (const float* l, const float* r, int n, const Ask&, Out&) = 0;
};

struct AllPass
{
    DelayLine line; float length = 100;
    void prepare (float samples, float most) { length = samples; line.prepare ((int) most + 8); }
    float run (float x, float g) noexcept { const float z = line.read (length), y = z - g * x; line.push (x + g * y); return y; }
    float run (float x, float g, float at) noexcept { const float z = line.read (at), y = z - g * x; line.push (x + g * y); return y; }
};
// Shifts in pitch with two read heads that take turns. ratio 2 is an octave up.
struct Shifter
{
    DelayLine line; float phase = 0, window = 3000;
    void prepare (float sr) { window = 0.075f * sr; line.prepare ((int) (window + 16)); }
    void reset() { line.clear(); phase = 0; }
    float run (float x, float ratio) noexcept
    {
        line.push (x); phase += (1 - ratio) / window; phase -= std::floor (phase); const float b = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        const float wa = 1 - std::abs (2 * phase - 1), wb = 1 - wa;
        return line.read (2 + phase * window) * std::sqrt (wa) + line.read (2 + b * window) * std::sqrt (wb);
    }
};
const float shifts[6][2] = { { 2, 2 }, { 1.498307f, 1.498307f }, { 2, 1.498307f }, { 4, 4 }, { 0.5f, 0.5f }, { 0.749154f, 0.749154f } };

// ---------------------------------------------------------------- Classic: an eight-line feedback network, unchanged since version 1
struct Classic : Space
{
    std::array<DelayLine, 8> fdn, diffuse; float fdnLp[8] = {}, revHp[2] = {}, revPhase = 0;
    void prepare (float r) override { sr = r; for (auto& d : fdn) d.prepare ((int) (0.16f * sr)); for (auto& d : diffuse) d.prepare ((int) (0.02f * sr)); reset(); }
    void reset() override { for (auto& d : fdn) d.clear(); for (auto& d : diffuse) d.clear(); for (auto& v : fdnLp) v = 0; revHp[0] = revHp[1] = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        static constexpr float lineMs[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.0f, 59.9f, 67.7f, 73.1f };
        static constexpr float apMs[8]   = { 4.77f, 3.59f, 12.73f, 9.30f, 5.17f, 3.89f, 11.93f, 8.91f };
        const float scale = (0.35f + 1.45f * q.size) * 0.001f * sr;
        const float damp = 1.0f - std::exp (-kTau * (18000.0f * std::pow (0.07f, q.damp)) / sr), hp = 1.0f - std::exp (-kTau * 140 / sr);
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
            out.tail[0][i] = o[0] - o[2] + o[4] - o[6] + 0.4f * (o[1] - o[5]); out.tail[1][i] = o[1] - o[3] + o[5] - o[7] + 0.4f * (o[2] - o[6]);
        }
    }
};

// ---------------------------------------------------------------- Room: the walls themselves. Echoes at the times and angles that a shoebox gives, then a short unmodulated tail
struct Room : Space
{
    static constexpr int kTaps = 18;
    DelayLine line; std::array<DelayLine, 8> fdn; float lp[8] = {}, wall[2] = {}, hp[2] = {}; struct Echo { float ms, gain, side; } echo[kTaps] = {};
    Room()
    {
        // Image sources of a room of 5.1 x 3.7 x 2.6 m, up to two bounces, nearest first
        struct V { float x, y, z; }; const V box { 5.1f, 3.7f, 2.6f }, from { 1.6f, 1.2f, 1.3f }, ear { 3.4f, 2.3f, 1.5f }; std::vector<Echo> all; const float direct = std::sqrt (juce::square (from.x - ear.x) + juce::square (from.y - ear.y) + juce::square (from.z - ear.z));
        for (int a = -2; a <= 2; ++a) for (int b = -2; b <= 2; ++b) for (int c = -1; c <= 1; ++c)
        {
            const int bounces = std::abs (a) + std::abs (b) + std::abs (c); if (bounces == 0 || bounces > 3) continue;
            auto image = [] (int k, float size, float at) { return (float) k * size + (k & 1 ? size - at : at); }; const V p { image (a, box.x, from.x) - ear.x, image (b, box.y, from.y) - ear.y, image (c, box.z, from.z) - ear.z };
            const float d = std::sqrt (p.x * p.x + p.y * p.y + p.z * p.z); all.push_back ({ (d - direct) / 0.343f, direct / d * std::pow (0.82f, (float) bounces), p.y / d });
        }
        std::sort (all.begin(), all.end(), [] (const Echo& a, const Echo& b) { return a.ms < b.ms; }); for (int i = 0; i < kTaps; ++i) echo[i] = all[(size_t) i];
    }
    void prepare (float r) override { sr = r; line.prepare ((int) (0.16f * sr)); for (auto& d : fdn) d.prepare ((int) (0.09f * sr)); reset(); }
    void reset() override { line.clear(); for (auto& d : fdn) d.clear(); std::fill (lp, lp + 8, 0.0f); wall[0] = wall[1] = hp[0] = hp[1] = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        static constexpr float ms[8] = { 11.3f, 13.7f, 15.1f, 17.9f, 19.3f, 22.7f, 25.3f, 29.9f };
        const float scale = 0.35f + 2.0f * q.size, near_ = 1 - 0.75f * q.character, far_ = 0.35f + 0.9f * q.character, damp = onePole (14000 * std::pow (0.09f, q.damp), sr), soft = onePole (9000 * std::pow (0.2f, q.damp), sr), low = onePole (90, sr);
        float len[8], g[8]; for (int k = 0; k < 8; ++k) { len[k] = ms[k] * scale * 0.001f * sr; g[k] = decayGain (len[k], juce::jmax (0.1f, q.decay), sr); }
        float at[kTaps], gl[kTaps], gr[kTaps]; for (int t = 0; t < kTaps; ++t) { at[t] = juce::jmin (echo[t].ms * scale * 0.55f * 0.001f * sr + 1, 0.155f * sr); const float a = (echo[t].side * 0.9f + 1) * 0.25f * juce::MathConstants<float>::pi; gl[t] = echo[t].gain * std::cos (a) * near_; gr[t] = echo[t].gain * std::sin (a) * near_; }
        for (int i = 0; i < n; ++i)
        {
            line.push (0.5f * (l[i] + r[i])); float a = 0, b = 0; for (int t = 0; t < kTaps; ++t) { const float x = line.read (at[t]); a += x * gl[t]; b += x * gr[t]; }
            wall[0] += soft * (a - wall[0]); wall[1] += soft * (b - wall[1]); hp[0] += low * (wall[0] - hp[0]); hp[1] += low * (wall[1] - hp[1]); a = wall[0] - hp[0]; b = wall[1] - hp[1]; out.early[0][i] = a * 0.9f; out.early[1][i] = b * 0.9f;
            float o[8], sum = 0; for (int k = 0; k < 8; ++k) { lp[k] += damp * (fdn[(size_t) k].read (len[k]) - lp[k]); o[k] = lp[k] * g[k]; sum += o[k]; }
            sum *= 0.25f; const float in[2] = { a / near_ * 0.45f, b / near_ * 0.45f }; for (int k = 0; k < 8; ++k) fdn[(size_t) k].push (in[k & 1] * (k & 2 ? -1.0f : 1.0f) + o[k] - sum);
            out.tail[0][i] = far_ * (o[0] + o[2] - o[5] + o[7]); out.tail[1][i] = far_ * (o[1] + o[3] - o[4] + o[6]);
        }
    }
};

// ---------------------------------------------------------------- Hall: sixteen long lines through a Hadamard matrix, slow diffusion before them, bass that outlasts the rest
struct Hall : Space
{
    std::array<DelayLine, 16> fdn; std::array<AllPass, 8> spread; DelayLine first[2]; float lp[16] = {}, bass[16] = {}, hp[2] = {}, wall[2] = {}, phase = 0; Shifter shift[2]; float back[2] = {}, below[2][4] = {}; AllPass after[4]; const bool shimmer;
    explicit Hall (bool withShimmer) : shimmer (withShimmer) {}
    void prepare (float r) override
    {
        sr = r; for (auto& d : fdn) d.prepare ((int) (0.27f * sr)); static constexpr float ms[8] = { 11.7f, 17.3f, 23.9f, 31.3f, 13.1f, 18.7f, 26.3f, 34.1f }; for (int i = 0; i < 8; ++i) spread[(size_t) i].prepare (ms[i] * 0.001f * sr, ms[i] * 0.0021f * sr);
        for (auto& d : first) d.prepare ((int) (0.2f * sr)); if (shimmer) { for (auto& s : shift) s.prepare (sr); static constexpr float am[4] = { 7.3f, 12.1f, 8.9f, 14.7f }; for (int i = 0; i < 4; ++i) after[i].prepare (am[i] * 0.001f * sr, am[i] * 0.001f * sr); } reset();
    }
    void reset() override { for (auto& d : fdn) d.clear(); for (auto& a : spread) a.line.clear(); for (auto& d : first) d.clear(); std::fill (lp, lp + 16, 0.0f); std::fill (bass, bass + 16, 0.0f); hp[0] = hp[1] = wall[0] = wall[1] = back[0] = back[1] = 0; for (auto& c : below) for (auto& v : c) v = 0; if (shimmer) { for (auto& s : shift) s.reset(); for (auto& a : after) a.line.clear(); } }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        static constexpr float ms[16] = { 47.3f, 53.9f, 59.3f, 64.1f, 69.7f, 74.9f, 80.3f, 85.7f, 90.1f, 95.9f, 101.3f, 106.7f, 112.9f, 118.3f, 124.1f, 131.7f };
        const float scale = 0.45f + 1.1f * q.size, damp = onePole ((shimmer ? 13000.0f : 7200.0f) * std::pow (0.09f, q.damp), sr), split = onePole (260, sr), low = onePole (shimmer ? 170.0f : 35.0f, sr), motion = shimmer ? 0.4f : q.character, soft = onePole (4200 * std::pow (0.3f, q.damp), sr);
        phase += (0.11f + 0.5f * motion) * (float) n / sr; phase -= std::floor (phase); float len[16], g[16], gb[16]; const float deep = (2.0f + 26.0f * motion) * sr / 48000;
        for (int k = 0; k < 16; ++k) { len[k] = ms[k] * scale * 0.001f * sr + deep * (1 + std::sin (kTau * (phase + (float) k * 0.0625f * 3))); g[k] = decayGain (len[k], q.decay, sr) * 0.25f; gb[k] = decayGain (len[k], q.decay * (shimmer ? 1.0f : 1.45f), sr) * 0.25f; }
        const float up = shimmer ? 2.6f * std::pow (q.character, 0.9f) * juce::jmin (1.0f, std::sqrt (3.0f * scale / q.decay)) : 0.0f, *ratio = shifts[juce::jlimit (0, 5, q.pitch)], under[2] = { onePole (juce::jmin (11000.0f, 17000 / ratio[0]), sr), onePole (juce::jmin (11000.0f, 17000 / ratio[1]), sr) };      // what would be shifted past the top is left out, or it would fold back and pile up
        static constexpr float tapL[5] = { 13.7f, 27.1f, 38.9f, 57.3f, 78.1f }, tapR[5] = { 17.9f, 23.3f, 43.7f, 51.1f, 83.9f }, tg[5] = { .5f, -.42f, .36f, .3f, -.24f };
        for (int i = 0; i < n; ++i)
        {
            float in[2] = { l[i], r[i] };
            for (int c = 0; c < 2; ++c)
            {
                if (up > 0) in[c] += up * back[c];              // ahead of the low cut: a shift leaves the very lowest rumble where it is, and it would go round for ever
                hp[c] += low * (in[c] - hp[c]); float x = in[c] - hp[c]; first[c].push (x);
                float e = 0; if (! shimmer) for (int t = 0; t < 5; ++t) e += tg[t] * first[c].read ((c == 0 ? tapL : tapR)[t] * scale * 0.001f * sr); wall[c] += soft * (e - wall[c]); out.early[c][i] = wall[c] * 0.8f;
                for (int a = 0; a < 4; ++a) { auto& s = spread[(size_t) (c * 4 + a)]; x = s.run (x, 0.62f, s.length * (0.6f + 1.4f * q.size)); }
                in[c] = x * 0.34f;
            }
            float o[16]; for (int k = 0; k < 16; ++k) { const float y = fdn[(size_t) k].read (len[k]); lp[k] += damp * (y - lp[k]); bass[k] += split * (lp[k] - bass[k]); o[k] = g[k] * lp[k] + (gb[k] - g[k]) * bass[k]; }
            float a = 0, b = 0; for (int k = 0; k < 16; k += 2) { const float s = k & 4 ? -4.0f : 4.0f; a += s * o[k]; b += s * o[k + 1]; }
            for (int h = 1; h < 16; h *= 2) for (int k = 0; k < 16; k += 2 * h) for (int j = k; j < k + h; ++j) { const float x = o[j], y = o[j + h]; o[j] = x + y; o[j + h] = x - y; }
            for (int k = 0; k < 16; ++k) fdn[(size_t) k].push (in[k & 1] * (k & 2 ? -1.0f : 1.0f) + o[k]);
            a *= 0.5f; b *= 0.5f; out.tail[0][i] = a; out.tail[1][i] = b;
            if (shimmer)
            {
                for (int c = 0; c < 2; ++c) { float& x = c == 0 ? a : b; for (float& v : below[c]) { v += under[c] * (x - v); x = v; } }
                back[0] = after[1].run (after[0].run (fastTanh (shift[0].run (a, ratio[0])), 0.6f), 0.6f); back[1] = after[3].run (after[2].run (fastTanh (shift[1].run (b, ratio[1])), 0.6f), 0.6f);
            }
        }
    }
};

// ---------------------------------------------------------------- Plate: Jon Dattorro's figure of eight (JAES 45/9, 1997). One tank whose two halves feed each other
struct Plate : Space
{
    AllPass in[4], first[2], second[2]; DelayLine one[2], two[2]; float band = 0, damp[2] = {}, cross[2] = {}, phase = 0, hp = 0;
    static constexpr float base = 29761;
    void prepare (float r) override
    {
        sr = r; const float s = sr / base; static constexpr float a[4] = { 142, 107, 379, 277 }; for (int i = 0; i < 4; ++i) in[i].prepare (a[i] * s, a[i] * s);
        for (int i = 0; i < 2; ++i) { first[i].prepare ((i == 0 ? 672.0f : 908.0f) * s, 1.8f * 950 * s); second[i].prepare ((i == 0 ? 1800.0f : 2656.0f) * s, 1.8f * 2660 * s); one[i].prepare ((int) (1.8f * 4460 * s)); two[i].prepare ((int) (1.8f * 3730 * s)); } reset();
    }
    void reset() override { for (auto& a : in) a.line.clear(); for (int i = 0; i < 2; ++i) { first[i].line.clear(); second[i].line.clear(); one[i].clear(); two[i].clear(); damp[i] = cross[i] = 0; } band = hp = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        const float s = sr / base * (0.45f + 1.0f * q.size), wide = onePole (15500 * std::pow (0.16f, q.damp), sr), lp = onePole (16500 * std::pow (0.12f, q.damp), sr), low = onePole (110, sr), round = (672 + 4453 + 1800 + 3720 + 908 + 4217 + 2656 + 3163) * 0.5f * s, g = std::sqrt (decayGain (round, q.decay, sr));
        phase += (0.3f + 1.1f * q.character) * (float) n / sr; phase -= std::floor (phase); const float deep = (1 + 15 * q.character) * sr / base, a0 = 672 * s + deep * std::sin (kTau * phase), a1 = 908 * s + deep * std::cos (kTau * phase);
        const float d1[2] = { 4453 * s, 4217 * s }, d2[2] = { 3720 * s, 3163 * s }, b[2] = { 1800 * s, 2656 * s };
        for (int i = 0; i < n; ++i)
        {
            float x = 0.5f * (l[i] + r[i]); hp += low * (x - hp); x -= hp; band += wide * (x - band); x = band; x = in[1].run (in[0].run (x, 0.75f), 0.75f); x = in[3].run (in[2].run (x, 0.625f), 0.625f);
            const float side = 0.30f * (l[i] - r[i]); float next[2];
            for (int h = 0; h < 2; ++h)
            {
                float y = first[h].run (x + (h == 0 ? side : -side) + g * cross[h ^ 1], -0.7f, h == 0 ? a0 : a1); one[h].push (y); y = one[h].read (d1[h]); damp[h] += lp * (y - damp[h]); y = second[h].run (damp[h] * g, 0.5f, b[h]); two[h].push (y); next[h] = two[h].read (d2[h]);
            }
            cross[0] = next[0]; cross[1] = next[1];
            auto t = [s] (const DelayLine& d, float at) { return d.read (at * s); };
            out.tail[0][i] = 0.6f * (t (one[1], 266) + t (one[1], 2974) - t (second[1].line, 1913) + t (two[1], 1996) - t (one[0], 1990) - t (second[0].line, 187) - t (two[0], 1066));
            out.tail[1][i] = 0.6f * (t (one[0], 353) + t (one[0], 3627) - t (second[0].line, 1228) + t (two[0], 2673) - t (one[1], 2111) - t (second[1].line, 335) - t (two[1], 121));
        }
    }
};

// ---------------------------------------------------------------- Chamber: all-passes inside all-passes, two loops, voiced for the middle, behind a firm early echo
struct Chamber : Space
{
    struct Nest { DelayLine line; AllPass inner[2]; float length = 0; float run (float x, float g, float s) noexcept { float z = line.read (length * s); for (auto& a : inner) z = a.run (z, g * 0.8f, a.length * s); const float y = z - g * x; line.push (x + g * y); return y; } };
    Nest nest[2][3]; DelayLine loop[2], first; float lp[2] = {}, hp[2] = {}, back[2] = {}, inHp = 0, inLp[2] = {};
    void prepare (float r) override
    {
        sr = r; static constexpr float ms[2][3][3] = { { { 35, 22, 8.3f }, { 39, 9.7f, 6.1f }, { 27, 16.1f, 5.3f } }, { { 37, 20.3f, 9.1f }, { 33, 11.3f, 6.7f }, { 29, 14.9f, 4.7f } } }; const float k = 0.001f * sr;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) { auto& e = nest[c][i]; e.length = ms[c][i][0] * k; e.line.prepare ((int) (e.length * 1.5f)); for (int a = 0; a < 2; ++a) e.inner[a].prepare (ms[c][i][a + 1] * k, ms[c][i][a + 1] * k * 1.5f); }
        for (auto& d : loop) d.prepare ((int) (0.03f * sr)); first.prepare ((int) (0.09f * sr)); reset();
    }
    void reset() override { for (auto& c : nest) for (auto& e : c) { e.line.clear(); for (auto& a : e.inner) a.line.clear(); } for (auto& d : loop) d.clear(); first.clear(); inHp = 0; for (int c = 0; c < 2; ++c) lp[c] = hp[c] = back[c] = inLp[c] = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        const float s = 0.45f + 0.95f * q.size, g = 0.30f + 0.38f * q.character, damp = onePole (6500 * std::pow (0.16f, q.damp), sr), low = onePole (190, sr), top = onePole (7000 * std::pow (0.22f, q.damp), sr), round = (0.111f + 0.021f) * s * sr, keep = decayGain (round, q.decay * 0.92f, sr);
        static constexpr float at[6] = { 9.1f, 12.7f, 14.3f, 19.9f, 23.1f, 31.7f }, eg[6] = { .9f, .55f, -.5f, .42f, -.34f, .26f };
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]), side = 0.4f * (l[i] - r[i]); inHp += low * (m - inHp); inLp[0] += top * (m - inHp - inLp[0]); inLp[1] += top * (inLp[0] - inLp[1]); const float x = inLp[1]; first.push (x);
            float e[2] = {}; for (int t = 0; t < 6; ++t) { const float y = eg[t] * first.read (at[t] * s * 0.001f * sr); e[0] += y * (t % 3 == 1 ? 0.45f : 1.0f); e[1] += y * (t % 3 == 2 ? 0.45f : 1.0f); } out.early[0][i] = e[0] * 0.8f; out.early[1][i] = e[1] * 0.8f;
            for (int c = 0; c < 2; ++c)
            {
                float y = (x + (c == 0 ? side : -side)) * 0.55f + keep * back[c ^ 1], taken = 0; for (int k = 0; k < 3; ++k) { y = nest[c][k].run (y, g, s); taken += y * (k == 1 ? -0.6f : 0.7f); }
                lp[c] += damp * (y - lp[c]); hp[c] += low * 0.5f * (lp[c] - hp[c]); loop[c].push (lp[c] - hp[c]); out.tail[c][i] = taken * 0.9f;
            }
            back[0] = loop[0].read (0.021f * s * sr); back[1] = loop[1].read (0.0233f * s * sr);
        }
    }
};

// ---------------------------------------------------------------- Spring: high notes travel along a coil more slowly than low ones. A long row of stretched all-passes in a loop does the same
struct Spring : Space
{
    static constexpr int kSprings = 3, kStages = 44;
    struct Coil { float z[kStages][16] = {}; int at = 0; DelayLine line; float lp[4] = {}, dc = 0, back = 0; } coil[kSprings]; float hp = 0, phase = 0, low[2] = {};
    void prepare (float r) override { sr = r; for (auto& c : coil) c.line.prepare ((int) (0.13f * sr)); reset(); }
    void reset() override { for (auto& c : coil) { for (auto& s : c.z) for (auto& v : s) v = 0; c.line.clear(); for (auto& v : c.lp) v = 0; c.dc = c.back = 0; } hp = low[0] = low[1] = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        const float g = 0.42f + 0.36f * q.character, ctop = juce::jmin (sr * 0.45f, 4600 * std::pow (0.42f, q.damp)), top = onePole (ctop * 1.7f, sr), hpk = onePole (95, sr); const int stretch = juce::jlimit (1, 15, juce::roundToInt (sr / (2 * 4600.0f)));
        static constexpr float ms[kSprings] = { 41.3f, 49.7f, 57.1f }, pan[kSprings] = { 0.2f, 0.85f, 0.5f }; phase += 0.7f * (float) n / sr; phase -= std::floor (phase);
        for (int i = 0; i < n; ++i) out.tail[0][i] = out.tail[1][i] = 0;
        float in[kFxChunk]; for (int i = 0; i < n; ++i) { const float x = 0.5f * (l[i] + r[i]); hp += hpk * (x - hp); in[i] = x - hp; }
        for (int s = 0; s < kSprings; ++s)
        {
            auto& c = coil[s]; const float len = ms[s] * (0.55f + 0.95f * q.size) * 0.001f * sr + 3 * std::sin (kTau * (phase + 0.33f * (float) s)), through = (float) (kStages * stretch) * (1 + g) / (1 - g) * 0.35f, keep = juce::jmin (0.96f, decayGain (len + through, q.decay * 1.35f, sr)), a = std::cos (pan[s] * kTau * 0.25f), b = std::sin (pan[s] * kTau * 0.25f);
            for (int i = 0; i < n; ++i)
            {
                float x = in[i] * (s == 1 ? -1.0f : 1.0f) + keep * c.back; const int at = c.at, from = (at - stretch) & 15;
                for (auto& z : c.z) { const float w = x - g * z[from], y = g * w + z[from]; z[at] = w; x = y; }
                c.at = (at + 1) & 15; for (auto& v : c.lp) { v += top * (x - v); x = v; } c.dc += 0.002f * (x - c.dc); x -= c.dc; c.line.push (x); c.back = -c.line.read (len);
                const float y = x + 0.5f * c.back; out.tail[0][i] += a * y; out.tail[1][i] += b * y;
            }
        }
    }
};

// ---------------------------------------------------------------- Gated and Bloom: no feedback at all. A few hundred scattered echoes under a drawn envelope: flat and cut off, or rising
struct Burst : Space
{
    static constexpr int kTaps = 150; const bool rising; DelayLine line[2]; AllPass pre[2][3], post[2][2]; float where[2][kTaps] = {}, sign[2][kTaps] = {}; float lp[2] = {}, hp[2] = {}, span = 0, again[2] = {}; int held[2][kTaps] = {};
    explicit Burst (bool bloom) : rising (bloom) { juce::Random r (bloom ? 11 : 7); for (int c = 0; c < 2; ++c) for (int t = 0; t < kTaps; ++t) { where[c][t] = ((float) t + r.nextFloat()) / (float) kTaps; sign[c][t] = r.nextBool() ? 1.0f : -1.0f; } }
    void prepare (float r) override
    {
        sr = r; static constexpr float a[2][3] = { { 3.1f, 7.7f, 12.9f }, { 3.7f, 6.9f, 14.3f } }, b[2][2] = { { 5.3f, 9.7f }, { 6.1f, 8.9f } }; const float k = 0.001f * sr; for (int c = 0; c < 2; ++c) { line[c].prepare ((int) (3.1f * sr) + kFxChunk); for (int i = 0; i < 3; ++i) pre[c][i].prepare (a[c][i] * k, a[c][i] * k); for (int i = 0; i < 2; ++i) post[c][i].prepare (b[c][i] * k, b[c][i] * k); } reset();
    }
    void reset() override { for (int c = 0; c < 2; ++c) { line[c].clear(); for (auto& a : pre[c]) a.line.clear(); for (auto& a : post[c]) a.line.clear(); lp[c] = hp[c] = again[c] = 0; } span = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        const float goal = juce::jlimit (0.05f, 3.0f, rising ? 0.10f + 0.36f * q.decay : 0.05f + 0.13f * q.decay) * (0.6f + 0.67f * q.size) * sr; if (span <= 0) span = goal; const float was = span; span += 0.02f * (goal - span); const bool moving = std::abs (goal - was) > 1;
        const float damp = onePole (15000 * std::pow (0.08f, q.damp), sr), low = onePole (120, sr), most = 3.05f * sr, g = 0.3f + 0.45f * (rising ? 0.6f : q.character), power = rising ? 1.0f + 3.0f * q.character : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            const float* in = c == 0 ? l : r; const float* other = c == 0 ? r : l; auto& d = line[c]; float wet[kFxChunk] = {};
            for (int i = 0; i < n; ++i) { float x = 0.8f * in[i] + 0.2f * other[i]; hp[c] += low * (x - hp[c]); x = x - hp[c] + again[c] * (rising ? 0.16f : 0.0f); for (auto& a : pre[c]) x = a.run (x, g); d.push (x); }
            auto add = [&] (float length, float w0, float w1)               // each echo is one straight run through memory
            {
                const float step = (w1 - w0) / (float) n;
                for (int t = 0; t < kTaps; ++t)
                {
                    const float at = where[c][t], e = rising ? std::pow (at, power) * juce::jmin (1.0f, (1 - at) * 14) : (1 - 0.35f * at) * juce::jmin (1.0f, (1 - at) * 30), amp = e * sign[c][t]; const int delay = juce::jmin ((int) most, 1 + (int) (at * length));
                    const int p = (d.pos - n - delay) & d.mask; const float* from = d.data.data() + p;
                    if (p + n > d.mask + 1) for (int i = 0; i < n; ++i) wet[i] += amp * (w0 + step * (float) (i + 1)) * d.data[(size_t) ((p + i) & d.mask)];
                    else if (juce::exactlyEqual (w0, w1)) { const float a = amp * w0; for (int i = 0; i < n; ++i) wet[i] += a * from[i]; }
                    else for (int i = 0; i < n; ++i) wet[i] += amp * (w0 + step * (float) (i + 1)) * from[i];
                }
            };
            if (moving) { add (was, 1, 0); add (span, 0, 1); } else add (span, 1, 1);
            const float level = rising ? 0.21f * std::sqrt (1 + 2 * power) * 0.62f : 0.15f;
            for (int i = 0; i < n; ++i) { float x = wet[i] * level; lp[c] += damp * (x - lp[c]); x = lp[c]; if (rising) { for (auto& a : post[c]) x = a.run (x, 0.55f); again[c] = x; } out.tail[c][i] = x; }
        }
    }
};

// ---------------------------------------------------------------- Cloud: grains of the last seconds, scattered in time, place and direction, washed through diffusers
struct Cloud : Space
{
    static constexpr int kGrains = 14; struct Grain { float pos = 0, inc = 1, phase = 1, step = 0, l = 0, r = 0; } grain[kGrains]; DelayLine line[2]; AllPass wash[2][4]; float wait = 0, lp[2] = {}, hp[2] = {}, back[2] = {}; juce::Random rng { 21 };
    void prepare (float r) override { sr = r; static constexpr float ms[2][4] = { { 19.3f, 27.1f, 41.9f, 58.7f }, { 21.7f, 30.3f, 38.1f, 63.1f } }; for (int c = 0; c < 2; ++c) { line[c].prepare ((int) (4.2f * sr)); for (int i = 0; i < 4; ++i) wash[c][i].prepare (ms[c][i] * 0.001f * sr, ms[c][i] * 0.001f * sr); } reset(); }
    void reset() override { for (auto& g : grain) g.phase = 1; for (int c = 0; c < 2; ++c) { line[c].clear(); for (auto& a : wash[c]) a.line.clear(); lp[c] = hp[c] = back[c] = 0; } wait = 0; }
    void run (const float* l, const float* r, int n, const Ask& q, Out& out) override
    {
        const float length = (0.06f + 0.34f * q.size) * sr, reach = juce::jlimit (0.1f, 3.2f, 0.12f + 0.4f * q.decay) * sr * (0.25f + 0.75f * q.character), damp = onePole (13000 * std::pow (0.09f, q.damp), sr), low = onePole (150, sr), again = juce::jlimit (0.0f, 0.72f, 0.12f + 0.13f * std::sqrt (q.decay) + 0.05f * q.decay);
        for (int i = 0; i < n; ++i)
        {
            const float x[2] = { l[i], r[i] }; for (int c = 0; c < 2; ++c) { const float y = x[c] + again * back[c]; hp[c] += low * (y - hp[c]); line[c].push (fastTanh ((y - hp[c]) * 0.7f) * 1.4286f); }
            if ((wait -= 1) <= 0)
            {
                wait = length / 7 * (0.6f + 0.8f * rng.nextFloat());
                for (auto& g : grain) if (g.phase >= 1)
                {
                    const bool reverse = rng.nextFloat() < 0.5f * q.character; const float a = (0.5f + (rng.nextFloat() - 0.5f) * (0.3f + 0.7f * q.character)) * kTau * 0.25f; const float oct = rng.nextFloat() < 0.35f * juce::jmax (0.0f, q.character - 0.35f) ? 2.0f : 1.0f;
                    g.inc = reverse ? 2.0f : 1 - oct; g.pos = 8 + rng.nextFloat() * reach + (g.inc < 0 ? length * (oct - 1) : 0.0f); g.phase = 0; g.step = 1 / (length * (0.7f + 0.6f * rng.nextFloat())); if (g.inc < 0) g.pos = juce::jmax (g.pos, 8 + 1.05f / g.step); g.l = std::cos (a); g.r = std::sin (a); break;       // pos: how far back. It grows when the grain runs backward
                }
            }
            float a = 0, b = 0; for (auto& g : grain) if (g.phase < 1) { const float w = g.phase * (1 - g.phase) * 4, e = w * w; a += e * g.l * line[0].read (g.pos); b += e * g.r * line[1].read (g.pos); g.pos += g.inc; g.phase += g.step; }
            float y[2] = { a * 0.62f, b * 0.62f }; for (int c = 0; c < 2; ++c) { lp[c] += damp * (y[c] - lp[c]); y[c] = lp[c]; for (auto& w : wash[c]) y[c] = w.run (y[c], 0.58f); } back[0] = y[1]; back[1] = y[0]; out.tail[0][i] = y[0]; out.tail[1][i] = y[1];
        }
    }
};
} // namespace

// ------------------------------------------------------------------ The impulse response
std::vector<float> ImpulseAsset::resampled (const float* x, int length, double rate, double newRate)
{
    const double step = rate / newRate; if (std::abs (step - 1) < 1.0e-9) return { x, x + length };
    // A windowed sinc with its corner at the lower of the two rates, read from a table
    constexpr int kZero = 16, kFine = 512; static const std::vector<float> table = []
    {
        std::vector<float> t ((size_t) (kZero * kFine) + 2, 0.0f); const double pi = juce::MathConstants<double>::pi;
        for (int i = 0; i < kZero * kFine; ++i) { const double d = (double) i / kFine; t[(size_t) i] = (float) ((i == 0 ? 1.0 : std::sin (pi * d) / (pi * d)) * (0.5 + 0.5 * std::cos (pi * d / kZero))); } return t;
    }();
    const int n = juce::jmax (1, (int) std::ceil (length / step)); std::vector<float> y ((size_t) n); const double scale = juce::jmin (1.0, 1 / step), reach = kZero / scale;
    for (int i = 0; i < n; ++i)
    {
        const double at = i * step; float sum = 0;
        for (int k = juce::jmax (0, (int) std::ceil (at - reach)), end = juce::jmin (length - 1, (int) (at + reach)); k <= end; ++k) { const auto d = (float) (std::abs (at - k) * scale * kFine); const auto j = (size_t) juce::jmin (kZero * kFine, (int) d); sum += x[k] * (table[j] + (d - (float) j) * (table[j + 1] - table[j])); }
        y[(size_t) i] = sum * (float) (scale * step);
    }
    return y;
}
std::shared_ptr<ImpulseAsset> ImpulseAsset::silent()
{
    std::shared_ptr<ImpulseAsset> out (new ImpulseAsset()); out->kernel[0].reserve (1); const float none = 0; std::vector<float> work; out->kernel[0].set (&none, 1, work); for (auto& r : out->run) r.prepare (1); return out;
}
std::shared_ptr<ImpulseAsset> ImpulseAsset::make (const std::vector<std::vector<float>>& data, const Cut& cut, double rate)
{
    if (data.empty() || data[0].empty()) return {};
    const int frames = (int) data[0].size(), a = juce::jlimit (0, frames - 1, (int) (cut.start * (float) frames)), b = juce::jlimit (juce::jmin (frames, a + 32), frames, (int) std::ceil (cut.end * (float) frames)), taps = juce::jmin (b - a, (int) (kLongest * rate));
    std::shared_ptr<ImpulseAsset> out (new ImpulseAsset()); std::vector<float> h[2], work; double energy = 0; out->channels = juce::jmin (2, (int) data.size());
    const int in = cut.start > 0 || cut.reverse ? juce::jmin (taps / 4, (int) (0.001 * rate)) : 0, off = juce::jmin (taps / 4, (int) ((b < frames || taps < b - a ? 0.02 : 0.002) * rate));      // a cut in the middle of the sound gets a short slope
    for (int c = 0; c < out->channels; ++c)
    {
        auto& y = h[c]; y.assign (data[(size_t) c].begin() + a, data[(size_t) c].begin() + a + taps); for (int i = 0; i < off; ++i) y[(size_t) (taps - 1 - i)] *= (float) i / (float) off;
        if (cut.reverse) std::reverse (y.begin(), y.end()); for (int i = 0; i < in; ++i) y[(size_t) i] *= (float) i / (float) in;
        for (float v : y) energy += (double) v * v;
    }
    energy /= out->channels; if (energy < 1.0e-14 || ! std::isfinite (energy)) return {};
    const float level = cut.normalize ? (float) (0.38 / std::sqrt (energy)) : 1.0f;                      // as loud as the other types
    for (int c = 0; c < out->channels; ++c) { for (auto& v : h[c]) v *= level; out->kernel[c].reserve (taps); out->kernel[c].set (h[c].data(), taps, work); }
    for (auto& r : out->run) r.prepare (taps);
    out->taps = taps; out->split = juce::jlimit (Kernel::from[1], Kernel::from[2], juce::roundToInt (0.08 * rate / Kernel::block[1]) * Kernel::block[1]); return out;       // what comes in the first 80 ms counts as early
}

// ------------------------------------------------------------------- The effect
struct ReverbFx::Impl
{
    float sr = 44100; std::array<std::unique_ptr<Space>, rvConvolution> spaces;
    Biquad eq[3]; float gain[3] = {};                      // of what the reverb adds, never of the dry sound
    int now = 0, before = -1; float fade = 1; bool fresh = true;
    DelayLine pre[2]; float preLength = -1, lowpass[2] = {}, wet[4] = { 1, 1, 1, 1 }; bool settled = false;          // wet: width, output, early, tail
    std::shared_ptr<ImpulseAsset> impulse, old, next;
    static constexpr float kFeed = 0.025f, kRing = 0.4f;   // seconds: a change moves the input over, and lets what the last one still holds ring on
    Impl()
    {
        spaces[rvClassic] = std::make_unique<Classic>(); spaces[rvRoom] = std::make_unique<Room>(); spaces[rvHall] = std::make_unique<Hall> (false); spaces[rvPlate] = std::make_unique<Plate>(); spaces[rvChamber] = std::make_unique<Chamber>();
        spaces[rvSpring] = std::make_unique<Spring>(); spaces[rvShimmer] = std::make_unique<Hall> (true); spaces[rvGated] = std::make_unique<Burst> (false); spaces[rvBloom] = std::make_unique<Burst> (true); spaces[rvCloud] = std::make_unique<Cloud>();
    }
    static void convolve (ImpulseAsset& a, const float* const* in, int n, Out& out, float from, float to)
    {
        float e[kFxChunk], t[kFxChunk];
        for (int c = 0; c < 2; ++c) { a.run[c].process (in[c], e, t, n, &a.kernel[juce::jmin (c, a.channels - 1)], a.split); for (int i = 0; i < n; ++i) { const float g = from + (to - from) * (float) (i + 1) / (float) n; out.early[c][i] += g * e[i]; out.tail[c][i] += g * t[i]; } }
    }
    // Splits the input between a new sound and the one before it. at: how far the change has come, 0..1 over kRing
    float share (const float* const* in, int n, float at, float (&fresh)[2][kFxChunk], float (&rest)[2][kFxChunk]) const
    {
        const float step = 1 / (kRing * sr); for (int i = 0; i < n; ++i) { at = juce::jmin (1.0f, at + step); const float t = juce::jmin (1.0f, at * kRing / kFeed), w = t * t * (3 - 2 * t); for (int c = 0; c < 2; ++c) { fresh[c][i] = in[c][i] * w; rest[c][i] = in[c][i] - fresh[c][i]; } }
        return at;
    }
    void run (int type, const float* const* in, int n, const Ask& q, Out& out)
    {
        for (int c = 0; c < 2; ++c) { std::fill (out.early[c], out.early[c] + n, 0.0f); std::fill (out.tail[c], out.tail[c] + n, 0.0f); }
        if (type != rvConvolution) { spaces[(size_t) type]->run (in[0], in[1], n, q, out); return; }
        if (next != nullptr && old == nullptr) { old = std::move (impulse); impulse = std::move (next); next = nullptr; for (auto& r : impulse->run) r.reset(); impulse->fade = old == nullptr ? 1.0f : 0.0f; }
        if (impulse == nullptr) return;
        if (old == nullptr) { convolve (*impulse, in, n, out, 1, 1); return; }
        float fresh[2][kFxChunk], rest[2][kFxChunk]; const float *a[2] = { fresh[0], fresh[1] }, *b[2] = { rest[0], rest[1] }; const float from = impulse->fade; impulse->fade = share (in, n, from, fresh, rest);
        convolve (*impulse, a, n, out, 1, 1); convolve (*old, b, n, out, 1 - from, 1 - impulse->fade); if (impulse->fade >= 1) old = nullptr;
    }
};

ReverbFx::ReverbFx() : FxUnit (fxReverb), impl (std::make_unique<Impl>()) {}
ReverbFx::~ReverbFx() = default;
void ReverbFx::prepare (float r) { auto& m = *impl; m.sr = r; for (auto& s : m.spaces) s->prepare (r); for (auto& d : m.pre) d.prepare ((int) (0.26f * r)); m.impulse = m.next = m.old = nullptr; reset(); }
void ReverbFx::reset()
{
    auto& m = *impl; if (! m.fresh) { m.spaces[(size_t) juce::jmin (m.now, (int) rvCloud)]->reset(); if (m.before >= 0) m.spaces[(size_t) juce::jmin (m.before, (int) rvCloud)]->reset(); }
    m.old = nullptr; if (m.impulse != nullptr) { for (auto& c : m.impulse->run) c.reset(); m.impulse->fade = 1; } for (auto& b : m.eq) b.reset(); for (auto& d : m.pre) d.clear(); m.before = -1; m.fade = 1; m.fresh = true; m.preLength = -1; m.lowpass[0] = m.lowpass[1] = 0; m.settled = false;
}
void ReverbFx::take (FxAsset::Ptr a)
{
    auto& m = *impl; auto i = std::static_pointer_cast<ImpulseAsset> (a); if (m.impulse == nullptr) { m.impulse = std::move (i); m.impulse->fade = 1; } else m.next = std::move (i);
}

void ReverbFx::process (float* l, float* r, int n, const float* q, double, int)
{
    auto& m = *impl; const int type = juce::jlimit (0, (int) kNumReverbs - 1, (int) q[rev::type]);
    const float mix = q[rev::mix], dry = juce::jmin (1.0f, 2 - 2 * mix), wet = juce::jmin (1.0f, 2 * mix) * 0.9f;
    if (m.fresh) { m.now = type; m.fresh = false; }
    else if (type != m.now && m.before < 0) { m.before = m.now; m.now = type; m.fade = 0; if (type != rvConvolution) m.spaces[(size_t) type]->reset(); else { m.old = nullptr; if (m.impulse != nullptr) for (auto& c : m.impulse->run) c.reset(); } }

    // Low below about 250 Hz, Mid around 1 kHz, High above about 4 kHz. A band at 0 dB is left out altogether
    for (int b = 0; b < 3; ++b)
        if (const float g = q[rev::low + b]; ! juce::exactlyEqual (g, m.gain[b]))
        {
            if (juce::exactlyEqual (m.gain[b], 0.0f)) m.eq[b].reset();
            m.gain[b] = g; if (b == 1) m.eq[1].peak (1000, 0.55f, g, m.sr); else m.eq[b].shelf (b == 0 ? 250.0f : 4000.0f, g, m.sr, b == 2);
        }

    float in[2][kFxChunk]; const float* from[2] = { l, r };
    const float goal = q[rev::pre] * 0.001f * m.sr; if (m.preLength < 0) m.preLength = goal;
    if (goal > 0.5f || m.preLength > 0.5f)
    {
        for (int i = 0; i < n; ++i) { m.pre[0].push (l[i]); m.pre[1].push (r[i]); m.preLength += 0.0006f * (goal - m.preLength); for (int c = 0; c < 2; ++c) in[c][i] = m.pre[c].read (m.preLength); }
        from[0] = in[0]; from[1] = in[1];
    }
    else for (int i = 0; i < n; ++i) { m.pre[0].push (l[i]); m.pre[1].push (r[i]); }

    static constexpr float even[kNumReverbs] = { 1, 1.0f, 1.05f, 0.64f, 0.71f, 0.72f, 1.7f, 0.6f, 0.62f, 2.0f, 1 };       // so that they are about as loud as each other
    const Ask ask { q[rev::size], q[rev::decay], q[rev::damp], q[rev::character], (int) q[rev::pitch] };
    auto level = [&q] (int k, int t) { const bool can = reverbInfo (t).balance; return k == 0 ? q[rev::width] : k == 1 ? juce::Decibels::decibelsToGain (q[rev::out]) : ! can ? 1.0f : k == 2 ? juce::jmin (1.0f, 1 - q[rev::balance]) : juce::jmin (1.0f, 1 + q[rev::balance]); };
    float w0[4], w1[4]; for (int k = 0; k < 4; ++k) { w1[k] = level (k, type); w0[k] = m.settled ? m.wet[k] : w1[k]; m.wet[k] = w1[k]; } m.settled = true;

    float fresh[2][kFxChunk], rest[2][kFxChunk]; const float fade0 = m.fade; if (m.before >= 0) { m.fade = m.share (from, n, m.fade, fresh, rest); from[0] = fresh[0]; from[1] = fresh[1]; }
    float a[kFxChunk], b[kFxChunk]; Out out; m.run (m.now, from, n, ask, out);
    auto damped = [&] (int t, float (&x)[2][kFxChunk]) { if (t == rvConvolution && q[rev::damp] > 0.001f) { const float k = onePole (20000 * std::pow (0.03f, q[rev::damp]), m.sr); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { m.lowpass[c] += k * (x[c][i] - m.lowpass[c]); x[c][i] = m.lowpass[c]; } } };
    auto join = [&] (const Out& o, int t, float (&x)[2][kFxChunk])
    {
        const bool plain = juce::exactlyEqual (w0[2], 1.0f) && juce::exactlyEqual (w1[2], 1.0f) && juce::exactlyEqual (w0[3], 1.0f) && juce::exactlyEqual (w1[3], 1.0f);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float f = (float) (i + 1) / (float) n; x[c][i] = t == rvClassic ? o.tail[c][i] : even[t] * (plain ? o.early[c][i] + o.tail[c][i] : o.early[c][i] * (w0[2] + f * (w1[2] - w0[2])) + o.tail[c][i] * (w0[3] + f * (w1[3] - w0[3]))); }
        damped (t, x);
    };
    float x[2][kFxChunk]; join (out, m.now, x);
    if (m.before >= 0)                                      // the last type rings on for a moment under the new one
    {
        float y[2][kFxChunk]; const float* last[2] = { rest[0], rest[1] }; m.run (m.before, last, n, ask, out); join (out, m.before, y);
        for (int i = 0; i < n; ++i) { const float w = 1 - (fade0 + (m.fade - fade0) * (float) (i + 1) / (float) n); for (int c = 0; c < 2; ++c) x[c][i] += w * y[c][i]; }
        if (m.fade >= 1) m.before = -1;
    }
    std::copy (x[0], x[0] + n, a); std::copy (x[1], x[1] + n, b);
    for (int k = 0; k < 3; ++k) if (! juce::exactlyEqual (m.gain[k], 0.0f)) for (int i = 0; i < n; ++i) { a[i] = m.eq[k].process (0, a[i]); b[i] = m.eq[k].process (1, b[i]); }
    if (! (juce::exactlyEqual (w0[0], 1.0f) && juce::exactlyEqual (w1[0], 1.0f) && juce::exactlyEqual (w0[1], 1.0f) && juce::exactlyEqual (w1[1], 1.0f)))
        for (int i = 0; i < n; ++i) { const float f = (float) (i + 1) / (float) n, side = (w0[0] + f * (w1[0] - w0[0])) * 0.5f * (a[i] - b[i]), mid = 0.5f * (a[i] + b[i]), g = w0[1] + f * (w1[1] - w0[1]); a[i] = g * (mid + side); b[i] = g * (mid - side); }
    for (int i = 0; i < n; ++i) { l[i] = l[i] * dry + wet * a[i]; r[i] = r[i] * dry + wet * b[i]; }
}
} // namespace ht
