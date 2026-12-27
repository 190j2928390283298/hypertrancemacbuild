#include "Sampler.h"
#include "Primitives.h"

namespace ht
{
namespace
{
    constexpr float kPi = juce::MathConstants<float>::pi;
    inline float clamp01 (float v) noexcept   { return juce::jlimit (0.0f, 1.0f, v); }
    inline float ratio (float semis) noexcept { return std::exp2 (semis * (1.0f / 12.0f)); }

    // Four-point curve through the recording. x may run a little past either end: there is silence there.
    inline float look (const float* d, int size, double x) noexcept
    {
        if (x <= -1.0 || x >= (double) size) return 0;
        const int i = (int) std::floor (x); const float t = (float) (x - i); const float* p = d + i;
        const float c1 = 0.5f * (p[1] - p[-1]), c2 = p[-1] - 2.5f * p[0] + 2.0f * p[1] - 0.5f * p[2], c3 = 0.5f * (p[2] - p[-1]) + 1.5f * (p[0] - p[1]);
        return ((c3 * t + c2) * t + c1) * t + p[0];
    }
    inline int levelFor (float inc, int levels) noexcept
    {
        const float a = std::abs (inc); int lv = 0; while (lv + 1 < levels && a > 1.3f * (float) (1 << lv)) ++lv; return lv;
    }

    // Grain shapes: Hann, Triangle, Flat top, Strike (fast in, slow out), Swell (slow in, fast out)
    constexpr int kWindow = 256;
    struct Windows
    {
        std::array<std::array<float, kWindow + 2>, 5> w; float power[5];
        Windows()
        {
            for (int k = 0; k < 5; ++k)
            {
                double sum = 0;
                for (int i = 0; i <= kWindow + 1; ++i)
                {
                    const float t = juce::jmin (1.0f, (float) i / kWindow); float v = 0;
                    auto strike = [] (float x) { return juce::jmin (1.0f, x / 0.03f) * std::exp (-5.0f * x) * juce::jmin (1.0f, (1 - x) / 0.1f); };
                    switch (k)
                    {
                        case 0:  v = 0.5f - 0.5f * std::cos (2 * kPi * t); break;
                        case 1:  v = 1 - std::abs (2 * t - 1); break;
                        case 2:  { const float edge = juce::jmin (1.0f, juce::jmin (t, 1 - t) / 0.12f); v = 0.5f - 0.5f * std::cos (kPi * edge); break; }
                        case 3:  v = strike (t); break;
                        default: v = strike (1 - t); break;
                    }
                    w[(size_t) k][(size_t) i] = v; if (i < kWindow) sum += v * v;
                }
                power[k] = (float) (sum / kWindow);
            }
        }
    };
    const Windows& windows() { static const Windows w; return w; }
}

// ------------------------------------------------------------------ Sample
SampleData::Ptr SampleData::create (const juce::AudioBuffer<float>& b, double r, const juce::String& n, const juce::String& p, int depth)
{
    windows();                                            // so that the audio thread never has to make them
    auto s = std::make_shared<SampleData>();
    s->bits = depth > 16 ? 24 : 16; s->name = n; s->path = p; s->rate = r > 0 ? r : 44100; s->frames = b.getNumSamples(); s->channels = juce::jlimit (1, 2, b.getNumChannels());
    if (s->channels == 2 && b.getNumChannels() >= 2)      // the same on both sides: one is enough
        if (s->frames > 0 && std::memcmp (b.getReadPointer (0), b.getReadPointer (1), sizeof (float) * (size_t) s->frames) == 0) s->channels = 1;

    static const auto tap = []                            // half-band low-pass, 47 taps
    {
        std::array<float, 47> h {}; double sum = 0;
        for (int i = 0; i < 47; ++i) { const double x = i - 23, w = 0.42 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / 24) + 0.08 * std::cos (2 * juce::MathConstants<double>::pi * x / 24); h[(size_t) i] = (float) (w * (i == 23 ? 0.46 : std::sin (juce::MathConstants<double>::pi * 0.46 * x) / (juce::MathConstants<double>::pi * x))); sum += h[(size_t) i]; }
        for (auto& v : h) v = (float) (v / sum);
        return h;
    }();
    for (int c = 0; c < s->channels; ++c)
    {
        auto& all = s->level[(size_t) c];
        std::vector<float> first ((size_t) (s->frames + 2 * kPad), 0.0f); std::copy (b.getReadPointer (c), b.getReadPointer (c) + s->frames, first.begin() + kPad); all.push_back (std::move (first));
        while (all.size() < 6 && (int) all.back().size() - 2 * kPad > 128)
        {
            const auto& from = all.back(); const int len = (int) from.size() - 2 * kPad, half = (len + 1) / 2; const float* d = from.data() + kPad;
            std::vector<float> to ((size_t) (half + 2 * kPad), 0.0f);
            for (int i = 0; i < half; ++i)
            {
                float v = 0; const int centre = 2 * i;
                if (centre >= 23 && centre + 23 < len) for (int k = 0; k < 47; ++k) v += tap[(size_t) k] * d[centre - 23 + k];
                else for (int k = 0; k < 47; ++k) { const int at = centre - 23 + k; if (at >= 0 && at < len) v += tap[(size_t) k] * d[at]; }
                to[(size_t) (i + kPad)] = v;
            }
            all.push_back (std::move (to));
        }
    }
    s->peaks.resize ((size_t) kPeaks);
    for (int i = 0; i < kPeaks; ++i)
    {
        const int a = (int) ((juce::int64) s->frames * i / kPeaks), z = juce::jmin (s->frames, juce::jmax (a + 1, (int) ((juce::int64) s->frames * (i + 1) / kPeaks))); float lo = 0, hi = 0;
        for (int c = 0; c < s->channels; ++c) for (int k = a; k < z; ++k) { const float v = b.getSample (c, k); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        s->peaks[(size_t) i] = { lo, hi };
    }
    return s;
}
size_t SampleData::bytes() const { size_t n = 0; for (const auto& c : level) for (const auto& l : c) n += l.size() * sizeof (float); return n; }

// ------------------------------------------------------------------- Voice
SampleVoice::Region SampleVoice::region (const Zone& z, const Patch::Smp& p)
{
    const double len = z.sample->frames; float s = z.own ? z.start : p.start, e = z.own ? z.end : p.end, a = z.own ? z.loopA : p.loopFrom, b = z.own ? z.loopB : p.loopTo;
    if (e < s) std::swap (s, e);
    if (b < a) std::swap (a, b);
    if (p.reverse > 0.5f && p.mode < 1.5f) { const float s0 = s, a0 = a; s = 1 - e; e = 1 - s0; a = 1 - b; b = 1 - a0; }      // played backwards, the end comes first
    Region r { s * len, e * len, a * len, b * len };
    r.e = juce::jmin (len, juce::jmax (r.e, r.s + 32)); r.s = juce::jmax (0.0, juce::jmin (r.s, r.e - 32));
    r.a = juce::jlimit (r.s, r.e, r.a); r.b = juce::jlimit (r.s, r.e, r.b);
    if (r.b - r.a < 16) { r.b = juce::jmin (r.e, r.a + 16); r.a = juce::jmax (r.s, r.b - 16); }
    return r;
}

void SampleVoice::start (const SampleSet::Ptr& s, int note, float vel, const Patch::Smp& p, const Moves& m, juce::Random& rng, int turn)
{
    const bool cut = busy(); const float cutL = lastL + restL, cutR = lastR + restR;
    restL = cut ? cutL : 0; restR = cut ? cutR : 0; lastL = lastR = 0;
    set = s; numLayers = 0; released = stopping = false; fade = 1; scan = 0; nextLayer = 0; remains = 1.0e9;
    for (auto& g : grain) g.phase = 1;

    grainsOn = 0;
    if (set == nullptr) return;

    const int v = juce::jlimit (1, 127, juce::roundToInt (vel * 127)); int fits[64], n = 0;
    for (int i = 0; i < (int) set->zones.size() && n < 64; ++i) if (set->zones[(size_t) i].holds (note, v)) fits[n++] = i;
    if (n == 0) return;
    if (p.layer > 0.5f) { const int one = p.layer > 1.5f ? rng.nextInt (n) : turn % n; fits[0] = fits[one]; n = 1; }        // take turns, or any one of them
    for (auto& o : offset) o = rng.nextFloat() * 2 - 1;
    offset[0] = p.uni > 1.5f ? offset[0] : 0;
    for (int k = 0; k < juce::jmin (n, kSmpLayers); ++k)
    {
        auto& l = layer[numLayers++]; l.index = fits[k]; l.zone = &set->zones[(size_t) fits[k]];
        const auto r = region (*l.zone, p); const double span = r.e - r.s, first = (double) clamp01 (p.pos + m.place) * juce::jmax (0.0, span - 64);
        for (int u = 0; u < kSmpUnison; ++u)
        {
            const double away = u == 0 ? 0.0 : (double) (p.uPos * p.uPos * rng.nextFloat()) * juce::jmin (span * 0.5, 0.5 * l.zone->sample->rate);       // up to half a second apart
            auto& h = l.head[u]; h.pos = r.s + juce::jmin (first + away, span - 1); h.dir = 1; h.done = u >= (int) p.uni; h.in = h.pos < 1.0 ? 1.0f : 0.0f; h.amp = 1;
        }
    }
    for (int u = 0; u < kSmpUnison; ++u) wait[u] = u == 0 ? 0.0 : -1.0;       // -1: chosen when the rate of the grains is known
}

void SampleVoice::render (float* l, float* r, int n, const Patch::Smp& p, const Moves& m, float note, float key, double engineRate, double bpm, juce::Random& rng, int elsewhere)
{
    std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f);
    if (busy())
    {
        const int uni = juce::jlimit (1, kSmpUnison, (int) p.uni);
        const float det = clamp01 (p.detune + m.detune), width = clamp01 (p.spread + m.spread);
        float weight[kSmpUnison], energy = 0, gl[kSmpUnison], gr[kSmpUnison], semis[kSmpUnison];
        for (int u = 0; u < uni; ++u)
        {
            const float x = uni == 1 ? 0.0f : 2.0f * (float) u / (float) (uni - 1) - 1.0f; const bool centre = std::abs (x) < 1.01f / (float) uni;
            weight[u] = centre ? 1.0f : 0.05f + 0.95f * p.blend; energy += weight[u] * weight[u];
            semis[u] = x * (0.6f + 0.4f * std::abs (x)) * det * det + offset[u] * p.uPitch * p.uPitch * (uni > 1 ? 1.0f : 0.0f) + m.pitch + p.oct * 12 + p.semi + p.fine * 0.01f;
            const float a = (unisonSide (u, uni, x) * width + 1) * 0.25f * kPi; gl[u] = std::cos (a) * 1.4142f; gr[u] = std::sin (a) * 1.4142f;
        }
        const float norm = 1.0f / std::sqrt (energy); for (int u = 0; u < uni; ++u) { gl[u] *= weight[u] * norm; gr[u] *= weight[u] * norm; }

        if (p.mode > 1.5f) playGrains (l, r, n, p, m, semis, gl, gr, uni, note, key, engineRate, bpm, rng, elsewhere);
        else
        {
            bool any = false; remains = 0;
            for (int k = 0; k < numLayers; ++k)
            {
                auto& q = layer[k]; const auto& z = *q.zone; float inc[kSmpUnison];
                const float base = note - key + p.track * (key - (float) z.root) + z.tune * 0.01f;
                for (int u = 0; u < uni; ++u) inc[u] = (float) (z.sample->rate / engineRate) * ratio (juce::jlimit (-96.0f, 72.0f, base + semis[u]));
                const float g = juce::Decibels::decibelsToGain (z.gain), a = (z.pan + 1) * 0.25f * kPi;
                playHeads (l, r, n, p, inc, gl, gr, uni, g * std::cos (a) * 1.4142f, g * std::sin (a) * 1.4142f, q, engineRate);
                const auto area = region (z, p); const bool loops = p.mode > 0.5f && ! (released && p.tail > 0.5f);
                for (int u = 0; u < uni; ++u) if (! q.head[u].done) { any = true; remains = juce::jmax (remains, loops ? 1.0e9 : (area.e - q.head[u].pos) / juce::jmax (1.0e-9, inc[u] * engineRate)); }
            }
            if (! any) numLayers = 0;
        }
        if (stopping)
        {
            const float step = 1.0f / (float) (0.006 * engineRate);
            for (int i = 0; i < n; ++i) { fade = juce::jmax (0.0f, fade - step); l[i] *= fade; r[i] *= fade; }
            if (fade <= 0) numLayers = 0;
        }
        lastL = l[n - 1]; lastR = r[n - 1];
    }
    if (std::abs (restL) + std::abs (restR) > 1.0e-5f)
    {
        const float k = (float) std::exp (-1.0 / (0.0015 * engineRate));
        for (int i = 0; i < n; ++i) { restL *= k; restR *= k; l[i] += restL; r[i] += restR; }
    }
    else restL = restR = 0;
}

void SampleVoice::playHeads (float* l, float* r, int n, const Patch::Smp& p, const float* inc, const float* gl, const float* gr, int uni, float zl, float zr, Layer& q, double engineRate)
{
    const auto& s = *q.zone->sample; const auto g = region (*q.zone, p);
    const bool backwards = p.reverse > 0.5f, loops = p.mode > 0.5f && ! (released && p.tail > 0.5f), bounce = p.pingpong > 0.5f, stereo = s.channels > 1;
    const double span = g.b - g.a, top = s.frames - 1; const float quick = 1.0f / (float) (0.0012 * engineRate);
    double cross = juce::jmin (0.5 * span, (double) (p.xfade * p.xfade) * 0.5 * span); if (bounce) cross = 0;
    const bool before = g.a >= cross;                         // is there enough in front of the loop to blend from? Otherwise the loop's own beginning is used and it turns round a little earlier

    for (int u = 0; u < uni; ++u)
    {
        auto& h = q.head[u]; if (h.done) continue;
        const int lv = levelFor (inc[u], s.levels()), size = s.size (lv); const double scale = 1.0 / (1 << lv);
        const float* dl = s.data (0, lv); const float* dr = s.data (1, lv);
        const float a = gl[u] * zl, b = gr[u] * zr, tail = juce::jmax (8.0f, (float) (0.003 * engineRate) * inc[u]);
        auto place = [&] (double x) { return (backwards ? top - x : x) * scale; };
        float amp = 1;
        for (int i = 0; i < n; ++i)
        {
            float x, y;
            const double at = place (h.pos); x = look (dl, size, at); y = stereo ? look (dr, size, at) : x;
            amp = 1;
            if (loops && h.pos < g.b)
            {
                if (const double left = g.b - h.pos; left < cross && h.dir > 0)
                {
                    const float t = (float) (1 - left / cross); const double other = place (before ? h.pos - span : g.a + (h.pos - (g.b - cross)));
                    const float in = before ? t : std::sin (t * 0.5f * kPi), out = before ? 1 - t : std::cos (t * 0.5f * kPi);        // the same music on both sides of a sustained loop adds up evenly; unrelated sounds need equal power
                    const float x2 = look (dl, size, other), y2 = stereo ? look (dr, size, other) : x2;
                    x = x * out + x2 * in; y = y * out + y2 * in;
                }
            }
            else if (const double left = g.e - h.pos; left < tail) amp = juce::jmax (0.0f, (float) left / tail);
            if (h.in < 1) { amp *= h.in; h.in = juce::jmin (1.0f, h.in + quick); }
            l[i] += x * a * amp; r[i] += y * b * amp;

            h.pos += h.dir * (double) inc[u];
            if (loops)
            {
                if (bounce)
                {
                    if (h.dir > 0 && h.pos >= g.b) { h.pos = 2 * g.b - h.pos; h.dir = -1; }
                    if (h.dir < 0 && h.pos <= g.a) { h.pos = 2 * g.a - h.pos; h.dir = 1; }
                    h.pos = juce::jlimit (g.s, g.e, h.pos);
                }
                else if (h.pos >= g.b)
                {
                    const double back = before ? span : span - cross;
                    h.pos -= back; if (h.pos >= g.b || h.pos < 0) h.pos = g.a + (before ? 0.0 : cross);       // the loop was moved while it played
                }
            }
            else
            {
                if (h.dir < 0) h.dir = 1;
                if (h.pos >= g.e) { h.done = true; break; }
            }
        }
        h.amp = amp;
    }
}

void SampleVoice::playGrains (float* l, float* r, int n, const Patch::Smp& p, const Moves& m, const float* semis, const float* gl, const float* gr, int uni, float note, float key, double engineRate, double bpm, juce::Random& rng, int elsewhere)
{
    const auto& win = windows(); const int shape = juce::jlimit (0, 4, (int) p.window); const auto& w = win.w[(size_t) shape];
    const double size = 0.001 * juce::jlimit (4.0, 1000.0, (double) p.size * std::exp2 (3.0 * m.size));                                             // seconds
    double hz = p.sync > 0.5f ? bpm / (60.0 * choices::divisionBeats ((int) p.div)) : (double) p.dens; hz = juce::jlimit (0.05, 400.0, hz * std::exp2 (4.0 * m.density));
    hz = juce::jmin (hz, (double) kSmpGrains / (juce::jmax (1, uni) * size));                                                                        // never more grains than there is room for
    const double period = engineRate / hz; const float overlap = (float) (hz * size) * (float) numLayers;
    const float gain = 1.0f / std::sqrt (juce::jmax (1.0f, overlap * win.power[shape] * 1.6f)) * (numLayers > 1 ? std::sqrt ((float) numLayers) : 1.0f);
    const float spray = clamp01 (p.spray + m.spray), pitchy = clamp01 (p.grainPitch + m.grainPitch), speed = p.speed + 4 * m.speed;

    for (int u = 0; u < uni; ++u)
    {
        if (wait[u] < 0) wait[u] = rng.nextFloat() * period;
        while (wait[u] < n)
        {
            const int when = juce::jmax (0, (int) wait[u]);
            wait[u] += juce::jmax (1.0, period * (1 + p.jitter * (rng.nextFloat() * 1.8f - 0.9f)));
            Grain* g = nullptr; for (auto& q : grain) if (q.phase >= 1) { g = &q; break; }
            if (g == nullptr || elsewhere + grainsOn >= kGrainLimit) continue;
            const int k = nextLayer++ % numLayers; const auto& z = *layer[k].zone; const auto& s = *z.sample; const auto area = region (z, p); const double span = area.e - area.s;
            double at = (double) clamp01 (p.pos) + m.place + scan * s.rate / span; if (k == 0) shownScan = (float) ((area.s + (at - std::floor (at)) * span) / s.frames);
            at += spray * spray * (rng.nextFloat() - 0.5f); at -= std::floor (at);
            const bool back = p.dir > 1.5f ? rng.nextBool() : p.dir > 0.5f;
            const float pitch = note - key + p.track * (key - (float) z.root) + z.tune * 0.01f + semis[u] + pitchy * pitchy * 24 * (rng.nextFloat() * 2 - 1);
            const float inc = (float) (s.rate / engineRate) * ratio (juce::jlimit (-96.0f, 72.0f, pitch));
            const float pan = juce::jlimit (-1.0f, 1.0f, z.pan + p.grainPan * (rng.nextFloat() * 2 - 1)), a = (pan + 1) * 0.25f * kPi, loud = gain * juce::Decibels::decibelsToGain (z.gain);
            g->layer = (juce::uint8) k; g->level = (juce::uint8) levelFor (inc, s.levels()); g->inc = back ? -inc : inc; g->step = (float) (1.0 / juce::jmax (8.0, size * engineRate));
            g->pos = area.s + at * span - 0.5 * size * engineRate * g->inc;                    // its middle is at the chosen place
            g->phase = -(float) when * g->step; g->l = gl[u] * loud * std::cos (a) * 1.4142f; g->r = gr[u] * loud * std::sin (a) * 1.4142f; ++grainsOn;
        }
        wait[u] -= n;
    }
    scan += speed * n / engineRate;
    if (std::abs (scan) > 1.0e5) scan = 0;

    int on = 0;
    for (auto& g : grain)
    {
        if (g.phase >= 1) continue;
        const auto& s = *layer[g.layer < numLayers ? g.layer : 0].zone->sample; const int size_ = s.size (g.level); const double scale = 1.0 / (1 << g.level);
        const float* dl = s.data (0, g.level); const float* dr = s.data (1, g.level); const bool stereo = s.channels > 1; const double wrap = s.frames;
        int i = 0; if (g.phase < 0) { const int skip = juce::roundToInt (-g.phase / g.step); i = juce::jmin (n, skip); g.phase = skip > n ? g.phase + (float) n * g.step : 0.0f; if (i == n) { ++on; continue; } }
        for (; i < n && g.phase < 1; ++i)
        {
            const float at = g.phase * kWindow; const int j = (int) at; const float v = w[(size_t) j] + (at - (float) j) * (w[(size_t) j + 1] - w[(size_t) j]);
            if (g.pos >= wrap) g.pos -= wrap; else if (g.pos < 0) g.pos += wrap;               // over the end and in again at the beginning
            const double x = g.pos * scale; const float a = look (dl, size_, x), b = stereo ? look (dr, size_, x) : a;
            l[i] += a * v * g.l; r[i] += b * v * g.r; g.pos += g.inc; g.phase += g.step;
        }
        if (g.phase < 1) ++on;
    }
    grainsOn = on;
}

void SampleVoice::show (SampleView& v, bool backwards) const
{
    int n = 0; auto put = [&] (double at, float light) { if (n < SampleView::kHeads) { v.place[(size_t) n].store ((float) at, std::memory_order_relaxed); v.light[(size_t) n].store (light, std::memory_order_relaxed); ++n; } };
    if (busy() && set != nullptr)
    {
        const bool grains = grainsOn > 0;
        for (const auto& g : grain) if (grains && g.phase >= 0 && g.phase < 1) put (g.pos / layer[g.layer < numLayers ? g.layer : 0].zone->sample->frames, 0.5f - 0.5f * std::cos (2 * kPi * g.phase));
        if (! grains) for (int k = 0; k < numLayers; ++k) for (int u = 0; u < kSmpUnison; ++u) if (const auto& h = layer[k].head[u]; ! h.done) { const double at = h.pos / layer[k].zone->sample->frames; put (backwards ? 1 - at : at, h.amp); }
        v.zone.store (layer[0].index, std::memory_order_relaxed); v.scan.store (shownScan, std::memory_order_relaxed);
    }
    v.count.store (n, std::memory_order_relaxed);
}
} // namespace ht
