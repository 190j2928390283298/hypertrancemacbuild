#include "Settings.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

// ---------------------------------------------------------------- Stepper
Stepper::Stepper (Range r, std::function<double()> g, std::function<void (double)> s, std::function<juce::String (double)> n)
    : range (r), get (std::move (g)), set (std::move (s)), name (std::move (n)),
      less ("-", "", [this] { set (juce::jmax (range.min, get() - range.step)); refresh(); }), more ("+", "", [this] { set (juce::jmin (range.max, get() + range.step)); refresh(); })
{
    for (juce::Component* c : { (juce::Component*) &box, (juce::Component*) &less, (juce::Component*) &more }) addAndMakeVisible (c);
    less.setRepeatSpeed (350, 70); more.setRepeatSpeed (350, 70);
    box.setFont (text (10, true)); box.setJustification (juce::Justification::centred); box.setIndents (4, 5); box.setSelectAllWhenFocused (true);
    box.onReturnKey = [this] { type(); box.giveAwayKeyboardFocus(); }; box.onFocusLost = [this] { type(); }; box.onEscapeKey = [this] { shown = -1.0e9; refresh(); box.giveAwayKeyboardFocus(); };
    refresh();
}
void Stepper::resized() { auto r = getLocalBounds(); less.setBounds (r.removeFromLeft (24)); more.setBounds (r.removeFromRight (24)); box.setBounds (r.reduced (2, 0)); }
void Stepper::type()
{
    const auto typed = box.getText().retainCharacters ("0123456789.-");
    if (typed.isNotEmpty() && box.getText() != (name ? name (get()) : juce::String (get(), range.decimals) + range.suffix)) set (juce::jlimit (range.min, range.max, typed.getDoubleValue()));
    shown = -1.0e9; refresh();
}
void Stepper::refresh()
{
    const double v = get(); if (juce::approximatelyEqual (v, shown) || (box.hasKeyboardFocus (true) && shown > -1.0e8)) return;
    shown = v; box.setText (name ? name (v) : juce::String (v, range.decimals) + range.suffix, false); box.applyColourToAllText (hot, false);
    less.setEnabled (v > range.min); more.setEnabled (v < range.max);
}

// -------------------------------------------------------------------- Row
SettingRow::SettingRow (const juce::String& l, const juce::String& h, std::unique_ptr<juce::Component> c, int w) : label (l), help (h), part (std::move (c)), partWidth (w)
{
    if (part != nullptr) { addAndMakeVisible (*part); part->setTitle (l); part->setHelpText (h); }
}
int SettingRow::heightFor (int width)
{
    if (heading) return 34;
    const int w = juce::jmax (80, width - partWidth - 34);
    if (w != wordsWidth) { wordsWidth = w; juce::AttributedString s; s.setLineSpacing (3); s.append (help, text (10), read.interpolatedWith (faint, 0.45f)); words.createLayout (s, (float) w); }
    return juce::jmax (partWidth > 0 ? 36 : 20, 25 + (help.isEmpty() ? 0 : (int) std::ceil (words.getHeight()) + 6));
}
void SettingRow::resized()
{
    if (part == nullptr) return;
    const int h = part->getProperties().getWithDefault ("height", 20); part->setBounds (getWidth() - partWidth - 10, (getHeight() - h) / 2, partWidth, h);
}
void SettingRow::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    if (heading)
    {
        drawText (g, label, { 10, h - 20, w * 0.6f, 14 }, 10, hot, juce::Justification::centredLeft, true);
        const float at = 10 + textWidth (label, 10, true) + 10; drawText (g, help, { at, h - 20, w - at - 12, 14 }, 10, violet, juce::Justification::centredRight);
        g.setColour (volt); g.fillRect (8.0f, h - 3, w - 16, 1.0f); return;
    }
    if (stripe) { g.setColour (cobalt.withAlpha (0.13f)); g.fillRect (4.0f, 0.0f, w - 8, h); }
    if (const auto live = getProperties()["text"].toString(); live.isNotEmpty()) drawText (g, live, { w * 0.3f, 7, w * 0.7f - 12, 14 }, 10, hot, juce::Justification::centredRight, true);
    drawText (g, label, { 12, 7, w - (float) partWidth - 30, 14 }, 10, ice, juce::Justification::centredLeft, true);
    words.draw (g, { 12, 24, (float) wordsWidth, h - 24 });
}

// ------------------------------------------------------------------ Panel
const char* SettingsPanel::pageName (int p) { static const char* n[] = { "General", "Oscillators", "Voices", "MIDI and keys", "Audio and CPU", "Interface" }; return n[p]; }

SettingsPanel::SettingsPanel (Ui& u, Host h) : Ticking (u), ui (u), host (std::move (h))
{
    getProperties().set ("menuStage", true);              // its menus open in this window
    addAndMakeVisible (titleArea);
    for (int i = 0; i < numPages; ++i) { auto* b = tabs.add (new Action (pageName (i), "", [this, i] { show (i); })); addAndMakeVisible (b); }
    close = std::make_unique<Action> ("X", "Close", [this] { host.close(); }); close->setTitle ("Close settings");
    done = std::make_unique<Action> ("Done", "Close this window.", [this] { host.close(); });
    resetPage = std::make_unique<Action> ("Reset this page", "", [this] { for (auto& r : rows) if (r->reset) r->reset(); say ("This page is back to its defaults. Sounds are not changed."); });
    resetAll = std::make_unique<Action> ("Reset everything", "", [this]
    {
        if (! sure) { sure = true; resetAll->setButtonText ("Really reset?"); return; }
        sure = false; resetAll->setButtonText ("Reset everything");
        for (auto* key : { "intro", "introSound", "matrixView", "typeToPlay", "typeToPlayApp" }) ui.proc.settings().removeValue (key);
        ui.proc.prefs->resetAll(); ui.playFromKeyboard (ui.proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone);
        show (current); say ("Every setting of this computer is back to its default. Sounds, presets and tuning are not changed.");
    });
    for (auto* b : { close.get(), done.get(), resetPage.get(), resetAll.get() }) addAndMakeVisible (b);
    view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (14); addAndMakeVisible (view);
    show (general);
}
SettingRow& SettingsPanel::add (const juce::String& label, const juce::String& help, std::unique_ptr<juce::Component> c, int width)
{
    rows.push_back (std::make_unique<SettingRow> (label, help, std::move (c), width)); auto& r = *rows.back();
    r.stripe = rows.size() > 1 && ! rows[rows.size() - 2]->heading ? 1 - rows[rows.size() - 2]->stripe : 0;
    list.addAndMakeVisible (r); return r;
}
void SettingsPanel::head (const juce::String& name, const juce::String& where) { add (name, where, nullptr, 0).heading = true; }

void SettingsPanel::toggle (const juce::String& label, const juce::String& help, std::function<bool()> get, std::function<void (bool)> set, bool def, bool local)
{
    auto b = std::make_unique<juce::ToggleButton>(); auto* raw = b.get(); b->setWantsKeyboardFocus (false); b->getProperties().set ("inWell", true);
    b->onClick = [raw, set] { set (raw->getToggleState()); raw->setButtonText (raw->getToggleState() ? "On" : "Off"); };
    auto& r = add (label, help, std::move (b), 180);       // begins where the lists begin
    r.refresh = [raw, get] { const bool on = get(); raw->setToggleState (on, juce::dontSendNotification); raw->setButtonText (on ? "On" : "Off"); };
    if (local) r.reset = [set, def] { set (def); };
    r.refresh();
}
void SettingsPanel::toggle (const juce::String& label, const juce::String& help, const char* key, int def)
{
    toggle (label, help, [this, key] { return ui.proc.prefs->get (key) != 0; }, [this, key] (bool on) { ui.proc.prefs->set (key, on); }, def != 0);
}
void SettingsPanel::choice (const juce::String& label, const juce::String& help, const juce::StringArray& names, std::function<int()> get, std::function<void (int)> set, int def, bool local)
{
    auto b = std::make_unique<MenuBox> (ui); auto* raw = b.get(); b->addItemList (names, 1); b->onChange = [raw, set] { set (raw->getSelectedItemIndex()); };
    auto& r = add (label, help, std::move (b), 180);
    r.refresh = [raw, get] { if (const int i = get(); i != raw->getSelectedItemIndex()) raw->setSelectedItemIndex (i, juce::dontSendNotification); };
    if (local) r.reset = [set, def] { set (def); };
    r.refresh();
}
void SettingsPanel::choice (const juce::String& label, const juce::String& help, const char* key, const juce::StringArray& names, const std::vector<int>& values, int def)
{
    auto at = [values] (int v) { for (size_t i = 0; i < values.size(); ++i) if (values[i] == v) return (int) i; return -1; };
    choice (label, help, names, [this, key, at] { return at (ui.proc.prefs->get (key)); }, [this, key, values] (int i) { if (i >= 0) ui.proc.prefs->set (key, values[(size_t) i]); }, at (def));
}
void SettingsPanel::number (const juce::String& label, const juce::String& help, const char* key, Stepper::Range range, int def, std::function<juce::String (double)> name)
{
    auto s = std::make_unique<Stepper> (range, [this, key] { return (double) ui.proc.prefs->get (key); }, [this, key] (double v) { ui.proc.prefs->set (key, juce::roundToInt (v)); }, std::move (name)); auto* raw = s.get();
    auto& r = add (label, help, std::move (s), 180); r.refresh = [raw] { raw->refresh(); }; r.reset = [this, key, def] { ui.proc.prefs->set (key, def); };
}
void SettingsPanel::param (const juce::String& label, const juce::String& help, const juce::String& id)
{
    auto* p = ui.proc.apvts.getParameter (id);
    if (dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr) { add (label, help, std::make_unique<Choice> (ui, id), 180); return; }
    if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) { add (label, help, std::make_unique<Toggle> (ui, id, "On"), 56); return; }
    if (auto* n = dynamic_cast<juce::AudioParameterInt*> (p))
    {
        auto s = std::make_unique<Stepper> (Stepper::Range { (double) n->getRange().getStart(), (double) n->getRange().getEnd(), 1 }, [this, id] { return (double) ui.proc.value (id); }, [this, id] (double v) { ui.proc.beginEdit(); ui.proc.setValue (id, (float) v); }); auto* raw = s.get();
        add (label, help, std::move (s), 180).refresh = [raw] { raw->refresh(); }; return;
    }
    struct ValueBar : juce::Component                     // a fader lying down, with its value beside it
    {
        ValueBar (Ui& u, const juce::String& id) : knob (u, id, "", Knob::Bar), p (*u.proc.apvts.getParameter (id)) { addAndMakeVisible (knob); }
        void resized() override { knob.setBounds (getLocalBounds().withTrimmedRight (50)); }
        void paint (juce::Graphics& g) override { drawText (g, shown, getLocalBounds().removeFromRight (48).toFloat(), 10, hot, juce::Justification::centredRight, true); }
        void refresh() { if (const auto now = p.getCurrentValueAsText(); now != shown) { shown = now; repaint(); } }
        Knob knob; juce::RangedAudioParameter& p; juce::String shown;
    };
    auto k = std::make_unique<ValueBar> (ui, id); auto* raw = k.get(); raw->refresh(); auto& r = add (label, help, std::move (k), 180); r.refresh = [raw] { raw->refresh(); };
}
void SettingsPanel::actions (const juce::String& label, const juce::String& help, std::vector<std::pair<juce::String, std::function<void()>>> all)
{
    struct Buttons : juce::Component { juce::OwnedArray<Action> b; void resized() override { auto r = getLocalBounds(); const int w = (r.getWidth() - 4 * (b.size() - 1)) / b.size(); for (auto* x : b) { x->setBounds (r.removeFromLeft (w)); r.removeFromLeft (4); } } };
    auto c = std::make_unique<Buttons>(); int width = 0; for (auto& [name, fn] : all) { c->addAndMakeVisible (c->b.add (new Action (name, "", fn))); width = juce::jmax (width, (int) textWidth (name, 10, true) + 20); }
    add (label, help, std::move (c), juce::jmax (180, width * (int) all.size() + 4 * ((int) all.size() - 1)));
}

void SettingsPanel::show (int p)
{
    if (current != p) view.setViewPosition (0, 0);
    current = p; rows.clear(); build (p); sure = false; resetAll->setButtonText ("Reset everything");
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == p, juce::dontSendNotification);
    layout(); repaint();
}

// Every row does something. What a control on the main window already does well is not repeated here, apart from a few
// values that belong next to their options.
void SettingsPanel::build (int p)
{
    auto& s = ui.proc.settings(); auto store = [this] (const char* key, const juce::var& v) { ui.proc.settings().setValue (key, v); ui.proc.settings().saveIfNeeded(); };
    const char* here = "This computer, every sound"; const char* patch = "Saved with the sound"; const char* project = "Saved with the project";
    auto note = [] (double v) { return juce::MidiMessage::getMidiNoteName ((int) v * 12, true, true, 4); };
    switch (p)
    {
        case general:
            head ("Help and controls", here);
            toggle ("Help on controls", "A short explanation appears when the mouse rests on something.", "tooltips", 1);
            choice ("Help appears", "How long to wait before showing it.", "tooltipDelay", { "Quickly", "Normally", "After a while" }, { 0, 1, 2 }, 1);
            choice ("Values on knobs", "When a knob shows its value in place of its name.", "readouts", { "Under the mouse", "Always", "Only while turning", "Never" }, { 0, 1, 2, 3 }, 0);
            choice ("Modulation on knobs", "Strong: a colored range, a moving light and a tag with the source's name. Discreet: a thin range and the moving mark only.", "modView", { "Strong", "Discreet" }, { 0, 1 }, 0);
            choice ("Double-click a knob", "Everything a knob can do is also in its right-click menu.", "doubleClick", { "Resets it", "Types a value", "Does nothing" }, { 0, 1, 2 }, 0);
            choice ("Mouse wheel on knobs", "Turn this off if you scroll past the plugin and change things by accident.", "wheel", { "Off", "Normal", "Fine" }, { 0, 1, 2 }, 1);
            choice ("Dragging a knob", "How far the mouse travels for the full range. Hold Shift for fine control at any setting.", "dragSpeed", { "Slow and exact", "Normal", "Fast" }, { 0, 1, 2 }, 1);
            head ("Sounds", here);
            toggle ("Ask before replacing changes", "Asks first when you load, step to, randomize or reset a sound while the present one has changes you have not saved. Undo works either way.", "confirmLoad", 0);
            choice ("When the host stops", "What happens to notes and effects when playback stops.", "transportStop", { "Notes ring on", "Release all notes", "Silence everything" }, { 0, 1, 2 }, 0);
            actions ("Starting sound", juce::String ("What Init and every new instance begin with. ") + (Processor::defaultPatchFile().existsAsFile() ? "You have set your own." : "At the moment it is the plain factory sound."),
                     { { "Use this sound", [this] { const auto r = ui.proc.saveDefaultPatch(); show (current); say (r.wasOk() ? "Init and new instances now start from this sound." : r.getErrorMessage()); } }, { "Factory", [this] { Processor::defaultPatchFile().deleteFile(); show (current); say ("Init and new instances start from the plain sound again."); } } });
            actions ("Preset folder", "Where your own presets are kept, for backing up and sharing.", { { "Open preset folder", [] { auto f = PresetBank::folder (Kind::Patch).getParentDirectory(); f.createDirectory(); f.revealToUser(); } } });
            head ("Introduction", here);
            choice ("Show intro", "The opening animation.", { "Once per DAW session", "Every time the window opens", "Never" }, [&s] { const auto v = s.getValue ("intro", "session"); return v == "always" ? 1 : v == "never" ? 2 : 0; }, [store] (int i) { store ("intro", i == 1 ? "always" : i == 2 ? "never" : "session"); }, 0);
            toggle ("Intro sound", "Plays through the plugin's own output.", [&s] { return s.getBoolValue ("introSound", true); }, [store] (bool on) { store ("introSound", on); }, true);
            actions ("Play intro now", "", { { "Play", [this] { host.playIntro(); } } });
            break;

        case oscillators:
            head ("Quality", here);
            choice ("Oscillator 1", "Draft reads the wavetable without smoothing between points. It saves CPU and adds a faint digital edge.", "draft1", { "High", "Draft" }, { 0, 1 }, 0);
            choice ("Oscillator 2", "Set for each oscillator, so a sub or noisy layer can run in draft.", "draft2", { "High", "Draft" }, { 0, 1 }, 0);
            head ("Waveform display", here);
            choice ("View", "The whole wavetable in perspective, or only the wave you hear.", "waveView", { "Wavetable, in depth", "Present wave, large" }, { 0, 1 }, 0);
            choice ("Detail", "Points on each wave and waves in the stack.", "waveDetail", { "Low", "Normal", "High" }, { 0, 1, 2 }, 1);
            head ("Sampler", here);
            choice ("Samples in projects and presets", "A copy inside the project always comes back, on any computer, but makes the project larger. Links are small and break when the files move.", "embed", { "Copy up to 24 MB, then link", "Always copy", "Always link" }, { 0, 1, 2 }, 0);
            head ("Pitch and noise", patch);
            param ("Oscillator 1 follows the keys", "At 100% it plays the notes. At 0% every key plays middle C, for drones and effects.", "o1_track");
            param ("Oscillator 2 follows the keys", "Set it apart from oscillator 1 for sync and FM sounds that change across the keyboard.", "o2_track");
            param ("Noise color", "From dull rumble to white. The same control as on the Oscillators tab.", "noise_colour");
            param ("Noise width", "At 0% both speakers get the same noise. At 100% each gets its own.", "noise_width");
            param ("Pitch drift", "Slow random movement of each voice. The Drift knob in the mixer.", "analog");
            head ("Tuning", project);
            {
                auto st = std::make_unique<Stepper> (Stepper::Range { 380, 500, 1, 1, " Hz" }, [this] { return ui.proc.tuning.a4; }, [this] (double v) { auto t = ui.proc.tuning; t.a4 = v; ui.proc.setTuning (t); }); auto* raw = st.get();
                add ("A4", "The pitch everything is tuned to. 440 Hz is standard.", std::move (st), 180).refresh = [raw] { raw->refresh(); };
            }
            actions ("Scale", ui.proc.tuning.cents.empty() ? juce::String ("Twelve equal steps. A Scala file (.scl) can set any other scale, starting from middle C.") : "Now: " + (ui.proc.tuning.name.isEmpty() ? juce::String ("a scale of your own") : ui.proc.tuning.name) + ", " + juce::String ((int) ui.proc.tuning.cents.size()) + " steps, starting from middle C.",
                     { { "Load file", [this]
                         {
                             chooser = std::make_unique<juce::FileChooser> ("Choose a Scala scale", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.scl", true, false, this);
                             chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = SafePointer<SettingsPanel> (this)] (const juce::FileChooser& c)
                             {
                                 if (safe == nullptr || c.getResult() == juce::File()) return;
                                 auto t = safe->ui.proc.tuning; const auto r = Processor::readScala (c.getResult().loadFileAsString(), t); t.name = c.getResult().getFileNameWithoutExtension();
                                 if (r.wasOk()) { safe->ui.proc.setTuning (t); safe->show (safe->current); }
                                 safe->say (r.wasOk() ? "Loaded " + t.name + "." : r.getErrorMessage());
                             });
                         } }, { "12 equal", [this] { auto t = ui.proc.tuning; t.cents.clear(); t.name = {}; ui.proc.setTuning (t); show (current); } } });
            actions ("New instances", "Use this tuning whenever the plugin is added to a project.", { { "Keep as default", [this] { ui.proc.setTuning (ui.proc.tuning, true); say ("New instances will use this tuning."); } } });
            break;

        case voices:
            head ("Playing", patch);
            param ("Polyphony", "Most notes at once in this sound. The Voices knob.", "polyphony");
            param ("When voices run out", "Which note gives way to a new one. Keep all ignores new notes instead.", "voice_steal");
            param ("Repeated notes", "Whether playing a note that is still ringing takes over its voice or adds another.", "voice_alloc");
            param ("Notes taking over a voice", "Carry on keeps the wave running, as an analog synth does. Start fresh cuts the old note and begins at the same point every time, so every kick has the same attack.", "voice_fresh");
            param ("Mono and Legato play", "Which of the held keys sounds in Mono and Legato.", "mono_priority");
            head ("Glide", patch);
            param ("Glide time", "Time to slide between notes. 0 switches it off. The Glide knob.", "glide");
            param ("Glide between", "Every note, or only notes that overlap.", "glide_mode");
            param ("Glide speed", "The same time for every interval, or longer slides for wider ones.", "glide_type");
            head ("Unison", patch);
            param ("Spacing", "How the stacked voices are spread in pitch. Tight center keeps a clear note inside a wide stack.", "uni_curve");
            param ("Stereo placement", "Alternate puts neighbors on opposite sides. Fan runs from left to right by pitch.", "uni_stereo");
            head ("Limits", here);
            number ("Most notes at once", "A ceiling for every sound, however high its own polyphony is.", "voiceLimit", { 1, 32, 1 }, 32);
            number ("Most unison voices", "A ceiling for each oscillator. Lower it on a slow computer: sounds keep their settings and get thinner.", "unisonLimit", { 1, 16, 1 }, 16);
            break;

        case midi:
            head ("MIDI input", here);
            choice ("Channel", "Listen to one channel only. MPE always uses all of them.", "channel", [] { juce::StringArray n { "All" }; for (int i = 1; i <= 16; ++i) n.add (juce::String (i)); return n; }(), [] { std::vector<int> v; for (int i = 0; i <= 16; ++i) v.push_back (i); return v; }(), 0);
            choice ("Velocity response", "Matches the plugin to your touch. Applies to notes that come in, not to the sequencer.", "velocity", { "Soft touch", "As played", "Firm touch", "Always full" }, { 0, 1, 2, 3 }, 1);
            toggle ("Sustain pedal", "Holds notes while the pedal (CC 64) is down.", "pedal", 1);
            toggle ("Mod wheel adds vibrato", "Only in sounds that do not use the wheel for something else.", "wheelVibrato", 0);
            toggle ("MPE", "For controllers that bend, press and slide each note on its own. Channel 1 is the master channel. Some hosts notice this after the project is reopened.", "mpe", 0);
            number ("MPE bend range", "In semitones, for single notes. Most MPE controllers use 48.", "mpeBend", { 1, 96, 1, 0, " semitones" }, 48);
            actions ("Learned controllers", "Right-click any knob to assign a hardware control to it.", { { "Forget all", [this] { ui.proc.clearAllLearned(); say ("No hardware control is assigned any more."); } } });
            head ("Wheel and velocity", patch);
            param ("Pitch bend up", "How far the wheel raises the pitch, in semitones. The Bend knob.", "bend");
            choice ("Pitch bend down", "How far it lowers the pitch. It can be the same or have a range of its own.", [] { juce::StringArray n { "Same as up" }; for (int i = 0; i <= 24; ++i) n.add (juce::String (i)); return n; }(), [this] { return (int) ui.proc.value ("bend_down") + 1; }, [this] (int i) { ui.proc.beginEdit(); ui.proc.setValue ("bend_down", (float) (i - 1)); }, 0, false);
            toggle ("Keep my pitch bend range", "Loading a sound leaves both ranges as they are, in place of using the sound's own.", "bendLock", 0);
            param ("Velocity to volume", "How much quieter soft notes are. The Velocity knob.", "vel_amp");
            head ("Computer keyboard and on-screen keys", here);
            toggle ("Play notes from the computer keyboard", "A to ; are the white keys, W to P the black ones. Leave it off to keep the host's own shortcuts working while this window is in front.", [this] { return ui.keysOn; }, [this] (bool on) { if (on != ui.keysOn) ui.playFromKeyboard (on); }, ui.proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone);
            number ("The A key plays", "Moves the computer keyboard up or down by octaves.", "typeOctave", { 1, 8, 1 }, 6, note);
            choice ("Velocity of on-screen keys", "Lower on the key is louder, or the same wherever you click. Typed notes use the fixed value too.", "keyVelocity", { "Where you click", "Always 64", "Always 100", "Always 127" }, { 0, 64, 100, 127 }, 0);
            break;

        case audio:
            head ("Oversampling", patch);
            param ("Oscillators and filters", "2x suits most sounds. 4x is cleanest for FM, sync and filter drive. The Quality menu.", "quality");
            head ("Quality and CPU", here);
            choice ("Distortion oversampling, at most", "Each distortion chooses its own. This is a ceiling for all of them.", "fxOver", { "1x, lightest", "2x", "4x", "8x, no limit" }, { 0, 1, 2, 3 }, 3);
            choice ("Engine Core", "High runs its resonators at twice the sample rate, which keeps high Drive clean.", "coreDouble", { "High", "Economy" }, { 1, 0 }, 1);
            toggle ("Best quality when exporting", "Ignores the savings above and uses at least 4x while the host renders to a file faster than real time. The export can then differ slightly from what you hear.", "exportBest", 0);
            choice ("Release tails", "Ends notes once they are nearly silent, so long releases use fewer voices.", "tail", { "Full length", "End below -60 dB", "End below -48 dB" }, { 0, 1, 2 }, 0);
            add ("Right now", "", nullptr, 0);
            break;

        case interface_:
            head ("Window", here);
            choice ("Size", "You can also drag the corner of the main window.", { "50%", "75%", "100%", "125%", "150%", "200%" }, [this] { int i = 0; for (int pc : { 50, 75, 100, 125, 150, 200 }) { if (std::abs (host.scale() - pc * 0.01) < 0.004) return i; ++i; } return -1; }, [this] (int i) { static const double all[] = { 0.5, 0.75, 1, 1.25, 1.5, 2 }; if (i >= 0) host.setScale (all[i]); }, 2, false);
            choice ("When it opens", "At the size you last used, or always at 100%.", "rememberSize", { "Last size", "100%" }, { 1, 0 }, 1);
            choice ("First tab", "What a new window shows.", "startTab", { "Oscillators", "Core", "Effects", "Sequencer", "Matrix", "The last one used" }, { 0, 4, 1, 2, 3, 5 }, 0);
            toggle ("Keyboard, wheels and macros", "The bar along the bottom. Hiding it makes the window shorter. Notes, macros and wheels still work from the host and your controller.", "showFooter", 1);
            choice ("Matrix opens as", "The same routes either way.", { "List", "Cables" }, [&s] { return s.getValue ("matrixView") == "cables" ? 1 : 0; }, [this, store] (int i) { store ("matrixView", i == 1 ? "cables" : "list"); ++ui.proc.prefs->changes; }, 0);
            head ("Movement", here);
            choice ("Animation", "Reduced stops everything that only decorates. Controls, meters and displays keep working.", "animation", { "As the system asks", "Full", "Reduced" }, { 0, 1, 2 }, 0);
            choice ("Engine Core sphere", "Pictures per second. Fewer save CPU while the Core tab is open.", "coreFrames", { "15, lightest", "30", "60, smoothest" }, { 0, 1, 2 }, 2);
            break;
        default: break;
    }
}

void SettingsPanel::layout()
{
    const int w = juce::jmax (260, view.getMaximumVisibleWidth()); int y = 2;
    for (int pass = 0; pass < 2; ++pass)                 // the scroll bar may appear and make the rows narrower
    {
        const int width = pass == 0 ? w : juce::jmax (260, view.getMaximumVisibleWidth()); y = 2;
        for (auto& r : rows) { const int h = r->heightFor (width); r->setBounds (0, y, width, h); y += h; }
        list.setSize (width, y + 6);
    }
}
void SettingsPanel::resized()
{
    auto r = getLocalBounds().reduced (4);
    auto title = r.removeFromTop (kTitleHeight - 4); close->setBounds (title.removeFromRight (24).reduced (0, 1)); titleArea.setBounds (title);
    r.reduce (6, 6);
    auto low = r.removeFromBottom (26); low.removeFromRight (8); done->setBounds (low.removeFromRight (74).withTrimmedTop (3)); resetPage->setBounds (low.removeFromLeft (104).withTrimmedTop (3)); low.removeFromLeft (4); resetAll->setBounds (low.removeFromLeft (110).withTrimmedTop (3));
    r.removeFromBottom (18);                             // messages
    auto side = r.removeFromLeft (124); for (auto* b : tabs) { b->setBounds (side.removeFromTop (28)); side.removeFromTop (3); }
    r.removeFromLeft (8); view.setBounds (r.reduced (3)); layout(); repaint();
}
void SettingsPanel::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat(); theme::page (g, all); window (g, all, "Settings", (float) kTitleHeight - 5);
    titleSlot (g, close->getBounds().toFloat().expanded (3, -1));
    const auto v = view.getBounds().toFloat().expanded (3); lcd (g, v); bevel (g, v, false, 2);
    const auto line = juce::Rectangle<float> (v.getX(), v.getBottom() + 3, v.getWidth(), 13);
    if (messageTicks > 0) drawText (g, message, line, 10, notice, juce::Justification::centredLeft);
    else drawText (g, "Changes apply at once.", line, 10, dim, juce::Justification::centredLeft);
}
void SettingsPanel::tick()
{
    if (messageTicks > 0 && --messageTicks == 0) { sure = false; resetAll->setButtonText ("Reset everything"); repaint(); }
    if (ui.frame % 5) return;
    for (auto& r : rows) if (r->refresh) r->refresh();
    if (current == audio) if (auto* r = row ("Right now")) { const auto now = "CPU " + juce::String (juce::roundToInt (ui.proc.cpuLoad() * 100)) + "%, " + juce::String (ui.proc.activeVoices()) + " voices, " + juce::String (ui.proc.getSampleRate() / 1000, 1) + " kHz, buffer " + juce::String (ui.proc.getBlockSize()); if (now != r->getProperties()["text"].toString()) { r->getProperties().set ("text", now); repaint (getLocalArea (r, r->getLocalBounds())); r->repaint(); } }
}

// ----------------------------------------------------------------- Window
SettingsWindow::SettingsWindow (Ui& u, SettingsPanel::Host h, juce::Component& over, double scale)
    : ResizableWindow ("Hypertrance settings", true), panel (u, h), ui (u), close (h.close), zoom (juce::jlimit (0.75, 2.0, scale))
{
    setLookAndFeel (&over.getLookAndFeel()); setOpaque (true); setBackgroundColour (ground);
    Component::addAndMakeVisible (panel); panel.toBack(); panel.titleArea.addMouseListener (this, false); panel.titleArea.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setResizable (true, false); setResizeLimits (juce::roundToInt (520 * zoom), juce::roundToInt (320 * zoom), juce::roundToInt (1100 * zoom), juce::roundToInt (1000 * zoom));
    grip = std::make_unique<juce::ResizableCornerComponent> (this, getConstrainer()); Component::addAndMakeVisible (*grip); grip->setAlwaysOnTop (true);
    auto& s = u.proc.settings(); int w = s.getIntValue ("settingsWidth", 720), hh = s.getIntValue ("settingsHeight", 560);
    centreAroundComponent (&over, juce::roundToInt (w * zoom), juce::roundToInt (hh * zoom));
    setAlwaysOnTop (true); setVisible (true);             // hosts keep their plugin windows in front of their own, so this has to do the same
}
SettingsWindow::~SettingsWindow()
{
    panel.titleArea.removeMouseListener (this);
    auto& s = ui.proc.settings(); s.setValue ("settingsWidth", juce::roundToInt (getWidth() / zoom)); s.setValue ("settingsHeight", juce::roundToInt (getHeight() / zoom)); s.saveIfNeeded();
    setLookAndFeel (nullptr);
}
void SettingsWindow::resized()
{
    ResizableWindow::resized();
    panel.toBack();                                       // behind the edges that resize the window
    if (grip != nullptr) grip->setBounds (getLocalBounds().removeFromBottom (juce::roundToInt (16 * zoom)).removeFromRight (juce::roundToInt (16 * zoom)));
    panel.setTransform (juce::AffineTransform::scale ((float) zoom)); panel.setBounds (0, 0, juce::roundToInt (getWidth() / zoom), juce::roundToInt (getHeight() / zoom));
}
bool SettingsWindow::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey) { close(); return true; } return ResizableWindow::keyPressed (k); }
void SettingsWindow::mouseDown (const juce::MouseEvent& e) { if (e.eventComponent == &panel.titleArea) dragger.startDraggingComponent (this, e.getEventRelativeTo (this)); }
void SettingsWindow::mouseDrag (const juce::MouseEvent& e) { if (e.eventComponent == &panel.titleArea) dragger.dragComponent (this, e.getEventRelativeTo (this), nullptr); }
} // namespace ht
