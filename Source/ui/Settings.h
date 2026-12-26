// The settings window: a window of its own, opened by Options. Three kinds of settings live here, and every group says
// which it is: how the plugin behaves on this computer (Prefs.h), what is saved with the sound (parameters), and the
// tuning, which is saved with the project. Everything applies at once.
#pragma once
#include "Widgets.h"

namespace ht
{
// A number that can be typed, or stepped with two buttons.
class Stepper : public juce::Component
{
public:
    struct Range { double min, max, step; int decimals = 0; juce::String suffix = {}; };
    Stepper (Range, std::function<double()> get, std::function<void (double)> set, std::function<juce::String (double)> name = nullptr);
    void resized() override;
    void refresh();
    void paint (juce::Graphics&) override {}
private:
    Range range; std::function<double()> get; std::function<void (double)> set; std::function<juce::String (double)> name;
    juce::TextEditor box; Action less, more; double shown = -1.0e9;
    void type();
};

class SettingRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    SettingRow (const juce::String& label, const juce::String& help, std::unique_ptr<juce::Component> control, int controlWidth);
    void paint (juce::Graphics&) override;
    void resized() override;
    int heightFor (int width);
    const juce::String label;
    std::function<void()> refresh, reset;                 // reset: only for settings of this computer
    bool heading = false; int stripe = 0;
    juce::Component* control() const { return part.get(); }
private:
    juce::String help; std::unique_ptr<juce::Component> part; int partWidth;
    juce::TextLayout words; int wordsWidth = -1;
};

class SettingsPanel : public juce::Component, private Ticking
{
public:
    struct Host                                           // what only the editor can do
    {
        std::function<void()> close, playIntro;
        std::function<double()> scale; std::function<void (double)> setScale;
    };
    enum Page { general, oscillators, voices, midi, audio, interface_, numPages };
    static const char* pageName (int);
    SettingsPanel (Ui&, Host);
    void paint (juce::Graphics&) override;
    void resized() override;
    void show (int page);
    int page() const { return current; }
    const std::vector<std::unique_ptr<SettingRow>>& shownRows() const { return rows; }
    SettingRow* row (const juce::String& label) const { for (auto& r : rows) if (r->label == label) return r.get(); return nullptr; }
    static constexpr int kTitleHeight = 24;
    juce::Component titleArea;                            // the window moves when this is dragged
private:
    Ui& ui; Host host; int current = -1;
    juce::OwnedArray<Action> tabs; std::unique_ptr<Action> close, resetPage, resetAll, done;
    juce::Viewport view; juce::Component list; std::vector<std::unique_ptr<SettingRow>> rows;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message; int messageTicks = 0; bool sure = false;

    void say (const juce::String& s) { message = s; messageTicks = 150; repaint(); }
    void layout();
    void tick() override;
    void build (int page);
    SettingRow& add (const juce::String& label, const juce::String& help, std::unique_ptr<juce::Component>, int width);
    void head (const juce::String& name, const juce::String& where);
    void toggle (const juce::String& label, const juce::String& help, std::function<bool()> get, std::function<void (bool)> set, bool def, bool local = true);
    void toggle (const juce::String& label, const juce::String& help, const char* key, int def);
    void choice (const juce::String& label, const juce::String& help, const juce::StringArray& names, std::function<int()> get, std::function<void (int)> set, int def, bool local = true);
    void choice (const juce::String& label, const juce::String& help, const char* key, const juce::StringArray& names, const std::vector<int>& values, int def);
    void number (const juce::String& label, const juce::String& help, const char* key, Stepper::Range, int def, std::function<juce::String (double)> name = nullptr);
    void param (const juce::String& label, const juce::String& help, const juce::String& id);
    void actions (const juce::String& label, const juce::String& help, std::vector<std::pair<juce::String, std::function<void()>>>);
};

class SettingsWindow : public juce::ResizableWindow
{
public:
    SettingsWindow (Ui&, SettingsPanel::Host, juce::Component& over, double scale);
    ~SettingsWindow() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    bool keyPressed (const juce::KeyPress&) override;
    void userTriedToCloseWindow() override { close(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    SettingsPanel panel;
private:
    Ui& ui; std::function<void()> close; double zoom; juce::ComponentDragger dragger; std::unique_ptr<juce::ResizableCornerComponent> grip;
    int getDesktopWindowStyleFlags() const override { return juce::ComponentPeer::windowAppearsOnTaskbar | juce::ComponentPeer::windowHasDropShadow | juce::ComponentPeer::windowIsResizable; }
};
} // namespace ht
