// Parameter-bound controls. Everything takes the shared Ui context.
#pragma once
#include "../PluginProcessor.h"
#include "../Presets.h"
#include "Help.h"
#include "Menu.h"
#include "Skin.h"
#include "Theme.h"

namespace ht
{
// Services shared by all components of one editor.
struct Ui : private juce::Timer
{
    explicit Ui (Processor& p) : proc (p), bank (p) { startTimerHz (30); }
    Processor& proc;
    PresetBank bank;
    std::function<void (Kind, juce::String unit)> openBrowser;
    std::function<void (int osc)> openTableEditor;
    std::function<void (int lfo)> openLfoEditor;
    std::function<void()> openSampleEditor;
    std::function<void (int unit, int slot)> openCurveEditor;         // of a filter effect; slot 0 is shape A
    std::function<void (int unit, int band)> openEqEditor;            // of a parametric EQ; band -1: none selected
    std::function<void (int dest)> openMatrix;           // shows what is patched to a destination
    std::function<void (std::function<void()>)> replacing;        // runs it, after asking if there are unsaved changes and the person wants to be asked
    std::function<void (const juce::String& title, const juce::String& text, const juce::String& yes, std::function<void()>)> confirm;       // asks, then does it
    std::function<void()> typingDone;                    // a text box has closed: the keyboard goes back to where it was
    std::function<void (bool)> playFromKeyboard;         // switches notes from the computer keyboard on or off
    bool keysOn = false, keysLive = false;               // is that switched on, and is this window getting the keys right now?
    juce::ListenerList<struct Ticking> tickers;          // called 30 times a second
    int frame = 0;
    class Patcher* patcher = nullptr;                    // drags a source of modulation onto a knob
    int source = 0;                                      // the LFO or envelope whose window is under the mouse, or 0
    juce::uint32 sources = 0;                            // what moves the knob under the mouse, one bit for each source
private:
    void timerCallback() override;
};
struct Ticking
{
    explicit Ticking (Ui& u) : uiRef (u) { u.tickers.add (this); }
    virtual ~Ticking() { uiRef.tickers.remove (this); }
    virtual void tick() = 0;
private:
    Ui& uiRef;
};

// Knobs that the router can modulate, and how modulation maps onto their travel.
struct ModTarget
{
    int dests[2] = { dOff, dOff };
    float octaves = 0;                                   // 0: additive on the 0..1 travel
    float semitones = 0;                                 // more than 0: a pitch, and the knob's travel is this wide
    bool gain = false;                                   // multiplies the level: the knob is in decibels
    static ModTarget forParam (const juce::String& id);
    static ModTarget forFx (int unit, int fxId, int control);        // the unit's own target first, then the one for every effect of that kind
    bool valid() const { return dests[0] != dOff; }
};

// Rotary knob or vertical fader. Cobalt shows the value, violet shows modulation.
class Knob : public juce::Slider, private Ticking
{
public:
    enum Style { Round, Fader, Bar };                    // Bar: a wide horizontal fader without a caption
    Knob (Ui&, const juce::String& paramId, const juce::String& caption, Style = Round);
    ~Knob() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { touch (true); repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { touch (false); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    const juce::String id;
    bool isDepth = false;                                // shows a modulation depth, in the modulation colour
    void beFx (int unit, int control);                   // this knob is a control of an effects unit: gives it the right target, text, default and help
    bool dormant = false;                                // belongs to something that is switched off: no light at all
    const theme::ModLook& modulation() const { return mod; }
    const ModTarget& targets() const { return target; }  // what can be patched to it
    bool isRound() const { return style == Round; }
    int labelSource = 0;                                 // a macro: its name can be dragged onto a knob, as the labels of LFOs and envelopes can
    int tagAt (juce::Point<float>) const;                // the source whose tag is there, or 0. A tag can be dragged onto another knob
    std::function<juce::String()> readout;               // instead of the parameter's own text
    const juce::String& name() const { return caption; }
    bool showValueAlways = false, labelPlate = false;             // labelPlate: caption on a black tag, for busy backgrounds
private:
    Ui& ui;
    juce::RangedAudioParameter& param;
    juce::String caption;
    Style style;
    ModTarget target;
    const FxControl* general = nullptr;                  // set when the parameter is a general 0..1 control with this meaning
    juce::String valueText() const { return readout ? readout() : param.getCurrentValueAsText(); }
    bool showsValue() const;
    theme::ModLook mod; int routes[2] = {};              // how its modulation looks now, and the strongest sources
    juce::uint32 moving = 0;                             // every source that is patched to it
    void touch (bool);
    bool learning = false, patching = false;
    std::unique_ptr<juce::TextEditor> entry;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;

    void tick() override;
    juce::PopupMenu menu();
    void typeValue();
    float modulated (float amount) const;                // 0..1 travel after adding a modulation amount
    void paintRound (juce::Graphics&, juce::Rectangle<float>);
    void paintFader (juce::Graphics&, juce::Rectangle<float>);
    void paintBar (juce::Graphics&, juce::Rectangle<float>);
};

// A list box that never keeps the computer keyboard after a click.
class MenuBox : public juce::ComboBox
{
public:
    explicit MenuBox (Ui& u) : ui (u) { setMouseClickGrabsKeyboardFocus (false); }
    void showPopup() override                    { menuOpened = ! hasKeyboardFocus (true); ComboBox::showPopup(); }
    void focusGained (FocusChangeType) override;
    void mouseEnter (const juce::MouseEvent& e) override { ComboBox::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override  { ComboBox::mouseExit (e); repaint(); }
protected:
    Ui& ui;
private:
    bool menuOpened = false;
};
class Choice : public MenuBox
{
public:
    Choice (Ui&, const juce::String& id);
    Choice (Ui&, const juce::String& generalId, const juce::StringArray& items);      // on a general 0..1 control
protected:
    std::unique_ptr<juce::ParameterAttachment> attachment;
private:
    void attach (juce::RangedAudioParameter&, float steps);
};

// The target of a route: every target there is, with the controls of each effects unit under the name of its effect. The list
// follows the rack, so the menu and the text in it always say what is moved now.
class TargetChoice : public Choice, private Ticking
{
public:
    TargetChoice (Ui&, const juce::String& paramId);
    void showPopup() override { refresh(); Choice::showPopup(); }
private:
    Ui& ui; juce::RangedAudioParameter& param; juce::String shownFor;
    void refresh();
    void tick() override { if (ui.frame % 6 == 0 && ! isPopupActive()) refresh(); }
};
// Calls back for every target in menu order: the ones that never change with a heading, then unit by unit
void forEachTarget (const Processor&, const std::function<void (int dest, const juce::String& name, const juce::String& group, int unit)>&);

class Toggle : public juce::ToggleButton
{
public:
    Toggle (Ui&, const juce::String& id, const juce::String& text);
    void attach (Ui&, const juce::String& id);            // to another parameter
private:
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
};

// Where a sound source goes: through Engine Core and the effects, or straight to the output. Lit when it goes straight out.
class RouteSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    RouteSwitch (Ui&, const juce::String& id, const juce::String& source, bool brief);        // brief: "FX" or "OUT", where there is little room
    bool direct() const { return current; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hovered = false; repaint(); }
private:
    juce::String source; const bool brief; bool current = false, hovered = false, held = false;
    motion::Cells lights { *this, [this] (int) { repaint(); } };
    juce::ParameterAttachment attachment;
};

// A choice parameter as a row of lit buttons, optionally drawn as LFO shapes.
class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segments (Ui&, const juce::String& id, juce::StringArray names, bool drawShapes = false, int columns = 0);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override       { held = -1; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override   { point (&e); }
    void mouseExit (const juce::MouseEvent&) override     { point (nullptr); }
    juce::String getTooltip() override;
private:
    motion::Cells lights { *this, [this] (int) { repaint(); } };
    int hovered = -1, held = -1;                          // for the lighting only
    void point (const juce::MouseEvent*);
    juce::StringArray names;
    bool shapes;
    int columns, current = 0;
    juce::ParameterAttachment attachment;
    juce::Rectangle<float> cell (int) const;
};

// Text button with a callback, for actions.
struct Action : juce::TextButton
{
    Action (const juce::String& caption, const juce::String& tip, std::function<void()> fn) : TextButton (caption, tip) { onClick = std::move (fn); setWantsKeyboardFocus (false); }
};

// Is a sound source on, and does it make a sound? What its display says about it.
struct SourceState
{
    enum What { off, feeding, silent, on } what = on;    // feeding: switched off, but oscillator 2 still drives FM or ring modulation. silent: on, but nothing comes out
    juce::String why; float level = 0; int quiet = 0;    // level: 0..1, what it puts out now
    bool follow (Ui&, int source);                       // 0, 1: oscillators, 2: sampler. True if there is something new to draw
    void paint (juce::Graphics&, juce::Rectangle<float> display) const;      // over a finished display
    bool lit() const { return what >= silent; }
};
void switchSource (Ui&, const juce::String& id, bool on);

// Wavetable frames in perspective. Drag up or down to scan; drop audio files to import.
class TableDisplay : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, private Ticking
{
public:
    TableDisplay (Ui&, int osc);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (ui.openTableEditor && state.lit() && ! woke) ui.openTableEditor (osc); }
    const SourceState& source() const { return state; }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { hover = false; repaint(); }
private:
    Ui& ui; int osc; bool hover = false, woke = false; float dragStart = 0, shown = -1;
    SourceState state;
    Wavetable::Ptr table;
    juce::RangedAudioParameter& pos;
    void tick() override;
};

// Combined response of the two voice filters, following modulation.
class FilterScreen : public juce::Component, private Ticking
{
public:
    explicit FilterScreen (Ui& u) : Ticking (u), ui (u) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; juce::Array<float> last;
    void tick() override;
};
// Laid over the window of an LFO or an envelope: its colour and tag, what it moves, its value at this moment, and a frame that
// lights up while a knob it moves is under the mouse. Moving into the window lights up those knobs in turn.
// Its label, with the tag and what it moves or "not used", can be dragged onto a knob to make it move that as well.
class SourceFrame : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    SourceFrame (Ui& u, int source, int titleWidth, int rightInset);
    ~SourceFrame() override { if (ui.source == source) ui.source = 0; }
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override { return label().contains (x, y); }        // everything else belongs to the window below
    juce::Rectangle<int> label() const;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint (label()); }
    void mouseExit (const juce::MouseEvent&) override  { repaint (label()); }
private:
    Ui& ui; int source, left, right; juce::String targets { "?" }; float value = 0, lamp = 0, link = 0; bool playing = false;
    void tick() override;
};
float filterMagnitude (int type, float cutoff, float res, float hz);

class Scope : public juce::Component, private Ticking
{
public:
    explicit Scope (Ui& u) : Ticking (u), ui (u) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; bool idle = false;
    void tick() override;
};

// An envelope and its handles: drag them, or use the faders below, it is the same thing. Number 3 is the sampler's own.
class EnvScreen : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    enum Handle { none = 0, delay, attack, hold, decay, sustain, release };                  // each at the end of its stage; decay also sets the sustain level
    EnvScreen (Ui& u, int index);
    void paint (juce::Graphics&) override;
    void resized() override { still.invalidate(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { over = none; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::Point<float> placeOf (Handle) const;
    bool offers (Handle h) const { return h != none && (env == 2 || (h != delay && h != hold)); }
    bool following() const { return env == 3 && ui.proc.value ("smp_env") < 0.5f; }          // the sampler, while it goes by envelope 1
private:
    Ui& ui; int env; float last[7] = {}; juce::Point<float> dot; float light = 0;            // where it is now
    theme::Backdrop still; Handle over = none, held = none; juce::Point<float> grip, pointer; bool gestures = false;
    bool used = true; struct Plan { float x[7]; std::array<float, 7> e; };
    Plan plan() const;                                   // where each stage begins, across the screen
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (7, 7); }
    juce::String id (const char* what) const { return (following() ? juce::String ("e1_") : env == 3 ? juce::String ("smp_") : "e" + juce::String (env + 1) + "_") + what; }
    const char* timeOf (Handle h) const { return h == delay ? "delay" : h == attack ? "a" : h == hold ? "hold" : h == decay ? "d" : "r"; }
    Handle handleAt (juce::Point<float>) const;
    void takeOver();                                     // the sampler gets an envelope of its own, which begins as a copy of envelope 1
    juce::String readout (Handle) const;
    std::array<float, 7> read() const;                   // delay, attack, hold, decay, sustain, release, loop
    void tick() override;
};

// Buttons side by side that fill their row to the last pixel: the first begins and the last ends exactly where the row does
template <typename List> void fillRow (const List& buttons, int count, juce::Rectangle<int> row, int gap = 2)
{
    for (int i = 0; i < count; ++i) { const int a = row.getX() + (row.getWidth() + gap) * i / count, b = row.getX() + (row.getWidth() + gap) * (i + 1) / count - gap; buttons[i]->setBounds (a, row.getY(), b - a, row.getHeight()); }
}
juce::Result importWavetable (Processor&, int osc, const juce::File&);
juce::String describeModulation (Processor&, int source); // "Cutoff 1, Reverb mix"
juce::String movedBy (Processor&, int source);            // the same, with what envelopes 1 and 2 always do
juce::String sourceTag (int source);                      // "L1", "E2", "M3"
juce::Colour sourceColour (int source);
juce::Colour idle (juce::Colour);
} // namespace ht
