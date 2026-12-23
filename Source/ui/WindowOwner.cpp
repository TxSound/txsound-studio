#include "WindowOwner.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs::WindowOwner
{

#if JUCE_WINDOWS
static HWND handle (juce::Component* c)
{
    auto p = c != nullptr ? c->getPeer() : nullptr;
    return p != nullptr ? (HWND) p->getNativeHandle() : nullptr;
}
#endif

void set (juce::Component& window, juce::Component* owner)
{
   #if JUCE_WINDOWS
    if (auto w = handle (&window); w != nullptr && w != handle (owner))
        SetWindowLongPtrW (w, GWLP_HWNDPARENT, (LONG_PTR) handle (owner));
   #else
    juce::ignoreUnused (window, owner);
   #endif
}

juce::Component* get (juce::Component& window)
{
   #if JUCE_WINDOWS
    if (auto w = handle (&window))
        if (auto o = GetWindow (w, GW_OWNER))
            for (int i = 0; i < juce::ComponentPeer::getNumPeers(); ++i)
                if (auto p = juce::ComponentPeer::getPeer (i); p != nullptr && (HWND) p->getNativeHandle() == o)
                    return &p->getComponent();
   #else
    juce::ignoreUnused (window);
   #endif
    return nullptr;
}

bool isAbove (juce::Component& a, juce::Component& b)
{
   #if JUCE_WINDOWS
    for (auto w = handle (&a); w != nullptr; w = GetWindow (w, GW_HWNDNEXT))
        if (w == handle (&b)) return true;
   #else
    juce::ignoreUnused (a, b);
   #endif
    return false;
}

} // namespace txs::WindowOwner
