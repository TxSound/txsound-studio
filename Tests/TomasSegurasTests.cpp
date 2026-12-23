// Grabar justo despues de exportar, y que ninguna toma se pierda si cambian los dispositivos a media grabacion (0.18.1).
#include <thread>
#include "Tarjeta.h"
#include "engine/Exporter.h"
#include "engine/Recorder.h"
#include "engine/SessionTimecode.h"
#include "engine/Solo.h"
#include "engine/ClipGain.h"
#include "engine/TrackHelpers.h"

using namespace txs;

int pruebasTomasSeguras (int veces)
{
    auto uiPropia = std::make_unique<UiPruebas>();
    te::Engine engine ("TxSound Studio Pruebas Tomas", std::move (uiPropia), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    auto& dm = engine.getDeviceManager();
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-tomas") + "-" + juce::Uuid().toString());
    const auto audio = dir.getChildFile ("Audio");
    audio.createDirectory();

    {
        Tarjeta tarjeta (engine);
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Tomas.txstudio"));
        auto& e = *edit;
        e.playInStopEnabled = true;
        te::EditFileOperations (e).save (true, true, false);
        for (auto x : te::getAudioTracks (e)) e.deleteTrack (x);
        SessionTc::setup (e, tc::defaultRate(), 0);
        auto& tr = e.getTransport();
        auto fondo = TrackHelpers::addAudioTrack (e, true, "Fondo");
        fondo->insertWaveClip ("fondo", escribirSeno (audio.getChildFile ("fondo.wav")), { { {}, seg (1.0) }, {} }, false);
        auto t = TrackHelpers::addAudioTrack (e, false, "Rec");
        tr.ensureContextAllocated();
        esperar (200);

        auto preparar = [&]
        {
            for (auto in : e.getAllInputDevices())
                if (auto w = dynamic_cast<te::WaveInputDevice*> (&in->owner))
                    if (w->getDeviceType() == te::InputDevice::waveDevice)
                    {
                        w->setFilenameMask (audio.getFullPathName() + juce::File::getSeparatorString() + "%track%_%take%");
                        w->setMonitorMode (te::InputDevice::MonitorMode::off);
                        return w;
                    }
            return (te::WaveInputDevice*) nullptr;
        };
        auto entrada = preparar();
        ver (entrada != nullptr, "la tarjeta simulada tiene entrada");
        if (entrada == nullptr) return fallos;
        TrackHelpers::assignInput (*t, entrada);
        TrackHelpers::setArmed (*t, true);
        esperar (200);
        tarjeta.fijo = 0.5f;
        tarjeta.conectar (tr.getCurrentPlaybackContext());

        Recorder rec (e);
        int avisos = 0;
        rec.onRecorded = [&] { ++avisos; };
        auto grabados = [&] { juce::Array<te::Clip*> r; for (auto c : t->getClips()) r.add (c); return r; };
        auto limpiar = [&]
        {
            tr.stop (false, false);
            for (auto c : grabados()) c->removeFromParent();
            tr.setPosition (seg (2.0));
            esperar (30);
            avisos = 0;
        };
        auto grabadoDe = [&] { juce::Array<juce::File> f; for (auto& x : audio.findChildFiles (juce::File::findFiles, false, "Rec_*")) f.add (x); return f; };

        // --- Exportar y grabar enseguida, muchas veces
        {
            Exporter::Job j;
            j.what = Exporter::What::range;
            j.start = 0.0; j.end = 0.2;
            j.folder = dir.getChildFile ("Exportaciones");
            j.replace = true;
            int bien = 0;
            juce::StringArray mal;

            for (int i = 0; i < veces; ++i)
            {
                limpiar();
                const auto r = Exporter::run (e, j);
                tr.setPosition (seg (2.0));
                const auto msg = rec.press();
                const bool arranca = tr.isRecording();
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                esperar (i % 7);                            // en distintos momentos del temporizador del transporte
                const bool llega = tarjeta.ctx != nullptr && tarjeta.hasta (2.4);
                const bool graba = tr.isRecording(), onda = Recorder::live (*t).has_value();
                tr.stop (false, false);
                const auto g = grabados();
                const double dura = g.isEmpty() ? 0.0 : g[0]->getPosition().getLength().inSeconds();

                if (r.ok && arranca && llega && graba && onda && g.size() == 1 && dura > 0.35)
                    ++bien;
                else
                    mal.add ("n. " + juce::String (i) + ": exporta " + juce::String ((int) r.ok) + " arranca " + juce::String ((int) arranca) + " llega " + juce::String ((int) llega)
                              + " graba " + juce::String ((int) graba) + " onda " + juce::String ((int) onda) + " clips " + juce::String (g.size()) + " dura " + juce::String (dura, 3) + " " + msg);
            }

            ver (mal.isEmpty(), "exportar y grabar enseguida", juce::String (bien) + " de " + juce::String (veces));
            for (int i = 0; i < juce::jmin (5, mal.size()); ++i) std::printf ("       %s\n", mal[i].toRawUTF8());
        }

        // --- Parar mientras el hilo de audio mira si la pista esta grabando (0.38): se quedaba congelado para siempre
        {
            limpiar();
            std::atomic<bool> seguir { true }, acabado { false };
            std::atomic<juce::int64> consultas { 0 };
            te::InputDeviceInstance* in = nullptr;
            for (auto i : e.getAllInputDevices()) if (i->isRecordingActive (t->itemID)) in = i;
            ver (in != nullptr, "la entrada de la pista armada");
            std::vector<std::thread> hilos;
            if (in != nullptr)
                for (int i = 0; i < 3; ++i)
                    hilos.emplace_back ([&] { while (seguir) { in->shouldTrackContentsBeMuted (*t); ++consultas; } });
            std::thread vigia ([&]
            {
                for (int i = 0; i < 200 && ! acabado; ++i) juce::Thread::sleep (100);
                if (acabado) return;
                std::printf ("FALLO  parar la grabacion bloquea el programa\n");
                std::fflush (stdout);
                std::_Exit (1);
            });
            int hechas = 0;
            for (int i = 0; i < 40; ++i)
            {
                rec.press();
                esperar (15);
                tr.stop (false, false);
                ++hechas;
                esperar (5);
            }
            seguir = false;
            acabado = true;
            for (auto& h : hilos) h.join();
            vigia.join();
            ver (hechas == 40, "grabar y parar muchas veces seguidas no bloquea el programa", juce::String (consultas.load()) + " consultas a la vez");
        }

        // --- Se conecta un aparato MIDI a media toma (Tracktion rehace los dispositivos)
        const auto midi = "Pruebas " + juce::Uuid().toString().substring (0, 6);
        auto existe = [&] { for (int i = 0; i < dm.getNumMidiInDevices(); ++i) if (dm.getMidiInDevice (i)->getName() == midi) return true; return false; };
        {
            limpiar();
            const auto msg = rec.press();
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            tarjeta.hasta (2.6);
            dm.createVirtualMidiDevice (midi);
            esperar (600);
            const bool sigue = tr.isRecording() && Recorder::live (*t).has_value();
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            if (sigue) tarjeta.hasta (5.5);
            tr.stop (false, false);
            const auto g = grabados();
            const double dura = g.isEmpty() ? 0.0 : g[0]->getPosition().getLength().inSeconds();
            ver (msg.isEmpty() && sigue && dura > 3.3, "conectar un aparato MIDI no corta la toma", "sigue " + juce::String ((int) sigue) + ", dura " + juce::String (dura, 2) + ", archivos " + juce::String (grabadoDe().size()));
            for (int i = 0; i < 40 && ! existe(); ++i) esperar (100);
            ver (existe(), "y el aparato aparece al terminar");
        }

        // --- La tarjeta se reinicia a media toma (cambio de bufer, controlador que se cae y vuelve)
        {
            limpiar();
            preparar();
            const auto msg = rec.press();
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            tarjeta.hasta (3.0);
            {
                const juce::ScopedLock sl (tarjeta.lock);
                tarjeta.io.prepareToPlay (48000.0, Tarjeta::bloque);
            }
            esperar (500);
            tr.stop (false, false);
            esperar (50);
            const auto g = grabados();
            const double dura = g.isEmpty() ? 0.0 : g[0]->getPosition().getLength().inSeconds();
            ver (msg.isEmpty() && g.size() == 1 && dura > 0.9 && avisos >= 1, "si la tarjeta se reinicia, lo grabado se conserva y se guarda", "clips " + juce::String (g.size()) + ", dura " + juce::String (dura, 2) + ", avisos " + juce::String (avisos));
        }

        // --- No se puede crear el archivo: que lo diga, en vez de hacer como que graba
        {
            limpiar();
            const auto tapon = dir.getChildFile ("tapon");
            tapon.replaceWithText ("x");
            for (auto in : e.getAllInputDevices())
                if (auto w = dynamic_cast<te::WaveInputDevice*> (&in->owner))
                    w->setFilenameMask (tapon.getFullPathName() + juce::File::getSeparatorString() + "%track%_%take%");
            const auto msg = rec.press();
            esperar (100);
            ver (msg.isNotEmpty() && ! tr.isRecording(), "sin poder crear el archivo, avisa y no hace como que graba", msg + " / graba " + juce::String ((int) tr.isRecording()));
            tr.stop (false, false);
        }

        for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
            if (auto v = dynamic_cast<te::VirtualMidiInputDevice*> (dm.getMidiInDevice (i).get()); v != nullptr && v->getName().startsWith ("Pruebas "))
            {
                dm.deleteVirtualMidiDevice (*v);
                break;
            }

        esperar (100);
        tr.stop (false, true);
        tarjeta.stopThread (2000);
    }

    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    dir.deleteRecursively();
    return fallos;
}
