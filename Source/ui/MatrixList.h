// The Matrix tab as a list: one row per route, read from left to right. Pick a source, set the amount, pick a
// target. The rows are the same sixteen routes that the router on the Oscillators tab and the cables show.
#pragma once
#include "../Routing.h"
#include "Widgets.h"

namespace ht
{
// Which route is selected, shared by every view of the matrix.
struct MatrixSelection
{
    int slot = -1;
    std::function<void()> changed;
    void set (int s) { if (s != slot) { slot = s; if (changed) changed(); } }
};
juce::Colour cableColour (int source);

class MatrixList : public juce::Component, private Ticking
{
public:
    MatrixList (Ui&, MatrixSelection&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;    // also hears clicks on the controls in a row
    void selectionChanged() { repaint(); }
    void focusDestination (int dest);                     // points out the rows that move this
private:
    static constexpr int kTop = 42, kRow = 36;
    Ui& ui;
    MatrixSelection& selection;
    theme::Backdrop backdrop;
    struct Row
    {
        std::unique_ptr<Choice> src, dst, via; std::unique_ptr<Knob> amount; std::unique_ptr<Action> polarity, remove;
        routing::Route shown; bool drawn = false;
        std::array<juce::Component*, 6> all() const { return { src.get(), dst.get(), via.get(), amount.get(), polarity.get(), remove.get() }; }
    };
    std::array<Row, kNumMatrix> rows;
    int nextFree = -1;                                    // the first empty row: the one that invites a new route
    int wanted = 0, used = -1;                            // a target that was asked for from a knob's menu; routes in use
    motion::Cells lights { *this, [this] (int i) { repaint (row (i % 100)); } };
    juce::Rectangle<int> row (int i) const { return { 8, kTop + i * kRow, 1224, kRow }; }
    void tick() override;
};
} // namespace ht
