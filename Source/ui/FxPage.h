// Effects tab: ten cards in signal order, each with any effect. Drag a window by its title bar to move it. The LFOs and
// envelopes lie below them (ModDeck), so every control here can be modulated without leaving the page.
#pragma once
#include "CurveEditor.h"
#include "EqEditor.h"
#include "../dsp/Reverbs.h"

namespace ht
{
// One unit of the rack. What it shows follows the effect it holds.
class FxCard : public juce::Component, public juce::FileDragAndDropTarget, private Ticking
{
public:
    FxCard (Ui&, int unit);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    // A sound file dropped here becomes an impulse response or a filter shape
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int x, int) override;
    void fileDragMove (const juce::StringArray& f, int x, int y) override { fileDragEnter (f, x, y); }
    void fileDragExit (const juce::StringArray&) override { dropping = 0; repaint(); }
    const int unit;
    int position = 0;
    std::function<void (FxCard&, bool finished)> onDrag;
private:
    Ui& ui;
    int id = -1, variant = -1;                           // the effect and, for a distortion or compressor, the type or mode the controls were made for
    bool showBands = false;                              // a compressor in bands has two pages of controls
    int variantNow() const { return ui.proc.fxIn (unit) == id ? ui.proc.variantOf (unit) : -1; }
    void openPage();                                      // the second page of controls, or the curve editor
    Action bandsPage;
    theme::Backdrop backdrop;
    Toggle on;
    MenuBox effect;
    Action presets;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<Knob> knobs;
    std::unique_ptr<EqCanvas> eq; int band = -1, bandKind = -1; MenuBox* bandMenu = nullptr; void refreshBands();        // the graph of a parametric EQ, and what the knobs were made for
    MenuBox* distMenu = nullptr; std::array<MenuBox*, 4> stops {}; int dropping = 0;       // dropping: 1 + the slot a file would land in
    std::unique_ptr<ReverbFx> sketch; std::vector<float> tail, sketched;       // the reverb's own answer to a click, worked out for the display
    std::vector<float> curve;                             // the Shape type as it sounds
    void drawTail();
    Choice* division = nullptr; Knob* time = nullptr;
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
