// Window: header, five tabs, footer with macros and keyboard, overlays and the intro.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "CorePage.h"
#include "FxPage.h"
#include "HostKeys.h"
#include "Intro.h"
#include "MatrixPage.h"
#include "OscPage.h"
#include "Overlays.h"
#include "Patcher.h"
#include "SeqPage.h"
#include "Settings.h"
#include "Skin.h"

namespace ht
{
class Wheel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (Processor& p, bool springs) : proc (p), pitch (springs), value (springs ? 0.5f : 0.0f) { setTooltip (springs ? "Pitch bend. Hold Shift for fine control. It springs back when you let go." : "Mod wheel."); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { lastY = e.position.y; send (1.0f - e.position.y / (float) juce::jmax (1, getHeight())); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override     { if (pitch) { send (0.5f); let = juce::Time::getMillisecondCounter(); } }
    void follow();                                        // shows bends played on a real keyboard or by the host
    float bend() const;                                   // what the synth gets, -1..1
    std::function<void()> moved;
private:
    Processor& proc; bool pitch, fine = false; float value, lastY = 0, heard = 0; juce::uint32 let = 0;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void send (float);
};

// How far the pitch is bent, in semitones, next to the wheel, and how far the wheel can go: the range up is above, the range down
// below. Drag either up or down, turn the mouse wheel over it, or click it for a list.
class BendReadout : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    enum Part { none = -1, up, down, reading };          // the two ranges, above and below what the wheel does now
    BendReadout (Ui&, Wheel&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override     { if (over != none) { over = none; repaint(); } }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    static constexpr int kMost = 12;                      // semitones, either way
    juce::Rectangle<int> area (Part) const;
    int range (bool isUp) const;
    void setRange (bool isUp, int semitones);             // one undo step. Moves neither the wheel nor the other range
    float semitones() const;                              // exactly what the synth adds to every note
    static juce::String text (float semitones);           // "+1.25", "0.00"
private:
    Ui& ui; Wheel& wheel;
    float shown = 0; int shownUp = -1, shownDown = -1; Part over = none, held = none; int grabbed = 0, wheelAge = 0; bool turned = false;
    Part partAt (juce::Point<int>) const;
    void choose (bool isUp);
    void tick() override;
};

// Bar analyser with falling peak caps.
class Analyser : public juce::Component, private Ticking
{
public:
    explicit Analyser (Ui& u) : Ticking (u), ui (u) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    static constexpr int kBars = 26;
    Ui& ui;
    juce::dsp::FFT fft { 11 };
    std::array<float, 4096> data {};
    std::array<float, kBars> bars {}, caps {}, fall {};
    bool idle = false;
    void tick() override;
};

class Keyboard : public juce::MidiKeyboardComponent
{
public:
    Keyboard (juce::MidiKeyboardState&, Orientation);
    void setTyping (bool);                                // notes from the computer keyboard: A to ; and the row above
    bool typed (const juce::KeyPress& k)  { return typing && MidiKeyboardComponent::keyPressed (k); }
    bool typedStateChanged (bool down)    { return typing && MidiKeyboardComponent::keyStateChanged (down); }
    void letGo()                          { if (typing) { setTyping (false); setTyping (true); } }        // stops every typed note
    bool keyPressed (const juce::KeyPress&) override { return false; }       // JUCE's version takes the keys after any click near it. Here the editor decides
    bool keyStateChanged (bool) override             { return false; }
    void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
    void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
private:
    bool typing = false;
    motion::Cells lights { *this, [this] (int note) { repaint (getRectangleForKey (note).getSmallestIntegerContainer()); } };        // keys light at once and go out slowly
};

class Header : public juce::Component, private Ticking
{
public:
    Header (Ui&, std::function<void (int)> showTab, std::function<void()> replayIntro, std::function<void()> options);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void setTab (int);
    void setOptions (bool isOpen) { options.setToggleState (isOpen, juce::dontSendNotification); }
private:
    Ui& ui;
    theme::Backdrop backdrop;
    std::function<void()> replay; int seqLamp = -1;
    Action osc, core, fx, seq, matrix, previous, next, preset, save, undo, redo, random, init, options;
    Analyser analyser;
    int cpu = 0, voices = 0; float meter = 0;
    void tick() override;
};

// What a macro moves, under its knob. It is also the handle: dragged onto a knob, the macro moves that as well.
class MacroTag : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    MacroTag (Ui&, int source);
    ~MacroTag() override { if (ui.source == source) ui.source = 0; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && ui.patcher != nullptr) ui.patcher->press (source, *this, e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (ui.patcher != nullptr) ui.patcher->drag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (ui.patcher != nullptr) ui.patcher->release (e); repaint(); }
    void mouseEnter (const juce::MouseEvent&) override  { ui.source = source; repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { if (ui.source == source) ui.source = 0; repaint(); }
    const juce::String& moves() const { return targets; }
private:
    Ui& ui; int source; juce::String targets { "?" }; float link = 0;
    void tick() override;
};

class Footer : public juce::Component, private Ticking
{
public:
    explicit Footer (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
    Keyboard& keyboard() { return keys; }
private:
    Ui& ui;
    theme::Backdrop backdrop;
    Wheel pitch, mod;
    BendReadout bend;
    Action typing;
    int shownTyping = -1;
    juce::OwnedArray<Knob> macros;
    juce::OwnedArray<MacroTag> tags;
    Keyboard keys;
    void tick() override;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kWidth = 1240, kHeight = 812, kHeader = 64, kPage = 660, kFooter = 88;
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::ground); }
    void resized() override;
    enum Tab { tabOsc, tabFx, tabSeq, tabMatrix, tabCore };
    void showTab (int);
    void playIntro();
    void openBrowser (Kind, const juce::String& unit = {});
    void openTableEditor (int osc);
    void openLfoEditor (int lfo);
    void openSampleEditor();
    void openCurveEditor (int unit, int slot);
    void openEqEditor (int unit, int band);
    juce::Component* panel() { return overlay.get(); }    // the one that is open, or null
    void closeOverlay();
    void setTyping (bool);                                // play notes from the computer keyboard? Off in a host until it is asked for
    void mouseDown (const juce::MouseEvent&) override;    // hears every click in the window
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    bool undoKey (bool redo);                             // the shortcut was pressed. False: it is none of our business
    void focusGained (FocusChangeType) override                 { focusMoved(); }
    void focusLost (FocusChangeType) override                   { focusMoved(); }
    void focusOfChildComponentChanged (FocusChangeType) override { focusMoved(); }
    MatrixPage& matrix() { return matrixPage; }
    ModDeck& modulation() { return deck; }
    Patcher& patching() { return patcher; }
    CorePage& core() { return corePage; }
    void openSettings();
    void toggleSettings();                                // what the Options button does
    void closeSettings();
    SettingsWindow* settings() { return options.get(); }
    int bottom() const { return proc.prefs->showFooter.load() != 0 ? kHeight : kHeight - kFooter; }        // height of the layout, with or without the keyboard
private:
    Processor& proc;
    theme::Look look;
    Ui ui;
    juce::Component content;                              // laid out at 1240 x 812 and scaled to fit
    std::unique_ptr<Header> header;
    std::unique_ptr<Footer> footer;
    OscPage oscPage;
    ModDeck deck;
    CorePage corePage;
    FxPage fxPage;
    SeqPage seqPage;
    MatrixPage matrixPage;
    Patcher patcher { ui, [this] (int t) { showTab (t); } };
    std::unique_ptr<juce::Component> overlay;
    std::unique_ptr<motion::Curtain> curtain;            // an overlay being unrolled
    std::unique_ptr<motion::Collapse> collapse;          // and one that has just closed
    void present (std::unique_ptr<juce::Component>, int tall = kPage);
    std::unique_ptr<Intro> intro;
    struct Tips : juce::TooltipWindow { using TooltipWindow::TooltipWindow; bool wanted = true; juce::String getTipFor (juce::Component& c) override { return wanted ? TooltipWindow::getTipFor (c) : juce::String(); } };
    Tips tooltips { this, 600 };
    std::unique_ptr<SettingsWindow> options;
    int seenPrefs = -1, tab = 0;
    juce::Component::SafePointer<juce::AlertWindow> question;
    void applyPrefs();
    void timerCallback() override;
    bool standalone() const { return proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone; }
    bool writing() const;                                 // is a text box in use?
    void settleKeyboard();                                // nothing here needs the keys any more
    void focusMoved();
    void parentHierarchyChanged() override { if (undoKeys != nullptr) undoKeys->moved(); }
    std::unique_ptr<UndoKeys> undoKeys;
};
} // namespace ht
