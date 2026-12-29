// Whose keyboard is it? The host's, unless something in this window is being typed into.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ht
{
void giveKeyboardToHost (juce::Component& editor);        // safe to call at any time, also when the host has it already

// Ctrl+Z, Ctrl+Shift+Z and Ctrl+Y (Cmd on a Mac) for as long as it lives, also while the host has the keyboard.
// `act` gets true for redo and says whether it took the key. If it did not, the host gets it.
class UndoKeys : private juce::KeyListener
{
public:
    UndoKeys (juce::Component& editor, std::function<bool (bool redo)> act);
    ~UndoKeys() override;
    void moved();                                         // the editor may be in another window now
private:
    juce::Component& editor; std::function<bool (bool)> act; juce::Component::SafePointer<juce::Component> top;
    struct Native; std::unique_ptr<Native> native;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
};
}
