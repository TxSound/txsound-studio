// «TxStudioUiTests piezas [carpeta]» (0.62): de un zip inventado con su guion a la sesion montada: que se entiende, donde va cada
// pieza, sus marcadores, los paneles del guion y de los audios, y la cola de exportacion. No necesita la transcripcion.
#include "Tarjeta.h"
#include "engine/Listen.h"
#include "engine/Exporter.h"
#include "engine/Intake.h"
#include "engine/Markers.h"
#include "engine/PieceCopy.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "engine/WorkProfile.h"
#include "ui/ExportDialog.h"
#include "ui/IntakePanel.h"
#include "ui/MainComponent.h"
#include "ui/ScriptPlanPanel.h"

using namespace txs;

void videoDe (const juce::File&, double segundos);       // MaterialTests.cpp

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 30000)
{
    for (int t = 0; t < ms; t += 50) { if (f()) return true; esperar (50); }
    return f();
}

template <class C> C* dentroDe (juce::Component& c, std::function<bool (C&)> f)
{
    if (auto* t = dynamic_cast<C*> (&c); t != nullptr && f (*t)) return t;
    for (auto* h : c.getChildren()) if (auto* t = dentroDe<C> (*h, f)) return t;
    return nullptr;
}
} // namespace

int pruebasPiezas (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Piezas";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-piezas-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    dir.getChildFile ("Perfiles/Mi trabajo").createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir.getChildFile ("Sesiones").createDirectory().wasOk() ? dir.getChildFile ("Sesiones") : dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        auto foto = [&] (juce::Component& que, const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::Image i (juce::Image::RGB, que.getWidth(), que.getHeight(), true, juce::SoftwareImageType());
            { juce::Graphics g (i); g.fillAll (juce::Colour (0xff1b1e23)); g.drawImageAt (que.createComponentSnapshot (que.getLocalBounds()), 0, 0); }
            juce::PNGImageFormat().writeImageToStream (i, s);
        };

        juce::String resumen;
        IntakeUi::Hooks h;
        h.onDone = [&] (const juce::String& s) { resumen = s; };
        auto traer = [&] (const juce::File& carpeta, const char* nombre, int versiones = 1)
        {
            auto z = carpeta.getSiblingFile (carpeta.getFileName() + ".zip");
            {
                juce::ZipFile::Builder b;
                for (const auto& f : juce::RangedDirectoryIterator (carpeta, true)) b.addFile (f.getFile(), 5, f.getFile().getRelativePathFrom (carpeta).replaceCharacter ('\\', '/'));
                juce::FileOutputStream s (z);
                b.writeToStream (s, nullptr);
            }
            resumen = {};
            Intake::Contents x;
            Intake::look (z, x);
            studio.createSession (nombre, "vacia", "25", 0);
            IntakeUi::bring (ctx, x, "Mi trabajo", h, versiones);
            const bool bien = hasta ([&] { return resumen.isNotEmpty(); });
            std::printf ("       --- %s\n%s\n", nombre, resumen.toRawUTF8());
            return bien;
        };
        /** «30" V1 0-30, ...» */
        auto ciclos = [&]
        {
            juce::StringArray s;
            for (auto* m : Markers::getCycles (*studio.getEdit())) s.add (m->getName() + " " + juce::String (Markers::timeOf (*m), 2) + "-" + juce::String (Markers::endOf (*m), 2));
            return s.joinIntoString (", ");
        };
        auto igual = [] (const juce::String& hay, const juce::String& debe, const char* que) { ver (hay == debe, que, hay == debe ? juce::String() : "\n         hay:  " + hay + "\n         debe: " + debe); };
        auto tono = [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); };
        auto videoEn = [&] (const char* n) { for (auto& k : Video::clips (*studio.getEdit())) if (Video::fileOf (*studio.getEdit(), k).getFileName() == n) return k.start(); return -1.0; };

        // --- Guion de 30 y 15 con dos versiones; llegan los videos de las dos primeras, desordenados
        {
            auto k = dir.getChildFile ("Dos duraciones");
            videoDe (k.getChildFile ("a_corta_15.mov"), 15.0);
            videoDe (k.getChildFile ("larga_30.mov"), 30.0);
            escribir (k.getChildFile ("Musica/tema.wav"), 8.0, tono);
            k.getChildFile ("guion.txt").replaceWithText (u ("TÍTULO: La casa del faro\n30\"\nVERSIÓN 1\nLOC: Este domingo.\nTOTAL: Nadie sale de aquí.\nVERSIÓN 2\nLOC: Mañana.\n15\"\nVERSIÓN 1\nLOC: Este domingo.\nVERSIÓN 2\nLOC: Mañana.\n"));
            k.getChildFile ("notas.txt").replaceWithText ("Entregar el lunes.");
            ver (traer (k, "Dos duraciones"), "piezas: entra el zip con su guion");
            auto& e = *studio.getEdit();
            igual (ciclos(), "30 DOM 0.00-30.00, 30 MAN 35.00-65.00, 15 DOM 70.00-85.00, 15 MAN 90.00-105.00", "piezas: primero la larga, sitio para cada version y 5 s entre ellas");
           #if TXS_FFMPEG
            ver (videoEn ("larga_30.mov") == 0.0 && std::abs (videoEn ("a_corta_15.mov") - 70.0) < 0.001, "piezas: cada video en su sitio", juce::String (videoEn ("larga_30.mov")) + " " + juce::String (videoEn ("a_corta_15.mov")));
           #endif
            ver (resumen.contains ("guion.txt: 30\", 15\"") && resumen.contains ("notas.txt") && resumen.contains (u ("30 MAN, 15 MAN")), "piezas: el resumen dice que ha entendido y que sitios estan vacios");
            const auto p = ScriptPlanUi::stored (e);
            ver (p && p->title == "La casa del faro" && p->versions == 2 && p->lines.size() == 5 && Texts::script (e).size() == 5, "piezas: el guion queda en la sesion");

            // Montar las demas versiones
            auto* t = te::getAudioTracks (e).getFirst();
            t->insertWaveClip ("voz", k.getChildFile ("Musica/tema.wav"), { { te::TimePosition::fromSeconds (71.0), te::TimePosition::fromSeconds (75.0) }, {} }, false);
            auto clipsEn = [&] (double a, double z) { int n = 0; for (auto x : te::getAudioTracks (e)) for (auto c : x->getClips()) n += c->getPosition().getStart().inSeconds() >= a - 0.001 && c->getPosition().getEnd().inSeconds() <= z + 0.001 ? 1 : 0; return n; };
            const int uno = clipsEn (0, 30), dos = clipsEn (70, 85);
            const auto r = PieceCopy::mountVersions (e);
            ver (r.copied == 2 && r.problems.isEmpty() && clipsEn (35, 65) == uno && clipsEn (90, 105) == dos && dos >= 1, "piezas: montar las demas versiones copia la primera", juce::String (r.copied) + " " + r.problems.joinIntoString (", ") + " " + juce::String (uno) + " " + juce::String (dos));
           #if TXS_FFMPEG
            ver (Video::clips (e).size() == 4, "piezas: tambien el video", juce::String (Video::clips (e).size()));
           #endif
            ver (Markers::getCycles (e).size() == 4, "piezas: sin repetir marcadores");
            const auto otra = PieceCopy::mountVersions (e);
            ver (otra.copied == 0 && otra.skipped.size() == 2, "piezas: donde ya hay algo, no toca nada");
            e.getUndoManager().undo();
            if (clipsEn (90, 105) > 0) e.getUndoManager().undo();
            ver (clipsEn (35, 65) == 0 && clipsEn (90, 105) == 0 && clipsEn (70, 85) == dos, "piezas: montarlas es un solo deshacer");
            main.resized();
            commands.invokeDirectly (Cmd::zoomToFit, false);
            esperar (300);
            foto (main, "110-piezas.png");
        }

        // --- De 1 a 6 versiones
        for (int n : { 1, 3, 6 })
        {
            auto k = dir.getChildFile ("Cierres " + juce::String (n));
            videoDe (k.getChildFile ("pieza_20.mov"), 20.0);
            juce::String g ("Pieza\n20\"\nLOC: Empieza.\nCIERRES\n");
            for (int i = 1; i <= n; ++i) g << i << ". Cierre " << i << "\n";
            k.getChildFile ("guion.txt").replaceWithText (g);
            traer (k, ("Cierres " + juce::String (n)).toRawUTF8());
            const auto c = Markers::getCycles (*studio.getEdit());
            ver (c.size() == n && std::abs (Markers::timeOf (*c.getLast()) - 25.0 * (n - 1)) < 0.001, "piezas: tantas versiones como cierres", ciclos());
        }

        // --- Sin guion: las que se digan
        {
            auto k = dir.getChildFile ("Sin guion");
            videoDe (k.getChildFile ("uno_15.mov"), 15.0);
            traer (k, "Sin guion", 3);
            igual (ciclos(), "15 0.00-15.00, 15 V2 20.00-35.00, 15 V3 40.00-55.00", "piezas: sin guion, las versiones que se han dicho");
            ver (ScriptPlanUi::stored (*studio.getEdit()) == std::nullopt, "piezas: y sin guion en la sesion");
        }

        // --- Varios AAF de la misma duracion: cada uno, una version
        {
            const auto datos = juce::File (u (TXS_TEST_DATA));
            auto k = dir.getChildFile ("Varios AAF");
            k.createDirectory();
            datos.getChildFile ("aaf/PR_Audio_Levels-noBTM.aaf").copyFileTo (k.getChildFile ("pieza_10_v2.aaf"));
            datos.getChildFile ("aaf/PR_Audio_Levels-noBTM.aaf").copyFileTo (k.getChildFile ("pieza_10_v1.aaf"));
            datos.getChildFile ("aaf/PR_Fades.aaf").copyFileTo (k.getChildFile ("pieza_20.aaf"));
            k.getChildFile ("guion.txt").replaceWithText (u ("Pieza\n20\"\nVERSIÓN 1\nLOC: Uno.\nVERSIÓN 2\nLOC: Dos.\n10\"\nVERSIÓN 1\nLOC: Uno.\nVERSIÓN 2\nLOC: Dos.\n"));
            ver (traer (k, "Varios AAF"), "piezas: varios AAF con guion");
            auto punto = [&] (const char* n) { for (auto* m : Markers::getAll (*studio.getEdit())) if (m->getName() == n) return Markers::timeOf (*m); return -1.0; };
            ver (punto ("pieza_20") == 0.0 && punto ("pieza_10_v1") > 40.0 && punto ("pieza_10_v2") > punto ("pieza_10_v1") + 10.0, "piezas: los AAF, de mayor a menor y por version", ciclos());
            ver (Markers::getCycles (*studio.getEdit()).size() == 4, "piezas: con los cuatro marcadores", ciclos());
        }

        // --- El panel del guion: corregir varias y aprender
        {
            const auto f = dir.getChildFile ("suelto.txt");
            f.replaceWithText (u ("Otra\n20\"\nNo me esperaba esto.\nYo tampoco te esperaba.\nPues aquí estamos.\nLOC: Muy pronto.\n"));
            ScriptPlan::Plan leido;
            ver (ScriptPlanUi::read (f, "Mi trabajo", leido).wasOk() && leido.lines.size() == 4, "panel: lee el guion");
            std::optional<ScriptPlan::Plan> sale;
            int veces = 0;
            {
                ScriptPlanPanel panel (ctx, f.getFileName(), leido);
                panel.setLookAndFeel (&main.getLookAndFeel());
                panel.onClose = [&] (std::optional<ScriptPlan::Plan> p) { sale = std::move (p); ++veces; };
                ver (panel.getShown().size() == 3, "panel: de entrada, solo las dudosas", juce::String (panel.getShown().size()));
                panel.showAll (true);
                panel.list.selectRangeOfRows (0, 2);
                panel.keyPressed (juce::KeyPress ('t'));
                panel.setVersion (1);
                panel.durations.setText ("20, 10");
                panel.versions.setSelectedId (3);
                foto (panel, "111-guion.png");
                if (auto* b = dentroDe<juce::TextButton> (panel, [] (auto& x) { return x.getButtonText() == "Usar este guion"; })) b->onClick();
                panel.setLookAndFeel (nullptr);
            }
            ver (veces == 1 && sale && sale->textOf (ScriptPlan::Use::totales).size() == 3 && sale->lines[0].version == 1 && sale->durations == std::vector<int> { 20, 10 } && sale->versions == 3, "panel: varias lineas a la vez, y sale corregido");
            ver (sale && ScriptPlanUi::learn ("Mi trabajo", leido, *sale) && dir.getChildFile ("Perfiles/Mi trabajo/guiones.json").existsAsFile(), "panel: lo corregido queda en el perfil");
            ScriptPlan::Plan otra;
            ScriptPlanUi::read (f, "Mi trabajo", otra);
            ver (otra.textOf (ScriptPlan::Use::totales).size() == 3 && otra.format.isNotEmpty(), "panel: y el siguiente ya sale bien");
        }

        // --- El panel de los audios, con lo que se habria decidido
        {
            studio.createSession ("Audios", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            ScriptPlanUi::store (e, ScriptPlan::read (ScriptText::cellsOf ({ "30\"", "LOC: Uno", "TOTAL: Dos" })));
            const auto w = studio.getSessionFile().getSiblingFile ("Audio").getChildFile ("a.wav");
            escribir (w, 4.0, tono);
            auto* t = TrackHelpers::addAudioTrack (e, false, u ("Locución"));
            auto a = t->insertWaveClip ("uno", w, { { te::TimePosition(), te::TimePosition::fromSeconds (3.0) }, {} }, false), b = t->insertWaveClip ("dos", w, { { te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (7.0) }, {} }, false);
            main.showIdentify (true);
            auto* panel = main.getIdentifyPanel();
            ver (panel != nullptr && ! panel->isRunning(), "audios: el panel se abre");
            std::vector<Identify::Entry> x (2);
            x[0].clip = a->itemID; x[0].heard.voice = true; x[0].heard.name = "uno"; x[0].decision.role = Identify::Role::narration; x[0].decision.trust = Identify::Trust::high; x[0].decision.why = "Coincide con el guion.";
            x[1].clip = b->itemID; x[1].heard.voice = true; x[1].heard.name = "dos"; x[1].heard.start = 4.0; x[1].decision.role = Identify::Role::totales; x[1].decision.why = "En duda.";
            panel->show (x);
            esperar (100);
            ver (b->getTrack()->getName() == "Totales" && panel->getEntries()[0].heard.name == "dos" && panel->getStatus().contains ("1 en duda"), "audios: los reparte y pone delante lo dudoso", panel->getStatus());
            ver (studio.getSessionFile().getSiblingFile (u ("Qué es cada audio.txt")).loadFileAsString().contains ("dos"), "audios: y queda escrito");
            foto (*panel, "112-audios.png");
            panel->setRole (0, Identify::Role::reference);
            ver (b->getTrack()->getName() == "Loc referencia" && ! b->isMuted() && Listen::is (*dynamic_cast<te::AudioTrack*> (b->getTrack())), "audios: cambiarlo mueve el clip");
            e.getUndoManager().undo();
            e.getUndoManager().undo();
            ver (t->getClips().size() == 2, "audios: dos deshacer y todo como estaba", juce::String (t->getClips().size()));
            main.showIdentify (false);

            // --- La cola
            Exporter::Job j;
            j.folder = dir;
            for (int i = 0; i < 3; ++i) Exporter::addToQueue (e, j);
            auto cola = Exporter::queue (e);
            Exporter::setDone (e, cola[1].id);
            {
                ExportComponent ex (ctx, {});
                ex.setLookAndFeel (&main.getLookAndFeel());
                ex.setSize (980, 760);
                auto boton = [&] (const char* n) { return dentroDe<juce::TextButton> (ex, [n] (auto& q) { return q.getButtonText() == n; }); };
                auto *hechos = boton ("Quitar lo exportado"), *vaciar = boton ("Vaciar cola");
                ver (hechos != nullptr && vaciar != nullptr && hechos->isEnabled() && vaciar->isEnabled(), "cola: los dos botones");
                foto (ex, "113-cola.png");
                if (hechos != nullptr) hechos->onClick();
                ver (Exporter::queue (e).size() == 2 && ! hechos->isEnabled(), "cola: quitar lo ya exportado", juce::String ((int) Exporter::queue (e).size()));
                if (vaciar != nullptr) vaciar->onClick();
                ver (Exporter::queue (e).empty() && ! vaciar->isEnabled(), "cola: vaciarla");
                ex.setLookAndFeel (nullptr);
            }
        }
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}

/** «TxStudioUiTests escucha <carpeta>»: identifica de verdad los audios de una carpeta, con la transcripcion instalada. Dentro:
    guion.txt y sitios.txt, con lineas «archivo;segundo;tipo que deberia salir;archivo que lleva mezclado a -14 dB (o nada)». */
int pruebasEscucha (const juce::File& carpeta)
{
    const char* app = "TxSound Studio Pruebas Escucha";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-escucha-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        studio.createSession ("Escucha", "vacia", "25", 0);
        auto& e = *studio.getEdit();
        ScriptPlan::Plan plan;
        ver (ScriptPlanUi::read (carpeta.getChildFile ("guion.txt"), "General", plan).wasOk(), "escucha: lee el guion");
        ScriptPlanUi::store (e, plan);

        std::map<juce::String, juce::String> debe;
        auto* t = TrackHelpers::addAudioTrack (e, false, "Audios");
        juce::StringArray sitios;
        carpeta.getChildFile ("sitios.txt").readLines (sitios);
        for (auto& l : sitios)
        {
            const auto p = juce::StringArray::fromTokens (l, ";", {});
            if (p.size() < 3) continue;
            auto lee = [&] (const juce::String& n)
            {
                juce::WavAudioFormat w;
                std::unique_ptr<juce::AudioFormatReader> r (w.createReaderFor (carpeta.getChildFile (n).createInputStream().release(), true));
                juce::AudioBuffer<float> b (1, r != nullptr ? (int) r->lengthInSamples : 0);
                if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, false);
                return b;
            };
            auto b = lee (p[0]);
            if (p.size() > 3 && p[3].trim().isNotEmpty())
            {
                const auto x = lee (p[3].trim());
                b.setSize (1, juce::jmax (b.getNumSamples(), x.getNumSamples()), true, true);
                b.addFrom (0, 0, x, 0, 0, x.getNumSamples(), juce::Decibels::decibelsToGain (-14.0f));
            }
            const auto f = dir.getChildFile ("Audio").getChildFile (p[0]);
            escribir (f, b.getNumSamples() / 48000.0, [&] (double s) { return b.getSample (0, juce::jlimit (0, b.getNumSamples() - 1, juce::roundToInt (s * 48000.0))); });
            const double a = p[1].getDoubleValue();
            t->insertWaveClip (f.getFileNameWithoutExtension(), f, { { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (a + b.getNumSamples() / 48000.0) }, {} }, false);
            debe[f.getFileNameWithoutExtension()] = p[2].trim();
        }

        const auto desde = juce::Time::getMillisecondCounter();
        main.showIdentify (true, true);
        auto* panel = main.getIdentifyPanel();
        ver (panel->isRunning(), "escucha: empieza", panel->getStatus());
        ver (hasta ([&] { return ! panel->isRunning(); }, 240000), "escucha: termina", panel->getStatus() + " " + juce::String ((juce::Time::getMillisecondCounter() - desde) / 1000) + " s");
        std::printf ("%s\n", Identify::report (e, panel->getEntries()).toRawUTF8());
        for (auto& x : panel->getEntries())
        {
            juce::String dicho;
            for (auto& w : x.heard.words) dicho << w.text << " ";
            auto* c = te::findClipForID (e, x.clip);
            ver (Identify::nameOf (x.decision.role) == debe[x.heard.name], "escucha: es lo que debe", x.heard.name + " -> " + Identify::nameOf (x.decision.role) + (c != nullptr && c->isMuted() ? " (Mute)" : "") + " | " + x.heard.language + " | " + dicho);
        }
        ver (panel->getEntries().size() == debe.size(), "escucha: no falta ninguno", juce::String ((int) panel->getEntries().size()));
        main.showIdentify (false);
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
