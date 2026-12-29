// The sampler on the main tab, and the parts it shares with the sample editor.
#pragma once
#include "Widgets.h"
#include "../Samples.h"

namespace ht
{
// Reads files, folders or .sfz instruments into the sampler: in place of what is there, or added to it. One undo step; shows what went wrong.
bool loadSamples (Ui&, const juce::StringArray& paths, bool add = false);
void useBuiltin (Ui&, const juce::String& name);          // one of the synth's own sets, or nothing for an empty name
void chooseSamples (Ui&, std::unique_ptr<juce::FileChooser>&, bool folder, bool add, std::function<void()> then = {});
juce::String noteName (int note);                         // 60: "C4", as on the plugin's keyboard

// The set that is loaded, and everything that can take its place.
class SampleMenu : public MenuBox, private Ticking
{
public:
    explicit SampleMenu (Ui&);
    void showPopup() override;
private:
    juce::String shown { "?" };
    std::unique_ptr<juce::FileChooser> chooser;
    void tick() override;
    void pick();
};

// Plays a note for as long as it is held down.
class PlayButton : public juce::TextButton
{
public:
    explicit PlayButton (Ui&);
    ~PlayButton() override { stop(); }
    std::function<std::pair<int, float>()> what;          // note and velocity
private:
    Ui& ui; int sounding = -1;
    void stop();
    void buttonStateChanged() override;
};

// The waveform. Its start, end and loop points are dragged on the picture; anywhere else moves the playing position.
// While notes sound it shows where each playhead is, or each grain.
class SampleDisplay : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, private Ticking
{
public:
    enum Handle { none = -1, start, end, loopFrom, loopTo, position };
    SampleDisplay (Ui&, bool large);
    std::function<int()> chosen;                          // the zone to show. Without it: the one that plays
    void paint (juce::Graphics&) override;
    void resized() override { still.invalidate(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { nearest = none; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    bool isInterestedInFileDrag (const juce::StringArray& f) override { for (const auto& p : f) if (samples::readable (juce::File (p))) return true; return false; }
    void filesDropped (const juce::StringArray& f, int, int) override { dropping = 0; repaint(); loadSamples (ui, f, large); }
    void fileDragEnter (const juce::StringArray& f, int, int) override { dropping = f.size(); repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dropping = 0; repaint(); }
    float valueOf (Handle) const;                         // 0..1 along the recording
    juce::Point<int> placeOf (Handle) const;              // where to take hold of it
    const SourceState& source() const { return state; }
private:
    Ui& ui; const bool large; SourceState state;
    SampleSet::Ptr set; int zone = -1, dropping = 0, heads = 0; bool woke = false, edited = false;
    Handle nearest = none, held = none; float grip = 0;
    double from = 0, to = 1;                              // the part in view
    std::vector<float> last;
    theme::Backdrop still;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (4, 3).withTrimmedRight (6); }
    float xOf (double at) const { const auto q = plot(); return q.getX() + (float) ((at - from) / (to - from)) * q.getWidth(); }
    double atX (float x) const  { const auto q = plot(); return from + (double) ((x - q.getX()) / q.getWidth()) * (to - from); }
    const Zone* current() const { return set != nullptr && zone >= 0 && zone < (int) set->zones.size() ? &set->zones[(size_t) zone] : nullptr; }
    int mode() const { return (int) ui.proc.value ("smp_mode"); }
    bool backwards() const { return mode() < smpGrains && ui.proc.value ("smp_reverse") > 0.5f; }
    juce::String paramOf (Handle) const;
    void move (Handle, float);
    Handle handleAt (juce::Point<float>) const;
    bool offers (Handle) const;
    void paintStill (juce::Graphics&);
    void tick() override;
};

// Does the pitch follow the keys? The same setting as the Key track knob of the sample editor, which can also stop halfway.
class TrackSwitch : public Toggle, private Ticking
{
public:
    explicit TrackSwitch (Ui& u) : Toggle (u, "smp_track", "Keytracking"), Ticking (u), ui (u) { tick(); }
private:
    Ui& ui; int shown = -2;
    void tick() override
    {
        const int now = juce::roundToInt (ui.proc.value ("smp_track") * 100); if (now == shown) return; shown = now;
        setButtonText (now >= 100 ? "Keytracking on" : now <= 0 ? "Fixed pitch" : "Keytracking " + juce::String (now) + "%");
        setTooltip (now <= 0 ? "Fixed pitch: every key plays the sample at its own pitch, for kicks, loops and chops. Click to let the pitch follow the keys." : "Keytracking: the pitch follows the keys, and a zone's root key plays it as it was recorded. Click for the same pitch on every key.");
    }
};

class SamplerPanel : public juce::Component, private Ticking
{
public:
    explicit SamplerPanel (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
    SampleDisplay& display() { return screen; }
private:
    Ui& ui;
    theme::Backdrop backdrop; motion::Cells lights { *this, [this] (int) { repaint(); } };
    Toggle on; Segments mode; SampleMenu menu; PlayButton play; Action presets, edit; TrackSwitch track; RouteSwitch way;
    SampleDisplay screen;
    std::map<juce::String, std::unique_ptr<Knob>> knobs; Choice division;
    int shownMode = -1; bool lit = true, synced = false;
    void arrange();
    void tick() override;
};
} // namespace ht
