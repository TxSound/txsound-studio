#include "PluginHosting.h"
#include "ui/Text.h"
#include "ui/TXLookAndFeel.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs::PluginHosting
{

using tx::T;

namespace
{
    int loading = 0;

    struct Notice : public juce::Component
    {
        explicit Notice (const juce::String& n) : name (n)
        {
            setOpaque (true);
            setSize (440, 92);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff1b1e23));
            g.setColour (txui::accent);
            g.drawRect (getLocalBounds(), 1);
            auto r = getLocalBounds().reduced (20, 14);
            g.setColour (txui::text);
            g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
            g.drawText (T ("Cargando ") + name + T ("…"), r.removeFromTop (28), juce::Justification::centredLeft, true);
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (13.5f));
            g.drawFittedText (T ("La primera vez, algunos instrumentos tardan más de un minuto. Mientras tanto, Studio no responde."), r, juce::Justification::topLeft, 2);
        }

        const juce::String name;
    };
}

bool isLoading()        { return loading > 0; }

void load (const juce::String& name, juce::Component* over, std::function<void()> work)
{
   #if JUCE_WINDOWS
    DisableProcessWindowsGhosting();        // si no, a los 5 s Windows tapa la ventana con una en blanco: «No responde»
   #endif

    auto notice = std::make_shared<Notice> (name);
    juce::Component::SafePointer<juce::Component> top (over != nullptr ? over->getTopLevelComponent() : nullptr);
    const auto centre = top != nullptr ? top->getScreenBounds().getCentre() : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea.getCentre();
    notice->setCentrePosition (centre.x, centre.y);
    notice->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    notice->setVisible (true);
    notice->toFront (false);
    ++loading;

    // Un respiro para que se pinte antes de que la interfaz se pare
    juce::Timer::callAfterDelay (60, [notice, work = std::move (work)]
    {
        if (auto p = notice->getPeer()) p->performAnyPendingRepaintsNow();
        work();
        --loading;
        notice->setVisible (false);
        notice->removeFromDesktop();
    });
}

void raiseDialogs()
{
   #if JUCE_WINDOWS
    struct Found { HWND dialog = nullptr; bool behind = false; } found;

    // De delante hacia atras: un aviso del sistema por debajo de una ventana de Studio
    EnumWindows ([] (HWND w, LPARAM p) -> BOOL
    {
        auto& f = *reinterpret_cast<Found*> (p);
        DWORD process = 0;
        GetWindowThreadProcessId (w, &process);
        if (process != GetCurrentProcessId() || ! IsWindowVisible (w)) return TRUE;

        wchar_t name[64] {};
        GetClassNameW (w, name, 63);
        if (wcscmp (name, L"#32770") == 0)      { f.dialog = w; return FALSE; }
        f.behind = true;
        return TRUE;
    }, reinterpret_cast<LPARAM> (&found));

    if (found.dialog != nullptr && found.behind && IsWindowEnabled (found.dialog) && juce::Process::isForegroundProcess())
    {
        SetWindowPos (found.dialog, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow (found.dialog);
    }
   #endif
}

void finishProcess (int exitCode)
{
   #if JUCE_WINDOWS
    std::fflush (nullptr);
    TerminateProcess (GetCurrentProcess(), (UINT) exitCode);
   #else
    juce::ignoreUnused (exitCode);
   #endif
}

} // namespace txs::PluginHosting
