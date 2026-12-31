// LFO shapes: the menu on each LFO, and the editor that opens over the page.
#pragma once
#include "Widgets.h"

namespace ht
{
// Standard shapes, the drawn one, and every saved shape.
class ShapeMenu : public MenuBox, private Ticking
{
public:
    ShapeMenu (Ui&, int lfo);
    void showPopup() override;
private:
    int lfo; juce::String shown { "?" }; std::vector<PresetInfo> saved;
    void pick();
    void tick() override;
};

// A row of keys, one of them down.
class Picker : public juce::Component, public juce::SettableTooltipClient
{
public:
    Picker (juce::StringArray names, const juce::String& tip, std::function<void (int)> chosen);
    void set (int i) { if (i != current) { current = i; repaint(); } }
    int get() const  { return current; }
    std::function<juce::Colour (int)> tint;              // a coloured mark on each key
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override  { hover ((int) (e.position.x * (float) names.size() / (float) getWidth())); }
    void mouseExit (const juce::MouseEvent&) override    { hover (-1); }
private:
    juce::StringArray names; std::function<void (int)> chosen; int current = 0, over = -1;
    motion::Cells lights { *this, [this] (int) { repaint(); } };
    void hover (int i) { if (i != over) { over = i; repaint(); } }
};

// Drag points, the handles of a curve, or a line itself to bend it. Double-click adds a point or removes one.
class ShapeCanvas : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    explicit ShapeCanvas (Ui&, bool onMainPage = false);      // small: the picture on the main page, which edits the same way without a grid
    void show (int lfo);
    int gridX = 8, gridY = 8, join = LfoShape::line; bool painting = false;        // 0: no grid. join: for new points. painting: draws steps
    std::function<void()> changed;                       // another point is selected, or the shape is new
    const LfoShape& shape() const { return s; }
    int selected() const { return chosen; }
    void setJoin (int);                                  // of the selected segment, or of all of them if none is selected
    void apply (LfoShape next, const juce::String& name = {});           // one undo step
    juce::Point<float> toScreen (float x, float y) const;
    juce::Point<float> handle (int segment, bool second) const;
    void paint (juce::Graphics&) override;
    void resized() override { still.invalidate(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override    { if (over != Grab()) { over = {}; repaint(); } }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    static LfoShape steps (const LfoShape&, int count);
protected:
    const bool compact;
    struct Grab { enum What { nothing, point, first, second, segment } what = nothing; int index = -1; bool operator!= (const Grab& o) const { return what != o.what || index != o.index; } };
    Ui& ui; int lfo = 0, chosen = -1; LfoShape s; Grab over, held; bool edited = false, live = false; juce::Point<float> last; float at = 0, now = 0; juce::uint32 known = 0;
    theme::Backdrop still;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (compact ? 6.0f : 14.0f, compact ? 7.0f : 16.0f); }
    bool editable() const { return ! compact || ! lfoIsRandom ((int) ui.proc.value ("l" + juce::String (lfo + 1) + "_shape")); }
    juce::Point<float> fromScreen (juce::Point<float>) const;
    float snapped (float v, int grid, bool off) const { return off || grid <= 0 ? v : std::round (v * (float) grid) / (float) grid; }
    Grab grabAt (juce::Point<float>) const;
    void commit();                                       // the shape as it is now goes to the LFO
    void read();                                         // and back
    juce::uint32 mark() const;
    void addAt (juce::Point<float>, bool free);
    void removePoint (int);
    void paintStep (const juce::MouseEvent&);
    void tick() override;
};

// One cycle of an LFO on the main page, with a light where it is now. Its points, lines and handles are dragged right here; the
// random shapes have no cycle and leave a trail of what they did.
class LfoScreen : public ShapeCanvas
{
public:
    LfoScreen (Ui& u, int index);
    void paint (juce::Graphics&) override;
    void mouseExit (const juce::MouseEvent& e) override;
private:
    float set_[7] = {}; bool used = false; std::array<float, 64> trail {};
    void tick() override;
};

class LfoEditor : public juce::Component, private juce::ListBoxModel, private Ticking
{
public:
    LfoEditor (Ui&, int lfo, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    ShapeCanvas& drawing() { return canvas; }
private:
    Ui& ui; int lfo; std::function<void()> close;
    ShapeCanvas canvas; Picker tabs, tool, join; MenuBox across, up;
    juce::OwnedArray<Action> actions; Action done, assign, save, manage; juce::TextEditor name; juce::ListBox list { "Shapes", this };
    struct Controls { std::unique_ptr<Segments> mode; std::unique_ptr<Knob> rate, fade, phase; std::unique_ptr<Choice> div; std::unique_ptr<Toggle> sync, retrig; } controls[3];
    std::vector<PresetInfo> saved; std::vector<LfoShape> pictures; juce::StringArray names, groups;
    juce::String targets, status; bool failed = false;
    void show (int);
    void showGrid();
    void refresh();
    int getNumRows() override { return names.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void backgroundClicked (const juce::MouseEvent&) override {}
    void tick() override;
};
} // namespace ht
