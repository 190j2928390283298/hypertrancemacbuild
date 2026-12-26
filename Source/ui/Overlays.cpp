#include "Overlays.h"
#include "Skin.h"

namespace ht
{
using namespace theme;

static void panel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title) { skin().dialog (g, r, title); }

// ---------------------------------------------------------------- Browser
Browser::Browser (Ui& u, Kind k, const juce::String& un, std::function<void()> fn)
    : ui (u), kind (k), unit (un), close (std::move (fn)),
      save ("Save", k == Kind::Patch ? "Save this sound under this name. The sequencer pattern is saved on its own, from the Sequencer tab."
                                    : "Save the current settings under this name. An existing user preset with the same name is replaced.", [this]
      {
          const auto r = ui.bank.save (kind, name.getText(), categoryBox.getText(), tags.getText(), unit);
          const auto n = name.getText();
          refresh(); say (r, "Saved " + n + ".");
      }),
      rename ("Rename", "Rename the selected user preset to the name above.", [this]
      {
          if (const auto* s = selected()) { const auto r = ui.bank.rename (*s, name.getText()); refresh(); say (r, "Renamed."); }
      }),
      remove ("Delete", "Move the selected user preset to the bin.", [this]
      {
          const auto* s = selected();
          if (s == nullptr) return;
          if (! confirmDelete) { confirmDelete = true; remove.setButtonText ("Confirm delete"); return; }
          const bool ok = ui.bank.remove (*s);
          refresh(); say (ok ? juce::Result::ok() : juce::Result::fail ("Could not delete that file."), "Deleted.");
      }),
      pattern ("Load its pattern", "This sound has a sequence written for it. Your own sequence stays until you press this. Undo brings it back.", [this]
      {
          if (const auto* s = selected()) say (ui.bank.loadPattern (*s) ? juce::Result::ok() : juce::Result::fail ("That pattern could not be loaded."), "Pattern loaded. Hold a key to play it.");
      }),
      folder ("Open folder", "Show your preset files, for backing up or sharing.", [this] { auto f = PresetBank::folder (kind, unit); f.createDirectory(); f.revealToUser(); }),
      done ("Done", "Close the browser and keep this preset.", [this] { close(); })
{
    for (auto* e : { &search, &name, &categoryBox, &tags }) { addAndMakeVisible (e); e->setFont (text (10, true)); e->setIndents (7, juce::roundToInt ((24 - text (10, true).getHeight()) * 0.5f)); }
    search.setTextToShowWhenEmpty ("Search names and tags", theme::faint);
    name.setTextToShowWhenEmpty ("Name", theme::faint); categoryBox.setTextToShowWhenEmpty ("Category", theme::faint); tags.setTextToShowWhenEmpty ("Tags, separated by commas", theme::faint);
    search.onTextChange = [this] { filter(); };
    search.onEscapeKey = [this] { close(); };
    if (kind == Kind::Patch) { name.setText (ui.proc.presetName, false); name.applyColourToAllText (theme::hot, false); }
    list.setRowHeight (18); list.getViewport()->setScrollBarThickness (14);
    addAndMakeVisible (list); list.addMouseListener (&watch, true);
    for (auto* b : { &save, &rename, &remove, &folder, &done }) addAndMakeVisible (b);
    addChildComponent (pattern);
    setWantsKeyboardFocus (true);
    refresh();
}

void Browser::refresh()
{
    all = ui.bank.list (kind, unit);
    categories = { "All", "Favourites", "User" };
    for (const auto& p : all)
    {
        const auto parent = p.category.upToFirstOccurrenceOf ("/", false, false);
        categories.addIfNotAlreadyThere (parent);
        if (parent != p.category && ! categories.contains (p.category))              // keep each group's members together below it
        {
            int at = categories.indexOf (parent) + 1;
            while (at < categories.size() && categories[at].startsWith (parent + "/")) ++at;
            categories.insert (at, p.category);
        }
    }
    categoryButtons.clear();
    for (const auto& c : categories)
    {
        auto* b = categoryButtons.add (new juce::TextButton (c.fromLastOccurrenceOf ("/", false, false)));
        b->setComponentID (c);
        b->setClickingTogglesState (false); b->setWantsKeyboardFocus (false);
        b->onClick = [this, c] { category = c; filter(); };
        addAndMakeVisible (b);
    }
    if (! categories.contains (category)) category = "All";
    filter();
    resized();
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
    pattern.setVisible (kind == Kind::Patch && s != nullptr && ui.bank.hasPattern (*s));
    if (s == nullptr || loading) return;
    if (kind == Kind::Patch && ui.replacing) { ui.replacing ([safe = juce::Component::SafePointer<Browser> (this)] { if (safe != nullptr) safe->take(); }); return; }
    take();
}
void Browser::take()
{
    const auto* s = selected(); if (s == nullptr) return;
    ui.bank.load (kind, *s, unit); if (kind == Kind::Core) ui.proc.setValue ("core_on", 1);
    name.setText (s->name, false); categoryBox.setText (s->category, false); tags.setText (s->tags.joinIntoString (", "), false);
    status = {}; repaint();
}
void Browser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.x < 34 && row < (int) shown.size()) { ui.bank.toggleFavourite (kind, shown[(size_t) row].name); list.repaintRow (row); }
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
    drawText (g, p.name, { 58, 0, 190, H }, 10, ice.interpolatedWith (onAccent, lamp), juce::Justification::centredLeft, true);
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
bool Browser::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }

void Browser::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (60, 26);
    const char* titles[] = { "Patches", "Oscillator presets", "Effects chains", "Patterns", "Effect presets", "" };
    panel (g, r, titles[(int) kind]);
    lcd (g, list.getBounds().toFloat().expanded (3));
    if (shown.empty()) drawText (g, category == "Favourites" ? "No favourites yet. Click a star to add one." : category == "User" ? "Nothing saved yet. Name your sound on the right and press Save." : "Nothing matches that search.",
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
    auto left = in.removeFromLeft (128);
    for (auto* b : categoryButtons) b->setBounds (left.removeFromTop (22).withTrimmedLeft (b->getComponentID().containsChar ('/') ? 14 : 0));
    in.removeFromLeft (10);
    const auto right = in.removeFromRight (232);
    in.removeFromRight (12);
    list.setBounds (in.reduced (3));
    const int x = right.getX(), y0 = right.getY() + 26;
    name.setBounds (x, y0, 232, 24); categoryBox.setBounds (x, y0 + 28, 232, 24); tags.setBounds (x, y0 + 56, 232, 24);
    save.setBounds (x, y0 + 88, 232, 24);
    rename.setBounds (x, y0 + 114, 115, 22); remove.setBounds (x + 117, y0 + 114, 115, 22);
    pattern.setBounds (x, right.getBottom() - 52, 232, 24);
    folder.setBounds (x, right.getBottom() - 24, 232, 24);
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
    add ("Normalise", "Raise this frame to full level.", [this] { eachSample ([] (float* d) { float m = 1.0e-6f; for (int i = 0; i < N; ++i) m = juce::jmax (m, std::abs (d[i])); for (int i = 0; i < N; ++i) d[i] /= m; }); });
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
