// How everything looks: Y2K Chrome. Theme.h has the colours and the functions the screens call; this draws them.
#pragma once
#include "Theme.h"

namespace ht::theme
{
// Positions run 0..1 along the travel. `over` (mouse above it) and `held` (being moved) are light levels, 0..1; see Motion.h.
struct KnobState  { float value, zero, target, now; bool bipolar, modded; float over, held; bool isDepth; };
struct FaderState { float value; bool bipolar; float over, held; bool isDepth; };
struct Typefaces  { juce::Typeface::Ptr regular, bold, display; float size = 10, large = 20, cap = 0.7f; bool pixel = true, capitals = false; };

class Skin
{
public:
    void palette() const;                // assigns every colour token
    Typefaces typefaces() const;
    juce::String artName (Art) const;    // BinaryData resource

    // Surfaces and controls; see Theme.h for what each one is
    void chromeText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float height, juce::Justification) const;
    void bevel (juce::Graphics&, juce::Rectangle<float>, bool raised, int depth) const;
    void metal (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, float grain) const;
    void plate (juce::Graphics&, juce::Rectangle<float>) const;
    void well (juce::Graphics&, juce::Rectangle<float>) const;
    void window (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float titleHeight, float titleInset) const;
    void titleSlot (juce::Graphics&, juce::Rectangle<float>) const;
    void page (juce::Graphics&, juce::Rectangle<float>) const;
    void lcd (juce::Graphics&, juce::Rectangle<float>) const;
    void glass (juce::Graphics&, juce::Rectangle<float>) const;
    void trace (juce::Graphics&, const juce::Path&, juce::Colour, float width) const;
    void area (juce::Graphics&, const juce::Path&, juce::Rectangle<float>, float pitch, float alpha) const;
    void led (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool on) const;
    void face (juce::Graphics&, juce::Rectangle<float>, bool on, bool over, bool down) const;
    void field (juce::Graphics&, juce::Rectangle<float>, bool lit) const;
    void menu (juce::Graphics&, juce::Rectangle<float>) const;          // popup background
    void ladder (juce::Graphics&, juce::Rectangle<float>, float level, bool vertical) const;
    void pane (juce::Graphics&, Pane, juce::Rectangle<float>, int index) const;
    void knob (juce::Graphics&, juce::Point<float> centre, float diameter, const KnobState&) const;
    void fader (juce::Graphics&, juce::Rectangle<float>, const FaderState&) const;
    void bar (juce::Graphics&, juce::Rectangle<float>, const FaderState&) const;                            // a fader lying down
    void wheel (juce::Graphics&, juce::Rectangle<float>, float value) const;
    void whiteKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over, const juce::String& name) const;
    void blackKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over) const;

    // Light in answer to the hand, drawn over the finished control. Nothing at rest. Light.h has the ingredients.
    void knobLight (juce::Graphics&, juce::Point<float> centre, float radius, const KnobState&) const;      // on the cap, under the pointer
    void faderLight (juce::Graphics&, juce::Rectangle<float> thumb, const FaderState&) const;
    juce::Path keyShape (juce::Rectangle<float>) const;                  // outline of a button
    void press (juce::Graphics&, const juce::Path& key, float amount) const;                                // shadow of a button that is held down
    void flash (juce::Graphics&, const juce::Path& key, float t) const;  // a button that has just fired; t falls from 1 to 0

    // Patch cables
    juce::Colour cable (int source) const;
    void cableBody (juce::Graphics&, const juce::Path&, juce::Colour, float strength, bool lit, float alpha) const;
    void plug (juce::Graphics&, juce::Point<float> at, juce::Point<float> towards, juce::Colour, float strength, float alpha) const;

    // Set pieces
    void header (juce::Graphics&, juce::Rectangle<float>) const;       // 1240 x 64, behind the buttons; the display is at 624, 4, 532, 56
    void footer (juce::Graphics&, juce::Rectangle<float>) const;       // 1240 x 88, behind the wheels, macros and keys
    void dialog (juce::Graphics&, juce::Rectangle<float>, const juce::String& title) const;     // browser and wavetable editor
    void emptyBay (juce::Graphics&, juce::Rectangle<float>) const;     // workspace with no cables
    struct Opening { juce::Point<float> centre; float zoom, turn = 1; juce::Colour band = ground.withAlpha (0.80f); };     // where the opening animation flies into the hero artwork, how far it spins, and what the wordmark stands on
    Opening opening() const               { return { { 0.487f, 0.49f }, 1.0f }; }
};

const Skin& skin();
const juce::Image& grainTile();                        // brushed-metal noise, black or white with alpha
} // namespace ht::theme
