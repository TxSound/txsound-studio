// «TxStudioUiTests cambio» (0.56.1): cerrar una sesion y abrir otra cuando algo va mal o hay algo en marcha.
#include "Tarjeta.h"
#include "Vigilante.h"
#if JUCE_WINDOWS
 #include <share.h>
#endif
#include "engine/Autosave.h"
#include "engine/Recorder.h"
#include "engine/StudioEngine.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"

using namespace txs;

int pruebasCambio()
{
    const char* app = "TxSound Studio Pruebas Cambio";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-cambio-") + juce::Uuid().toString());
    dir.createDirectory();
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        Autosave::setMinutes (studio.getEngine(), 0.0);

        // --- Los avisos del motor y de JUCE, en espanol
        ver (TRANS ("Cancel") == "Cancelar" && TRANS ("Recording error - disk space is getting dangerously low!").startsWith ("Queda muy poco sitio"), "cambio: los avisos del motor salen en espanol", TRANS ("Cancel"));
        ver (TRANS ("Unable to save edit \"XEDTX\" to file: XFNX").contains ("\nXFNX\n"), "cambio: el de no poder guardar, con su archivo");
        ver (TRANS ("Marker") == "Marker" && TRANS ("Take") == "Take", "cambio: lo que se guarda en la sesion no se traduce");

        ver (studio.createSession ("Uno", "voz", "25", 0).wasOk(), "cambio: primera sesion");
        const auto uno = studio.getSessionFile();
        studio.closeSession();
        ver (studio.createSession ("Dos", "voz", "25", 0).wasOk(), "cambio: segunda sesion");
        const auto dos = studio.getSessionFile();
        auto primera = [&] { return TrackHelpers::getAudioTracks (*studio.getEdit()).getFirst(); };

       #if JUCE_WINDOWS
        // --- No se puede guardar al cambiar (otro programa tiene el archivo): el cambio no se pierde
        {
            ver (studio.openSession (uno).wasOk(), "cambio: vuelve a la primera");
            esperar (400);
            studio.saveSession();
            studio.getEdit()->getUndoManager().beginNewTransaction();
            primera()->setName ("Nombre sin guardar");
            esperar (50);
            const auto antes = uno.loadFileAsString();
            const int avisos = Vigilante::cerrados;
            Vigilante::esperados = true;
            Vigilante::gracia = 500;

            {
                auto* ocupado = _wfsopen (uno.getFullPathName().toWideCharPointer(), L"rb", _SH_DENYRW);        // abierto sin dejar que nadie mas lo toque
                const std::unique_ptr<FILE, int (*) (FILE*)> suelta (ocupado, [] (FILE* f) { return f != nullptr ? std::fclose (f) : 0; });
                ver (ocupado != nullptr, "cambio: el archivo esta ocupado");
                ver (studio.openSession (dos).wasOk() && studio.getSessionFile() == dos, "cambio: aunque no se pueda guardar, se abre la otra");
            }

            Vigilante::esperados = false;
            Vigilante::gracia = 8000;
            ver (Vigilante::cerrados > avisos, "cambio: avisa de que no se ha podido guardar");
            ver (uno.loadFileAsString() == antes, "cambio: el archivo de la sesion sigue entero");
            const auto copia = Autosave::pending (uno);
            ver (copia.has_value() && copia->file.loadFileAsString().contains ("Nombre sin guardar"), "cambio: lo que no se ha guardado queda en una copia, pendiente de recuperar");
            ver (Autosave::recover (uno).wasOk() && studio.openSession (uno).wasOk() && primera()->getName() == "Nombre sin guardar", "cambio: y se recupera al volver a abrirla");
            studio.closeSession();
            ver (! Autosave::pending (uno), "cambio: guardada bien, no queda nada pendiente");
        }
       #endif

       #if JUCE_WINDOWS
        // --- Ni la sesion ni su copia se pueden escribir (disco lleno, desconectado): se rescata en otro sitio (0.67.2)
        {
            const auto rescate = dir.getChildFile ("mas").getChildFile ("Rescatadas"), copias = Autosave::folderFor (uno);
            StudioEngine::rescueFolders() = { dir.getChildFile ("tapon").getChildFile ("x"), rescate };
            dir.getChildFile ("tapon").replaceWithText ("no es una carpeta");
            ver (studio.openSession (uno).wasOk(), "salir: abre");
            auto voz = escribir (uno.getSiblingFile ("Audio").getChildFile ("voz.wav"), 1.0, [] (double) { return 0.3f; });
            primera()->insertWaveClip ("voz.wav", voz, { { seg (0), seg (1) }, {} }, false);
            esperar (300);

            int salidas = 0;
            // Desde la 0.75 pregunta si hay cambios: Guardar, No guardar o Cancelar (Manejo75Tests)
            auto guardar = [&]
            {
                if (auto* w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()))
                    for (auto* k : w->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == "Guardar") { b->triggerClick(); esperar (150); return true; }
                return false;
            };
            main.askToQuit ([&] { ++salidas; });
            esperar (50);
            ver (salidas == 0 && guardar() && salidas == 1 && ! studio.getEdit()->hasChangedSinceSaved(), "salir: con cambios pregunta, y Guardar guarda y sale");
            main.askToQuit ([&] { ++salidas; });
            ver (salidas == 2, "salir: sin cambios, sin preguntar nada");
            salidas = 1;

            copias.deleteRecursively();
            copias.replaceWithText ("ocupado");
            const auto antes = uno.loadFileAsString();
            studio.getEdit()->getUndoManager().beginNewTransaction();
            primera()->setName ("Solo en memoria");
            esperar (50);
            Vigilante::esperados = true;
            Vigilante::gracia = 500;

            {
                auto* ocupado = _wfsopen (uno.getFullPathName().toWideCharPointer(), L"rb", _SH_DENYRW);
                const std::unique_ptr<FILE, int (*) (FILE*)> suelta (ocupado, [] (FILE* f) { return f != nullptr ? std::fclose (f) : 0; });
                const auto kept = studio.saveBeforeQuit();
                ver (! kept.saved && kept.copy.isAChildOf (rescate), "salir: sin poder guardar ni copiar, se rescata en otro sitio", kept.copy.getFullPathName());
                main.askToQuit ([&] { ++salidas; });
                esperar (50);
                guardar();
                esperar (1500);
                ver (salidas == 1 && studio.getEdit() != nullptr && primera()->getName() == "Solo en memoria", "salir: sin poder guardar, Studio no se cierra solo");
                studio.closeSession();
                esperar (1200);
            }

            Vigilante::esperados = false;
            Vigilante::gracia = 8000;
            const auto rescatadas = rescate.findChildFiles (juce::File::findFiles, false, "*.txstudio");
            ver (uno.loadFileAsString() == antes && ! rescatadas.isEmpty(), "salir: la sesion guardada sigue entera y hay una rescatada", juce::String (rescatadas.size()));
            copias.deleteFile();

            if (! rescatadas.isEmpty() && studio.openSession (rescatadas.getLast()).wasOk())
            {
                auto clip = dynamic_cast<te::WaveAudioClip*> (primera()->getClips().getFirst());
                ver (primera()->getName() == "Solo en memoria" && clip != nullptr && clip->getName() == "voz.wav" && clip->getOriginalFile() == voz && voz.existsAsFile(), "salir: la rescatada se abre con lo ultimo y con su audio",
                     clip != nullptr ? clip->getOriginalFile().getFullPathName() : juce::String());
            }
            else ver (false, "salir: la rescatada se abre");
            studio.closeSession();
        }
       #endif

        // --- Guardar como, mas adentro: el audio que esta fuera de la sesion se sigue encontrando (0.67.2)
        {
            ver (studio.openSession (dos).wasOk(), "guardar como: abre");
            auto fuera = escribir (dir.getChildFile ("Material").getChildFile ("fuera.wav"), 1.0, [] (double) { return 0.3f; });
            auto dentro = escribir (dos.getSiblingFile ("Audio").getChildFile ("dentro.wav"), 1.0, [] (double) { return 0.3f; });
            auto pista = primera();
            pista->insertWaveClip ("fuera", fuera, { { seg (0), seg (1) }, {} }, false);
            pista->insertWaveClip ("dentro", dentro, { { seg (2), seg (3) }, {} }, false);
            esperar (100);
            for (auto c : pista->getClips())        // con ruta relativa, como los deja importar sin copiar
                dynamic_cast<te::WaveAudioClip*> (c)->getSourceFileReference().setToDirectFileReference (c->getName() == "fuera" ? fuera : dentro, true);
            const auto hondo = dir.getChildFile ("a").getChildFile ("b").getChildFile ("Tres");
            ver (StudioEngine::copySessionFiles (dos.getParentDirectory(), hondo, {}).wasOk() && studio.saveSessionAs ("Tres", hondo).wasOk(), "guardar como: en otra carpeta, mas adentro");
            juce::StringArray donde;
            for (auto c : primera()->getClips()) donde.add (dynamic_cast<te::WaveAudioClip*> (c)->getOriginalFile().getFullPathName());
            ver (donde.size() == 2 && donde.contains (fuera.getFullPathName()) && donde.contains (hondo.getChildFile ("Audio").getChildFile ("dentro.wav").getFullPathName()),
                 "guardar como: el audio de fuera se encuentra, y el de dentro es la copia", donde.joinIntoString (" | "));
            studio.closeSession();
        }

        // --- Cambiar de sesion mientras se graba: la toma queda en la suya
        {
            Tarjeta tarjeta (studio.getEngine());
            ver (studio.openSession (uno).wasOk(), "cambio: abre para grabar");
            auto& e = *studio.getEdit();
            e.getTransport().ensureContextAllocated (true);
            esperar (300);
            tarjeta.fijo = 0.25f;
            tarjeta.conectar (e.getTransport().getCurrentPlaybackContext());
            auto pista = primera();
            auto& dm = studio.getEngine().getDeviceManager();
            if (dm.getNumWaveInDevices() > 0) TrackHelpers::assignInput (*pista, dm.getWaveInDevice (0));
            TrackHelpers::setArmed (*pista, true);
            esperar (200);
            const auto audiosDos = dos.getSiblingFile ("Audio").getNumberOfChildFiles (juce::File::findFiles);
            e.getTransport().record (false);
            esperar (900);
            ver (e.getTransport().isRecording(), "cambio: grabando");
            const auto r = studio.openSession (dos);
            tarjeta.stopThread (3000);
            esperar (300);
            ver (r.wasOk() && studio.getSessionFile() == dos && ! studio.getEdit()->getTransport().isRecording(), "cambio: se abre otra sin parar antes, y no sigue grabando", r.getErrorMessage());
            ver (dos.getSiblingFile ("Audio").getNumberOfChildFiles (juce::File::findFiles) == audiosDos, "cambio: en la nueva no entra nada");
            ver (studio.openSession (uno).wasOk(), "cambio: y se vuelve");
            auto clip = dynamic_cast<te::WaveAudioClip*> (primera()->getClips().getFirst());
            ver (clip != nullptr && clip->getOriginalFile().isAChildOf (uno.getParentDirectory()) && clip->getAudioFile().getLength() > 0.5, "cambio: la toma quedo guardada en su sesion",
                 clip != nullptr ? juce::String (clip->getAudioFile().getLength(), 2) + " s" : juce::String ("sin clip"));
        }

        // --- Muchas veces seguidas, reproduciendo
        {
            bool bien = true;

            for (int i = 0; i < 8; ++i)
            {
                bien = studio.openSession (i % 2 == 0 ? dos : uno).wasOk() && bien;
                studio.getEdit()->getTransport().play (false);
                esperar (60);
            }

            ver (bien, "cambio: ocho cambios seguidos reproduciendo");
            studio.closeSession();
            ver (studio.openSession (dir.getChildFile ("no-esta.txstudio")).failed() && studio.getEdit() == nullptr, "cambio: una que no existe, lo dice");
            const auto rota = dir.getChildFile ("rota.txstudio");
            rota.replaceWithText (uno.loadFileAsString().substring (0, 300));
            ver (studio.openSession (uno).wasOk() && studio.openSession (rota).failed() && studio.getSessionFile() == uno, "cambio: si la otra esta danada, la abierta no se cierra");

            // Cortada por cualquier sitio. Con un solo corte la prueba dependia de lo que cayera justo ahi, distinto en cada sesion:
            // tras un espacio o un «=», JUCE la daba por buena y se abria vacia (fallo una vez el 29 de diciembre)
            const auto entera = uno.loadFileAsString().trimEnd();
            const auto corte = rota.getSiblingFile ("corte.txstudio");
            juce::StringArray buenas;
            for (int n = 0; n < entera.length(); n += n < 2500 ? 1 : 37)
            {
                corte.replaceWithText (entera.substring (0, n), false, false, nullptr);
                if (Autosave::isReadable (corte)) buenas.add (juce::String (n));
            }
            corte.replaceWithText (entera);
            ver (buenas.isEmpty() && Autosave::isReadable (corte), "cambio: cortada por cualquier sitio, se nota", juce::String (buenas.size()) + " cortes dados por buenos: " + buenas.joinIntoString (" ").substring (0, 200));
        }

        studio.closeSession();
        main.removeFromDesktop();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
