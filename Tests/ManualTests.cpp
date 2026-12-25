// «TxStudioUiTests manual <carpeta>»: hace, con el programa de verdad, los pasos de docs/MANUAL-STUDIO.md, comprueba que salen
// y guarda las capturas. Si un paso deja de funcionar o cambia de nombre, falla aqui antes que en clase.
#include "Tarjeta.h"
#include "Vigilante.h"
#include "VozSintetica.h"
#include "engine/AafImport.h"
#include "engine/Autosave.h"
#include "engine/Basics.h"
#include "engine/ClipOps.h"
#include "engine/Exporter.h"
#include "engine/Markers.h"
#include "engine/Recorder.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/StudioEngine.h"
#include "engine/TrackGain.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "engine/VideoFile.h"
#include "engine/WorkProfile.h"
#include "ui/AafImportPanel.h"
#include "ui/ExportDialog.h"
#include "ui/MainComponent.h"
#include "ui/MeterStyle.h"
#include "ui/ReferenceSelector.h"
#include "ui/VideoWindow.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Como se ve en pantalla: los paneles no pintan su fondo, lo pone la ventana que los lleva. */
juce::Image conFondo (juce::Component& c)
{
    juce::Image i (juce::Image::RGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
    juce::Graphics g (i);
    g.fillAll (juce::Colour (0xff1b1e23));
    g.drawImageAt (c.createComponentSnapshot (c.getLocalBounds()), 0, 0);
    return i;
}

template <typename T> T* dentro (juce::Component& c, std::function<bool (T&)> f = {})
{
    for (auto h : c.getChildren())
    {
        if (! h->isVisible()) continue;
        if (auto t = dynamic_cast<T*> (h)) if (! f || f (*t)) return t;
        if (auto t = dentro<T> (*h, f)) return t;
    }
    return nullptr;
}
}

int pruebasManual (const juce::File& capturas, const juce::File& base)
{
    const char* app = "TxSound Studio Pruebas Manual";
    ajustesSinTarjeta (app);
    auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
    // La carpeta se ve en las capturas: se puede elegir una con un nombre corto, siempre que no exista
    auto dir = base != juce::File() && ! base.exists() ? base : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-manual-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));       // las capturas, sin nada de quien las hace
    const juce::File datos (juce::String::fromUTF8 (TXS_TEST_DATA));

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir.getChildFile ("Sesiones").createDirectory().wasOk() ? dir.getChildFile ("Sesiones") : dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 800);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        Autosave::setMinutes (studio.getEngine(), 0.0);
        auto foto = [&] (juce::Component& c, const char* n)
        {
            esperar (250);
            if (capturas == juce::File()) return;
            capturas.createDirectory();
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (conFondo (c), o);
        };
        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (*studio.getEdit())) if (t->getName() == u (n)) return t; return (te::AudioTrack*) nullptr; };
        auto orden = [&] (juce::CommandID id) { const bool ok = commands.invokeDirectly (id, false); esperar (120); return ok; };

        // Los nombres que cita el manual, tal como salen en los menus, y sus teclas
        juce::Array<juce::CommandID> todas;
        main.getAllCommands (todas);
        juce::StringArray nombres;
        for (auto id : todas)
        {
            juce::ApplicationCommandInfo info (id);
            main.getCommandInfo (id, info);
            nombres.add (info.shortName);
            juce::StringArray teclas;
            for (auto& k : commands.getKeyMappings()->getKeyPressesAssignedToCommand (id)) teclas.add (k.getTextDescription());
            std::printf ("       orden | %s | %s\n", info.shortName.toRawUTF8(), teclas.joinIntoString (", ").toRawUTF8());
        }

        // --- 1. Empezar
        // La plantilla avisa de que aqui no esta el Ducker instalado: es lo normal en esta prueba
        Vigilante::esperados = true;
        Vigilante::gracia = 200;
        foto (main, "01-inicio.png");
        ver (studio.createSession ("Mi primer spot", "spot", "25", 25 * 36000).wasOk(), "manual: sesion con la plantilla Spot de TV");
        auto& e = *studio.getEdit();
        auto loc = pista ("Locución"), mus = pista ("Música"), efe = pista ("Efectos");
        ver (loc != nullptr && mus != nullptr && efe != nullptr && pista ("Totales") != nullptr, "manual: trae sus pistas");
        if (loc == nullptr || mus == nullptr || efe == nullptr) return 1;
        esperar (1200);
        Vigilante::esperados = false;
        Vigilante::gracia = 8000;
        foto (main, "02-sesion.png");

        // --- 2. Grabar
        Tarjeta tarjeta (studio.getEngine());
        auto& tr = e.getTransport();
        tr.ensureContextAllocated (true);
        esperar (200);
        Tarjeta::velocidad = 1.0;
        auto voz = std::make_shared<Voz>();
        voz->trozos = { { 0.60, 1.00, -10, 0 }, { 1.10, 1.50, -12, 0 }, { 1.60, 2.00, -9, 0 }, { 2.60, 3.00, -14, 0 }, { 3.10, 3.60, -12, 0 }, { 3.70, 4.20, -10, 0 }, { 4.80, 5.30, -9, 0 }, { 5.40, 5.90, -11, 0 } };
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tarjeta.poner ([voz] (double t) { return (*voz) (t); });
        auto vista = dentro<EditView> (main);
        ver (vista != nullptr, "manual: la ventana de edicion");
        if (vista == nullptr) return 1;
        vista->selectTrack (loc);
        const auto entradas = TrackHelpers::getInputsFor (studio.getEngine(), false);
        ver (! entradas.isEmpty(), "manual: hay una entrada");
        if (! entradas.isEmpty()) TrackHelpers::assignInput (*loc, entradas.getFirst());
        TrackHelpers::setArmed (*loc, true);
        esperar (200);
        const auto error = studio.getRecorder()->press();
        esperar (4200);
        ver (error.isEmpty() && tr.isRecording(), "manual: grabando", error);
        foto (main, "03-grabando.png");
        esperar (2300);
        orden (Cmd::playStop);
        esperar (400);
        TrackHelpers::setArmed (*loc, false);
        auto toma = dynamic_cast<te::WaveAudioClip*> (loc->getClips().getFirst());
        ver (! tr.isRecording() && toma != nullptr && toma->getPosition().getLength().inSeconds() > 5.0, "manual: la toma queda en su pista");
        if (toma == nullptr) return 1;
        orden (Cmd::zoomToFit);
        main.createComponentSnapshot (main.getLocalBounds());
        esperar (1000);
        foto (main, "04-toma.png");
        studio.saveSession();
        ver (studio.getSessionFile().existsAsFile(), "manual: guardada");

        // --- 3. Editar
        const auto musica = escribir (dir.getChildFile ("musica.wav"), 12.0, [] (double t)
        {
            const double golpe = std::fmod (t, 0.5);
            return (float) (0.25 * std::exp (-golpe * 9.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * t) + 0.08 * std::sin (2.0 * juce::MathConstants<double>::pi * 330.0 * t));
        });
        te::WaveAudioClip* cm = mus->insertWaveClip ("musica", musica, { zona (0.0, 12.0), {} }, false).get();
        const auto golpe = escribir (dir.getChildFile ("golpe.wav"), 1.2, [] (double t) { return (float) (0.5 * std::exp (-t * 5.0) * std::sin (2.0 * juce::MathConstants<double>::pi * (60.0 + 200.0 * std::exp (-t * 20.0)) * t)); });
        efe->insertWaveClip ("golpe", golpe, { zona (6.2, 7.4), {} }, false);
        auto& sel = studio.getSelectionManager();
        sel.selectOnly (toma);
        tr.setPosition (seg (2.3));
        esperar (100);
        orden (Cmd::split);
        ver (loc->getClips().size() == 2, "manual: dividir en el cursor", juce::String (loc->getClips().size()));
        tr.setPosition (seg (0.5));
        sel.selectOnly (loc->getClips()[0]);
        orden (Cmd::trimStart);
        ver (std::abs (inicioDe (loc->getClips()[0]) - 0.5) < 0.05, "manual: cortar desde el inicio hasta el cursor", juce::String (inicioDe (loc->getClips()[0]), 2));
        sel.selectOnly (cm);
        tr.setPosition (seg (10.0));
        orden (Cmd::trimEnd);
        ver (std::abs (cm->getPosition().getEnd().inSeconds() - 10.0) < 0.05, "manual: y desde el cursor hasta el final");
        tr.setPosition (seg (8.0));
        orden (Cmd::fadeOut);
        ver (cm->getFadeOut().inSeconds() > 1.5, "manual: fundido de salida hasta el final desde el cursor", juce::String (cm->getFadeOut().inSeconds(), 2));
        orden (Cmd::zoomToFit);
        main.createComponentSnapshot (main.getLocalBounds());     // fuera de la pantalla no se dibuja sola: asi pide las ondas
        esperar (1500);
        foto (main, "05-editar.png");
        orden (Cmd::undo);
        ver (cm->getFadeOut().inSeconds() < 0.1, "manual: deshacer");
        orden (Cmd::redo);
        ver (cm->getFadeOut().inSeconds() > 1.5, "manual: rehacer");

        // --- 4. Mezclar
        mus->getVolumePlugin()->setVolumeDb (-12.0f);
        if (auto eq = e.getPluginCache().createNewPlugin (BasicEq::xmlTypeName, {})) TrackHelpers::insertPluginAt (loc->pluginList, eq, 0, false);
        if (auto co = e.getPluginCache().createNewPlugin (BasicCompressor::xmlTypeName, {})) TrackHelpers::insertPluginAt (loc->pluginList, co, 1, false);
        ver (TrackHelpers::getInserts (loc->pluginList).size() == 2, "manual: ecualizador y compresor en la locucion");
        orden (Cmd::toggleMixer);
        tr.setPosition (seg (0.5));
        tr.play (false);
        esperar (2500);
        foto (main, "06-mezcla.png");
        tr.stop (false, false);

        // Medidor con objetivo, y ajustarlo
        {
            Vigilante::gracia = 40000;
            HelpCatalog ayuda;
            AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
            bool hay = false;
            for (auto& p : MeterStyle::presets()) hay = hay || u (p.name).startsWith ("Instrumentos");
            ver (hay, "manual: preajuste Instrumentos");
            MeterStyle::setLook ({ &e, loc }, "rms", -18.0f);
            esperar (400);
            ver (dentro<juce::TextButton> (main, [] (juce::TextButton& b) { return b.getButtonText() == "Ajustar al objetivo"; }) != nullptr, "manual: sale el boton Ajustar al objetivo");
            // Medir rehace la reproduccion: la tarjeta simulada se para antes y se vuelve a conectar despues
            tarjeta.stopThread (2000);
            auto conectar = [&] { tr.ensureContextAllocated (true); esperar (200); tarjeta.conectar (tr.getCurrentPlaybackContext()); };
            const float fader = loc->getVolumePlugin()->getVolumeDb();
            MeterStyle::fit (ctx, { { &e, loc } });
            ver (std::abs (TrackGain::get (loc->pluginList)) > 0.1f && loc->getVolumePlugin()->getVolumeDb() == fader, "manual: ajusta la entrada y no el fader", juce::String (TrackGain::get (loc->pluginList), 1));
            conectar();
            tr.setPosition (seg (0.5));
            tr.play (false);
            esperar (2500);
            foto (main, "11-objetivo.png");

            const auto ref = escribir (dir.getChildFile ("Tema acabado.wav"), 20.0, [] (double t) { return 0.4f * (float) std::sin (t * 1382.3) * (0.7f + 0.3f * (float) std::sin (t * 9.0)); });
            ver (main.addReference (-1, ref).isEmpty() && Reference::find (e, 0) != nullptr, "manual: referencia A");
            esperar (400);
            tr.stop (false, false);
            tarjeta.stopThread (2000);
            ver (Reference::needsMeasure (e, 0) && Reference::measure (e, 0, false), "manual: mide la mezcla y la referencia");
            conectar();
            tr.setPosition (seg (0.5));
            tr.play (false);
            esperar (1500);
            auto s = dentro<ReferenceSelector> (main);
            ver (s != nullptr, "manual: selector Mezcla / A / B / C");
            if (s != nullptr) s->button (0).onClick();
            ver (Reference::listening() == 0 && Reference::match (e, 0).measured && tr.isPlaying(), "manual: se oye A, igualada", s != nullptr ? s->getInfo() : juce::String());
            esperar (800);
            foto (main, "12-referencia.png");
            Reference::listen (e, -1);
            tr.stop (false, false);
            e.deleteTrack (Reference::find (e, 0));
            Vigilante::gracia = 8000;
        }
        orden (Cmd::toggleMixer);

       #if TXS_FFMPEG
        // --- 5. Video
        {
            juce::String err;
            const auto f = datos.getChildFile ("numerado.mov");
            auto v = VideoFile::open (f, err);
            ver (v != nullptr, "manual: se abre el video", err);
            if (v != nullptr) Video::add (e, f, v->info(), 0.0);
            Video::showTrack (e, true);
            tr.setPosition (seg (2.0));
            orden (Cmd::zoomToFit);
            foto (main, "07-video.png");
            ver (Video::clips (e).size() == 1, "manual: el video esta en su pista");
            orden (Cmd::videoWindow);
            esperar (400);
            bool ventana = false;
            for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
                if (auto w = juce::TopLevelWindow::getTopLevelWindow (i); w->isVisible() && dentro<VideoView> (*w) != nullptr) { ventana = true; }
            ver (ventana, "manual: la ventana de video");
            orden (Cmd::videoWindow);
        }
       #endif

        // --- 6. Exportar
        {
            Markers::addCycle (e, 0.0, 10.0);
            HelpCatalog ayuda;
            AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
            ExportComponent ex (ctx, { 0.0, 0.0, false, {} });
            ex.setLookAndFeel (&main.getLookAndFeel());
            ver (ex.job().level == Exporter::Level::loudness && std::abs (ex.job().lufs + 23.0f) < 0.01f, "manual: el spot propone -23 LUFS", juce::String (ex.job().lufs, 1));
            foto (ex, "08-exportar.png");
            auto boton = dentro<juce::TextButton> (ex, [] (juce::TextButton& b) { return b.getButtonText() == "Exportar ahora"; });
            ver (boton != nullptr, "manual: el boton Exportar ahora");
            tarjeta.stopThread (2000);
            if (boton != nullptr) boton->onClick();
            const auto salida = studio.getSessionFile().getParentDirectory().getChildFile ("Exportaciones");
            for (int i = 0; i < 100 && salida.getNumberOfChildFiles (juce::File::findFiles, "*.wav") == 0; ++i) esperar (100);
            esperar (500);
            ver (salida.getNumberOfChildFiles (juce::File::findFiles, "*.wav") > 0, "manual: el archivo sale en Exportaciones");
            if (auto informe = dentro<juce::TextEditor> (ex, [] (juce::TextEditor& t) { return t.isMultiLine(); })) std::printf ("%s\n", informe->getText().toRawUTF8());
            foto (ex, "09-exportado.png");
            ex.setLookAndFeel (nullptr);
        }

        // --- 7. AAF
        {
            ver (studio.createSession ("Con AAF", "voz", "25", 0).wasOk(), "manual: sesion para el AAF");
            HelpCatalog ayuda;
            AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
            const auto f = dir.getChildFile ("montaje.aaf");
            datos.getChildFile ("aaf/PR_WAV_Internal.aaf").copyFileTo (f);
            auto doc = std::make_shared<Aaf::Document>();
            ver (Aaf::read (f, {}, *doc).wasOk(), "manual: se lee el AAF");
            {
                AafImportPanel panel (ctx, doc);
                panel.setLookAndFeel (&main.getLookAndFeel());
                foto (panel, "10-aaf.png");
                panel.setLookAndFeel (nullptr);
            }
        }

        studio.closeSession();
        main.removeFromDesktop();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
