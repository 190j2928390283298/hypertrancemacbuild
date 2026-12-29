#include "OscPage.h"
#include "Skin.h"
#include "../Routing.h"

namespace ht
{
using namespace theme;
namespace
{
    // Layout constants, in the 1240 x 660 page space.
    constexpr float kHubX = 620, kHubY = 176;
    constexpr int kRouterY = 338, kModY = 468 - ModDeck::kTop;       // the second on the deck
    juce::Rectangle<float> envArea (int i) { const float x[] = { 460, 696, 932 }, w[] = { 232, 232, 304 }; return { x[i], (float) kModY, w[i], 188 }; }
    const char* const kRoles[] = { "Env 1 // Volume", "Env 2 // Filter", "Env 3 // Free" };
    const juce::Rectangle<float> bayArea (int i) { return { 4, 4.0f + (float) i * 167, 444, 163 }; }
}

OscPage::OscPage (Ui& u) : Ticking (u), ui (u)
{
    static const char* ids[12]   = { "pos", "level", "oct", "semi", "fine", "pan", "uni", "detune", "spread", "blend", "phase", "rand" };
    static const char* names[12] = { "Position", "Level", "Octave", "Semi", "Fine", "Pan", "Unison", "Detune", "Spread", "Blend", "Phase", "Random" };
    for (int i = 0; i < 2; ++i)
    {
        const auto k = "o" + juce::String (i + 1) + "_";
        auto& b = bay[i];
        b.display = make<TableDisplay> (u, i);
        b.on = make<Toggle> (u, k + "on", "Oscillator " + juce::String (i + 1)); b.on->getProperties().set ("power", true);
        b.way = make<RouteSwitch> (u, k + "out", "Oscillator " + juce::String (i + 1), false);
        b.table = make<Choice> (u, k + "table");
        b.edit = make<Action> ("Edit", "Draw, import and export wavetables.", [this, i] { ui.openTableEditor (i); });
        for (int n = 0; n < 12; ++n) b.knobs[n] = make<Knob> (u, k + ids[n], names[n]);

        const auto f = "f" + juce::String (i + 1) + "_";
        filt[i] = { make<Toggle> (u, f + "on", juce::String (i + 1)), make<Choice> (u, f + "type"),
                    make<Knob> (u, f + "cutoff", "Cutoff"), make<Knob> (u, f + "res", "Reso"), make<Knob> (u, f + "drive", "Drive"),
                    make<Knob> (u, f + "env", "Env 2"), make<Knob> (u, f + "key", "Key") };
    }
    for (auto& f : filt) f.on->getProperties().set ("inWell", true);          // these two sit on the dark centre of the hub
    response = make<FilterScreen> (u);
    routing = make<Segments> (u, "routing", juce::StringArray { "Serial", "Parallel" });

    fm = make<Knob> (u, "fm", "FM");          ring = make<Knob> (u, "ring", "Ring");
    sub = make<Knob> (u, "sub_level", "Sub");     noise = make<Knob> (u, "noise_level", "Noise");
    colour = make<Knob> (u, "noise_colour", "Color"); analog = make<Knob> (u, "analog", "Drift");
    sync = make<Toggle> (u, "sync", "Sync");
    subWay = make<RouteSwitch> (u, "sub_out", "The sub oscillator", true); noiseWay = make<RouteSwitch> (u, "noise_out", "The noise", true);
    subOct = make<Choice> (u, "sub_oct");         subWave = make<Choice> (u, "sub_wave");
    mode = make<Segments> (u, "voice_mode", juce::StringArray { "Poly", "Mono", "Legato" }, false, 1);
    poly = make<Knob> (u, "polyphony", "Voices"); glide = make<Knob> (u, "glide", "Glide");
    bend = make<Knob> (u, "bend", "Bend");        vel = make<Knob> (u, "vel_amp", "Velocity");
    quality = make<Choice> (u, "quality");
    scope = make<Scope> (u);
    volume = make<Knob> (u, "volume", "Volume");
    oscPresets = make<Action> ("Presets", "Save and load the oscillator section on its own.", [this] { ui.openBrowser (Kind::Osc, {}); });
    oscRandom = make<Action> ("Randomize", "New oscillator settings. The filter, envelopes and effects stay as they are.", [this] { ui.proc.randomise (Kind::Osc); });

    for (int i = 0; i < kNumMatrix; ++i)
    {
        const auto k = "mx" + juce::String (i + 1) + "_";
        slot[i] = { make<TargetChoice> (u, k + "dst"), make<Choice> (u, k + "via"), make<Choice> (u, k + "src"), make<Knob> (u, k + "amt", "", Knob::Fader) };
    }
    smp = make<SamplerPanel> (u);
    more = make<Action> ("11-16", "Show the later routes. Every route is also on the Matrix tab.", [this] { firstRoute = firstRoute > 0 ? 0 : kNumMatrix - kFirstRoutes; layoutRouter(); });
    layoutRouter();
}

// Ten columns fit. The switch to the later routes only appears when one of them is in use.
void OscPage::layoutRouter()
{
    for (int i = 0; i < kNumMatrix; ++i)
    {
        const int column = i - firstRoute;
        const bool shown = column >= 0 && column < kFirstRoutes;
        for (auto* c : std::initializer_list<juce::Component*> { slot[i].dst, slot[i].via, slot[i].src, slot[i].amount }) c->setVisible (shown);
        if (! shown) continue;
        juce::Rectangle<int> r (11 + column * 122, kRouterY + 19, 119, 104);
        slot[i].amount->setBounds (r.removeFromRight (26).withTrimmedBottom (-10));
        r.removeFromRight (2);
        for (auto* c : { slot[i].dst, slot[i].via, slot[i].src }) { auto row = r.removeFromTop (34); c->setBounds (row.withTrimmedTop (12).withHeight (18)); }
    }
    more->setBounds (1174, kRouterY + 2, 58, 14);
    more->setButtonText (firstRoute > 0 ? "01-10" : "11-16");
    repaint (0, kRouterY, getWidth(), 126);
}

void OscPage::tick()
{
    bool later = firstRoute > 0;
    for (int i = kFirstRoutes; i < kNumMatrix; ++i) later = later || routing::get (ui.proc, i).active();
    if (more->isVisible() != later) more->setVisible (later);

    // Unused router slots dim.
    for (int i = 0; i < kNumMatrix; ++i)
    {
        const float a = routing::get (ui.proc, i).active() ? 1.0f : 0.5f;
        if (std::abs (slot[i].amount->getAlpha() - a) > 0.01f)
            for (auto* c : std::initializer_list<juce::Component*> { slot[i].dst, slot[i].via, slot[i].src, slot[i].amount }) motion::fade (*c, a);
    }
    // An oscillator that is switched off goes dark. If it still drives FM or ring modulation, the knobs that shape that stay readable.
    for (int i = 0; i < 2; ++i)
    {
        const bool lit = bay[i].on->getToggleState(), feeding = bay[i].display->source().what == SourceState::feeding;
        for (int n = 0; n < 12; ++n)
        {
            auto* k = bay[i].knobs[n]; const bool matters = feeding && (n == 0 || (n >= 2 && n <= 4)); const float a = lit ? 1.0f : matters ? 0.75f : 0.30f;
            if (k->dormant != ! (lit || matters)) { k->dormant = ! (lit || matters); k->repaint(); }
            if (std::abs (k->getAlpha() - a) > 0.01f) motion::fade (*k, a);
        }
        const float a = lit || feeding ? 1.0f : 0.45f; for (juce::Component* c : { (juce::Component*) bay[i].table, (juce::Component*) bay[i].edit, (juce::Component*) bay[i].way }) if (std::abs (c->getAlpha() - a) > 0.01f) motion::fade (*c, a);
        asleep[i] = lit ? 0.0f : feeding ? 0.6f : 1.0f; lights.aim (i, asleep[i], motion::kLampOff, motion::kLampOn);
    }
    // Each route wears the colour of its source, and a light that runs with it
    const bool playing = ui.proc.activeVoices() > 0;
    for (int i = 0; i < kFirstRoutes; ++i)
    {
        const auto q = routing::get (ui.proc, firstRoute + i); const int src = q.active() ? q.src : 0; const float v = playing && src > 0 ? juce::jlimit (-1.0f, 1.0f, ui.proc.liveSource (src) * (q.via > 0 ? ui.proc.liveSource (q.via) : 1.0f)) : 0.0f;
        if (src != from[i] || std::abs (v - flow[i]) > 0.01f) { from[i] = src; flow[i] = v; repaint (8 + i * 122, kRouterY + 18, 122, 4); if (src == 0) repaint (68 + i * 122, kRouterY + 20, 36, 12); }
    }
    for (int i = 0; i < 2; ++i)
    {
        const float a = ui.proc.value ("f" + juce::String (i + 1) + "_on") > 0.5f ? 1.0f : 0.45f;
        auto& f = filt[i];
        if (std::abs (f.cutoff->getAlpha() - a) > 0.01f)
            for (auto* c : std::initializer_list<juce::Component*> { f.cutoff, f.res, f.drive, f.env, f.key, f.type }) motion::fade (*c, a);
    }
}

void OscPage::resized()
{
    backdrop.invalidate();
    for (int i = 0; i < 2; ++i)
    {
        const auto w = bayArea (i).toNearestInt();
        bay[i].on->setBounds (w.getX() + 5, w.getY() + 2, 104, 15); bay[i].way->setBounds (w.getX() + (i == 0 ? 218 : 300), w.getY() + 3, 80, 13);
        auto r = w.withTrimmedTop (17).reduced (6, 3);
        auto left = r.removeFromLeft (138);
        auto bottom = left.removeFromBottom (19);
        bay[i].edit->setBounds (bottom.removeFromRight (36));
        bottom.removeFromRight (2);
        bay[i].table->setBounds (bottom);
        bay[i].display->setBounds (left.withTrimmedBottom (3));
        r.removeFromLeft (4);
        const int kw = 48, kh = 70;
        for (int n = 0; n < 12; ++n) bay[i].knobs[n]->setBounds (r.getX() + 1 + (n % 6) * kw, r.getY() + (n / 6) * kh, kw - 1, kh - 6);
    }

    // Filter core: five knobs on an arc above and below a shared response screen.
    auto place = [] (juce::Component* c, float deg, float radius, int size)
    {
        const float a = juce::degreesToRadians (deg);
        c->setBounds (juce::Rectangle<int> (size, size + 12).withCentre ({ juce::roundToInt (kHubX + radius * std::cos (a)), juce::roundToInt (kHubY - radius * std::sin (a)) }));
    };
    for (int i = 0; i < 2; ++i)
    {
        const float s = i == 0 ? 1.0f : -1.0f;
        place (filt[i].drive,  s * 157, 115, 48);
        place (filt[i].res,    s * 124, 116, 48);
        place (filt[i].cutoff, s * 90,  110, 60);
        place (filt[i].env,    s * 56,  116, 48);
        place (filt[i].key,    s * 23,  115, 48);
        const int y = (int) kHubY + (i == 0 ? -46 : 28);
        filt[i].on->setBounds ((int) kHubX - 58, y, 30, 18);
        filt[i].type->setBounds ((int) kHubX - 30, y, 86, 18);
        for (auto* k : { filt[i].drive, filt[i].res, filt[i].cutoff, filt[i].env, filt[i].key }) k->labelPlate = true;
    }
    response->setBounds ((int) kHubX - 66, (int) kHubY - 25, 132, 50);

    // Controls that live in title bars
    oscPresets->setBounds (308, 7, 60, 13); oscRandom->setBounds (370, 7, 74, 13);
    sync->setBounds (390, 173, 54, 15);
    routing->setBounds (656, 7, 128, 13);
    subOct->setBounds (870, 7, 60, 13); subWave->setBounds (932, 7, 64, 13); subWay->setBounds (998, 7, 28, 13); noiseWay->setBounds (1061, 7, 28, 13);
    quality->setBounds (1022, 91, 66, 13);

    // Right-hand windows
    const int x = 792, kw = 48, kh = 60;
    Knob* mixRow[] = { fm, ring, sub, noise, colour, analog };
    for (int i = 0; i < 6; ++i) mixRow[i]->setBounds (x + 6 + i * kw, 23, kw - 1, kh - 2);
    Knob* voiceRow[] = { poly, glide, bend, vel };
    for (int i = 0; i < 4; ++i) voiceRow[i]->setBounds (x + 6 + i * (kw + 1), 107, kw - 1, kh - 2);
    mode->setBounds (x + 210, 107, 82, 57);
    scope->setBounds (1102, 23, 128, 46);
    volume->setBounds (1118, 76, 96, 86);
    smp->setBounds (792, 171, 444, 163);

    layoutRouter();

}

void OscPage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& bg) { paintBackground (bg); });
    for (int i = 0; i < 2; ++i) if (const float t = lights.aim (i, asleep[i], motion::kLampOff, motion::kLampOn); t > 0) skin().asleep (g, bayArea (i), t);
    for (int i = 0; i < kFirstRoutes; ++i)
        if (from[i] > 0)
        {
            const juce::Rectangle<float> rail (10 + (float) i * 122, (float) kRouterY + 19, 118, 2); const auto own = sourceColour (from[i]); g.setColour (own.withMultipliedBrightness (0.45f)); g.fillRect (rail);
            if (std::abs (flow[i]) > 0.01f) { const float c = rail.getCentreX(), w = flow[i] * rail.getWidth() * 0.5f; g.setColour (own.interpolatedWith (juce::Colours::white, 0.4f)); g.fillRect (juce::jmin (c, c + w), rail.getY(), std::abs (w), 2.0f); }
        }
    for (int i = 0; i < kFirstRoutes; ++i)
        drawText (g, juce::String (firstRoute + i + 1).paddedLeft ('0', 2), { 71 + (float) i * 122, (float) kRouterY + 20, 30, 10 }, 10, hot, juce::Justification::centredRight, true);
}

void OscPage::paintBackground (juce::Graphics& g)
{
    page (g, getLocalBounds().toFloat());

    for (int i = 0; i < 2; ++i)
    {
        window (g, bayArea (i), {}, kTitle, 112); titleSlot (g, i == 0 ? juce::Rectangle<float> (219, 7, 226, 13) : juce::Rectangle<float> (301, 174, 144, 13));
        well (g, bayArea (i).withTrimmedTop (18).withTrimmedLeft (145).reduced (3, 3));
    }

    // Filter core, with chrome blades gripping its corners
    const juce::Rectangle<float> core (452, 4, 336, 330);
    window (g, core, "Filter core");
    const auto inside = core.withTrimmedTop (18).reduced (3, 0).withTrimmedBottom (3);
    drawArt (g, Art::hub, inside);
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (inside.toNearestInt());
        for (int i = 0; i < 4; ++i) drawBlades (g, { i & 1 ? inside.getRight() - 122 : inside.getX() - 6, i & 2 ? inside.getBottom() - 74 : inside.getY() - 6, 128, 80 }, i & 1, i & 2);
    }
    bevel (g, inside, false, 2);

    titleSlot (g, { 653, 7, 132, 13 });

    window (g, { 792, 4, 300, 80 }, "Mixer"); titleSlot (g, { 842, 7, 247, 13 });
    well (g, { 796, 21, 292, 60 });
    drawText (g, "Sub", { 844, 7, 24, 13 }, 10, titleDim, juce::Justification::centredRight); drawText (g, "Noise", { 1026, 7, 33, 13 }, 10, titleDim, juce::Justification::centredRight);
    window (g, { 792, 88, 300, 79 }, "Voice"); titleSlot (g, { 962, 91, 127, 13 });
    well (g, { 796, 105, 202, 60 });
    drawText (g, "Quality", { 964, 91, 54, 13 }, 10, titleDim, juce::Justification::centredRight);

    const juce::Rectangle<float> out (1096, 4, 140, 163);
    window (g, out, "Output");
    well (g, { 1100, 73, 132, 91 });

    // Router, laid out as ten pattern columns
    const juce::Rectangle<float> strip (4, (float) kRouterY, 1232, 126);
    window (g, strip, "Modulation router");
    const auto grid = strip.withTrimmedTop (17).reduced (4, 0).withTrimmedBottom (4);
    lcd (g, grid);
    for (int i = 0; i < kFirstRoutes; ++i)
    {
        const float x = 11 + (float) i * 122, y = (float) kRouterY + 19;
        if (i % 2) { g.setColour (cobalt.withAlpha (0.16f)); g.fillRect (x - 3, grid.getY() + 2, 122.0f, grid.getHeight() - 4); }
        if (i > 0) { g.setColour (volt.withAlpha (0.7f)); g.fillRect (x - 3, grid.getY() + 2, 1.0f, grid.getHeight() - 4); }
        const char* names[] = { "Target", "Via", "Source" };
        for (int k = 0; k < 3; ++k) drawText (g, names[k], { x + 1, y + 1 + 34 * (float) k, 60, 10 }, 10, k == 0 ? ice : faint, juce::Justification::centredLeft);
    }

}

// -------------------------------------------------------- LFOs and envelopes
ModDeck::ModDeck (Ui& u) : Ticking (u), ui (u)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto k = "l" + juce::String (i + 1) + "_";
        lfo[i] = { make<LfoScreen> (u, i), make<ShapeMenu> (u, i), make<Action> ("Edit", "Draw the shape: points, curves and steps.", [this, i] { ui.openLfoEditor (i); }), make<Knob> (u, k + "rate", "Rate"), make<Choice> (u, k + "div"),
                   make<Toggle> (u, k + "sync", "Sync"), make<Toggle> (u, k + "retrig", "Retrig"), make<Knob> (u, k + "delay", "Fade in"), make<Knob> (u, k + "phase", "Phase") };
        const auto e = "e" + juce::String (i + 1) + "_";
        env[i].screen = make<EnvScreen> (u, i);
        for (const auto& [id, name] : { std::pair ("delay", "Delay"), std::pair ("a", "A"), std::pair ("hold", "Hold"), std::pair ("d", "D"), std::pair ("s", "S"), std::pair ("r", "R") })
            if (i == 2 || juce::String (id).length() == 1) env[i].faders.add (make<Knob> (u, e + id, name, Knob::Fader));
    }
    loop = make<Toggle> (u, "e3_loop", "Loop");
    for (int i = 0; i < 3; ++i) { frames[i] = make<SourceFrame> (u, 1 + i, 14 + (int) std::ceil (textWidth ("LFO " + juce::String (i + 1), 10, true)) + 4, 2); frames[3 + i] = make<SourceFrame> (u, 4 + i, 14 + (int) std::ceil (textWidth (kRoles[i], 10, true)) + 4, i == 2 ? 66 : 2); }
}
void ModDeck::tick()
{
    if (! isShowing()) return;
    for (int i = 0; i < 3; ++i)                              // synced LFOs show a division menu in place of the rate knob
    {
        const bool s = ui.proc.value ("l" + juce::String (i + 1) + "_sync") > 0.5f;
        lfo[i].rate->setVisible (! s); lfo[i].div->setVisible (s);
    }
}
void ModDeck::resized()
{
    backdrop.invalidate();
    for (int i = 0; i < 3; ++i)
    {
        frames[i]->setBounds (4 + i * 152, kModY, 148, 188); frames[3 + i]->setBounds (envArea (i).toNearestInt());
        juce::Rectangle<int> r (4 + i * 152 + 6, kModY + 19, 136, 166);
        auto top = r.removeFromTop (18); lfo[i].edit->setBounds (top.removeFromRight (34)); top.removeFromRight (2); lfo[i].shape->setBounds (top);
        r.removeFromTop (3); lfo[i].screen->setBounds (r.removeFromTop (54)); r.removeFromTop (5);
        const auto row = r.removeFromTop (62); Knob* three[] = { lfo[i].rate, lfo[i].fade, lfo[i].phase };
        for (int k = 0; k < 3; ++k) three[k]->setBounds (row.getX() + k * 45, row.getY(), 46, 62);
        lfo[i].div->setBounds (lfo[i].rate->getBounds().withSizeKeepingCentre (46, 18));
        r.removeFromTop (5);
        lfo[i].sync->setBounds (r.removeFromLeft (66).withHeight (18));
        lfo[i].retrig->setBounds (r.withHeight (18));
    }
    for (int i = 0; i < 3; ++i)
    {
        const auto w = envArea (i).toNearestInt();
        auto r = w.withTrimmedTop (19).reduced (6, 0).withTrimmedBottom (4);
        if (i == 2) loop->setBounds (w.getRight() - 62, w.getY() + 2, 56, 15);
        env[i].screen->setBounds (r.removeFromTop (62));
        r.removeFromTop (5);
        const int fw = r.getWidth() / env[i].faders.size();
        for (auto* f : env[i].faders) f->setBounds (r.removeFromLeft (fw));
    }
}
void ModDeck::paint (juce::Graphics& all)
{
    backdrop.draw (all, *this, [this] (juce::Graphics& g)
    {
        page (g, { 0, -(float) kTop, (float) getWidth(), 660 });       // the same background as the page it lies on
    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> r (4 + (float) i * 152, (float) kModY, 148, 188);
        window (g, r, "LFO " + juce::String (i + 1));
        well (g, { r.getX() + 4, r.getY() + 97, 140, 66 });
    }
    for (int i = 0; i < 3; ++i)
    {
        auto r = envArea (i);
        window (g, r, kRoles[i]);
        if (i == 2) titleSlot (g, { r.getRight() - 66, r.getY() + 4, 60.0f, 11.0f });
        well (g, r.withTrimmedTop (84).reduced (4, 0).withTrimmedBottom (4));
    }
    });
}
} // namespace ht
