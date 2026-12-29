// Sequencer tab: step grid with one lane per property, plus transport and scale settings.
#pragma once
#include "Widgets.h"

namespace ht
{
// A vertical list that is longer than its window: remembers where it is and draws a slim bar beside it.
class Roll : public juce::ScrollBar, private juce::ScrollBar::Listener
{
public:
    explicit Roll (std::function<void (int)> moved) : ScrollBar (true), fn (std::move (moved)) { setAutoHide (false); addListener (this); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); }
    void set (int total, int visible, int first) { setRangeLimits (0, total, juce::dontSendNotification); setCurrentRange (first, visible, juce::dontSendNotification); }
private:
    std::function<void (int)> fn;
    void scrollBarMoved (juce::ScrollBar*, double at) override { fn (juce::roundToInt (at)); }
};

// Notes: click an empty place to put one there, drag its body to move it, its right end to change how long it is, and
// hold the right button to wipe notes away. Clicking a note plays it. The other lanes hold one value for each step.
// Ctrl and the mouse wheel zoom along the steps, for all lanes together. The middle button takes hold of the picture itself
// and drags it, across and up and down. What is shown is not part of the pattern: undo and redo leave it alone. While the sequencer is off nothing here can be edited.
class StepGrid : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    explicit StepGrid (Ui&);
    ~StepGrid() override { quiet(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override     { hoverStep = hoverLane = hoverNote = -1; hoverEnd = false; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    // Where things are, also for tests
    juce::Rectangle<float> noteBounds (int step) const;   // the bar of a note as drawn, empty if there is none
    juce::Point<float> placeOf (int step, int semitone) const;
    int noteAt (juce::Point<float>, bool* atEnd = nullptr) const;
    int topNote() const { return top; }
    void scrollTo (int highest);                          // the pitch in the first visible row
    void showNotes();                                     // scrolls so that the pattern can be seen
    juce::Rectangle<float> plaque() const;                // the OFF sign, which switches it on
    float timeAt (float x) const                          { const auto r = lane (laneOn); return from + (x - r.getX()) / r.getWidth() * view; }      // in steps
    float stepsShown() const { return view; }
    float firstShown() const { return from; }
    void zoom (float factor, float x);                    // more than 1: closer. What is at x stays there
    void pan (float steps);
    static constexpr int kRowsShown = 26, kRowHeight = 9;
private:
    enum class Hold { nothing, paint, move, resize, erase, value };
    Ui& ui;
    int activeLane = -1, playing = -1, steps = 16, columns = 16, mode = 0, hoverStep = -1, hoverLane = -1, hoverNote = -1, root = 60, top = 13;
    // The part of the pattern that is shown, in steps, and where zooming is taking it
    static constexpr float kClosest = 4; float view = 16, from = 0, viewTo = 16, fromTo = 0;
    struct Glide : motion::Client { StepGrid& g; explicit Glide (StepGrid& o) : g (o) {} bool step (float ms) override { return g.glide (ms); } void go() { wake(); } } motion_ { *this };
    bool glide (float ms);
    void aim (float newView, float newFrom, bool atOnce);
    void follow (juce::Point<float>);                     // brings more of the pattern when something is dragged over the edge
    juce::Rectangle<float> strip() const;                 // shows which part it is, and moves it
    bool live() const { return ui.proc.value ("seq_mode") > 0.5f; }         // the parameter itself: the picture may be a moment behind
    void letGo();
public:
    bool draggingView() const { return dragging; }
private:
    float pressTime = 0; bool panning = false, moved = false; int loads = -1;      // loads: Processor::patternLoads when the view was last fitted to a pattern
    bool dragging = false; juce::Point<float> dragFrom; float dragStart = 0; int dragTop = 0;             // the picture is being dragged with the middle button: from where, and what was shown then
    bool inRoll (juce::Point<float>) const;
    Hold hold = Hold::nothing; int heldStep = -1; bool erasing = false, resetting = false, begun = false, hoverEnd = false; juce::Point<float> last, press; float pressPitch = 0, pressGate = 0; int heard = -1;
    Roll roll { [this] (int first) { scrollTo (kNoteHigh - first); } };
    Pattern::Values shown {};
    motion::Cells lights { *this, [this] (int s) { repaint (cell (0, s % 100).withHeight ((float) getHeight()).expanded (2, 0).getSmallestIntegerContainer()); }, 30 };      // 0: step is on, 100: playhead
    static constexpr int kLabel = 60, kBar = 12;
    juce::Rectangle<float> lane (int) const;
    juce::Rectangle<float> cell (int laneIndex, int step) const;
    int stepAt (float x) const;
    int noteFor (float y) const                           { return juce::jlimit (kNoteLow, kNoteHigh, top - (int) std::floor ((y - lane (laneNote).getY()) / kRowHeight)); }
    void edit (juce::Point<float>);
    void put (int l, int s, float v)                      { ui.proc.editPattern (l, s, v, begun); }      // every change to the pattern goes through here
    void hear (int step);                                 // the note of a step, once for each pitch
    void quiet()                                          { if (std::exchange (heard, -1) >= 0) ui.proc.endAudition(); }
    void erase (juce::Point<float> from, juce::Point<float> to);
    void tick() override;
};
int soundingNote (const Processor&, int semitone);        // what a pitch of the pattern plays with the key that is held, or middle C

// The same pattern as tracker rows. Click a step number to switch it on or off; drag a value up or down to change it.
class TrackerView : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    explicit TrackerView (Ui&);
    ~TrackerView() override { quiet(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override       { quiet(); wiping = false; grabRow = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverStep = hoverLane = -1; repaint(); }
    int firstRow() const { return first; }
    void scrollTo (int row);
    static constexpr int kHead = 17, kRow = 16;
private:
    Ui& ui;
    int steps = 0, playing = -1, mode = 0, root = 60, dragLane = -1, dragStep = -1, hoverLane = -1, hoverStep = -1, first = 0;
    float dragStart = 0; int heard = -1, grabRow = -1; bool wiping = false, begun = false;      // grabRow: first row when the middle button took hold of the list
    bool live() const { return ui.proc.value ("seq_mode") > 0.5f; }
    void put (int l, int s, float v) { ui.proc.editPattern (l, s, v, begun); }
    void hear();
    void quiet() { if (std::exchange (heard, -1) >= 0) ui.proc.endAudition(); }
    Roll roll { [this] (int row) { scrollTo (row); } };
    Pattern::Values shown {};
    motion::Cells lights { *this, [this] (int s) { repaint (0, kHead + (s % 100 - first) * kRow, getWidth(), kRow); }, 30 };
    int rowsShown() const { return (getHeight() - kHead) / kRow; }
    static juce::Rectangle<int> column (int lane);
    void find (juce::Point<int>, int& lane, int& step) const;
    void tick() override;
};

// The pattern's name, with every pattern to choose from.
class PatternMenu : public MenuBox, private Ticking
{
public:
    explicit PatternMenu (Ui&);
    void showPopup() override;
private:
    juce::String shown { "?" }; std::vector<PresetInfo> all;
    void tick() override;
};

// Drag this into the DAW to drop the pattern as a MIDI clip.
class MidiDrag : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDrag (Ui&);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { started = false; }
private:
    Ui& ui; bool started = false;
};

class SeqPage : public juce::Component, private Ticking
{
public:
    explicit SeqPage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
    StepGrid& notes() { return grid; }
    TrackerView& data() { return tracker; }
    void savePattern (bool asNew);                        // at once under its own name, or after asking for one
    juce::String status() const { return state; }         // what the sign beside the name says
    enum Working { off, waiting, playing };
    Working working() const;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    motion::Cells lights { *this, [this] (int) { repaint(); } };
    juce::ToggleButton power { "Sequencer" };
    Segments mode, newNote;
    Choice rate, direction, key, scale;
    Knob steps, octaves, transpose, swing, gate;
    Toggle latch;
    Action previous, next, keep, keepAs, withSound, presets, randomise, clear, left, right, twice, save;
    PatternMenu name; juce::ToggleButton hear { "Hear notes" };
    MidiDrag drag;
    StepGrid grid;
    TrackerView tracker;
    std::unique_ptr<juce::FileChooser> chooser; std::unique_ptr<juce::TextEditor> entry;
    juce::String state, message; bool edited = false, failed = false; int messageTicks = 0, lastMode = 1, shownWorking = -1, shownStep = -2;
    void shift (int by);
    void say (const juce::String&, bool bad = false);
    void closeEntry();
    void tick() override;
};
} // namespace ht
