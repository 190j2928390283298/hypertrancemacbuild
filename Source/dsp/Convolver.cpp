#include "Convolver.h"

namespace ht
{
// ------------------------------------------------------------------ The transform
RealFft::RealFft (int n) : size (n), half (n / 2), c ((size_t) half), s ((size_t) half), rc ((size_t) half + 1), rs ((size_t) half + 1)
{
    jassert (juce::isPowerOfTwo (n) && n >= 8); const double pi = juce::MathConstants<double>::pi;
    for (int i = 0; i < half; ++i) { const double a = 2 * pi * i / half; c[(size_t) i] = (float) std::cos (a); s[(size_t) i] = (float) -std::sin (a); }
    for (int i = 0; i <= half; ++i) { const double a = pi * i / half; rc[(size_t) i] = (float) std::cos (a); rs[(size_t) i] = (float) -std::sin (a); }
}
const RealFft& RealFft::of (int n)
{
    static const std::array<std::unique_ptr<RealFft>, 12> all = [] { std::array<std::unique_ptr<RealFft>, 12> a; for (int i = 0; i < 12; ++i) a[(size_t) i] = std::make_unique<RealFft> (16 << i); return a; }();
    int i = 0; while ((16 << i) < n) ++i;
    return *all[(size_t) juce::jmin (11, i)];
}
// Stockham, radix two: no bit reversal, and the inner loops run straight through memory.
void RealFft::turn (float* re, float* im, float* re2, float* im2, bool back) const noexcept
{
    float *a = re, *b = im, *x = re2, *y = im2; const float sign = back ? -1.0f : 1.0f;
    for (int l = half / 2, m = 1; l >= 1; l /= 2, m *= 2)
    {
        for (int j = 0; j < l; ++j)
        {
            const float wr = c[(size_t) (j * m)], wi = sign * s[(size_t) (j * m)];
            const float* __restrict ar = a + j * m; const float* __restrict ai = b + j * m; const float* __restrict br = ar + l * m; const float* __restrict bi = ai + l * m;
            float* __restrict xr = x + 2 * j * m; float* __restrict xi = y + 2 * j * m; float* __restrict yr = xr + m; float* __restrict yi = xi + m;
            for (int k = 0; k < m; ++k)
            {
                const float dr = ar[k] - br[k], di = ai[k] - bi[k];
                xr[k] = ar[k] + br[k]; xi[k] = ai[k] + bi[k];
                yr[k] = dr * wr - di * wi; yi[k] = dr * wi + di * wr;
            }
        }
        std::swap (a, x); std::swap (b, y);
    }
    if (a != re) { std::copy (a, a + half, re); std::copy (b, b + half, im); }
}
void RealFft::forward (const float* in, float* re, float* im, float* work) const noexcept
{
    float *zr = work, *zi = work + half;
    for (int i = 0; i < half; ++i) { zr[i] = in[2 * i]; zi[i] = in[2 * i + 1]; }
    turn (zr, zi, work + 2 * half, work + 3 * half, false);
    for (int k = 0; k <= half; ++k)
    {
        const int a = k & (half - 1), b = (half - k) & (half - 1);
        const float er = 0.5f * (zr[a] + zr[b]), ei = 0.5f * (zi[a] - zi[b]), odr = 0.5f * (zi[a] + zi[b]), odi = -0.5f * (zr[a] - zr[b]);
        re[k] = er + odr * rc[(size_t) k] - odi * rs[(size_t) k]; im[k] = ei + odr * rs[(size_t) k] + odi * rc[(size_t) k];
    }
}
void RealFft::inverse (const float* re, const float* im, float* x, float* work) const noexcept
{
    float *zr = work, *zi = work + half;
    for (int k = 0; k < half; ++k)
    {
        const int b = half - k; const float er = re[k] + re[b], ei = im[k] - im[b], dr = re[k] - re[b], di = im[k] + im[b];
        const float odr = dr * rc[(size_t) k] + di * rs[(size_t) k], odi = di * rc[(size_t) k] - dr * rs[(size_t) k];
        zr[k] = er - odi; zi[k] = ei + odr;
    }
    turn (zr, zi, work + 2 * half, work + 3 * half, true);
    const float g = 1.0f / (float) size; for (int i = 0; i < half; ++i) { x[2 * i] = zr[i] * g; x[2 * i + 1] = zi[i] * g; }
}

// ------------------------------------------------------------------ The response
int Kernel::partsFor (int l, int taps) noexcept
{
    const int end = l + 1 < kLevels ? juce::jmin (taps, from[l + 1]) : taps;
    return end <= from[l] ? 0 : (end - from[l] + block[l] - 1) / block[l];
}
void Kernel::reserve (int most)
{
    for (int l = 0; l < kLevels; ++l)
    {
        RealFft::of (2 * block[l]); capacity[l] = partsFor (l, most); const auto size = (size_t) (capacity[l] * (block[l] + 1));
        re[l].assign (size, 0.0f); im[l].assign (size, 0.0f); parts[l] = 0;
    }
}
void Kernel::setHead (const float* h, int n) noexcept
{
    taps = n; for (int i = 0; i < kHead; ++i) head[i] = i < n ? h[i] : 0.0f;
    for (int l = 0; l < kLevels; ++l) parts[l] = juce::jmin (capacity[l], partsFor (l, n));
}
void Kernel::setPart (int l, int part, const float* h, int n, float* work) noexcept
{
    const int b = block[l], at = from[l] + part * b, have = juce::jlimit (0, b, n - at);
    std::copy (h + at, h + at + have, work); std::fill (work + have, work + 2 * b, 0.0f);
    RealFft::of (2 * b).forward (work, re[l].data() + part * (b + 1), im[l].data() + part * (b + 1), work + 2 * b);
}
void Kernel::set (const float* h, int n, std::vector<float>& work)
{
    if (work.size() < (size_t) (6 * block[kLevels - 1] + 8)) work.resize ((size_t) (6 * block[kLevels - 1] + 8));
    setHead (h, n); for (int l = 0; l < kLevels; ++l) for (int p = 0; p < parts[l]; ++p) setPart (l, p, h, n, work.data());
}

// ------------------------------------------------------------------- The sum
void Convolver::prepare (int most)
{
    for (int l = 0; l < Kernel::kLevels; ++l)
    {
        auto& v = level[l]; const auto b = (size_t) Kernel::block[l]; v.parts = Kernel::partsFor (l, most); const auto size = (size_t) v.parts * (b + 1); if (v.parts > 0) RealFft::of ((int) (2 * b));
        v.re.assign (size, 0.0f); v.im.assign (size, 0.0f); v.in.assign (v.parts > 0 ? 2 * b : 0, 0.0f); v.sum.assign (v.parts > 0 ? 8 * (b + 1) : 0, 0.0f);
        for (int k = 0; k < 2; ++k) { v.out[k].assign (b, 0.0f); v.next[k].assign (b, 0.0f); }
    }
    work.assign ((size_t) (8 * Kernel::block[Kernel::kLevels - 1] + 8), 0.0f); reset();
}
void Convolver::reset() noexcept
{
    for (auto& v : level)
    {
        v.now = v.filled = v.at = 0; v.job = -1; v.faded = 0; v.kernel = v.before = nullptr;
        for (auto* x : { &v.in, &v.out[0], &v.out[1], &v.next[0], &v.next[1] }) std::fill (x->begin(), x->end(), 0.0f);
    }
    std::fill (std::begin (line), std::end (line), 0.0f); pos = tick = headFade = 0; headKernel = headBefore = nullptr;
}
bool Convolver::uses (const Kernel* k) const noexcept
{
    if (k == headKernel || k == headBefore) return true;
    for (const auto& v : level) if (v.parts > 0 && (v.kernel == k || v.before == k)) return true;
    return false;
}
void Convolver::transform (Level& v, int l) noexcept
{
    const int b = Kernel::block[l]; v.now = v.now == 0 ? v.parts - 1 : v.now - 1; v.filled = juce::jmin (v.parts, v.filled + 1);
    RealFft::of (2 * b).forward (v.in.data(), v.re.data() + v.now * (b + 1), v.im.data() + v.now * (b + 1), work.data());
    std::copy (v.in.begin() + b, v.in.end(), v.in.begin()); std::fill (v.sum.begin(), v.sum.end(), 0.0f);
}
void Convolver::gather (Level& v, int l, int first, int last, int split) noexcept
{
    const int bins = Kernel::block[l] + 1;
    for (int which = 0; which < 2; ++which)
    {
        const auto* k = which == 0 ? v.kernel : v.before; if (k == nullptr) continue;
        const int end = juce::jmin (last, v.filled, k->parts[l]);
        for (int p = first; p < end; ++p)
        {
            const bool late = Kernel::from[l] + p * Kernel::block[l] >= split; int q = v.now + p; if (q >= v.parts) q -= v.parts;
            const float* __restrict xr = v.re.data() + q * bins; const float* __restrict xi = v.im.data() + q * bins; const float* __restrict hr = k->re[l].data() + p * bins; const float* __restrict hi = k->im[l].data() + p * bins;
            float* __restrict sr = v.sum.data() + (which * 4 + (late ? 2 : 0)) * bins; float* __restrict si = sr + bins;
            for (int i = 0; i < bins; ++i) { sr[i] += xr[i] * hr[i] - xi[i] * hi[i]; si[i] += xr[i] * hi[i] + xi[i] * hr[i]; }
        }
    }
}
void Convolver::finish (Level& v, int l) noexcept
{
    const int b = Kernel::block[l], bins = b + 1, whole = juce::jmax (b, kFade); const auto& fft = RealFft::of (2 * b); float* t = work.data(); float* w = t + 2 * b;
    for (int part = 0; part < 2; ++part)                    // early, late
    {
        fft.inverse (v.sum.data() + 2 * part * bins, v.sum.data() + (2 * part + 1) * bins, t, w); auto& to = v.next[part];
        std::copy (t + b, t + 2 * b, to.begin());
        if (v.before == nullptr) continue;
        fft.inverse (v.sum.data() + (4 + 2 * part) * bins, v.sum.data() + (5 + 2 * part) * bins, t, w);
        for (int i = 0; i < b; ++i) { const float in = ((float) (v.faded + i) + 0.5f) / (float) whole; to[(size_t) i] = to[(size_t) i] * in + t[b + i] * (1 - in); }
    }
    if (v.before == nullptr) return;
    v.faded += b; if (v.faded >= whole) { v.before = nullptr; v.faded = 0; }
}
void Convolver::process (const float* in, float* early, float* late, int n, const Kernel* kernel, int split) noexcept
{
    constexpr int H = Kernel::kHead, mask = 2 * H - 1;
    for (int done = 0; done < n;)
    {
        const int step = juce::jmin (n - done, H - tick);
        if (tick == 0) for (auto& v : level) if (v.parts > 0 && v.job < 0 && v.kernel == nullptr) v.kernel = kernel;       // the very first
        if (headKernel == nullptr) headKernel = kernel;
        for (int i = 0; i < step; ++i)
        {
            const float x = in[done + i]; line[pos] = line[pos + 2 * H] = x;
            const float* newest = line + pos + 2 * H; float y = 0; const float* h = headKernel != nullptr ? headKernel->head : nullptr;
            if (h != nullptr) for (int k = 0; k < H; ++k) y += h[k] * newest[-k];
            if (headBefore != nullptr) { float z = 0; for (int k = 0; k < H; ++k) z += headBefore->head[k] * newest[-k]; const float f = ((float) (headFade++) + 0.5f) / (float) kFade; y = z + f * (y - z); }
            pos = (pos + 1) & mask; early[done + i] = y; late[done + i] = 0;
        }
        for (int l = 0; l < Kernel::kLevels; ++l)
        {
            auto& v = level[l]; if (v.parts == 0) continue; const int b = Kernel::block[l];
            std::copy (in + done, in + done + step, v.in.begin() + b + v.at);
            const float* e = v.out[0].data() + v.at; const float* t = v.out[1].data() + v.at;
            for (int i = 0; i < step; ++i) { early[done + i] += e[i]; late[done + i] += t[i]; }
            v.at += step;
        }
        tick += step; done += step;
        if (tick < H) continue;
        tick = 0; if (headFade >= kFade) { headBefore = nullptr; headFade = 0; }
        if (kernel != nullptr && headKernel != kernel && headBefore == nullptr) { headBefore = headKernel; headKernel = kernel; }
        for (int l = 0; l < Kernel::kLevels; ++l)
        {
            auto& v = level[l]; if (v.parts == 0) continue; const int b = Kernel::block[l];
            if (l == 0)
            {
                v.at = 0; if (kernel != v.kernel && v.before == nullptr) { v.before = v.kernel; v.kernel = kernel; }
                transform (v, l); gather (v, l, 0, v.parts, split); finish (v, l); for (int k = 0; k < 2; ++k) std::swap (v.out[k], v.next[k]);
                continue;
            }
            const int ticks = b / H;                        // this many calls per block: the first transforms, the last turns back, those in between add up
            if (v.at == b)
            {
                v.at = 0; if (v.job >= 0) for (int k = 0; k < 2; ++k) std::swap (v.out[k], v.next[k]);
                if (kernel != v.kernel) { v.before = v.kernel; v.kernel = kernel; }
                transform (v, l); v.job = 0;
            }
            else if (v.job >= 0)
            {
                ++v.job; const int share = ticks - 2;
                if (v.job <= share) gather (v, l, (v.job - 1) * v.parts / share, v.job * v.parts / share, split); else finish (v, l);
            }
        }
    }
}
} // namespace ht
