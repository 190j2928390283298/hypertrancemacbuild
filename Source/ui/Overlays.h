// Panels that open over the main page: the preset browser and the wavetable editor.
#pragma once
#include "Widgets.h"

namespace ht
{
class Browser : public juce::Component, private juce::ListBoxModel
{
public:
    Browser (Ui&, Kind, const juce::String& unit, std::function<void()> close);
    ~Browser() override { list.removeMouseListener (&watch); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    Ui& ui; Kind kind; juce::String unit; std::function<void()> close;
    std::vector<PresetInfo> all, shown;
    juce::StringArray categories;
    juce::String category { "All" }, status;                // "Percussion/Kicks" is a category inside another
    bool statusIsError = false, confirmDelete = false;
    juce::TextEditor search, name, categoryBox, tags;
    juce::ListBox list { "Presets", this };
    juce::OwnedArray<juce::TextButton> categoryButtons;
    Action save, rename, remove, pattern, folder, done;

    void refresh();
    void filter();
    void say (const juce::Result&, const juce::String& success);
    const PresetInfo* selected() const;
    void take();                                          // loads what is selected
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { close(); }
    void selectedRowsChanged (int) override;
    void returnKeyPressed (int) override { close(); }
    void backgroundClicked (const juce::MouseEvent&) override {}
    bool loading = false;
    motion::Cells lights { *this, [this] (int row) { list.repaintRow (row % 100000); } };           // row: under the mouse, 100000 + row: selected
    int hovered = -1;
    struct RowWatch : juce::MouseListener { Browser& b; explicit RowWatch (Browser& o) : b (o) {} void mouseMove (const juce::MouseEvent& e) override { b.point (&e); } void mouseExit (const juce::MouseEvent&) override { b.point (nullptr); } } watch { *this };
    void point (const juce::MouseEvent*);
};

class TableEditor : public juce::Component
{
public:
    TableEditor (Ui&, int osc, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    static constexpr int N = Wavetable::N, kBars = 48;
    Ui& ui; int osc; std::function<void()> close;
    std::vector<float> raw;                               // frames * N
    juce::String name;
    int frame = 0, dragging = 0;                          // 1 wave, 2 harmonics, 3 frame strip
    juce::Point<float> lastPoint;
    std::array<float, kBars> bars {};
    juce::Rectangle<float> wave, spectrum, strip;
    juce::OwnedArray<Action> actions;
    std::unique_ptr<juce::FileChooser> chooser;

    int frames() const { return (int) raw.size() / N; }
    float* current()   { return raw.data() + frame * N; }
    void loadFromOsc();
    void commit();                                        // publishes the edited table to the oscillator
    void analyse();
    void applyHarmonic (int bar, float level);
    void drawAt (const juce::MouseEvent&);
    void eachSample (std::function<void (float*)>);
};
} // namespace ht
