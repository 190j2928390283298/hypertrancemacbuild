#include "PluginEditor.h"
#include "Skin.h"
#include "Light.h"

namespace ht
{
using namespace theme;

// ------------------------------------------------------------------ Wheel
void Wheel::send (float v)
{
    value = juce::jlimit (0.0f, 1.0f, v);
    proc.injectMidi (pitch ? juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt (value * 16384)))
                           : juce::MidiMessage::controllerEvent (1, 1, juce::roundToInt (value * 127)));
    repaint();
}
void Wheel::paint (juce::Graphics& g)
{
    auto& feel = motion::feel (*this); const auto r = getLocalBounds().toFloat();
    skin().wheel (g, r, feel.follow (value, isMouseButtonDown()));
    light::glint (g, light::box (r.reduced (3)), 0.5f, r.getWidth() * 1.6f, juce::Colours::white, 0.16f * feel.over (isMouseOverOrDragging()) + 0.12f * feel.down (isMouseButtonDown()));
}

// --------------------------------------------------------------- Analyser
void Analyser::tick()
{
    ui.proc.readScope (data.data(), 2048);
    for (int i = 0; i < 2048; ++i) data[(size_t) i] *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 2048);
    std::fill (data.begin() + 2048, data.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (data.data(), true);
    bool any = false;
    const float binHz = (float) juce::jmax (1.0, ui.proc.getSampleRate()) / 2048;
    for (int b = 0; b < kBars; ++b)
    {
        const float f0 = 40 * std::pow (400.0f, (float) b / kBars), f1 = 40 * std::pow (400.0f, (float) (b + 1) / kBars);
        float m = 0;
        for (int i = juce::jmax (1, (int) (f0 / binHz)); i <= juce::jmin (1023, juce::jmax ((int) (f0 / binHz), (int) (f1 / binHz))); ++i) m = juce::jmax (m, data[(size_t) i]);
        const float level = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (m / 512, -90.0f) + 58 + 8 * (float) b / kBars) / 58);
        auto& v = bars[(size_t) b]; auto& c = caps[(size_t) b]; auto& f = fall[(size_t) b];
        v = juce::jmax (level, v - 0.07f);
        if (v >= c) { c = v; f = 0; } else { f += 0.0022f; c = juce::jmax (0.0f, c - f); }
        any = any || c > 0;
    }
    if (any || ! idle) repaint();
    idle = ! any;
}
void Analyser::paint (juce::Graphics& g)
{
    const int rows = getHeight() / 3;
    for (int b = 0; b < kBars; ++b)
    {
        const float x = (float) b * 5;
        const int h = juce::roundToInt (bars[(size_t) b] * (float) rows);
        for (int k = 0; k < rows; ++k)
        {
            g.setColour (k < h ? cobalt.interpolatedWith (ice, (float) k / (float) rows) : cobaltLo.withAlpha (0.55f));
            g.fillRect (x, (float) (getHeight() - k * 3 - 2), 4.0f, k < h ? 2.0f : 1.0f);
        }
        if (caps[(size_t) b] > 0.01f) { g.setColour (hot); g.fillRect (x, (float) (getHeight() - juce::jmin (rows - 1, juce::roundToInt (caps[(size_t) b] * (float) rows)) * 3 - 2), 4.0f, 1.0f); }
    }
}

// --------------------------------------------------------------- Keyboard
template <typename Draw>
static void glow (juce::Graphics& g, juce::Rectangle<float> r, float lamp, Draw&& draw)
{
    if (lamp < 1) draw (false);
    if (lamp <= 0) return;
    if (lamp >= 1) { draw (true); return; }
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (r.toNearestInt()); g.beginTransparencyLayer (lamp); draw (true); g.endTransparencyLayer();
}
void Keyboard::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour)
{
    const auto name = note % 12 == 0 ? juce::MidiMessage::getMidiNoteName (note, true, true, 4) : juce::String(); const auto k = r.toNearestIntEdges().toFloat();
    glow (g, k, lights.aim (note, down ? 1.0f : 0.0f, 1, motion::kLampOff), [&] (bool lit) { skin().whiteKey (g, k, lit, over, name); });
}
void Keyboard::drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour)
{
    const auto k = r.toNearestIntEdges().toFloat();
    glow (g, k, lights.aim (note, down ? 1.0f : 0.0f, 1, motion::kLampOff), [&] (bool lit) { skin().blackKey (g, k, lit, over); });
}

// ----------------------------------------------------------------- Header
Header::Header (Ui& u, std::function<void (int)> showTab, std::function<void()> replayIntro, std::function<void()> showOptions)
    : Ticking (u), ui (u), replay (std::move (replayIntro)),
      osc ("Oscillators", "", [showTab] { showTab (0); }), fx ("Effects", "", [showTab] { showTab (1); }), seq ("Sequencer", "", [showTab] { showTab (2); }), matrix ("Matrix", "Patch modulation with cables.", [showTab] { showTab (3); }),
      previous ("<", "Previous patch.", [this] { ui.bank.step (-1); }), next (">", "Next patch.", [this] { ui.bank.step (1); }),
      preset ("", "Browse patches.", [this] { ui.openBrowser (Kind::Patch, {}); }),
      save ("Save", "Save this patch under a new name.", [this] { ui.openBrowser (Kind::Patch, {}); }),
      undo ("Undo", "Undo the last change.", [this] { ui.proc.undo(); }), redo ("Redo", "Redo.", [this] { ui.proc.redo(); }),
      random ("Randomise", "Create a new random patch. Your sequence is kept, and Undo brings the old sound back.", [this] { ui.proc.randomise (Kind::Patch); }),
      init ("Init", "Start from a plain patch. Your sequence is kept.", [this] { ui.proc.initialise (Kind::Patch); }),
      options ("Options", "Window size, intro and folders.", std::move (showOptions)), analyser (u)
{
    for (auto* b : { &osc, &fx, &seq, &matrix, &previous, &next, &preset, &save, &undo, &redo, &random, &init, &options }) addAndMakeVisible (b);
    addAndMakeVisible (analyser);
    preset.getProperties().set ("bare", true);
    setTab (0);
}
void Header::setTab (int t) { osc.setToggleState (t == 0, juce::dontSendNotification); fx.setToggleState (t == 1, juce::dontSendNotification); seq.setToggleState (t == 2, juce::dontSendNotification); matrix.setToggleState (t == 3, juce::dontSendNotification); }
void Header::resized()
{
    backdrop.invalidate();
    int x = 322;
    const std::pair<juce::Component*, int> tabs[] = { { &osc, 88 }, { &fx, 62 }, { &seq, 80 }, { &matrix, 61 } };
    for (const auto& [c, w] : tabs) { c->setBounds (x, 7, w, 25); x += w + 1; }
    x = 322;
    const std::pair<juce::Component*, int> row[] = { { &undo, 46 }, { &redo, 46 }, { &init, 42 }, { &random, 88 }, { &options, 67 } };
    for (const auto& [c, w] : row) { c->setBounds (x, 36, w, 21); x += w + 1; }
    analyser.setBounds (632, 13, 130, 39);
    preset.setBounds (822, 10, 326, 24);
    previous.setBounds (1158, 8, 35, 23); next.setBounds (1194, 8, 35, 23); save.setBounds (1158, 33, 71, 23);
}
void Header::mouseDown (const juce::MouseEvent& e) { if (e.x < 314) replay(); }
void Header::tick()
{
    preset.setButtonText (ui.proc.presetName);
    undo.setEnabled (ui.proc.canUndo()); redo.setEnabled (ui.proc.canRedo());
    const float m = juce::jmax (ui.proc.peak.load(), meter * 0.86f);
    if (ui.frame % 6 == 0) { cpu = juce::roundToInt (ui.proc.cpuLoad() * 100); voices = ui.proc.activeVoices(); }
    if (ui.frame % 6 == 0 || std::abs (m - meter) > 0.002f) repaint (766, 8, 388, 48);
    meter = m;
}
void Header::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b) { skin().header (b, getLocalBounds().toFloat()); });
    const int number = ui.bank.numberOf (ui.proc.presetName);
    drawText (g, number > 0 ? juce::String (number).paddedLeft ('0', 3) : juce::String ("---"), { 772, 10, 40, 24 }, 20, volt, juce::Justification::centredLeft, true);
    const float db = juce::Decibels::gainToDecibels (meter, -60.0f);
    auto field = [&g] (const char* name, const juce::String& v, float x) { drawText (g, name, { x, 41, 60, 12 }, 10, faint, juce::Justification::centredLeft); drawText (g, v, { x + textWidth (name, 10) + 4, 41, 60, 12 }, 10, hot, juce::Justification::centredLeft, true); };
    field ("BPM", juce::String (ui.proc.hostBpm(), 1), 772);
    field ("Voices", juce::String (voices).paddedLeft ('0', 2) + "/" + juce::String ((int) ui.proc.value ("polyphony")).paddedLeft ('0', 2), 844);
    field ("CPU", juce::String (cpu).paddedLeft ('0', 2) + "%", 936);
    field ("Peak", db <= -59 ? juce::String ("-inf") : juce::String (db, 1), 998);
    ladder (g, { 1064, 43, 84, 8 }, juce::jlimit (0.0f, 1.0f, (db + 48) / 51), false);
    glass (g, { 624, 4, 532, 56 });
}

// ----------------------------------------------------------------- Footer
Footer::Footer (Ui& u) : Ticking (u), ui (u), pitch (u.proc, true), mod (u.proc, false), keys (u.proc.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    addAndMakeVisible (pitch); addAndMakeVisible (mod);
    for (int i = 1; i <= 4; ++i)
    {
        auto* k = macros.add (new Knob (u, "macro" + juce::String (i), "Macro " + juce::String (i)));
        k->setTooltip ("Moves everything the router assigns to this macro. The line below lists its targets.");
        addAndMakeVisible (k);
    }
    using K = juce::MidiKeyboardComponent;
    keys.setAvailableRange (24, 96); keys.setBlackNoteLengthProportion (0.62f); keys.setOctaveForMiddleC (4); keys.setScrollButtonsVisible (false);
    keys.setColour (K::shadowColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (keys);
}
void Footer::resized()
{
    backdrop.invalidate();
    pitch.setBounds (12, 10, 24, 68); mod.setBounds (42, 10, 24, 68);
    for (int i = 0; i < 4; ++i) macros[i]->setBounds (80 + i * 84, 7, 80, 60);
    keys.setBounds (424, 9, 802, 70);
    keys.setKeyWidth (802.0f / 43.0f);
}
void Footer::tick()
{
    if (ui.frame % 8) return;
    for (int i = 0; i < 4; ++i) if (const auto t = describeModulation (ui.proc, 12 + i); t != targets[i]) { targets[i] = t; repaint(); }
}
void Footer::paint (juce::Graphics& g)
{
    backdrop.draw (g, *this, [this] (juce::Graphics& b) { skin().footer (b, getLocalBounds().toFloat()); });
    for (int i = 0; i < 4; ++i)
        drawText (g, targets[i].isEmpty() ? juce::String ("not assigned") : targets[i], { 82 + (float) i * 84, 69, 73, 12 }, 10, targets[i].isEmpty() ? mute : violet);
}

// ----------------------------------------------------------------- Editor
Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p), ui (p), oscPage (ui), fxPage (ui), seqPage (ui), matrixPage (ui)
{
    if (! proc.settings().needsToBeSaved()) proc.settings().reload();      // another instance may have saved since
    look.menus.stage = this;
    setLookAndFeel (&look);
    ui.openBrowser = [this] (Kind k, juce::String unit) { openBrowser (k, unit); };
    ui.openTableEditor = [this] (int osc) { openTableEditor (osc); };
    ui.openMatrix = [this] (int dest) { closeOverlay(); showTab (3); matrixPage.bay.focusDestination (dest); };
    header = std::make_unique<Header> (ui, [this] (int t) { closeOverlay(); showTab (t); }, [this] { playIntro(); }, [this] { showOptions(); });
    footer = std::make_unique<Footer> (ui);

    addAndMakeVisible (content);
    content.setBounds (0, 0, kWidth, kHeight);
    content.addAndMakeVisible (*header); header->setBounds (0, 0, kWidth, kHeader);
    content.addAndMakeVisible (*footer); footer->setBounds (0, kHeight - kFooter, kWidth, kFooter);
    for (juce::Component* c : { (juce::Component*) &oscPage, (juce::Component*) &fxPage, (juce::Component*) &seqPage, (juce::Component*) &matrixPage }) { content.addChildComponent (c); c->setBounds (0, kHeader, kWidth, kPage); }
    showTab (0);

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) kWidth / kHeight);
    setResizeLimits (kWidth / 2, kHeight / 2, kWidth * 2, kHeight * 2);
    double scale = proc.settings().getDoubleValue ("scale", 1.0);
    if (const auto area = juce::Desktop::getInstance().getDisplays().getTotalBounds (true); ! area.isEmpty())
        scale = juce::jmin (scale, 0.94 * area.getWidth() / kWidth, 0.88 * area.getHeight() / kHeight);
    scale = juce::jlimit (0.5, 2.0, scale);
    setSize (juce::roundToInt (kWidth * scale), juce::roundToInt (kHeight * scale));

    // "session" plays the intro once per DAW launch, however many instances are opened.
    static bool playedThisSession = false;
    const auto when = proc.settings().getValue ("intro", "session");
    if (when == "always" || (when == "session" && ! playedThisSession))
    {
        playedThisSession = true;
        playIntro();
    }
}
Editor::~Editor()
{
    proc.stopIntroSound();
    proc.settings().setValue ("scale", (double) getWidth() / kWidth);
    proc.settings().saveIfNeeded();
    look.menus.stage = nullptr;
    juce::PopupMenu::dismissAllActiveMenus();              // a menu is a window of its own and would outlive the artwork it draws
    curtain.reset(); collapse.reset(); intro.reset(); overlay.reset();
    setLookAndFeel (nullptr);
}
void Editor::resized() { content.setTransform (juce::AffineTransform::scale ((float) getWidth() / kWidth, (float) getHeight() / kHeight)); }

void Editor::showTab (int t)
{
    juce::Component* pages[] = { &oscPage, &fxPage, &seqPage, &matrixPage };
    if (! pages[t]->isVisible()) motion::rest (*pages[t]);
    oscPage.setVisible (t == 0); fxPage.setVisible (t == 1); seqPage.setVisible (t == 2); matrixPage.setVisible (t == 3);
    header->setTab (t);
}
void Editor::closeOverlay()
{
    if (overlay == nullptr) return;
    curtain.reset();
    overlay->setVisible (false);
    matrixPage.bay.setActive (matrixPage.isVisible());
    if (isShowing() && ! motion::reduced())
    {
        collapse = std::make_unique<motion::Collapse> (juce::Rectangle<int> (0, kHeader, kWidth, kPage).reduced (60, 26), [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->collapse.reset(); });
        content.addAndMakeVisible (*collapse); collapse->setBounds (0, 0, kWidth, kHeight);
    }
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::Component> (overlay.release())] {});    // may be called from inside the overlay
}
void Editor::openBrowser (Kind k, const juce::String& unit)
{
    closeOverlay();
    present (std::make_unique<Browser> (ui, k, unit, [this] { closeOverlay(); }));
}
// The panel is there and working from the first moment. For its first sixth of a second a picture of it
// unrolls on top, which passes every click through.
void Editor::present (std::unique_ptr<juce::Component> panel)
{
    collapse.reset();
    const juce::Rectangle<int> area (0, kHeader, kWidth, kPage); const bool animate = isShowing() && ! motion::reduced();
    const float scale = juce::Component::getApproximateScaleFactorForComponent (&content);
    const auto before = animate ? content.createComponentSnapshot (area, true, scale) : juce::Image();
    overlay = std::move (panel);
    matrixPage.bay.setActive (false);                     // no cables swinging behind a panel: each one would redraw all of it
    content.addAndMakeVisible (*overlay); overlay->setBounds (area);
    if (overlay->isShowing()) overlay->grabKeyboardFocus();
    if (! animate) return;
    curtain = std::make_unique<motion::Curtain> (before, content.createComponentSnapshot (area, true, scale), area.withZeroOrigin().reduced (60, 26), [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->curtain.reset(); });
    content.addAndMakeVisible (*curtain); curtain->setBounds (area);
}
void Editor::openTableEditor (int osc)
{
    closeOverlay();
    present (std::make_unique<TableEditor> (ui, osc, [this] { closeOverlay(); }));
}
void Editor::playIntro()
{
    if (intro != nullptr) return;
    if (proc.settings().getBoolValue ("introSound", true)) proc.playIntroSound();
    intro = std::make_unique<Intro> ([this] { proc.stopIntroSound(); }, [safe = juce::Component::SafePointer<Editor> (this)] { if (safe != nullptr) safe->intro.reset(); });
    content.addAndMakeVisible (*intro);
    intro->setBounds (0, 0, kWidth, kHeight);
}

void Editor::showOptions()
{
    auto& s = proc.settings();
    auto store = [&s] (const char* key, const juce::var& v) { s.setValue (key, v); s.saveIfNeeded(); };
    juce::PopupMenu m, size, when;
    for (int pc : { 50, 75, 100, 125, 150, 200 })
        size.addItem (juce::String (pc) + "%", true, std::abs (getWidth() - kWidth * pc / 100) < 4, [this, pc] { setSize (kWidth * pc / 100, kHeight * pc / 100); });
    const auto now = s.getValue ("intro", "session");
    when.addItem ("Once per DAW session", true, now == "session", [store] { store ("intro", "session"); });
    when.addItem ("Every time the window opens", true, now == "always", [store] { store ("intro", "always"); });
    when.addItem ("Never", true, now == "never", [store] { store ("intro", "never"); });
    const bool sound = s.getBoolValue ("introSound", true);
    m.addSubMenu ("Window size", size);
    m.addSeparator();
    m.addItem ("Play intro now", [this] { playIntro(); });
    m.addSubMenu ("Show intro", when);
    m.addItem ("Intro sound", true, sound, [store, sound] { store ("introSound", ! sound); });
    m.addSeparator();
    m.addItem ("Open preset folder", [] { auto f = PresetBank::folder (Kind::Patch).getParentDirectory(); f.createDirectory(); f.revealToUser(); });
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (header.get()).withTargetScreenArea (header->localAreaToGlobal (juce::Rectangle<int> (548, 36, 67, 21))));
}
} // namespace ht
