// Effects tab: ten cards in signal order, each with any effect. Drag a window by its title bar to move it. The LFOs and
// envelopes lie below them (ModDeck), so every control here can be modulated without leaving the page.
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
    int id = -1, variant = -1;                           // the effect and, for a distortion or compressor, the type or mode the controls were made for
    bool showBands = false;                              // a compressor in bands has two pages of controls
    int variantNow() const { return id == fxDist ? (int) val ("type") : id == fxComp ? (int) val ("mode") : -1; }
    Action bandsPage;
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
    float phase = 0; int named = -1;                                     // is the name shown as switched on?
    std::vector<float> last; float meters[3] = {};
    motion::Cells lights { *this, [this] (int k) { if (k == 0) repaint(); else repaint (graph); } };           // 0: switched on, 1+: graph handles

    float val (const char* s) const         { const int c = fxType (id).find (s); return ui.proc.fxIn (unit) == id ? ui.proc.fxValue (unit, c) : c < 0 ? 0.0f : fxType (id).controls[(size_t) c].def; }
    bool lit() const                        { return id != fxEmpty && ui.proc.value (ui.proc.fxOnId (unit)) > 0.5f; }
    void rebuild();
    juce::Array<juce::Point<float>> handles() const;
    void moveHandle (int index, juce::Point<float>);
    void paintGraph (juce::Graphics&, juce::Rectangle<float>);
    void showPresets();
    void tick() override;
public:
    void showName();
    bool shownOn() const { return named == 1; }                          // what the number and the name say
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
