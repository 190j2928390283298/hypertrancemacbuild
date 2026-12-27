#include "CorePage.h"
#include "Skin.h"
#include "Light.h"

namespace ht
{
using namespace theme;
using Point = juce::Point<float>;
namespace
{
    constexpr float kTau = juce::MathConstants<float>::twoPi, kPi = juce::MathConstants<float>::pi;
    const juce::Rectangle<float> kLeft { 4, 4, 300, 652 }, kMiddle { 308, 4, 624, 652 }, kRight { 936, 4, 300, 652 };
    const juce::Rectangle<float> kChassis { 312, 21, 616, 573 };
    constexpr const char* kCharacters[4] = { "Hollow", "Vocal", "Metallic", "Resonant" };
    inline float smooth (float a, float b, float v) { const float t = juce::jlimit (0.0f, 1.0f, (v - a) / (b - a)); return t * t * (3 - 2 * t); }
    constexpr float kHalo = 1.31f;                               // how far the light around the ball can reach, in radii
    inline juce::uint8 byte (float v) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (v * 255)); }
}

// ----------------------------------------------------------------- The ball
CoreSphere::CoreSphere() : blend ((size_t) (kLat * kLon))
{
    // What each character looks like, unrolled: latitude down, longitude across
    juce::Random r (7); std::vector<float> facet (16 * 48); for (auto& f : facet) f = r.nextFloat();
    for (auto& p : patterns) p.resize ((size_t) (kLat * kLon));
    for (int j = 0; j < kLat; ++j)
        for (int i = 0; i < kLon; ++i)
        {
            const float lat = (float) j / kLat * kPi, lon = (float) i / kLon * kTau, polar = std::sin (lat); const auto at = (size_t) (j * kLon + i);
            // Hollow: a cage of ribs with nothing between them
            const float rib = std::pow (std::abs (std::cos (lon * 5)), 34.0f / juce::jmax (0.25f, polar)), ring = std::pow (std::abs (std::cos (lat * 5)), 42.0f);
            patterns[0][at] = byte (juce::jmax (rib * smooth (0.12f, 0.5f, polar), ring * 0.8f) + 0.05f);
            // Vocal: slow liquid folds
            const float fold = std::sin (lon * 3 + 2.1f * std::sin (lat * 3 + std::sin (lon * 2))) * std::sin (lat * 2 + 1.3f * std::sin (lon * 2 + lat));
            patterns[1][at] = byte (0.10f + 0.90f * std::pow (0.5f + 0.5f * fold, 2.2f));
            // Metallic: plates, each catching the light differently
            const float u = lon / kTau * 48, v = lat / kPi * 16; const float du = std::abs (u - std::floor (u) - 0.5f) * 2, dv = std::abs (v - std::floor (v) - 0.5f) * 2;
            const float f = facet[(size_t) ((int) v % 16 * 48 + (int) u % 48)], edge = juce::jmin (smooth (0.98f, 0.84f, du), smooth (0.98f, 0.84f, dv));
            patterns[2][at] = byte (edge * (0.08f + 0.92f * f * f * f));
            // Resonant: fine standing waves
            const float wave = std::pow (0.5f + 0.5f * std::cos (lat * 44 + 1.2f * std::sin (lon * 4)), 5.0f) * (0.45f + 0.55f * std::pow (0.5f + 0.5f * std::cos (lon * 8), 2.0f));
            patterns[3][at] = byte (0.04f + 0.96f * wave);
        }
    setScale (1);
}

void CoreSphere::setScale (float s)
{
    s = juce::jlimit (0.5f, 2.0f, s); if (std::abs (s - drawnScale) < 0.0005f) return;
    drawnScale = s; size = (int) std::ceil (kArea * s - 0.01f); image = juce::Image (juce::Image::ARGB, size, size, true); pixels.clear(); around.clear();
    const float tilt = 0.36f, ct = std::cos (tilt), st = std::sin (tilt), half = kRadius * s, mid = kArea * 0.5f * s;
    auto unroll = [&] (float x, float y, float z, juce::uint8& lat, juce::uint16& lon)
    {
        const float yy = y * ct + z * st, zz = z * ct - y * st;                    // leans towards you, so the pole is in view
        lat = (juce::uint8) juce::jlimit (0, 255, (int) (std::acos (juce::jlimit (-1.0f, 1.0f, yy)) / kPi * 256));
        lon = (juce::uint16) ((int) ((std::atan2 (x, zz) / kTau + 1.0f) * kLon) & (kLon - 1));
    };
    for (int py = 0; py < size; ++py)
        for (int px = 0; px < size; ++px)
        {
            const float x = ((float) px + 0.5f - mid) / (half - 1), y = (mid - (float) py - 0.5f) / (half - 1), r2 = x * x + y * y, rr = std::sqrt (r2);
            if (rr > 0.975f && rr < kHalo) around.push_back ({ (juce::uint32) (py << 16 | px), (juce::uint16) juce::jmin (1023, (int) (rr / kHalo * 1024)) });
            const float cover = juce::jlimit (0.0f, 1.0f, (1 - rr) * (half - 1) + 0.5f); if (cover <= 0) continue;
            const float z = std::sqrt (juce::jmax (0.0f, 1 - r2));
            Pixel q {}; q.at = (juce::uint32) (py << 16 | px); q.cover = byte (cover);
            unroll (x, y, z, q.lat, q.lon);
            const float k = 0.60f, ix = x / k, iy = y / k, i2 = ix * ix + iy * iy;      // a second, smaller ball inside
            if (i2 < 1) { const float iz = std::sqrt (1 - i2); unroll (ix, iy, iz, q.innerLat, q.innerLon); q.inner = byte ((0.35f + 0.65f * iz) * smooth (1.0f, 0.86f, i2)); }
            q.shell = byte (0.34f + 0.66f * std::pow (1 - z, 0.75f));                   // looking along the glass at the rim, through it in the middle
            q.glow = byte (0.92f * std::exp (-r2 * 7.5f) + 0.30f * std::exp (-r2 * 1.6f));
            q.shade = byte (0.42f + 0.58f * juce::jlimit (0.0f, 1.0f, 0.55f + 0.5f * (-x * 0.45f + y * 0.65f + z * 0.45f)));
            // Glass: a window reflected at the top, a strip of floor at the bottom, and a bright rim
            const float rim = std::pow (1 - z, 3.4f), wx = (x + 0.20f) / 0.62f, wy = (y - 0.60f) / 0.27f, w = wx * wx + wy * wy;
            const float window = smooth (1.0f, 0.80f, w) * (0.10f + 0.42f * juce::jlimit (0.0f, 1.0f, 0.5f + wy * 0.6f)) * (std::abs (wx - 0.12f) < 0.022f ? 0.25f : 1.0f);
            const float fx = x - 0.10f, fy = y + 0.14f, floorLight = smooth (0.80f, 0.90f, std::sqrt (fx * fx + fy * fy)) * smooth (1.0f, 0.94f, rr) * smooth (-0.25f, -0.75f, y);
            const float spark = std::exp (-((x + 0.42f) * (x + 0.42f) + (y - 0.62f) * (y - 0.62f)) * 260) * 0.9f;
            const float edge = smooth (0.955f, 0.985f, rr) * (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, 0.5f - x * 0.4f + y * 0.6f));
            const float cold = rim * 0.55f + window * 0.55f + floorLight * 0.30f, white = window * 0.45f + spark + edge * 0.75f;
            q.shine = juce::Colour (byte (cold * 0.55f + white * 0.92f), byte (cold * 0.74f + white * 0.96f), byte (cold + white)).getARGB() & 0xffffffu;
            pixels.push_back (q);
        }
}

void CoreSphere::mix (float x)
{
    if (std::abs (x - blendX) < 0.0015f) return;
    blendX = x;
    const float pos = juce::jlimit (0.0f, 1.0f, x) * 3; const int a = juce::jmin (2, (int) pos), t = juce::roundToInt ((pos - (float) a) * 256);
    const auto* p = patterns[(size_t) a].data(); const auto* q = patterns[(size_t) a + 1].data(); auto* to = blend.data();
    for (int i = 0; i < kLat * kLon; ++i) to[i] = (juce::uint8) ((p[i] * (256 - t) + q[i] * t) >> 8);
}

const juce::Image& CoreSphere::render (const Look& l)
{
    mix (l.x);
    // How bright each latitude is: low resonators at the bottom, high ones at the top
    int band[kLat], inner[kLat];
    for (int j = 0; j < kLat; ++j)
    {
        const float at = (1 - ((float) j + 0.5f) / kLat) * 15; const int k = juce::jmin (14, (int) at);
        const float e = l.energy[(size_t) k] + (at - (float) k) * (l.energy[(size_t) k + 1] - l.energy[(size_t) k]);
        band[j] = juce::roundToInt (256 * l.lit * (0.34f + 0.42f * l.y + 1.9f * std::sqrt (juce::jmax (0.0f, e))));
        inner[j] = juce::roundToInt (256 * l.lit * (0.20f + 0.60f * l.y + 0.9f * l.level));
    }
    const int glow = juce::roundToInt (256 * l.lit * (0.20f + 0.34f * l.y + 0.62f * l.level));
    // Dark, cobalt, ice, white. More intensity bends the middle of it towards violet
    juce::uint32 ramp[768];
    const auto mid = volt.interpolatedWith (violet, 0.75f * l.y * l.y), high = ice.interpolatedWith (juce::Colours::white, 0.25f * l.y), deep = juce::Colour (0xff050a1e);
    for (int i = 0; i < 768; ++i)
    {
        const float v = (float) i / 767; juce::Colour c;
        if (v < 0.16f) c = deep.interpolatedWith (cobaltLo, v / 0.16f); else if (v < 0.42f) c = cobaltLo.interpolatedWith (mid, (v - 0.16f) / 0.26f);
        else if (v < 0.72f) c = mid.interpolatedWith (high, (v - 0.42f) / 0.30f); else c = high.interpolatedWith (juce::Colours::white, (v - 0.72f) / 0.28f);
        ramp[i] = c.getARGB();
    }
    const int turn = (int) (std::fmod (l.turn, 1.0f) * kLon), back = kLon * 4 - (int) (std::fmod (l.turn * 1.7f, 1.0f) * kLon);
    const auto* skinTexture = blend.data();
    juce::Image::BitmapData d (image, juce::Image::BitmapData::writeOnly); jassert (d.pixelStride == 4);
    auto place = [&d] (juce::uint32 at) { return reinterpret_cast<juce::PixelARGB*> (d.data + (int) (at >> 16) * d.lineStride) + (at & 0xffff); };
    {   // light around the ball
        const float reach = (1.20f + 0.10f * l.level) / kHalo, alpha = l.lit * (0.35f + 0.65f * l.level); const auto tint = volt.interpolatedWith (violet, 0.6f * l.y); juce::PixelARGB light[1024];
        for (int i = 0; i < 1024; ++i) { const float at = ((float) i + 0.5f) / 1024 / reach; light[i] = tint.withAlpha (alpha * (at < 0.45f ? 1 - 0.58f * at / 0.45f : juce::jmax (0.0f, 0.42f * (1 - at) / 0.55f))).getPixelARGB(); }
        for (const auto& q : around) *place (q.at) = light[q.r];
    }
    for (const auto& q : pixels)
    {
        const int outer = skinTexture[(size_t) q.lat * kLon + (size_t) ((q.lon + turn) & (kLon - 1))] * q.shell * band[q.lat];                 // 8 + 8 + 8 bits
        const int deepIn = q.inner == 0 ? 0 : skinTexture[(size_t) q.innerLat * kLon + (size_t) ((q.innerLon + back) & (kLon - 1))] * q.inner * inner[q.innerLat];
        const int light = juce::jmin (767, (outer * 3 + deepIn * 2 + q.glow * glow * 700) >> 16);
        // shaded, and the reflections added, red and blue in one go
        const juce::uint32 c = ramp[light], shade = 128u + (q.shade >> 1); juce::uint32 rb = ((c & 0xff00ffu) * shade >> 8 & 0xff00ffu) + (q.shine & 0xff00ffu), gr = ((c >> 8 & 255u) * shade >> 8) + (q.shine >> 8 & 255u);
        const juce::uint32 over = rb & 0x1000100u; rb = (rb | (over - (over >> 8))) & 0xff00ffu; gr = juce::jmin (255u, gr);
        juce::PixelARGB out (255, (juce::uint8) (rb >> 16), (juce::uint8) gr, (juce::uint8) rb);
        auto* to = place (q.at); if (q.cover < 255) { out.multiplyAlpha ((int) q.cover); to->blend (out); } else *to = out;
    }
    return image;
}

// ------------------------------------------------------------ The control
SphereControl::SphereControl (Ui& u) : ui (u), px (*u.proc.apvts.getParameter ("core_x")), py (*u.proc.apvts.getParameter ("core_y")), vblank (this, [this] { frame(); })
{
    setTooltip ("Drag to change the sound. Left to right runs through four characters: hollow, vocal, metallic and resonant. Up makes it stronger. Shift is finer, a double-click goes back to the start, and the mouse wheel changes the amount.");
    setTitle ("Engine Core sphere"); setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}
SphereControl::~SphereControl() { if (held) { px.endChangeGesture(); py.endChangeGesture(); } }

// The square of positions is stretched over the disc, so every corner can be reached and the grid lines bulge like a ball's.
Point SphereControl::spot (float x, float y) const
{
    const float a = x * 2 - 1, b = y * 2 - 1, r = kRadius * 0.93f;
    return centre() + Point (a * std::sqrt (1 - b * b * 0.5f) * r, -b * std::sqrt (1 - a * a * 0.5f) * r);
}
Point SphereControl::position (Point p) const
{
    auto q = (p - centre()) / (kRadius * 0.93f); float u = q.x, v = -q.y;
    if (const float r = std::sqrt (u * u + v * v); r > 1) { u /= r; v /= r; }
    const float s = juce::MathConstants<float>::sqrt2, u2 = u * u, v2 = v * v;
    auto root = [] (float n) { return std::sqrt (juce::jmax (0.0f, n)); };
    const float a = 0.5f * (root (2 + u2 - v2 + 2 * s * u) - root (2 + u2 - v2 - 2 * s * u)), b = 0.5f * (root (2 - u2 + v2 + 2 * s * v) - root (2 - u2 + v2 - 2 * s * v));
    return { juce::jlimit (0.0f, 1.0f, a * 0.5f + 0.5f), juce::jlimit (0.0f, 1.0f, b * 0.5f + 0.5f) };
}
bool SphereControl::hitTest (int x, int y) { return centre().getDistanceFrom (juce::Point<int> (x, y).toFloat()) <= kRadius; }

void SphereControl::set (Point p) { px.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p.x)); py.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p.y)); }
void SphereControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const Point now (px.getValue(), py.getValue());
    held = true; px.beginChangeGesture(); py.beginChangeGesture();
    grab = spot (now.x, now.y).getDistanceFrom (e.position) < 24 ? now - position (e.position) : Point();      // on the marker: hold it where it is. Elsewhere: bring it here
    set (position (e.position) + grab);
}
void SphereControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    if (e.mods.isShiftDown())                                     // a fifth of the speed, from wherever it is now
    {
        if (fine) set (Point (px.getValue(), py.getValue()) + Point (e.position.x - before.x, before.y - e.position.y) / (kRadius * 9.3f));
        before = e.position; fine = true;
        grab = Point (px.getValue(), py.getValue()) - position (e.position); return;
    }
    fine = false;
    set (position (e.position) + grab);
}
void SphereControl::mouseUp (const juce::MouseEvent&)
{
    if (! held) return;
    held = false; fine = false; px.endChangeGesture(); py.endChangeGesture();
}
void SphereControl::mouseMove (const juce::MouseEvent&) { over = true; }
void SphereControl::mouseDoubleClick (const juce::MouseEvent&)
{
    if (ui.proc.prefs->doubleClick.load() == 2) return;
    for (auto* p : { &px, &py }) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
}
void SphereControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int rule = ui.proc.prefs->wheel.load(); if (rule == 0) { Component::mouseWheelMove (e, w); return; }
    auto& p = *ui.proc.apvts.getParameter ("core_amount");
    p.beginChangeGesture(); p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p.getValue() + (w.isReversed ? -w.deltaY : w.deltaY) * (rule == 2 ? 0.04f : 0.25f))); p.endChangeGesture();
}

void SphereControl::frame()
{
    if (! isShowing()) { lastMs = 0; return; }
    // At 60 a second every refresh of a 60 Hz screen gets its picture, and faster screens every one or every second. Only
    // where drawing takes more than about 10 ms does it draw less often, rather than hold up the rest of the window.
    const int rate = ui.proc.prefs->coreFrames.load(); const double ms = juce::Time::getMillisecondCounterHiRes(), gap = juce::jmax (rate == 0 ? 60.0 : rate == 2 ? 9.5 : 30.0, cost * (rate == 2 ? 1.6 : 8));
    if (lastMs <= 0) lastMs = ms - gap;
    if (ms - lastMs < gap) return;
    advance ((float) juce::jmin (0.1, (ms - lastMs) * 0.001)); lastMs = ms;
}

void SphereControl::advance (float dt)
{
    const auto& core = ui.proc.engineCore(); const bool on = ui.proc.value ("core_on") > 0.5f, calm = motion::reduced();
    const bool sounding = ui.proc.activeVoices() > 0 || core.level.load() > 0.001f;
    auto ease = [dt] (float& v, float to, float ms) { v += (1 - std::exp (-dt * 1000 / ms)) * (to - v); if (std::abs (v - to) < 0.0008f) v = to; };
    // While it sounds, the marker is where the engine is, movement and modulation included. Otherwise it is where the controls are.
    const float tx = on && sounding ? core.shownX.load() : px.getValue(), ty = on && sounding ? core.shownY.load() : py.getValue();
    const float dx = tx - look.x, dy = ty - look.y;
    ease (look.x, tx, 28); ease (look.y, ty, 28); ease (look.lit, on ? 1.0f : 0.16f, 160);
    const float loud = on ? juce::jmin (1.0f, core.level.load()) : 0.0f; ease (look.level, loud, loud > look.level ? 25.0f : 140.0f);
    bool alive = loud > 0.002f;
    for (size_t k = 0; k < look.energy.size(); ++k) { const float e = on ? juce::jmin (1.0f, core.energy[k].load()) : 0.0f; ease (look.energy[k], e, e > look.energy[k] ? 20.0f : 120.0f); alive = alive || look.energy[k] > 0.002f; }
    const bool moved = std::abs (dx) + std::abs (dy) > 0.0015f;
    if (! calm)
    {
        ease (spin, on ? 0.035f + 0.05f * look.y + 0.12f * look.level + 0.5f * (std::abs (dx) + std::abs (dy)) : 0.0f, 260);
        look.turn += spin * dt; if (look.turn > 1000) look.turn -= 1000;
        if (std::abs (px.getValue() - seenX) + std::abs (py.getValue() - seenY) > 0.10f)
        {
            if (seenX >= 0 && ripples.size() < 5) ripples.push_back ({ Point (px.getValue(), py.getValue()), 0 });
            seenX = px.getValue(); seenY = py.getValue();
        }
    }
    for (auto& r : ripples) r.age += dt / 0.7f;
    ripples.erase (std::remove_if (ripples.begin(), ripples.end(), [] (const Ripple& r) { return r.age >= 1; }), ripples.end());
    trailAt = (trailAt + 1) % (int) trail.size(); trail[(size_t) trailAt] = { look.x, look.y };
    trailing = on && sounding && (ui.proc.value ("core_motion") > 0.005f || std::abs (core.shownX.load() - px.getValue()) + std::abs (core.shownY.load() - py.getValue()) > 0.02f);
    if ((calm || (! on && spin < 0.0005f)) && ! moved && ! alive && ripples.empty() && still && juce::approximatelyEqual (look.lit, on ? 1.0f : 0.16f)) return;      // nothing to show
    still = ! moved && ! alive;
    // What is drawn is round, so the corners of the square are left alone
    const int w = getWidth(), h = getHeight(), cut = juce::roundToInt ((float) w * 0.13f);
    repaint (cut, 0, w - 2 * cut, h); repaint (0, cut, cut, h - 2 * cut); repaint (w - cut, cut, cut, h - 2 * cut);
}

// A thin chrome hoop around the ball, seen at an angle. The half that is nearer is drawn after the ball.
void SphereControl::orbitRing (juce::Graphics& g, float size, float tilt, float roll, float bead, bool front) const
{
    const auto c = centre(); const float cr = std::cos (roll), sr = std::sin (roll);
    auto at = [&] (float a) { const float x = std::cos (a) * size, y = std::sin (a) * size * tilt; return c + Point (x * cr - y * sr, x * sr + y * cr); };
    juce::Path p; for (int i = 0; i <= 36; ++i) { const auto q = at ((front ? 0.0f : kPi) + kPi * (float) i / 36); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.strokePath (p, juce::PathStrokeType (5.5f), juce::AffineTransform::translation (0, 1.5f));
    g.setColour (front ? silver : gunHi); g.strokePath (p, juce::PathStrokeType (3.2f));
    g.setColour ((front ? chrome : steel).withAlpha (0.9f)); g.strokePath (p, juce::PathStrokeType (1.0f), juce::AffineTransform::translation (0, -0.8f));
    const float a = bead * kTau; if ((std::sin (a) >= 0) != front) return;
    const auto b = at (a); light::bloom (g, b, 16, ice, 0.25f + 0.6f * look.lit);
    g.setColour (juce::Colours::white.withMultipliedAlpha (0.35f + 0.65f * look.lit)); g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (b)); g.setColour (volt); g.drawEllipse (juce::Rectangle<float> (8, 8).withCentre (b), 1.2f);
}

void SphereControl::paint (juce::Graphics& g)
{
    const auto began = juce::Time::getMillisecondCounterHiRes();
    const auto c = centre(); const float t = look.turn;
    {   // the ball is drawn anew for the resolution of the screen, once that has settled
        const float now = g.getInternalContext().getPhysicalPixelScaleFactor(); if (std::abs (now - wantedScale) > 0.0005f) { scaleSince = wantedScale > 0 ? began : 0; wantedScale = now; }
        if (began - scaleSince > 200) ball.setScale (wantedScale);
    }
    for (int i = 0; i < 2; ++i) orbitRing (g, kRadius * (i ? 1.19f : 1.12f), i ? 0.30f : 0.22f, (i ? -0.42f : 0.30f) + 0.16f * std::sin (t * (i ? 2.2f : 1.6f) + (float) i), t * (i ? 2.0f : -1.4f) + 0.3f * (float) i + 10, false);

    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality); g.setOpacity (1);
    g.drawImageTransformed (ball.render (look), juce::AffineTransform::scale (1 / ball.scale()).translated (c - Point (CoreSphere::kArea, CoreSphere::kArea) * 0.5f));

    // The two lines of the present position, bent over the surface
    auto line = [&] (bool upright, float v, float alpha)
    {
        juce::Path p; for (int i = 0; i <= 24; ++i) { const float k = (float) i / 24; const auto q = upright ? spot (v, k) : spot (k, v); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
        g.setColour (juce::Colours::black.withAlpha (alpha * 0.6f)); g.strokePath (p, juce::PathStrokeType (3.0f)); g.setColour (ice.withAlpha (alpha)); g.strokePath (p, juce::PathStrokeType (1.2f));
    };
    const float shown = held ? 1.0f : isMouseOver() ? 0.85f : 0.62f;
    line (true, look.x, shown); line (false, look.y, shown);
    if (trailing)
    {
        const int n = (int) trail.size(); auto from = spot (trail[(size_t) trailAt].x, trail[(size_t) trailAt].y);
        for (int k = 1; k < n; ++k) { const auto& q = trail[(size_t) ((trailAt + n - k) % n)]; const auto to = spot (q.x, q.y); g.setColour (violet.withAlpha (0.75f * (1 - (float) k / (float) n))); if (from.getDistanceFrom (to) > 0.3f) g.drawLine ({ from, to }, 2.4f); from = to; }
        const auto home = spot (px.getValue(), py.getValue());                     // where the controls are, while the sound moves around it
        g.setColour (ice.withAlpha (0.8f)); g.drawEllipse (juce::Rectangle<float> (15, 15).withCentre (home), 1.4f);
    }
    for (const auto& r : ripples)
    {
        const auto at = spot (r.at.x, r.at.y), off = (at - c) / kRadius; const float size = 26 + 190 * r.age, lean = std::sqrt (juce::jmax (0.08f, 1 - off.x * off.x - off.y * off.y));
        const juce::Graphics::ScopedSaveState state (g); juce::Path edge; edge.addEllipse (juce::Rectangle<float> (kRadius * 2, kRadius * 2).withCentre (c)); g.reduceClipRegion (edge);
        juce::Path ring; ring.addEllipse (juce::Rectangle<float> (size * lean, size).withCentre ({})); g.setColour (ice.withAlpha (0.7f * (1 - r.age) * look.lit));
        g.strokePath (ring, juce::PathStrokeType (2.2f), juce::AffineTransform::rotation (std::atan2 (off.y, off.x)).translated (at));
    }
    const auto m = spot (look.x, look.y);
    light::bloom (g, m, held ? 34.0f : 26.0f, ice, 0.55f + 0.35f * look.level);
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawEllipse (juce::Rectangle<float> (19, 19).withCentre (m), 3.6f);
    g.setColour (juce::Colours::white); g.drawEllipse (juce::Rectangle<float> (19, 19).withCentre (m), 1.8f); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (m));

    for (int i = 0; i < 2; ++i) orbitRing (g, kRadius * (i ? 1.19f : 1.12f), i ? 0.30f : 0.22f, (i ? -0.42f : 0.30f) + 0.16f * std::sin (t * (i ? 2.2f : 1.6f) + (float) i), t * (i ? 2.0f : -1.4f) + 0.3f * (float) i + 10, true);
    cost += 0.15 * (juce::Time::getMillisecondCounterHiRes() - began - cost); ++pictures;
}

// -------------------------------------------------------------- Resonators
void ResonatorScreen::tick()
{
    if (! isShowing()) return;
    const auto& core = ui.proc.engineCore(); std::array<float, 26> now {}; const bool sounding = core.level.load() > 0.0005f;
    now[0] = ui.proc.value ("core_on"); now[1] = sounding ? core.shownX.load() : ui.proc.value ("core_x"); now[2] = sounding ? core.shownY.load() : ui.proc.value ("core_y"); now[3] = ui.proc.value ("core_amount"); now[4] = ui.proc.value ("core_tune"); now[5] = core.shownHz.load();
    for (int k = 0; k < 16; ++k) now[(size_t) k + 6] = std::round (std::sqrt (core.energy[(size_t) k].load()) * 100) / 100;
    if (now == last) return;
    last = now; repaint();
}
void ResonatorScreen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); lcd (g, r); const auto in = r.reduced (6, 5).withTrimmedBottom (11); const bool on = last[0] > 0.5f;
    auto xOf = [&in] (float hz) { return in.getX() + in.getWidth() * std::log (juce::jlimit (30.0f, 18000.0f, hz) / 30) / std::log (600.0f); };
    const float amount = last[3], tune = std::exp2 (last[4] / 12); const auto set = EngineCore::bands (last[1], last[2], amount, last[5], tune); const float dry = EngineCore::dryLevel (last[2], amount);
    for (float hz : { 100.0f, 1000.0f, 10000.0f }) { g.setColour (volt.withAlpha (0.25f)); g.fillRect (std::floor (xOf (hz)), in.getY(), 1.0f, in.getHeight()); drawText (g, hz < 1000 ? "100" : hz < 10000 ? "1k" : "10k", { xOf (hz) - 14, in.getBottom() + 1, 28, 11 }, 10, faint); }
    // What the whole bank does to the spectrum
    const int n = juce::roundToInt (in.getWidth() / 2); juce::Path p;
    for (int i = 0; i <= n; ++i)
    {
        const float hz = 30 * std::pow (600.0f, (float) i / (float) n); float re = dry, im = 0;
        for (const auto& b : set) { const float w = hz / juce::jmax (1.0f, b.hz), im2 = w / b.q, d = (1 - w * w) * (1 - w * w) + im2 * im2; re += b.gain * im2 * im2 / d; im += b.gain * im2 * (1 - w * w) / d; }
        const float db = juce::Decibels::gainToDecibels (std::sqrt (re * re + im * im), -60.0f), y = in.getY() + in.getHeight() * juce::jlimit (0.0f, 1.0f, (14 - db) / 48);
        if (i == 0) p.startNewSubPath (in.getX(), y); else p.lineTo (in.getX() + in.getWidth() * (float) i / (float) n, y);
    }
    auto under = p; under.lineTo (in.getRight(), in.getBottom()); under.lineTo (in.getX(), in.getBottom()); under.closeSubPath();
    if (on) area (g, under, in, 4, 0.5f);
    for (int k = 0; k < 16; ++k)
    {
        const float h = in.getHeight() * juce::jlimit (0.0f, 1.0f, last[(size_t) k + 6]); const float x = std::floor (xOf (set[(size_t) k].hz)) - 1;
        g.setColour ((on ? volt : steel).withAlpha (0.55f)); g.fillRect (x, in.getBottom() - 3, 3.0f, 3.0f);
        if (on && h > 1) { g.setGradientFill ({ juce::Colours::white, 0, in.getBottom() - h, volt, 0, in.getBottom(), false }); g.fillRect (x, in.getBottom() - h, 3.0f, h); }
    }
    trace (g, p, on ? ice : steel, 1.4f);
    glass (g, r); bevel (g, r, false, 2);
}

// ------------------------------------------------------------------- Page
CorePage::CorePage (Ui& u) : Ticking (u), sphere (u), ui (u)
{
    addAndMakeVisible (sphere);
    on = make<Toggle> (u, "core_on", "Engine Core");
    x = make<Knob> (u, "core_x", "X"); y = make<Knob> (u, "core_y", "Y"); amount = make<Knob> (u, "core_amount", "Amount");
    tune = make<Knob> (u, "core_tune", "Tune"); track = make<Knob> (u, "core_track", "Follow keys"); mix = make<Knob> (u, "core_mix", "Mix"); out = make<Knob> (u, "core_out", "Output");
    drive = make<Knob> (u, "core_drive", "Drive"); feedback = make<Knob> (u, "core_feedback", "Feedback"); body = make<Knob> (u, "core_body", "Low end"); tone = make<Knob> (u, "core_tone", "Tone"); spread = make<Knob> (u, "core_spread", "Spread");
    motion = make<Knob> (u, "core_motion", "Motion"); rate = make<Knob> (u, "core_rate", "Rate"); div = make<Choice> (u, "core_div"); sync = make<Toggle> (u, "core_sync", "Sync");
    orbit = make<Segments> (u, "core_orbit", juce::StringArray { "Circle", "Figure 8", "Sweep", "Drift" }, false, 4);
    place = make<Segments> (u, "core_place", juce::StringArray { "Before effects", "After effects" });
    screen = make<ResonatorScreen> (u);
    for (const auto& p : ui.bank.list (Kind::Core)) if (p.isFactory() && presets.size() < 18) presets.push_back (p);
    for (size_t i = 0; i < presets.size(); ++i)
    {
        auto* b = bank.add (new Action (presets[i].name, presets[i].category + (presets[i].tags.isEmpty() ? juce::String() : ": " + presets[i].tags.joinIntoString (", ")) + ".", [this, i]
        {
            ui.bank.load (Kind::Core, presets[i]); ui.proc.setValue ("core_on", 1); loaded = (int) i; loadedValues = values(); tick();
        }));
        addAndMakeVisible (b);
    }
    make<Action> ("All presets", "Your own presets, and saving, renaming and deleting.", [this] { ui.openBrowser (Kind::Core, {}); })->setBounds (12, 623, 92, 24);
    make<Action> ("Randomise", "New Engine Core settings. The rest of the sound stays as it is.", [this] { ui.proc.randomise (Kind::Core); })->setBounds (107, 623, 92, 24);
    make<Action> ("Reset", "Back to the starting settings.", [this] { ui.proc.initialise (Kind::Core); })->setBounds (202, 623, 92, 24);
}
juce::Rectangle<int> CorePage::plate (int c) { return { c % 2 ? 826 : 316, c < 2 ? 25 : 526, 98, 64 }; }
juce::Rectangle<int> CorePage::stop (int k) { return { 330 + k * 146, 599, 142, 22 }; }

void CorePage::resized()
{
    backdrop.invalidate();
    on->setBounds (14, 26, 150, 18);
    x->setBounds (14, 52, 88, 92); y->setBounds (110, 52, 88, 92); amount->setBounds (206, 52, 88, 92);
    Knob* second[] = { tune, track, mix, out }; for (int i = 0; i < 4; ++i) second[i]->setBounds (12 + i * 72, 174, 68, 66);
    // Grouped by what they do, in two columns
    int down[2] = { 266, 266 }; heads.clear();
    for (int i = 0; i < bank.size(); ++i)
    {
        const auto& group = presets[(size_t) i].category; const int c = group == "Bass" || group == "Metallic" || group == "Resonant" || group == "Extreme"; const int left = 12 + c * 143;
        if (i == 0 || presets[(size_t) i - 1].category != group) { heads.push_back ({ group, { left + 2, down[c] + 2, 136, 12 } }); down[c] += 16; }
        bank[i]->setBounds (left, down[c], 140, 21); down[c] += i + 1 < bank.size() && presets[(size_t) i + 1].category == group ? 23 : 27;
    }
    screen->setBounds (944, 25, 284, 150);
    Knob* sound[] = { drive, feedback, body, tone, spread }; for (int i = 0; i < 5; ++i) sound[i]->setBounds (944 + i * 57, 202, 55, 66);
    motion->setBounds (944, 304, 80, 80); rate->setBounds (1034, 304, 80, 80); div->setBounds (1040, 336, 70, 18); sync->setBounds (1136, 322, 80, 18);
    orbit->setBounds (944, 392, 284, 20);
    place->setBounds (944, 622, 284, 22);
    sphere.setBounds (juce::Rectangle<int> (480, 480).withCentre ({ 620, 307 }));
}
std::vector<float> CorePage::values() const
{
    std::vector<float> v; for (auto* p : ui.proc.getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); q->paramID.startsWith ("core_") && q->paramID != "core_on") v.push_back (q->getValue());
    return v;
}
juce::StringArray CorePage::readouts() const
{
    const auto& core = ui.proc.engineCore(); const bool lit = ui.proc.value ("core_on") > 0.5f, live = lit && ui.proc.activeVoices() > 0;
    const float vx = live ? core.shownX.load() : ui.proc.value ("core_x"), vy = live ? core.shownY.load() : ui.proc.value ("core_y"), hz = core.shownHz.load();
    const auto name = EngineCore::describe (vx); const int note = juce::roundToInt (69 + 12 * std::log2 (hz / 440));
    const char* force[] = { "Subtle", "Present", "Strong", "Intense", "Extreme" };
    return { juce::String (vx * 100, 1), juce::String (vy * 100, 1), name.upToFirstOccurrenceOf (" >", false, false), name.contains (">") ? name.fromFirstOccurrenceOf ("> ", false, false) : juce::String(), force[juce::jlimit (0, 4, (int) (vy * ui.proc.value ("core_amount") * 6))],
             live ? juce::MidiMessage::getMidiNoteName (note, true, true, 4) : juce::String ("--"), live ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String ("no note"), lit ? "On" : "Off", juce::String (juce::roundToInt (vx * 1000)) };
}
void CorePage::tick()
{
    if (! isShowing()) return;
    const bool s = ui.proc.value ("core_sync") > 0.5f; rate->setVisible (! s); div->setVisible (s);
    if (loaded >= 0 && values() != loadedValues) loaded = -1;
    for (int i = 0; i < bank.size(); ++i) if (bank[i]->getToggleState() != (i == loaded)) bank[i]->setToggleState (i == loaded, juce::dontSendNotification);
    if (const auto now = readouts(); now != shown) { shown = now; for (int c = 0; c < 4; ++c) repaint (plate (c)); repaint (312, 594, 616, 58); repaint (944, 440, 284, 180); }
    const float place_ = ui.proc.value ("core_place"); if (! juce::approximatelyEqual ((float) (double) getProperties().getWithDefault ("place", -1.0), place_)) { getProperties().set ("place", place_); repaint (944, 440, 284, 180); }
}
void CorePage::mouseDown (const juce::MouseEvent& e)
{
    for (int k = 0; k < 4; ++k) if (stop (k).contains (e.getPosition())) { ui.proc.beginEdit(); ui.proc.setValue ("core_x", (float) k / 3); }
}

void CorePage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        auto head = [&b] (const char* s, float px, float py) { drawText (b, s, { px, py, 200, 12 }, 10, label, juce::Justification::centredLeft, true); };
        window (b, kLeft, "Core controls"); well (b, { 8, 48, 292, 100 }); head ("Tuning and level", 12, 156); well (b, { 8, 170, 292, 74 }); for (const auto& [name, at] : heads) drawText (b, name, at.toFloat(), 10, dim, juce::Justification::centredLeft, true);
        window (b, kMiddle, "Engine Core"); drawArt (b, Art::hub, kChassis); bevel (b, kChassis, false, 2);
        window (b, kRight, "Resonators"); head ("Sound", 944, 184); well (b, { 940, 198, 292, 74 }); head ("Movement", 944, 284); well (b, { 940, 298, 292, 90 });
        head ("Place in the signal", 944, 424);
        for (int c = 0; c < 4; ++c) { const auto r = plate (c).toFloat(); lcd (b, r); }
        lcd (b, { 316, 597, 608, 52 });
        const juce::Rectangle<float> flow (944, 440, 284, 174); lcd (b, flow);
    });

    const auto& s = shown; const bool lit = s.size() > 7 && s[7] == "On";
    if (s.size() > 8)
    {
        auto small = [&g] (const juce::String& t, juce::Rectangle<float> r, juce::Colour c, juce::Justification j = juce::Justification::centredLeft, bool bold = false) { drawText (g, t, r, 10, c, j, bold); };
        // The sphere has this page drawn behind it sixty times a second, so whatever lies elsewhere is left out
        auto r = plate (0).toFloat().reduced (8, 5);
        if (g.clipRegionIntersects (plate (0).getUnion (plate (1))) || g.clipRegionIntersects (plate (2).getUnion (plate (3))))
        {
        small ("X", r.withHeight (26), faint); drawText (g, s[0], r.withHeight (26), 20, hot, juce::Justification::centredRight, true); small ("Y", r.withTrimmedTop (28), faint); drawText (g, s[1], r.withTrimmedTop (28), 20, hot, juce::Justification::centredRight, true);
        r = plate (1).toFloat().reduced (8, 5);
        small ("Character", r.withHeight (12), faint); small (s[2], r.withTrimmedTop (14).withHeight (14), hot, juce::Justification::centredLeft, true); if (s[3].isNotEmpty()) small ("> " + s[3], r.withTrimmedTop (28).withHeight (14), ice, juce::Justification::centredLeft, true); small (s[4], r.withTrimmedTop (41).withHeight (14), violet);
        r = plate (2).toFloat().reduced (8, 5);
        small ("Tuned to", r.withHeight (12), faint); drawText (g, s[5], r.withTrimmedTop (13).withHeight (24), 20, hot, juce::Justification::centredLeft, true); small (s[6], r.withTrimmedTop (41).withHeight (14), ice);
        r = plate (3).toFloat().reduced (8, 5);
        small ("Engine", r.withHeight (12), faint); drawText (g, s[7], r.withTrimmedTop (13).withHeight (24), 20, lit ? hot : mute, juce::Justification::centredLeft, true); small (lit ? "In the signal" : "Bypassed", r.withTrimmedTop (41).withHeight (14), lit ? ice : faint);
        for (int c = 0; c < 4; ++c) { glass (g, plate (c).toFloat()); bevel (g, plate (c).toFloat(), false, 2); }

        }
        // Under the sphere: how far along X we are
        if (g.clipRegionIntersects ({ 312, 594, 616, 60 }))
        {
        const float at = (float) s[8].getIntValue() / 1000, x0 = (float) stop (0).getCentreX(), x1 = (float) stop (3).getCentreX(), px = x0 + at * (x1 - x0);
        for (int k = 0; k < 4; ++k) { const float closeness = juce::jlimit (0.0f, 1.0f, 1 - std::abs (at * 3 - (float) k)); drawText (g, kCharacters[k], stop (k).toFloat(), 10, closeness > 0.18f ? faint.interpolatedWith (hot, closeness) : faint, juce::Justification::centred, closeness > 0.5f); g.setColour (closeness > 0.5f ? ice : steel); g.fillRect ((float) stop (k).getCentreX() - 1, 621.0f, 3.0f, 9.0f); }
        for (float q = x0; q <= x1; q += 6) { g.setColour (q <= px ? volt : cobaltLo); g.fillRect (q, 624.0f, 4.0f, 3.0f); }
        light::bloom (g, { px, 625.5f }, 16, ice, lit ? 0.8f : 0.25f); g.setColour (juce::Colours::white); g.fillRect (std::round (px) - 1, 619.0f, 3.0f, 13.0f);
        if (! lit) drawText (g, "Engine Core is off. Switch it on at the top left to hear it.", { 316, 634, 608, 12 }, 10, notice);
        glass (g, { 316, 597, 608, 52 });

        }
        // The path of the sound
        const juce::Rectangle<float> flow (944, 440, 284, 174); if (! g.clipRegionIntersects (flow.getSmallestIntegerContainer())) return; const bool after = ui.proc.value ("core_place") > 0.5f;
        const juce::String steps[] = { "Oscillators", "Filters", after ? "Effects A to J" : "Engine Core", after ? "Engine Core" : "Effects A to J", "Volume and output" };
        for (int k = 0; k < 5; ++k)
        {
            const bool mine = k == (after ? 3 : 2); const auto box = juce::Rectangle<float> (150, 22).withCentre ({ flow.getCentreX(), flow.getY() + 20 + (float) k * 33.5f });
            g.setColour (mine ? (lit ? cobalt : unlit) : cobaltLo.withAlpha (0.55f)); g.fillRect (box); g.setColour (mine ? (lit ? hot : steel) : volt.withAlpha (0.7f)); g.drawRect (box, 1.0f);
            drawText (g, steps[k], box, 10, mine ? (lit ? hot : faint) : read, juce::Justification::centred, mine);
            if (k < 4) arrow (g, { box.getCentreX(), box.getBottom() + 6 }, 2, mine && lit ? hot : volt);
        }
        glass (g, flow); bevel (g, flow, false, 2);
    }
}
} // namespace ht
