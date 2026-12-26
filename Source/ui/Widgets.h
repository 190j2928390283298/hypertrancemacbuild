// Parameter-bound controls. Everything takes the shared Ui context.
#pragma once
#include "../PluginProcessor.h"
#include "../Presets.h"
#include "Help.h"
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
    std::function<void (int dest)> openMatrix;           // shows what is patched to a destination
    std::function<void (std::function<void()>)> replacing;        // runs it, after asking if there are unsaved changes and the person wants to be asked
    std::function<void()> typingDone;                    // a text box has closed: the keyboard goes back to where it was
    std::function<void (bool)> playFromKeyboard;         // switches notes from the computer keyboard on or off
    bool keysOn = false, keysLive = false;               // is that switched on, and is this window getting the keys right now?
    juce::ListenerList<struct Ticking> tickers;          // called 30 times a second
    int frame = 0;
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
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    const juce::String id;
    bool isDepth = false;                                // shows a modulation depth, in the modulation colour
    void beFx (int unit, int control);                   // this knob is a control of an effects unit: gives it the right target, text, default and help
    std::function<juce::String()> readout;               // instead of the parameter's own text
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
    float depth = 0, live = 0;
    bool learning = false;
    std::unique_ptr<juce::TextEditor> entry;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;

    void tick() override;
    void showMenu();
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
private:
    void attach (juce::RangedAudioParameter&, float steps);
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

class Toggle : public juce::ToggleButton
{
public:
    Toggle (Ui&, const juce::String& id, const juce::String& text);
    void attach (Ui&, const juce::String& id);            // to another parameter
private:
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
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

// Wavetable frames in perspective. Drag up or down to scan; drop audio files to import.
class TableDisplay : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, private Ticking
{
public:
    TableDisplay (Ui&, int osc);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (ui.openTableEditor) ui.openTableEditor (osc); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { hover = false; repaint(); }
private:
    Ui& ui; int osc; bool hover = false; float dragStart = 0, shown = -1;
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
// One LFO drawn over a bar or so, at its real rate and shape.
class LfoScreen : public juce::Component, private Ticking
{
public:
    LfoScreen (Ui& u, int index) : Ticking (u), ui (u), lfo (index) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; int lfo; float last[5] = {};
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

class EnvScreen : public juce::Component, private Ticking
{
public:
    EnvScreen (Ui& u, int index) : Ticking (u), ui (u), env (index) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    Ui& ui; int env; float last[7] = {};
    std::array<float, 7> read() const;                   // delay, attack, hold, decay, sustain, release, loop
    void tick() override;
};

juce::Result importWavetable (Processor&, int osc, const juce::File&);
juce::String describeModulation (Processor&, int source); // "Cutoff 1, Reverb mix"
} // namespace ht
