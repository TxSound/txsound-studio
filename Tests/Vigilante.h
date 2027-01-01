#pragma once
// Ninguna prueba se queda esperando a que alguien pulse Aceptar, ni para siempre:
//  - un aviso (de JUCE o de Windows) que nadie cierra en «gracia» ms se cierra solo, y la prueba falla con su titulo;
//  - pasado el tiempo maximo, dice donde estaba el hilo principal y sale con el codigo 4. TXS_LIMITE=segundos lo cambia;
//  - los programas que abra la prueba (whisper, buscador de plugins) se cierran con ella.
// Se crea en el hilo principal, con JUCE ya en marcha.
#include "Comun.h"
#include "Pila.h"
#include <atomic>
#include <set>
#include <thread>

struct Vigilante : private juce::Timer
{
    static constexpr int codigoLimite = 4;
    static inline std::atomic<int> gracia { 8000 }, cerrados { 0 };
    static inline std::atomic<bool> esperados { false };        // en la prueba del propio vigilante no cuentan como fallo

    explicit Vigilante (int segundos)
    {
        if (const int s = juce::SystemStats::getEnvironmentVariable ("TXS_LIMITE", "0").getIntValue(); s > 0) segundos = s;

       #if JUCE_WINDOWS
        if (auto trabajo = CreateJobObjectW (nullptr, nullptr))
        {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION i {};
            i.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject (trabajo, JobObjectExtendedLimitInformation, &i, sizeof (i));
            AssignProcessToJobObject (trabajo, GetCurrentProcess());        // no se suelta: se cierra al acabar el programa
        }

        DuplicateHandle (GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &principal, 0, FALSE, DUPLICATE_SAME_ACCESS);
        idPrincipal = GetCurrentThreadId();
       #endif

        hilo = std::thread ([this, segundos] { vigilar (segundos); });
        startTimer (200);
    }

    ~Vigilante() override
    {
        stopTimer();
        salir = true;
        hilo.join();
    }

private:
    static void apuntar (const juce::String& titulo)
    {
        ++cerrados;
       #if JUCE_WINDOWS
        if (juce::SystemStats::getEnvironmentVariable ("TXS_PILAS", {}).isNotEmpty()) imprimirHilos();
       #endif
        std::printf ("%s  aviso que nadie cerraba: %s\n", esperados ? "cerrado" : "FALLO", titulo.toRawUTF8());
    }

    static juce::String textoDe (juce::AlertWindow& a)
    {
        if (auto h = a.getAccessibilityHandler()) return " | " + h->getTitle().replaceCharacter ('\n', ' ') + " | " + h->getDescription().replaceCharacter ('\n', ' ');
        return {};
    }

    // Los de JUCE. El reloj sigue en marcha aunque el aviso tenga su propio bucle
    void timerCallback() override
    {
        auto* c = juce::ModalComponentManager::getInstance()->getModalComponent (0);
        auto* aviso = dynamic_cast<juce::AlertWindow*> (c);

        if (aviso == nullptr)       { visto = nullptr; return; }
        if (visto.getComponent() != aviso)         { if (juce::SystemStats::getEnvironmentVariable ("TXS_AVISOS", {}).isNotEmpty() && antes == aviso) std::printf ("      otro aviso en la misma direccion, a los %d ms\n", (int) (juce::Time::getMillisecondCounter() - desde)); antes = visto = aviso; desde = juce::Time::getMillisecondCounter(); return; }
        if (juce::Time::getMillisecondCounter() - desde < (juce::uint32) gracia.load()) return;

        apuntar (aviso->getName() + textoDe (*aviso));
        if (! esperados) ++fallos;
        visto = nullptr;
        aviso->exitModalState (0);
        aviso->setVisible (false);
    }

    void vigilar (int segundos)
    {
        const auto inicio = juce::Time::getMillisecondCounter();
       #if JUCE_WINDOWS
        std::map<HWND, juce::uint32> abiertos;
       #endif

        while (! salir)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (100));
            const auto ahora = juce::Time::getMillisecondCounter();

           #if JUCE_WINDOWS
            // Los de Windows (abrir archivo, cuadros de mensaje): tienen su bucle y el reloj de JUCE puede no llegar
            std::set<HWND> hay;
            EnumThreadWindows (idPrincipal, [] (HWND h, LPARAM p) -> BOOL
            {
                wchar_t clase[32] {};
                GetClassNameW (h, clase, 32);
                if (IsWindowVisible (h) && juce::String (clase) == "#32770") reinterpret_cast<std::set<HWND>*> (p)->insert (h);
                return TRUE;
            }, (LPARAM) &hay);

            std::erase_if (abiertos, [&] (auto& a) { return hay.count (a.first) == 0; });
            for (auto h : hay)
                if (auto [i, nuevo] = abiertos.try_emplace (h, ahora); ! nuevo && ahora - i->second >= (juce::uint32) gracia.load())
                {
                    wchar_t titulo[200] {};
                    GetWindowTextW (h, titulo, 200);
                    apuntar (juce::String (titulo));
                    if (! esperados) juce::MessageManager::callAsync ([] { ++fallos; });
                    PostMessageW (h, WM_CLOSE, 0, 0);
                    i->second = ahora;
                }
           #endif

            if (ahora - inicio >= (juce::uint32) segundos * 1000)
            {
                std::printf ("FALLO  tiempo maximo: %d s sin acabar. El hilo principal estaba en:\n", segundos);
                std::fflush (stdout);
               #if JUCE_WINDOWS
                SuspendThread (principal);
                CONTEXT c {};
                c.ContextFlags = CONTEXT_FULL;
                GetThreadContext (principal, &c);
                EXCEPTION_RECORD r {};
                EXCEPTION_POINTERS p { &r, &c };

                // Si el hilo parado tuviera cogido algo que hace falta para la pila, sale igual
                std::thread ([] { std::this_thread::sleep_for (std::chrono::seconds (10)); TerminateProcess (GetCurrentProcess(), codigoLimite); }).detach();
                imprimirPila (&p);
                std::fflush (stdout);
                TerminateProcess (GetCurrentProcess(), codigoLimite);
               #endif
                std::_Exit (codigoLimite);
            }
        }
    }

    juce::Component::SafePointer<juce::AlertWindow> visto;
    void* antes = nullptr;       // solo para comparar
    juce::uint32 desde = 0;
    std::atomic<bool> salir { false };
    std::thread hilo;
   #if JUCE_WINDOWS
    HANDLE principal = nullptr;
    DWORD idPrincipal = 0;
   #endif
};

/** «vigilante»: que cierre los dos tipos de aviso. «vigilante limite»: no acaba nunca; tiene que salir con el codigo 4. */
inline int pruebasVigilante (bool limite)
{
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    if (limite) for (;;) esperar (1000);

    Vigilante::gracia = 700;
    Vigilante::esperados = true;
    auto medir = [&] (std::function<void()> f) { const auto t = juce::Time::getMillisecondCounter(); f(); esperar (300); return (int) (juce::Time::getMillisecondCounter() - t); };

    const int uno = medir ([] { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Aviso de prueba", "Sin nadie que lo cierre"); });
    ver (Vigilante::cerrados == 1 && uno < 5000, "vigilante: un aviso de Studio se cierra solo", juce::String (uno) + " ms");
    ver (juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0, "vigilante: y no queda nada delante");
   #if JUCE_WINDOWS
    const int dos = medir ([] { MessageBoxW (nullptr, L"Sin nadie que lo cierre", L"Aviso de Windows", MB_OK); });
    ver (Vigilante::cerrados == 2 && dos < 5000, "vigilante: uno de Windows, tambien", juce::String (dos) + " ms");
   #endif
    Vigilante::esperados = false;
    Vigilante::gracia = 8000;
    return fallos;
}
