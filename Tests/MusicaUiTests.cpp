// «TxStudioUiTests musica [carpeta]»: la ventana Ajustar música a una duración, y lo que deja en la sesion (0.71).
#include "Tarjeta.h"
#include "Vigilante.h"
#include "MusicaInventada.h"
#include "engine/Exporter.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/MusicPanel.h"

using namespace txs;

static void pausa (int ms)              { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int pruebasMusicaVentana (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Musica";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-musica-" + juce::Uuid().toString());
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
        ver (studio.createSession ("Musica", "vacia", "25", 0).wasOk(), "sesion nueva");
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

        const auto m = inventar ({ 120.0, 4, 17, false, true, true, false, false, 0.0 }, 3);
        const auto archivo = dir.getChildFile ("Fuera").getChildFile ("Tema.wav");
        archivo.getParentDirectory().createDirectory();
        {
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (archivo.createOutputStream().release(), m.audio.rate, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (m.audio.samples, 0, m.audio.samples.getNumSamples());
        }
        auto* t = TrackHelpers::addAudioTrack (e, true, juce::String::fromUTF8 ("Música"));
        auto zona = [] (double a, double b) { return te::ClipPosition { { seg (a), seg (b) }, {} }; };
        auto original = t->insertWaveClip ("Tema", archivo, zona (2.0, 2.0 + m.audio.seconds()), false);
        original->setGainDB (-3.0f);
        pausa (300);

        auto abierta = []
        {
            auto* w = dynamic_cast<juce::DialogWindow*> (juce::Component::getCurrentlyModalComponent());
            return w != nullptr ? dynamic_cast<MusicPanel*> (w->getContentComponent()) : nullptr;
        };
        auto espera = [&] { for (int i = 0; i < 400 && abierta() != nullptr && abierta()->isBusy(); ++i) pausa (50); pausa (120); };
        auto abre = [&] (te::Clip* c)
        {
            studio.getSelectionManager().selectOnly (c);
            commands.invokeDirectly (Cmd::fitMusic, false);
            pausa (50);
            return abierta();
        };

        auto* p = abre (original.get());
        ver (p != nullptr && p->isBusy(), "se abre y escucha por detras");
        if (p == nullptr) return ++fallos;
        espera();
        ver (p->getPlans().size() == 3 && p->getSelected() == 0, "tres propuestas, la mejor elegida", juce::String ((int) p->getPlans().size()));
        foto (*p, "130-musica.png");
        if (p->getPlans().empty()) return ++fallos;

        // Mover una union, oirla y quitar el estiramiento: la sesion no cambia
        const auto antes = p->getPlans()[0].joins[0];
        p->moveJoin (0, 1);
        ver (std::abs (p->getPlans()[0].joins[0].out - antes.out - 2.0) < 0.06, "la union, un compas despues");
        p->moveJoin (0, -1);
        ver (std::abs (p->getPlans()[0].joins[0].out - antes.out) < 0.06, "y vuelve");
        p->listen (0);
        pausa (200);
        foto (*p, "131-musica-oir.png");
        p->listen (0);
        p->setStretch (false);
        ver (p->getPlans()[0].stretch == 1.0, "se quita el estiramiento");
        p->setStretch (true);
        ver (std::abs (p->getPlans()[0].sounding() - 20.0) < 0.005, "y se vuelve a poner", juce::String (p->getPlans()[0].sounding(), 4));
        // La voz cantada se sabe despues: no le quita lo que ya ha tocado
        p->moveJoin (0, 1);
        const double movida = p->getPlans()[0].joins[0].out;
        std::vector<MusicFit::Sung> letra;
        for (double s = 4.0; s < 30.0; s += 0.5) letra.push_back ({ s, s + 0.4 });
        p->setSung (letra);
        ver (! p->isBusy() && p->getPlans()[0].joins[0].out == movida && p->getPlans()[0].trust == MusicFit::Trust::low && p->getStatus().contains ("voz cantada"), "voz cantada: lo dice sin tirar lo ya movido", p->getStatus());
        p->setTarget (15.0);
        espera();
        ver (p->getStatus().contains ("voz"), "y al buscar otra vez la tiene en cuenta", p->getStatus());
        p->setSung ({});
        ver (! p->getPlans().empty() && p->getPlans()[0].target == 15.0, "otra duracion");
        p->setTarget (20.0);
        espera();
        ver (t->getClips().size() == 1 && ! original->isMuted(), "hasta Poner en la sesion no cambia nada");

        const auto plan = p->getPlans()[0];
        const int pasos = um.getNumActionsInCurrentTransaction();
        juce::ignoreUnused (pasos);
        p->apply();
        pausa (400);
        ver (abierta() == nullptr, "se cierra al ponerla");
        auto clips = t->getClips();
        ver (clips.size() == (int) plan.joins.size() + 1, "clips normales, uno por parte", juce::String (clips.size()));
        const double fin = clips.isEmpty() ? 0.0 : clips.getLast()->getPosition().getEnd().inSeconds();
        ver (! clips.isEmpty() && std::abs (clips.getFirst()->getPosition().getStart().inSeconds() - 2.0) < 1.0e-6 && std::abs (fin - 22.0) < 1.0e-6, "empieza donde estaba y dura justo 20 s", juce::String (fin, 6));
        bool dentro = true, ganancia = true;
        for (auto* c : clips)
            if (auto* a = dynamic_cast<te::WaveAudioClip*> (c))
            {
                dentro = dentro && a->getOriginalFile().isAChildOf (studio.getSessionFile().getParentDirectory());
                ganancia = ganancia && std::abs (a->getGainDB() + 3.0f) < 0.01f;
            }
        ver (dentro && ganancia, "su archivo esta en la sesion, y conserva la ganancia del clip");
        ver (archivo.existsAsFile(), "la musica original no se toca");
        foto (main, "132-musica-sesion.png");

        // Lo que suena en la sesion es lo que se oyo en la ventana
        {
            Exporter::Job j;
            j.what = Exporter::What::range;
            j.start = 2.0;
            j.end = 22.0;
            j.mix = false;
            j.tracks = { t->itemID };
            j.format.bits = 32;
            j.format.rate = m.audio.rate;
            j.folder = dir.getChildFile ("Sale");
            const auto r = Exporter::run (e, j);
            const auto debe = MusicFit::mount (m.audio, plan);
            float d = 9.0f;
            if (r.ok)
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatReader> f (wav.createReaderFor (r.files[0].file.createInputStream().release(), true));
                juce::AudioBuffer<float> b (2, (int) f->lengthInSamples);
                f->read (&b, 0, b.getNumSamples(), 0, true, true);
                ver (b.getNumSamples() == debe.getNumSamples(), "20 segundos exactos a la muestra", juce::String (b.getNumSamples()));
                const float g = juce::Decibels::decibelsToGain (-3.0f);
                d = 0.0f;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < juce::jmin (b.getNumSamples(), debe.getNumSamples()); ++i) d = juce::jmax (d, std::abs (b.getSample (c, i) - g * debe.getSample (c, i)));
            }
            ver (d < 0.003f, "en la sesion suena como en la ventana", juce::String (d, 5));
        }

        um.undo();
        pausa (100);
        clips = t->getClips();
        ver (clips.size() == 1 && clips.getFirst()->getName() == "Tema" && std::abs (clips.getFirst()->getPosition().getLength().inSeconds() - m.audio.seconds()) < 1.0e-6, "un solo deshacer lo deja como estaba");
        um.redo();
        ver (t->getClips().size() == (int) plan.joins.size() + 1, "y rehacer");
        um.undo();
        pausa (100);

        // Si alarga y pisaria al siguiente, va a otra pista de la misma familia
        auto* corto = t->getClips().getFirst();
        auto detras = t->insertWaveClip ("Otra", archivo, zona (2.0 + m.audio.seconds() + 0.5, 2.0 + m.audio.seconds() + 5.0), false);
        p = abre (corto);
        espera();
        if (p != nullptr)
        {
            p->setTarget (40.0);
            espera();
            ver (! p->getPlans().empty(), "tambien se puede alargar");
            Vigilante::esperados = true;
            p->apply();
            pausa (300);
            for (int i = 0; i < 3; ++i) if (auto* w = juce::Component::getCurrentlyModalComponent()) { w->exitModalState (0); pausa (150); }
            Vigilante::esperados = false;
            te::AudioTrack* nueva = nullptr;
            for (auto* x : te::getAudioTracks (e)) if (x != t && x->getName().startsWith (juce::String::fromUTF8 ("Música"))) nueva = x;
            ver (nueva != nullptr && ! nueva->getClips().isEmpty() && t->getClips().size() == 1 && t->getClips().getFirst() == detras.get(), "si no cabe, a otra pista de musica, sin pisar nada", nueva != nullptr ? nueva->getName() : juce::String());
        }

        // Cerrar la ventana y la sesion mientras escucha
        p = abre (detras.get());
        if (auto* w = juce::Component::getCurrentlyModalComponent()) w->exitModalState (0);
        pausa (200);
        ver (abierta() == nullptr, "cancelar mientras escucha");
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
