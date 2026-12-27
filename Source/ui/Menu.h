// The right-click menus. They are drawn inside the plugin's window and are neither windows of their own nor modal, so
// they do not depend on who has the keyboard, and a click elsewhere always reaches what was clicked. One can be open at a
// time. A right-click on the thing whose menu is open closes it; on another thing it opens that one's menu instead.
#pragma once
#include "Theme.h"

namespace ht
{
class ContextMenu : public juce::Component, private juce::Timer
{
public:
    // `part` tells apart the things that one component draws, such as rows of a list. `at`: where to open, in the owner's
    // coordinates, or nothing for below it.
    static void rightClick (juce::Component& owner, const juce::MouseEvent&, const juce::PopupMenu&, juce::int64 part = 0, std::optional<juce::Point<int>> at = {});
    static void dismiss();
    static bool isOpen()                                  { return open() != nullptr; }
    static bool isOpenFor (const juce::Component& owner, juce::int64 part = 0) { return open() != nullptr && open()->owner == &owner && open()->part == part; }
    static ContextMenu* open()                            { return current().get(); }
    // For tests: what it offers, and choosing it
    juce::StringArray texts (bool enabledOnly = false) const;
    bool choose (const juce::String& text);
    juce::Rectangle<int> itemBounds (const juce::String& text) const;        // in this component

    ~ContextMenu() override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent& e) override   { point (e.getPosition()); }
    void mouseDrag (const juce::MouseEvent& e) override   { point (e.getPosition()); }
    void mouseDown (const juce::MouseEvent& e) override   { point (e.getPosition()); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
private:
    struct Entry { juce::PopupMenu::Item item; juce::Rectangle<int> area; };
    struct Sheet { std::vector<Entry> entries; juce::Rectangle<int> area; int from = -1; };        // from: the item of the first sheet it belongs to
    struct Outside : juce::MouseListener { ContextMenu& m; explicit Outside (ContextMenu& o) : m (o) {} void mouseDown (const juce::MouseEvent&) override; } outside { *this };
    ContextMenu (juce::Component& owner, juce::int64 part, const juce::PopupMenu&, juce::Rectangle<int> target, juce::Time);
    static std::unique_ptr<ContextMenu>& current();
    juce::Component::SafePointer<juce::Component> owner; juce::int64 part; juce::Time opened;
    std::vector<Sheet> sheets; int overSheet = -1, overItem = -1, rest = 0; float t = 0; bool seen = false; double last = 0; juce::VBlankAttachment screen; juce::PopupMenu::Options options;
    Sheet fill (const juce::PopupMenu&) const;
    void openSub (int item);
    void point (juce::Point<int>);
    void run (const juce::PopupMenu::Item&);
    void timerCallback() override;
    void frame();
    int settling = 0; void refresh() { settling = 14; repaint (drawn()); }        // never the whole component: it is as large as the plugin
    juce::Rectangle<int> drawn() const;                   // all of it, with its shadow
};
} // namespace ht
