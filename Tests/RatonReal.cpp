// Las pruebas mueven un raton simulado sobre una ventana visible. Si alguien usa el PC mientras tanto, su raton se
// colaba entre dos pasos de un arrastre y la prueba fallaba. En este hilo, los mensajes del raton real se descartan.
#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>

static LRESULT CALLBACK descartar (int code, WPARAM w, LPARAM l)    { return code >= 0 ? 1 : CallNextHookEx (nullptr, code, w, l); }

void ignorarRatonReal()     { SetWindowsHookExW (WH_MOUSE, descartar, nullptr, GetCurrentThreadId()); }
#else
void ignorarRatonReal() {}
#endif
