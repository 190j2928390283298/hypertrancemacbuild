// Filter shapes and impulse responses on screen: the menu of the convolution reverb, and the editor for the filter's Shape type.
#pragma once
#include "LfoEditor.h"
#include "../dsp/FilterFx.h"

namespace ht
{
// Both take one undo step, and say what is wrong in a message if the file is of no use
bool loadImpulse (Ui&, int unit, const juce::File&);
bool importCurve (Ui&, int unit, int slot, const juce::File&);
void chooseSound (Ui&, std::unique_ptr<juce::FileChooser>&, const juce::String& title, std::function<void (juce::File)>);

// The impulse response of a unit: built-in ones, a file, and what can be done with it
class ImpulseMenu : public MenuBox, private Ticking
{
public:
    ImpulseMenu (Ui&, int unit);
    void showPopup() override;
private:
    const int unit; juce::String shown { "?" }; std::unique_ptr<juce::FileChooser> chooser;
    void pick();
    void tick() override;
};

// The curve of one slot over the frequencies. Draw it, lift or lower a region, or smooth it with a brush.
class CurveCanvas : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    enum Tool { draw, lift, smooth };
    CurveCanvas (Ui&, int unit);
    int slot = 0; Tool tool = draw; float width = 0.33f;       // width: of the brush, in octaves
    void apply (FilterShape next, const juce::String& what);   // one undo step
    const FilterShape& shape() const { return *ui.proc.unitFiles (unit).shape[slot]; }
    juce::Point<float> toScreen (float hz, float db) const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override    { at = e.position; over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override      { over = false; repaint(); }
private:
    Ui& ui; const int unit; juce::Point<float> at, last; bool over = false, held = false; FilterShape start, now; std::vector<float> seen;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedLeft (30).withTrimmedBottom (16).withTrimmedTop (6).withTrimmedRight (6); }
    float pointAt (float x) const { const auto r = plot(); return juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth()) * (float) (FilterShape::kPoints - 1); }
    float dbAt (float y) const { const auto r = plot(); return juce::jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight()) * (FilterShape::kHighest - FilterShape::kLowest) + FilterShape::kLowest; }
    void send();
    void tick() override;
};

class CurveEditor : public juce::Component, public juce::FileDragAndDropTarget, private juce::ListBoxModel, private Ticking
{
public:
    CurveEditor (Ui&, int unit, int slot, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dropping = false; repaint(); }
    CurveCanvas& drawing() { return canvas; }
private:
    Ui& ui; const int unit; std::function<void()> close; CurveCanvas canvas; Picker tabs, tool, brush;
    juce::OwnedArray<Action> actions; juce::OwnedArray<Knob> knobs; Action done, import, save, manage; juce::TextEditor name; juce::ListBox list { "Shapes", this };
    std::unique_ptr<juce::FileChooser> chooser; std::vector<PresetInfo> saved; std::vector<FilterShape::Ptr> pictures; juce::String status, shown; bool failed = false, dropping = false;
    juce::String slotUnit() const { return juce::String (unit) + ":" + juce::String (canvas.slot); }
    void show (int);
    void refresh();
    void take (const juce::File&);
    int getNumRows() override { return (int) saved.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void backgroundClicked (const juce::MouseEvent&) override {}
    void tick() override;
};
} // namespace ht
