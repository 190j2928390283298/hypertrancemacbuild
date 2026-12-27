// Engine Core tab. The sphere is a control and a display: drag across it to set X and Y, and it shows what the
// sound engine reports back. The audio never waits for it; it only reads atomics (see dsp/Core.h).
#pragma once
#include "Widgets.h"

namespace ht
{
// The ball itself and the light around it, shaded per pixel into an image that has the resolution of the screen, so that
// it is copied there without being scaled. Knows nothing about parameters.
class CoreSphere
{
public:
    static constexpr float kRadius = 188, kArea = 480;       // the ball, and the square it is drawn in, at scale 1
    struct Look { float x = 0.33f, y = 0.4f, turn = 0, level = 0, lit = 1; std::array<float, 16> energy {}; };      // turn: in revolutions. lit: 0 when the engine is off
    CoreSphere();
    void setScale (float pixelsPerUnit);                     // takes some tens of milliseconds when it changes
    float scale() const { return drawnScale; }
    const juce::Image& render (const Look&);
private:
    static constexpr int kLat = 256, kLon = 512;
    struct Halo { juce::uint32 at; juce::uint16 r; };        // r: distance from the centre, 0 to 1023 over the largest halo
    struct Pixel { juce::uint32 at, shine; juce::uint16 lon, innerLon; juce::uint8 lat, innerLat, shell, inner, glow, shade, cover; };       // at: row and column. shine: rgb
    std::vector<Pixel> pixels; std::vector<Halo> around; int size = 0; float drawnScale = 0;
    std::array<std::vector<juce::uint8>, 4> patterns;        // one skin for each character
    std::vector<juce::uint8> blend;                          // the present mixture
    float blendX = -1;
    juce::Image image;
    void mix (float x);
};

class SphereControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SphereControl (Ui&);
    ~SphereControl() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override             { over = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;      // amount
    bool hitTest (int x, int y) override;
    juce::Point<float> spot (float x, float y) const;             // where a position sits on the ball
    juce::Point<float> position (juce::Point<float>) const;       // and back, limited to 0..1
    void advance (float seconds);                                 // moves the animation on, for tests and pictures
    static constexpr float kRadius = CoreSphere::kRadius;
    int pictures = 0;                                             // drawn so far, for tests
private:
    Ui& ui;
    juce::RangedAudioParameter &px, &py;
    CoreSphere ball; CoreSphere::Look look; float wantedScale = 0; double scaleSince = 0;
    juce::VBlankAttachment vblank;
    double lastMs = 0, cost = 0;                                  // cost: what one picture takes to draw, in milliseconds
    bool over = false, held = false, still = false;
    bool fine = false; juce::Point<float> before;                 // dragging with Shift
    juce::Point<float> grab;                                      // from the pointer to the marker, in positions
    float seenX = -1, seenY = -1, spin = 0;
    std::array<juce::Point<float>, 26> trail {}; int trailAt = 0; bool trailing = false;
    struct Ripple { juce::Point<float> at; float age; };
    std::vector<Ripple> ripples;
    juce::Point<float> centre() const { return getLocalBounds().toFloat().getCentre(); }
    void frame();
    void set (juce::Point<float> position);
    void orbitRing (juce::Graphics&, float size, float tilt, float roll, float bead, bool front) const;
};

// The sixteen resonators: where each one sits, how strong it is, and which are sounding.
class ResonatorScreen : public juce::Component, private Ticking
{
public:
    explicit ResonatorScreen (Ui& u) : Ticking (u), ui (u) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; std::array<float, 26> last {};
    void tick() override;
};

class CorePage : public juce::Component, private Ticking
{
public:
    explicit CorePage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    SphereControl sphere;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    juce::OwnedArray<juce::Component> owned;
    template <typename T, typename... A> T* make (A&&... a) { auto* c = new T (std::forward<A> (a)...); owned.add (c); addAndMakeVisible (c); return c; }
    Toggle *on, *sync; Knob *x, *y, *amount, *tune, *track, *drive, *feedback, *body, *tone, *spread, *mix, *out, *motion, *rate; Choice* div;
    Segments *orbit, *place; ResonatorScreen* screen;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> heads;
    std::vector<PresetInfo> presets; juce::OwnedArray<Action> bank; int loaded = -1; std::vector<float> loadedValues;
    std::vector<float> values() const;
    juce::StringArray shown;                                      // the readouts as last drawn
    juce::StringArray readouts() const;
    static juce::Rectangle<int> plate (int corner);
    static juce::Rectangle<int> stop (int character);             // the four labels under the sphere
    void tick() override;
};
} // namespace ht
