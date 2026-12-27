// A drawn LFO shape: points joined by segments, and the table the engine reads.
// x runs 0..1 over one cycle, y is -1..1. The first point sits at 0 and the last at 1.
#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace ht
{
struct LfoShape
{
    // How a point is joined to the next one. A curve is a cubic Bezier with two handles that move on their own.
    enum Join { line, curve, smooth, hold, numJoins };
    struct Point
    {
        float x = 0, y = 0; int join = line;
        float ax = 0.33f, ay = 0, bx = 0.67f, by = 0;     // handles of the segment that starts here. x: 0..1 within the segment, which keeps the curve a function. y: -1..1 like the points
        bool operator== (const Point& o) const { auto same = [] (float a, float b) { return juce::exactlyEqual (a, b); }; return same (x, o.x) && same (y, o.y) && join == o.join && same (ax, o.ax) && same (ay, o.ay) && same (bx, o.bx) && same (by, o.by); }
    };
    static constexpr int kMaxPoints = 65, kTable = 2048;
    using Table = std::vector<float>;                    // kTable + 2 values: one cycle, its end, and a copy of the end
    using TablePtr = std::shared_ptr<const Table>;

    std::vector<Point> points { { 0, -1, line }, { 0.5f, 1, line }, { 1, -1, line } };
    juce::String name;
    bool operator== (const LfoShape& o) const { return points == o.points && name == o.name; }

    static float bezier (float a, float b, float c, float d, float t) noexcept { const float u = 1 - t; return u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * d; }
    // Straight handles: the curve starts out as the line it replaces.
    static void straighten (Point& p, float nextY) { p.ax = 1.0f / 3; p.bx = 2.0f / 3; p.ay = p.y + (nextY - p.y) / 3; p.by = p.y + (nextY - p.y) * 2 / 3; }

    static float segment (const Point& p, const Point& q, float t) noexcept          // t: 0..1 along x
    {
        switch (p.join)
        {
            case smooth: return p.y + (q.y - p.y) * t * t * (3 - 2 * t);
            case hold:   return t < 1 ? p.y : q.y;
            case curve:
            {
                float lo = 0, hi = 1, s = t;               // x rises steadily with s, so halving always finds it
                for (int i = 0; i < 18; ++i) { if (bezier (0, p.ax, p.bx, 1, s) < t) lo = s; else hi = s; s = 0.5f * (lo + hi); }
                return juce::jlimit (-1.0f, 1.0f, bezier (p.y, p.ay, p.by, q.y, s));      // handles may point past the edge, the curve stays inside
            }
            default: return p.y + (q.y - p.y) * t;
        }
    }
    float at (float x) const noexcept
    {
        size_t i = 0; while (i + 2 < points.size() && x >= points[i + 1].x) ++i;
        const auto& p = points[i]; const auto& q = points[i + 1]; const float w = q.x - p.x;
        return w < 1.0e-6f ? q.y : segment (p, q, juce::jlimit (0.0f, 1.0f, (x - p.x) / w));
    }
    TablePtr table() const
    {
        auto t = std::make_shared<Table> ((size_t) kTable + 2);
        for (int i = 0; i <= kTable; ++i) (*t)[(size_t) i] = at ((float) i / kTable);
        t->back() = (*t)[(size_t) kTable]; return t;
    }

    void tidy()                                           // order, limits and fixed ends, whatever came in
    {
        points.erase (std::remove_if (points.begin(), points.end(), [] (const Point& p) { return ! (std::isfinite (p.x) && std::isfinite (p.y) && std::isfinite (p.ax + p.ay + p.bx + p.by)); }), points.end());
        if (points.size() < 2) points = { { 0, 0, line }, { 1, 0, line } };
        if ((int) points.size() > kMaxPoints) points.erase (points.begin() + kMaxPoints - 1, points.end() - 1);
        std::stable_sort (points.begin(), points.end(), [] (const Point& a, const Point& b) { return a.x < b.x; });
        for (auto& p : points)
        {
            p.x = juce::jlimit (0.0f, 1.0f, p.x); p.y = juce::jlimit (-1.0f, 1.0f, p.y); p.join = juce::jlimit (0, numJoins - 1, p.join);
            p.ax = juce::jlimit (0.0f, 1.0f, p.ax); p.bx = juce::jlimit (0.0f, 1.0f, p.bx); p.ay = juce::jlimit (-3.0f, 3.0f, p.ay); p.by = juce::jlimit (-3.0f, 3.0f, p.by);
        }
        points.front().x = 0; points.back().x = 1;
    }
    void simplify()                                       // drops points that a held or straight line runs through anyway
    {
        for (size_t i = points.size() - 1; --i > 0;)
        {
            const auto& a = points[i - 1]; const auto& b = points[i]; const auto& c = points[i + 1]; const float w = c.x - a.x; if (a.join != b.join) continue;
            if ((a.join == hold && std::abs (a.y - b.y) < 1.0e-4f) || (a.join == line && w > 1.0e-4f && std::abs (a.y + (c.y - a.y) * (b.x - a.x) / w - b.y) < 1.0e-4f)) points.erase (points.begin() + (long) i);
        }
    }
    // One of the built-in shapes as points, to start drawing from. The random ones become eight steps.
    static LfoShape standard (int shape)
    {
        LfoShape s; auto& p = s.points; p.clear();
        auto quarter = [&p] (float x, float y0, float y1, bool rising) { const float d = y1 - y0; p.push_back (rising ? Point { x, y0, curve, 0.3262f, y0 + 0.5123f * d, 0.6381f, y1 } : Point { x, y0, curve, 0.3619f, y0, 0.6738f, y1 - 0.5123f * d }); };
        switch (shape)
        {
            case 0:  quarter (0, 0, 1, true); quarter (0.25f, 1, 0, false); quarter (0.5f, 0, -1, true); quarter (0.75f, -1, 0, false); p.push_back ({ 1, 0 }); break;
            case 1:  p = { { 0, 0 }, { 0.25f, 1 }, { 0.75f, -1 }, { 1, 0 } }; break;
            case 2:  p = { { 0, -1 }, { 1, 1 } }; break;
            case 3:  p = { { 0, 1 }, { 1, -1 } }; break;
            case 4:  p = { { 0, 1, hold }, { 0.5f, -1, hold }, { 1, -1 } }; break;
            case 5: case 6: { static constexpr float v[] = { 0.3f, -0.6f, 0.85f, -0.15f, 0.55f, -0.9f, 0.1f, -0.4f }; for (int i = 0; i < 8; ++i) p.push_back ({ (float) i / 8, v[i], shape == 5 ? (int) hold : (int) smooth }); p.push_back ({ 1, shape == 5 ? v[7] : v[0] }); break; }
            case 7:  p = { { 0, 1, hold }, { 0.25f, -1, hold }, { 1, -1 } }; break;
            case 8:  p = { { 0, -1, curve, 0.5166f, -0.9196f, 0.7939f, -0.6746f }, { 1, 1 } }; break;
            case 9:  p = { { 0, 1, curve, 0.2061f, -0.6746f, 0.4834f, -0.9196f }, { 1, -1 } }; break;
            case 10: case 11: for (int i = 0; i < 6; ++i) p.push_back ({ (float) i / 6, (shape == 10 ? 1.0f : -1.0f) * ((float) i * 0.4f - 1), hold }); p.push_back ({ 1, p.back().y }); break;
            case 12: p = { { 0, 0 }, { 0.125f, 1 }, { 0.375f, 1 }, { 0.625f, -1 }, { 0.875f, -1 }, { 1, 0 } }; break;
            case 13: quarter (0, -1, 1, true); quarter (0.5f, 1, -1, false); p.push_back ({ 1, -1 }); break;
            case 14: { float x = 0, w = 0.5f, h = 1; for (int i = 0; i < 5; ++i) { p.push_back ({ x, -1, curve, 1.0f / 3, -1 + 2 * h * 4 / 3, 2.0f / 3, -1 + 2 * h * 4 / 3 }); x += w; w *= 0.5f; h *= 0.55f; } p.push_back ({ 1, -1 }); break; }
            case 15: p = { { 0, -1, curve, 0.1602f, 1.0501f, 0.3723f, 0.968f }, { 1, 0.997f } }; break;
            default: s = {}; break;
        }
        s.tidy(); return s;
    }
    juce::String toString() const
    {
        juce::StringArray all;
        for (const auto& p : points)
        {
            juce::StringArray one { juce::String (p.x, 5), juce::String (p.y, 5), juce::String (p.join) };
            if (p.join == curve) for (float v : { p.ax, p.ay, p.bx, p.by }) one.add (juce::String (v, 5));
            all.add (one.joinIntoString (","));
        }
        return all.joinIntoString (" ");
    }
    static LfoShape fromString (const juce::String& s, const juce::String& name = {})
    {
        LfoShape out; out.name = name; out.points.clear();
        for (const auto& token : juce::StringArray::fromTokens (s, " ", {}))
        {
            const auto v = juce::StringArray::fromTokens (token, ",", {}); if (v.size() < 2) continue;
            Point p; p.x = v[0].getFloatValue(); p.y = v[1].getFloatValue(); p.join = v[2].getIntValue();
            if (v.size() >= 7) { p.ax = v[3].getFloatValue(); p.ay = v[4].getFloatValue(); p.bx = v[5].getFloatValue(); p.by = v[6].getFloatValue(); }
            out.points.push_back (p); if ((int) out.points.size() >= kMaxPoints) break;
        }
        out.tidy(); return out;
    }
};
} // namespace ht
