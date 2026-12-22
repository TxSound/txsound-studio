#include "SyncKey.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs::SyncKey
{

bool fakeWindowsKey = false;
static bool ctrl = false;

void setProfile (const juce::String& id, const juce::String& basedOn)       { ctrl = id == "cubase" || basedOn == "cubase"; }
bool usesCtrl()                                                             { return ctrl; }

juce::String name()
{
    if (ctrl)
        return juce::String ("Ctrl");

   #if JUCE_WINDOWS
    return juce::String ("Windows");
   #else
    return juce::String ("Control");
   #endif
}

static bool systemKeyDown()
{
   #if JUCE_WINDOWS
    static bool masked = false;
    const bool down = ((GetAsyncKeyState (VK_LWIN) | GetAsyncKeyState (VK_RWIN)) & 0x8000) != 0;

    if (down && ! masked)
    {
        // Si entre pulsar y soltar Windows no hay otra tecla, se abre el menu Inicio: 0xE8 no la usa nadie
        keybd_event (0xE8, 0, 0, 0);
        keybd_event (0xE8, 0, KEYEVENTF_KEYUP, 0);
    }

    masked = down;
    return down;
   #elif JUCE_MAC
    return juce::ModifierKeys::currentModifiers.isCtrlDown();
   #else
    return false;
   #endif
}

bool isDown (const juce::ModifierKeys& m)
{
    return (ctrl && m.isCommandDown()) || fakeWindowsKey || systemKeyDown();
}

} // namespace txs::SyncKey
