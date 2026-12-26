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
} // namespace ht
