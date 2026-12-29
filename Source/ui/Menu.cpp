#include "Menu.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

std::unique_ptr<ContextMenu>& ContextMenu::current() { static std::unique_ptr<ContextMenu> c; return c; }
void ContextMenu::dismiss()
{
    auto old = std::move (current()); if (old == nullptr) return;
    if (auto* look = dynamic_cast<Look*> (&old->getLookAndFeel()); look != nullptr && old->t >= 0.5f && old->isShowing() && old->owner != nullptr && old->owner->isShowing() && ! motion::reduced())
    {
        const auto area = old->drawn(); old->t = 1; look->menus.leave (*old->getParentComponent(), old->createComponentSnapshot (area, false, juce::Component::getApproximateScaleFactorForComponent (old.get())), area);
    }
    old->setVisible (false); juce::MessageManager::callAsync ([gone = std::shared_ptr<ContextMenu> (std::move (old))] {});        // it may be running
}
juce::Rectangle<int> ContextMenu::drawn() const { juce::Rectangle<int> r; for (const auto& s : sheets) r = r.getUnion (s.area.withTrimmedRight (-4).withTrimmedBottom (-4)); return r.getIntersection (getLocalBounds()); }

static juce::Component& stageOf (juce::Component& c)
{
    auto* s = &c; while (s->getParentComponent() != nullptr && ! s->getProperties()["menuStage"]) s = s->getParentComponent();
    return *s;
}
void ContextMenu::rightClick (juce::Component& who, const juce::MouseEvent& e, const juce::PopupMenu& menu, juce::int64 which, std::optional<juce::Point<int>> at)
{
    const bool same = isOpenFor (who, which); dismiss();
    if (same || menu.getNumItems() == 0) return;
    auto& stage = stageOf (who); const auto target = stage.getLocalArea (&who, at ? juce::Rectangle<int> (1, 1).withPosition (*at) : who.getLocalBounds());
    current().reset (new ContextMenu (who, which, menu, target, e.eventTime));
    auto& m = *current(); m.setLookAndFeel (&who.getLookAndFeel()); stage.addAndMakeVisible (m); m.setBounds (stage.getLocalBounds()); m.setAlwaysOnTop (true); m.toFront (false);
}

ContextMenu::ContextMenu (juce::Component& who, juce::int64 which, const juce::PopupMenu& menu, juce::Rectangle<int> target, juce::Time time) : owner (&who), part (which), opened (time)
{
    setLookAndFeel (&who.getLookAndFeel()); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); setTitle ("Menu"); setBounds (stageOf (who).getLocalBounds());
    auto s = fill (menu); const auto all = getLocalBounds().reduced (4);
    int x = target.getX() + (target.getWidth() > 1 ? 0 : 6), y = target.getBottom() + 2;
    if (y + s.area.getHeight() > all.getBottom()) y = target.getY() - 2 - s.area.getHeight();                                       // no room below: above, or beside
    if (y < all.getY()) { y = juce::jlimit (all.getY(), juce::jmax (all.getY(), all.getBottom() - s.area.getHeight()), target.getY()); x = target.getRight() + 2 + s.area.getWidth() > all.getRight() ? target.getX() - 2 - s.area.getWidth() : target.getRight() + 2; }
    s.area.setPosition (juce::jlimit (all.getX(), juce::jmax (all.getX(), all.getRight() - s.area.getWidth()), x), y); sheets.push_back (std::move (s));
    if (motion::reduced()) t = 1;
    juce::Desktop::getInstance().addGlobalMouseListener (&outside); startTimerHz (60);
    if (t < 1) screen = juce::VBlankAttachment (this, [this] { frame(); });
}
ContextMenu::~ContextMenu() { juce::Desktop::getInstance().removeGlobalMouseListener (&outside); setLookAndFeel (nullptr); }

ContextMenu::Sheet ContextMenu::fill (const juce::PopupMenu& menu) const
{
    Sheet s; auto& look = getLookAndFeel(); int w = 90, y = 3;
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
    {
        const auto& item = i.getItem(); int iw = 0, ih = 0; if (item.isSectionHeader) look.getIdealPopupMenuSectionHeaderSizeWithOptions (item.text, 0, iw, ih, options); else look.getIdealPopupMenuItemSize (item.text, item.isSeparator, 0, iw, ih);
        s.entries.push_back ({ item, { 3, y, 0, ih } }); w = juce::jmax (w, iw + (item.subMenu != nullptr ? 14 : 0)); y += ih;
    }
    for (auto& e : s.entries) e.area.setWidth (w);
    s.area = { 0, 0, w + 6, y + 3 }; return s;
}
void ContextMenu::openSub (int k)
{
    if (sheets.size() > 1 && sheets[1].from == k) return;
    refresh(); sheets.resize (1); const auto& e = sheets[0].entries[(size_t) k]; if (e.item.subMenu == nullptr || ! e.item.isEnabled) { refresh(); return; }
    auto s = fill (*e.item.subMenu); const auto all = getLocalBounds().reduced (4); const auto& a = sheets[0].area; int x = a.getRight() - 1; if (x + s.area.getWidth() > all.getRight()) x = a.getX() + 1 - s.area.getWidth();
    s.area.setPosition (x, juce::jlimit (all.getY(), juce::jmax (all.getY(), all.getBottom() - s.area.getHeight()), a.getY() + e.area.getY() - 3)); s.from = k; sheets.push_back (std::move (s)); refresh();
}
bool ContextMenu::hitTest (int x, int y) { for (const auto& s : sheets) if (s.area.contains (x, y)) return true; return false; }
void ContextMenu::point (juce::Point<int> p)
{
    int a = -1, b = -1; for (int k = (int) sheets.size(); --k >= 0 && a < 0;) if (sheets[(size_t) k].area.contains (p)) { a = k; for (int i = 0; i < (int) sheets[(size_t) k].entries.size(); ++i) if (const auto& e = sheets[(size_t) k].entries[(size_t) i]; e.area.contains (p - sheets[(size_t) k].area.getPosition()) && ! e.item.isSeparator && ! e.item.isSectionHeader) b = i; }
    if (a != overSheet || b != overItem) { overSheet = a; overItem = b; rest = 0; refresh(); }
}
void ContextMenu::mouseExit (const juce::MouseEvent&) { if (sheets.size() < 2) { overSheet = overItem = -1; refresh(); } }
void ContextMenu::mouseUp (const juce::MouseEvent& e)
{
    point (e.getPosition()); if (overItem < 0) return;
    const auto item = sheets[(size_t) overSheet].entries[(size_t) overItem].item; if (! item.isEnabled) return;
    if (item.subMenu != nullptr) { openSub (overItem); return; }
    run (item);
}
void ContextMenu::run (const juce::PopupMenu::Item& item) { auto action = item.action; dismiss(); if (action) juce::MessageManager::callAsync (action); }

// Every press of a button anywhere in the plugin comes by here, after the thing that was pressed has seen it.
void ContextMenu::Outside::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &m || e.eventTime == m.opened) return;                       // its own click, or the one that opened it
    if (open() == &m) dismiss();
}
void ContextMenu::frame()                               // only the strip that is uncovered is drawn again
{
    if (t >= 1 || ! seen) return;
    const auto now = juce::Time::getMillisecondCounterHiRes(); const double ms = last > 0 ? juce::jlimit (0.0, 34.0, now - last) : 0.0; last = now;
    const auto& a = sheets[0].area; auto h = [&] { return (int) ((float) a.getHeight() * motion::Menus::unrolled (t)); }; const int before = h(); t = juce::jmin (1.0f, t + (float) ms / motion::kMenuIn);
    repaint (a.getX(), a.getY() + before - 16, a.getWidth() + 4, h() - before + 22);
}
void ContextMenu::timerCallback()
{
    if (owner == nullptr || ! owner->isShowing()) { if (open() == this) dismiss(); return; }
    if (settling > 0) { --settling; repaint (drawn()); }                                  // the light on the rows is still on its way
    if (overSheet == 0 && overItem >= 0 && ++rest == 7) openSub (overItem);
    // A click in another program, or in the host's own window
    if (t >= 1 && juce::ComponentPeer::getCurrentModifiersRealtime().isAnyMouseButtonDown() && ! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        if (auto* top = getTopLevelComponent(); top != nullptr && ! top->reallyContains (top->getMouseXYRelative(), true) && open() == this) dismiss();
}
void ContextMenu::paint (juce::Graphics& g)
{
    seen = true; auto& look = getLookAndFeel(); const float e = t >= 1 ? 1.0f : motion::Menus::unrolled (t);
    for (int k = 0; k < (int) sheets.size(); ++k)
    {
        const auto& s = sheets[(size_t) k]; const juce::Graphics::ScopedSaveState state (g); const int h = k == 0 ? juce::jmax (4, (int) ((float) s.area.getHeight() * e)) : s.area.getHeight();
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (s.area.withHeight (h).translated (4, 4));
        g.reduceClipRegion (s.area.withHeight (h)); g.setOrigin (s.area.getPosition());
        look.drawPopupMenuBackgroundWithOptions (g, s.area.getWidth(), s.area.getHeight(), options);
        for (int i = 0; i < (int) s.entries.size(); ++i)
        {
            const auto& q = s.entries[(size_t) i]; const juce::Graphics::ScopedSaveState inner (g); g.setOrigin (q.area.getPosition()); const auto area = q.area.withZeroOrigin();
            if (q.item.isSectionHeader) look.drawPopupMenuSectionHeader (g, area.reduced (Look::kMenuInset, 0), q.item.text);
            else look.drawPopupMenuItemWithOptions (g, area, q.item.isEnabled && ((k == overSheet && i == overItem) || (k == 0 && sheets.size() > 1 && sheets[1].from == i)), q.item, options);
        }
        if (k == 0 && t < 1) motion::Menus::edge (g, (float) s.area.getWidth(), (float) h, t);
    }
}

juce::StringArray ContextMenu::texts (bool enabledOnly) const
{
    juce::StringArray out; for (const auto& s : sheets) for (const auto& e : s.entries) if (! e.item.isSeparator && ! e.item.isSectionHeader && (e.item.isEnabled || ! enabledOnly)) out.add (e.item.text);
    return out;
}
juce::Rectangle<int> ContextMenu::itemBounds (const juce::String& text) const { for (const auto& s : sheets) for (const auto& e : s.entries) if (e.item.text == text) return e.area + s.area.getPosition(); return {}; }
bool ContextMenu::choose (const juce::String& text)
{
    for (const auto& s : sheets) for (const auto& e : s.entries) if (e.item.text == text && e.item.isEnabled) { auto item = e.item; if (item.subMenu != nullptr) { openSub ((int) (&e - s.entries.data())); return true; } run (item); return true; }
    return false;
}
} // namespace ht
