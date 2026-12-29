// «TxStudioUiTests plugins [carpeta]» (0.50): desactivar plugins y buscarlos sin que uno malo pare la busqueda.
#include "engine/QuietErrors.h"
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/PluginScan.h"
#include "engine/PluginTypes.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/PluginManagerPanel.h"
#include "ui/PluginBrowser.h"
#include "ui/PluginShots.h"
#include "ui/PluginWindow.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 20000)
{
    for (int t = 0; t < ms; t += 50) { if (f()) return true; esperar (50); }
    return f();
}

juce::PluginDescription ficha (const char* nombre, const char* marca, const juce::String& archivo, int id)
{
    juce::PluginDescription d;
    d.name = d.descriptiveName = juce::String::fromUTF8 (nombre);
    d.manufacturerName = marca;
    d.pluginFormatName = "VST3";
    d.category = "Fx";
    d.fileOrIdentifier = archivo;
    d.uniqueId = d.deprecatedUid = id;
    return d;
}
/** Como el de Studio: los plugins se miran en otro proceso. */
struct MotorAparte : public MotorPruebas
{
    bool canScanPluginsOutOfProcess() override { return true; }
};
} // namespace

/** El proceso aparte que mira los plugins, hecho con este mismo programa. Con TXS_CUELGA no contesta nunca. */
bool procesoDePlugins (const juce::String& orden)
{
    if (! orden.contains ("PluginScan")) return false;
    if (juce::SystemStats::getEnvironmentVariable ("TXS_CUELGA", {}).isNotEmpty()) { te::PluginManager::startChildProcessPluginScan (orden); juce::Thread::sleep (120000); return true; }
    if (! te::PluginManager::startChildProcessPluginScan (orden)) return false;
    juce::MessageManager::getInstance()->runDispatchLoop();
    return true;
}

int pruebasPlugins (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Plugins";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-plugins-") + juce::Uuid().toString());
    dir.createDirectory();

    {
        StudioEngine studio (app);
        auto& engine = studio.getEngine();
        auto& known = engine.getPluginManager().knownPluginList;
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        auto archivo = [&dir] (const char* n) { return dir.getChildFile (juce::String (n) + ".vst3").getFullPathName(); };

        const auto shell = archivo ("Shell");
        for (auto& d : { ficha ("Reverb grande", "Casa A", shell, 1), ficha ("Compresor", "Casa A", shell, 2), ficha ("Filtro", "Casa B", archivo ("Filtro"), 3) }) known.addType (d);

        // --- Uno a uno, aunque compartan archivo
        PluginShelf::disable (engine, ficha ("Compresor", "Casa A", shell, 2));
        ver (PluginShelf::available (engine).size() == 2 && ! PluginShelf::isDisabled (engine, ficha ("Reverb grande", "Casa A", shell, 1)), "plugins: se desactiva uno, no los demas de su archivo");
        PluginShelf::disableFile (engine, shell, PluginShelf::Why::crashed);
        ver (PluginShelf::available (engine).size() == 1, "plugins: con el archivo entero, todos los que trae");
        PluginShelf::enable (engine, shell);
        ver (PluginShelf::available (engine).size() == 2 && engine.getPropertyStorage().getPropertiesFile().getValue ("txPluginsOff").contains ("Compresor"), "plugins: se vuelve a activar, y queda guardado");

        // --- La busqueda: uno bien, uno que falla, uno que se cuelga y otro bien
        std::atomic<bool> parar { false };
        engine.getPluginManager().abortCurrentPluginScan = [&parar] { parar = true; };
        const juce::StringArray cuatro { archivo ("Bueno"), archivo ("Falla"), archivo ("Cuelga"), archivo ("Ultimo") };

        PluginManagerPanel panel (ctx);
        panel.setLookAndFeel (&main.getLookAndFeel());
        panel.setBounds (0, 0, 760, 600);
        auto& busca = panel.getScan();
        int n = 10;
        busca.look = [&] (const juce::String& f, juce::OwnedArray<juce::PluginDescription>& found)
        {
            parar = false;
            const auto nombre = PluginShelf::nameOf (f);
            if (nombre == "Falla") return false;
            if (nombre == "Cuelga") { while (! parar) juce::Thread::sleep (5); return false; }
            auto d = ficha (nombre.toRawUTF8(), "Casa C", f, ++n);
            known.addType (d);
            found.add (new juce::PluginDescription (d));
            return true;
        };
        PluginScan::Result r;
        bool fin = false;
        busca.onFinished = [&] (const PluginScan::Result& x) { r = x; fin = true; };
        const int limite = std::exchange (PluginScan::limitSeconds, 1);
        busca.start (true, cuatro);
        ver (hasta ([&] { return fin; }), "plugins: la busqueda termina aunque uno se cuelgue");
        ver (r.found.size() == 2 && r.failed.size() == 2 && r.failed[0].name == "Falla" && r.failed[0].why == PluginShelf::Why::crashed && r.failed[1].name == "Cuelga" && r.failed[1].why == PluginShelf::Why::hung,
             "plugins: dice cual ha fallado y cual se ha colgado", juce::String (r.found.size()) + " " + juce::String ((int) r.failed.size()));
        const auto aviso = PluginManagerPanel::describe (r);
        ver (aviso.contains ("Falla") && aviso.contains ("Cuelga") && aviso.contains (tx::T ("desactivados")), "plugins: y el aviso los nombra", aviso);
        ver (PluginShelf::isDisabled (engine, archivo ("Cuelga")), "plugins: quedan desactivados");

        // --- Saltar y cancelar
        PluginScan::limitSeconds = 60;
        PluginShelf::enable (engine, archivo ("Cuelga"));
        fin = false;
        busca.start (true, { archivo ("Cuelga"), archivo ("Ultimo") });
        esperar (300);
        busca.skip();
        ver (hasta ([&] { return fin; }) && r.failed.size() == 1 && r.failed[0].why == PluginShelf::Why::skipped && ! r.cancelled, "plugins: se puede saltar el que tarda");
        PluginShelf::enable (engine, archivo ("Cuelga"));
        fin = false;
        busca.start (true, { archivo ("Cuelga"), archivo ("Ultimo") });
        esperar (300);
        busca.cancel();
        ver (hasta ([&] { return fin; }) && r.cancelled && r.failed.empty() && ! PluginShelf::isDisabled (engine, archivo ("Cuelga")), "plugins: cancelar no desactiva a nadie");

        // --- La lista
        PluginShelf::disableFile (engine, archivo ("Falla"), PluginShelf::Why::crashed);
        panel.setFilter ({}, 0);
        const int todos = (int) panel.shown().size();
        panel.setFilter ({}, 2);
        ver ((int) panel.shown().size() == 2 && todos >= 6, "plugins: la lista ensena los desactivados", juce::String (todos) + " " + juce::String ((int) panel.shown().size()));
        panel.setFilter ("casa b", 0);
        ver (panel.shown().size() == 1 && panel.shown()[0].on, "plugins: busca por fabricante");
        panel.setEnabled (0, false);
        ver (panel.shown().size() == 1 && ! panel.shown()[0].on && PluginShelf::isDisabled (engine, ficha ("Filtro", "Casa B", archivo ("Filtro"), 3)), "plugins: quitar la marca lo desactiva");
        panel.setFilter ({}, 0);

        if (capturas != juce::File())
        {
            auto f = capturas.getChildFile ("95-plugins.png");
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), s);
        }
        panel.setLookAndFeel (nullptr);
        PluginScan::limitSeconds = limite;

        // --- Uno desactivado en una sesion: no se carga y conserva lo suyo
        studio.setSessionsFolder (dir);
        ver (studio.createSession ("Con plugin", "voz", "25", 0).wasOk(), "plugins: sesion");
        auto& e = *studio.getEdit();
        auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, ficha ("Filtro", "Casa B", archivo ("Filtro"), 3));
        ver (p != nullptr && dynamic_cast<te::ExternalPlugin&> (*p).isMissing(), "plugins: en una sesion, desactivado no se carga");
        p = nullptr;

        // --- El navegador con imagenes (0.53)
        {
            auto sinte = ficha ("Sinte", "Casa D", archivo ("Sinte"), 40);
            sinte.isInstrument = true;
            sinte.category = "Instrument|Synth";
            known.addType (sinte);
            auto* pista = TrackHelpers::getAudioTracks (e).getFirst();
            te::AudioTrack* elegida = pista;
            PluginBrowser nav (ctx, [&elegida] { return elegida; }, [] {});
            nav.setLookAndFeel (&main.getLookAndFeel());
            nav.setBounds (0, 0, 780, 560);
            const auto que = [&] { return nav.shown().joinIntoString (", "); };
            const int todos2 = nav.shown().size();
            ver (nav.shown().contains ("Sinte") && nav.shown().contains ("Reverb grande") && ! nav.shown().contains ("Filtro"), "navegador: efectos e instrumentos, sin los desactivados", que());
            nav.setGroup (PluginBrowser::Group::instruments);
            ver (nav.shown() == juce::StringArray ("Sinte"), "navegador: solo instrumentos", que());
            nav.setGroup (PluginBrowser::Group::basics);
            const int basicos = nav.shown().size();
            ver (basicos > 5 && basicos < todos2, "navegador: solo los basicos", que());
            nav.setGroup (PluginBrowser::Group::all);
            nav.setFilter ({}, "Casa A");
            ver (nav.shown() == juce::StringArray ("Reverb grande"), "navegador: por fabricante, sin el que esta desactivado", que());
            nav.setFilter ({}, {}, PluginTypes::of ("Fx|Reverb", {}, false));
            const auto reverbs = nav.shown();
            ver (reverbs.size() >= 1 && reverbs.size() < todos2, "navegador: por tipo de efecto", que());

            // Poner uno: detras de los que haya, con su ventana, y se deshace
            const int antes = TrackHelpers::getInserts (pista->pluginList).size();
            const auto fotos = PluginShots::folder (engine);
            nav.setFilter ({}, "TxSound", PluginTypes::of ("Fx|Dynamics", {}, false));
            nav.setGroup (PluginBrowser::Group::basics);
            nav.choose (0);
            auto puestos = TrackHelpers::getInserts (pista->pluginList);
            ver (puestos.size() == antes + 1, "navegador: doble clic lo pone en la pista elegida", que());

            if (puestos.size() == antes + 1)
            {
                te::Plugin::Ptr nuevo (puestos.getLast());
                const auto id = PluginShots::idOf (*nuevo);
                ver (hasta ([&] { return PluginShots::has (engine, id); }, 9000), "navegador: la imagen se saca sola al abrirlo");
                const auto foto2 = PluginShots::get (engine, id);
                ver (foto2.isValid() && foto2.getWidth() <= 480 && ! PluginShots::isBlank (foto2), "navegador: y no esta vacia", juce::String (foto2.getWidth()) + "x" + juce::String (foto2.getHeight()));
                ver (nav.numPictures() >= 1, "navegador: su ficha la lleva");
                nav.setGroup (PluginBrowser::Group::all);
                nav.setFilter ({});

                if (capturas != juce::File())
                {
                    auto f = capturas.getChildFile ("97-navegador-plugins.png");
                    f.deleteFile();
                    juce::FileOutputStream s (f);
                    juce::PNGImageFormat().writeImageToStream (nav.createComponentSnapshot (nav.getLocalBounds()), s);
                }

                PluginWindow::closeAll();
                esperar (300);
                nuevo = nullptr;
                puestos.clear();
                e.getUndoManager().undo();
                ver (TrackHelpers::getInserts (pista->pluginList).size() == antes, "navegador: se deshace");
                PluginShots::forget (engine, id);
                ver (! PluginShots::has (engine, id), "navegador: se puede pedir otra imagen");
            }

            // Arrastrar, y lo que no se puede
            const auto uno = PluginCatalog::find (engine, "basic:" + juce::String (Basics::all().front()->type));
            ver (uno && PluginCatalog::isDrag (PluginCatalog::dragOf (*uno)) && PluginCatalog::dropped (engine, PluginCatalog::dragOf (*uno))->id == uno->id && ! PluginCatalog::isDrag ("otra cosa"), "navegador: lo arrastrado se reconoce");
            ver (uno && PluginCatalog::put (ctx, *uno, nullptr).isNotEmpty(), "navegador: sin pista, lo dice");
            for (auto& x : PluginCatalog::all (engine))
                if (x.instrument) ver (PluginCatalog::put (ctx, x, nullptr, true).isNotEmpty(), "navegador: un instrumento no va al master");
            for (int i = TrackHelpers::getInserts (pista->pluginList).size(); i < TrackHelpers::maxInserts; ++i)
                TrackHelpers::insertPluginAt (pista->pluginList, Basics::create (e, Basics::all().front()->type), i, false);
            ver (uno && PluginCatalog::put (ctx, *uno, pista).isNotEmpty() && TrackHelpers::getInserts (pista->pluginList).size() == TrackHelpers::maxInserts, "navegador: con los cinco inserts llenos, lo dice");
            PluginWindow::closeAll();
            nav.setLookAndFeel (nullptr);
            fotos.deleteRecursively();
        }

        studio.closeSession();
        engine.getPropertyStorage().getPropertiesFile().clear();
    }

    // --- De verdad, con otro proceso: un plugin de TxSound de los instalados, un archivo que no es un plugin, y uno que no contesta
    {
        te::Engine engine (app, nullptr, std::make_unique<MotorAparte>());
        engine.getPluginManager().setUsesSeparateProcessForScanning (true);
        engine.getPluginManager().knownPluginList.clear();
        juce::File bueno ("C:/Program Files/Common Files/VST3/TxSound Smooth.vst3");
        auto malo = dir.getChildFile ("Roto.vst3");
        malo.replaceWithText ("esto no es un plugin");
        ver (QuietErrors::isOn(), "plugins: sin ventanas de Windows que esperen un clic");
        PluginScan busca (engine);
        PluginScan::Result r;
        bool fin = false;
        busca.onFinished = [&] (const PluginScan::Result& x) { r = x; fin = true; };

        if (bueno.exists())
        {
            busca.start (true, { malo.getFullPathName(), bueno.getFullPathName() });
            ver (hasta ([&] { return fin; }, 40000) && ! r.found.isEmpty() && engine.getPluginManager().knownPluginList.getNumTypes() > 0, "plugins: en otro proceso, encuentra uno de verdad", r.found.joinIntoString (","));

           #if JUCE_WINDOWS
            _putenv_s ("TXS_CUELGA", "1");
            const int limite = std::exchange (PluginScan::limitSeconds, 3);
            fin = false;
            busca.start (true, { bueno.getFullPathName() });
            ver (hasta ([&] { return fin; }, 40000) && r.failed.size() == 1 && r.failed[0].why == PluginShelf::Why::hung, "plugins: y si el proceso no contesta, se corta",
                 juce::String ((int) r.failed.size()) + " " + (r.failed.empty() ? juce::String() : PluginShelf::text (r.failed[0].why)) + " encontrados " + r.found.joinIntoString (",") + (r.cancelled ? " cancelada" : ""));
            _putenv_s ("TXS_CUELGA", "");
            PluginScan::limitSeconds = limite;
            PluginShelf::enable (engine, bueno.getFullPathName());
            fin = false;
            busca.start (true, { bueno.getFullPathName() });
            ver (hasta ([&] { return fin; }, 40000) && r.failed.empty() && engine.getPluginManager().knownPluginList.getNumTypes() > 0, "plugins: la siguiente busqueda vuelve a ir bien");
           #endif
        }
        else
            std::printf ("       (sin TxSound Smooth instalado: no se prueba el proceso aparte)\n");

        engine.getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
