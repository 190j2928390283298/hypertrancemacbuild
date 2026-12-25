#include "Intro.h"
#include "Skin.h"

namespace ht
{
using namespace intro;
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi;

    float ramp (double t, double from, double to) { return (float) juce::jlimit (0.0, 1.0, (t - from) / (to - from)); }
    float easeOut (float x) { return 1 - std::pow (1 - x, 3.0f); }
    float easeIn (float x)  { return x * x * x; }
    float smooth (float x)  { return x * x * (3 - 2 * x); }

    void glow (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col)
    {
        g.setGradientFill ({ col, c.x, c.y, col.withAlpha (0.0f), c.x + r, c.y, true });
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    }

    void bracket (juce::Graphics& g, juce::Rectangle<float> r, float len, float w)
    {
        for (int i = 0; i < 4; ++i)
        {
            const float x = i & 1 ? r.getRight() : r.getX(), y = i & 2 ? r.getBottom() : r.getY(), dx = i & 1 ? -len : len, dy = i & 2 ? -len : len;
            juce::Path p; p.startNewSubPath (x + dx, y); p.lineTo (x, y); p.lineTo (x, y + dy);
            g.strokePath (p, juce::PathStrokeType (w));
        }
    }
}

// The turbine, turned and zoomed about its core. `at` is where the core lands.
static void turbine (juce::Graphics& g, float W, juce::Point<float> at, float zoom, float turn, float alpha)
{
    const auto img = theme::art (theme::Art::hero); const auto open = theme::skin().opening();
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.setOpacity (alpha);
    g.drawImageTransformed (img, juce::AffineTransform::translation (-open.centre.x * (float) img.getWidth(), -open.centre.y * (float) img.getHeight())
                                     .scaled (open.zoom * zoom * W / (float) img.getWidth()).rotated (open.turn * turn).translated (at.x, at.y));
    g.setOpacity (1);
}

void Intro::scene (juce::Graphics& g, float W, float H, double t)
{
    using namespace theme;
    const juce::Point<float> c (W * 0.5f, H * 0.5f);
    const float u = H / 812.0f;                                   // unit scale
    const float flight = ramp (t, kFlight, kImpact), after = ramp (t, kImpact, kImpact + 0.55);
    const auto since = (float) (t - kImpact);
    g.fillAll (juce::Colours::black);

    if (after <= 0)
    {
        // --- Boot: the turbine idles in the dark behind a loader window. Flight: we fall into its core.
        const float wake = ramp (t, 0.1, kFlight);
        const float zoom = 1.35f * std::exp (easeIn (flight) * 2.1f), turn = -0.25f + 0.10f * (float) t + 2.6f * easeIn (flight);
        turbine (g, W, c, zoom, turn, 0.16f * wake + 0.84f * smooth (juce::jmin (1.0f, flight * 1.6f)));

        if (flight > 0)
        {
            juce::Random rng (12);
            const float travel = std::pow (flight, 2.0f) * 6.0f + flight * 1.5f;
            for (int i = 0; i < 110; ++i)                         // debris streaks, hard white and cobalt
            {
                const float ang = rng.nextFloat() * kTau, rad = 0.18f + rng.nextFloat() * 1.3f, z = 1 - std::fmod (rng.nextFloat() + travel * 0.3f, 1.0f);
                const float r1 = rad * H * 0.16f / (z + 0.05f), r2 = rad * H * 0.16f / (z + 0.10f + 0.16f * flight);
                g.setColour ((i % 3 ? juce::Colours::white : volt).withAlpha (flight * (1 - z) * 0.9f));
                g.drawLine (c.x + r1 * std::cos (ang), c.y + r1 * std::sin (ang), c.x + r2 * std::cos (ang), c.y + r2 * std::sin (ang), (1 + (1 - z) * 1.5f) * u);
            }
            for (int i = 0; i < 5; ++i)                           // rectangular gates rushing past
            {
                const float z = std::fmod ((float) i / 5 + 1 - std::fmod (travel * 0.45f, 1.0f), 1.0f) + 0.08f, w = 90 * u / z;
                if (w > W * 1.3f) continue;
                g.setColour ((i % 2 ? ice : juce::Colours::white).withAlpha (juce::jmin (1.0f, flight * 3) * (1 - z) * 0.9f));
                bracket (g, juce::Rectangle<float> (w * 2, w * 1.3f).withCentre (c), w * 0.35f, juce::jlimit (1.0f, 9.0f, 0.9f * u / z));
            }
            glow (g, c, (120 + 620 * easeIn (flight)) * u, juce::Colour (0xffd8f0ff).withAlpha (0.85f * easeIn (flight)));
        }

        const float out = 1 - ramp (t, kFlight + 0.05, kFlight + 0.28), in = ramp (t, 0.03, 0.16);
        if (out > 0 && in > 0)
        {
            // Loader window: opens like a CRT, then gets sucked into the core
            const juce::Graphics::ScopedSaveState state (g);
            const float s = u * (1.0f - 0.85f * easeIn (1 - out));
            g.addTransform (juce::AffineTransform::translation (-310, -170).scaled (s, s * smooth (in)).translated (c.x, c.y));
            const juce::Rectangle<float> w (0, 0, 620, 340), d (10, 24, 600, 306);
            window (g, w, "Hypertrance // loader");
            lcd (g, d);
            const std::pair<const char*, const char*> lines[] = { { "Wavetable bank", "11 tables" }, { "Voice array", "32 voices" }, { "Filter core", "2 x 7 types" }, { "Modulation router", "16 slots" }, { "Effects rack", "10 units" }, { "Step sequencer", "32 steps" } };
            for (int i = 0; i < 6; ++i)
            {
                if (t < 0.14 + i * 0.10) break;
                const float y = 40 + (float) i * 32;
                drawText (g, lines[i].first, { 28, y, 260, 24 }, 20, ice, juce::Justification::centredLeft, true);
                g.setColour (volt.withAlpha (0.7f)); for (float x = 270; x < 400; x += 8) g.fillRect (x, y + 14, 2.0f, 2.0f);
                drawText (g, lines[i].second, { 410, y, 190, 24 }, 20, hot, juce::Justification::centredLeft, true);
            }
            const float load = ramp (t, 0.14, 0.86);
            drawText (g, "Loading " + juce::String (juce::roundToInt (load * 100)).paddedLeft ('0', 3) + "%", { 28, 252, 300, 24 }, 20, hot, juce::Justification::centredLeft, true);
            for (int i = 0; i < 70; ++i) { g.setColour ((float) i / 70 < load ? cobalt.interpolatedWith (ice, (float) i / 70) : cobaltLo.withAlpha (0.5f)); g.fillRect (28.0f + (float) i * 8, 286.0f, 6.0f, 24.0f); }
            glass (g, d);
        }
    }
    else
    {
        // --- After the impact: the turbine at full light, with the wordmark bolted across it
        turbine (g, W, { c.x, H * 0.47f }, 1.62f - 0.22f * easeOut (ramp (since, 0, 1.4)), 0.35f - 0.10f * since, 1.0f);
        const float reveal = easeOut (after);
        for (int i = 0; i < 4; ++i)                               // survey rings turning over the metal
        {
            const float r = (230 + (float) i * 105) * u * (0.6f + 0.4f * reveal);
            juce::Path a; a.addCentredArc (c.x, H * 0.47f, r, r, since * (i & 1 ? -0.5f : 0.4f), 0, kTau * (0.30f + 0.12f * (float) i), true);
            g.setColour ((i == 1 ? volt : juce::Colours::white).withAlpha (0.65f * reveal)); g.strokePath (a, juce::PathStrokeType ((i == 1 ? 8.0f : 1.5f) * u));
        }
        for (int i = 0; i < 3; ++i)                               // shock rings
        {
            const float s = ramp (since, i * 0.07, 0.75 + i * 0.12);
            if (s <= 0 || s >= 1) continue;
            const float rr = easeOut (s) * W * 0.72f;
            g.setColour (juce::Colours::white.withAlpha ((1 - s) * 0.9f)); g.drawEllipse (c.x - rr, c.y - rr * 0.62f, rr * 2, rr * 1.24f, (1 - s) * 16 * u + 1);
        }

        const float open = easeOut (ramp (since, 0.05, 0.4)), land = easeOut (ramp (since, 0, 0.20));
        const juce::Rectangle<float> full (0, H * 0.5f - 98 * u, W, 196 * u), bar = full.withSizeKeepingCentre (W * open + 1, full.getHeight());
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (bar.getSmallestIntegerContainer());
            g.setColour (skin().opening().band); g.fillRect (full);
            for (int side = 0; side < 2; ++side)
            {
                const auto rail = side == 0 ? full.withHeight (16 * u) : full.withTop (full.getBottom() - 16 * u);
                metal (g, rail, silver, gun); bevel (g, rail, true, 2);
            }
            for (int i = 0; i < 4; ++i) drawBlades (g, { i & 1 ? W - 330 * u : -20 * u, i & 2 ? H * 0.5f - 20 * u : H * 0.5f - 130 * u, 350 * u, 150 * u }, i & 1, i & 2);
        }

        // The rendered wordmark slams in and its slices line up
        const float lw = juce::jmin (W * 0.80f, 990 * u) * (1 + 0.9f * (1 - land)), lh = lw * (float) art (Art::logo).getHeight() / (float) art (Art::logo).getWidth();
        const auto b = juce::Rectangle<float> (lw, lh).withCentre ({ c.x, H * 0.5f });
        const float glitch = 1 - ramp (since, 0.10, 0.42);
        constexpr int slices = 11;
        juce::Random rng (7 + (int) (since * 24));
        for (int i = 0; i < (glitch > 0 ? slices : 1); ++i)
        {
            const juce::Graphics::ScopedSaveState state (g);
            float dx = 0;
            if (glitch > 0) { g.reduceClipRegion (juce::Rectangle<float> (0, b.getY() + lh * (float) i / slices, W, lh / slices + 1).getSmallestIntegerContainer()); dx = (rng.nextFloat() - 0.5f) * 150 * u * glitch; }
            g.setOpacity (1);
            g.drawImage (art (Art::logo), b.translated (dx, 0));
        }
        const float sweep = ramp (since, 0.55, 1.25);
        if (sweep > 0 && sweep < 1)                               // one specular glint travels along the top edge
        {
            const float x = b.getX() + b.getWidth() * smooth (sweep), y = b.getY() + lh * 0.2f, f = std::sin (sweep * juce::MathConstants<float>::pi);
            glow (g, { x, y }, 95 * u * f, juce::Colours::white.withAlpha (0.95f * f));
            g.setColour (juce::Colours::white.withAlpha (0.9f * f));
            juce::Path star; star.addStar ({ x, y }, 4, 2.0f * u, 210 * u * f); g.fillPath (star);
        }

        const juce::String sub ("Wavetable synthesiser");
        const auto shown = sub.substring (0, (int) (ramp (since, 0.35, 0.85) * (float) sub.length() + 0.5f));
        const juce::Rectangle<float> tag (c.x - 490 * u, full.getBottom() + 12 * u, 330 * u, 30 * u);
        if (shown.isNotEmpty()) { g.setColour (ground.withAlpha (0.85f)); g.fillRect (tag); g.setColour (volt); g.fillRect (tag.withWidth (6 * u)); drawText (g, shown, tag.withTrimmedLeft (16 * u), 20, juce::Colours::white, juce::Justification::centredLeft, true); }
        g.setColour (juce::Colours::white.withAlpha (reveal));
        bracket (g, juce::Rectangle<float> (W, H).reduced (30 * u), 44 * u, 3 * u);
        for (int i = 0; i < 26; ++i) { const float w = (float) ((i * 7919) % 5 + 1) * 1.5f * u; g.fillRect (c.x + 334 * u + (float) i * 6 * u, full.getBottom() + 12 * u, w * after * 0.7f, 30 * u); }

        const float flash = 1 - ramp (since, 0, 0.42);            // a single flash, never a strobe
        if (flash > 0) { g.setColour (juce::Colours::white.withAlpha (flash * flash)); g.fillAll(); }
    }
    g.setColour (juce::Colours::black.withAlpha (0.22f));         // tube scanlines over everything
    for (float y = 0; y < H; y += 3) g.fillRect (0.0f, y, W, 1.0f);
}

void Intro::draw (juce::Graphics& g, float W, float H, double t)
{
    const float open = ramp (t, kDoors + 0.06, kDoors + 0.68);
    if (open <= 0) { scene (g, W, H, t); }
    else
    {
        // The scene splits along a stepped seam and slides apart like blast doors.
        const float shift = smooth (open) * H * 0.62f, m = H * 0.5f, s = W * 0.05f, x1 = W * 0.36f, x2 = W * 0.64f, step = H * 0.045f;
        for (int half = 0; half < 2; ++half)
        {
            juce::Path seam;
            seam.startNewSubPath (0, m - step); seam.lineTo (x1 - s, m - step); seam.lineTo (x1, m + step); seam.lineTo (x2, m + step); seam.lineTo (x2 + s, m - step); seam.lineTo (W, m - step);
            juce::Path area (seam);
            area.lineTo (W, half == 0 ? -2.0f : H + 2); area.lineTo (0, half == 0 ? -2.0f : H + 2); area.closeSubPath();
            const juce::Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::translation (0, half == 0 ? -shift : shift));
            {
                const juce::Graphics::ScopedSaveState inner (g);
                g.reduceClipRegion (area);
                scene (g, W, H, t);
            }
            for (const auto& [w, col] : { std::pair (26.0f, juce::Colours::black), std::pair (22.0f, theme::steel), std::pair (14.0f, theme::silver), std::pair (8.0f, juce::Colours::white), std::pair (3.0f, theme::cobalt) })
            { g.setColour (col); g.strokePath (seam, juce::PathStrokeType (w)); }                        // stepped chrome lip
        }
    }
    if (t > 0.4 && t < kDoors - 0.2)
    {
        g.setColour (theme::ground.withAlpha (0.8f)); g.fillRect (std::round (W * 0.5f) - 48, H - 30 * H / 812 + 2, 96.0f, 16.0f);
        theme::drawText (g, "Click to skip", { 0, H - 30 * H / 812, W, 20 * H / 812 }, 10, juce::Colours::white, juce::Justification::centred, true);
    }
}

Intro::Intro (std::function<void()> skipFn, std::function<void()> doneFn)
    : onSkip (std::move (skipFn)), onFinished (std::move (doneFn)), vblank (this, [this] { advance(); })
{
    setWantsKeyboardFocus (true);
    setTitle ("Intro animation. Press any key to skip.");
}
void Intro::advance()
{
    if (! isShowing()) return;
    const double ms = juce::Time::getMillisecondCounterHiRes();
    if (startMs <= 0) startMs = ms;
    now = (ms - startMs) / 1000;
    if (now >= kDoors + 0.70)
    {
        if (onFinished) juce::MessageManager::callAsync (std::exchange (onFinished, nullptr));
        return;
    }
    setOpaque (now < kDoors);
    repaint();
}
void Intro::skip()
{
    if (skipped || now >= kDoors) return;
    skipped = true;
    startMs = juce::Time::getMillisecondCounterHiRes() - kDoors * 1000;
    if (onSkip) onSkip();
}
void Intro::paint (juce::Graphics& g) { draw (g, (float) getWidth(), (float) getHeight(), now); }
} // namespace ht
