#include "OscPage.h"
#include "../Routing.h"

namespace ht
{
using namespace theme;
namespace
{
    // Layout constants, in the 1240 x 660 page space.
    constexpr float kHubX = 620, kHubY = 176;
    constexpr int kRouterY = 338, kModY = 468;
    juce::Rectangle<float> envArea (int i) { const float x[] = { 460, 696, 932 }, w[] = { 232, 232, 304 }; return { x[i], (float) kModY, w[i], 188 }; }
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
        b.on = make<Toggle> (u, k + "on", "Oscillator " + juce::String (i + 1));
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
    colour = make<Knob> (u, "noise_colour", "Colour"); analog = make<Knob> (u, "analog", "Drift");
    sync = make<Toggle> (u, "sync", "Sync");
    subOct = make<Choice> (u, "sub_oct");         subWave = make<Choice> (u, "sub_wave");
    mode = make<Segments> (u, "voice_mode", juce::StringArray { "Poly", "Mono", "Legato" });
    poly = make<Knob> (u, "polyphony", "Voices"); glide = make<Knob> (u, "glide", "Glide");
    bend = make<Knob> (u, "bend", "Bend");        vel = make<Knob> (u, "vel_amp", "Velocity");
    quality = make<Choice> (u, "quality");
    scope = make<Scope> (u);
    volume = make<Knob> (u, "volume", "Volume");
    oscPresets = make<Action> ("Presets", "Save and load the oscillator section on its own.", [this] { ui.openBrowser (Kind::Osc, {}); });
    oscRandom = make<Action> ("Randomise", "New oscillator settings. The filter, envelopes and effects stay as they are.", [this] { ui.proc.randomise (Kind::Osc); });

    for (int i = 0; i < kNumMatrix; ++i)
    {
        const auto k = "mx" + juce::String (i + 1) + "_";
        slot[i] = { make<Choice> (u, k + "dst"), make<Choice> (u, k + "via"), make<Choice> (u, k + "src"), make<Knob> (u, k + "amt", "", Knob::Fader) };
    }
    for (int i = 0; i < 3; ++i)
    {
        const auto k = "l" + juce::String (i + 1) + "_";
        lfo[i] = { make<LfoScreen> (u, i), make<Segments> (u, k + "shape", choices::lfoShapes(), true, 7), make<Knob> (u, k + "rate", "Rate"), make<Choice> (u, k + "div"),
                   make<Toggle> (u, k + "sync", "Sync"), make<Toggle> (u, k + "retrig", "Retrig"), make<Knob> (u, k + "delay", "Fade in") };
        const auto e = "e" + juce::String (i + 1) + "_";
        env[i].screen = make<EnvScreen> (u, i);
        for (const auto& [id, name] : { std::pair ("delay", "Delay"), std::pair ("a", "A"), std::pair ("hold", "Hold"), std::pair ("d", "D"), std::pair ("s", "S"), std::pair ("r", "R") })
            if (i == 2 || juce::String (id).length() == 1) env[i].faders.add (make<Knob> (u, e + id, name, Knob::Fader));
    }
    loop = make<Toggle> (u, "e3_loop", "Loop");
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

    // Synced LFOs show a division menu in place of the rate knob; unused router slots dim.
    for (int i = 0; i < 3; ++i)
    {
        const bool s = ui.proc.value ("l" + juce::String (i + 1) + "_sync") > 0.5f;
        lfo[i].rate->setVisible (! s); lfo[i].div->setVisible (s);
    }
    for (int i = 0; i < kNumMatrix; ++i)
    {
        const float a = routing::get (ui.proc, i).active() ? 1.0f : 0.5f;
        if (std::abs (slot[i].amount->getAlpha() - a) > 0.01f)
            for (auto* c : std::initializer_list<juce::Component*> { slot[i].dst, slot[i].via, slot[i].src, slot[i].amount }) motion::fade (*c, a);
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
        bay[i].on->setBounds (w.getX() + 9, w.getY() + 1, 100, 15);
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

    // Right-hand windows
    const int x = 792, kw = 48, kh = 62;
    Knob* mixRow[] = { fm, ring, sub, noise, colour, analog };
    for (int i = 0; i < 6; ++i) mixRow[i]->setBounds (x + 5 + i * kw, 23, kw - 1, kh);
    sync->setBounds (x + 6, 97, 62, 18); subOct->setBounds (x + 100, 97, 76, 18); subWave->setBounds (x + 214, 97, 78, 18);
    mode->setBounds (x + 7, 153, 284, 19);
    Knob* voiceRow[] = { poly, glide, bend, vel };
    for (int i = 0; i < 4; ++i) voiceRow[i]->setBounds (x + 5 + i * (kw + 3), 176, kw - 1, kh);
    quality->setBounds (x + 218, 204, 70, 18);
    routing->setBounds (x + 94, 268, 197, 19);
    oscPresets->setBounds (x + 94, 301, 97, 21); oscRandom->setBounds (x + 194, 301, 97, 21);
    scope->setBounds (1102, 23, 128, 84);
    volume->setBounds (1110, 122, 112, 124);

    layoutRouter();

    for (int i = 0; i < 3; ++i)
    {
        juce::Rectangle<int> r (4 + i * 152 + 6, kModY + 19, 136, 166);
        lfo[i].shape->setBounds (r.removeFromTop (24));
        r.removeFromTop (3);
        lfo[i].screen->setBounds (r.removeFromTop (42));
        r.removeFromTop (5);
        auto row = r.removeFromTop (64);
        lfo[i].rate->setBounds (row.removeFromLeft (68).reduced (8, 0));
        lfo[i].div->setBounds (lfo[i].rate->getBounds().withSizeKeepingCentre (64, 18));
        lfo[i].fade->setBounds (row.reduced (8, 0));
        r.removeFromTop (6);
        lfo[i].sync->setBounds (r.removeFromLeft (66).withHeight (18));
        lfo[i].retrig->setBounds (r.withHeight (18));
    }
    for (int i = 0; i < 3; ++i)
    {
        const auto w = envArea (i).toNearestInt();
        auto r = w.withTrimmedTop (19).reduced (6, 0).withTrimmedBottom (4);
        if (i == 2) loop->setBounds (w.getRight() - 62, w.getY() + 1, 56, 15);
        env[i].screen->setBounds (r.removeFromTop (62));
        r.removeFromTop (5);
        const int fw = r.getWidth() / env[i].faders.size();
        for (auto* f : env[i].faders) f->setBounds (r.removeFromLeft (fw));
    }
}

void OscPage::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& bg) { paintBackground (bg); });
    for (int i = 0; i < kFirstRoutes; ++i)
        drawText (g, juce::String (firstRoute + i + 1).paddedLeft ('0', 2), { 71 + (float) i * 122, (float) kRouterY + 20, 30, 10 }, 10, hot, juce::Justification::centredRight, true);
}

void OscPage::paintBackground (juce::Graphics& g)
{
    page (g, getLocalBounds().toFloat());
    auto tag = [&g] (const juce::String& s, float x, float y, float w, juce::Justification j = juce::Justification::centredLeft) { drawText (g, s, { x, y, w, 12 }, 10, label, j); };

    for (int i = 0; i < 2; ++i)
    {
        window (g, bayArea (i), {}, kTitle, 92);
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

    window (g, { 792, 4, 300, 124 }, "Mixer");
    well (g, { 796, 21, 292, 68 });
    tag ("Sub", 863, 100, 24, juce::Justification::centredRight); tag ("Wave", 965, 100, 36, juce::Justification::centredRight);
    window (g, { 792, 132, 300, 113 }, "Voice");
    well (g, { 796, 174, 206, 67 });
    tag ("Quality", 1010, 190, 70);
    window (g, { 792, 249, 300, 85 }, "Setup");
    tag ("Filter path", 802, 271, 80); tag ("Oscillators", 802, 305, 80);

    const juce::Rectangle<float> out (1096, 4, 140, 330);
    window (g, out, "Output");
    well (g, { 1100, 111, 132, 140 });
    const juce::Rectangle<float> pane (1102, 255, 128, 74);
    drawPane (g, Pane::output, pane);
    glass (g, pane); bevel (g, pane, false, 2);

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

    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> r (4 + (float) i * 152, (float) kModY, 148, 188);
        window (g, r, "LFO " + juce::String (i + 1));
        well (g, { r.getX() + 4, r.getY() + 90, 140, 70 });
    }
    const char* roles[] = { "Env 1 // Volume", "Env 2 // Filter", "Env 3 // Free" };
    for (int i = 0; i < 3; ++i)
    {
        auto r = envArea (i);
        window (g, r, roles[i]);
        if (i == 2) titleSlot (g, { r.getRight() - 66, r.getY() + 4, 60.0f, 11.0f });
        well (g, r.withTrimmedTop (84).reduced (4, 0).withTrimmedBottom (4));
    }
}
} // namespace ht
