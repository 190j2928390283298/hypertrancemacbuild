// Panels that open over the main page: the preset browser and the wavetable editor.
#pragma once
#include "Widgets.h"

namespace ht
{
class Browser : public juce::Component, public juce::FileDragAndDropTarget, private juce::ListBoxModel, private juce::Timer
{
public:
    Browser (Ui&, Kind, const juce::String& unit, std::function<void()> close);
    ~Browser() override { list.removeMouseListener (&watch); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    // Preset files from outside, in the present format or an older one, are copied into the library
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& f, int, int) override { importFiles (f); }
    void importFiles (const juce::StringArray&);
    juce::String message() const { return status; }
    // For tests
    juce::ListBox& rows() { return list; }
    const std::vector<PresetInfo>& listed() const { return shown; }
    juce::TextButton* categoryButton (const juce::String& id) const { for (auto* b : categoryButtons) if (b->getComponentID() == id) return b; return nullptr; }
    juce::TextEditor* renaming() const { return box.get(); }
    juce::Component* rowComponent (int row) const { return list.getComponentForRowNumber (row); }
    struct Landing { enum What { nowhere, between, category } what = nowhere; int at = -1; juce::String id, message; bool allowed = false; };
    const Landing& landing() const { return target; }
private:
    // Receives the mouse for one row, so that a right-click or the start of a drag never counts as choosing a preset
    struct Row : juce::Component
    {
        Browser& b; int row = 0; bool dragging = false;
        explicit Row (Browser& o) : b (o) { setMouseClickGrabsKeyboardFocus (false); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && e.x >= 34 && ! dragging) b.close(); }
    };
    struct Category : juce::TextButton
    {
        Browser& b; bool own;
        Category (Browser& o, const juce::String& id, const juce::String& caption, bool mine) : TextButton (caption), b (o), own (mine) { setComponentID (id); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); }
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) b.categoryMenu (*this, e); else TextButton::mouseDown (e); }
        void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) TextButton::mouseUp (e); }
        void paintButton (juce::Graphics&, bool, bool) override;
    };
    // Everything a drag shows, above the rest: the preset in the hand, and where it would go
    struct Above : juce::Component { Browser& b; explicit Above (Browser& o) : b (o) { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics&) override; } above { *this };

    Ui& ui; Kind kind; juce::String unit; std::function<void()> close;
    std::vector<PresetInfo> all, shown;
    juce::StringArray categories;
    juce::String category { "All" }, status;                // "Percussion/Kicks" is a category inside another
    bool statusIsError = false, confirmDelete = false;
    juce::TextEditor search, name, categoryBox, tags;
    juce::ListBox list { "Presets", this }; juce::Rectangle<int> frame;
    juce::Viewport side; juce::Component sideList; juce::OwnedArray<Category> categoryButtons;
    Action save, rename, remove, pattern, bring, folder, done, newCategory;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ToggleButton withSequence { "With its MIDI sequence" };
    std::unique_ptr<juce::TextEditor> box;                  // a name being changed in place
    int held = -1; juce::Point<float> hand; Landing target; bool real = false;       // real: a mouse button is down, so its release cannot be missed

    void refresh();
    void filter();
    void layoutSide();
    void say (const juce::Result&, const juce::String& success);
    const PresetInfo* selected() const;
    void take();                                          // loads what is selected
    void choose (int row);
    juce::PopupMenu presetMenu (int row);
    void categoryMenu (Category&, const juce::MouseEvent&);
    void renamePreset (int row);
    void deletePreset (int row);
    void exportPreset (int row);
    void chooseFiles();
    void nameCategory (const juce::String& old);           // empty: a new one
    void deleteCategory (const juce::String&);
    void writeIn (juce::Rectangle<int> area, const juce::String& text, std::function<juce::Result (const juce::String&)>);
    void closeBox();
    Landing landingAt (juce::Point<float>) const;
    void drag (int row, juce::Point<float>);
    void drop();
    void cancelDrag();
    void timerCallback() override;                          // scrolls while something is held at the edge of the list
    juce::Rectangle<int> rowBounds (int row) const         { return getLocalArea (&list, list.getRowPosition (row, true)); }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    juce::Component* refreshComponentForRow (int, bool, juce::Component*) override;
    void selectedRowsChanged (int) override;
    void returnKeyPressed (int) override { close(); }
    void backgroundClicked (const juce::MouseEvent&) override {}
    void listWasScrolled() override { closeBox(); }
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
