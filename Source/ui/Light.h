// Light that answers to the hand. At rest none of them draws anything.
#pragma once
#include "Halo.h"
#include "Skin.h"

namespace ht::theme::light
{
// Two soft streaks through the centre of a disc, as on turned metal. The key names the picture, one per use.
inline juce::Image streaks (const void* key, juce::Colour tint, float tightness)
{
    return texture (key, 128, 128, [tint, tightness] (juce::Image& i)
    {
        juce::Image::BitmapData d (i, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
            {
                const float dx = ((float) x - 63.5f) / 64, dy = ((float) y - 63.5f) / 64, r = std::sqrt (dx * dx + dy * dy), a = std::atan2 (dy, dx);
                const float along = std::pow (std::abs (std::cos (a)), tightness), away = juce::jlimit (0.0f, 1.0f, r * 2.2f) * juce::jlimit (0.0f, 1.0f, (0.98f - r) * 9);
                d.setPixelColour (x, y, tint.withAlpha (juce::jmin (1.0f, along * away * (dx < 0 ? 1.0f : 0.6f))));
            }
    });
}
// Laid over a round cap. `value` moves the light a little, the way it would slide over a cap being turned.
inline void turned (juce::Graphics& g, const juce::Image& streak, juce::Point<float> c, float radius, float value, float alpha)
{
    if (alpha < 0.01f) return;
    g.setOpacity (juce::jmin (1.0f, alpha));
    g.drawImageTransformed (streak, juce::AffineTransform::translation (-64, -64).scaled (radius / 64).rotated (0.72f + (value - 0.5f) * 1.5f).translated (c));
    g.setOpacity (1);
}
inline void bloom (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour colour, float alpha)
{
    if (alpha < 0.01f) return;
    if (auto* s = Halo::Scope::current()) s->note ({ c, radius, alpha, colour });
    juce::ColourGradient f (colour.withAlpha (juce::jmin (1.0f, alpha)), c.x, c.y, colour.withAlpha (0.0f), c.x + radius, c.y, true); f.addColour (0.45, colour.withAlpha (juce::jmin (1.0f, alpha) * 0.42f));
    g.setGradientFill (f); g.fillEllipse (c.x - radius, c.y - radius, radius * 2, radius * 2);
}
// Pushed in: the rim of a cap falls into shadow
inline void seat (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour shadow, float alpha)
{
    if (alpha < 0.01f) return;
    juce::ColourGradient f (shadow.withAlpha (0.0f), c.x, c.y, shadow.withAlpha (alpha), c.x + radius, c.y, true); f.addColour (0.66, shadow.withAlpha (0.0f));
    g.setGradientFill (f); g.fillEllipse (c.x - radius, c.y - radius, radius * 2, radius * 2);
}
// A slanted band of light crossing a flat part. `at` runs from one side (0) to the other (1).
inline void glint (juce::Graphics& g, const juce::Path& shape, float at, float width, juce::Colour colour, float alpha)
{
    if (alpha < 0.01f) return;
    const auto r = shape.getBounds(); const float slant = r.getHeight() * 0.45f, x = r.getX() - width - slant + (r.getWidth() + 2 * width + slant) * at;
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (shape);
    g.addTransform (juce::AffineTransform::shear (-0.45f, 0).translated (slant, 0).translated (0.45f * r.getY(), 0));
    juce::ColourGradient f (colour.withAlpha (0.0f), x, 0, colour.withAlpha (0.0f), x + width, 0, false); f.addColour (0.5, colour.withAlpha (juce::jmin (1.0f, alpha)));
    g.setGradientFill (f); g.fillRect (x, r.getY(), width, r.getHeight());
}
inline void wash (juce::Graphics& g, const juce::Path& shape, juce::Colour colour, float alpha) { if (alpha >= 0.01f) { g.setColour (colour.withAlpha (juce::jmin (1.0f, alpha))); g.fillPath (shape); } }
inline juce::Path box (juce::Rectangle<float> r, float radius = 0) { juce::Path p; if (radius > 0) p.addRoundedRectangle (r, juce::jmin (radius, r.getHeight() * 0.5f, r.getWidth() * 0.5f)); else p.addRectangle (r); return p; }
} // namespace ht::theme::light
