// Windows only, and plain Windows code. After a click the host keeps the keyboard, so that its transport and shortcuts go
// on working. Undo is the exception: while the last click was in this window, Ctrl+Z means this window. Otherwise the host
// would undo the last thing that it knows about, which is never a note but may well be the switch that turned the
// sequencer on. JUCE listens to the keys of a plugin in the same way (see juce_WindowsHooks_windows.cpp).
#pragma once
#include <functional>
#include <utility>
#include <vector>

namespace ht
{
class KeyHook
{
public:
    // `window`: the plugin's own window, asked for each time because it can be created anew.
    // `act`: gets true for redo, and says whether it took the key
    KeyHook (std::function<HWND()> window, std::function<bool (bool)> act) : own (std::move (window)), take (std::move (act))
    {
        all().push_back (this);
        if (hook() == nullptr) hook() = SetWindowsHookExW (WH_GETMESSAGE, heard, nullptr, GetCurrentThreadId());
    }
    ~KeyHook()
    {
        auto& a = all(); for (size_t i = 0; i < a.size(); ++i) if (a[i] == this) { a.erase (a.begin() + (std::ptrdiff_t) i); break; }
        if (a.empty() && hook() != nullptr) UnhookWindowsHookEx (std::exchange (hook(), nullptr));
    }
    KeyHook (const KeyHook&) = delete;
    KeyHook& operator= (const KeyHook&) = delete;

private:
    std::function<HWND()> own; std::function<bool (bool)> take;
    bool inUse = false;                                   // the last click was in here
    static std::vector<KeyHook*>& all() { static std::vector<KeyHook*> v; return v; }
    static HHOOK& hook() { static HHOOK h = nullptr; return h; }
    static bool held (int key) { return (GetKeyState (key) & 0x8000) != 0; }

    static LRESULT CALLBACK heard (int code, WPARAM removed, LPARAM data)
    {
        if (code == HC_ACTION && removed == PM_REMOVE) listen (*reinterpret_cast<MSG*> (data));
        return CallNextHookEx (hook(), code, removed, data);
    }
    static void listen (MSG& m)
    {
        switch (m.message)
        {
            case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK:
                for (auto* k : all()) { const auto w = k->own(); k->inUse = w != nullptr && (m.hwnd == w || IsChild (w, m.hwnd) != 0); }
                return;
            case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN:     // a title bar. That of the window the plugin is in changes nothing
                for (auto* k : all()) if (const auto w = k->own(); w == nullptr || IsChild (m.hwnd, w) == 0) k->inUse = false;
                return;
            case WM_KEYDOWN:
                if ((m.wParam == 'Z' || m.wParam == 'Y') && held (VK_CONTROL) && ! held (VK_MENU))
                    for (auto* k : all())
                        if (k->inUse && IsWindowVisible (k->own()) != 0 && k->take (m.wParam == 'Y' || held (VK_SHIFT))) { m.message = WM_NULL; m.wParam = 0; m.lParam = 0; return; }
                return;
            default: return;
        }
    }
};
} // namespace ht
