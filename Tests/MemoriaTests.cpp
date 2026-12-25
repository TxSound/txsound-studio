// «TxStudioUiTests memoria» (0.58): que Studio no se quede con mas memoria cuanto mas se usa.
// Hace lo mismo muchas veces y compara la memoria privada del proceso entre la primera mitad (que llena caches) y la segunda.
#include "Tarjeta.h"
#include "engine/AafImport.h"
#include "engine/Autosave.h"
#include "engine/StudioEngine.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "engine/VideoFile.h"
#include "ui/MainComponent.h"
#if JUCE_WINDOWS
 #include <windows.h>
 #include <psapi.h>
#endif

using namespace txs;

namespace
{
double megas()
{
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX p {};
    p.cb = sizeof (p);
    if (GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &p, sizeof (p))) return (double) p.PrivateUsage / 1048576.0;
   #endif
    return 0.0;
}

int objetos()       // ventanas, pinceles, imagenes de Windows y otros
{
   #if JUCE_WINDOWS
    DWORD n = 0;
    GetProcessHandleCount (GetCurrentProcess(), &n);
    return (int) (n + GetGuiResources (GetCurrentProcess(), GR_GDIOBJECTS) + GetGuiResources (GetCurrentProcess(), GR_USEROBJECTS));
   #else
    return 0;
   #endif
}

void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Repite algo y mira cuanto crece en la segunda mitad. */
template <class F> void repetir (const char* que, int veces, double tope, F f)
{
    const double a = megas();
    double mitad = 0.0;
    int objetosMitad = 0;

    for (int i = 0; i < veces; ++i)
    {
        f (i);
        if (i + 1 == veces / 2) { esperar (300); mitad = megas(); objetosMitad = objetos(); }
    }

    esperar (300);
    const double z = megas();
    const int o = objetos();
    ver (z - mitad < tope && o - objetosMitad < veces / 4 + 20, que,
         juce::String (veces) + " veces: " + juce::String (a, 0) + " -> " + juce::String (mitad, 0) + " -> " + juce::String (z, 0) + " MB; objetos " + juce::String (objetosMitad) + " -> " + juce::String (o));
}
} // namespace

int pruebasMemoria()
{
    const char* app = "TxSound Studio Pruebas Memoria";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-memoria-" + juce::Uuid().toString());
    dir.createDirectory();
    const juce::File datos (juce::String::fromUTF8 (TXS_TEST_DATA));

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        Autosave::setMinutes (studio.getEngine(), 0.0);

        const auto tono = escribir (dir.getChildFile ("tono.wav"), 60.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });
        juce::File sesiones[2];
        for (int i = 0; i < 2; ++i)
        {
            studio.createSession (i == 0 ? "Uno" : "Dos", "voz", "25", 0);
            for (auto t : TrackHelpers::getAudioTracks (*studio.getEdit()))
                t->insertWaveClip ("tono", tono, { { seg (0.0), seg (60.0) }, {} }, false);
           #if TXS_FFMPEG
            juce::String error;
            if (auto v = VideoFile::open (datos.getChildFile ("numerado.mov"), error)) Video::add (*studio.getEdit(), datos.getChildFile ("numerado.mov"), v->info(), 0.0);
           #endif
            studio.saveSession();
            sesiones[i] = studio.getSessionFile();
        }

        repetir ("memoria: abrir y cerrar proyectos con audio y video", 80, 25.0, [&] (int i)
        {
            studio.openSession (sesiones[i % 2]);
            studio.getEdit()->getTransport().play (false);
            esperar (120);
        });

        studio.openSession (sesiones[0]);
        {
            Tarjeta tarjeta (studio.getEngine());
            auto& tr = studio.getEdit()->getTransport();
            tr.ensureContextAllocated (true);
            esperar (200);
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            commands.invokeDirectly (Cmd::videoWindow, false);
            // A 3 veces el tiempo real: 30 s son minuto y medio de reproduccion
            repetir ("memoria: reproducir con video y medidores", 20, 15.0, [&] (int)
            {
                tr.setPosition (seg (0.0));
                if (! tr.isPlaying()) tr.play (false);
                esperar (1500);
            });
            tr.stop (false, false);
            commands.invokeDirectly (Cmd::videoWindow, false);
            tarjeta.stopThread (2000);
        }
        studio.closeSession();

        juce::Array<juce::File> aafs;
        for (const auto& f : juce::RangedDirectoryIterator (datos.getChildFile ("aaf"), false, "*.aaf")) aafs.add (f.getFile());
        repetir ("memoria: leer un AAF tras otro", 200, 15.0, [&] (int i)
        {
            Aaf::Document d;
            Aaf::read (aafs[i % aafs.size()], {}, d);
        });

        main.removeFromDesktop();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
