// Asks the system whether it should move less. Kept apart because it needs the platforms' own headers.
#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#elif defined (__APPLE__)
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace ht::motion
{
bool systemReducesMotion();
bool systemReducesMotion()
{
   #if defined (_WIN32)
    BOOL animate = TRUE;                              // Settings > Accessibility > Visual effects > Animation effects
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && ! animate;
   #elif defined (__APPLE__)
    using GetObject = id (*) (id, SEL); using Ask = bool (*) (id, SEL); using Responds = bool (*) (id, SEL, SEL);      // System Settings > Accessibility > Display > Reduce motion
    const auto type = reinterpret_cast<id> (objc_getClass ("NSWorkspace"));
    if (type == nullptr) return false;
    const auto workspace = reinterpret_cast<GetObject> (objc_msgSend) (type, sel_registerName ("sharedWorkspace"));
    const auto question = sel_registerName ("accessibilityDisplayShouldReduceMotion");
    return workspace != nullptr && reinterpret_cast<Responds> (objc_msgSend) (workspace, sel_registerName ("respondsToSelector:"), question) && reinterpret_cast<Ask> (objc_msgSend) (workspace, question);
   #else
    return false;
   #endif
}
} // namespace ht::motion
