// The full sampler, over the page: which sample answers to which keys and velocities, the large waveform, and every control.
#pragma once
#include "SamplerPanel.h"

namespace ht
{
// Keys from left to right, velocity from bottom to top. Edges are dragged to resize a zone, its middle to move it,
// and the marker on the keyboard below to set its root.
class ZoneMap : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, private Ticking
{
public:
    explicit ZoneMap (Ui&);
    ~ZoneMap() override { quiet(); }
    int selected() const { return chosen; }
    void select (int);
    std::function<void()> changed;
    void edit (const std::function<void (Zone&)>&, bool newStep = true);         // changes the selected zone
    juce::Rectangle<float> areaOf (const Zone&) const;
    float keyX (int note) const { return (float) getWidth() * (float) note / 128.0f; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { for (const auto& p : f) if (samples::readable (juce::File (p))) return true; return false; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dropping = false; repaint(); }
    static constexpr int kKeys = 30;
private:
    enum Part { nothing, body, left, right, top, bottom, root, keys };
    Ui& ui; int chosen = 0, over = -1, sounding = -1, ringing = -1; Part held = nothing; Zone before; bool edited = false, dropping = false; juce::uint32 down[4] = {};
    SampleSet::Ptr set;
    float mapHeight() const { return (float) (getHeight() - kKeys); }
    std::pair<int, Part> at (juce::Point<float>) const;
    void play (juce::Point<float>);
    void quiet() { if (sounding >= 0) ui.proc.keyboard.noteOff (1, std::exchange (sounding, -1), 0); }
    void tick() override;
};

// A number to drag up and down, or to type after a double-click.
class Field : public juce::Component, public juce::SettableTooltipClient
{
public:
    Field (Ui&, const juce::String& label, const juce::String& tip, float min, float max, float step, std::function<juce::String (float)> show, std::function<float (const juce::String&)> parse = {});
    std::function<void (float value, bool newStep)> change;
    void set (float v) { if (std::abs (v - value) > 1.0e-6f) { value = v; repaint(); } }
    float get() const  { return value; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { from = value; first = true; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
private:
    Ui& ui; juce::String label; float lo, hi, step, value = 0, from = 0, owed = 0; bool first = true; std::function<juce::String (float)> show; std::function<float (const juce::String&)> parse; std::unique_ptr<juce::TextEditor> entry;
    void to (float v, bool newStep);
};

class SampleEditor : public juce::Component, private Ticking
{
public:
    SampleEditor (Ui&, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    ZoneMap& zones() { return map; }
    SampleDisplay& display() { return screen; }
    EnvScreen& volume() { return envelope; }
private:
    Ui& ui; std::function<void()> close; Segments mode; SampleMenu menu; PlayButton play; TrackSwitch track; ZoneMap map; SampleDisplay screen; MenuBox pick;
    Action done, presets, add, replace, copy, remove, spread; juce::ToggleButton own { "Its own start, end and loop" }; juce::OwnedArray<Field> fields;
    std::map<juce::String, std::unique_ptr<Knob>> knobs; std::map<juce::String, std::unique_ptr<Choice>> choices_; std::map<juce::String, std::unique_ptr<Toggle>> toggles;
    EnvScreen envelope; Segments envChoice; juce::OwnedArray<Knob> faders;       // the sampler's own volume envelope, like those of the main page
    std::unique_ptr<juce::FileChooser> chooser; SampleSet::Ptr set; int shownMode = -1, shownZone = -2, shownEnv = -1; bool synced = false; juce::String summary; juce::Rectangle<float> group[3], inspector, shaping;
    const Zone* zone() const;
    void sync();                                          // fields follow the zone that is selected
    void arrange();
    void replaceSample (const juce::File&);
    void tick() override;
};
} // namespace ht
