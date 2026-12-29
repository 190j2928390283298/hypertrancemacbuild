// JUCE can drop the focus among its own components, but the window it lives in keeps the system's. This returns
// that too, so that shortcuts, transport keys and the host's own virtual keyboard work straight after a click.
#include "HostKeys.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include "KeyHook.h"
#elif JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace ht
{
void giveKeyboardToHost (juce::Component& editor)
{
    if (auto* top = editor.getTopLevelComponent()) top->giveAwayKeyboardFocus();
    auto* peer = editor.getPeer();
    if (peer == nullptr) return;
   #if JUCE_WINDOWS
    const auto window = static_cast<HWND> (peer->getNativeHandle());
    if (const auto host = GetParent (window); host != nullptr && GetFocus() == window) SetFocus (host);
   #elif JUCE_MAC
    using Get = id (*) (id, SEL); using Set = BOOL (*) (id, SEL, id);
    const auto view = static_cast<id> (peer->getNativeHandle());
    const auto window = reinterpret_cast<Get> (objc_msgSend) (view, sel_registerName ("window"));
    if (window == nil || reinterpret_cast<Get> (objc_msgSend) (window, sel_registerName ("contentView")) == view) return;       // a window of our own: the standalone app
    if (reinterpret_cast<Get> (objc_msgSend) (window, sel_registerName ("firstResponder")) == view)
        reinterpret_cast<Set> (objc_msgSend) (window, sel_registerName ("makeFirstResponder:"), nil);
   #endif
}

// ------------------------------------------------------------------ Undo keys
#if JUCE_WINDOWS
struct UndoKeys::Native { KeyHook hook; };
#else
struct UndoKeys::Native {};                               // a Mac offers shortcuts to every view of the window in front, whoever has the keyboard
#endif

UndoKeys::UndoKeys (juce::Component& e, std::function<bool (bool)> f) : editor (e), act (std::move (f))
{
   #if JUCE_WINDOWS
    native.reset (new Native { { [this]() -> HWND { auto* p = editor.getPeer(); return p == nullptr ? nullptr : static_cast<HWND> (p->getNativeHandle()); }, [this] (bool redo) { return act (redo); } } });
   #endif
    moved();
}
UndoKeys::~UndoKeys() { if (top != nullptr) top->removeKeyListener (this); }
void UndoKeys::moved()
{
    auto* now = editor.getTopLevelComponent(); if (now == top.getComponent()) return;
    if (top != nullptr) top->removeKeyListener (this);
    top = now; now->addKeyListener (this);
}
bool UndoKeys::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    const auto m = k.getModifiers(); const int key = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
    if (! m.isCommandDown() || m.isAltDown() || (key != 'z' && key != 'y')) return false;
    return act (key == 'y' || m.isShiftDown());
}
} // namespace ht
