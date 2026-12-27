#include "Overlays.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

static void panel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title) { skin().dialog (g, r, title); }

// ---------------------------------------------------------------- Browser
Browser::Browser (Ui& u, Kind k, const juce::String& un, std::function<void()> fn)
    : ui (u), kind (k), unit (un), close (std::move (fn)),
      save ("Save", k == Kind::Patch ? "Save this sound under this name. Its MIDI sequence is saved with it if the box below is ticked, and comes back when you load it."
                                    : "Save the current settings under this name. An existing user preset with the same name is replaced.", [this]
      {
          const auto r = ui.bank.save (kind, name.getText(), categoryBox.getText(), tags.getText(), unit, withSequence.getToggleState());
          const auto n = name.getText();
          refresh(); say (r, "Saved " + n + ".");
      }),
      rename ("Rename", "Rename the selected user preset to the name above.", [this]
      {
          if (const auto* s = selected()) { const auto r = ui.bank.rename (kind, *s, name.getText(), unit); refresh(); say (r, "Renamed."); }
      }),
      remove ("Delete", "Move the selected user preset to the trash.", [this]
      {
          const auto* s = selected();
          if (s == nullptr) return;
          if (! confirmDelete) { confirmDelete = true; remove.setButtonText ("Confirm delete"); return; }
          const bool older = ui.bank.hasOlderCopy (kind, *s, unit), ok = ui.bank.remove (kind, *s, unit);
          refresh(); say (ok ? juce::Result::ok() : juce::Result::fail ("Could not delete that file."), older ? "Deleted. Your original from an earlier version is still there and is in the list again." : "Deleted.");
      }),
      pattern ("Restore its sequence", "Load the sequence of this sound again, as it was saved. Undo brings your changes back.", [this]
      {
          if (const auto* s = selected()) say (ui.bank.loadPattern (*s) ? juce::Result::ok() : juce::Result::fail ("That sequence could not be loaded."), "Sequence loaded. Hold a key to play it.");
      }),
      bring ("Import...", "Copy preset files from anywhere into your library. Reads .hrt files and the formats of earlier versions. You can also drop them on this window.", [this] { chooseFiles(); }),
      folder ("Open folder", "Show your preset files, for backing up or sharing.", [this] { auto f = PresetBank::folder (kind, unit); f.createDirectory(); f.revealToUser(); }),
      done ("Done", "Close the browser and keep this preset.", [this] { close(); }),
      newCategory ("+ New category", "Make a category of your own. Drag presets onto it to fill it.", [this] { nameCategory ({}); })
{
    for (auto* e : { &search, &name, &categoryBox, &tags }) { addAndMakeVisible (e); e->setFont (text (10, true)); e->setIndents (7, juce::roundToInt ((24 - text (10, true).getHeight()) * 0.5f)); }
    search.setTextToShowWhenEmpty ("Search names and tags", theme::faint);
    name.setTextToShowWhenEmpty ("Name", theme::faint); categoryBox.setTextToShowWhenEmpty ("Category", theme::faint); tags.setTextToShowWhenEmpty ("Tags, separated by commas", theme::faint);
    search.onTextChange = [this] { filter(); };
    search.onEscapeKey = [this] { close(); };
    if (kind == Kind::Patch) { name.setText (ui.proc.presetName, false); name.applyColourToAllText (theme::hot, false); }
    list.setRowHeight (18); list.getViewport()->setScrollBarThickness (14);
    addAndMakeVisible (list); list.addMouseListener (&watch, true);
    for (auto* b : { &save, &rename, &remove, &bring, &folder, &done, &newCategory }) addAndMakeVisible (b);
    side.setViewedComponent (&sideList, false); side.setScrollBarsShown (true, false); side.setScrollBarThickness (10); addAndMakeVisible (side);
    withSequence.setTooltip ("Ticked, the pattern in the sequencer is stored in the preset and loads with it."); withSequence.setMouseClickGrabsKeyboardFocus (false); withSequence.setWantsKeyboardFocus (false);
    if (kind == Kind::Patch) { addAndMakeVisible (withSequence); const bool any = ! ui.proc.sequenceEmpty(); withSequence.setToggleState (any, juce::dontSendNotification); withSequence.setEnabled (any); if (! any) withSequence.setTooltip ("There are no notes in the sequencer."); }
    addChildComponent (above); above.setAlwaysOnTop (true);
    addChildComponent (pattern);
    setWantsKeyboardFocus (true);
    refresh();
}

void Browser::refresh()
{
    all = ui.bank.list (kind, unit);
    categories = { "All", "Favourites", "User" }; categories.addArray (ui.bank.categories (kind, unit));
    categoryButtons.clear();
    for (const auto& k : categories)
    {
        const bool mine = categories.indexOf (k) > 2 && ! PresetBank::isFactoryCategory (kind, k, unit);
        auto* b = categoryButtons.add (new Category (*this, k, k == "Favourites" ? juce::String ("Favorites") : k.fromLastOccurrenceOf ("/", false, false), mine)        // its name in the files stays as it always was
       );
        b->onClick = [this, k] { closeBox(); category = k; filter(); };
        b->setTooltip (mine ? "A category of your own. Drop presets here, or right-click to rename or delete it." : categories.indexOf (k) > 2 ? "Drop presets here to move them." : juce::String());
        sideList.addAndMakeVisible (b);
    }
    if (! categories.contains (category)) category = "All";
    filter();
    resized();
}
void Browser::layoutSide()
{
    const int w = side.getMaximumVisibleWidth(); int y = 0; bool mine = false;
    for (auto* b : categoryButtons) { if (b->own && ! mine) { mine = true; y += 8; } const bool inner = b->getComponentID().containsChar ('/') && ! b->own; b->setBounds (inner ? 14 : 0, y, w - (inner ? 14 : 0), 22); y += 22; }
    sideList.setSize (w, y);
}

void Browser::filter()
{
    const auto words = juce::StringArray::fromTokens (search.getText(), " ", {});
    shown.clear();
    for (const auto& p : all)
    {
        if (category == "Favourites" ? ! ui.bank.isFavourite (kind, p.name) : category == "User" ? p.isFactory() : category != "All" && p.category != category && ! p.category.startsWith (category + "/")) continue;
        const auto hay = p.name + " " + p.category + " " + p.tags.joinIntoString (" ");
        bool ok = true;
        for (const auto& w : words) ok = ok && hay.containsIgnoreCase (w);
        if (ok) shown.push_back (p);
    }
    shown = ui.bank.arranged (kind, category, std::move (shown), unit);
    for (auto* b : categoryButtons) b->setToggleState (b->getComponentID() == category, juce::dontSendNotification);
    lights.clear(); hovered = -1;                                                        // other sounds on the same rows
    const juce::ScopedValueSetter<bool> quiet (loading, true);
    list.updateContent(); list.deselectAllRows();
    if (kind == Kind::Patch) for (int i = 0; i < (int) shown.size(); ++i) if (shown[(size_t) i].name == ui.proc.presetName) { list.selectRow (i); break; }
    list.repaint(); repaint();
    selectedRowsChanged (0);
}
const PresetInfo* Browser::selected() const { const int r = list.getSelectedRow(); return r >= 0 && r < (int) shown.size() ? &shown[(size_t) r] : nullptr; }

void Browser::selectedRowsChanged (int)
{
    const auto* s = selected();
    confirmDelete = false; remove.setButtonText ("Delete");
    rename.setEnabled (s != nullptr && ! s->isFactory()); remove.setEnabled (s != nullptr && ! s->isFactory());
    pattern.setVisible (kind == Kind::Patch && s != nullptr && s->name == ui.proc.presetName && ui.bank.hasPattern (*s));
    if (s == nullptr || loading) return;
    if (kind == Kind::Patch && ui.replacing) { ui.replacing ([safe = juce::Component::SafePointer<Browser> (this)] { if (safe != nullptr) safe->take(); }); return; }
    take();
}
void Browser::take()
{
    const auto* s = selected(); if (s == nullptr) return;
    if (! ui.bank.load (kind, *s, unit)) { say (juce::Result::fail (ui.bank.trouble.isNotEmpty() ? ui.bank.trouble : juce::String ("That preset could not be read.")), {}); return; }
    if (kind == Kind::Core) ui.proc.setValue ("core_on", 1); if (kind == Kind::Sampler) ui.proc.setValue ("smp_on", 1);
    if (kind == Kind::Patch) { const bool any = ! ui.proc.sequenceEmpty(); withSequence.setEnabled (any); withSequence.setToggleState (any, juce::dontSendNotification); pattern.setVisible (ui.bank.hasPattern (*s)); }
    name.setText (s->name, false); categoryBox.setText (s->category, false); tags.setText (s->tags.joinIntoString (", "), false);
    status = {}; repaint();
}
// ----------------------------------------------------- Rows and categories
juce::Component* Browser::refreshComponentForRow (int row, bool, juce::Component* old)
{
    if (row >= (int) shown.size()) { delete old; return nullptr; }
    auto* r = dynamic_cast<Row*> (old); if (r == nullptr) { delete old; r = new Row (*this); }
    r->row = row; r->setMouseCursor (juce::MouseCursor::NormalCursor); return r;
}
void Browser::Row::mouseDown (const juce::MouseEvent& e)
{
    dragging = false; b.closeBox();
    if (e.mods.isPopupMenu()) { const auto key = b.shown[(size_t) row].key(); ContextMenu::rightClick (*this, e, b.presetMenu (row), key.hashCode64(), e.getPosition()); }
}
void Browser::Row::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (! dragging && e.getDistanceFromDragStart() < 6)) return;
    if (! dragging) { dragging = true; b.held = row; }
    if (b.held >= 0) b.drag (b.held, e.getEventRelativeTo (&b).position);
}
void Browser::Row::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (std::exchange (dragging, false)) { b.drop(); return; }
    if (! getLocalBounds().contains (e.getPosition()) || row >= (int) b.shown.size()) return;
    if (e.x < 34) { b.ui.bank.toggleFavourite (b.kind, b.shown[(size_t) row].name); b.list.repaintRow (row); return; }
    b.choose (row);
}
void Browser::choose (int row) { if (list.isShowing()) list.grabKeyboardFocus(); list.selectRow (row); }
void Browser::Category::paintButton (juce::Graphics& g, bool over, bool down)
{
    TextButton::paintButton (g, over, down);
    if (own) { g.setColour (ice); g.fillRect (3.0f, 5.0f, 2.0f, (float) getHeight() - 10); }
}

juce::PopupMenu Browser::presetMenu (int row)
{
    const auto p = shown[(size_t) row]; juce::PopupMenu m, to; auto safe = juce::Component::SafePointer<Browser> (this);
    auto find = [safe, key = p.key()] { if (safe != nullptr) for (int i = 0; i < (int) safe->shown.size(); ++i) if (safe->shown[(size_t) i].key() == key) return i; return -1; };
    m.addSectionHeader (p.name + (p.isFactory() ? "  (factory)" : ""));
    m.addItem ("Rename...", ! p.isFactory(), false, [safe, find] { if (const int i = find(); i >= 0) safe->renamePreset (i); });
    m.addItem ("Export a copy...", ! p.isFactory(), false, [safe, find] { if (const int i = find(); i >= 0) safe->exportPreset (i); });
    m.addItem ("Delete...", ! p.isFactory(), false, [safe, find] { if (const int i = find(); i >= 0) safe->deletePreset (i); });
    m.addSeparator();
    for (const auto& k : categories) if (k != "All" && k != "Favourites" && k != "User") to.addItem (k.replace ("/", " > "), true, k == p.category, [safe, p, k] { if (safe != nullptr) { const auto r = safe->ui.bank.move (safe->kind, p, k, safe->unit); safe->refresh(); safe->say (r, "Moved " + p.name + " to " + k + "."); } });
    m.addSubMenu ("Move to", to);
    if (p.category != p.home) m.addItem ("Move back to " + p.home, [safe, p] { if (safe != nullptr) { const auto r = safe->ui.bank.move (safe->kind, p, p.home, safe->unit); safe->refresh(); safe->say (r, "Moved back."); } });
    m.addItem (ui.bank.isFavourite (kind, p.name) ? "Remove from favorites" : "Add to favorites", [safe, p] { if (safe != nullptr) { safe->ui.bank.toggleFavourite (safe->kind, p.name); safe->filter(); } });
    return m;
}
void Browser::categoryMenu (Category& b, const juce::MouseEvent& e)
{
    const auto id = b.getComponentID(); juce::PopupMenu m; auto safe = juce::Component::SafePointer<Browser> (this); const bool special = categories.indexOf (id) < 3;
    m.addSectionHeader (id.replace ("/", " > ") + (b.own ? "" : special ? "" : "  (factory)"));
    m.addItem ("New category...", [safe] { if (safe != nullptr) safe->nameCategory ({}); });
    m.addItem ("Rename category...", b.own, false, [safe, id] { if (safe != nullptr) safe->nameCategory (id); });
    m.addItem ("Delete category...", b.own, false, [safe, id] { if (safe != nullptr) safe->deleteCategory (id); });
    if (ui.bank.hasOrder (kind, id, unit)) { m.addSeparator(); m.addItem ("Undo my order", [safe, id] { if (safe != nullptr) { safe->ui.bank.setOrder (safe->kind, id, {}, safe->unit); safe->refresh(); } }); }
    ContextMenu::rightClick (b, e, m, 0, e.getPosition());
}
// A small text box where the name stands. Return keeps the new name if it is a possible one, Escape leaves the old.
void Browser::writeIn (juce::Rectangle<int> area, const juce::String& text_, std::function<juce::Result (const juce::String&)> keep)
{
    box = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*box); box->setFont (text (10, true)); box->setIndents (5, 3); box->setBounds (area); box->setText (text_, false); box->selectAll(); if (isShowing()) box->grabKeyboardFocus();
    box->onReturnKey = [this, keep] { const auto r = keep (box->getText().trim()); if (r.wasOk()) closeBox(); else say (r, {}); };
    box->onEscapeKey = [this] { closeBox(); };
    box->onFocusLost = [this] { if (! juce::Component::isCurrentlyBlockedByAnotherModalComponent()) closeBox(); };
}
void Browser::closeBox() { if (box == nullptr) return; box->onFocusLost = nullptr; box->setVisible (false); juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (box.release())] {}); if (isShowing()) list.grabKeyboardFocus(); }
void Browser::renamePreset (int row)
{
    const auto p = shown[(size_t) row]; if (p.isFactory()) return;
    list.scrollToEnsureRowIsOnscreen (row); writeIn (rowBounds (row).withTrimmedLeft (52).withWidth (200), p.name, [this, p] (const juce::String& n) { const auto r = ui.bank.rename (kind, p, n, unit); if (r.wasOk()) { refresh(); say (r, "Renamed to " + n + "."); } return r; });
}
void Browser::exportPreset (int row)
{
    const auto p = shown[(size_t) row]; if (p.isFactory()) return;
    chooser = std::make_unique<juce::FileChooser> ("Export a copy", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (p.name + PresetBank::extension (kind)), "*" + PresetBank::extension (kind)); using F = juce::FileBrowserComponent;
    chooser->launchAsync (F::saveMode | F::canSelectFiles | F::warnAboutOverwriting, [safe = juce::Component::SafePointer<Browser> (this), p] (const juce::FileChooser& c)
    {
        auto to = c.getResult(); if (safe == nullptr || to == juce::File()) return; to = to.withFileExtension (PresetBank::extension (safe->kind));
        const auto r = safe->ui.bank.sendOut (safe->kind, p, to); safe->say (r, "Exported " + to.getFileName() + ".");
    });
}
void Browser::chooseFiles()
{
    juce::StringArray all_ { "*" + PresetBank::extension (kind) }; for (int k = 0; k <= (int) Kind::Shape; ++k) if (k != (int) Kind::Session) all_.addIfNotAlreadyThere ("*" + PresetBank::oldExtension ((Kind) k));
    chooser = std::make_unique<juce::FileChooser> ("Import presets", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), all_.joinIntoString (";")); using F = juce::FileBrowserComponent;
    chooser->launchAsync (F::openMode | F::canSelectFiles | F::canSelectMultipleItems, [safe = juce::Component::SafePointer<Browser> (this)] (const juce::FileChooser& c) { juce::StringArray paths; for (const auto& f : c.getResults()) paths.add (f.getFullPathName()); if (safe != nullptr && ! paths.isEmpty()) safe->importFiles (paths); });
}
bool Browser::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files) { if (juce::File (f).hasFileExtension (PresetBank::extension (kind))) return true; for (int k = 0; k <= (int) Kind::Shape; ++k) if (juce::File (f).hasFileExtension (PresetBank::oldExtension ((Kind) k))) return true; } return false;
}
void Browser::importFiles (const juce::StringArray& files)
{
    int here = 0, elsewhere = 0; juce::String last, problem;
    for (const auto& path : files)
    {
        juce::String n; Kind what = kind; const auto r = ui.bank.bringIn (juce::File (path), n, what);
        if (r.failed()) problem = juce::File (path).getFileName() + ": " + r.getErrorMessage(); else if (what == kind) { ++here; last = n; } else ++elsewhere;
    }
    refresh(); if (here > 0) { category = "User"; filter(); }
    if (problem.isNotEmpty()) { say (juce::Result::fail (problem), {}); return; }
    juce::String t; if (here > 0) t << "Imported " << (here == 1 ? last : juce::String (here) + " presets") << ". "; if (elsewhere > 0) t << elsewhere << (elsewhere == 1 ? " preset of another kind went" : " presets of other kinds went") << " to its own list."; say (juce::Result::ok(), t.trim());
}
void Browser::deletePreset (int row)
{
    const auto p = shown[(size_t) row]; if (p.isFactory()) return;
    ui.confirm ("Delete this preset?", p.name + " will go to your computer's trash.", "Delete", [safe = juce::Component::SafePointer<Browser> (this), p] { if (safe == nullptr) return; const bool ok = safe->ui.bank.remove (safe->kind, p, safe->unit); safe->refresh(); safe->say (ok ? juce::Result::ok() : juce::Result::fail ("Could not delete that file."), "Deleted " + p.name + "."); });
}
void Browser::nameCategory (const juce::String& old)
{
    auto area = getLocalArea (&newCategory, newCategory.getLocalBounds()); if (old.isNotEmpty()) if (auto* b = categoryButton (old)) { side.setViewPosition (0, juce::jlimit (0, juce::jmax (0, sideList.getHeight() - side.getHeight()), b->getY() - side.getHeight() / 2)); area = getLocalArea (b, b->getLocalBounds()); }
    writeIn (area, old, [this, old] (const juce::String& n)
    {
        const auto r = old.isEmpty() ? ui.bank.addCategory (kind, n, unit) : ui.bank.renameCategory (kind, old, n, unit);
        if (r.wasOk()) { if (category == old || old.isEmpty()) category = n; refresh(); say (r, old.isEmpty() ? "Made " + n + ". Drag presets onto it." : "Renamed to " + n + "."); if (auto* b = categoryButton (n)) side.setViewPosition (0, b->getY()); } return r;
    });
}
void Browser::deleteCategory (const juce::String& id)
{
    int n = 0, mine = 0; for (const auto& p : all) if (p.category == id) { ++n; if (! p.isFactory()) ++mine; }
    const auto where = n == 0 ? juce::String ("It is empty.") : mine == n ? "Its " + juce::String (n) + (n == 1 ? " preset moves" : " presets move") + " to User." : mine == 0 ? "Its " + juce::String (n) + (n == 1 ? " preset goes" : " presets go") + " back to where they were." : juce::String (mine) + " of your presets move to User, the factory's go back to where they were.";
    ui.confirm ("Delete " + id + "?", where + " No preset is deleted.", "Delete category", [safe = juce::Component::SafePointer<Browser> (this), id] { if (safe == nullptr) return; const auto r = safe->ui.bank.removeCategory (safe->kind, id, safe->unit); if (safe->category == id) safe->category = "All"; safe->refresh(); safe->say (r, "Deleted " + id + ". Its presets are safe."); });
}

// ------------------------------------------------------------ Drag and drop
Browser::Landing Browser::landingAt (juce::Point<float> p) const
{
    Landing l; if (held < 0 || held >= (int) shown.size()) return l;
    const auto& mine = shown[(size_t) held];
    if (side.getBounds().toFloat().contains (p))
    {
        for (auto* b : categoryButtons)
        {
            if (! getLocalArea (b, b->getLocalBounds()).toFloat().contains (p)) continue;
            const auto id = b->getComponentID(); l.what = Landing::category; l.id = id;
            if (id == "All") l.message = "Everything is in All already";
            else if (id == "Favourites") { l.allowed = ! ui.bank.isFavourite (kind, mine.name); l.message = l.allowed ? "Add to favorites" : "Already a favorite"; }
            else if (id == "User" && mine.isFactory()) l.message = "User is for your own presets";
            else { l.allowed = mine.category != id; l.message = l.allowed ? "Move to " + b->getButtonText() : "It is here already"; }
        }
        return l;
    }
    const auto area = list.getBounds().toFloat(); if (! area.expanded (0, 6).contains (p)) return l;
    const float y = p.y - area.getY() + (float) list.getViewport()->getViewPositionY(); l.what = Landing::between; l.at = juce::jlimit (0, (int) shown.size(), juce::roundToInt (y / (float) list.getRowHeight()));
    if (search.getText().trim().isNotEmpty()) { l.message = "Clear the search to change the order"; return l; }
    l.allowed = l.at != held && l.at != held + 1; l.message = l.allowed ? "Place here" : "Its place now"; return l;
}
void Browser::drag (int row, juce::Point<float> p)
{
    ContextMenu::dismiss(); held = row; hand = p; target = landingAt (p); if (! above.isVisible()) { above.setBounds (getLocalBounds()); above.setVisible (true); above.toFront (false); startTimerHz (30); }
    if (auto* c = list.getComponentForRowNumber (row)) c->setMouseCursor (target.allowed ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    above.repaint();
}
void Browser::timerCallback()
{
    if (held < 0) { stopTimer(); return; }
    if (const bool down = juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown(); down) real = true; else if (real) { cancelDrag(); return; }
    auto scroll = [this] (juce::Viewport& v, int step) { const auto at = v.getViewPosition(); v.setViewPosition (at.x, juce::jmax (0, at.y + step)); if (v.getViewPosition() != at) { target = landingAt (hand); above.repaint(); } };
    for (auto* v : { list.getViewport(), &side })
    {
        const auto r = getLocalArea (v, v->getLocalBounds()).toFloat(); if (hand.x < r.getX() || hand.x > r.getRight()) continue;
        if (hand.y < r.getY() + 16) scroll (*v, -juce::jmin (24, 4 + (int) (r.getY() + 16 - hand.y))); else if (hand.y > r.getBottom() - 16) scroll (*v, juce::jmin (24, 4 + (int) (hand.y - r.getBottom() + 16)));
    }
}
void Browser::cancelDrag() { held = -1; real = false; target = {}; above.setVisible (false); stopTimer(); }
void Browser::drop()
{
    const auto l = target; const int from = held; cancelDrag(); if (from < 0 || from >= (int) shown.size() || ! l.allowed) return;
    const auto p = shown[(size_t) from];
    if (l.what == Landing::category)
    {
        if (l.id == "Favourites") { ui.bank.toggleFavourite (kind, p.name); filter(); say (juce::Result::ok(), p.name + " is a favorite."); return; }
        const auto r = ui.bank.move (kind, p, l.id, unit); refresh(); say (r, "Moved " + p.name + " to " + l.id.fromLastOccurrenceOf ("/", false, false) + "."); return;
    }
    juce::StringArray keys; for (const auto& q : shown) keys.add (q.key());
    keys.remove (from); keys.insert (l.at > from ? l.at - 1 : l.at, p.key()); const int view = list.getViewport()->getViewPositionY();
    ui.bank.setOrder (kind, category, keys, unit); refresh(); list.getViewport()->setViewPosition (0, view);
}
void Browser::Above::paint (juce::Graphics& g)
{
    if (b.held < 0 || b.held >= (int) b.shown.size()) return;
    const auto& p = b.shown[(size_t) b.held]; const auto& t = b.target; const auto good = ice, bad = juce::Colour (0xff8a5560);
    // The row it was taken from
    if (const auto r = b.rowBounds (b.held).toFloat().getIntersection (b.list.getBounds().toFloat()); ! r.isEmpty()) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRect (r); g.setColour (steel); g.drawRect (r, 1.0f); }
    if (t.what == Landing::between)
    {
        const auto area = b.list.getBounds().toFloat(); const float y = std::round (area.getY() + (float) (t.at * b.list.getRowHeight() - b.list.getViewport()->getViewPositionY()));
        if (y >= area.getY() - 1 && y <= area.getBottom() + 1) { const auto c = t.allowed ? good : bad; if (t.allowed) { g.setColour (volt.withAlpha (0.35f)); g.fillRect (area.getX(), y - 4, area.getWidth() - 14, 8.0f); } g.setColour (c); g.fillRect (area.getX(), y - 1, area.getWidth() - 14, 2.0f); g.fillRect (area.getX(), y - 5, 2.0f, 10.0f); g.fillRect (area.getRight() - 16, y - 5, 2.0f, 10.0f); }
    }
    if (t.what == Landing::category) if (auto* k = b.categoryButton (t.id))
    {
        const auto r = b.getLocalArea (k, k->getLocalBounds()).toFloat(); if (t.allowed) { g.setColour (volt.withAlpha (0.45f)); g.fillRect (r); g.setColour (juce::Colours::white); g.drawRect (r.expanded (1), 2.0f); drawText (g, k->getButtonText(), r, 10, juce::Colours::white, juce::Justification::centred, true); }
        else { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRect (r); g.setColour (bad); g.drawRect (r, 1.0f); }
    }
    // The preset in the hand
    const auto card = juce::Rectangle<float> (230, 20).withPosition (b.hand + juce::Point<float> (12, 6)); const float alpha = t.allowed ? 0.88f : 0.55f;
    g.setColour (juce::Colours::black.withAlpha (0.5f * alpha)); g.fillRect (card.translated (3, 3)); g.setGradientFill ({ volt.withAlpha (alpha), 0, card.getY(), cobalt.darker (0.4f).withAlpha (alpha), 0, card.getBottom(), false }); g.fillRect (card); g.setColour (ice.withAlpha (alpha)); g.drawRect (card, 1.0f);
    drawText (g, p.name, card.withTrimmedLeft (8), 10, juce::Colours::white.withAlpha (alpha), juce::Justification::centredLeft, true); drawText (g, p.category.fromLastOccurrenceOf ("/", false, false), card.withTrimmedRight (8), 10, onAccentDim.withAlpha (alpha), juce::Justification::centredRight);
    if (t.message.isNotEmpty()) { const float w = textWidth (t.message, 10, true) + 10; const juce::Rectangle<float> tag (card.getX(), card.getBottom() + 3, w, 14); g.setColour (juce::Colours::black); g.fillRect (tag); g.setColour (t.allowed ? good : bad); g.drawRect (tag, 1.0f); drawText (g, t.message, tag, 10, t.allowed ? good : juce::Colour (0xffd0a0a8), juce::Justification::centred, true); }
}

void Browser::say (const juce::Result& r, const juce::String& ok) { statusIsError = r.failed(); status = r.failed() ? r.getErrorMessage() : ok; repaint(); }

void Browser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel)
{
    if (row >= (int) shown.size()) return;
    const auto& p = shown[(size_t) row];
    const float H = (float) h;
    const float lamp = lights.aim (100000 + row, sel ? 1.0f : 0.0f, motion::kLampOn, motion::kLampOff), over = lights.aim (row, row == hovered && ! sel ? 1.0f : 0.0f);
    if (row % 2 && lamp < 1) { g.setColour (cobalt.withAlpha (0.10f)); g.fillRect (0, 0, w, h); }
    if (over > 0) { g.setGradientFill ({ volt.withAlpha (0.26f * over), 0, 0, volt.withAlpha (0.04f * over), (float) w, 0, false }); g.fillRect (0, 0, w, h); }
    if (lamp > 0) { g.setGradientFill ({ volt.withMultipliedAlpha (lamp), 0, 0, cobalt.darker (0.4f).withMultipliedAlpha (lamp), 0, H, false }); g.fillRect (0, 0, w, h); g.setColour (ice.withMultipliedAlpha (lamp)); g.fillRect (0, 0, w, 1); }
    juce::Path star; star.addStar ({ 13, H * 0.5f }, 5, 2.4f, 6.0f);
    g.setColour (ui.bank.isFavourite (kind, p.name) ? (sel ? onAccent : hot) : mute.withAlpha (0.6f)); g.fillPath (star);
    drawText (g, juce::String (row + 1).paddedLeft ('0', 3), { 28, 0, 28, H }, 10, mute.interpolatedWith (onAccentDim, lamp), juce::Justification::centredLeft);
    const float after = 58 + juce::jmin (178.0f, textWidth (p.name, 10, true)); drawText (g, p.name, { 58, 0, 182, H }, 10, ice.interpolatedWith (onAccent, lamp), juce::Justification::centredLeft, true);
    if (kind == Kind::Patch && ui.bank.hasPattern (p)) { g.setColour (volt.brighter (0.3f).interpolatedWith (onAccent, lamp)); for (int k = 0; k < 3; ++k) g.fillRect (after + 6 + (float) k * 4, H * 0.5f + (k == 1 ? -4.0f : 1.0f), 4.0f, 2.0f); }       // it brings a sequence
    const auto shownCategory = p.category.fromLastOccurrenceOf ("/", false, false);
    drawText (g, p.isFactory() ? shownCategory : shownCategory + " (user)", { 256, 0, 110, H }, 10, read.interpolatedWith (onAccent, lamp), juce::Justification::centredLeft);
    drawText (g, p.tags.joinIntoString (", "), { 370, 0, (float) w - 376, H }, 10, faint.interpolatedWith (onAccentDim, lamp), juce::Justification::centredLeft);
}

void Browser::point (const juce::MouseEvent* e)
{
    const auto p = e != nullptr ? e->getEventRelativeTo (&list).getPosition() : juce::Point<int> (-1, -1);
    const int row = list.getLocalBounds().contains (p) ? list.getRowContainingPosition (p.x, p.y) : -1, last = std::exchange (hovered, row);
    if (row != last) for (int r : { row, last }) if (r >= 0) list.repaintRow (r);
}
bool Browser::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey && held >= 0) { cancelDrag(); return true; } if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }

void Browser::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (60, 26);
    const char* titles[] = { "Patches", "Oscillator presets", "Effects chains", "Patterns", "Effect presets", "", "Engine Core presets", "Sampler presets", "LFO shapes" };
    panel (g, r, titles[(int) kind]);
    lcd (g, list.getBounds().toFloat().expanded (3));
    if (shown.empty()) drawText (g, categories.indexOf (category) > 2 && search.isEmpty() ? "This category is empty. Drag presets onto its name to move them here." : category == "Favourites" ? "No favorites yet. Click a star to add one." : category == "User" ? "Nothing saved yet. Name your sound on the right and press Save." : "Nothing matches that search.",
                                 list.getBounds().toFloat(), 10, read, juce::Justification::centred, true);
    const float x = (float) name.getX();
    drawText (g, "Save current settings", { x, (float) name.getY() - 22, 232, 18 }, 10, ink, juce::Justification::centredLeft, true);
    if (status.isNotEmpty())
    {
        g.setColour (statusIsError ? red : notice); g.setFont (text (10, true));
        g.drawFittedText (status, name.getX(), rename.getBottom() + 12, name.getWidth(), 60, juce::Justification::topLeft, 3);
    }
}
void Browser::resized()
{
    const auto r = getLocalBounds().reduced (60, 26);
    done.setBounds (r.getRight() - 94, r.getY() + 15, 78, 24);
    search.setBounds (r.getRight() - 392, r.getY() + 15, 288, 24);
    auto in = r.withTrimmedTop (58).reduced (12, 0).withTrimmedBottom (12);
    auto left = in.removeFromLeft (138); newCategory.setBounds (left.removeFromBottom (22)); left.removeFromBottom (6); side.setBounds (left); layoutSide(); above.setBounds (getLocalBounds());
    in.removeFromLeft (10);
    const auto right = in.removeFromRight (232);
    in.removeFromRight (12);
    list.setBounds (in.reduced (3));
    const int x = right.getX(), y0 = right.getY() + 26;
    name.setBounds (x, y0, 232, 24); categoryBox.setBounds (x, y0 + 28, 232, 24); tags.setBounds (x, y0 + 56, 232, 24);
    save.setBounds (x, y0 + 88, 232, 24);
    const int more = kind == Kind::Patch ? 24 : 0; withSequence.setBounds (x + 2, y0 + 116, 228, 18);
    rename.setBounds (x, y0 + 114 + more, 115, 22); remove.setBounds (x + 117, y0 + 114 + more, 115, 22);
    pattern.setBounds (x, right.getBottom() - 52, 232, 24);
    bring.setBounds (x, right.getBottom() - 24, 115, 24); folder.setBounds (x + 117, right.getBottom() - 24, 115, 24);
}

// ----------------------------------------------------------- Table editor
TableEditor::TableEditor (Ui& u, int o, std::function<void()> fn) : ui (u), osc (o), close (std::move (fn))
{
    loadFromOsc();
    auto add = [this] (const char* t, const char* tip, std::function<void()> f) { addAndMakeVisible (actions.add (new Action (t, tip, std::move (f)))); };
    add ("Import", "Load a WAV, AIFF or FLAC as a wavetable. Reads Serum-style tables and single cycles.", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import wavetable", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        {
            if (c.getResult() == juce::File()) return;
            const auto r = importWavetable (ui.proc, osc, c.getResult());
            if (r.failed()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", r.getErrorMessage());
            else { loadFromOsc(); repaint(); }
        });
    });
    add ("Export", "Save this wavetable as a WAV with 2048 samples per frame.", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export wavetable", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (name + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
        {
            if (c.getResult() == juce::File()) return;
            const auto f = c.getResult().withFileExtension ("wav"); f.deleteFile();
            std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
            juce::WavAudioFormat wav;
            juce::AudioBuffer<float> b (1, (int) raw.size()); b.copyFrom (0, 0, raw.data(), (int) raw.size());
            if (out != nullptr)
                if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (24)))
                { w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return; }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", "The file could not be written. Choose another folder.");
        });
    });
    add ("Add frame", "Insert a copy of this frame after it.", [this]
    {
        if (frames() >= Wavetable::kMaxFrames) return;
        const std::vector<float> copy (current(), current() + N);
        raw.insert (raw.begin() + (frame + 1) * N, copy.begin(), copy.end()); ++frame; commit();
    });
    add ("Delete frame", "Remove this frame.", [this] { if (frames() > 1) { raw.erase (raw.begin() + frame * N, raw.begin() + (frame + 1) * N); frame = juce::jmin (frame, frames() - 1); commit(); } });
    add ("Morph", "Fill the table with 32 frames that blend from the first frame to the last.", [this]
    {
        const std::vector<float> a (raw.begin(), raw.begin() + N), b (raw.end() - N, raw.end());
        raw.resize ((size_t) (32 * N));
        for (int f = 0; f < 32; ++f) for (int i = 0; i < N; ++i) raw[(size_t) (f * N + i)] = a[(size_t) i] + (b[(size_t) i] - a[(size_t) i]) * (float) f / 31.0f;
        frame = juce::jmin (frame, 31); commit();
    });
    add ("Smooth", "Soften the drawn shape.", [this] { eachSample ([] (float* d)
    {
        std::vector<float> s (d, d + N);
        for (int i = 0; i < N; ++i) { float t = 0; for (int k = -12; k <= 12; ++k) t += s[(size_t) ((i + k + N) % N)]; d[i] = t / 25.0f; }
    }); });
    add ("Normalize", "Raise this frame to full level.", [this] { eachSample ([] (float* d) { float m = 1.0e-6f; for (int i = 0; i < N; ++i) m = juce::jmax (m, std::abs (d[i])); for (int i = 0; i < N; ++i) d[i] /= m; }); });
    add ("Sine", "Start this frame again from a sine.", [this] { eachSample ([] (float* d) { for (int i = 0; i < N; ++i) d[i] = std::sin (juce::MathConstants<float>::twoPi * (float) i / N); }); });
    add ("Done", "Close the editor.", [this] { close(); });
    setWantsKeyboardFocus (true);
}

void TableEditor::loadFromOsc() { raw = ui.proc.tableFor (osc)->samples(); name = ui.proc.tableName (osc); frame = 0; analyse(); }
void TableEditor::eachSample (std::function<void (float*)> fn) { fn (current()); commit(); }

void TableEditor::commit()
{
    ui.proc.beginEdit();
    ui.proc.setUserTable (osc, Wavetable::create (raw), name.endsWith (" (edited)") ? name : name + " (edited)");
    ui.proc.setValue ("o" + juce::String (osc + 1) + "_table", choices::kUserTable);
    name = ui.proc.tableName (osc);
    analyse(); repaint();
}

void TableEditor::analyse()
{
    for (int h = 1; h <= kBars; ++h)
    {
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i) { const double x = juce::MathConstants<double>::twoPi * h * i / N; re += current()[i] * std::cos (x); im += current()[i] * std::sin (x); }
        bars[(size_t) h - 1] = (float) (std::sqrt (re * re + im * im) * 2 / N);
    }
}

// Changes one harmonic and keeps its phase, or starts it as a sine if it was silent.
void TableEditor::applyHarmonic (int bar, float level)
{
    const int h = bar + 1;
    double re = 0, im = 0;
    for (int i = 0; i < N; ++i) { const double x = juce::MathConstants<double>::twoPi * h * i / N; re += current()[i] * std::cos (x); im += current()[i] * std::sin (x); }
    re *= 2.0 / N; im *= 2.0 / N;
    const double mag = std::sqrt (re * re + im * im), c = mag > 1.0e-4 ? re / mag : 0, s = mag > 1.0e-4 ? im / mag : 1;
    for (int i = 0; i < N; ++i) { const double x = juce::MathConstants<double>::twoPi * h * i / N; current()[i] += (float) ((level - mag) * (c * std::cos (x) + s * std::sin (x))); }
    bars[(size_t) bar] = level;
}

void TableEditor::drawAt (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (dragging == 1)
    {
        auto index = [this] (float x) { return juce::jlimit (0, N - 1, (int) ((x - wave.getX()) / wave.getWidth() * N)); };
        auto level = [this] (float y) { return juce::jlimit (-1.0f, 1.0f, (wave.getCentreY() - y) / (wave.getHeight() * 0.46f)); };
        int a = index (lastPoint.x), b = index (p.x); float va = level (lastPoint.y), vb = level (p.y);
        if (a > b) { std::swap (a, b); std::swap (va, vb); }
        for (int i = a; i <= b; ++i) current()[i] = b == a ? vb : va + (vb - va) * (float) (i - a) / (float) (b - a);
    }
    else if (dragging == 2)
        applyHarmonic (juce::jlimit (0, kBars - 1, (int) ((p.x - spectrum.getX()) / spectrum.getWidth() * kBars)),
                       std::pow (juce::jlimit (0.0f, 1.0f, (spectrum.getBottom() - 4 - p.y) / (spectrum.getHeight() - 8)), 2.0f));
    else if (dragging == 3)
    {
        frame = juce::jlimit (0, frames() - 1, (int) ((p.x - strip.getX()) / strip.getWidth() * (float) frames()));
        analyse();
    }
    lastPoint = p; repaint();
}
void TableEditor::mouseDown (const juce::MouseEvent& e)
{
    dragging = wave.contains (e.position) ? 1 : spectrum.contains (e.position) ? 2 : strip.contains (e.position) ? 3 : 0;
    lastPoint = e.position;
    if (dragging) drawAt (e);
}
void TableEditor::mouseDrag (const juce::MouseEvent& e) { if (dragging) drawAt (e); }
void TableEditor::mouseUp (const juce::MouseEvent&) { if (dragging == 1 || dragging == 2) commit(); dragging = 0; }
bool TableEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    if (k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey) { frame = juce::jlimit (0, frames() - 1, frame + (k == juce::KeyPress::leftKey ? -1 : 1)); analyse(); repaint(); return true; }
    return false;
}

void TableEditor::resized()
{
    const auto full = getLocalBounds().reduced (60, 26);
    actions.getLast()->setBounds (full.getRight() - 94, full.getY() + 15, 78, 24);
    auto r = full.withTrimmedTop (56).reduced (14, 0).withTrimmedBottom (12);
    auto row = r.removeFromBottom (24);
    const int w = row.getWidth() / 8;
    for (int i = 0; i < actions.size() - 1; ++i) actions[i]->setBounds (row.removeFromLeft (w).withTrimmedRight (2));
    r.removeFromBottom (10);
    strip = r.removeFromBottom (72).toFloat(); r.removeFromBottom (18);
    spectrum = r.removeFromBottom (134).toFloat(); r.removeFromBottom (18);
    r.removeFromTop (16);
    wave = r.toFloat();
}

void TableEditor::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat().reduced (60, 26), "Wavetable, oscillator " + juce::String (osc + 1));
    drawText (g, name + ", frame " + juce::String (frame + 1) + " of " + juce::String (frames()), { (float) actions.getLast()->getX() - 420, (float) actions.getLast()->getY(), 408, 24 }, 10, titleInk, juce::Justification::centredRight, true);
    drawText (g, "Draw the waveform", wave.withHeight (16).translated (0, -16), 10, label, juce::Justification::centredLeft);
    drawText (g, "Harmonics 1 to 48", spectrum.withHeight (16).translated (0, -16), 10, label, juce::Justification::centredLeft);
    drawText (g, "Frames", strip.withHeight (16).translated (0, -16), 10, label, juce::Justification::centredLeft);
    for (const auto& r : { wave, spectrum, strip }) lcd (g, r);

    g.setColour (ice.withAlpha (0.1f));
    for (int i = 1; i < 8; ++i) g.fillRect (wave.getX() + wave.getWidth() * (float) i / 8, wave.getY() + 2, 0.8f, wave.getHeight() - 4);
    g.fillRect (wave.getX(), wave.getCentreY(), wave.getWidth(), 1.0f);
    juce::Path p;
    for (int i = 0; i < N; i += 2)
    {
        const float x = wave.getX() + wave.getWidth() * (float) i / N, y = wave.getCentreY() - juce::jlimit (-1.05f, 1.05f, current()[i]) * wave.getHeight() * 0.46f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (volt); g.strokePath (p, juce::PathStrokeType (3.4f));
    g.setColour (hot); g.strokePath (p, juce::PathStrokeType (1.2f));

    const float bw = spectrum.getWidth() / kBars;
    for (int i = 0; i < kBars; ++i)
    {
        const float h = std::sqrt (juce::jlimit (0.0f, 1.0f, bars[(size_t) i])) * (spectrum.getHeight() - 8);
        g.setColour (ice.withAlpha (0.08f)); g.fillRect (spectrum.getX() + (float) i * bw + 2, spectrum.getY() + 4, bw - 4, spectrum.getHeight() - 8);
        for (float k = 0; k < h; k += 3) { g.setColour (cobalt.interpolatedWith (ice, k / spectrum.getHeight())); g.fillRect (spectrum.getX() + (float) i * bw + 2, spectrum.getBottom() - 6 - k, bw - 4, 2.0f); }
        g.setColour (hot); g.fillRect (spectrum.getX() + (float) i * bw + 2, spectrum.getBottom() - 5 - h, bw - 4, 1.0f);
    }
    const int count = juce::jmin (frames(), 48);
    const float fw = strip.getWidth() / (float) count;
    for (int k = 0; k < count; ++k)
    {
        const int f = count > 1 ? k * (frames() - 1) / (count - 1) : 0;
        juce::Path q;
        for (int i = 0; i <= 32; ++i)
        {
            const float x = strip.getX() + ((float) k + 0.12f + 0.76f * (float) i / 32) * fw, y = strip.getCentreY() - juce::jlimit (-1.0f, 1.0f, raw[(size_t) (f * N + juce::jmin (N - 1, i * N / 32))]) * strip.getHeight() * 0.36f;
            if (i == 0) q.startNewSubPath (x, y); else q.lineTo (x, y);
        }
        g.setColour (ice.withAlpha (0.6f)); g.strokePath (q, juce::PathStrokeType (1));
    }
    const float mw = strip.getWidth() / (float) frames();
    g.setColour (hot); g.drawRect (juce::Rectangle<float> (strip.getX() + (float) frame * mw, strip.getY(), juce::jmax (6.0f, mw), strip.getHeight()).reduced (1), 2.0f);
    for (const auto& r : { wave, spectrum, strip }) glass (g, r);
}
} // namespace ht
