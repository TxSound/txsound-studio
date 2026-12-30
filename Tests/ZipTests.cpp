// «TxStudioUiTests zip [carpeta]» (0.69): guiones .odt y .rtf y varios a la vez, parejas L y R, «Solo escucha», sitio y timecode de las
// piezas, zip con solo el guion, audio de los videos, la tabla de audios y traer Totales de otro trabajo. Todo inventado.
#include "Tarjeta.h"
#include "engine/ConnectStation.h"
#include "engine/Exporter.h"
#include "engine/Fetch.h"
#include "engine/Listen.h"
#include "engine/Markers.h"
#include "engine/Monitor.h"
#include "engine/PairUp.h"
#include "engine/ClipFormat.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "ui/IntakePanel.h"
#include "ui/MainComponent.h"
#include "ui/ScriptPlanPanel.h"

using namespace txs;
using Identify::Role;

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
te::TimePosition en (double s)      { return te::TimePosition::fromSeconds (s); }

juce::File odt (const juce::File& f, const char* cuerpo)
{
    const auto x = u ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><office:document-content xmlns:office=\"o\" xmlns:text=\"t\" xmlns:table=\"b\" xmlns:style=\"s\" xmlns:fo=\"f\"><office:automatic-styles>"
                      "<style:style style:name=\"N\" style:family=\"text\"><style:text-properties fo:font-weight=\"bold\"/></style:style></office:automatic-styles><office:body><office:text>")
                    + u (cuerpo) + "</office:text></office:body></office:document-content>";
    juce::ZipFile::Builder b;
    b.addEntry (new juce::MemoryInputStream (x.toRawUTF8(), x.getNumBytesAsUTF8(), true), 5, "content.xml", {});
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::FileOutputStream o (f);
    b.writeToStream (o, nullptr);
    return f;
}

juce::String todo (const std::vector<ScriptText::Cell>& c)
{
    juce::StringArray s;
    for (auto& x : c) s.add (x.text);
    return s.joinIntoString ("|");
}

float pico (const std::vector<float>& v)    { float m = 0.0f; for (auto x : v) m = juce::jmax (m, std::abs (x)); return m; }
} // namespace

int pruebasZip (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Zip";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-zip-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));

    // ------------------------------------------------------------ Guiones
    {
        std::vector<ScriptText::Cell> c;
        auto r = ScriptText::readCells (odt (dir.getChildFile ("a.odt"), "<text:h>La casa</text:h><text:p>Duración: 30\"</text:p><table:table><table:table-row><table:table-cell><text:p>LOC</text:p></table:table-cell><table:table-cell><text:p>Este <text:span text:style-name=\"N\">domingo</text:span><text:s/>vuelve.</text:p></table:table-cell></table:table-row>"
                                                                          "<table:table-row><table:table-cell><text:p>TOTAL</text:p></table:table-cell><table:table-cell><text:p>Nadie sale.</text:p></table:table-cell></table:table-row></table:table><text:list><text:list-item><text:p>Uno</text:p></text:list-item></text:list>"), c);
        ver (r.wasOk() && todo (c).contains ("Este domingo vuelve.") && todo (c).contains ("Nadie sale.") && todo (c).contains ("Uno"), "odt: texto, tabla y lista, sin juntar palabras", r.getErrorMessage() + todo (c));
        const auto p = ScriptPlan::read (c);
        ver (p.textOf (ScriptPlan::Use::totales).size() == 1 && p.textOf (ScriptPlan::Use::narration).size() >= 1 && p.durations == std::vector<int> { 30 }, "odt: se entiende que es cada linea", juce::String ((int) p.lines.size()));

        dir.getChildFile ("b.rtf").replaceWithText ("{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Arial;}}{\\info{\\author Nadie}}\\pard 30\\'22\\par LOC: Ma\\'f1ana vuelve el oto\\u241?o.\\par {\\b TOTAL:} Nadie sale.\\par}");
        r = ScriptText::readCells (dir.getChildFile ("b.rtf"), c);
        ver (r.wasOk() && todo (c).contains (u ("LOC: Mañana vuelve el otoño.")) && todo (c).contains ("TOTAL: Nadie sale.") && ! todo (c).contains ("Arial") && ! todo (c).contains ("Nadie|"), "rtf: con sus acentos y sin lo que no es texto", r.getErrorMessage() + todo (c));

        dir.getChildFile ("roto.odt").replaceWithText ("esto no es un documento");
        ver (ScriptText::readCells (dir.getChildFile ("roto.odt"), c).failed(), "odt: uno roto se dice, no sale vacio");

        auto plan = [] (const char* t) { return ScriptPlan::read (ScriptText::cellsOf (juce::StringArray::fromLines (u (t)))); };
        const auto j = ScriptPlan::join ({ { "guion_30.odt", plan ("30\"\nLOC: Este domingo vuelve.\nTOTAL: Nadie sale.\n") }, { "guion_15.odt", plan ("15\"\nLOC: Vuelve el domingo.\n") }, { "guion_30.pdf", plan ("30\"\nLOC: Este domingo vuelve.\nTOTAL: Nadie sale.\n") } });
        ver (j.plan.durations.size() == 2 && j.used.size() == 2 && j.repeated.size() == 1 && j.plan.spokenText().size() == 3, "varios guiones: se juntan y el repetido no se repite", juce::String ((int) j.plan.durations.size()) + " " + j.used.joinIntoString (",") + " / " + j.repeated.joinIntoString (","));
    }

    // ------------------------------------------------------------ Parejas L y R
    {
        juce::String resto;
        ver (PairUp::sideOf ("tema.L.wav", resto) == 0 && resto == "tema" && PairUp::sideOf ("tema_R.wav", resto) == 1 && PairUp::sideOf ("fx A2", resto) == 1 && PairUp::sideOf ("golpe_01.wav", resto) == 0 && PairUp::sideOf ("Total", resto) == -1 && PairUp::sideOf ("Hotel", resto) == -1, "parejas: el lado, por el nombre");
        juce::Random z (5);
        std::vector<float> a (96000), b (96000), otro (96000), dos (96000);
        for (size_t i = 0; i < a.size(); ++i)
        {
            const double t = i / 48000.0, e = 0.2 + 0.8 * std::abs (std::sin (t * 9.0));
            a[i] = (float) (e * (0.3 * std::sin (t * 1500.0) + 0.05 * (z.nextFloat() - 0.5)));
            b[i] = (float) (e * (0.3 * std::sin (t * 1500.0 + 0.8) + 0.05 * (z.nextFloat() - 0.5)));
            otro[i] = (float) (std::abs (std::sin (t * 5.0 + 1.0)) * 0.3 * std::sin (t * 2700.0));
            dos[i] = a[i] * 0.999f;
        }
        const auto estereo = PairUp::compare (a, b, 48000.0), distinto = PairUp::compare (a, otro, 48000.0), igual = PairUp::compare (a, dos, 48000.0);
        ver (estereo.envelope > 0.9 && ! estereo.identical && distinto.envelope < 0.55 && std::abs (distinto.wave) < 0.3 && igual.identical, "parejas: un estereo, dos cosas distintas y dos iguales", juce::String (estereo.envelope, 2) + " " + juce::String (distinto.envelope, 2) + " " + juce::String (distinto.wave, 2));
    }

    // ------------------------------------------------------------ Frases en los stems de otro trabajo
    {
        std::vector<ScriptText::Word> w;
        double t = 0.0;
        for (auto& x : juce::StringArray::fromTokens (u ("buenas tardes a todos nadie sale de aquí con vida y ahora la publicidad apaga la luz"), " ", {})) { w.push_back ({ x, t, t + 0.3 }); t += 0.35; }
        const auto f = Fetch::find (w, u ("Nadie sale de aquí con vida."));
        ver (f && f->likeness > 0.95 && std::abs (f->start - 4 * 0.35 + 0.05) < 0.08 && std::abs (f->end - (9 * 0.35 + 0.3 + 0.05)) < 0.08, "traer: la frase, con sus bordes", f ? juce::String (f->start, 3) + " " + juce::String (f->end, 3) : juce::String ("nada"));
        ver (! Fetch::find (w, u ("Esto no lo ha dicho nadie jamás en este trabajo")), "traer: lo que no esta, no se inventa");
    }

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir.getChildFile ("Sesiones"));
        dir.getChildFile ("Sesiones").createDirectory();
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
        auto tono = [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); };
        juce::String resumen;
        IntakeUi::Hooks h;
        h.onDone = [&] (const juce::String& s) { resumen = s; };
        auto traer = [&] (const juce::File& carpeta, const char* nombre, const char* fps = "25")
        {
            resumen = {};
            Intake::Contents x;
            Intake::look (carpeta, x);
            studio.createSession (nombre, "vacia", fps, 0);
            IntakeUi::bring (ctx, x, "General", h, 1);
            const bool bien = hasta ([&] { return resumen.isNotEmpty(); });
            std::printf ("       --- %s\n%s\n", nombre, resumen.toRawUTF8());
            return bien;
        };
        auto ciclos = [&] { juce::StringArray s; for (auto* m : Markers::getCycles (*studio.getEdit())) s.add (m->getName() + " " + SessionTc::format (*studio.getEdit(), Markers::timeOf (*m)) + " +" + juce::String (Markers::endOf (*m) - Markers::timeOf (*m), 3)); return s.joinIntoString (", "); };
        auto pista = [&] (const juce::String& n) { for (auto* t : te::getAudioTracks (*studio.getEdit())) if (t->getName() == n) return t; return (te::AudioTrack*) nullptr; };

        // -------------------------------------------------------- Solo el guion, en dos documentos, y uno ilegible
        {
            auto k = dir.getChildFile ("Cunas");
            odt (k.getChildFile ("cuna 20.odt"), "<text:p>20\"</text:p><text:p>Versiones: 2</text:p><text:p>LOC: Este domingo vuelve el misterio.</text:p><text:p>TOTAL: Nadie sale de aquí con vida.</text:p>");
            odt (k.getChildFile ("cuna 30.odt"), "<text:p>30\"</text:p><text:p>LOC: Una historia que no podrás olvidar.</text:p><text:p>TOTAL: Nadie sale de aquí con vida.</text:p>");
            k.getChildFile ("guion viejo.odt").replaceWithText ("roto");
            ver (traer (k, "Solo guion"), "solo guion: entra");
            auto& e = *studio.getEdit();
            const auto c = Markers::getCycles (e);
            ver (c.size() >= 2 && c[0]->getName().startsWith ("30\"") && std::abs (Markers::endOf (*c[0]) - Markers::timeOf (*c[0]) - 30.0) < 0.001, "solo guion: una pieza por duracion, la larga primero", ciclos());
            ver (Texts::items (e).size() >= 4, "solo guion: sus textos, en la pista de textos", juce::String (Texts::items (e).size()));
            ver (resumen.startsWith (u ("EL GUION NO SE HA PODIDO LEER")) && resumen.contains ("guion viejo.odt"), "solo guion: el ilegible se dice lo primero");

            // Traer los Totales
            const auto stem = escribir (dir.getChildFile ("Otro/TOT.wav"), 10.0, tono);
            Fetch::Found f { u ("Nadie sale de aquí con vida."), stem, 4.0, 6.0, 1.0 };
            const auto p = Fetch::place (e, { f }, { u ("Nadie sale de aquí con vida."), "Otra que falta." });
            auto* t = pista ("Totales");
            int sitios = 0;
            for (auto& x : Texts::items (e)) sitios += x.text() == u ("Nadie sale de aquí con vida.") ? 1 : 0;
            ver (t != nullptr && p.placed == sitios && sitios >= 2 && p.missing.size() == 1 && std::abs (t->getClips()[0]->getPosition().getOffset().inSeconds() - 4.0) < 0.001, "traer: en cada sitio de su texto, y dice lo que falta", juce::String (p.placed));
            ver (dynamic_cast<te::WaveAudioClip*> (t != nullptr ? t->getClips()[0] : nullptr) != nullptr && studio.getSessionFile().getSiblingFile ("Audio/TOT.wav").existsAsFile() && stem.existsAsFile(), "traer: el stem se copia, el original no se toca");
        }

       #if TXS_FFMPEG
        // -------------------------------------------------------- Videos sin AAF: piezas en segundos justos, tambien a 29,97 y 23,976
        for (auto* fps : { "25", "2997df", "23976" })
        {
            auto k = dir.getChildFile (juce::String ("Videos ") + fps);
            videoDe (k.getChildFile ("a_20.mov"), 20.0);
            videoDe (k.getChildFile ("b_10.mov"), 10.0);
            k.getChildFile ("guion.txt").replaceWithText (u ("30\", 20\", 10\"\nVersiones: 2\nLOC: Este domingo.\nTOTAL: Nadie sale.\n"));
            ver (traer (k, (juce::String ("Videos ") + fps).toRawUTF8(), fps), "piezas: entra");
            auto& e = *studio.getEdit();
            juce::Array<te::MarkerClip*> c;
            for (auto* m : Markers::getCycles (e)) c.add (m);
            bool justo = c.size() == 6, hueco = true;
            for (int i = 0; i < c.size(); ++i)
            {
                justo = justo && SessionTc::format (e, Markers::timeOf (*c[i])).endsWith ("00") && std::abs (Markers::endOf (*c[i]) - Markers::timeOf (*c[i]) - c[i]->getName().getIntValue()) < 0.001;
                if (i > 0) { const double g = Markers::timeOf (*c[i]) - Markers::endOf (*c[i - 1]); hueco = hueco && g >= 4.999 && g < 6.1; }
            }
            ver (justo && hueco && c[0]->getName().startsWith ("30\""), "piezas: en su cuadro 00, con su duracion exacta y 5 s entre todas", ciclos());
        }
       #endif

        // -------------------------------------------------------- Solo escucha
        {
            studio.createSession ("Escucha", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto sen = [&] (const char* n, double hz, float amp) { return escribir (studio.getSessionFile().getSiblingFile ("Audio").getChildFile (n), 20.0, [=] (double t) { return amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * t); }); };
            auto* voz = TrackHelpers::addAudioTrack (e, true, "Voz");
            auto* ref = TrackHelpers::addAudioTrack (e, true, "Loc referencia");
            voz->insertWaveClip ("voz", sen ("voz.wav", 440.0, 0.1f), { { en (0), en (20) }, {} }, false);
            ref->insertWaveClip ("ref", sen ("ref.wav", 1000.0, 0.3f), { { en (0), en (20) }, {} }, false);
            auto exporta = [&] (const char* n)
            {
                Exporter::Job j;
                j.folder = dir.getChildFile (n);
                j.folder.createDirectory();
                j.format.type = Exporter::Type::wav;
                j.tracks = { voz->itemID, ref->itemID };
                j.what = Exporter::What::session;
                j.mix = true;
                Exporter::run (e, j);
                return j.folder.findChildFiles (juce::File::findFiles, false, "*.wav");
            };
            ver (Routing::setOutput (*ref, { Routing::Output::Type::listen, {}, {} }) && Listen::is (*ref) && Routing::currentOutput (*ref).label == "Solo escucha" && ! Listen::isSharedByConnect (*ref), "solo escucha: es una salida, y por Connect no va salvo que se pida");
            const auto files = exporta ("Entrega");
            bool limpio = files.size() > 0, sinRef = true;
            for (auto& f : files)
            {
                sinRef = sinRef && ! f.getFileName().containsIgnoreCase ("referencia");
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                juce::AudioBuffer<float> b (2, r != nullptr ? 96000 : 1);
                if (r != nullptr) r->read (&b, 0, 96000, 0, true, true);
                limpio = limpio && r != nullptr && std::abs (b.getMagnitude (0, b.getNumSamples()) - 0.1f) < 0.003f;
            }
            ver (limpio && sinRef, "solo escucha: ni en la mezcla ni en los stems", juce::String (files.size()));

            Tarjeta tarjeta (studio.getEngine());
            juce::SpinLock cerrojo;
            std::vector<float> datos;
            tarjeta.alBloque = [&] (auto& b) { const juce::SpinLock::ScopedLockType l (cerrojo); datos.insert (datos.end(), b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples()); };
            auto& tr = e.getTransport();
            tr.ensureContextAllocated (true);
            esperar (300);
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            tr.play (false);
            tarjeta.hasta (0.5);
            auto oir = [&] { esperar (250); { const juce::SpinLock::ScopedLockType l (cerrojo); datos.clear(); } esperar (500); const juce::SpinLock::ScopedLockType l (cerrojo); return pico (datos); };
            const float dos = oir();
            ver (dos > 0.36f && dos < 0.42f, "solo escucha: en los monitores, junto a la mezcla", juce::String (dos, 3));
            ref->getVolumePlugin()->setVolumeDb (-20.0f);
            const float baja = oir();
            ref->getVolumePlugin()->setVolumeDb (0.0f);
            ref->setMute (true);
            const float muda = oir();
            ref->setMute (false);
            voz->setMute (true);
            const float sola = oir();
            voz->setMute (false);
            ref->setSolo (true);
            const float enSolo = oir();
            ref->setSolo (false);
            voz->setSolo (true);
            const float otraSola = oir();
            voz->setSolo (false);
            ver (std::abs (baja - 0.13f) < 0.012f && std::abs (muda - 0.1f) < 0.006f && std::abs (sola - 0.3f) < 0.012f, "solo escucha: obedece a su volumen y a su mute", juce::String (baja, 3) + " " + juce::String (muda, 3) + " " + juce::String (sola, 3));
            ver (std::abs (enSolo - 0.3f) < 0.012f && std::abs (otraSola - 0.1f) < 0.006f, "solo escucha: y al solo, suyo y de otra", juce::String (enSolo, 3) + " " + juce::String (otraSola, 3));
            tr.stop (false, false);
        }

        // -------------------------------------------------------- La tabla: por pistas, varias a la vez, unir, separar y aprender
        {
            studio.createSession ("Tabla", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            const auto audio = studio.getSessionFile().getSiblingFile ("Audio");
            const auto l = escribir (audio.getChildFile ("l.wav"), 4.0, tono), r = escribir (audio.getChildFile ("r.wav"), 4.0, [] (double t) { return 0.1f * (float) std::sin (t * 1700.0); });
            auto *a = TrackHelpers::addAudioTrack (e, false, "Efectos"), *b = TrackHelpers::addAudioTrack (e, false, "Efectos 2");
            auto pone = [&] (te::AudioTrack* t, const char* n, const juce::File& f, double at) { auto c = t->insertWaveClip (n, f, { { en (at), en (at + 3.0) }, {} }, false); c->state.setProperty (Aaf::sortedAsId, u (n), nullptr); return c; };
            auto x = pone (a, "trueno norte 1", l, 0.0), y = pone (b, "trueno sur 2", r, 0.0), q = pone (a, "campana", l, 5.0);
            main.showIdentify (true);
            auto* panel = main.getIdentifyPanel();
            std::vector<Identify::Entry> v (3);
            te::Clip* clips[] { x.get(), y.get(), q.get() };
            for (size_t i = 0; i < 3; ++i) { v[i].clip = clips[i]->itemID; v[i].heard.name = clips[i]->getName(); v[i].heard.fromAaf = true; v[i].heard.start = clips[i]->getPosition().getStart().inSeconds(); v[i].heard.before = Role::effects; v[i].decision.role = Role::effects; v[i].decision.trust = i == 1 ? Identify::Trust::low : Identify::Trust::medium; v[i].decision.why = "Suena a efecto."; }
            panel->show (v);
            const auto& filas = panel->getRows();
            ver (filas.size() == 3 && filas[0].entry == -1 && filas[0].track == b->itemID && filas[1].entry >= 0 && filas[2].track == a->itemID, "tabla: una fila por pista, y la dudosa arriba y abierta", juce::String ((int) filas.size()));
            panel->toggle (2);
            ver (panel->getRows().size() == 5, "tabla: se abre hasta los clips");
            foto (*panel, "120-tabla.png");
            // «M» sobre dos filas de pista: los tres clips
            panel->getList().selectRow (0); panel->getList().selectRow (2, true, false);
            ver (panel->chosen().size() == 3 && panel->keyPressed (juce::KeyPress ('m')) , "tabla: una tecla para varias filas");
            int musica = 0;
            for (auto* t : te::getAudioTracks (e)) if (t->getName().startsWith (u ("Música"))) musica += t->getClips().size();
            ver (musica == 3, "tabla: los tres pasan a Música", juce::String (musica));
            ver (panel->accept() == 3 && WorkProfile::load ("General").trackFor ("Trueno norte 9", {}, AudioKind::effect) == u ("Música"), "tabla: al aceptar, el perfil lo aprende");
            e.getUndoManager().undo();
            ver (a->getClips().size() == 2 && b->getClips().size() == 1, "tabla: y es un solo deshacer", juce::String (a->getClips().size()));

            ClipOps::Clips dos, hecho;
            dos.add (a->getClips()[0]); dos.add (b->getClips()[0]);
            e.getUndoManager().beginNewTransaction();
            const auto ok = PairUp::joinClips (e, dos, hecho);
            ver (ok.wasOk() && hecho.size() == 1 && ClipFormat::channels (*hecho[0]) == 2 && std::abs (hecho[0]->getPosition().getStart().inSeconds()) < 1.0e-6 && TrackHelpers::isStereo (*dynamic_cast<te::AudioTrack*> (hecho[0]->getTrack())), "tabla: unir L y R a mano", ok.getErrorMessage());
            if (hecho.size() == 1)
            {
                ClipOps::Clips sueltos;
                e.getUndoManager().beginNewTransaction();
                const auto s = PairUp::separate (e, *hecho[0], sueltos);
                ver (s.wasOk() && sueltos.size() == 2 && ClipFormat::channels (*sueltos[0]) == 1 && ClipFormat::channels (*sueltos[1]) == 1 && sueltos[0]->getTrack() != sueltos[1]->getTrack(), "tabla: y separarlos", s.getErrorMessage());
            }
            main.showIdentify (false);
        }
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
