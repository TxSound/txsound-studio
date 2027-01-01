#include "PlayKey.h"
#include "MainKey.h"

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
    std::function<int (const juce::KeyPress&)> wanted;
    std::function<void (int)> run;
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

    /** La barra, las de funcion y las del teclado numerico. */
    static juce::KeyPress keyOf (const MSG& m)
    {
        const int w = (int) m.wParam;
        const int code = w == VK_SPACE ? juce::KeyPress::spaceKey
                       : w >= VK_F1 && w <= VK_F12 ? juce::KeyPress::F1Key + (w - VK_F1)
                       : w >= VK_NUMPAD0 && w <= VK_NUMPAD9 ? juce::KeyPress::numberPad0 + (w - VK_NUMPAD0)
                       : w == VK_MULTIPLY ? juce::KeyPress::numberPadMultiply : 0;
        int mods = 0;
        if (GetKeyState (VK_CONTROL) < 0) mods |= juce::ModifierKeys::ctrlModifier;
        if (GetKeyState (VK_SHIFT) < 0)   mods |= juce::ModifierKeys::shiftModifier;
        if (GetKeyState (VK_MENU) < 0)    mods |= juce::ModifierKeys::altModifier;
        return code != 0 ? juce::KeyPress (code, juce::ModifierKeys (mods), 0) : juce::KeyPress();
    }

    /** El boton de Intro o de Esc de la ventana de Studio a la que llega la tecla. */
    static bool pressesMain (const MSG& m)
    {
        for (int i = 0; i < juce::ComponentPeer::getNumPeers(); ++i)
            if (auto* p = juce::ComponentPeer::getPeer (i); p != nullptr && (HWND) p->getNativeHandle() == m.hwnd)
                return MainKey::press (p->getComponent(), juce::KeyPress (m.wParam == VK_RETURN ? juce::KeyPress::returnKey : juce::KeyPress::escapeKey));
        return false;
    }

    int takes (const MSG& m) const
    {
        if (m.message != WM_KEYDOWN) return 0;
        const auto key = keyOf (m);
        return key.isValid() && (isOurs (m.hwnd) ? ! PlayKey::isBusy() : ! pluginWants (m)) ? wanted (key) : 0;
    }

    static LRESULT CALLBACK proc (int code, WPARAM removed, LPARAM l)
    {
        if (code == HC_ACTION && removed == PM_REMOVE && current != nullptr)
        {
            auto& m = *reinterpret_cast<MSG*> (l);

            if (m.message == WM_KEYDOWN && (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE) && (m.lParam & (1 << 30)) == 0
                 && GetKeyState (VK_CONTROL) >= 0 && GetKeyState (VK_SHIFT) >= 0 && GetKeyState (VK_MENU) >= 0 && pressesMain (m))
            {
                m.message = WM_NULL;
                m.wParam = 0;
                m.lParam = 0;
            }
            else if (const int order = current->takes (m); order != 0)
            {
                if ((m.lParam & (1 << 30)) == 0)                // la repeticion, al dejarla pulsada, no cuenta
                    juce::MessageManager::callAsync ([order, w = std::weak_ptr<bool> (current->alive)] { if (! w.expired() && current != nullptr) current->run (order); });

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

PlayKey::PlayKey (std::function<int (const juce::KeyPress&)> wanted, std::function<void (int)> run) : hook (std::make_unique<Hook>())
{
    hook->wanted = std::move (wanted);
    hook->run = std::move (run);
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
PlayKey::PlayKey (std::function<int (const juce::KeyPress&)>, std::function<void (int)>) {}
PlayKey::~PlayKey() {}
#endif

} // namespace txs
