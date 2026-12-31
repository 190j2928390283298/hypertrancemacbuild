// The parametric EQ on the screen: its graph, which is on the effect's card and, larger, in the editor, and the editor itself.
// The editor lies over the cards only, so that LFOs and envelopes can be dragged from below onto its knobs.
#pragma once
#include "LfoEditor.h"

namespace ht
{
// The spectrum of what goes into one unit and of what comes out. Works only while something asks for it.
class EqSpectrum
{
public:
    static constexpr int kPoints = 180, kSize = 4096;
    bool update (const Processor&);                       // reads the newest sound. True if there is something new to draw
    void rest();                                          // back to silence
    float at (bool after, int point) const { return level[after ? 1 : 0][(size_t) point]; }           // in dB, tilted so that music looks level
    static float hz (int point) { return 20 * std::pow (1000.0f, (float) point / (kPoints - 1)); }
    static constexpr float kFloor = -96;
private:
    std::array<std::array<float, kPoints>, 2> level = [] { std::array<std::array<float, kPoints>, 2> a; for (auto& v : a) v.fill (kFloor); return a; }();
    std::vector<float> data, re, im, work; juce::uint32 seen = 0; bool idle = true;
};

// Drag a point: frequency and gain. Double-click adds a band, or removes one. The wheel and the two brackets of the selected
// band change its Q. Shift is slower, Alt keeps to one direction. A right-click offers the rest.
class EqCanvas : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    EqCanvas (Ui&, int unit, bool small_);
    int selected() const { return chosen; }
    bool isOn() const { return ui.proc.value (ui.proc.fxOnId (unit)) > 0.5f; }
    void select (int band);
    std::function<void()> changed;                        // another band is selected
    int analyzer = 0; float range = 18;                   // analyzer: 0 off, 1 before, 2 after, 3 both. range: dB above and below the middle
    juce::Point<float> toScreen (float hz, float db) const;
    juce::Point<float> pointOf (int band) const;          // where its handle is
    juce::Point<float> bracket (int band, bool upper) const;
    juce::Rectangle<float> plot() const { const auto r = getLocalBounds().toFloat(); return compact ? r.reduced (4) : r.withTrimmedLeft (30).withTrimmedRight (32).withTrimmedTop (8).withTrimmedBottom (17); }
    int addAt (juce::Point<float>);
    juce::PopupMenu menu (int band);
    const EqSpectrum& spectrum() const { return seen; }
    float curveAt (float hz) const;                       // what is drawn there, in dB
    void paint (juce::Graphics&) override;
    void resized() override { still.invalidate(); known.clear(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    struct Grab { enum What { nothing, point, lower, upper } what = nothing; int band = -1; bool operator== (const Grab& o) const { return what == o.what && band == o.band; } };
    Ui& ui; const int unit; const bool compact; int chosen = -1; Grab over, held; bool edited = false, within = false; juce::Point<float> mouse, grip; float startHz = 0, startDb = 0, startQ = 0; int axis = 0; juce::uint32 wheeled = 0;
    theme::Backdrop still; EqSpectrum seen; bool looking = false, moving = false, lit = true;
    std::vector<float> known, resting, alive, second, own;  // the controls it was drawn for; the curve without modulation, as it is now, of the other side, and of the selected band
    EqCurve curve; std::array<float, kFxControls> now {};
    float value (int band, int what) const { return ui.proc.fxValue (unit, peq::control (band, what)); }
    void set (int band, int what, float v) { ui.proc.setFxValue (unit, peq::control (band, what), v); }
    const EqBand& kind (int band) const { return ui.proc.eq (unit).band[(size_t) band]; }
    bool leveled (int band) const { return eqTypeInfo (kind (band).type).gain; }
    float height (int band, float gain, float q) const;   // of its point, in dB
    float xOf (float hz) const { const auto r = plot(); return r.getX() + r.getWidth() * std::log (hz / 20) / std::log (1000.0f); }
    float hzAt (float x) const { const auto r = plot(); return 20 * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
    float dbAt (float y) const { const auto r = plot(); return juce::jlimit (-range, range, (r.getCentreY() - y) * 2 * range / r.getHeight()); }
    Grab grabAt (juce::Point<float>) const;
    void begin() { if (! std::exchange (edited, true)) ui.proc.beginEdit (Snapshot::sound); }
    void work();
    void tick() override;
};

// A small number to drag up and down, for what is not a parameter
class NumberBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    NumberBox (const juce::String& caption, const juce::String& tip, float low, float high, float normal, std::function<juce::String (float)> text);
    void show (float v) { if (! juce::approximatelyEqual (v, value)) { value = v; repaint(); } }
    float get() const { return value; }
    std::function<void (float, bool first)> moved;        // first: the drag has just begun
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override     { from = place (value); fresh = true; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (moved) moved (normal, true); }
    void mouseEnter (const juce::MouseEvent&) override    { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { over = false; repaint(); }
private:
    juce::String caption; float low, high, normal, value; std::function<juce::String (float)> text; float from = 0; bool fresh = false, over = false;
    bool ratio() const { return low > 0; }                // equal distances multiply
    float place (float v) const { return ratio() ? std::log (v / low) / std::log (high / low) : (v - low) / (high - low); }
};

class EqEditor : public juce::Component, private Ticking
{
public:
    EqEditor (Ui&, int unit, int band, std::function<void()> close);
    ~EqEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    EqCanvas& drawing() { return canvas; }
    static constexpr int kTall = 466;                     // the height of the cards on the Effects tab
private:
    Ui& ui; const int unit; std::function<void()> close; EqCanvas canvas; theme::Backdrop still;
    MenuBox type, slope, place, analyzer, range; Action onOff, solo, remove, add, clear, dynamics, automatic, power, done; NumberBox threshold, attack, release;
    juce::OwnedArray<Knob> knobs, common; int made = -2, madeFor = -1; bool alone = false;
    void show();                                          // the controls of the selected band
    void edit (const std::function<void (EqBand&)>&);     // one undo step
    void change (const std::function<void (EqBand&)>&, bool first);
    void tick() override;
};
} // namespace ht
