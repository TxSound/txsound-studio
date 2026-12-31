// «TxStudioUiTests versiones [carpeta]» (0.72): el nombre de cada version, sus marcadores, montar las demas con su cierre y repartir una
// locucion grabada entera. Con sonidos y frases inventados.
// «TxStudioUiTests medirversiones <sesion> <guion> [voz]»: lo mismo contra un trabajo ya hecho, sobre una copia. Solo da cifras.
#include "Tarjeta.h"
#include "engine/Identify.h"
#include "engine/ClipGain.h"
#include "engine/AafImport.h"
#include "engine/Markers.h"
#include "engine/PieceCopy.h"
#include "engine/SessionName.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"
#include "engine/Versions.h"
#include "engine/VoiceSplit.h"
#include "ui/MainComponent.h"
#include "ui/ScriptPlanPanel.h"
#include "ui/VersionsPanel.h"
#include "ui/VoiceSplitPanel.h"

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
template <class F> bool hasta (F f, int ms = 30000) { for (int t = 0; t < ms; t += 50) { if (f()) return true; esperar (50); } return f(); }
te::TimePosition en (double s)      { return te::TimePosition::fromSeconds (s); }
juce::String dos (double x)         { return juce::String (x, 2); }

te::AudioTrack* pista (te::Edit& e, const juce::String& n)
{
    for (auto* t : te::getAudioTracks (e)) if (t->getName() == n) return t;
    return nullptr;
}

/** Donde empieza cada clip de ese tramo y desde que segundo del archivo suena: «7.20@0.00». */
juce::String clipsDe (te::AudioTrack& t, double a, double z)
{
    std::vector<std::pair<double, juce::String>> r;
    for (auto* c : t.getClips())
        if (const double s = c->getPosition().getStart().inSeconds(); s >= a - 0.001 && s < z - 0.001)
            r.push_back ({ s, dos (s) + "@" + dos (c->getPosition().getOffset().inSeconds()) + (c->isMuted() ? "m" : "") });
    std::sort (r.begin(), r.end());
    juce::StringArray x;
    for (auto& [s, k] : r) x.add (k);
    return x.joinIntoString (" ");
}

void pon (te::AudioTrack& t, const juce::File& f, double at, double length, double offset, juce::uint64* id = nullptr)
{
    auto c = t.insertWaveClip ("voz", f, { { en (at), en (at + length) }, te::TimeDuration::fromSeconds (offset) }, false);
    if (id != nullptr && c != nullptr) *id = c->itemID.getRawID();
}

void igual (const juce::String& hay, const juce::String& debe, const char* que)     { ver (hay == debe, que, hay == debe ? juce::String() : "\n         hay:  " + hay + "\n         debe: " + debe); }
} // namespace

int pruebasVersiones (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Versiones";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-versiones-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    dir.getChildFile ("Perfiles/Mi trabajo").createDirectory();

    // --- El nombre de cada version
    {
        auto reglas = VersionName::factory();
        const std::pair<const char*, const char*> casos[] {
            { "La casa del faro, estreno el sábado 9 de enero a las 24:00 en la dos", "EST SAB 9 ENE 0000" }, { "Estreno el próximo sábado a las 24:00.", "EST PX SAB 0000" },
            { "Estreno este sábado a las 24:00", "EST SAB 0000" }, { "Mañana a las 24:00", "MAN 0000" }, { "Esta noche a las 24:00", "HOY 0000" }, { "Los sábados a las 24:00", "SABADOS 0000" },
            { "Nueva temporada, el lunes 3 de marzo a las 22:30", "NT LUN 3 MAR 2230" }, { "Una frase cualquiera", "" } };
        for (auto& [frase, nombre] : casos) igual (VersionName::of (u (frase), reglas), nombre, nombre[0] != 0 ? nombre : "sin fecha: sin nombre");
        ver (VersionName::learn (reglas, u ("Estreno este sábado a las 24:00"), "PRE SAB 0000") && VersionName::of (u ("Estreno este viernes a las 22:00"), reglas) == "PRE VIE 2200", "nombre: lo corregido vale para otro dia y otra hora",
             VersionName::of (u ("Estreno este viernes a las 22:00"), reglas));
    }

    // --- El de la promo, aparte del de la sesion
    igual (SessionName::promoIn ("260115 La casa del faro ENE 2026"), "La casa del faro", "promo: sin fecha, mes ni ano");
    igual (SessionName::promoIn ("La casa de mayo"), "La casa de mayo", "promo: un mes que es del titulo se queda");
    igual (SessionName::promoIn ("260115 Faro ENE"), "Faro", "promo: sin el mes suelto");
    igual (SessionName::dateIn ("260115 Faro") + "/" + SessionName::dateIn ("Faro 2026") + "/" + SessionName::dateIn ("261399 Faro"), "260115//", "promo: solo es fecha si lo es");
    igual (SessionName::withDate ("Faro", juce::Time (2026, 0, 5, 10, 0)) + "/" + SessionName::withDate ("260115 Faro", juce::Time (2026, 0, 5, 10, 0)), "260105 Faro/260115 Faro", "promo: la fecha se pone una vez");

    ver (Versions::sameWord ("mistrio", "misterio") && Versions::sameWord ("sabado", "sabados") && ! Versions::sameWord ("lunes", "martes") && ! Versions::sameWord ("casa", "cosa") && ! Versions::sameWord ("22000", "22001"), "palabras: una tilde perdida no la cambia");

    // --- De que version es cada cierre
    const juce::StringArray frases { u ("La casa del faro, estreno el sábado 9 de enero a las 24:00"), u ("La casa del faro, estreno el próximo sábado a las 24:00"), u ("La casa del faro, estreno este sábado a las 24:00"), u ("La casa del faro, mañana a las 24:00") };
    {
        auto texto = [] (const Versions::Match& m) { juce::StringArray s; for (int i : m.closing) s.add (juce::String (i)); return s.joinIntoString (",") + (m.byOrder ? " orden" : ""); };
        igual (texto (Versions::match ({ u ("mañana a las doce de la noche"), u ("estreno este sábado a las 24 horas"), u ("estreno el próximo sábado, a las 24") }, frases, 4)), "-1,2,1,0", "cierres: por lo que dicen, aunque vengan en otro orden");
        igual (texto (Versions::match ({ "", "", "" }, frases, 4)), "-1,0,1,2 orden", "cierres: sin escuchar, por el orden");
        igual (texto (Versions::match ({ "", "", "", "" }, frases, 4)), "0,1,2,3 orden", "cierres: si estan todos, el primero es el de la primera");
        igual (texto (Versions::match ({ u ("estreno el próximo sábado"), u ("algo que no tiene nada que ver"), u ("mañana a las 24") }, frases, 4)), "-1,0,1,2", "cierres: el que no se entiende, donde falta");
        ver (Versions::match ({ u ("estreno el próximo sábado"), u ("algo que no tiene nada que ver"), u ("mañana a las 24") }, frases, 4).notes.size() == 1, "cierres: y lo dice");
        ver (Versions::isTrackName ("LOC VERSIONES") && Versions::isTrackName ("Cierres") && ! Versions::isTrackName ("LOC") && ! Versions::isTrackName (u ("Música")), "cierres: la pista se conoce por su nombre");
    }

    {
        StudioEngine studio (app);
        dir.getChildFile ("Sesiones").createDirectory();
        studio.setSessionsFolder (dir.getChildFile ("Sesiones"));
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

        ScriptPlan::Plan plan;
        plan.title = "La casa del faro";
        plan.durations = { 30, 15 };
        plan.versions = 4;
        for (auto* s : { "Nadie quiere volver a la isla.", "Pero alguien enciende la luz." }) plan.lines.push_back ({ u (s), ScriptPlan::Use::narration, 30, 0, {}, "etiqueta loc", true });
        for (int v = 1; v <= 4; ++v) plan.lines.push_back ({ frases[v - 1], ScriptPlan::Use::narration, 0, v, {}, "sin etiqueta", false });
        ScriptPlanUi::nameVersions (plan, "Mi trabajo");

        // --- La ventana del guion: nombres, solo lo dudoso y una version mas
        {
            std::optional<ScriptPlan::Plan> sale;
            ScriptPlanPanel panel (ctx, "guion.txt", plan);
            panel.setLookAndFeel (&main.getLookAndFeel());
            foto (panel, "150-guion-versiones.png");
            ver (panel.getShown().size() == 4, "guion: solo las dudosas", juce::String (panel.getShown().size()));
            panel.setName (3, "PRE sab 0000");
            panel.showAll (true);
            foto (panel, "151-guion-todas.png");
            panel.list.selectRow (0);
            panel.setVersion (5);
            const auto p = panel.plan();
            ver (p.versions == 5 && p.lines[0].version == 5 && p.names.at (1) == "EST SAB 9 ENE 0000" && p.names.at (3) == "PRE SAB 0000" && p.names.at (4) == "MAN 0000", "guion: anade la version y lleva los nombres");
            ver (ScriptPlanUi::learn ("Mi trabajo", plan, p) && dir.getChildFile ("Perfiles/Mi trabajo/versiones.json").existsAsFile(), "guion: el nombre corregido se aprende");
            ScriptPlan::Plan otro (plan);
            otro.names.clear();
            ScriptPlanUi::nameVersions (otro, "Mi trabajo");
            ver (otro.names[3] == "PRE SAB 0000" && otro.names[2] == "EST PX SAB 0000", "guion: y el siguiente sale ya asi", otro.names[3]);
            panel.setLookAndFeel (nullptr);
        }

        // --- Montar con los cierres: 30 y 15 de cuatro versiones
        const auto wav = dir.getChildFile ("voz.wav");
        escribir (wav, 60.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });
        for (int caso = 0; caso < 3; ++caso)        // 0: escuchados; 1: sin escuchar; 2: la de 15 sin los suyos
        {
            studio.createSession ("Versiones " + juce::String (caso), "vacia", "25", 0);
            auto& e = *studio.getEdit();
            ScriptPlanUi::store (e, plan);
            ver (caso > 0 || ScriptPlanUi::stored (e)->names == plan.names, "montar: los nombres quedan en la sesion");
            for (int v = 1; v <= 4; ++v) PieceCopy::addPiece (e, 35.0 * (v - 1), 30, v, {}, plan.names[v]);
            for (int v = 1; v <= 4; ++v) PieceCopy::addPiece (e, 140.0 + 20.0 * (v - 1), 15, v, {}, plan.names[v]);
            auto* loc = TrackHelpers::addAudioTrack (e, false, "LOC");
            auto* versiones = TrackHelpers::addAudioTrack (e, false, "LOC VERSIONES");
            auto* ref = TrackHelpers::addAudioTrack (e, false, "LOC REF");
            auto* mus = TrackHelpers::addAudioTrack (e, false, "MUS");
            PieceCopy::Heard oido;
            juce::uint64 id = 0;
            pon (*loc, wav, 5.0, 3.0, 0.0);
            pon (*loc, wav, 24.0, 1.4, 4.0);
            pon (*loc, wav, 26.0, 2.0, 6.0, &id);           oido.said[id] = u ("estreno el sábado nueve de enero a las 24");
            pon (*loc, wav, 151.0, 2.0, 6.0, &id);          oido.said[id] = u ("estreno el sábado nueve de enero a las 24");
            pon (*ref, wav, 0.0, 30.0, 0.0);
            pon (*mus, wav, 0.0, 30.0, 0.0);
            pon (*mus, wav, 140.0, 15.0, 0.0);
            // Desordenados, uno partido por una respiracion, otro tan largo que no cabe, y todos pasan del final de la pieza de 15
            const char* dicen[] { "mañana a las 24", "estreno el próximo sábado a las 24", "estreno este sábado a las 24" };
            for (double base : { 0.0, 140.0 })
            {
                if (caso == 2 && base > 0.0) continue;
                pon (*versiones, wav, base + 0.0, 1.5, 10.0, &id);      oido.said[id] = u (dicen[0]);
                pon (*versiones, wav, base + 3.0, 1.0, 13.0, &id);      oido.said[id] = u ("estreno el próximo");
                pon (*versiones, wav, base + 4.01, 1.0, 14.5, &id);     oido.said[id] = u ("sábado a las 24");
                pon (*versiones, wav, base + 14.0, 6.0, 20.0, &id);     oido.said[id] = u (dicen[2]);
            }
            if (caso != 1) oido.phrases = plan.phrases(); else oido.said.clear();

            ver (PieceCopy::toHear (e).size() == (size_t) (caso == 2 ? 4 : 8) + 4, "montar: escucha los cierres y el final de la locucion", juce::String (PieceCopy::toHear (e).size()));
            const auto antes = clipsDe (*versiones, 0, 1000);
            const auto r = PieceCopy::mountVersions (e, oido);
            ver (r.copied == 6 && r.swapped == 6 && r.problems.isEmpty() && r.byOrder == (caso == 1), "montar: las seis, cada una con su cierre", juce::String (r.copied) + " " + juce::String (r.swapped) + " " + r.problems.joinIntoString (", "));
            igual (clipsDe (*versiones, 0, 1000), antes, "montar: la pista de versiones no se copia");
            const juce::String manana ("61.00@10.00"), proximo ("61.00@13.00 62.01@14.50"), este ("26.00@20.00");
            if (caso != 1)
            {
                igual (clipsDe (*loc, 35, 65), "40.00@0.00 59.00@4.00 " + proximo, "montar: la segunda, con el suyo donde empezaba el de la primera");
                igual (clipsDe (*loc, 70, 100), "75.00@0.00 94.00@4.00 96.00@20.00", "montar: la tercera");
                igual (clipsDe (*loc, 105, 135), "110.00@0.00 129.00@4.00 131.00@10.00", "montar: la cuarta");
                igual (clipsDe (*loc, 160, 176) + " " + clipsDe (*loc, 180, 196) + " " + clipsDe (*loc, 200, 216), "171.00@13.00 172.01@14.50 191.00@20.00 211.00@10.00", "montar: y las de 15");
            }
            else igual (clipsDe (*loc, 35, 65), "40.00@0.00 59.00@4.00 61.00@10.00", "montar: sin escuchar, por el orden de la pista");
            ver (r.notes.joinIntoString (" ").contains ("no cabe"), "montar: dice el que no cabe y no lo corta", r.notes.joinIntoString (" / "));
            ver (caso != 2 || r.notes.joinIntoString (" ").contains (u ("más larga")), "montar: la de 15 usa los de la de 30, y lo dice");
            igual (clipsDe (*ref, 0, 136), "0.00@0.00 35.00@0.00 70.00@0.00 105.00@0.00", "montar: la de referencia se copia");
            ver (mus->getClips().size() == 8, "montar: y la musica");
            e.getUndoManager().undo();
            ver (loc->getClips().size() == 4 && mus->getClips().size() == 2, "montar: un solo deshacer", juce::String (loc->getClips().size()));
        }

        // --- Los marcadores que ya estaban toman su nombre; el cambiado a mano se queda
        {
            studio.createSession ("Nombres", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            PieceCopy::addPiece (e, 0, 20, 1);
            auto* viejo = PieceCopy::addPiece (e, 25, 20, 2);
            viejo->setName ("20\" V2");
            PieceCopy::addPiece (e, 50, 20, 3)->setName ("Mi pieza");
            const int n = PieceCopy::nameVersions (e, { { 1, "HOY 2200" }, { 2, "MAN 2200" }, { 3, "LUN 2200" } });
            juce::StringArray s;
            for (auto* m : Markers::getCycles (e)) s.add (m->getName());
            igual (juce::String (n) + ": " + s.joinIntoString (", "), "2: 20 HOY 2200, 20 MAN 2200, Mi pieza", "marcadores: con su nombre, menos el que has cambiado");
            igual (SessionName::promo (e, juce::File ("C:/x/260115 Faro ENE 2026.txstudio")), "FARO", "promo: del nombre de la sesion");
            SessionName::setPromo (e, "El faro");
            igual (SessionName::promo (e, juce::File ("C:/x/260115 Faro ENE 2026.txstudio")), "EL FARO", "promo: o la que se diga");
        }

        // --- Repartir la locucion entera
        {
            studio.createSession ("Reparto", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            for (int v = 1; v <= 4; ++v) PieceCopy::addPiece (e, 35.0 * (v - 1), 30, v, {}, plan.names[v]);
            PieceCopy::addPiece (e, 140, 15, 1);
            auto* t = TrackHelpers::addAudioTrack (e, false, "Grabacion");
            auto* loc = TrackHelpers::addAudioTrack (e, false, "LOC");
            pon (*t, wav, 0.0, 50.0, 0.0);
            auto* entero = dynamic_cast<te::AudioClipBase*> (t->getClips()[0]);
            // Las palabras, repartidas en cada tramo. Entre los dos ultimos cierres casi no hay pausa
            struct Dicho { double a, z; const char* texto; };
            const std::vector<Dicho> dichos { { 0.5, 2.5, "nadie quiere volver a la isla" }, { 4.0, 6.0, "nadie quiere volver a la isla" }, { 8.0, 10.0, "pero alguien enciende la luz" }, { 12.0, 13.4, "la casa del faro" },
                                              { 13.9, 16.0, "estreno el sábado 9 de enero a las 24" }, { 18.0, 20.0, "estreno el próximo sábado a las 24" }, { 22.0, 24.0, "estreno este sábado a las 24" },
                                              { 24.15, 25.65, "mañana a las 24" }, { 30.0, 31.0, "probando probando" } };
            std::vector<Speech::Segment> suena;
            std::vector<ScriptText::Word> palabras;
            for (auto& d : dichos)
            {
                suena.push_back ({ d.a, d.z });
                const auto w = juce::StringArray::fromTokens (u (d.texto), " ", {});
                for (int i = 0; i < w.size(); ++i) palabras.push_back ({ w[i], d.a + (d.z - d.a) * i / w.size(), d.a + (d.z - d.a) * (i + 1) / w.size() });
            }
            const std::vector<VoiceSplit::Place> sitios { { 30, 0.0, 30.0, { { 3.0, 5.2 }, { 11.0, 13.0 }, { 25.0, 28.6 } } }, { 15, 140.0, 155.0, {} } };
            ClipGain::setRange (*entero, 0.5, 1.0, -6.0f);
            entero->setMuted (true);                    // callado de un reparto anterior
            e.getUndoManager().clearUndoHistory();
            VoiceSplitPanel panel (ctx, *entero, plan, sitios);
            panel.setLookAndFeel (&main.getLookAndFeel());
            panel.propose (suena, palabras);
            foto (panel, "152-repartir.png");
            const auto r = panel.place();
            igual (clipsDe (*loc, 0, 30), "3.00@3.90 11.00@7.90 25.00@11.90 26.90@13.80", "repartir: las frases, sobre la referencia, con la ultima toma y su respiracion");
            auto* cierres = Versions::track (e);
            ver (cierres != nullptr && cierres->isMuted (false), "repartir: la pista de versiones se crea callada");
            if (cierres != nullptr) igual (clipsDe (*cierres, 0, 140), "0.00@17.90 2.75@21.90 5.43@24.07", "repartir: los cierres, en su pista y en orden");
            igual (clipsDe (*loc, 140, 155), "150.75@11.90 152.65@13.80", "repartir: la de 15, sin referencia, acaba con la pieza");
            ver (r.problems.isEmpty() && entero->isMuted(), "repartir: el original, en Mute");
            {
                std::set<juce::String> lineas;
                int mudos = 0;
                for (auto* c : loc->getClips()) { mudos += c->isMuted() ? 1 : 0; if (auto* p = ClipGain::find (*c)) lineas.insert (p->itemID.toString()); }
                ver (mudos == 0, "repartir: suenan aunque el original estuviera en Mute");
                ver ((int) lineas.size() == loc->getClips().size(), "repartir: cada trozo con su propia linea de ganancia", juce::String ((int) lineas.size()) + " de " + juce::String (loc->getClips().size()));
            }
            const auto& filas = panel.getRows();
            ver (std::count_if (filas.begin(), filas.end(), [] (auto& f) { return f.to == VoiceSplit::To::nowhere; }) == 2, "repartir: la otra toma y lo que no es del guion no se usan");
            e.getUndoManager().undo();
            ver (loc->getClips().isEmpty() && Versions::track (e) == nullptr, "repartir: un solo deshacer");
            panel.setLookAndFeel (nullptr);
        }
        studio.closeSession();
    }
    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    return fallos;
}

//==============================================================================
int medirVersiones (const juce::File& original, const juce::File& guion, const juce::File& voz)
{
    const char* app = "TxSound Studio Pruebas Medir";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-medir-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        if (const auto r = studio.openSession (original); r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return 1; }
        auto& e = *studio.getEdit();
        ScriptPlan::Plan plan;
        ScriptPlanUi::read (guion, "General", plan);
        if (juce::SystemStats::getEnvironmentVariable ("TXS_DETALLE", {}).isNotEmpty())
        {
            std::printf ("versiones %d\n", plan.versions);
            for (auto& l : plan.lines) std::printf ("   %d s V%d %s %s: %s\n", l.seconds, l.version, ScriptPlan::nameOf (l.use).toRawUTF8(), l.sure ? "" : "?", l.text.toRawUTF8());
            for (auto& [v, n] : plan.names) std::printf ("   nombre %d: %s\n", v, n.toRawUTF8());
        }
        const auto piezas = Versions::pieces (e);
        int bien = 0;
        for (auto& p : piezas) bien += plan.names[p.version] == p.name ? 1 : 0;
        std::printf ("nombres: %d de %d iguales\n", bien, (int) piezas.size());
        ScriptPlanUi::store (e, plan);

        // Lo que hay en cada version, antes de borrarlo
        struct Clip { double start, offset, length; };
        auto deEn = [] (te::AudioTrack& t, const Versions::Piece& p) { std::vector<Clip> r; for (auto* c : t.getClips()) if (const auto q = c->getPosition(); q.getStart().inSeconds() > p.start - 0.01 && q.getStart().inSeconds() < p.end) r.push_back ({ q.getStart().inSeconds() - p.start, q.getOffset().inSeconds(), q.getLength().inSeconds() }); std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.start < b.start; }); return r; };
        auto* cierres = Versions::track (e);
        std::map<std::pair<int, juce::uint64>, std::vector<Clip>> antes;
        for (int i = 0; i < (int) piezas.size(); ++i) for (auto* t : te::getAudioTracks (e)) if (t != cierres) antes[{ i, t->itemID.getRawID() }] = deEn (*t, piezas[(size_t) i]);
        for (auto& p : piezas)
            if (p.version > 1)
                for (auto* t : te::getAudioTracks (e))
                    if (t != cierres) for (int k = t->getClips().size(); --k >= 0;) if (auto* c = t->getClips()[k]; c->getPosition().getStart().inSeconds() > p.start - 0.01 && c->getPosition().getStart().inSeconds() < p.end) c->removeFromParent();
        for (auto& p : piezas) if (p.version > 1) for (auto& v : Video::clips (e)) if (v.start() > p.start - 0.01 && v.start() < p.end) Video::remove (e, v);
        for (auto& p : piezas) if (p.version > 1) for (auto& t : Texts::items (e)) if (t.start() > p.start - 0.01 && t.start() < p.end) Texts::remove (e, t);

        // Con la transcripcion de verdad
        PieceCopy::Heard oido;
        oido.phrases = plan.phrases();
        bool listo = false;
        Transcriber tr;
        tr.onFinish = [&] (juce::Result r, std::vector<Transcriber::Done> d) { listo = true; if (r.failed()) std::printf ("transcripcion: %s\n", r.getErrorMessage().toRawUTF8()); for (auto& x : d) for (auto& w : x.words) oido.said[x.source.clip.getRawID()] << " " << w.text; };
        juce::Array<Transcriber::Source> fuentes;
        for (auto id : PieceCopy::toHear (e)) fuentes.add ({ {}, "c", {}, id });
        const auto t0 = juce::Time::getMillisecondCounter();
        if (const auto r = tr.start (e, Transcriber::Tools::find (studio.getEngine()), fuentes, "es", plan.textOf (ScriptPlan::Use::narration).joinIntoString (" ").substring (0, 400)); r.wasOk()) hasta ([&] { return listo; }, 240000);
        std::printf ("escuchados %d clips en %.1f s\n", fuentes.size(), (juce::Time::getMillisecondCounter() - t0) / 1000.0);
        const auto r = PieceCopy::mountVersions (e, oido);
        std::printf ("montadas %d, con su cierre %d, por orden %d, avisos %d, problemas %d\n", r.copied, r.swapped, r.byOrder ? 1 : 0, r.notes.size(), r.problems.size());
        std::printf ("ya tenian algo: %d\n", r.skipped.size());
        for (auto& n : r.notes) std::printf ("   aviso: %s\n", n.toRawUTF8());
        int clips = 0, sitio = 0, mismo = 0, distintos = 0;
        double peor = 0.0;
        for (int i = 0; i < (int) piezas.size(); ++i)
        {
            if (piezas[(size_t) i].version == 1) continue;
            for (auto* t : te::getAudioTracks (e))
            {
                if (t == cierres) continue;
                const auto& a = antes[{ i, t->itemID.getRawID() }];
                const auto b = deEn (*t, piezas[(size_t) i]);
                if (a.size() != b.size()) { ++distintos; std::printf ("   pieza %d: %d clips y habia %d\n", i, (int) b.size(), (int) a.size()); continue; }
                for (size_t k = 0; k < a.size(); ++k)
                {
                    ++clips;
                    const double d = std::abs (a[k].start - b[k].start);
                    sitio += d < 0.002 ? 1 : 0;
                    mismo += std::abs (a[k].offset - b[k].offset) < 0.05 ? 1 : 0;
                    if (d >= 0.002 && std::abs (a[k].offset - b[k].offset) < 0.05) { peor = juce::jmax (peor, d); std::printf ("   pieza %d: movido %.3f s\n", i, a[k].start - b[k].start); }
                }
            }
        }
        std::printf ("clips comparados %d; el mismo audio %d; en el mismo sitio %d; el mas movido %.3f s; pistas con otro numero %d\n", clips, mismo, sitio, peor, distintos);

        // Repartir la locucion entera, comparado con donde la ha dejado
        if (voz.existsAsFile())
        {
            const auto profile = WorkProfile::load ("General");
            te::AudioTrack* loc = nullptr;
            for (auto* t : te::getAudioTracks (e)) if (loc == nullptr && Identify::roleOfTrack (t->getName(), profile) == Identify::Role::narration && t != cierres) loc = t;
            std::map<int, std::vector<Clip>> debe;
            for (auto& p : piezas) if (p.version == 1) debe[p.seconds] = deEn (*loc, p);
            std::vector<double> debeCierres;
            for (auto& c : Versions::closings (e, piezas[0].seconds)) debeCierres.push_back (te::findClipForID (e, c.clips[0])->getPosition().getOffset().inSeconds());
            for (auto* t : { loc, cierres }) for (int k = t->getClips().size(); --k >= 0;) t->getClips()[k]->removeFromParent();
            auto* nueva = TrackHelpers::addAudioTrack (e, false, "Grabacion");
            double largo = 0.0;
            { juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> l (fm.createReaderFor (voz)); if (l != nullptr) largo = (double) l->lengthInSamples / l->sampleRate; }
            pon (*nueva, voz, 400.0, largo, 0.0);
            std::vector<VoiceSplit::Place> sitios;
            for (auto& p : piezas) if (p.version == 1) sitios.push_back ({ p.seconds, p.start, p.end, {} });
            VoiceSplitPanel panel (ctx, *dynamic_cast<te::AudioClipBase*> (nueva->getClips()[0]), plan, sitios);
            const auto t1 = juce::Time::getMillisecondCounter();
            panel.start();
            hasta ([&] { return ! panel.getRows().empty(); }, 240000);
            std::printf ("reparto en %.1f s: %d trozos, %d filas\n", (juce::Time::getMillisecondCounter() - t1) / 1000.0, (int) panel.getParts().size(), (int) panel.getRows().size());
            if (juce::SystemStats::getEnvironmentVariable ("TXS_DETALLE", {}).isNotEmpty())
            {
                for (auto& s : panel.getPlaces()) { std::printf ("   referencia de %d:", s.seconds); for (auto& x : s.reference) std::printf (" %.2f-%.2f", x.start - s.start, x.end - s.start); std::printf ("\n"); }
                for (auto& x : panel.getWords()) std::printf (" %.2f-%.2f:%s(%s)", x.start, x.end, x.text.toRawUTF8(), Versions::wordsOf (x.text).joinIntoString ("|").toRawUTF8());
                for (auto& x : panel.getParts()) std::printf ("   trozo %.2f-%.2f: %s\n", x.start, x.end, x.heard.toRawUTF8());
                for (auto& f : panel.getRows()) std::printf ("   fila %d, %d s, V%d, en %.2f, %s %s\n", (int) f.to, f.seconds, f.version, f.at, f.sure ? "" : "?", f.why.toRawUTF8());
            }
            panel.place();
            for (auto& p : piezas)
            {
                if (p.version != 1) continue;
                const auto hay = deEn (*loc, p);
                for (auto& d : debe[p.seconds])
                {
                    double mejor = 1.0e9, desvio = 0.0;
                    for (auto& h : hay) if (std::abs (h.offset - d.offset) < mejor) { mejor = std::abs (h.offset - d.offset); desvio = (h.start - h.offset) - (d.start - d.offset); }
                    std::printf ("   %d: trozo a %.2f s de su principio; colocado a %+.2f s\n", p.seconds, mejor, desvio);
                }
                std::printf ("   %d: puestos %d, hay que poner %d\n", p.seconds, (int) hay.size(), (int) debe[p.seconds].size());
            }
            const auto c = Versions::closings (e, piezas[0].seconds);
            int buenos = 0;
            for (size_t k = 0; k < juce::jmin (c.size(), debeCierres.size()); ++k) buenos += std::abs (te::findClipForID (e, c[k].clips[0])->getPosition().getOffset().inSeconds() - debeCierres[k]) < 0.3 ? 1 : 0;
            std::printf ("cierres: %d de %d en su orden\n", buenos, (int) debeCierres.size());
        }
        studio.closeSession();
    }
    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    return 0;
}

//==============================================================================
/** Lo que propone Studio para cada clip, frente a la pista en la que esta ahora. Solo las primeras piezas y lo que vino en un AAF. */
int medirQueEs (const juce::File& sesion, const juce::File& guion)
{
    const char* app = "TxSound Studio Pruebas Medir2";
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        if (const auto r = studio.openSession (sesion); r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return 1; }
        auto& e = *studio.getEdit();
        ScriptPlan::Plan plan;
        ScriptPlanUi::read (guion, "General", plan);
        const auto perfil = WorkProfile::load ("General");
        std::set<juce::uint64> cuales;
        std::map<juce::uint64, Identify::Role> verdad, antes;
        for (auto& p : Versions::pieces (e))
            if (p.version == 1)
                for (auto* t : te::getAudioTracks (e))
                    for (auto* c : t->getClips())
                        if (const double s = c->getPosition().getStart().inSeconds(); s > p.start - 0.01 && s < p.end && (c->state[Aaf::sortedAsId].toString().isNotEmpty() || t->getName() == "MUS"))
                        {
                            const auto id = c->itemID.getRawID();
                            cuales.insert (id);
                            verdad[id] = Identify::roleOfTrack (t->getName(), perfil);
                            antes[id] = Identify::roleOfTrack (c->state[Aaf::sortedToId].toString (), perfil);
                            if (t->getName() == "MUS") antes[id] = Identify::Role::music;
                        }
        Identify::Listener l;
        bool listo = false;
        std::vector<Identify::Entry> todo;
        l.onFinish = [&] (juce::Result r, std::vector<Identify::Entry> x) { listo = true; todo = std::move (x); if (r.failed()) std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); };
        if (const auto r = l.start (e, Transcriber::Tools::find (studio.getEngine()), plan, perfil, {}, cuales); r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return 1; }
        hasta ([&] { return listo; }, 240000);
        std::vector<Identify::Heard> oido;
        for (auto& x : todo) { x.heard.movedByHand = false; x.heard.before = antes[x.clip.getRawID()]; oido.push_back (x.heard); }
        const auto d = Identify::decide (oido, plan);
        int bien = 0;
        for (size_t i = 0; i < oido.size(); ++i)
        {
            const auto v = verdad[todo[i].clip.getRawID()];
            const auto& h = oido[i];
            bien += v == d[i].role ? 1 : 0;
            std::printf ("%s %6.2f-%6.2f archivo %.0f s, suena %d, voz %d, idioma %s, palabras %d, pista [%s] | es %s, dice %s (%s) antes %s | %s\n", v == d[i].role ? "bien " : "MAL  ", h.start, h.end, h.fileSeconds, (int) h.kind, h.voice ? 1 : 0, h.language.toRawUTF8(),
                         (int) h.words.size(), h.lane.fromFirstOccurrenceOf ("\t", false, false).toRawUTF8(), Identify::nameOf (v).toRawUTF8(), Identify::nameOf (d[i].role).toRawUTF8(), Identify::nameOf (d[i].trust).toRawUTF8(), Identify::nameOf (h.before).toRawUTF8(), d[i].why.toRawUTF8());
        }
        std::printf ("que es: %d de %d\n", bien, (int) oido.size());
        studio.closeSession();
    }
    return 0;
}
