// Sequencer tab: step grid with one lane per property, plus transport and scale settings.
#pragma once
#include "Widgets.h"

namespace ht
{
class StepGrid : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    explicit StepGrid (Ui&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    Ui& ui;
    int activeLane = -1, playing = -1, steps = 16, columns = 16, mode = 0, hoverStep = -1, hoverLane = -1;
    bool erasing = false, resetting = false;
    Pattern::Values shown {};
    motion::Cells lights { *this, [this] (int s) { repaint (cell (0, s % 100).withHeight ((float) getHeight()).expanded (2, 0).getSmallestIntegerContainer()); }, 30 };      // 0: step is on, 100: playhead
    static constexpr int kLabel = 60;
    juce::Rectangle<float> lane (int) const;
    juce::Rectangle<float> cell (int laneIndex, int step) const;
    void edit (juce::Point<float>);
    void tick() override;
};

// The same pattern as tracker rows. Click a step number to switch it on or off; drag a value up or down to change it.
class TrackerView : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    explicit TrackerView (Ui&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverStep = hoverLane = -1; repaint(); }
private:
    Ui& ui;
    int steps = 0, playing = -1, mode = 0, root = 60, dragLane = -1, dragStep = -1, hoverLane = -1, hoverStep = -1;
    float dragStart = 0;
    Pattern::Values shown {};
    motion::Cells lights { *this, [this] (int s) { repaint (0, kHead + s % 100 * kRow, getWidth(), kRow); }, 30 };
    static constexpr int kHead = 17, kRow = 16;
    static juce::Rectangle<int> column (int lane);
    void find (juce::Point<int>, int& lane, int& step) const;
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

class SeqPage : public juce::Component
{
public:
    explicit SeqPage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    Segments mode;
    Choice rate, direction, key, scale;
    Knob steps, octaves, transpose, swing, gate;
    Toggle latch;
    Action presets, randomise, clear, left, right, twice, save;
    MidiDrag drag;
    StepGrid grid;
    TrackerView tracker;
    std::unique_ptr<juce::FileChooser> chooser;
    void shift (int by);
};
} // namespace ht
