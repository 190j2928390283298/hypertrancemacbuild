// Effects tab: ten cards in signal order, each with any effect. Drag a window by its title bar to move it.
#pragma once
#include "Widgets.h"

namespace ht
{
// One unit of the rack. What it shows follows the effect it holds.
class FxCard : public juce::Component, private Ticking
{
public:
    FxCard (Ui&, int unit);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    const int unit;
    int position = 0;
    std::function<void (FxCard&, bool finished)> onDrag;
private:
    Ui& ui;
    int id = -1, dist = -1;                              // the effect and, for a distortion, the type the controls were made for
    theme::Backdrop backdrop;
    Toggle on;
    MenuBox effect;
    Action presets;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<Knob> knobs;
    MenuBox* distMenu = nullptr; Choice* division = nullptr; Knob* time = nullptr;
    juce::Rectangle<int> graph, deck;
    juce::ComponentDragger dragger;
    int grabbed = -1;                                                    // -1 none, 0 card, 1+ graph handle
    float phase = 0;
    std::vector<float> last;
    motion::Cells lights { *this, [this] (int) { repaint (graph); } };           // 0: switched on, 1+: graph handles

    float val (const char* s) const         { return ui.proc.fxValue (unit, fxType (id).find (s)); }
    bool lit() const                        { return id != fxEmpty && ui.proc.value (ui.proc.fxOnId (unit)) > 0.5f; }
    void rebuild();
    juce::Array<juce::Point<float>> handles() const;
    void moveHandle (int index, juce::Point<float>);
    void paintGraph (juce::Graphics&, juce::Rectangle<float>);
    void showPresets();
    void tick() override;
};

class FxPage : public juce::Component, private Ticking
{
public:
    explicit FxPage (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    juce::OwnedArray<FxCard> cards;
    Action presets, randomise, reset, bypass;
    FxOrder order;
    FxCard* dragging = nullptr;
    juce::Rectangle<int> cell (int position) const;
    void layoutCards (bool animate);
    void tick() override;
};
} // namespace ht
