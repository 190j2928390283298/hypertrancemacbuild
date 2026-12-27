#include "FxPage.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

FxCard::FxCard (Ui& u, int index)
    : Ticking (u), unit (index), ui (u), bandsPage ("Bands", "Show the controls of the three bands, or go back to the main ones.", [this] { showBands = ! showBands; rebuild(); }), on (u, u.proc.fxOnId (index), {}), effect (u),
      presets ("Presets", "Presets for this effect, and copy, paste and clear.", [this] { showPresets(); })
{
    for (juce::Component* c : { (juce::Component*) &on, (juce::Component*) &effect, (juce::Component*) &presets }) addAndMakeVisible (c);
    static constexpr int menuOrder[] = { fxDist, fxComp, fxEq, fxFilter, fxPhaser, fxFlanger, fxChorus, fxWiden, fxDelay, fxReverb };
    for (int k : menuOrder) effect.addItem (fxType (k).name, k + 1);
    effect.addSeparator(); effect.addItem ("Empty", fxEmpty + 1);
    effect.setTooltip ("The effect in this unit. Any unit can hold any effect, more than once if you like. Settings are remembered when you change back.");
    effect.setTitle ("Effect in unit " + unitName (unit));
    effect.onChange = [this] { if (const int next = effect.getSelectedId() - 1; next >= 0 && next != ui.proc.fxIn (unit)) { ui.proc.setFx (unit, next); tick(); } };
    on.onClick = [this] { showName(); };                   // shown at once, not at the next look. Nothing may be rebuilt here: the switch's own connection is in use
    rebuild();
}

void FxCard::rebuild()
{
    id = ui.proc.fxIn (unit); variant = variantNow(); const int dist = id == fxDist ? variant : -1;
    effect.setSelectedId (id + 1, juce::dontSendNotification);
    knobs.clear(); controls.clear(); distMenu = nullptr; division = nullptr; time = nullptr; last.clear(); grabbed = -1;
    on.setVisible (id != fxEmpty);
    on.attach (ui, ui.proc.fxOnId (unit)); on.setTooltip ("Switch this effect on or off.");
    const auto& t = fxType (id);
    auto knob = [&] (int c, const char* label) { auto* k = knobs.add (new Knob (ui, ui.proc.fxId (unit, c), label)); k->beFx (unit, c); addAndMakeVisible (k); return k; };
    auto menu = [&] (int c) -> Choice* { auto* b = id == unit ? new Choice (ui, ui.proc.fxId (unit, c)) : new Choice (ui, ui.proc.fxId (unit, c), t.controls[(size_t) c].items); controls.add (b); addAndMakeVisible (b); b->setTooltip (helpFor (juce::String (t.prefix) + t.controls[(size_t) c].id)); return b; };
    if (id == fxDist)
    {
        const auto& info = distInfo (dist);
        controls.add (distMenu = new MenuBox (ui)); addAndMakeVisible (distMenu);
        const char* groups[] = { "Clipping", "Analog", "Shaping", "Rectify", "Digital", "Heavy" };
        for (int g = 0; g < 6; ++g)
        {
            if (g == 3) distMenu->getRootMenu()->addColumnBreak();
            distMenu->addSectionHeading (groups[g]);
            for (int k = 0; k < kNumDist; ++k) if (juce::String (distInfo (k).group) == groups[g]) distMenu->addItem (distInfo (k).name, k + 1);
        }
        distMenu->setSelectedId (dist + 1, juce::dontSendNotification);
        distMenu->setTooltip (info.help); distMenu->setTitle ("Distortion type");
        distMenu->onChange = [this] { if (const int k = distMenu->getSelectedId() - 1; k >= 0 && k != (int) val ("type")) ui.proc.setDistortionType (unit, k); };
        if (dist != dtCrush && dist != dtRate) menu (Distortion::os);
        knob (Distortion::drive, "Drive");
        for (int i = 0; i < 3; ++i) if (info.extra[i] != nullptr) knob (Distortion::x1 + i, info.extra[i]);
        if (info.bias) knob (Distortion::bias, "Bias");
        if (info.threshold) knob (Distortion::thr, "Threshold");
        knob (Distortion::tone, "Tone"); knob (Distortion::out, "Output"); knob (Distortion::mix, "Mix");
    }
    else
    {
        static const std::map<int, std::vector<const char*>> order { { fxEq, { "lg", "mg", "hg", "mix", "lf", "mf", "hf", "mq" } }, { fxFilter, { "freq", "res", "mix" } }, { fxDelay, { "time", "fb", "tone", "mix" } }, { fxComp, { "thr", "ratio", "gain", "mix", "att", "rel" } } };
        std::vector<const char*> shown; if (const auto o = order.find (id); o != order.end()) shown = o->second;
        if (id == fxComp)
        {
            controls.add (distMenu = new MenuBox (ui)); addAndMakeVisible (distMenu); distMenu->setTitle ("Compressor mode"); int k = 0;
            for (const auto& name : t.controls[(size_t) t.find ("mode")].items) distMenu->addItem (name, ++k);
            distMenu->setSelectedId (variant + 1, juce::dontSendNotification); distMenu->setTooltip (helpFor ("fx_cmp_mode"));
            distMenu->onChange = [this] { if (const int m = distMenu->getSelectedId() - 1; m >= 0 && m != (int) val ("mode")) ui.proc.setCompressorMode (unit, m); };
            if (variant != cmClassic)
            {
                if (showBands) shown = { "la", "ma", "ha", "lx", "lg", "mg", "hg", "hx" };
                else if (variant == cmOtt) shown = { "depth", "up", "down", "mix", "att", "rel", "out" }; else shown = { "thr", "ratio", "up", "down", "att", "rel", "out", "mix" };
            }
        }
        if (id == fxDelay) division = menu (t.find ("div")); else if (id == fxFilter) menu (t.find ("type"));
        if (id == fxDelay) for (auto* s : { "sync", "pp" }) { auto* b = new Toggle (ui, ui.proc.fxId (unit, t.find (s)), t.controls[(size_t) t.find (s)].label); b->setTooltip (helpFor (juce::String (t.prefix) + s)); controls.add (b); addAndMakeVisible (b); }
        if (! shown.empty()) for (auto* s : shown) { auto* k = knob (t.find (s), t.controls[(size_t) t.find (s)].label); if (id == fxDelay && time == nullptr) time = k; }
        else for (int c = 0; c < (int) t.controls.size(); ++c) knob (c, t.controls[(size_t) c].label);
    }
    bandsPage.setButtonText (showBands ? "Main" : "Bands"); if (id == fxComp && variant != cmClassic) addAndMakeVisible (bandsPage); else removeChildComponent (&bandsPage);
    if (getWidth() > 0) resized();
    repaint();
}

void FxCard::resized()
{
    backdrop.invalidate();
    presets.setBounds (getWidth() - 62, 3, 58, 16);
    on.setBounds (29, 3, 18, 16); effect.setBounds (id == fxEmpty ? 30 : 48, 3, id == fxEmpty ? 150 : 132, 16);
    auto r = getLocalBounds().withTrimmedTop (22).reduced (6, 0).withTrimmedBottom (5);
    const bool compact = knobs.size() <= 4;                               // one row of knobs leaves room for a taller graph
    graph = r.removeFromTop (id == fxEmpty ? r.getHeight() : r.getHeight() - (compact ? 68 : 113) - (controls.isEmpty() ? 4 : 27));
    r.removeFromTop (4);
    if (! controls.isEmpty())
    {
        auto row = r.removeFromTop (19); if (bandsPage.getParentComponent() == this) bandsPage.setBounds (row.removeFromRight (62));
        if (controls.size() == 1) controls[0]->setBounds (row.withWidth (110));
        else if (controls.size() == 2) { controls[1]->setBounds (row.removeFromRight (52)); controls[0]->setBounds (row.withTrimmedRight (4).withWidth (124)); }
        else { controls[0]->setBounds (row.removeFromLeft (64)); row.removeFromLeft (4); controls[1]->setBounds (row.removeFromLeft (58)); controls[2]->setBounds (row); }
        r.removeFromTop (4);
    }
    deck = r;
    const int n = knobs.size(); if (n == 0) return;
    const int perRow = n <= 4 ? n : 4, rows = (n + perRow - 1) / perRow;
    const int w = r.getWidth() / perRow, h = r.getHeight() / rows, size = juce::jmin (w - 4, h - 14, rows == 1 ? 52 : 43);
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
        titleSlot (b, { 27, 4, 155, 15 });
        titleSlot (b, { (float) getWidth() - 65, 4, 61, 15 });
        if (id != fxEmpty) well (b, deck.toFloat().expanded (2, 1));
    });
    // Off looks as it does for an oscillator: the title goes dark, and the number and the name with it
    const float lamp = lights.aim (0, lit() ? 1.0f : 0.0f, motion::kLampOn * 2, motion::kLampOff);
    if (id != fxEmpty) skin().asleep (g, getLocalBounds().toFloat().reduced (1), 1 - lamp, 20, 0.30f);
    if (lit()) { const juce::Rectangle<float> tag (9, 4, 18, 14); g.setColour (volt); g.fillRect (tag); g.setColour (ice); g.fillRect (tag.withHeight (1)); }
    drawText (g, juce::String (position + 1).paddedLeft ('0', 2), { 9, 3, 18, 16 }, 10, lit() ? juce::Colours::white : juce::Colour (0xff56627c), juce::Justification::centred, true);
    g.setOpacity (1);
    paintGraph (g, graph.toFloat());
    if (id == fxEmpty) return;
    if (lamp < 1) { g.setColour (veil.withMultipliedAlpha (1 - lamp)); g.fillRect (graph.toFloat().reduced (2)); }
}

void FxCard::showName()
{
    if (const int s = lit() ? 1 : 0; s != named) { named = s; effect.setColour (juce::ComboBox::textColourId, s ? juce::Colours::white : juce::Colour (0xff66728a)); repaint(); }
}
void FxCard::tick()
{
    if (const int now = ui.proc.fxIn (unit); now != id || variantNow() != variant) rebuild();
    showName();
    if (id == fxEmpty) return;
    std::vector<float> now { lit() ? 1.0f : 0.0f };
    for (int c = 0; c < (int) fxType (id).controls.size(); ++c) now.push_back (ui.proc.fxValue (unit, c));
    if (id == fxDelay) now.push_back ((float) ui.proc.hostBpm());
    const bool moving = lit() && (id == fxChorus || id == fxFlanger || id == fxPhaser || (id == fxComp && ui.proc.activeVoices() > 0));
    if (moving) phase += (id == fxComp ? 0.0f : val ("rate")) / 30.0f;
    if (id == fxComp && variant != cmClassic) for (int b = 0; b < 3; ++b) { const float v = lit() ? ui.proc.bandGain (unit, b) : 0.0f; meters[b] += (v - meters[b]) * 0.5f; if (std::abs (v - meters[b]) < 0.05f) meters[b] = v; now.push_back (meters[b]); }
    if (now == last && ! moving) return;
    last = now;
    repaint (graph);
    if (knobs.isEmpty()) return;
    const float a = now[0] > 0.5f ? 1.0f : 0.55f;
    if (std::abs (knobs.getLast()->getAlpha() - a) > 0.01f) { for (auto* k : knobs) motion::fade (*k, a); for (auto* c : controls) motion::fade (*c, a); }
    if (id == fxDelay) { const bool s = val ("sync") > 0.5f; division->setEnabled (s); motion::fade (*division, s ? a : 0.35f); motion::fade (*time, s ? 0.35f : a); }
}

static float xForHz (juce::Rectangle<float> r, float hz) { return r.getX() + r.getWidth() * std::log (hz / 20) / std::log (1000.0f); }
static float hzForX (juce::Rectangle<float> r, float x)  { return 20 * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }

juce::Array<juce::Point<float>> FxCard::handles() const
{
    const auto r = graph.toFloat().reduced (4);
    auto y = [&r] (float db) { return r.getCentreY() - db / 20.0f * r.getHeight() * 0.5f; };
    using P = juce::Point<float>;
    if (id == fxEq) return { P (xForHz (r, val ("lf")), y (val ("lg"))), P (xForHz (r, val ("mf")), y (val ("mg"))), P (xForHz (r, val ("hf")), y (val ("hg"))) };
    if (id == fxComp && variant != cmClassic) return { P (xForHz (r, val ("lx")), r.getBottom() - 8), P (xForHz (r, val ("hx")), r.getBottom() - 8) };
    if (id == fxFilter) return { P (xForHz (r, val ("freq")), r.getY() + r.getHeight() * (0.62f - 0.5f * val ("res"))) };
    return {};
}
void FxCard::moveHandle (int i, juce::Point<float> p)
{
    const auto r = graph.toFloat().reduced (4);
    auto set = [this] (const char* s, float v) { const int c = fxType (id).find (s); const auto& q = fxType (id).controls[(size_t) c]; ui.proc.setFxValue (unit, c, juce::jlimit (q.min, q.max, v)); };
    if (id == fxComp) { set (i == 0 ? "lx" : "hx", hzForX (r, p.x)); return; }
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
    if (id == fxEmpty)
    {
        drawText (g, "Empty", full.withTrimmedBottom (24), 20, mute, juce::Justification::centred, true);
        drawText (g, "Choose an effect above.", full.withTrimmedTop (24), 10, faint, juce::Justification::centred);
        glass (g, full); return;
    }
    const bool lit = this->lit();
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
        {
            float c[kFxControls]; for (int k = 0; k < (int) fxType (fxDist).controls.size(); ++k) c[k] = ui.proc.fxValue (unit, k);
            const int type = (int) c[Distortion::type_]; const float out = 0.4f;
            if (type != dtRate) plot ([] (float t) { return t; }, ice.withAlpha (0.2f), false);
            else plot ([] (float t) { return 0.5f + 0.32f * std::sin (juce::MathConstants<float>::twoPi * t * 1.5f); }, ice.withAlpha (0.25f), false);
            float top = 1; for (int k = 0; k <= 40; ++k) for (int part = 0; part < (type == dtMultiband ? 3 : 1); ++part) top = juce::jmax (top, std::abs (Distortion::curve (type, c, (float) k / 20 - 1, part)));
            if (type == dtMultiband) { plot ([&] (float t) { return 0.5f + out * Distortion::curve (type, c, t * 2 - 1, 0) / top; }, violet.withMultipliedAlpha (lit ? 1.0f : 0.5f), false); plot ([&] (float t) { return 0.5f + out * Distortion::curve (type, c, t * 2 - 1, 2) / top; }, volt.withMultipliedAlpha (lit ? 1.0f : 0.5f), false); }
            plot ([&] (float t) { return 0.5f + out * Distortion::curve (type, c, t * 2 - 1, 1) / top; }, line, false);
            if (type == dtMultiband) { float x = r.getX(); for (const auto& [name, col] : { std::pair ("Low", violet), std::pair ("Mid", ice), std::pair ("High", volt) }) { drawText (g, name, { x, r.getBottom() - 12, 30, 12 }, 10, col, juce::Justification::centredLeft); x += 30; } }
            break;
        }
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
            if (std::abs (val ("lg")) + std::abs (val ("mg")) + std::abs (val ("hg")) > 0.05f)                 // its EQ, over the tail
            {
                Biquad b[3]; const float sr = 48000; b[0].shelf (250, val ("lg"), sr, false); b[1].peak (1000, 0.55f, val ("mg"), sr); b[2].shelf (4000, val ("hg"), sr, true);
                plot ([&] (float t) { const float hz = 20 * std::pow (1000.0f, t); float m = 1; for (auto& q : b) m *= q.magnitude (hz, sr); return 0.5f + juce::Decibels::gainToDecibels (m) / 40.0f; }, hot.withAlpha (lit ? 0.9f : 0.4f), false);
            }
            break;
        }
        case fxComp:
        {
            if (variant != cmClassic)
            {
                // Each band as wide as the part of the spectrum it has: how far it is being pulled down or lifted right now
                const float edge[4] = { r.getX(), xForHz (r, val ("lx")), xForHz (r, val ("hx")), r.getRight() }; const char* names[] = { "Low", "Mid", "High" }; const juce::Colour tint[] = { violet, ice, volt };
                for (int b = 0; b < 3; ++b)
                {
                    const auto box = juce::Rectangle<float>::leftTopRightBottom (edge[b] + 1, r.getY(), edge[b + 1] - 1, r.getBottom()); const float h = juce::jlimit (-1.0f, 1.0f, meters[b] / 24) * r.getHeight() * 0.5f, mid = r.getCentreY(); const auto c = tint[b].withMultipliedAlpha (lit ? 1.0f : 0.5f);
                    g.setColour (c.withMultipliedAlpha (0.10f)); g.fillRect (box); g.setColour (c.withMultipliedAlpha (0.65f)); g.fillRect (box.withY (h > 0 ? mid - h : mid).withHeight (std::abs (h))); g.setColour (c); g.fillRect (box.withY (mid - h - 0.5f).withHeight (1.5f));
                    if (b > 0) { g.setColour (hot.withAlpha (0.55f)); g.fillRect (edge[b], r.getY(), 1.0f, r.getHeight()); }
                    drawText (g, names[b], box.withHeight (12).translated (0, b == 0 ? 0.0f : 0.0f), 10, c, juce::Justification::centred, true);
                }
                break;
            }
            const float thr = val ("thr"), slope = 1 / val ("ratio");
            plot ([] (float t) { return t; }, ice.withAlpha (0.2f), false);
            plot ([&] (float t) { const float in = -54 + 60 * t, out = in < thr ? in : thr + (in - thr) * slope; return (out + 54) / 60; }, line, false);
            const float gr = juce::jlimit (0.0f, 1.0f, ui.proc.gainReduction (unit) / 24.0f);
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
    drawText (g, unitName (unit), r, 10, faint, juce::Justification::topLeft, true);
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
    static struct { int id = -1; std::array<float, kFxControls> values {}; } copied;         // shared by all windows
    juce::PopupMenu m;
    if (id != fxEmpty)
    {
        const auto where = ui.proc.fxPresetUnit (unit);
        m.addSectionHeader (juce::String (fxType (id).name) + " presets");
        for (const auto& p : ui.bank.list (Kind::FxUnit, where))
            m.addItem (p.name + (p.isFactory() ? "" : "  (user)"), [this, p, where] { ui.bank.load (Kind::FxUnit, p, where); ui.proc.setValue (ui.proc.fxOnId (unit), 1); });
        m.addSeparator();
        m.addItem ("Reset to default", [this, where] { ui.proc.initialise (Kind::FxUnit, where); });
        m.addItem ("Save, rename or delete", [this, where] { ui.openBrowser (Kind::FxUnit, where); });
        m.addSeparator();
        m.addItem ("Copy this effect", [this] { copied.id = id; for (int c = 0; c < (int) fxType (id).controls.size(); ++c) copied.values[(size_t) c] = ui.proc.fxValue (unit, c); });
    }
    m.addItem (copied.id < 0 ? juce::String ("Paste effect") : "Paste " + juce::String (fxType (copied.id).name), copied.id >= 0, false, [this]
    {
        ui.proc.beginEdit(); ui.proc.setFx (unit, copied.id);
        for (int c = 0; c < (int) fxType (copied.id).controls.size(); ++c) ui.proc.setFxValue (unit, c, copied.values[(size_t) c]);
        ui.proc.setValue (ui.proc.fxOnId (unit), 1); rebuild();
    });
    if (id != fxEmpty) m.addItem ("Clear this unit", [this] { ui.proc.setFx (unit, fxEmpty); tick(); });
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets));
}

// -------------------------------------------------------------------- Page
FxPage::FxPage (Ui& u)
    : Ticking (u), ui (u),
      presets ("Chain presets", "Save and load the whole effects chain, including its order.", [this] { ui.openBrowser (Kind::FxChainKind, {}); }),
      randomise ("Randomize", "Switch on a random set of effects with new settings.", [this] { ui.proc.randomise (Kind::FxChainKind); }),
      reset ("Reset", "Put the original ten effects back in their original order, all switched off.", [this] { ui.proc.initialise (Kind::FxChainKind); }),
      bypass ("Switch all off", "Keep the settings but switch every effect off.", [this]
      {
          ui.proc.beginEdit();
          for (int i = 0; i < kNumFx; ++i) if (ui.proc.fxIn (i) != fxEmpty) ui.proc.setValue (ui.proc.fxOnId (i), 0);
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
            const auto from = std::find (next.begin(), next.end(), card.unit) - next.begin();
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
juce::Rectangle<int> FxPage::cell (int i) const { return { 3 + (i % 5) * 247, 27 + (i / 5) * 219, 246, 218 }; }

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
    presets.setBounds (12, 6, 106, 17); randomise.setBounds (120, 6, 88, 17); bypass.setBounds (210, 6, 108, 17); reset.setBounds (320, 6, 58, 17);
    layoutCards (false);
}
void FxPage::tick() { if (dragging == nullptr && ui.proc.getFxOrder() != order) { order = ui.proc.getFxOrder(); layoutCards (isShowing()); } }

void FxPage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b)
    {
        page (b, getLocalBounds().toFloat());
        const juce::Rectangle<float> bar (4, 3, 1232, 23);
        plate (b, bar);
        well (b, { 9, 5, 372, 19 });
        const juce::Rectangle<float> pane (386, 5, 846, 19);
        drawPane (b, Pane::fxBar, pane);
        bevel (b, pane, false);
        drawText (b, "Signal runs in number order. Drag a title bar to move a window. Drag an LFO, envelope or macro label onto any knob.", pane.reduced (10, 0), 10, chrome, juce::Justification::centredRight, true);
        for (int i = 0; i < kNumFx; ++i)
        {
            const auto r = cell (i).toFloat().reduced (1);
            drawPane (b, Pane::fxCell, r, i);        // seen while a window is moving
            bevel (b, r, false, 2);
        }
    });
}
} // namespace ht
