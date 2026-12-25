// Effects tab: ten cards in signal order. Drag a window by its title bar to move it.
#pragma once
#include "Widgets.h"

namespace ht
{
struct FxSpec
{
    const char* prefix; const char* name;
    std::vector<std::pair<const char*, const char*>> knobs, extras;      // extras: menus (no caption) and switches
};
const FxSpec& fxSpec (int id);

class FxCard : public juce::Component, private Ticking
{
public:
    FxCard (Ui&, int fxId);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    const int id;
    int position = 0;
    std::function<void (FxCard&, bool finished)> onDrag;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    Toggle on;
    Action presets;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<Knob> knobs;
    juce::Rectangle<int> graph, deck;
    juce::ComponentDragger dragger;
    int grabbed = -1;                                                    // -1 none, 0 card, 1+ graph handle
    float phase = 0;
    std::vector<float> last;
    motion::Cells lights { *this, [this] (int) { repaint (graph); } };           // 0: switched on, 1+: graph handles

    juce::String param (const char* s) const { return juce::String (fxSpec (id).prefix) + s; }
    float val (const char* s) const          { return ui.proc.value (param (s)); }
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
