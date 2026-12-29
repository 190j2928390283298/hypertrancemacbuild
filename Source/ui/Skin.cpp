#include "Skin.h"
#include "Light.h"
#include "BinaryData.h"

namespace ht::theme
{
const Skin& skin()
{
    static const Skin look = [] { Skin s; s.palette(); return s; }();        // sets the colours the first time
    return look;
}

void Skin::palette() const
{
    using C = juce::Colour; const auto white = juce::Colours::white;
    ground = C (0xff04060b); gunLo = C (0xff131924); gun = C (0xff232c3b); gunHi = C (0xff434f64); steel = C (0xff5f6d85); silver = C (0xffa9b6c8); chrome = C (0xffe9f1fb);
    volt = C (0xff3f6dff); cobalt = C (0xff1a3fe0); cobaltLo = C (0xff0b1a66); ice = C (0xff9fe2ff); violet = C (0xffb48cff); red = C (0xffff4054); screen = C (0xff01030a);
    label = C (0xffc9d5e6); dim = C (0xff8293b0); ink = white; notice = violet;
    wellInk = white; wellValue = ice; wellLabel = label; wellHalo = ground;
    hot = white; read = label; faint = dim; mute = steel; unlit = C (0xff0d1636);
    onAccent = white; titleInk = white; titleDim = silver; titleValue = ice; titleOff = dim;
    buttonInk = chrome; segmentInk = label; arrowInk = white; onAccentDim = ice; rowInk = volt.brighter (0.4f); gutter = ground;
    shade = juce::Colours::black; veil = ground.withAlpha (0.45f); accentLo = cobaltLo;
}

Typefaces Skin::typefaces() const
{
    auto load = [] (const char* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); };
    return { load (BinaryData::HyperPixelRegular_ttf, BinaryData::HyperPixelRegular_ttfSize), load (BinaryData::HyperPixelBold_ttf, BinaryData::HyperPixelBold_ttfSize), load (BinaryData::OrbitronBold_ttf, BinaryData::OrbitronBold_ttfSize) };
}

juce::String Skin::artName (Art a) const
{
    static const char* names[] = { "hero_jpg", "hub_jpg", "logo_png", "knob_png", "bigknob_png", "blades_png", "jack_png" };
    return names[(int) a];
}

void Skin::chromeText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float h, juce::Justification j) const
{
    juce::GlyphArrangement a;
    a.addFittedText (display (h), s, r.getX(), r.getY(), r.getWidth(), r.getHeight(), j, 1, 1.0f);
    juce::Path p;
    a.createPath (p);
    p.applyTransform (juce::AffineTransform::translation (0, -r.getCentreY()).sheared (-0.14f, 0).translated (0, r.getCentreY()));
    const auto b = p.getBounds();
    g.setColour (juce::Colours::black);                          g.strokePath (p, juce::PathStrokeType (h * 0.24f));
    g.setColour (cobalt);                                        g.strokePath (p, juce::PathStrokeType (h * 0.15f));
    juce::ColourGradient grad (juce::Colours::white, 0, b.getY(), juce::Colour (0xffcfeaff), 0, b.getBottom(), false);
    grad.addColour (0.46, juce::Colour (0xffd5e6fa)); grad.addColour (0.50, juce::Colour (0xff7fa6ee)); grad.addColour (0.75, juce::Colour (0xffb7d2ff));
    g.setGradientFill (grad);
    g.fillPath (p);
}

void Skin::bevel (juce::Graphics& g, juce::Rectangle<float> r, bool raised, int depth) const
{
    const auto light = chrome, shadow = juce::Colours::black;
    for (int i = 0; i < depth; ++i)
    {
        const float a = i == 0 ? 1.0f : 0.45f;
        g.setColour (raised ? light.withAlpha (0.62f * a) : shadow.withAlpha (0.95f * a));
        g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.0f); g.fillRect (r.getX(), r.getY() + 1, 1.0f, r.getHeight() - 1);
        g.setColour (raised ? shadow.withAlpha (0.8f * a) : light.withAlpha (0.34f * a));
        g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.0f); g.fillRect (r.getRight() - 1, r.getY(), 1.0f, r.getHeight() - 1);
        r = r.reduced (1);
    }
}

void Skin::metal (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom, float grainAmount) const
{
    juce::ColourGradient grad (top, 0, r.getY(), bottom, 0, r.getBottom(), false);
    grad.addColour (0.35, top.interpolatedWith (bottom, 0.25f)); grad.addColour (0.5, top.interpolatedWith (bottom, 0.7f));
    g.setGradientFill (grad);
    g.fillRect (r);
    // A broad diagonal sheen, as if the panel caught a strip light
    juce::ColourGradient sheen (juce::Colours::transparentWhite, r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX() + r.getWidth() * 0.8f, r.getY() + juce::jmin (r.getHeight(), r.getWidth()) * 0.6f, false);
    sheen.addColour (0.30, juce::Colours::transparentWhite); sheen.addColour (0.42, silver.withAlpha (0.13f)); sheen.addColour (0.50, silver.withAlpha (0.04f)); sheen.addColour (0.56, silver.withAlpha (0.10f)); sheen.addColour (0.66, juce::Colours::transparentWhite);
    g.setGradientFill (sheen);
    g.fillRect (r);
    g.setTiledImageFill (grainTile(), juce::roundToInt (r.getX() * 3.7f), juce::roundToInt (r.getY() * 1.3f), grainAmount);
    g.fillRect (r);
}

void Skin::plate (juce::Graphics& g, juce::Rectangle<float> r) const
{
    metal (g, r, gunHi, gun, 1.0f);
    bevel (g, r, true, 2);
}

void Skin::well (juce::Graphics& g, juce::Rectangle<float> r) const
{
    g.setColour (ground.withAlpha (0.55f));
    g.fillRect (r);
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.7f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 7, false });
    g.fillRect (r.withHeight (7));
    bevel (g, r, false, 1);
}

void Skin::window (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, float th, float titleInset) const
{
    g.setColour (juce::Colours::black); g.fillRect (r.expanded (1));
    plate (g, r);
    auto bar = r.reduced (3).withHeight (th - 2);
    juce::ColourGradient c (cobalt, bar.getX(), 0, ground, bar.getRight(), 0, false);
    c.addColour (0.45, cobaltLo);
    g.setGradientFill (c); g.fillRect (bar);
    g.setColour (juce::Colours::white.withAlpha (0.16f)); g.fillRect (bar.withHeight (std::floor (bar.getHeight() * 0.5f)));
    bevel (g, bar, false, 1);
    float x = bar.getX() + 2;
    g.setColour (chrome); g.fillRect (x, bar.getY() + 2, 3.0f, bar.getHeight() - 4);
    x += 7;
    if (title.isNotEmpty()) { drawText (g, title, bar.withLeft (x), 10, titleInk, juce::Justification::centredLeft, true); x += textWidth (title, 10, true) + 5; }
    x = juce::jmax (x, r.getX() + titleInset);
    for (float y = bar.getY() + 3; y < bar.getBottom() - 3 && x < bar.getRight() - 6; y += 3)          // grip ridges
    {
        g.setColour (steel.withAlpha (0.9f)); g.fillRect (x, y, bar.getRight() - 4 - x, 1.0f);
        g.setColour (juce::Colours::black);   g.fillRect (x, y + 1, bar.getRight() - 4 - x, 1.0f);
    }
}

void Skin::titleSlot (juce::Graphics& g, juce::Rectangle<float> r) const { g.setColour (ground); g.fillRect (r); }
void Skin::page (juce::Graphics& g, juce::Rectangle<float> r) const      { g.setColour (ground); g.fillRect (r); }

void Skin::lcd (juce::Graphics& g, juce::Rectangle<float> r) const
{
    g.setColour (screen); g.fillRect (r);
    g.setGradientFill ({ cobalt.withAlpha (0.0f), 0, r.getY(), cobalt.withAlpha (0.20f), 0, r.getBottom(), false }); g.fillRect (r);
    g.setColour (volt.withAlpha (0.13f));
    for (float x = r.getX() + 8; x < r.getRight() - 1; x += 8) g.fillRect (x, r.getY() + 1, 1.0f, r.getHeight() - 2);
    for (float y = r.getY() + 8; y < r.getBottom() - 1; y += 8) g.fillRect (r.getX() + 1, y, r.getWidth() - 2, 1.0f);
    bevel (g, r, false, 2);
}

void Skin::glass (juce::Graphics& g, juce::Rectangle<float> r) const
{
    r = r.reduced (2);
    g.setColour (juce::Colours::black.withAlpha (0.20f));
    for (float y = r.getY() + 1; y < r.getBottom(); y += 2) g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
    juce::Path p;
    const float w = juce::jmin (r.getWidth() * 0.45f, r.getHeight() * 1.6f);
    p.startNewSubPath (r.getX(), r.getY()); p.lineTo (r.getX() + w, r.getY()); p.lineTo (r.getX() + w * 0.55f, r.getBottom()); p.lineTo (r.getX(), r.getBottom()); p.closeSubPath();
    g.setGradientFill ({ juce::Colours::white.withAlpha (0.085f), 0, r.getY(), juce::Colours::white.withAlpha (0.01f), 0, r.getBottom(), false });
    g.fillPath (p);
}

void Skin::trace (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width) const { g.setColour (c); g.strokePath (p, juce::PathStrokeType (width)); }

// LED columns under the curve
void Skin::area (juce::Graphics& g, const juce::Path& under, juce::Rectangle<float> r, float pitch, float alpha) const
{
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (under);
    g.setGradientFill ({ volt.withMultipliedAlpha (alpha), 0, r.getY(), cobaltLo.withMultipliedAlpha (alpha), 0, r.getBottom(), false });
    for (float x = std::floor (r.getX()); x < r.getRight(); x += pitch) g.fillRect (x, r.getY(), pitch - 1, r.getHeight());
}

void Skin::led (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool on) const
{
    r = r.withPosition (std::round (r.getX()), std::round (r.getY()));
    if (on) { g.setColour (c.withAlpha (0.28f)); g.fillRect (r.expanded (2)); }
    g.setColour (juce::Colours::black); g.fillRect (r);
    const auto q = r.reduced (1);
    g.setColour (on ? c : juce::Colour (0xff1a2233)); g.fillRect (q);
    g.setColour (on ? juce::Colours::white : steel.withAlpha (0.5f)); g.fillRect (q.withSize (q.getWidth() * 0.5f, q.getHeight() * 0.5f).toNearestInt().toFloat());
    g.setColour (chrome.withAlpha (0.35f)); g.fillRect (r.getX(), r.getBottom(), r.getWidth(), 1.0f);
}

void Skin::face (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool over, bool down) const
{
    g.setColour (juce::Colours::black); g.fillRect (r);
    r = r.reduced (1);
    auto a = on ? juce::Colour (0xff5c86ff) : juce::Colour (0xff66748c), b = on ? cobalt : juce::Colour (0xff3a4557), c = on ? juce::Colour (0xff102a9e) : juce::Colour (0xff232b39);
    if (over) { a = a.brighter (0.2f); b = b.brighter (0.2f); c = c.brighter (0.2f); }
    if (down) std::swap (a, c);
    juce::ColourGradient grad (a, 0, r.getY(), c, 0, r.getBottom(), false);
    grad.addColour (0.49, b); grad.addColour (0.50, b.darker (0.35f));                                 // the hard step that says "2001"
    g.setGradientFill (grad); g.fillRect (r);
    if (! on) { g.setTiledImageFill (grainTile(), (int) r.getX() * 5, (int) r.getY() * 3, 0.5f); g.fillRect (r); }
    bevel (g, r, ! down, 1);
    if (on)
    {
        juce::Path p; p.addTriangle (r.getX(), r.getY(), r.getX() + 5, r.getY(), r.getX(), r.getY() + 5);
        g.setColour (juce::Colours::white); g.fillPath (p);
    }
}

void Skin::field (juce::Graphics& g, juce::Rectangle<float> r, bool lit) const
{
    g.setColour (screen); g.fillRect (r);
    g.setGradientFill ({ cobalt.withAlpha (0.10f), 0, r.getY(), cobalt.withAlpha (lit ? 0.55f : 0.28f), 0, r.getBottom(), false }); g.fillRect (r);
    bevel (g, r, false, 1);
}
void Skin::menu (juce::Graphics& g, juce::Rectangle<float> r) const { g.setColour (juce::Colours::black); g.fillRect (r); r = r.reduced (1); metal (g, r, gun, gunLo, 1.0f); bevel (g, r, true, 2); }

void Skin::ladder (juce::Graphics& g, juce::Rectangle<float> r, float level, bool vertical) const
{
    const float total = vertical ? r.getHeight() : r.getWidth();
    const int n = (int) (total / 4);
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) n;
        const bool on = t < level;
        g.setColour (! on ? unlit : t > 0.93f ? red : t > 0.75f ? hot : volt.interpolatedWith (ice, t));
        g.fillRect (vertical ? juce::Rectangle<float> (r.getX(), r.getBottom() - (float) i * 4 - 3, r.getWidth(), 3) : juce::Rectangle<float> (r.getX() + (float) i * 4, r.getY(), 3, r.getHeight()));
    }
}

void Skin::pane (juce::Graphics& g, Pane p, juce::Rectangle<float> r, int i) const
{
    switch (p)
    {
        case Pane::output:    drawArtCrop (g, Art::hero, r, { 0.485f, 0.49f }, 1.35f, 0.0f); break;
        case Pane::fxBar:     drawArtCrop (g, Art::hero, r, { 0.5f, 0.70f }, 1.0f, 0.62f); break;
        case Pane::fxCell:    drawArtCrop (g, Art::hero, r, { 0.15f + 0.17f * (float) (i % 5), i < 5 ? 0.3f : 0.7f }, 4.5f, 0.55f); break;
        case Pane::browser:   drawArtCrop (g, Art::hero, r, { 0.5f, 0.62f }, 1.0f, 0.42f); break;
        case Pane::workspace:                                    // an open chassis: dark machinery behind the cables, blades in the corners
        {
            drawArtCrop (g, Art::hero, r, { 0.487f, 0.47f }, 1.18f, 0.66f);
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (r.toNearestInt());
            for (int k = 0; k < 2; ++k) drawBlades (g, { k ? r.getRight() - 122 : r.getX() - 6, r.getBottom() - 74, 128, 80 }, k, true);
            g.setColour (ground.withAlpha (0.22f)); g.fillRect (r);
            break;
        }
    }
}

// A rendered metal cap inside a collar of LED segments. Cobalt segments show the value,
// violet segments show the modulation range and a white-hot one shows where it is now.
void Skin::knob (juce::Graphics& g, juce::Point<float> c, float d, const KnobState& s) const
{
    const float R = d * 0.5f - 0.5f;
    constexpr float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
    const float v = s.value, zero = s.zero;
    const bool bipolar = s.bipolar, modded = s.mod != nullptr && s.mod->count > 0;
    const auto accent = s.isDepth ? violet : volt;
    const int n = d > 80 ? 41 : d > 52 ? 27 : 19;
    const float len = d > 80 ? 8.0f : d > 52 ? 5.0f : 4.0f, thick = d > 80 ? 3.2f : 2.4f;
    int lit0 = juce::roundToInt (juce::jmin (v, zero) * (float) (n - 1)), lit1 = juce::roundToInt (juce::jmax (v, zero) * (float) (n - 1));
    const int here = juce::roundToInt (v * (float) (n - 1));

    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (c.x - R, c.y - R, R * 2, R * 2);
    for (int i = 0; i < n; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / (float) (n - 1);
        const bool on = ! s.dark && i >= lit0 && i <= lit1 && ! (lit0 == lit1 && ! bipolar);
        auto col = juce::Colour (0xff222c42);
        if (on) col = accent.interpolatedWith (ice, 0.35f * (float) i / (float) n);
        if (i == here && ! s.dark && (on || bipolar)) col = ice;
        g.setColour (col);
        g.drawLine ({ c.getPointOnCircumference (R - len, a), c.getPointOnCircumference (R, a) }, thick);
    }

    const float cap = std::floor (R - len - 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (c.x - cap + 1, c.y - cap + 2.5f, cap * 2, cap * 2);
    drawArt (g, d > 52 ? Art::bigKnob : Art::knob, { c.x - cap, c.y - cap, cap * 2, cap * 2 });
    if (s.over > 0) { g.setColour (volt.withAlpha (0.16f * s.over)); g.fillEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2); }
    knobLight (g, c, cap, s);

    const float a = a0 + (a1 - a0) * v, w = juce::jmax (2.0f, cap * 0.15f);
    juce::Path slot, core;                                       // milled pointer: black slot, lit core
    slot.addRectangle (-w * 0.5f - 1, -cap * 0.98f, w + 2, cap * 0.72f);
    core.addRectangle (-w * 0.5f, -cap * 0.92f, w, cap * 0.58f);
    const auto turn = juce::AffineTransform::rotation (a).translated (c.x, c.y);
    g.setColour (juce::Colour (0xff05070c)); g.fillPath (slot, turn);
    g.setColour (juce::Colour (s.dark ? 0xff59657d : 0xffd6f1ff)); g.fillPath (core, turn);
    if (modded) knobMod (g, c, R, cap, s);
}

// The range lies on the ring as a band in the colour of its source. While it plays, light runs along the band from the
// knob's own setting to where the value is now, with a tail behind it, and a second pointer turns on the cap.
std::array<juce::Rectangle<float>, 2> Skin::knobTags (juce::Point<float> c, float R, const ModLook& m)
{
    if (m.discreet || m.count == 0) return {};
    auto width = [] (const juce::String& t) { return t.isEmpty() ? 0.0f : std::ceil (textWidth (t, 10, true)) + 4; };
    const float w1 = width (m.tag), w2 = width (m.tag2), y = std::floor (c.y + R - (R > 38 ? 11.0f : 9.0f)), x = std::floor (c.x - (w1 + (w2 > 0 ? w2 + 1 : 0)) * 0.5f);
    return { juce::Rectangle<float> (x, y, w1, 10), w2 > 0 ? juce::Rectangle<float> (x + w1 + 1, y, w2, 10) : juce::Rectangle<float>() };
}
void Skin::knobMod (juce::Graphics& g, juce::Point<float> c, float R, float cap, const KnobState& s) const
{
    const auto& m = *s.mod; constexpr float a0 = juce::MathConstants<float>::pi * 1.25f, sweep = juce::MathConstants<float>::pi * 1.5f;
    const float w = m.discreet ? 2.0f : R > 38 ? 4.2f : 3.0f, r = R - w * 0.5f + 0.5f; const auto round = juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::butt);
    auto arc = [&] (float from, float to) { juce::Path p; if (to < from) std::swap (from, to); p.addCentredArc (c.x, c.y, r, r, 0, a0 + sweep * from, a0 + sweep * juce::jmax (to, from + 0.004f), true); return p; };
    const auto range = arc (m.from, m.to);
    g.setColour (juce::Colours::black.withAlpha (0.85f)); g.strokePath (range, juce::PathStrokeType (w + 1.6f));
    g.setColour (m.colour.withMultipliedBrightness (0.55f + 0.25f * m.glow)); g.strokePath (range, round);
    if (m.count > 1) { juce::Path p; p.addCentredArc (c.x, c.y, r - w * 0.5f + 0.6f, r - w * 0.5f + 0.6f, 0, a0 + sweep * juce::jmin (m.from, m.to), a0 + sweep * juce::jmax (m.from, m.to), true); g.setColour (m.second); g.strokePath (p, juce::PathStrokeType (1.2f)); }
    if (m.glow > 0.01f)
    {
        g.setColour (m.colour.withAlpha (0.55f + 0.45f * m.glow)); g.strokePath (arc (s.value, m.now), round);
        if (std::abs (m.now - m.was) > 0.006f) { g.setColour (m.colour.interpolatedWith (juce::Colours::white, 0.6f).withAlpha (0.9f * m.glow)); g.strokePath (arc (m.was, m.now), round); }
        const float a = a0 + sweep * m.now; const auto head = c.getPointOnCircumference (r, a);
        if (! m.discreet) light::bloom (g, head, R * 0.42f + 3, m.colour, 0.85f * m.glow);
        g.setColour (juce::Colours::white.withAlpha (0.25f + 0.75f * m.glow)); g.fillEllipse (juce::Rectangle<float> (w + 1.6f, w + 1.6f).withCentre (head));
        g.setColour (m.colour.withAlpha (0.9f * m.glow)); g.drawLine ({ c.getPointOnCircumference (cap * 0.46f, a), c.getPointOnCircumference (cap * 0.94f, a) }, juce::jmax (1.6f, cap * 0.10f));
    }
    if (m.discreet) return;
    // The tags sit in the gap of the ring, where they hide neither the range nor the light
    const auto places = knobTags (c, R, m);
    auto tag = [&] (const juce::String& t, juce::Rectangle<float> q, juce::Colour col)
    {
        if (t.isEmpty()) return;
        g.setColour (juce::Colours::black); g.fillRect (q.expanded (1)); g.setColour (col.withMultipliedBrightness (0.35f + 0.65f * m.glow)); g.fillRect (q);
        drawText (g, t, q, 10, m.glow > 0.4f ? juce::Colours::black : juce::Colours::white, juce::Justification::centred, true);
    };
    tag (m.tag, places[0], m.colour); tag (m.tag2, places[1], m.second);
    if (m.link > 0.01f)                                   // its source is under the mouse
    {
        const float q = R + 1.5f, k = 7; g.setColour (m.colour.withAlpha (m.link));
        for (int i = 0; i < 4; ++i) { const float px = c.x + (i & 1 ? q : -q), py = c.y + (i & 2 ? q : -q), dx = i & 1 ? -k : k, dy = i & 2 ? -k : k; g.fillRect (juce::Rectangle<float> ({ px, py }, { px + dx, py + (dy > 0 ? 2.0f : -2.0f) })); g.fillRect (juce::Rectangle<float> ({ px, py }, { px + (dx > 0 ? 2.0f : -2.0f), py + dy })); }
    }
}

void Skin::fader (juce::Graphics& g, juce::Rectangle<float> r, const FaderState& s) const
{
    const float cx = std::floor (r.getCentreX()), thumbH = 12, top = r.getY() + thumbH * 0.5f + 1, bottom = r.getBottom() - thumbH * 0.5f - 2, v = s.value;
    auto y = [&] (float t) { return std::round (bottom + (top - bottom) * t); };
    const bool bipolar = s.bipolar;
    const auto accent = s.isDepth ? violet : volt;
    const float reach = juce::jmin (12.0f, r.getWidth() * 0.5f - 1);
    for (int i = 0; i <= 10; ++i)
    {
        const float half = i % 5 == 0 ? reach : reach - 3, ty = y ((float) i * 0.1f);
        g.setColour (steel.withAlpha (i % 5 == 0 ? 0.9f : 0.45f)); g.fillRect (cx - half, ty, half * 2, 1.0f);
    }
    const juce::Rectangle<float> slot (cx - 4, top - 5, 8, bottom - top + 11);
    g.setColour (juce::Colours::black); g.fillRect (slot);
    bevel (g, slot, false, 1);
    const float zy = y (bipolar ? 0.5f : 0.0f), vy = y (v);
    for (float k = juce::jmin (vy, zy); k < juce::jmax (vy, zy) + 2; k += 3)                    // segmented fill
    {
        g.setColour (bipolar ? violet : accent.interpolatedWith (ice, juce::jlimit (0.0f, 1.0f, (bottom - k) / juce::jmax (1.0f, bottom - top)) * 0.7f));
        g.fillRect (cx - 2, k, 4.0f, 2.0f);
    }
    const float tw = juce::jmin (22.0f, r.getWidth() - 2);
    const auto t = juce::Rectangle<float> (std::round (cx - tw * 0.5f), vy - thumbH * 0.5f, tw, thumbH);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRect (t.translated (1, 3));
    g.setColour (juce::Colours::black); g.fillRect (t);
    const auto f = t.reduced (1);
    juce::ColourGradient m (juce::Colours::white, 0, f.getY(), juce::Colour (0xff55617a), 0, f.getBottom(), false);
    m.addColour (0.36, juce::Colour (0xffb4c0d2)); m.addColour (0.44, juce::Colour (0xff4a5670)); m.addColour (0.56, juce::Colour (0xff7a88a2)); m.addColour (0.62, juce::Colour (0xffd9e4f2));
    g.setGradientFill (m); g.fillRect (f);
    bevel (g, f, true, 1);
    g.setColour (juce::Colour (0xff05070c)); g.fillRect (f.getX() + 1, vy - 1, f.getWidth() - 2, 2.0f);
    faderLight (g, f, s);
    g.setColour (volt.interpolatedWith (juce::Colours::white, s.over)); g.fillRect (f.getX() + 1, vy, f.getWidth() - 2, 1.0f);
}

void Skin::bar (juce::Graphics& g, juce::Rectangle<float> r, const FaderState& s) const
{
    const float cy = std::floor (r.getCentreY()), thumbW = 12, left = r.getX() + thumbW * 0.5f + 2, right = r.getRight() - thumbW * 0.5f - 2;
    auto x = [&] (float t) { return std::round (left + (right - left) * t); };
    const float reach = juce::jmin (10.0f, r.getHeight() * 0.5f - 1);
    for (int i = 0; i <= 20; ++i)
    {
        const float half = i == 10 ? reach : i % 5 == 0 ? reach - 2 : reach - 5;
        g.setColour (i == 10 ? ice.withAlpha (0.8f) : steel.withAlpha (i % 5 == 0 ? 0.9f : 0.45f)); g.fillRect (x ((float) i * 0.05f), cy - half, 1.0f, half * 2);
    }
    const juce::Rectangle<float> slot (left - 5, cy - 4, right - left + 11, 8);
    g.setColour (juce::Colours::black); g.fillRect (slot);
    bevel (g, slot, false, 1);
    const float zx = x (s.bipolar ? 0.5f : 0.0f), vx = x (s.value);
    g.setColour (s.bipolar || s.isDepth ? violet : volt);
    for (float k = juce::jmin (vx, zx); k < juce::jmax (vx, zx); k += 3) g.fillRect (k, cy - 2, 2.0f, 4.0f);
    g.setColour (ice); g.fillRect (zx, cy - 3, 1.0f, 6.0f);
    const float th = juce::jmin (20.0f, r.getHeight() - 4);
    const juce::Rectangle<float> t (vx - thumbW * 0.5f, std::round (cy - th * 0.5f), thumbW, th);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRect (t.translated (2, 2));
    g.setColour (juce::Colours::black); g.fillRect (t);
    const auto f = t.reduced (1);
    juce::ColourGradient m (juce::Colours::white, f.getX(), 0, juce::Colour (0xff55617a), f.getRight(), 0, false);
    m.addColour (0.36, juce::Colour (0xffb4c0d2)); m.addColour (0.44, juce::Colour (0xff4a5670)); m.addColour (0.56, juce::Colour (0xff7a88a2)); m.addColour (0.62, juce::Colour (0xffd9e4f2));
    g.setGradientFill (m); g.fillRect (f);
    bevel (g, f, true, 1);
    g.setColour (juce::Colour (0xff05070c)); g.fillRect (vx - 1, f.getY() + 1, 2.0f, f.getHeight() - 2);
    light::glint (g, light::box (f), 0.15f + 0.70f * s.value, 9, juce::Colours::white, 0.45f * s.over + 0.40f * s.held);
    light::wash (g, light::box (f.reduced (4, 0)), violet, 0.30f * s.held);
    g.setColour (volt.interpolatedWith (juce::Colours::white, s.over)); g.fillRect (vx, f.getY() + 1, 1.0f, f.getHeight() - 2);
}

// Chrome: hard white reflections that slide, cobalt light from the collar
void Skin::knobLight (juce::Graphics& g, juce::Point<float> c, float r, const KnobState& s) const
{
    static const char key = 0;
    light::seat (g, c, r, juce::Colours::black, 0.50f * s.held);
    light::turned (g, light::streaks (&key, juce::Colour (0xffe6f4ff), 14), c, r, s.value, 0.30f * s.over + 0.34f * s.held);
    const float a = juce::MathConstants<float>::pi * (1.25f + 1.5f * s.value);
    light::bloom (g, c.getPointOnCircumference (r, a), r * 0.55f, s.isDepth ? violet : volt, 0.16f * s.over + 0.42f * s.held);
}
void Skin::faderLight (juce::Graphics& g, juce::Rectangle<float> t, const FaderState& s) const
{
    light::glint (g, light::box (t), 0.15f + 0.70f * s.value, 9, juce::Colours::white, 0.45f * s.over + 0.40f * s.held);
    light::wash (g, light::box (t.reduced (0, 4)), s.isDepth || s.bipolar ? violet : volt, 0.30f * s.held);
}
juce::Path Skin::keyShape (juce::Rectangle<float> r) const { return light::box (r.reduced (1)); }
void Skin::press (juce::Graphics& g, const juce::Path& key, float amount) const
{
    const auto r = key.getBounds(); const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (key);
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.50f * amount), 0, r.getY(), juce::Colours::black.withAlpha (0.0f), 0, r.getY() + juce::jmin (9.0f, r.getHeight() * 0.55f), false }); g.fillRect (r);
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.30f * amount), r.getX(), 0, juce::Colours::black.withAlpha (0.0f), r.getX() + 5, 0, false }); g.fillRect (r);
}
// One reflection runs across the chrome
void Skin::flash (juce::Graphics& g, const juce::Path& key, float t) const
{
    const float w = juce::jlimit (16.0f, 46.0f, key.getBounds().getWidth() * 0.45f);
    light::wash (g, key, volt, 0.30f * t * t);
    light::glint (g, key, 1 - t, w, juce::Colours::white, 0.75f * juce::jmin (1.0f, t * 2.5f));
}

void Skin::wheel (juce::Graphics& g, juce::Rectangle<float> r, float value) const
{
    g.setColour (juce::Colours::black); g.fillRect (r);
    bevel (g, r, false, 1);
    const auto w = r.reduced (3);
    const float y = w.getBottom() - value * w.getHeight();
    for (float k = 0; k < w.getHeight(); k += 1)                  // a ribbed cylinder, lit from above
    {
        const float t = (k / w.getHeight()) * 2 - 1, turn = std::asin (juce::jlimit (-1.0f, 1.0f, t)) * 5.2f - (y - w.getCentreY()) * 0.16f;
        const float rib = 0.5f + 0.5f * std::sin (turn * 2.4f), light = std::sqrt (juce::jmax (0.0f, 1 - t * t)) * (t < 0 ? 1.0f : 0.75f);
        g.setColour (juce::Colour (0xff0a0d14).interpolatedWith (silver, light * (0.15f + 0.6f * rib * rib)));
        g.fillRect (w.getX(), w.getY() + k, w.getWidth(), 1.0f);
    }
    const float my = juce::jlimit (w.getY(), w.getBottom() - 3, std::round (y - 1.5f));
    g.setColour (juce::Colours::black); g.fillRect (w.getX(), my - 1, w.getWidth(), 5.0f);
    g.setColour (ice); g.fillRect (w.getX(), my, w.getWidth(), 3.0f);
}

void Skin::whiteKey (juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, const juce::String& name) const
{
    juce::ColourGradient c (down ? volt : juce::Colour (0xff8e9bb0), 0, r.getY(), down ? ice : juce::Colour (0xffe8f0fa), 0, r.getBottom(), false);
    c.addColour (0.55, down ? volt : juce::Colour (0xffc3cedd));
    g.setGradientFill (c); g.fillRect (r);
    if (over && ! down) { g.setColour (volt.withAlpha (0.25f)); g.fillRect (r); }
    bevel (g, r, ! down, 1);
    g.setColour (juce::Colours::black); g.fillRect (r.getRight() - 1, r.getY(), 1.0f, r.getHeight()); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.0f);
    if (name.isNotEmpty()) drawText (g, name, r.removeFromBottom (14).translated (0, -1), 10, down ? juce::Colours::white : juce::Colour (0xff1c2330));
}
void Skin::blackKey (juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over) const
{
    g.setColour (juce::Colours::black); g.fillRect (r);
    const auto f = r.reduced (2, 0).withTrimmedBottom (down ? 2.0f : 5.0f);
    g.setGradientFill ({ down ? cobalt : juce::Colour (0xff10151f), 0, f.getY(), down ? volt : juce::Colour (0xff4a566a), 0, f.getBottom(), false }); g.fillRect (f);
    g.setColour (juce::Colours::white.withAlpha (over ? 0.6f : 0.35f)); g.fillRect (f.getX(), f.getY(), 1.0f, f.getHeight()); g.fillRect (f.getX(), f.getBottom() - 1, f.getWidth(), 1.0f);
}

// Each LFO and each envelope has a colour of its own, warm for LFOs and green to gold for envelopes, none of them the blue
// that means "value". Grey for playing gestures, violet-blue for macros, white for the sequencer, steel for the rest.
juce::Colour Skin::cable (int s) const
{
    static constexpr juce::uint32 own[] = { 0xffb07bff, 0xffff5fc8, 0xffff8a5c, 0xff3fe0b0, 0xffa6e84a, 0xffffcb45 };
    if (s >= 1 && s <= 6)   return juce::Colour (own[s - 1]);
    if (s >= 7 && s <= 11)  return juce::Colour (0xff8b99b0);
    if (s >= 12 && s <= 15) return juce::Colour (0xff7d8cff);
    if (s == 16)            return juce::Colour (0xffdfe8f4);
    return juce::Colour (0xff46536b);
}

// Rubber: contact shadow, dark edge, body, shaded underside, and a soft highlight along the top.
void Skin::cableBody (juce::Graphics& g, const juce::Path& p, juce::Colour c, float strength, bool lit, float alpha) const
{
    const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::curved;
    const auto cap = juce::PathStrokeType::rounded;
    const float a = alpha * (0.35f + 0.65f * strength);
    const auto body = c.interpolatedWith (ground, 0.55f * (1 - strength));
    auto stroke = [&] (float w, juce::Colour col, float dx, float dy) { g.setColour (col); g.strokePath (p, juce::PathStrokeType (w, joint, cap), juce::AffineTransform::translation (dx, dy)); };
    stroke (7.0f, juce::Colours::black.withAlpha (0.20f * a), 4, 9);
    stroke (6.5f, juce::Colours::black.withAlpha (0.28f * a), 2.5f, 5);
    if (lit) { stroke (12.0f, volt.withAlpha (0.28f * a), 0, 0); stroke (9.0f, ice.withAlpha (0.75f * a), 0, 0); }
    stroke (7.4f, juce::Colour (0xff02040a).withAlpha (a), 0, 0);
    stroke (5.8f, body.darker (0.75f).withAlpha (a), 0, 0.3f);
    stroke (4.2f, body.withAlpha (a), 0, -0.5f);
    stroke (1.8f, body.brighter (0.55f).withAlpha (0.85f * a), -0.2f, -1.3f);
    stroke (0.8f, juce::Colours::white.withAlpha (0.55f * a * strength), -0.3f, -1.7f);
}

// Machined plug seen from the side: chrome collar, knurled sleeve, rubber strain relief.
void Skin::plug (juce::Graphics& g, juce::Point<float> at, juce::Point<float> towards, juce::Colour c, float strength, float alpha) const
{
    const float angle = std::atan2 (towards.y - at.y, towards.x - at.x), a = alpha * (0.4f + 0.6f * strength);
    const juce::Graphics::ScopedSaveState state (g);
    g.setColour (juce::Colours::black.withAlpha (0.35f * a)); g.fillEllipse (juce::Rectangle<float> (15, 15).withCentre (at + juce::Point<float> (1.5f, 3)));
    g.addTransform (juce::AffineTransform::rotation (angle).translated (at));
    const bool flip = std::cos (angle) < 0;                                                            // keep the light coming from above
    auto barrel = [&] (float x, float w, float h, juce::Colour hi, juce::Colour mid, juce::Colour lo)
    {
        juce::ColourGradient m (flip ? lo : hi, 0, -h * 0.5f, flip ? hi : lo, 0, h * 0.5f, false);
        m.addColour (flip ? 0.70 : 0.30, juce::Colours::white.interpolatedWith (hi, 0.4f)); m.addColour (0.5, mid);
        m.multiplyOpacity (a);
        g.setColour (juce::Colours::black.withAlpha (a)); g.fillRect (x - 0.8f, -h * 0.5f - 0.9f, w + 1.6f, h + 1.8f);
        g.setGradientFill (m); g.fillRect (x, -h * 0.5f, w, h);
    };
    const auto body = c.interpolatedWith (ground, 0.55f * (1 - strength));
    barrel (22, 9, 7.0f, body.brighter (0.4f), body, body.darker (0.9f));                              // strain relief
    for (int i = 0; i < 3; ++i) { g.setColour (juce::Colours::black.withAlpha (0.6f * a)); g.fillRect (24.0f + (float) i * 2.4f, -3.5f, 0.9f, 7.0f); }
    barrel (4, 18, 9.5f, silver, juce::Colour (0xff6d7b93), juce::Colour (0xff1b2331));                // sleeve
    for (int i = 0; i < 5; ++i) { g.setColour (juce::Colours::black.withAlpha (0.45f * a)); g.fillRect (8.0f + (float) i * 2.2f, -4.7f, 0.9f, 9.4f); }
    barrel (0, 4, 12.0f, chrome, silver, juce::Colour (0xff333f54));                                   // collar
    g.addTransform (juce::AffineTransform::rotation (-angle));
    g.setGradientFill ({ chrome.withMultipliedAlpha (a), -3, -4, juce::Colour (0xff2c3648).withMultipliedAlpha (a), 3, 5, false });
    g.fillEllipse (-6, -6, 12, 12);
    g.setColour (juce::Colours::black.withAlpha (0.7f * a)); g.drawEllipse (-6, -6, 12, 12, 1);
    g.setColour (juce::Colours::white.withAlpha (0.8f * a)); g.fillEllipse (-3.2f, -4.2f, 3.2f, 2.4f);
}

void Skin::header (juce::Graphics& g, juce::Rectangle<float> all) const
{
    metal (g, all, gunHi, gunLo, 1.0f); bevel (g, all, true, 2);
    const juce::Rectangle<float> badge (4, 4, 312, 56);
    drawArtCrop (g, Art::hero, badge, { 0.30f, 0.62f }, 1.3f, 0.62f);
    drawBlades (g, { 6, 5, 120, 54 }, false, false); drawBlades (g, { 194, 5, 120, 54 }, true, true);
    g.setColour (ground.withAlpha (0.35f)); g.fillRect (badge);
    bevel (g, badge, false, 2);
    drawArt (g, Art::logo, { 11, 13, 298, 38 });
    well (g, { 320, 5, 298, 54 });
    lcd (g, { 624, 4, 532, 56 });
}

void Skin::footer (juce::Graphics& g, juce::Rectangle<float> all) const
{
    metal (g, all, gunHi, gunLo, 1.0f); bevel (g, all, true, 2);
    well (g, { 6, 5, 112, 78 });
    lcd (g, { 38, 10, 47, 68 });
    for (int i = 0; i < 4; ++i) { well (g, { 123 + (float) i * 84, 5, 83, 78 }); g.setColour (screen); g.fillRect (126 + (float) i * 84, 69.0f, 77.0f, 12.0f); }
    well (g, { 461, 5, 58, 78 });
    g.setColour (juce::Colours::black); g.fillRect (522, 5, 708, 78);
    bevel (g, { 522, 5, 708, 78 }, false, 2);
}

void Skin::dialog (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title) const
{
    g.setColour (juce::Colours::black.withAlpha (0.72f)); g.fillAll();
    for (float y = 0; y < 660; y += 2) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (0.0f, y, 1240.0f, 1.0f); }
    for (int i = 0; i < 4; ++i)                                    // blades gripping the dialog from behind
        drawBlades (g, { i & 1 ? r.getRight() - 170 : r.getX() - 50, i & 2 ? r.getBottom() - 122 : r.getY() - 22, 220, 145 }, i & 1, i & 2);
    g.setColour (juce::Colours::black); g.fillRect (r.expanded (2));
    plate (g, r);
    const auto banner = r.reduced (4).withHeight (46);
    pane (g, Pane::browser, banner, 0);
    glass (g, banner); bevel (g, banner, false, 2);
    chromeText (g, title, banner.reduced (18, 0), 25, juce::Justification::centredLeft);
}

void Skin::asleep (juce::Graphics& g, juce::Rectangle<float> r, float t, float th, float body) const
{
    if (t < 0.01f) return;
    const auto bar = r.reduced (3).withHeight (th - 2);
    g.setColour (juce::Colour (0xff0b0e16).withAlpha (0.90f * t)); g.fillRect (bar);
    g.setColour (steel.withAlpha (0.30f * t)); for (float y = bar.getY() + 3; y < bar.getBottom() - 3; y += 3) g.fillRect (bar.getX() + 118, y, bar.getWidth() - 122, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (body * t)); g.fillRect (r.withTrimmedTop (th + 2).reduced (2, 0).withTrimmedBottom (2));
}
void Skin::emptyBay (juce::Graphics&, juce::Rectangle<float>) const {}
} // namespace ht::theme
