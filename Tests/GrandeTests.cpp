// «TxStudioUiTests grande» (0.65.1): una sesion inventada de 60 pistas y 500 clips con plugins de Studio. Mide lo que tarda en abrirse, en
// pintarse al desplazarse, y cuanto ocupa el hilo de la interfaz con Edicion y con Mezcla a la vista.
// Solo usa funciones que ya habia en la 0.60, para poder compararla con versiones anteriores.
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/Routing.h"
#include "engine/StudioEngine.h"
#include "engine/TrackHelpers.h"
#include "ui/EditView.h"
#include "ui/MainComponent.h"
#if JUCE_WINDOWS
 #include <windows.h>
#endif

using namespace txs;

namespace
{
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
double ahora()                      { return juce::Time::getMillisecondCounterHiRes(); }

/** Milisegundos de procesador de este hilo: no cuentan lo que hagan otros programas. */
double cpu()
{
   #if JUCE_WINDOWS
    // GetThreadTimes va a saltos de 15,6 ms. Los ciclos no; se pasan a ms con un bucle que se cronometra una vez
    auto ciclos = [] { ULONG64 c = 0; QueryThreadCycleTime (GetCurrentThread(), &c); return (double) c; };
    static const double porMs = [&]
    {
        double m = 0.0;
        for (int i = 0; i < 5; ++i)
        {
            const double c = ciclos(), t = ahora();
            while (ahora() - t < 20.0) {}
            m = juce::jmax (m, (ciclos() - c) / (ahora() - t));
        }
        return m;
    }();
    return ciclos() / porMs;
   #else
    return ahora();
   #endif
}

template <class C> C* dentroDe (juce::Component& c)
{
    if (auto* t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto* t = dentroDe<C> (*h)) return t;
    return nullptr;
}

void mejor (double& m, double v)    { m = m < 0.0 ? v : juce::jmin (m, v); }

/** Lo pinta entero en memoria, sin la tarjeta grafica: asi todo el trabajo cuenta en este hilo. */
double pintar (juce::Component& c, const juce::File& donde = {})
{
    juce::Image i (juce::Image::RGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
    const double a = cpu();
    { juce::Graphics g (i); c.paintEntireComponent (g, false); }
    const double r = cpu() - a;
    if (donde != juce::File()) { donde.deleteFile(); juce::FileOutputStream o (donde); juce::PNGImageFormat().writeImageToStream (i, o); }
    return r;
}
} // namespace

int pruebasGrande (const juce::File& informe)
{
    constexpr int pistas = 60, clips = 500;
    const char* app = "TxSound Studio Pruebas Grande";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-grande-") + juce::Uuid().toString());
    dir.createDirectory();
    juce::String todo;
    auto dato = [&] (const char* que, double ms, double tope)
    {
        const auto s = juce::String (ms, 1) + " ms";
        todo << que << ";" << juce::String (ms, 1) << "\n";
        ver (ms >= 0.0 && ms <= tope, que, s + ", tope " + juce::String (tope, 0));
    };
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1920, 1040);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        studio.createSession ("Grande", "vacia", "25", 0);
        {
            auto& e = *studio.getEdit();
            juce::Array<juce::File> ondas;
            for (int i = 0; i < 10; ++i)
                ondas.add (escribir (studio.getSessionFile().getSiblingFile ("Audio").getChildFile ("onda" + juce::String (i) + ".wav"), 20.0,
                                     [i] (double t) { return 0.3f * (float) (std::sin (t * (900.0 + 300.0 * i)) * std::sin (t * 1.7)); }));
            auto* eco = Routing::addFxTrack (e, "Eco");
            juce::Array<te::AudioTrack*> grupos { Routing::addGroupTrack (e, "Dialogo"), Routing::addGroupTrack (e, "Musica"), Routing::addGroupTrack (e, "Efectos") };
            const auto tipos = Basics::all();
            juce::Array<te::AudioTrack*> ts;
            for (int i = 0; i < pistas - 4; ++i)
            {
                auto* t = TrackHelpers::addAudioTrack (e, i % 3 == 0, "Pista " + juce::String (i + 1));
                for (int k = 0; k < 3; ++k) TrackHelpers::insertPluginAt (t->pluginList, Basics::create (e, tipos[(size_t) (i + k) % tipos.size()]->type), k, false);
                Routing::addSend (*t, *eco);
                Routing::setOutput (*t, { Routing::Output::Type::group, grupos[i % 3]->itemID.toString(), {} });
                if (i % 2 == 0) for (int k = 0; k < 40; ++k) t->getVolumePlugin()->volParam->getCurve().addPoint (seg (k * 5.0), 0.5f + 0.01f * (float) (k % 10), 0.0f);
                ts.add (t);
            }
            for (int i = 0; i < clips; ++i)
            {
                const double a = (i / ts.size()) * 22.0 + (i % 5);
                ts[i % ts.size()]->insertWaveClip ("Clip " + juce::String (i + 1), ondas[i % ondas.size()], { zona (a, a + 15.0), {} }, false);
            }
            ver (te::getAudioTracks (e).size() == pistas, "grande: 60 pistas", juce::String (te::getAudioTracks (e).size()));
        }
        studio.saveSession();
        const auto f = studio.getSessionFile();
        studio.closeSession();

        double abrir = -1, primera = -1;
        for (int i = 0; i < 3; ++i)
        {
            studio.closeSession();
            esperar (300);
            const double a = ahora();
            const auto r = studio.openSession (f);
            mejor (abrir, ahora() - a);
            if (r.failed()) { ver (false, "grande: se abre", r.getErrorMessage()); return 1; }
            const double b = cpu();
            esperar (1500);
            mejor (primera, cpu() - b);
        }
        dato ("grande: abrir la sesion", abrir, 6000);
        dato ("grande: interfaz en el primer segundo y medio", primera, 1500);

        auto& e = *studio.getEdit();
        auto* vista = dentroDe<EditView> (main);
        esperar (3000);             // formas de onda
        auto captura = [&] (const char* n) { return informe != juce::File() ? informe.getSiblingFile (informe.getFileNameWithoutExtension() + n) : juce::File(); };
        auto quieta = [&] { double m = -1; for (int i = 0; i < 3; ++i) { const double a = cpu(); esperar (2000); mejor (m, (cpu() - a) / 2.0); } return m; };

        vista->zoomToFit();
        esperar (300);
        double pinta = -1;
        for (int i = 0; i < 5; ++i) mejor (pinta, pintar (*vista, i == 0 ? captura ("-edicion.png") : juce::File()));
        dato ("edicion: pintarla entera, toda la sesion a la vista", pinta, 400);

        // Desplazarse: el cursor va saltando y la vista detras
        for (int i = 0; i < 4; ++i) vista->zoom (1.5);
        double paso = 0.0;
        const int pasos = 30;
        for (int i = 0; i < pasos; ++i)
        {
            e.getTransport().setPosition (seg (6.0 * i));
            const double a = cpu();
            vista->revealCursor();
            esperar (1);
            pintar (*vista);
            paso += cpu() - a;
        }
        dato ("edicion: cada paso al desplazarse", paso / pasos, 120);
        dato ("edicion: rehacer la lista de pistas sin cambios", [&] { double m = -1; for (int i = 0; i < 10; ++i) { const double a = ahora(); vista->rebuildIfNeeded(); mejor (m, ahora() - a); } return m; }(), 15);
        dato ("edicion quieta: interfaz ocupada por segundo", quieta(), 350);

        const double m0 = cpu();
        commands.invokeDirectly (Cmd::toggleMixer, false);
        esperar (1000);
        dato ("mezcla: abrirla, y el primer segundo", cpu() - m0, 2500);
        dato ("mezcla quieta: interfaz ocupada por segundo", quieta(), 500);
        double mezclaPinta = -1;
        for (int i = 0; i < 5; ++i) mejor (mezclaPinta, pintar (main, i == 0 ? captura ("-mezcla.png") : juce::File()));
        dato ("mezcla: pintar la ventana entera", mezclaPinta, 500);

        studio.closeSession();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }
    dir.deleteRecursively();
    if (informe != juce::File()) informe.replaceWithText (todo);
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
