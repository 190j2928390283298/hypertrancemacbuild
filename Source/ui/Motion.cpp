#include "Motion.h"
#include "Skin.h"

namespace ht::motion
{
// ------------------------------------------------------------------ Clock
class Clock : private juce::Timer
{
public:
    void add (Client* c)    { if (std::find (clients.begin(), clients.end(), c) == clients.end()) clients.push_back (c); if (! isTimerRunning()) { last = juce::Time::getMillisecondCounterHiRes(); startTimer (16); ++running; } }
    void remove (Client* c) { std::replace (clients.begin(), clients.end(), c, static_cast<Client*> (nullptr)); }
    ~Clock() override       { if (isTimerRunning()) --running; }
    static inline int running = 0;
private:
    std::vector<Client*> clients;
    double last = 0;
    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto ms = (float) juce::jlimit (1.0, 50.0, now - last); last = now;
        for (size_t i = 0; i < clients.size(); ++i)              // a step may add or remove others
            if (auto* c = clients[i]) if (! c->step (ms)) { if (clients[i] == c) { c->awake = false; clients[i] = nullptr; } }
        clients.erase (std::remove (clients.begin(), clients.end(), static_cast<Client*> (nullptr)), clients.end());
        if (clients.empty()) { stopTimer(); --running; }
    }
};
bool busy() { return Clock::running > 0; }

Client::Client() = default;
Client::~Client()  { if (awake) clock->remove (this); }
void Client::wake() { if (! awake) { awake = true; clock->add (this); } }

bool systemReducesMotion();
static int forced = -1;
void overrideReduced (int v) { forced = v; }
bool reduced()
{
    if (forced >= 0) return forced > 0;
    static bool answer = false; static double asked = -1.0e9;
    if (const auto now = juce::Time::getMillisecondCounterHiRes(); now - asked > 3000) { asked = now; answer = systemReducesMotion(); }
    return answer;
}

// ----------------------------------------------------------------- Values
bool Value::aim (float t, float rise, float fall)
{
    if (fresh || reduced()) { jump (t); return false; }
    up = rise; down = fall;
    if (juce::exactlyEqual (t, target)) return moving();
    target = t;
    step (16);                                        // begin in the frame that is being drawn, not the one after
    return moving();
}
bool Value::step (float ms)
{
    if (! moving()) return false;
    now += (target - now) * (1 - std::exp (-3.0f * ms / (target > now ? up : down)));       // 95% there after `up` or `down`
    if (std::abs (target - now) < 0.015f) now = target;        // the rest would not be seen
    return true;
}

Feel& feel (juce::Component& c)
{
    static const juce::Identifier key ("feel");
    if (auto* f = dynamic_cast<Feel*> (c.getProperties()[key].getObject())) return *f;
    auto* f = new Feel (c); c.getProperties().set (key, juce::var (f)); return *f;
}
float Feel::set (Value& v, float t, float rise, float fall) { if (! owner.isShowing()) v.rest(); if (v.aim (t, rise, fall)) wake(); return v; }
float Feel::over (bool b) { return set (hover, b ? 1.0f : 0.0f, kHoverIn, kHoverOut); }
float Feel::on (bool b)   { return set (lamp, b ? 1.0f : 0.0f, kLampOn, kLampOff); }
float Feel::down (bool b)
{
    if (wasDown && ! b && owner.isMouseOver (true)) fire();
    wasDown = b;
    return set (press, b ? 1.0f : 0.0f, kPressIn, kPressOut);
}
float Feel::follow (float v, bool held) { const float t = held ? kFollow : kGlide; return set (place, v, t, t); }
void Feel::fire() { if (! reduced() && owner.isShowing()) { glint = 1; wake(); } }
void Feel::rest() { for (auto* v : { &hover, &press, &lamp, &place }) v->rest(); glint = 0; if (dimming) { dim.step (1.0e6f); owner.setAlpha (dim); dimming = false; } }
void Feel::fade (float a)
{
    if (! owner.isShowing() || reduced()) { dim.jump (a); dimming = false; owner.setAlpha (a); return; }
    if (! dimming) dim.jump (owner.getAlpha());
    if (dim.aim (a, kLampOn * 2, kLampOff)) { dimming = true; wake(); }
}
bool Feel::step (float ms)
{
    bool moved = false;
    for (auto* v : { &hover, &press, &lamp, &place }) moved = v->step (ms) || moved;
    if (glint > 0) { glint = juce::jmax (0.0f, glint - ms / kFlash); moved = true; }
    if (dimming) { dim.step (ms); owner.setAlpha (dim); dimming = dim.moving(); }
    if (moved) owner.repaint();
    return moved || dimming;
}
void fade (juce::Component& c, float alpha) { feel (c).fade (alpha); }
static std::vector<Cells*> allCells;                  // message thread only
Cells::Cells (juce::Component& c, std::function<void (int)> fn, float p) : owner (c), dirty (std::move (fn)), pause (p) { allCells.push_back (this); }
Cells::~Cells() { allCells.erase (std::remove (allCells.begin(), allCells.end(), this), allCells.end()); }
static void restFeels (juce::Component& c)
{
    if (auto* f = dynamic_cast<Feel*> (c.getProperties()["feel"].getObject())) f->rest();
    for (auto* k : c.getChildren()) restFeels (*k);
}
void rest (juce::Component& root)
{
    restFeels (root);
    for (auto* c : allCells) if (&c->owner == &root || root.isParentOf (&c->owner)) c->rest();
}

float Cells::aim (int key, float t, float rise, float fall) { auto& v = values[key]; if (! owner.isShowing()) v.rest(); if (v.aim (t, rise, fall)) wake(); return v; }
float Cells::get (int key) const { const auto i = values.find (key); return i == values.end() ? 0.0f : (float) i->second; }
void Cells::kick (int key, float fall) { if (reduced() || ! owner.isShowing()) return; auto& v = values[key]; v.jump (1); v.aim (0, fall, fall); wake(); dirty (key); }
bool Cells::step (float ms)
{
    owed += ms; if (owed < pause) return true;
    ms = std::exchange (owed, 0.0f);
    bool moved = false;
    for (auto& [key, v] : values) if (v.step (ms)) { moved = true; dirty (key); }
    return moved;
}

// ------------------------------------------------------------------ Menus
static float ease (float t) { t = juce::jlimit (0.0f, 1.0f, t); return 1 - (1 - t) * (1 - t); }
constexpr float kLongest = 34;                        // a slow frame may not swallow an opening

// The window is there at full size from the start, so the mouse finds every item at once. Its rows roll
// down from under the top edge, behind a line of light.
struct Menus::Unroll : public juce::ImageEffectFilter
{
    float t = 0; bool seen = false;
    void applyEffect (juce::Image& content, juce::Graphics& g, float scale, float) override
    {
        seen = true;
        using namespace theme;
        const float w = (float) content.getWidth() / scale, h = (float) content.getHeight() / scale, e = ease (0.12f + 0.88f * t), edge = std::round (h * e);
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (scale));
        skin().menu (g, { 0, 0, w, h });
        {
            const juce::Graphics::ScopedSaveState inner (g);
            g.reduceClipRegion (0, 0, juce::roundToInt (w), (int) edge);
            g.setOpacity (0.35f + 0.65f * e);
            g.drawImageTransformed (content, juce::AffineTransform::scale (1 / scale).translated (0, std::round (-8 * (1 - e) * scale) / scale));
        }
        if (edge < h - 1)
        {
            g.setGradientFill ({ volt.withAlpha (0.0f), 0, edge - 14, volt.withAlpha (0.28f * (1 - t)), 0, edge, false }); g.fillRect (2.0f, edge - 14, w - 4, 14.0f);
            g.setColour (hot == juce::Colours::white ? ice : volt); g.fillRect (2.0f, edge - 1, w - 4, 1.0f);
        }
    }
};
// What the menu looked like as it closed, with the chosen row still lit
struct Menus::Ghost : public juce::Component
{
    juce::Image image; float t = 0;
    Ghost() { setInterceptsMouseClicks (false, false); setAccessible (false); }
    void paint (juce::Graphics& g) override { g.setOpacity ((1 - t) * (1 - t) * 0.9f); g.drawImage (image, getLocalBounds().toFloat().translated (0, std::round (-4 * ease (t)))); }
};

Menus::Menus() = default;
Menus::~Menus() { for (auto& w : windows) if (w.component != nullptr) { w.component->removeComponentListener (this); if (w.effect != nullptr) w.component->setComponentEffect (nullptr); } }

void Menus::opened (juce::Component& c)
{
    windows.erase (std::remove_if (windows.begin(), windows.end(), [] (auto& w) { return w.component == nullptr; }), windows.end());
    if (windows.empty()) { rows.clear(); ticks.clear(); }
    windows.push_back ({ &c, reduced() ? nullptr : std::make_unique<Unroll>() });
    c.addComponentListener (this);
    if (windows.back().effect != nullptr) { c.setComponentEffect (windows.back().effect.get()); wake(); }
}
float Menus::lit (const void* item, bool on) { auto& v = rows[item]; if (v.aim (on ? 1.0f : 0.0f, kHoverIn, kHoverOut * 0.8f)) wake(); return v; }
float Menus::fresh (const void* item)
{
    if (reduced()) return 0;
    const auto [i, isNew] = ticks.try_emplace (item);
    if (isNew) { i->second.jump (1); i->second.aim (0, 700, 700); wake(); }
    return i->second;
}
bool Menus::step (float ms)
{
    bool working = false, repaint = false;
    for (auto* set : { &rows, &ticks }) for (auto& item : *set) repaint = item.second.step (ms) || repaint;
    for (auto& w : windows)
    {
        if (w.component == nullptr) continue;
        if (w.effect != nullptr)
        {
            if (w.effect->seen) w.effect->t += juce::jmin (ms, kLongest) / kUnfold;
            working = true; w.component->repaint();
            if (w.effect->t >= 1) { w.component->setComponentEffect (nullptr); w.effect.reset(); }
        }
        else if (repaint) w.component->repaint();
    }
    for (auto& g : ghosts) { g->t += ms / kFold; g->repaint(); }
    ghosts.erase (std::remove_if (ghosts.begin(), ghosts.end(), [] (auto& g) { return g->t >= 1; }), ghosts.end());
    return working || repaint || ! ghosts.empty();
}
void Menus::componentVisibilityChanged (juce::Component& c)
{
    if (c.isVisible()) return;
    for (auto& w : windows) if (w.component == &c && w.effect != nullptr) { c.setComponentEffect (nullptr); w.effect.reset(); }
    if (stage == nullptr || ! stage->isShowing() || reduced()) return;
    if (! stage->getLocalBounds().contains (stage->getLocalArea (&c, c.getLocalBounds()).getCentre())) return;        // a menu of the settings window
    auto g = std::make_unique<Ghost>();
    g->image = c.createComponentSnapshot (c.getLocalBounds(), false, juce::jmax (1.0f, juce::Component::getApproximateScaleFactorForComponent (stage)));
    stage->addAndMakeVisible (*g); g->setBounds (stage->getLocalArea (&c, c.getLocalBounds())); g->toFront (false);
    ghosts.push_back (std::move (g)); wake();
}
void Menus::componentBeingDeleted (juce::Component& c)
{
    windows.erase (std::remove_if (windows.begin(), windows.end(), [&c] (auto& w) { return w.component == nullptr || w.component == &c; }), windows.end());
}

// ----------------------------------------------------------------- Panels
Curtain::Curtain (juce::Image before, juce::Image after, juce::Rectangle<int> panel, std::function<void()> fn) : from (std::move (before)), to (std::move (after)), frame (panel), done (std::move (fn))
{
    setOpaque (true); setInterceptsMouseClicks (false, false); setAccessible (false); wake();
}
void Curtain::paint (juce::Graphics& g)
{
    using namespace theme;
    seen = true;
    const auto all = getLocalBounds().toFloat(); const float e = ease (t);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    const auto f = frame.toFloat(); const float half = std::round (f.getHeight() * 0.5f * (0.06f + 0.94f * e)), top = f.getCentreY() - half, bottom = f.getCentreY() + half;
    const juce::Rectangle<int> open ((int) f.getX() - 1, (int) top, (int) f.getWidth() + 2, (int) (bottom - top));
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.excludeClipRegion (open);
        g.setOpacity (1); g.drawImage (from, all);
        if (e > 0.02f) { g.setOpacity (e); g.drawImage (to, all); }                                 // the surroundings dim as the panel opens
    }
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (open);
        g.setOpacity (1); g.drawImage (to, all);
    }
    const float glow = 1 - t;
    for (const auto& [y, dir] : { std::pair (top, -1.0f), std::pair (bottom, 1.0f) })
    {
        g.setGradientFill ({ volt.withAlpha (0.55f * glow), 0, y, volt.withAlpha (0.0f), 0, y + dir * 12, false }); g.fillRect (f.getX(), juce::jmin (y, y + dir * 12), f.getWidth(), 12.0f);
        g.setColour ((hot == juce::Colours::white ? ice : volt).withAlpha (juce::jmin (1.0f, glow * 2))); g.fillRect (f.getX(), y - 1, f.getWidth(), 2.0f);
    }
}
bool Curtain::step (float ms)
{
    if (seen) t += juce::jmin (ms, kLongest) / (kUnfold * 1.2f);
    if (t < 1) { repaint(); return true; }
    if (done) juce::MessageManager::callAsync (std::exchange (done, nullptr));
    return false;
}

Collapse::Collapse (juce::Rectangle<int> panel, std::function<void()> fn) : frame (panel.toFloat()), done (std::move (fn)) { setInterceptsMouseClicks (false, false); setAccessible (false); wake(); }
juce::Rectangle<float> Collapse::outline (float at) const { const float e = ease (at); return frame.withSizeKeepingCentre (std::round (frame.getWidth() * (1 - 0.30f * e)), std::round (frame.getHeight() * (1 - 0.92f * e))); }
void Collapse::mark()
{
    for (float lag : { 0.0f, 0.22f }) if (t >= lag)
    {
        const auto r = outline (t - lag).expanded (3).getSmallestIntegerContainer();
        repaint (r.withHeight (8)); repaint (r.withTop (r.getBottom() - 8)); repaint (r.withWidth (8)); repaint (r.withLeft (r.getRight() - 8));
    }
}
void Collapse::paint (juce::Graphics& g)
{
    using namespace theme;
    seen = true;
    for (const auto& [lag, a] : { std::pair (0.0f, 0.9f), std::pair (0.22f, 0.4f) }) if (t >= lag && t < 1) { g.setColour ((hot == juce::Colours::white ? ice : volt).withAlpha (a * (1 - t))); g.drawRect (outline (t - lag), 1.5f); }
}
bool Collapse::step (float ms)
{
    mark(); if (seen) t += juce::jmin (ms, kLongest) / (kFold * 1.2f);
    mark();
    if (t < 1) return true;
    if (done) juce::MessageManager::callAsync (std::exchange (done, nullptr));
    return false;
}
} // namespace ht::motion
