#include "FxPage.h"

namespace ht
{
using namespace theme;

const FxSpec& fxSpec (int id)
{
    static const FxSpec specs[kNumFx] =
    {
        { "fx_dist_", "Distortion", { { "drive", "Drive" }, { "tone", "Tone" }, { "mix", "Mix" } }, { { "type", "" } } },
        { "fx_eq_",   "EQ", { { "lg", "Low" }, { "mg", "Mid" }, { "hg", "High" }, { "mix", "Mix" }, { "lf", "Low Hz" }, { "mf", "Mid Hz" }, { "hf", "High Hz" }, { "mq", "Mid Q" } }, {} },
        { "fx_flt_",  "Filter", { { "freq", "Freq" }, { "res", "Reso" }, { "mix", "Mix" } }, { { "type", "" } } },
        { "fx_cho_",  "Chorus", { { "rate", "Rate" }, { "depth", "Depth" }, { "fb", "Feedback" }, { "mix", "Mix" } }, {} },
        { "fx_fla_",  "Flanger", { { "rate", "Rate" }, { "depth", "Depth" }, { "fb", "Feedback" }, { "mix", "Mix" } }, {} },
        { "fx_pha_",  "Phaser", { { "rate", "Rate" }, { "depth", "Depth" }, { "fb", "Feedback" }, { "mix", "Mix" } }, {} },
        { "fx_dly_",  "Delay", { { "time", "Time" }, { "fb", "Feedback" }, { "tone", "Tone" }, { "mix", "Mix" } }, { { "div", "" }, { "sync", "Sync" }, { "pp", "Ping-pong" } } },
        { "fx_rev_",  "Reverb", { { "size", "Size" }, { "decay", "Decay" }, { "damp", "Damping" }, { "mix", "Mix" } }, {} },
        { "fx_cmp_",  "Compressor", { { "thr", "Threshold" }, { "ratio", "Ratio" }, { "gain", "Makeup" }, { "mix", "Mix" }, { "att", "Attack" }, { "rel", "Release" } }, {} },
        { "fx_wid_",  "Widener", { { "width", "Width" }, { "haas", "Haas" }, { "mix", "Mix" } }, {} },
    };
    return specs[id];
}

FxCard::FxCard (Ui& u, int fxId)
    : Ticking (u), id (fxId), ui (u), on (u, param ("on"), fxSpec (fxId).name),
      presets ("Presets", "Presets for this effect only.", [this] { showPresets(); })
{
    on.setTooltip ("Switch this effect on or off.");
    addAndMakeVisible (on);
    addAndMakeVisible (presets);
    for (const auto& [suffix, name] : fxSpec (id).extras)
    {
        if (juce::String (name).isEmpty()) controls.add (new Choice (u, param (suffix)));
        else controls.add (new Toggle (u, param (suffix), name));
        addAndMakeVisible (controls.getLast());
    }
    for (const auto& [suffix, name] : fxSpec (id).knobs) addAndMakeVisible (knobs.add (new Knob (u, param (suffix), name)));
}

void FxCard::resized()
{
    backdrop.invalidate();
    presets.setBounds (getWidth() - 62, 3, 58, 16);
    on.setBounds (30, 3, 104, 16);
    auto r = getLocalBounds().withTrimmedTop (23).reduced (6, 0).withTrimmedBottom (6);
    const bool compact = knobs.size() <= 4;                               // one row of knobs leaves room for a taller graph
    graph = r.removeFromTop (compact ? (controls.isEmpty() ? 176 : 150) : 128);
    r.removeFromTop (6);
    if (! controls.isEmpty())
    {
        auto row = r.removeFromTop (20);
        if (controls.size() == 1) controls[0]->setBounds (row.withWidth (110));
        else { controls[0]->setBounds (row.removeFromLeft (64)); row.removeFromLeft (4); controls[1]->setBounds (row.removeFromLeft (58)); controls[2]->setBounds (row); }
        r.removeFromTop (6);
    }
    deck = r;
    const int n = knobs.size(), perRow = n <= 4 ? n : 4, rows = (n + perRow - 1) / perRow;
    const int w = r.getWidth() / perRow, h = r.getHeight() / rows, size = juce::jmin (w - 4, h - 16, rows == 1 ? 58 : 48);
    for (int i = 0; i < n; ++i)
    {
        const int inRow = i / perRow == rows - 1 && n % perRow ? n % perRow : perRow, off = (r.getWidth() - inRow * w) / 2;
        knobs[i]->setBounds (juce::Rectangle<int> (r.getX() + off + (i % perRow) * w, r.getY() + (i / perRow) * h, w, h).withSizeKeepingCentre (w - 2, size + 13));
    }
}

void FxCard::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        window (b, getLocalBounds().toFloat().reduced (1), {}, 20, 134);
        titleSlot (b, { (float) getWidth() - 65, 4, 61, 15 });
        well (b, deck.toFloat().expanded (2, 1));
    });
    drawText (g, juce::String (position + 1).paddedLeft ('0', 2), { 13, 3, 16, 16 }, 10, val ("on") > 0.5f ? titleValue : titleOff, juce::Justification::centredLeft, true);
    g.setOpacity (1);
    paintGraph (g, graph.toFloat());
    if (const float lamp = lights.aim (0, val ("on") > 0.5f ? 1.0f : 0.0f, motion::kLampOn * 2, motion::kLampOff); lamp < 1) { g.setColour (veil.withMultipliedAlpha (1 - lamp)); g.fillRect (graph.toFloat().reduced (2)); }
}

void FxCard::tick()
{
    std::vector<float> now { val ("on") };
    for (auto* k : knobs) now.push_back (ui.proc.value (k->id));
    for (const auto& e : fxSpec (id).extras) now.push_back (val (e.first));
    const bool moving = val ("on") > 0.5f && (id == fxChorus || id == fxFlanger || id == fxPhaser || (id == fxComp && ui.proc.activeVoices() > 0));
    if (moving) phase += (id == fxComp ? 0.0f : val ("rate")) / 30.0f;
    if (now == last && ! moving) return;
    last = now;
    repaint (graph);
    const float a = now[0] > 0.5f ? 1.0f : 0.55f;
    if (std::abs (knobs.getLast()->getAlpha() - a) > 0.01f) { for (auto* k : knobs) motion::fade (*k, a); for (auto* c : controls) motion::fade (*c, a); }
    if (id == fxDelay) { const bool s = val ("sync") > 0.5f; controls[0]->setEnabled (s); motion::fade (*controls[0], s ? a : 0.35f); motion::fade (*knobs[0], s ? 0.35f : a); }
}

static float xForHz (juce::Rectangle<float> r, float hz) { return r.getX() + r.getWidth() * std::log (hz / 20) / std::log (1000.0f); }
static float hzForX (juce::Rectangle<float> r, float x)  { return 20 * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }

juce::Array<juce::Point<float>> FxCard::handles() const
{
    const auto r = graph.toFloat().reduced (4);
    auto y = [&r] (float db) { return r.getCentreY() - db / 20.0f * r.getHeight() * 0.5f; };
    using P = juce::Point<float>;
    if (id == fxEq) return { P (xForHz (r, val ("lf")), y (val ("lg"))), P (xForHz (r, val ("mf")), y (val ("mg"))), P (xForHz (r, val ("hf")), y (val ("hg"))) };
    if (id == fxFilter) return { P (xForHz (r, val ("freq")), r.getY() + r.getHeight() * (0.62f - 0.5f * val ("res"))) };
    return {};
}
void FxCard::moveHandle (int i, juce::Point<float> p)
{
    const auto r = graph.toFloat().reduced (4);
    auto set = [this] (const char* s, float v) { auto* q = ui.proc.apvts.getParameter (param (s)); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    if (id == fxFilter) { set ("freq", hzForX (r, p.x)); set ("res", (0.62f - (p.y - r.getY()) / r.getHeight()) * 2); return; }
    static const char* f[] = { "lf", "mf", "hf" }; static const char* gain[] = { "lg", "mg", "hg" };
    set (f[i], hzForX (r, p.x)); set (gain[i], (r.getCentreY() - p.y) * 40.0f / r.getHeight());
}

void FxCard::paintGraph (juce::Graphics& g, juce::Rectangle<float> full)
{
    lcd (g, full);
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (full.reduced (1.5f).toNearestInt());
    const auto r = full.reduced (4);
    const bool lit = val ("on") > 0.5f;
    const auto line = lit ? ice : ice.withAlpha (0.55f);
    auto plot = [&] (auto fn, juce::Colour c, bool fill)                 // fn: 0..1 across -> 0..1 up
    {
        juce::Path p;
        for (int i = 0; i <= 110; ++i)
        {
            const float t = (float) i / 110.0f, x = r.getX() + r.getWidth() * t, y = r.getBottom() - r.getHeight() * juce::jlimit (-0.1f, 1.1f, fn (t));
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        if (fill) { auto f = p; f.lineTo (r.getRight(), r.getBottom()); f.lineTo (r.getX(), r.getBottom()); f.closeSubPath(); {
            area (g, f, r, 4, c.getFloatAlpha());
        } }
        trace (g, p, c, 1.5f);
    };
    g.setColour (ice.withAlpha (0.09f));
    for (int i = 1; i < 6; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / 6, full.getY(), 0.7f, full.getHeight());
    g.fillRect (full.getX(), r.getCentreY(), full.getWidth(), 0.7f);

    switch (id)
    {
        case fxDist:
            plot ([] (float t) { return t; }, ice.withAlpha (0.2f), false);
            plot ([&] (float t) { return 0.5f + 0.4f * FxChain::shape ((int) val ("type"), val ("drive"), t * 2 - 1); }, line, false);
            break;
        case fxEq:
        {
            Biquad b[3]; const float sr = 48000;
            b[0].shelf (val ("lf"), val ("lg"), sr, false); b[1].peak (val ("mf"), val ("mq"), val ("mg"), sr); b[2].shelf (val ("hf"), val ("hg"), sr, true);
            plot ([&] (float t) { const float hz = 20 * std::pow (1000.0f, t); float m = 1; for (auto& q : b) m *= q.magnitude (hz, sr); return 0.5f + juce::Decibels::gainToDecibels (m) / 40.0f; }, line, true);
            break;
        }
        case fxFilter:
            plot ([&] (float t) { return 0.62f + juce::Decibels::gainToDecibels (filterMagnitude (val ("type") > 0.5f ? 3 : 1, val ("freq"), val ("res"), 20 * std::pow (1000.0f, t)), -80.0f) / 60.0f; }, line, true);
            break;
        case fxChorus:
            for (int v = 0; v < 3; ++v)
                plot ([&] (float t) { return 0.28f + 0.22f * (float) v + 0.2f * val ("depth") * std::sin (juce::MathConstants<float>::twoPi * (t * 1.5f + phase + (float) v / 3)); }, line.withMultipliedAlpha (1.0f - 0.25f * (float) v), false);
            break;
        case fxFlanger:
        {
            const float s = 0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * phase), d = 1.5f + 9 * val ("depth") * s * s, fb = val ("fb");
            plot ([&] (float t) { const float c = std::cos (juce::MathConstants<float>::twoPi * t * d); return 0.12f + 0.7f * std::sqrt ((1 + c) * 0.5f) / (1 + fb * 0.6f * (1 - c)); }, line, true);
            break;
        }
        case fxPhaser:
        {
            const float c = 0.5f + 0.28f * val ("depth") * std::sin (juce::MathConstants<float>::twoPi * phase), sharp = 60 + 140 * val ("fb");
            plot ([&] (float t) { float y = 0.78f; for (float o : { -0.17f, 0.0f, 0.17f }) y *= 1 - 0.95f * std::exp (-sharp * 4 * (t - c - o) * (t - c - o)); return y; }, line, true);
            break;
        }
        case fxDelay:
        {
            const float ms = val ("sync") > 0.5f ? (float) (choices::divisionBeats ((int) val ("div")) * 60000 / ui.proc.hostBpm()) : val ("time");
            const float gap = juce::jlimit (0.035f, 0.5f, ms / 2600.0f); float level = 0.86f;
            for (int i = 0; i < 40 && (float) i * gap < 1; ++i, level *= i == 1 ? 0.8f : val ("fb"))
            {
                const bool pp = val ("pp") > 0.5f, up = ! pp || i % 2 == 0;
                const float h = level * r.getHeight() * (pp ? 0.48f : 0.96f);
                g.setColour (i == 0 ? volt.withMultipliedAlpha (lit ? 1.0f : 0.5f) : line);
                g.fillRect (r.getX() + 3 + (float) i * gap * (r.getWidth() - 6), pp ? (up ? r.getCentreY() - h : r.getCentreY()) : r.getBottom() - h, 3.0f, h);
            }
            drawText (g, juce::String (juce::roundToInt (ms)) + " ms", r, 12, ice.withAlpha (0.8f), juce::Justification::topRight);
            break;
        }
        case fxReverb:
        {
            juce::Random rng (5);
            const float decay = val ("decay"), pre = 0.02f + 0.08f * val ("size");
            for (float x = pre; x < 1; x += 0.013f)
            {
                const float e = std::pow (10.0f, -3.0f * (x - pre) * 5.0f / decay) * (0.55f + 0.45f * rng.nextFloat()), h = e * r.getHeight() * 0.92f;
                g.setColour (line.withMultipliedAlpha ((0.35f + 0.65f * e) * (1.0f - 0.5f * val ("damp") * x)));
                g.fillRect (r.getX() + x * r.getWidth(), r.getCentreY() - h * 0.5f, 1.7f, h);
            }
            g.setColour (volt.withMultipliedAlpha (lit ? 1.0f : 0.5f)); g.fillRect (r.getX() + 2, r.getY() + 3, 3.0f, r.getHeight() - 6);
            break;
        }
        case fxComp:
        {
            const float thr = val ("thr"), slope = 1 / val ("ratio");
            plot ([] (float t) { return t; }, ice.withAlpha (0.2f), false);
            plot ([&] (float t) { const float in = -54 + 60 * t, out = in < thr ? in : thr + (in - thr) * slope; return (out + 54) / 60; }, line, false);
            const float gr = juce::jlimit (0.0f, 1.0f, ui.proc.gainReduction() / 24.0f);
            g.setColour (gutter); g.fillRect (r.getRight() - 9, r.getY(), 7.0f, r.getHeight());
            g.setColour (volt); g.fillRect (r.getRight() - 9, r.getY(), 7.0f, r.getHeight() * gr);
            break;
        }
        case fxWiden:
        {
            const juce::Point<float> c (r.getCentreX(), r.getBottom() - 4);
            const float R = juce::jmin (r.getHeight() - 8, r.getWidth() * 0.43f);
            for (float q : { 0.33f, 0.66f, 1.0f }) { juce::Path a; a.addCentredArc (c.x, c.y, R * q * 1.15f, R * q, 0, -1.5f, 1.5f, true); g.setColour (ice.withAlpha (0.13f)); g.strokePath (a, juce::PathStrokeType (0.8f)); }
            const float half = 0.05f + 0.68f * val ("width");
            juce::Path wedge; wedge.addPieSegment (c.x - R * 1.15f, c.y - R, R * 2.3f, R * 2, -half, half, 0);
            g.setColour (cobalt.withMultipliedAlpha (lit ? 0.6f : 0.3f)); g.fillPath (wedge); g.setColour (line); g.strokePath (wedge, juce::PathStrokeType (1.4f));
            break;
        }
        default: break;
    }
    int i = 0;
    for (const auto& h : handles())
    {
        const juce::Rectangle<float> box (std::round (h.x) - 5, std::round (h.y) - 5, 10, 10);
        g.setColour (hot.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white); g.fillRect (box); g.setColour (++i == grabbed ? hot : ice); g.drawRect (box.reduced (1), 2.0f);
    }
    glass (g, full);
}

void FxCard::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (e.y < 22 ? juce::MouseCursor::DraggingHandCursor : (graph.contains (e.getPosition()) && ! handles().isEmpty()) ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
}
void FxCard::mouseDown (const juce::MouseEvent& e)
{
    grabbed = -1;
    if (graph.contains (e.getPosition()))
    {
        float best = 1.0e9f; int i = 0;
        for (const auto& h : handles()) { ++i; if (const float d = h.getDistanceFrom (e.position); d < best) { best = d; grabbed = i; } }
        if (grabbed > 0) { ui.proc.beginEdit(); moveHandle (grabbed - 1, e.position); }
        return;
    }
    if (e.y < 22) { grabbed = 0; toFront (false); dragger.startDraggingComponent (this, e); }
}
void FxCard::mouseDrag (const juce::MouseEvent& e)
{
    if (grabbed > 0) moveHandle (grabbed - 1, e.position);
    else if (grabbed == 0) { dragger.dragComponent (this, e, nullptr); if (onDrag) onDrag (*this, false); }
}
void FxCard::mouseUp (const juce::MouseEvent&)
{
    if (grabbed == 0 && onDrag) onDrag (*this, true);
    grabbed = -1; repaint (graph);
}

void FxCard::showPresets()
{
    const juce::String unit = fxSpec (id).prefix;
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (fxSpec (id).name) + " presets");
    for (const auto& p : ui.bank.list (Kind::FxUnit, unit))
        m.addItem (p.name + (p.isFactory() ? "" : "  (user)"), [this, p, unit] { ui.bank.load (Kind::FxUnit, p, unit); ui.proc.setValue (unit + "on", 1); });
    m.addSeparator();
    m.addItem ("Reset to default", [this, unit] { ui.proc.initialise (Kind::FxUnit, unit); });
    m.addItem ("Save, rename or delete", [this, unit] { ui.openBrowser (Kind::FxUnit, unit); });
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets));
}

// -------------------------------------------------------------------- Page
FxPage::FxPage (Ui& u)
    : Ticking (u), ui (u),
      presets ("Chain presets", "Save and load the whole effects chain, including its order.", [this] { ui.openBrowser (Kind::FxChainKind, {}); }),
      randomise ("Randomise", "Switch on a random set of effects with new settings.", [this] { ui.proc.randomise (Kind::FxChainKind); }),
      reset ("Reset", "Switch every effect off and restore the default order.", [this] { ui.proc.initialise (Kind::FxChainKind); }),
      bypass ("Switch all off", "Keep the settings but switch every effect off.", [this]
      {
          ui.proc.beginEdit();
          for (int i = 0; i < kNumFx; ++i) ui.proc.setValue (juce::String (fxSpec (i).prefix) + "on", 0);
      }),
      order (u.proc.getFxOrder())
{
    for (auto* b : { &presets, &randomise, &reset, &bypass }) addAndMakeVisible (b);
    for (int i = 0; i < kNumFx; ++i)
    {
        auto* c = cards.add (new FxCard (u, i));
        addAndMakeVisible (c);
        c->onDrag = [this] (FxCard& card, bool finished)
        {
            dragging = finished ? nullptr : &card;
            int best = 0; float d = 1.0e9f;
            for (int k = 0; k < kNumFx; ++k) if (const float q = cell (k).getCentre().toFloat().getDistanceFrom (card.getBounds().getCentre().toFloat()); q < d) { d = q; best = k; }
            auto next = order;
            const auto from = std::find (next.begin(), next.end(), card.id) - next.begin();
            if (from != best)
            {
                if (from < best) std::rotate (next.begin() + from, next.begin() + from + 1, next.begin() + best + 1);
                else             std::rotate (next.begin() + best, next.begin() + from, next.begin() + from + 1);
                if (d < 110 || finished) { ui.proc.beginEdit(); order = next; ui.proc.setFxOrder (order); }
            }
            layoutCards (true);
        };
    }
}
juce::Rectangle<int> FxPage::cell (int i) const { return { 3 + (i % 5) * 247, 38 + (i / 5) * 311, 246, 309 }; }

void FxPage::layoutCards (bool animate)
{
    for (int i = 0; i < kNumFx; ++i)
    {
        auto* c = cards[order[(size_t) i]];
        if (c->position != i) { c->position = i; c->repaint(); }
        if (c == dragging) continue;
        if (animate) juce::Desktop::getInstance().getAnimator().animateComponent (c, cell (i), 1.0f, 160, false, 1, 0);
        else c->setBounds (cell (i));
    }
}
void FxPage::resized()
{
    backdrop.invalidate();
    presets.setBounds (12, 9, 106, 21); randomise.setBounds (120, 9, 88, 21); bypass.setBounds (210, 9, 108, 21); reset.setBounds (320, 9, 58, 21);
    layoutCards (false);
}
void FxPage::tick() { if (dragging == nullptr && ui.proc.getFxOrder() != order) { order = ui.proc.getFxOrder(); layoutCards (isShowing()); } }

void FxPage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        const juce::Rectangle<float> bar (4, 4, 1232, 31);
        plate (b, bar);
        well (b, { 9, 7, 372, 25 });
        const juce::Rectangle<float> pane (386, 7, 846, 25);
        drawPane (b, Pane::fxBar, pane);
        bevel (b, pane, false);
        drawText (b, "Signal runs in number order. Drag a window by its title bar to move it.", pane.reduced (10, 0), 10, chrome, juce::Justification::centredRight, true);
        for (int i = 0; i < kNumFx; ++i)
        {
            const auto r = cell (i).toFloat().reduced (1);
            drawPane (b, Pane::fxCell, r, i);        // seen while a window is moving
            bevel (b, r, false, 2);
        }
    });
}
} // namespace ht
