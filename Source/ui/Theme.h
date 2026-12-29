// The design system. Every screen draws with these tokens and primitives only. Skin.h draws them.
//
//  Tokens   Colours are named for their job: panel text (ink, label, dim), text in wells (wellInk,
//           wellLabel) and display text (hot, ice, read, faint).
//  Accents  volt and cobalt mean "on" or "value", ice means "live data", violet means "modulated".
//           Each LFO and envelope has its own colour (Skin::cable): on its window, its cables and the knobs it moves.
//           hot is the strongest mark on a display. onAccent is text on a cobalt or volt fill.
//  Type     Sizes are 10, 20 or 30. All three are the Hyper Pixel bitmap face.
//  Depth    Light comes from the top left. raised = plate or button, sunken = display or slot.
//  Spacing  4 px between windows, 15 px title bars, 4 to 6 px inside.
//  Motion   Motion.h. Controls pass their state as 0..1 while it changes; at 0 and 1 nothing is added.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Motion.h"

namespace ht::theme
{
// Their values are in Skin::palette().
inline juce::Colour ground, gunLo, gun, gunHi, steel, silver, chrome,                             // material, dark to light
                    volt, cobalt, cobaltLo, ice, violet, red, screen,
                    ink, label, dim, notice,                                                     // on panels
                    wellInk, wellValue, wellLabel, wellHalo,                                      // in wells
                    hot, read, faint, mute, unlit,                                               // on displays
                    onAccent, onAccentDim, titleInk, titleDim, titleValue, titleOff, buttonInk, segmentInk, arrowInk, rowInk, gutter,
                    shade, veil, accentLo;                                                        // engraved lines, cover over a bypassed display, lower end of an accent fill
constexpr float kTitle = 15;                                        // window title bar height

// --- Type. Heights below 17 give the 10 px face, up to 26 the 20 px face, then 30 px.
juce::Font text (float height, bool bold = false);
juce::Font display (float height);
void drawText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float height, juce::Colour,
               juce::Justification = juce::Justification::centred, bool bold = false);
float textWidth (const juce::String&, float height, bool bold = false);
void chromeText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float height, juce::Justification);

// --- Surfaces
void bevel (juce::Graphics&, juce::Rectangle<float>, bool raised, int depth = 1);
void metal (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, float grain = 1.0f);   // panel material, no edge
void plate (juce::Graphics&, juce::Rectangle<float>);               // raised panel
void well (juce::Graphics&, juce::Rectangle<float>);                // sunken area inside a plate, where knobs live
void window (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float titleHeight = kTitle, float titleInset = 0);
void titleSlot (juce::Graphics&, juce::Rectangle<float>);           // clears room for a control in a title bar
void page (juce::Graphics&, juce::Rectangle<float>);                // what shows between windows
void lcd (juce::Graphics&, juce::Rectangle<float>);                 // display background with a pixel grid
void glass (juce::Graphics&, juce::Rectangle<float>);               // scanlines and reflection, drawn over display contents
void trace (juce::Graphics&, const juce::Path&, juce::Colour, float width);                // a curve on a display
void area (juce::Graphics&, const juce::Path& under, juce::Rectangle<float>, float pitch, float alpha);   // the fill under a curve
// States are 0 or 1, or anything between while they change (see Motion.h). flash: 1 just after a click, falling to 0.
void led (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float on);
void face (juce::Graphics&, juce::Rectangle<float>, float on, float over, float down, float flash = 0);        // button face
void field (juce::Graphics&, juce::Rectangle<float>, float lit);    // list box or text box; lit under the mouse
void arrow (juce::Graphics&, juce::Point<float> centre, int direction, juce::Colour);      // stepped pixel arrow: 0 up, 1 right, 2 down, 3 left
void ladder (juce::Graphics&, juce::Rectangle<float>, float level, bool vertical);         // segmented meter

// --- Pre-rendered artwork (Artwork/).
enum class Art { hero, hub, logo, knob, bigKnob, blades, jack, count };
juce::Image art (Art);
void drawArt (juce::Graphics&, Art, juce::Rectangle<float> dest);                           // cached at the exact pixel size
void drawArtCrop (juce::Graphics&, Art, juce::Rectangle<float> dest, juce::Point<float> centre, float zoom, float darken);
void drawBlades (juce::Graphics&, juce::Rectangle<float> dest, bool flipX, bool flipY);      // corner ornament
juce::Image texture (const void* key, int w, int h, const std::function<void (juce::Image&)>& paint);      // painted once, then kept

// Places where the hero artwork shows through the interface.
enum class Pane { output, fxBar, fxCell, browser, workspace };
void drawPane (juce::Graphics&, Pane, juce::Rectangle<float> dest, int index = 0);

// Static artwork rendered once per size and scale.
class Backdrop
{
public:
    void draw (juce::Graphics&, juce::Component&, const std::function<void (juce::Graphics&)>& paint);
    void invalidate() { image = {}; }
private:
    juce::Image image;
    float scale = 0;
};

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void refresh();                                                 // applies the colours
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return text (10, true); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& b, juce::Label&) override { drawText (g, b.getTextWhenNothingSelected(), { 5, 0, (float) b.getWidth() - 20, (float) b.getHeight() }, 10, faint, juce::Justification::centredLeft, true); }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawPower (juce::Graphics&, juce::ToggleButton&, bool over, bool down);              // for a toggle with the property "power"
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return text (10, true); }
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int, int, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>&, bool, const juce::PopupMenu::Item&, const juce::PopupMenu::Options&) override;
    void preparePopupMenuWindow (juce::Component& w) override { menus.opened (w); }
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    juce::Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options&) override;       // menus open inside the window they belong to
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    // Menus are laid out on one grid. A heading is as high as a row, so rows line up from column to column; headings, highlights
    // and lines all begin and end kMenuInset from the edge of their column; and an engraved line separates the columns.
    static constexpr int kMenuRow = 18, kMenuInset = 3;
    void getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String&, int, int&, int&, const juce::PopupMenu::Options&) override;
    int getPopupMenuColumnSeparatorWidthWithOptions (const juce::PopupMenu::Options&) override { return 4; }
    void drawPopupMenuColumnSeparatorWithOptions (juce::Graphics&, const juce::Rectangle<int>&, const juce::PopupMenu::Options&) override;
    void drawPopupMenuUpDownArrow (juce::Graphics&, int width, int height, bool isScrollUpArrow) override;
    int getPopupMenuBorderSize() override { return kMenuInset; }        // JUCE also insets headings by this much
    juce::Font getPopupMenuFont() override { return text (10, true); }
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawCornerResizer (juce::Graphics&, int, int, bool, bool) override;
    void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>&, juce::TextLayout&) override;
    juce::Font getAlertWindowTitleFont() override   { return text (20, true); }
    juce::Font getAlertWindowMessageFont() override { return text (10, true); }
    juce::Font getAlertWindowFont() override        { return text (10, true); }
    motion::Menus menus;                                            // the menus that are open
private:
    std::shared_ptr<void> keepAssets;
};
} // namespace ht::theme
