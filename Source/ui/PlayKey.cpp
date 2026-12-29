#include "PlayKey.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs
{

static const juce::Identifier keepsKeysId ("txKeepsKeys");

void PlayKey::keepsKeys (juce::Component& c)        { c.getProperties().set (keepsKeysId, true); }

bool PlayKey::isBusy()
{
    if (auto modal = juce::Component::getCurrentlyModalComponent(); modal != nullptr && modal->getName() == "menu")
        return true;            // un menu: la barra elige la opcion

    auto focused = juce::Component::getCurrentlyFocusedComponent();

    if (auto text = dynamic_cast<juce::TextInputTarget*> (focused); text != nullptr && text->isTextInputActive())
        return true;

    for (auto c = focused; c != nullptr; c = c->getParentComponent())
        if (c->getProperties()[keepsKeysId])
            return true;

    return false;
}

#if JUCE_WINDOWS
struct PlayKey::Hook
{
    std::function<bool()> wanted;
    std::function<void()> toggle;
    HHOOK handle = nullptr;
    HWND typingIn = nullptr;            // ventana de un plugin en la que se acaba de escribir algo
    DWORD typedAt = 0;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    static inline Hook* current = nullptr;

    static constexpr DWORD typingMs = 5000;

    static juce::String classOf (HWND h)
    {
        wchar_t name[64] {};
        GetClassNameW (h, name, 64);
        return name;
    }

    static bool isOurs (HWND h)
    {
        for (int i = 0; i < juce::ComponentPeer::getNumPeers(); ++i)
            if (auto p = juce::ComponentPeer::getPeer (i); p != nullptr && (HWND) p->getNativeHandle() == h)
                return true;

        return false;
    }

    /** En una ventana que no es de Studio sino de un plugin: si la barra es para el. */
    bool pluginWants (const MSG& m) const
    {
        const auto root = GetAncestor (m.hwnd, GA_ROOT);

        if (! isOurs (root))
            return true;                                        // un dialogo de Windows, o una ventana propia del plugin

        const auto name = classOf (m.hwnd);

        if (name.startsWith ("JUCE_"))
            return true;                                        // si no la usa, la pasa a la ventana de Studio, y entonces si

        if (name.equalsIgnoreCase ("Edit") || name.startsWithIgnoreCase ("RichEdit"))
            return true;

        GUITHREADINFO info {};
        info.cbSize = sizeof (info);

        if (GetGUIThreadInfo (GetCurrentThreadId(), &info) && info.hwndCaret != nullptr)
            return true;

        // Un campo dibujado por el propio plugin no se distingue: se sabe porque se esta escribiendo en el
        return typingIn == m.hwnd && m.time - typedAt < typingMs;
    }

    void noticeTyping (const MSG& m)
    {
        const bool leaves = m.message == WM_LBUTTONDOWN || m.message == WM_RBUTTONDOWN
                             || (m.message == WM_KEYDOWN && (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE || m.wParam == VK_TAB));

        if (leaves)
            typingIn = nullptr;
        else if (m.message == WM_KEYDOWN && ((m.wParam >= 'A' && m.wParam <= 'Z') || (m.wParam >= '0' && m.wParam <= '9')
                                              || (m.wParam == VK_SPACE && typingIn == m.hwnd))
                  && GetKeyState (VK_CONTROL) >= 0 && ! isOurs (m.hwnd))
        {
            typingIn = m.hwnd;
            typedAt = m.time;
        }
    }

    bool takes (const MSG& m) const
    {
        if (m.message != WM_KEYDOWN || m.wParam != VK_SPACE || GetKeyState (VK_CONTROL) < 0 || GetKeyState (VK_SHIFT) < 0 || GetKeyState (VK_MENU) < 0)
            return false;

        return (isOurs (m.hwnd) ? ! PlayKey::isBusy() : ! pluginWants (m)) && wanted();
    }

    static LRESULT CALLBACK proc (int code, WPARAM removed, LPARAM l)
    {
        if (code == HC_ACTION && removed == PM_REMOVE && current != nullptr)
        {
            auto& m = *reinterpret_cast<MSG*> (l);

            if (current->takes (m))
            {
                if ((m.lParam & (1 << 30)) == 0)                // la repeticion, al dejarla pulsada, no cuenta
                    juce::MessageManager::callAsync ([w = std::weak_ptr<bool> (current->alive)] { if (! w.expired() && current != nullptr) current->toggle(); });

                m.message = WM_NULL;
                m.wParam = 0;
                m.lParam = 0;
            }
            else
            {
                current->noticeTyping (m);
            }
        }

        return CallNextHookEx (nullptr, code, removed, l);
    }
};

PlayKey::PlayKey (std::function<bool()> wanted, std::function<void()> toggle) : hook (std::make_unique<Hook>())
{
    hook->wanted = std::move (wanted);
    hook->toggle = std::move (toggle);
    Hook::current = hook.get();
    hook->handle = SetWindowsHookExW (WH_GETMESSAGE, Hook::proc, nullptr, GetCurrentThreadId());
}

PlayKey::~PlayKey()
{
    if (hook->handle != nullptr)
        UnhookWindowsHookEx (hook->handle);

    if (Hook::current == hook.get())
        Hook::current = nullptr;
}
#else
struct PlayKey::Hook {};
PlayKey::PlayKey (std::function<bool()>, std::function<void()>) {}
PlayKey::~PlayKey() {}
#endif

} // namespace txs
