// Window: header, four tabs, footer with macros and keyboard, overlays and the intro.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "FxPage.h"
#include "Intro.h"
#include "MatrixPage.h"
#include "OscPage.h"
#include "Overlays.h"
#include "SeqPage.h"
#include "Skin.h"

namespace ht
{
class Wheel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (Processor& p, bool springs) : proc (p), pitch (springs), value (springs ? 0.5f : 0.0f) { setTooltip (springs ? "Pitch bend. Springs back." : "Mod wheel."); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { send (1.0f - (float) e.y / (float) juce::jmax (1, getHeight())); }
    void mouseUp (const juce::MouseEvent&) override     { if (pitch) send (0.5f); }
private:
    Processor& proc; bool pitch; float value;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void send (float);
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
    using MidiKeyboardComponent::MidiKeyboardComponent;
    void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
    void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
private:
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
private:
    Ui& ui;
    theme::Backdrop backdrop;
    std::function<void()> replay;
    Action osc, fx, seq, matrix, previous, next, preset, save, undo, redo, random, init, options;
    Analyser analyser;
    int cpu = 0, voices = 0; float meter = 0;
    void tick() override;
};

class Footer : public juce::Component, private Ticking
{
public:
    explicit Footer (Ui&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Ui& ui;
    theme::Backdrop backdrop;
    Wheel pitch, mod;
    juce::OwnedArray<Knob> macros;
    juce::String targets[4];
    Keyboard keys;
    void tick() override;
};

class Editor : public juce::AudioProcessorEditor
{
public:
    static constexpr int kWidth = 1240, kHeight = 812, kHeader = 64, kPage = 660, kFooter = 88;
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::ground); }
    void resized() override;
    void showTab (int);
    void playIntro();
    void openBrowser (Kind, const juce::String& unit = {});
    void openTableEditor (int osc);
    void closeOverlay();
    MatrixPage& matrix() { return matrixPage; }
private:
    Processor& proc;
    theme::Look look;
    Ui ui;
    juce::Component content;                              // laid out at 1240 x 812 and scaled to fit
    std::unique_ptr<Header> header;
    std::unique_ptr<Footer> footer;
    OscPage oscPage;
    FxPage fxPage;
    SeqPage seqPage;
    MatrixPage matrixPage;
    std::unique_ptr<juce::Component> overlay;
    std::unique_ptr<motion::Curtain> curtain;            // an overlay being unrolled
    std::unique_ptr<motion::Collapse> collapse;          // and one that has just closed
    void present (std::unique_ptr<juce::Component>);
    std::unique_ptr<Intro> intro;
    juce::TooltipWindow tooltips { this, 600 };
    void showOptions();
};
} // namespace ht
