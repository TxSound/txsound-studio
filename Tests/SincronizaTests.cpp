// «TxStudioUiTests sincroniza [carpeta]»: la ventana Sincronizar tomas (0.68).
#include "Senales.h"
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/TrackHelpers.h"
#include "ui/EditView.h"
#include "ui/MainComponent.h"
#include "ui/SyncPanel.h"

using namespace txs;

static void pausa (int ms)              { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int pruebasSincroniza (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Sincroniza";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-sincroniza-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 9000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        auto foto = [&] (juce::Component& c, const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
        };
        ver (studio.createSession ("Sincro", "vacia", "25", 0).wasOk(), "sesion nueva");
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

        const auto base = habla (260.0, 48000.0, 31);
        const auto fuera = dir.getChildFile ("Fuera");
        auto archivo = [&] (const char* n, const Senal& s) { return escribir (fuera.getChildFile (n), (double) s.size() / 48000.0, [&s] (double t) { const auto i = (size_t) std::llround (t * 48000.0); return i < s.size() ? s[i] : 0.0f; }); };
        auto camara = toma (base, 48000.0, 20.5, 150.0, 48000.0, 120.0);
        otroMicro (camara, 48000.0, 4, 0.3, 0.1f);
        for (float& v : camara) v = -v;
        auto rota = toma (base, 48000.0, 60.0, 40.0, 48000.0);
        { const auto r = toma (base, 48000.0, 100.04, 60.0, 48000.0); rota.insert (rota.end(), r.begin(), r.end()); }

        std::vector<te::Clip*> c;
        auto pon = [&] (const char* n, const Senal& s, double en)
        {
            auto* t = TrackHelpers::addAudioTrack (e, false, juce::String::fromUTF8 (n));
            c.push_back (t->insertWaveClip (juce::String::fromUTF8 (n), archivo ((juce::String (c.size()) + ".wav").toRawUTF8(), s), { zona (en, en + (double) s.size() / 48000.0), {} }, false).get());
        };
        pon ("Cámara", camara, 3.0);
        pon ("Grabadora", toma (base, 48000.0, 0.0, 250.0, 48000.0), 5.0);
        pon ("Con un corte", rota, 0.0);
        pon ("Otra cosa", habla (30.0, 48000.0, 999), 0.0);
        pausa (400);

        auto& sel = studio.getSelectionManager();
        sel.selectOnly (c[0]);
        commands.invokeDirectly (Cmd::syncTakes, false);
        pausa (200);
        ver (SyncPanel::active() == nullptr && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 1, "con un solo clip, lo explica");
        if (auto* m = juce::Component::getCurrentlyModalComponent()) m->exitModalState (0);
        pausa (200);

        auto espera = [] { for (int i = 0; i < 600 && SyncPanel::active() != nullptr && SyncPanel::active()->isBusy(); ++i) pausa (50); pausa (100); };
        auto abre = [&] { for (auto* k : c) sel.addToSelection (k); commands.invokeDirectly (Cmd::syncTakes, false); pausa (30); return SyncPanel::active(); };

        auto* p = abre();
        ver (p != nullptr && p->getRows().size() == 4 && p->getMaster() == 1 && p->isBusy() && ! p->accept.isEnabled(), "manda la mas larga, y calcula por detras");
        if (p == nullptr) return ++fallos;
        foto (*p, "68-calculando.png");
        espera();
        const auto& f = p->getRows();
        ver (f[0].use && f[0].result.trust == SyncFinder::Trust::high && std::abs (f[0].start - 25.5) < 0.0005 && f[0].result.polarity == SyncFinder::Polarity::inverted && std::abs (f[0].result.driftPpm - 120.0) < 0.5, "la camara: donde va, al reves y con deriva", juce::String (f[0].start, 6) + " s, " + juce::String (f[0].result.driftPpm, 2) + " ppm");
        ver (! f[2].use && f[2].result.why == SyncFinder::Why::jumps, "la del corte: lo dice y no la marca");
        ver (! f[3].use && ! f[3].result.found(), "la que no tiene nada que ver: no encaja");
        p->setUse (3, true);
        ver (! p->getRows()[3].use, "y no se puede marcar");
        ver (p->fixDrift.isEnabled() && p->fixPolarity.isEnabled() && ! p->fixDrift.getToggleState() && p->accept.getButtonText() == T ("Mover el clip"), "ofrece corregir la deriva y la polaridad, sin hacerlo de entrada");
        foto (*p, "68-tabla.png");
        for (auto& h : p->getChildren()) if (auto* t = dynamic_cast<juce::TableListBox*> (h)) { t->selectRow (2); pausa (50); foto (*p, "68-corte.png"); t->selectRow (0); }

        // Escuchar
        p->listen (true);
        espera();
        ver (p->sides.getButtonText() == T ("Parar") && p->sides.isEnabled(), "escucha previa: suena, y se puede parar");
        p->listen (true);
        ver (p->sides.getButtonText() != T ("Parar"), "  parada");

        // Cambiar la que manda, y cancelar a medias
        p->setMaster (0);
        ver (p->isBusy() && p->getMaster() == 0, "otra manda: calcula de nuevo");
        p->setMaster (1);
        espera();
        ver (p->getRows()[0].use && p->getRows()[0].result.found(), "y se puede cambiar otra vez a mitad del calculo");

        // Buscar solo cerca
        p->where.setSelectedId (2, juce::sendNotificationSync);
        espera();
        ver (! p->getRows()[0].result.found(), "a menos de 2 s no esta: no se lo inventa");
        p->where.setSelectedId (1, juce::sendNotificationSync);
        espera();

        um.beginNewTransaction();
        um.clearUndoHistory();
        p->accept.triggerClick();
        pausa (300);
        ver (SyncPanel::active() == nullptr && std::abs (inicioDe (c[0]) - 25.5) < 0.0005 && inicioDe (c[1]) == 5.0 && inicioDe (c[2]) == 0.0 && inicioDe (c[3]) == 0.0, "aplicar: se mueve solo la marcada", juce::String (inicioDe (c[0]), 6));
        foto (main, "68-hecho.png");
        um.undo();
        ver (inicioDe (c[0]) == 3.0 && ! um.canUndo(), "un solo deshacer");

        // Con la deriva corregida
        const auto original = dynamic_cast<te::AudioClipBase*> (c[0])->getOriginalFile();
        p = abre();
        espera();
        p->fixDrift.setToggleState (true, juce::sendNotificationSync);
        p->fixPolarity.setToggleState (true, juce::sendNotificationSync);
        p->accept.triggerClick();
        pausa (100);
        espera();
        pausa (300);
        const auto nuevo = dynamic_cast<te::AudioClipBase*> (c[0])->getOriginalFile();
        ver (SyncPanel::active() == nullptr && nuevo != original && nuevo.existsAsFile() && original.existsAsFile() && ClipGain::isInverted (*c[0]) && std::abs (inicioDe (c[0]) - 25.5) < 0.0005, "corregida: una copia, en su sitio y con la polaridad vuelta", nuevo.getFileName());
        um.undo();
        ver (dynamic_cast<te::AudioClipBase*> (c[0])->getOriginalFile() == original && inicioDe (c[0]) == 3.0 && ! ClipGain::isInverted (*c[0]), "y un solo deshacer");

        // Cerrar a medias: la ventana y la sesion
        p = abre();
        p->cancel.triggerClick();
        pausa (300);
        ver (SyncPanel::active() == nullptr && inicioDe (c[0]) == 3.0, "cancelar mientras calcula");
        abre();
        pausa (60);
        studio.closeSession();
        pausa (400);
        ver (SyncPanel::active() == nullptr, "cerrar la sesion con la ventana abierta");
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
