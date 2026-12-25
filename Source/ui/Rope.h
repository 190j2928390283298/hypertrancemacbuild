// A hanging cable: 18 point masses joined by length constraints (Verlet integration).
// Runs on the UI thread only, at a fixed step, and falls asleep once it has settled.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>

namespace ht
{
class Rope
{
public:
    using Point = juce::Point<float>;
    static constexpr int kNodes = 18;
    static constexpr float kStep = 1.0f / 120.0f;

    void reset (Point start, Point end, float slackPixels, bool settled);
    void setEnds (Point start, Point end);                // where the plugs should be; they spring there
    void setSlack (float pixels)                          { if (std::abs (pixels - slack) > 0.5f) { slack = pixels; wake(); } }
    void snapEnds (Point start, Point end);               // put them there now, for example under the mouse
    void release (bool first);                            // let one plug go: it falls
    void pull (int node, Point to)                        { held = node; heldAt = to; wake(); }
    void letGo()                                          { if (held >= 0) wake(); held = -1; }
    void nudge (Point impulse);
    void step (float floorY);
    void wake()                                           { calm = 0; }
    bool asleep() const                                   { return calm > 40; }

    Point at (float t) const;                             // t from 0 (output) to 1 (input), on the smoothed curve
    juce::Path path() const;
    juce::Rectangle<float> bounds() const;
    const std::array<Point, kNodes>& nodes() const        { return p; }
    float distanceTo (Point, float& t) const;

private:
    std::array<Point, kNodes> p, old;
    Point goalA, goalB, heldAt;
    float slack = 60, length = 100;
    bool freeA = false, freeB = false;
    int held = -1, calm = 0;
    float targetLength() const                            { return goalA.getDistanceFrom (goalB) + slack; }
};
} // namespace ht
