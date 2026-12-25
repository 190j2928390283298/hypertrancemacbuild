#include "Rope.h"

namespace ht
{
void Rope::reset (Point a, Point b, float slackPixels, bool settled)
{
    goalA = a; goalB = b; slack = slackPixels; held = -1; freeA = freeB = false;
    length = targetLength();
    const float sag = settled ? std::sqrt (juce::jmax (0.0f, 0.375f * a.getDistanceFrom (b) * (length - a.getDistanceFrom (b)))) : 0.0f;
    for (int i = 0; i < kNodes; ++i)
    {
        const float t = (float) i / (kNodes - 1);
        p[(size_t) i] = a + (b - a) * t + Point (0, sag * 4 * t * (1 - t));
    }
    old = p;
    wake();
}

void Rope::setEnds (Point a, Point b)
{
    if (a.getDistanceFrom (goalA) + b.getDistanceFrom (goalB) > 0.05f) wake();
    goalA = a; goalB = b;
}
void Rope::snapEnds (Point a, Point b)
{
    setEnds (a, b);
    p.front() = old.front() = a; p.back() = old.back() = b;
}
void Rope::release (bool first) { (first ? freeA : freeB) = true; wake(); }

void Rope::nudge (Point impulse)
{
    for (int i = 1; i < kNodes - 1; ++i) old[(size_t) i] -= impulse * std::sin (juce::MathConstants<float>::pi * (float) i / (kNodes - 1));
    wake();
}

void Rope::step (float floorY)
{
    if (asleep()) return;
    constexpr float gravity = 1500.0f * kStep * kStep, keep = 0.972f;        // heavy damping: rubber, not elastic
    const auto before = p;

    // Plugs move to their sockets like a stiff, critically damped spring.
    if (! freeA) { p.front() += (goalA - p.front()) * 0.22f; old.front() = p.front(); }
    if (! freeB) { p.back() += (goalB - p.back()) * 0.22f;   old.back() = p.back(); }
    if (! freeA && ! freeB) length += (targetLength() - length) * 0.10f;

    for (int i = freeA ? 0 : 1; i < (freeB ? kNodes : kNodes - 1); ++i)
    {
        auto& q = p[(size_t) i]; auto& o = old[(size_t) i];
        auto v = (q - o) * keep;
        const float speed = v.getDistanceFromOrigin();
        if (speed > 14.0f) v *= 14.0f / speed;                                // never let a hard yank explode
        o = q;
        q += v + Point (0, gravity);
    }

    // Rubber is stiff: iron out wrinkles without resisting the smooth curve gravity gives it.
    // The fourth difference is zero for a parabola, so this leaves the hang of the cable alone.
    for (int pass = 0; pass < 3; ++pass)
    {
        const auto q = p;
        for (int i = 1; i < kNodes - 1; ++i)
        {
            auto n = [&q] (int k) { return k < 0 ? q[0] * 2.0f - q[(size_t) -k] : k >= kNodes ? q[kNodes - 1] * 2.0f - q[(size_t) (2 * (kNodes - 1) - k)] : q[(size_t) k]; };
            const auto fix = (n (i - 2) + n (i + 2) - (n (i - 1) + n (i + 1)) * 4.0f + n (i) * 6.0f) * 0.055f;
            p[(size_t) i] -= fix; old[(size_t) i] -= fix;
        }
    }
    {
        std::array<Point, kNodes> v;                                           // internal friction: neighbours share speed
        for (size_t i = 0; i < kNodes; ++i) v[i] = p[i] - old[i];
        for (size_t i = 1; i + 1 < kNodes; ++i) old[i] = p[i] - (v[i] * 0.6f + (v[i - 1] + v[i + 1]) * 0.2f);
    }

    const float seg = length / (kNodes - 1);
    auto fixed = [&] (int i) { return (i == 0 && ! freeA) || (i == kNodes - 1 && ! freeB) || i == held; };
    if (held > 0 && held < kNodes - 1) p[(size_t) held] += (heldAt - p[(size_t) held]) * 0.35f;
    auto join = [&] (int i, int j, float rest, float stiffness, bool onlyPush)
    {
        const auto d = p[(size_t) j] - p[(size_t) i];
        const float now = juce::jmax (0.001f, d.getDistanceFromOrigin());
        if (onlyPush && now >= rest) return;
        const auto fix = d * ((now - rest) / now * stiffness);
        const float wi = fixed (i) ? 0.0f : 1.0f, wj = fixed (j) ? 0.0f : 1.0f, sum = wi + wj;
        if (sum <= 0) return;
        p[(size_t) i] += fix * (wi / sum); p[(size_t) j] -= fix * (wj / sum);
    };
    for (int k = 0; k < 14; ++k)
    {
        for (int i = 0; i < kNodes - 1; ++i) join (i, i + 1, seg, 1.0f, false);
        for (int i = 0; i < kNodes - 2; ++i) join (i, i + 2, seg * 1.90f, 0.25f, true);     // resists sharp bends
        for (int i = 0; i < kNodes; ++i) if (! fixed (i) && p[(size_t) i].y > floorY)
        {
            p[(size_t) i].y = floorY;
            old[(size_t) i].x += (p[(size_t) i].x - old[(size_t) i].x) * 0.3f;               // drags along the rail it lies on
        }
    }

    float moved = 0;
    for (int i = 0; i < kNodes; ++i) moved = juce::jmax (moved, p[(size_t) i].getDistanceFrom (before[(size_t) i]));
    calm = moved < 0.02f ? calm + 1 : 0;
}

Rope::Point Rope::at (float t) const
{
    const float x = juce::jlimit (0.0f, (float) (kNodes - 1), t * (kNodes - 1));
    const int i = juce::jmin (kNodes - 2, (int) x);
    const float f = x - (float) i;
    const auto a = p[(size_t) juce::jmax (0, i - 1)], b = p[(size_t) i], c = p[(size_t) i + 1], d = p[(size_t) juce::jmin (kNodes - 1, i + 2)];
    return (b * 2.0f + (c - a) * f + (a * 2.0f - b * 5.0f + c * 4.0f - d) * (f * f) + (b * 3.0f - a - c * 3.0f + d) * (f * f * f)) * 0.5f;
}

juce::Path Rope::path() const
{
    juce::Path out;
    out.startNewSubPath (p[0]);
    for (int i = 0; i < kNodes - 1; ++i)                                       // Catmull-Rom through the nodes, as cubics
    {
        const auto a = p[(size_t) juce::jmax (0, i - 1)], b = p[(size_t) i], c = p[(size_t) i + 1], d = p[(size_t) juce::jmin (kNodes - 1, i + 2)];
        out.cubicTo (b + (c - a) / 6.0f, c - (d - b) / 6.0f, c);
    }
    return out;
}

juce::Rectangle<float> Rope::bounds() const { return juce::Rectangle<float>::findAreaContainingPoints (p.data(), kNodes); }

float Rope::distanceTo (Point q, float& t) const
{
    float best = 1.0e9f;
    for (int i = 0; i < kNodes - 1; ++i)
    {
        Point on;
        const float d = juce::Line<float> (p[(size_t) i], p[(size_t) i + 1]).getDistanceFromPoint (q, on);
        if (d < best) { best = d; t = ((float) i + on.getDistanceFrom (p[(size_t) i]) / juce::jmax (0.001f, p[(size_t) i].getDistanceFrom (p[(size_t) i + 1]))) / (kNodes - 1); }
    }
    return best;
}
} // namespace ht
