// Matrix tab. It opens as a list (MatrixList.h). The other view is a patch bay: sources, cable workspace and
// destinations, with the modulation router below as the overview. All of them read and write the same route
// parameters (see Routing.h); the only thing they share here is which route is selected.
#pragma once
#include "MatrixList.h"
#include "Rope.h"
#include <bitset>

namespace ht
{
// ------------------------------------------------------------- Patch bay
class PatchBay : public juce::Component, public juce::SettableTooltipClient, private Ticking
{
public:
    PatchBay (Ui&, MatrixSelection&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void setActive (bool pageIsShowing);                  // everything here idles while another tab is open
    juce::String getTooltip() override;

    void selectionChanged();
    void focusDestination (int dest);
    void settle();                                        // skip straight to rest, for page changes and screenshots

    // The cables lie on a sheet of their own, in front of every control of the page. It has the same corner as the patch bay, is as
    // large as the page, and lets every click through to what is behind it.
    struct Front : juce::Component
    {
        explicit Front (PatchBay& b) : bay (b) { setInterceptsMouseClicks (false, false); setAccessible (false); }
        void paint (juce::Graphics& g) override { bay.paintFront (g); }
        PatchBay& bay;
    } front { *this };

    using Point = juce::Point<float>;
    bool drawAlways = false;                              // for tests: no pictures
    int stillCables() const { int n = 0; for (int i = 0; i < kNumMatrix; ++i) n += cables[(size_t) i].on && ! stills[(size_t) i].body.empty(); return n; }

    // Geometry, shared with the tests
    static juce::Point<float> outputJack (int source);
    static juce::Point<float> inputJack (int dest);
    juce::Point<float> cablePoint (int slot, float t) const;
    bool atRest() const;
    void run (double seconds);                            // moves everything forward without a display clock

private:
    static constexpr int kHistory = 28;
    struct Cable
    {
        Rope rope;
        bool on = false;
        int src = 0, dst = 0;
        juce::Rectangle<int> drawn;                       // area to repaint when it moves
        float amt = 0; int pol = 0, via = 0;              // as last shown
    };
    // A cable that hangs still is drawn once, into narrow upright pictures that lie side by side, and copied from then on.
    // Drawing one takes about nine wide strokes, and a moving cable has all the others behind it in every frame.
    struct Still
    {
        struct Piece { juce::Image image; juce::Point<float> at; juce::Rectangle<int> area; };       // at: in pixels. area: what it covers of this component
        std::vector<Piece> body, plugs;
        std::array<Point, Rope::kNodes> shape; juce::Colour colour; float strength = -1, scale = 0; bool lit = false; Point phase;
        bool shows (const Rope& r, juce::Colour c, float e, bool l, float s, Point ph) const { return ! body.empty() && lit == l && colour == c && juce::approximatelyEqual (strength, e) && juce::approximatelyEqual (scale, s) && phase == ph && shape == r.nodes(); }
    };
    struct Ghost { Rope rope; juce::Colour colour; float life = 1; bool falling = true; juce::Point<float> home; juce::Rectangle<int> drawn; };
    struct Jack { bool output = false; int index = 0; bool valid() const { return index > 0; } bool operator== (const Jack& o) const { return output == o.output && index == o.index; } };
    enum class Mode { idle, armed, plugging, depth };

    Ui& ui;
    MatrixSelection& selection;
    theme::Backdrop backdrop;
    std::array<Cable, kNumMatrix> cables;
    std::array<Still, kNumMatrix> stills;
    struct Names { juce::Image image; float scale = 0; Point phase; std::bitset<kNumSources + kNumDests> on; } labels;      // the socket names, which lie over the cables
    std::vector<Ghost> ghosts;
    std::array<std::array<float, kHistory>, kNumSources> history {};
    std::array<float, kNumSources> sourceLevel {};
    std::array<float, kNumDests> destLevel {};

    // Light on sockets and cables: socketKey: under the mouse, 200 + that: just connected, 500 + slot: how brightly a cable shows
    motion::Cells lights { *this, [this] (int key) { lightMoved (key); } };
    static int socketKey (Jack j) { return (j.output ? 0 : 100) + j.index; }
    void lightMoved (int key);
    void contact (int slot);

    // Interaction
    Mode mode = Mode::idle;
    Jack pressed, hover, focus, snap;                     // focus: a clicked jack whose cables stay lit
    int grabbed = -1, hoverCable = -1;                    // grabbed: route being replugged, -1 for a new cable
    bool movingOutput = false;                            // which plug is in the hand
    float depthStart = 0, grabT = 0.5f;
    juce::Point<float> mouse;
    Rope hand;                                            // the cable being plugged in
    juce::String message;
    int messageTicks = 0;
    bool active = false;

    // Selected-cable strip
    Action invert, polarity, remove;
    std::unique_ptr<Knob> depth;
    juce::VBlankAttachment vblank;
    double lastMs = 0, owed = 0;

    void tick() override;
    void frame();
    void advance (int steps);
    void sync (bool settled);
    std::pair<juce::Point<float>, juce::Point<float>> endsOf (int slot) const;
    float slackOf (int slot) const;
    float tagAt (int slot) const     { return 0.40f + 0.05f * (float) ((slot * 7) % 5); }
    Jack jackAt (juce::Point<float>, float radius) const;
    int cableAt (juce::Point<float>, float& t) const;
    int plugAt (juce::Point<float>, bool& output) const;
    int topCableAt (Jack) const;
    bool accepts (Jack) const;                            // could the cable in hand go here?
    bool touches (int slot, Jack j) const { return cables[(size_t) slot].on && (j.output ? cables[(size_t) slot].src : socketOf (cables[(size_t) slot].dst)) == j.index; }
    static int socketOf (int dest);                       // the input a target is plugged into
    float emphasis (int slot) const;
    void beginPlugging (int slot, bool output, juce::Point<float> at);
    void finishPlugging();
    void cancelPlugging();
    void dropGhost (const Rope&, juce::Colour, bool falling, juce::Point<float> home = {});
    void say (const juce::String&);
    juce::PopupMenu menu (int slot);
    void refreshStrip();
    void dirty (juce::Rectangle<float>);
    juce::Rectangle<int> areaOf (const Rope&) const;

    float pixels (const juce::Graphics&, Point& phase) const;        // screen pixels for one of ours, and where our corner lies between them
    void makeStill (int slot, juce::Colour, float strength, bool lit, float scale, Point phase);
    static void paintPieces (juce::Graphics&, const std::vector<Still::Piece>&, float scale, juce::Rectangle<int> clip);
    void paintNames (juce::Graphics&, float scale, Point phase);
    void paintFront (juce::Graphics&);
    bool nothingPatched() const;
    juce::Rectangle<float> stripArea() const;
    juce::Rectangle<float> tagArea (int slot) const;
    void amountMoved (int slot);                          // repaints what shows it, and nothing else
    void paintBackground (juce::Graphics&);
    void paintJacks (juce::Graphics&);
    void paintStrip (juce::Graphics&);
    void paintCable (juce::Graphics&, const Rope&, juce::Colour, float strength, bool lit, float alpha = 1) const;
    void paintPlug (juce::Graphics&, juce::Point<float> at, juce::Point<float> towards, juce::Colour, float strength, float alpha = 1) const;
    void paintSignal (juce::Graphics&, int slot, float strength) const;
    void paintTag (juce::Graphics&, int slot, float strength) const;
};

// ------------------------------------------------- The modulation router
class RouterPanel : public juce::Component, private Ticking
{
public:
    RouterPanel (Ui&, MatrixSelection&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;    // also receives clicks from every control in a column
    void selectionChanged() { repaint(); }
private:
    static constexpr int kColumns = 8;
    Ui& ui;
    MatrixSelection& selection;
    theme::Backdrop backdrop;
    struct Slot { std::unique_ptr<Choice> dst, via, src; std::unique_ptr<Knob> amount; std::unique_ptr<Action> polarity, invert, remove; int shownSource = -1; } slot[kNumMatrix];
    motion::Cells lights { *this, [this] (int i) { repaint (cell (i).expanded (3)); } };
    juce::Rectangle<int> cell (int i) const;
    void tick() override;
};

class MatrixPage : public juce::Component
{
public:
    explicit MatrixPage (Ui&);
    void resized() override;
    void visibilityChanged() override { wake(); }
    void paint (juce::Graphics& g) override { theme::page (g, getLocalBounds().toFloat()); }
    void showCables (bool);                               // or the list. Remembered
    void focusDestination (int dest);
    void wake (bool covered = false)  { bay.setActive (isVisible() && bay.isVisible() && ! covered); }        // the cables only move while they can be seen
    MatrixSelection selection;
    MatrixList list;
    PatchBay bay;
    RouterPanel router;
private:
    Ui& ui;
    Action listView, cableView;
};
} // namespace ht
