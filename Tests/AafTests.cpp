// Pruebas de importar AAF (S4): con los AAF de ejemplo de LibAAF y lo que su autor dice que hay en cada uno.
#include "Tarjeta.h"
#include "engine/AafSort.h"
#include "engine/ClipFormat.h"
#include "engine/ClipGain.h"
#include "engine/Markers.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"

using namespace txs;

namespace
{
struct Esperado { double start = 0, len = 0, offset = 0, in = 0, out = 0; float gain = 0; bool mute = false; int puntos = 0, canales = 1; bool tc = false; };     // tc: en cuadros desde el principio, no en muestras

double numero (const juce::String& linea, const char* campo)
{
    const auto t = linea.fromFirstOccurrenceOf (campo, false, false).trimStart();
    return t.getDoubleValue();
}

/** "01:00:10;00" en cuadros. Sin contar los que se salta el drop: en los ejemplos no hay ninguno por medio. */
double cuadros (const juce::String& linea, const char* campo, int fps)
{
    const auto t = juce::StringArray::fromTokens (linea.fromFirstOccurrenceOf (campo, false, false).trimStart().upToFirstOccurrenceOf (" ", false, false), ":;", {});
    return t.size() == 4 ? ((t[0].getIntValue() * 60.0 + t[1].getIntValue()) * 60.0 + t[2].getIntValue()) * fps + t[3].getIntValue() : 0.0;
}

double entreParentesis (const juce::String& linea, const char* campo)
{
    return linea.contains (campo) ? linea.fromFirstOccurrenceOf (campo, false, false).fromFirstOccurrenceOf ("(", false, false).getDoubleValue() : 0.0;
}

/** Lo que dice el .expected de LibAAF: pistas con sus clips (en muestras), y si estan en mute o solo. */
std::vector<std::vector<Esperado>> leerEsperado (const juce::File& f, double& frecuencia)
{
    std::vector<std::vector<Esperado>> pistas;
    double fundido = 0.0, principio = 0.0, final = 0.0;
    int fps = 25;
    bool puntosDeClip = false;      // los de volumen y panorama de la pista van aparte

    for (auto linea : juce::StringArray::fromLines (f.loadFileAsString()))
    {
        if (linea.contains (" Automation "))                    puntosDeClip = linea.contains ("Clip Volume Automation");

        if (linea.contains ("TC FPS"))                          fps = (int) numero (linea, ":");
        else if (linea.startsWith (" Composition End (EU)"))
        {
            const auto por = juce::StringArray::fromTokens (linea.fromFirstOccurrenceOf ("EditRate:", false, false).trim(), "/)", {});
            final = numero (linea, ": ") * juce::jmax (1.0, por[1].getDoubleValue()) / juce::jmax (1.0, por[0].getDoubleValue());
        }
        else if (linea.startsWith (" Composition End (samples)") && final > 0.0)
        {
            const double cuenta = numero (linea, ": ") / final;          // las muestras del archivo, a esta frecuencia
            for (double sr : { 16000.0, 22050.0, 32000.0, 44100.0, 48000.0, 88200.0, 96000.0 })
                if (std::abs (cuenta / sr - 1.0) < 0.001) frecuencia = sr;
        }
        else if (linea.startsWith (" Composition Start  "))     principio = cuadros (linea, ": ", fps);
        else if (linea.contains ("AudioTrack["))
        {
            pistas.emplace_back();
            fundido = 0.0;
        }
        else if (! pistas.empty() && linea.contains ("X-FADE:"))
        {
            fundido = numero (linea, "Length:");
            if (! pistas.back().empty()) pistas.back().back().out = fundido;
        }
        else if (! pistas.empty() && linea.contains ("Clip (") && linea.contains ("Start:"))
        {
            Esperado e;
            e.start = numero (linea, "Start:");
            e.len = numero (linea, "Len:");
            e.offset = numero (linea, "SourceOffset:");
            e.canales = (int) numero (linea, "Channels:");
            e.tc = linea.fromFirstOccurrenceOf ("Start:", false, false).upToFirstOccurrenceOf ("Len:", false, false).containsChar (':');
            if (e.tc)
            {
                e.start = cuadros (linea, "Start:", fps) - principio;
                e.len = cuadros (linea, "Len:", fps);
                e.offset = cuadros (linea, "SourceOffset:", fps);
            }
            e.gain = linea.contains ("Gain:") ? (float) numero (linea, "Gain:") : 0.0f;
            e.mute = linea.contains ("Mute: MUTE");
            e.in = linea.contains ("FadeIn:") ? entreParentesis (linea, "FadeIn:") : fundido;
            e.out = entreParentesis (linea, "FadeOut:");
            fundido = 0.0;
            pistas.back().push_back (e);
        }
        else if (! pistas.empty() && ! pistas.back().empty() && puntosDeClip && linea.contains ("_time:"))
        {
            ++pistas.back().back().puntos;
        }
    }

    return pistas;
}

/** Vacio si coincide; si no, lo primero que no. */
juce::String comparar (const Aaf::Document& d, const std::vector<std::vector<Esperado>>& pistas, double frecuencia)
{
    if (d.tracks.size() != pistas.size())
        return "pistas " + juce::String ((int) d.tracks.size()) + "/" + juce::String ((int) pistas.size());

    const auto& r = d.rate;
    const double principio = d.rateSupported ? tc::frameToSeconds (*tc::parse (d.startTc.toStdString(), r), r) : -1.0;
    juce::String motivo;

    // En la que esta escrito el .expected. Si no la dice, la que LibAAF usa entonces
    for (double sr : frecuencia > 0.0 ? std::vector<double> { frecuencia } : std::vector<double> { 48000.0, 44100.0 })
    {
        motivo = {};
        const double cero = principio >= 0.0 ? principio * sr : (d.tracks.empty() || pistas[0].empty() || d.tracks[0].clips.empty() ? 0.0 : pistas[0][0].start - d.tracks[0].clips[0].start * sr);

        for (size_t t = 0; t < pistas.size() && motivo.isEmpty(); ++t)
        {
            if (d.tracks[t].clips.size() != pistas[t].size())
                return "clips de la pista " + juce::String ((int) t + 1);

            for (size_t c = 0; c < pistas[t].size() && motivo.isEmpty(); ++c)
            {
                const auto& e = pistas[t][c];
                const auto& k = d.tracks[t].clips[c];
                const auto donde = " (pista " + juce::String ((int) t + 1) + ", clip " + juce::String ((int) c + 1) + ")";
                auto lejos = [sr] (double segundos, double muestras) { return std::abs (segundos * sr - muestras) > 2.5; };

                if (e.tc)
                {
                    if (std::abs (k.start * d.fps - e.start) > 0.51 || std::abs (k.length * d.fps - e.len) > 0.51 || std::abs (k.offset * d.fps - e.offset) > 0.51)
                        motivo = "cuadros " + juce::String (k.start * d.fps) + "/" + juce::String (e.start) + " " + juce::String (k.length * d.fps) + "/" + juce::String (e.len) + donde;
                }
                else if (std::abs (cero + k.start * sr - e.start) > 12.0)            // LibAAF redondea en float: a 10 h son unas muestras
                    motivo = "inicio " + juce::String (cero + k.start * sr, 1) + "/" + juce::String (e.start) + donde;
                else if (lejos (k.length, e.len))                               motivo = "duracion " + juce::String (k.length * sr) + "/" + juce::String (e.len) + donde;
                else if (lejos (k.offset, e.offset))                            motivo = "desfase" + donde;
                else if (lejos (k.fadeIn, e.in) || lejos (k.fadeOut, e.out))    motivo = "fundidos " + juce::String (k.fadeIn * sr) + "/" + juce::String (e.in) + " " + juce::String (k.fadeOut * sr) + "/" + juce::String (e.out) + donde;
                else if (std::abs (k.gainDb - e.gain) > 0.06f)                  motivo = "ganancia " + juce::String (k.gainDb) + "/" + juce::String (e.gain) + donde;
                else if (k.muted != e.mute)                                     motivo = "mute" + donde;
                else if ((int) k.automation.size() != e.puntos)                 motivo = "puntos " + juce::String ((int) k.automation.size()) + "/" + juce::String (e.puntos) + donde;
            }
        }

        if (motivo.isEmpty())
            break;
    }

    return motivo;
}

te::AudioTrack* pista (te::Edit& e, const juce::String& nombre)
{
    for (auto t : te::getAudioTracks (e))
        if (t->getName() == nombre) return t;
    return nullptr;
}

te::WaveAudioClip* clipDe (te::AudioTrack* t, int n)
{
    return t != nullptr && n < t->getClips().size() ? dynamic_cast<te::WaveAudioClip*> (t->getClips()[n]) : nullptr;
}

const auto siempre = [] (double, const juce::String&) { return true; };
}

/** Reparto automatico (0.47): a que pista va cada clip, con que se junta, y lo que se aprende. */
void pruebasReparto()
{
    te::Engine engine ("TxSound Studio Pruebas Reparto", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile (juce::String::fromUTF8 ("txstudio-reparto-ñ"), {});
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };

    // --- Nombres
    {
        ver (WorkProfile::wordsOf (u ("LOC_Réf-02b.WAV")).joinIntoString ("|") == "loc|ref|b", "reparto: palabras de un nombre", WorkProfile::wordsOf (u ("LOC_Réf-02b.WAV")).joinIntoString ("|"));
        ver (WorkProfile::names().size() == 1 && WorkProfile::names()[0] == "General", "reparto: de entrada solo esta el perfil General");

        // Un perfil es solo una carpeta de cada equipo: sin ella no queda rastro, ni aunque una sesion o los ajustes lo recuerden
        {
            juce::String problema;
            const auto ausente = WorkProfile::load ("De otro equipo", &problema);
            ver (ausente.name == "General" && problema.contains ("De otro equipo") && ! WorkProfile::root().exists(), "reparto: un perfil que no esta en este equipo no existe, y no se crea", problema);
            const auto carpeta = WorkProfile::root().getChildFile ("Privado");
            carpeta.createDirectory();
            const bool sale = WorkProfile::names().contains ("Privado");
            WorkProfile::root().deleteRecursively();
            ver (sale && WorkProfile::names().size() == 1, "reparto: sale por su carpeta, y sin ella desaparece", WorkProfile::names().joinIntoString (", "));
        }
        auto p = WorkProfile::load ({});
        struct Caso { const char *clip, *pista, *va; AudioKind suena; };
        using K = AudioKind;
        for (auto& c : { Caso { "LOC_promo_01.wav", "A1", "Locución", K::voice }, Caso { "Loc ref v2.wav", "A1", "Loc referencia", K::voice }, Caso { "TOT_prueba 3", "A2", "Totales", K::voice },
                         Caso { "whoosh 12.wav", "A3", "Efectos", K::music }, Caso { "MUS_tema.wav", "A4", "Música", K::music }, Caso { "C0012.wav", "Entrevistas", "Totales", K::voice },
                         Caso { "xk3345.wav", "A5", "Música", K::music }, Caso { "xk3345.wav", "A5", "Efectos", K::effect }, Caso { "xk3345.wav", "A5", "Locución", K::voice }, Caso { "xk3345.wav", "A5", "", K::unknown } })
            ver (p.trackFor (u (c.clip), u (c.pista), c.suena) == u (c.va), "reparto: a que pista va", u (c.clip) + " / " + u (c.pista) + " -> " + p.trackFor (u (c.clip), u (c.pista), c.suena));

        // Aprender
        ver (! p.learn ("Audio 3.wav", u ("Música")) && ! p.learn ("0012.wav", u ("Música")), "reparto: de un nombre que no dice nada no se aprende");
        ver (p.learn ("LOC cierre 1.wav", "Totales") && p.trackFor ("loc_cierre_7.wav", "A1", K::voice) == "Totales" && p.trackFor (u ("LOC promo.wav"), "A1", K::voice) == u ("Locución"), "reparto: una correccion manda sobre la regla, solo en ese nombre");
        p.learn ("Pepa cocina.wav", "Totales");
        ver (p.trackFor ("Pepa jardin.wav", "A1", K::voice) == u ("Locución"), "reparto: con una sola correccion no se generaliza");
        p.learn (u ("Pepa salón.wav"), "Totales");
        ver (p.trackFor ("Pepa jardin.wav", "A1", K::voice) == "Totales", "reparto: con dos iguales, si");
        ver (p.saveLearned().wasOk() && WorkProfile::load ({}).learned == p.learned, "reparto: lo aprendido se guarda y se lee");
        p.folder.getChildFile ("aprendido.json").deleteFile();

        // Un perfil propio
        WorkProfile mio;
        mio.name = "Mi trabajo";
        mio.folder = WorkProfile::root().getChildFile (mio.name);
        mio.destinations = { { "VOCES A", K::voice, { "a*" }, 0xff112233 }, { "FONDOS", K::music, { "fondo" }, 0 }, { "RUIDOS", K::effect, {}, 0 } };
        juce::String problema;
        ver (mio.save().wasOk() && WorkProfile::names().contains ("Mi trabajo"), "reparto: un perfil propio sale en la lista");
        const auto leido = WorkProfile::load ("Mi trabajo", &problema);
        ver (problema.isEmpty() && leido.destinations.size() == 3 && leido.destinations[0].kind == K::voice && leido.destinations[0].colour == 0xff112233 && leido.trackFor ("fondo 3", "x", K::voice) == "FONDOS" && leido.trackFor ("x9", "x", K::effect) == "RUIDOS", "reparto: y se usa entero");
        mio.folder.getChildFile ("perfil.json").replaceWithText ("{ esto no vale");
        ver (WorkProfile::load ("Mi trabajo", &problema).name == "General" && problema.contains ("Mi trabajo"), "reparto: si el archivo esta mal, lo dice y usa el General", problema);
        mio.save();
    }

    // --- En la sesion
    {
        auto e = te::createEmptyEdit (engine, dir.getChildFile ("Reparto.txstudio"));
        for (auto t : te::getAudioTracks (*e)) e->deleteTrack (t);
        const auto mono = escribir (dir.getChildFile ("mono.wav"), 60.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });

        // Una pista de la sesion que ya tiene algo entre 0 y 5 s, y otra con sitio
        auto locutor = TrackHelpers::addAudioTrack (*e, false, u ("Locución"));
        locutor->insertWaveClip ("de antes", mono, { { te::TimePosition(), te::TimePosition::fromSeconds (5.0) }, {} }, false);
        auto musica = TrackHelpers::addAudioTrack (*e, true, u ("Música"));
        musica->insertWaveClip ("lejos", mono, { { te::TimePosition::fromSeconds (100.0), te::TimePosition::fromSeconds (110.0) }, {} }, false);
        const int pasos = e->getUndoManager().getNumActionsInCurrentTransaction();
        juce::ignoreUnused (pasos);
        const auto antes = e->state.createCopy();

        Aaf::Document d;
        d.name = "Prueba";
        d.startTc = "00:00:00:00";
        d.sources.resize (1);
        d.sources[0].name = "mono.wav";
        d.sources[0].file = mono;
        auto clip = [] (const char* n, double a, double dur) { Aaf::Clip c; c.name = juce::String::fromUTF8 (n); c.start = a; c.length = dur; c.audio = { { 0, 1 } }; return c; };
        // Escalonados: en el AAF, uno en cada pista
        d.tracks.resize (4);
        d.tracks[0].name = "A1"; d.tracks[0].gainDb = -6.0f; d.tracks[0].pan = -0.5f; d.tracks[0].clips = { clip ("LOC 1", 1.0, 3.0), clip ("Musica A", 10.0, 10.0) };
        d.tracks[1].name = "A2"; d.tracks[1].clips = { clip ("LOC 2", 4.0, 3.0), clip ("Musica B", 20.0, 5.0) };
        d.tracks[2].name = "A3"; d.tracks[2].muted = true; d.tracks[2].clips = { clip ("LOC 3", 7.0, 2.0), clip ("Musica C", 18.0, 5.0) };
        // Un fundido cruzado que ya venia hecho: los dos van juntos
        auto x1 = clip ("fx uno", 30.0, 5.0), x2 = clip ("fx dos", 34.0, 5.0);
        x1.fadeOut = 1.0; x2.fadeIn = 1.0;
        d.tracks[3].name = "A4"; d.tracks[3].clips = { x1, x2 };

        Aaf::Prepared p;
        ver (Aaf::prepare (engine, d, dir, false, p, siempre).wasOk(), "reparto: se prepara");
        const auto oido = AafSort::listen (p, [] (double) { return true; });
        ver (oido.size() == 8, "reparto: se escuchan todos", juce::String ((int) oido.size()));
        auto r = AafSort::sort (*e, d, p, oido, WorkProfile::load ({}), {});
        ver (r->document.tracks.size() == 4 && r->document.numClips() == 8, "reparto: cuatro pistas, y no se pierde ningun clip", AafSort::describe (*r));
        Aaf::apply (*e, r->document, r->prepared, r->where);

        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (*e)) if (t->getName() == u (n)) return t; return (te::AudioTrack*) nullptr; };
        auto cuantos = [&] (const char* n) { auto t = pista (n); return t != nullptr ? t->getClips().size() : -1; };
        ver (cuantos ("Locución") == 1 && cuantos ("Locución 2") == 3, "reparto: si la pista esta ocupada, va a otra y no borra nada", juce::String (cuantos ("Locución")) + " " + juce::String (cuantos ("Locución 2")));
        ver (cuantos ("Música") == 3 && cuantos ("Música 2") == 1, "reparto: si hay sitio, a la que ya existe; el que se pisa, a otra", juce::String (cuantos ("Música")) + " " + juce::String (cuantos ("Música 2")));
        ver (cuantos ("Efectos") == 2 && te::getAudioTracks (*e).size() == 5, "reparto: un fundido cruzado no se separa", juce::String (cuantos ("Efectos")) + " " + juce::String (te::getAudioTracks (*e).size()));

        if (auto l2 = pista ("Locución 2"); l2 != nullptr && l2->getClips().size() == 3)
        {
            auto w = [&] (int n) { return dynamic_cast<te::WaveAudioClip*> (l2->getClips()[n]); };
            ver (std::abs (w (0)->getGainDB() + 6.0f) < 0.01f && std::abs (w (0)->getPan() + 0.5f) < 0.01f && w (1)->getGainDB() == 0.0f && w (2)->isMuted() && ! w (1)->isMuted(),
                 "reparto: el nivel, el panorama y el mute de su pista van con el clip", juce::String (w (0)->getGainDB(), 2) + " " + juce::String (w (0)->getPan(), 2));

            // Se aprende al guardar
            auto propio = WorkProfile::load (AafSort::profileOf (*e));
            ver (AafSort::learnFrom (*e, propio) == 0, "reparto: sin tocar nada no aprende nada");
            l2->setName (u ("Voz de Ana"));
            ver (AafSort::learnFrom (*e, propio) == 0, "reparto: cambiar de nombre la pista no es corregir");
            te::Clip::Ptr m = pista ("Música 2")->getClips().getFirst();
            m->moveTo (*pista ("Efectos"));
            ver (AafSort::learnFrom (*e, propio) == 1 && propio.trackFor ("Musica C 4.wav", "A9", AudioKind::music) == "Efectos" && propio.trackFor ("Musica A", "A9", AudioKind::music) == u ("Música"), "reparto: mover un clip a otra pista, si");
            ver (AafSort::learnFrom (*e, propio) == 0, "reparto: y solo una vez");
        }
        else ver (false, "reparto: tres locuciones");

        // Todo, de una vez
        auto otra = te::createEmptyEdit (engine, dir.getChildFile ("Deshacer.txstudio"));
        for (auto t : te::getAudioTracks (*otra)) otra->deleteTrack (t);
        TrackHelpers::addAudioTrack (*otra, false, "Mia");
        otra->getUndoManager().clearUndoHistory();
        auto r2 = AafSort::sort (*otra, d, p, oido, WorkProfile::load ({}), {});
        Aaf::apply (*otra, r2->document, r2->prepared, r2->where);
        const int con = te::getAudioTracks (*otra).size();
        otra->getUndoManager().undo();
        ver (con == 5 && te::getAudioTracks (*otra).size() == 1, "reparto: un solo deshacer lo quita todo", juce::String (con) + " -> " + juce::String (te::getAudioTracks (*otra).size()));
        otra->getUndoManager().redo();
        ver (te::getAudioTracks (*otra).size() == 5, "reparto: y rehacer lo devuelve");
    }

    // --- Los dos lados de un estereo, en dos pistas
    {
        Aaf::Document d;
        d.sources.resize (1);
        Aaf::Clip c;
        c.name = "Musica"; c.start = 1.0; c.length = 2.0;
        d.tracks.resize (3);
        c.audio = { { 0, 1 } }; d.tracks[0].pan = -1.0f; d.tracks[0].clips = { c };
        c.audio = { { 0, 2 } }; d.tracks[1].pan = 1.0f;  d.tracks[1].clips = { c };
        d.tracks[2].clips = { c };
        AafSort::joinPairs (d);
        ver (d.numClips() == 2 && d.tracks[0].clips[0].audio.size() == 2 && d.tracks[0].clips[0].centred && d.tracks[2].clips.size() == 1, "reparto: izquierda y derecha se juntan en un clip estereo; lo que va al centro, no");
    }

    // --- Como suena: lo claro
    {
        auto tipo = [&] (const juce::File& f, double dur)
        {
            juce::AudioFormatManager m;
            m.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> l (m.createReaderFor (f));
            return l != nullptr ? kindOf (listenTo (*l, 0.0, dur)) : AudioKind::unknown;
        };
        // Habla de mentira: un tono con armonicos que sube y baja, en silabas y con pausas
        double fase = 0.0;
        juce::Random aire (5);
        const auto habla = escribir (dir.getChildFile ("habla.wav"), 10.0, [&] (double t)
        {
            const double hz = 130.0 + 30.0 * std::sin (t * 2.1) + 18.0 * std::sin (t * 5.3);
            fase += hz / 48000.0;
            double s = 0.0;
            for (int k = 1; k < 14; ++k) s += std::sin (juce::MathConstants<double>::twoPi * fase * k) / k * (k > 3 && k < 9 ? 1.6 : 1.0);
            const double silaba = std::pow (std::max (0.0, std::sin (t * juce::MathConstants<double>::pi * 4.3)), 0.7);
            // Con el aire de una voz, y una vocal distinta en cada silaba
            const int vocal = (int) (t * 4.3) % 3;
            for (int k = 1; k < 14; ++k) s += std::sin (juce::MathConstants<double>::twoPi * fase * k) * (vocal == 0 ? (k < 4 ? 0.5 : 0.0) : vocal == 1 ? (k > 4 && k < 8 ? 0.6 : 0.0) : (k > 8 ? 0.4 : 0.0));
            s += (aire.nextDouble() - 0.5) * 0.8;
            return (float) (0.12 * s * silaba * (std::fmod (t, 2.6) < 2.0 ? 1.0 : 0.0));
        });
        ver (tipo (habla, 10.0) == AudioKind::voice, "suena: una voz");
        const auto acordes = escribir (dir.getChildFile ("acordes.wav"), 16.0, [] (double t)
        {
            const double base[] { 110.0, 87.3, 130.8, 98.0 };
            const double f = base[(int) (t / 2.0) % 4], golpe = std::fmod (t, 0.5);
            double s = 0.0;
            for (double k : { 1.0, 1.5, 2.0, 2.52, 3.0, 4.0 }) s += std::sin (juce::MathConstants<double>::twoPi * f * k * t) / (1.0 + k * 0.4);
            return (float) (0.1 * s + 0.3 * std::sin (juce::MathConstants<double>::twoPi * 55.0 * t) * std::exp (-golpe * 14.0));
        });
        ver (tipo (acordes, 16.0) == AudioKind::music, "suena: una musica");
        juce::Random azar (3);
        const auto rafaga = escribir (dir.getChildFile ("rafaga.wav"), 1.5, [&] (double t) { return (azar.nextFloat() - 0.5f) * (float) (t < 1.0 ? t * t : std::exp (-(t - 1.0) * 9.0)); });
        const auto ambiente = escribir (dir.getChildFile ("ambiente.wav"), 15.0, [&] (double) { return (azar.nextFloat() - 0.5f) * 0.1f; });
        const auto golpe = escribir (dir.getChildFile ("golpe.wav"), 0.8, [] (double t) { return 0.8f * (float) (std::sin (400.0 * t) * std::exp (-t * 9.0)); });
        ver (tipo (rafaga, 1.5) == AudioKind::effect && tipo (golpe, 0.8) == AudioKind::effect && tipo (ambiente, 15.0) == AudioKind::effect, "suena: una rafaga, un golpe y un ambiente son efectos");
        const auto nada = escribir (dir.getChildFile ("nada.wav"), 2.0, [] (double) { return 0.0f; });
        ver (tipo (nada, 2.0) == AudioKind::unknown, "suena: un silencio no se sabe");
    }

    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
}

/** «TxStudioEngineTests oir <carpeta>»: que cree que es cada archivo, y por que. */
int oirCarpeta (const juce::File& carpeta)
{
    juce::AudioFormatManager f;
    f.registerBasicFormats();
    for (auto& x : carpeta.findChildFiles (juce::File::findFiles, false, "*.wav"))
        if (std::unique_ptr<juce::AudioFormatReader> r { f.createReaderFor (x) })
        {
            const auto a = listenTo (*r, 0.0, r->lengthInSamples / r->sampleRate);
            const char* que[] { "?", "VOZ", "MUSICA", "EFECTO" };
            std::printf ("%-7s %-42s s %5.1f activo %.2f pausas %.2f silabas %.2f tono %.2f mueve %5.1f graves %.2f sigue %.2f ruido %.2f\n", que[(int) kindOf (a)], x.getFileName().toRawUTF8(),
                         a.seconds, a.active, a.pauses, a.syllables, a.voiced, a.glide, a.bass, a.steady, a.flat);
        }
    return 0;
}

/** Un AAF cualquiera: se lee, se importa en una sesion nueva junto a el temporal y se ensena el informe. */
int probarAaf (const juce::File& f, const juce::File& medios)
{
    te::Engine engine ("TxSound Studio Pruebas AAF", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();      // como en StudioEngine
    const juce::TemporaryFile temp;
    auto dir = temp.getFile().getSiblingFile ("txstudio-aaf").getNonexistentSibling();
    dir.createDirectory();
    Aaf::Document d;
    Aaf::Prepared p;

    if (auto r = Aaf::read (f, medios, d); r.failed())
    {
        std::printf ("No se puede leer: %s\n", r.getErrorMessage().toRawUTF8());
        return 1;
    }

    const auto r = Aaf::prepare (engine, d, dir, true, p, siempre);
    std::printf ("%s\n", Aaf::report (d, &p).toRawUTF8());

    if (r.wasOk())
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
        Aaf::apply (*edit, d, p, { 0.0, d.rateSupported, true, true });
        std::printf ("En la sesion: %d pistas\n", TrackHelpers::getAudioTracks (*edit).size());
    }

    dir.deleteRecursively();
    return r.wasOk() ? 0 : 1;
}

int pruebasAaf (const juce::File& ejemplosDeLibAAF)
{
    te::Engine engine ("TxSound Studio Pruebas AAF", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();      // como en StudioEngine
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile (juce::String::fromUTF8 ("txstudio-pruebas-aaf-ñ"), {});
    dir.createDirectory();
    const juce::File datos (juce::String (TXS_TEST_DATA) + "/aaf");

    // --- Rutas
    ver (Aaf::pathOf ("file://localhost/C%3a/Audio/voz%20uno+dos.wav") == "C:/Audio/voz uno+dos.wav" && Aaf::pathOf ("file:///C:/a.wav") == "C:/a.wav"
          && Aaf::pathOf ("file://C:/a.wav") == "C:/a.wav" && Aaf::pathOf ("file:///Volumes/Disco/a.wav") == "/Volumes/Disco/a.wav", "rutas de Windows y de Mac");
    ver (Aaf::pathOf ("file://servidor/x/a.wav") == "//servidor/x/a.wav" && Aaf::pathOf (juce::String::fromUTF8 ("file:///C:/M%C3%A9dia/a.wav")) == juce::String::fromUTF8 ("C:/Média/a.wav"), "rutas de red y con acentos");

    // --- Curvas a tramos
    {
        const std::vector<ClipGain::Point> curva { { 0.0, 0.0f }, { 1.0, -20.0f }, { 1.4, 6.0f }, { 4.0, 6.0f } };
        const auto linea = ClipGain::toPoints (Aaf::toRanges (curva, 4.0));
        float peor = 0.0f;
        for (double t = 0.0; t <= 4.0; t += 0.003) peor = juce::jmax (peor, std::abs (ClipGain::interpolate (linea, t) - Aaf::curveAt (curva, t)));
        ver (peor < 1.2f, "una curva con puntos queda igual en la linea de ganancia (menos de 1,2 dB)", juce::String (peor, 2));
        const std::vector<ClipGain::Point> valle { { 0.0, 6.0f }, { 1.0, 6.0f }, { 1.2, -40.0f }, { 1.5, 10.0f } };
        const auto tramos = Aaf::toRanges (valle, 4.0);
        ver (ClipGain::interpolate (ClipGain::toPoints (tramos), 1.2) < -37.0f && tramos.size() < 40, "un valle estrecho llega hasta abajo, con pocos puntos",
             juce::String (ClipGain::interpolate (ClipGain::toPoints (tramos), 1.2), 1) + " dB, " + juce::String ((int) tramos.size()) + " tramos");
        ver (Aaf::toRanges ({ { 0.0, 0.0f }, { 1.0, 0.0f } }, 2.0).empty(), "una curva plana a 0 dB no deja linea");
        const auto fija = Aaf::toRanges ({ { 0.5, 4.0f } }, 2.0);
        ver (fija.size() == 1 && fija[0].start < 0.0 && fija[0].end > 2.0 && std::abs (fija[0].db - 4.0f) < 0.01f, "un solo punto: todo el clip a ese nivel");
    }

    // --- Todos los ejemplos, contra lo que dice LibAAF
    int leidos = 0;
    for (auto& carpeta : { datos, ejemplosDeLibAAF.getChildFile ("aaf") })
        for (auto& f : carpeta.findChildFiles (juce::File::findFiles, false, "*.aaf"))
        {
            auto esperado = f.getSiblingFile (f.getFileName() + ".expected");
            if (! esperado.existsAsFile()) esperado = carpeta.getSiblingFile ("expected").getChildFile (f.getFileName() + ".expected");
            if (! esperado.existsAsFile()) continue;

            Aaf::Document d;
            // Con las opciones que uso su autor para escribir cada resultado (test.py)
            const auto n = f.getFileName();
            const auto r = Aaf::read (f, {}, d, n.startsWith ("PT_Fades_A") || n.contains ("multi_source") ? 1 : n.startsWith ("PT_Fades_B") || n.startsWith ("PT_lang") ? 2 : 0);
            double frecuencia = 0.0;
            const auto pistas = leerEsperado (esperado, frecuencia);
            const auto mal = r.failed() ? r.getErrorMessage() : comparar (d, pistas, frecuencia);
            if (mal.isNotEmpty() || carpeta == datos) ver (mal.isEmpty(), ("se lee igual que en LibAAF: " + f.getFileName()).toRawUTF8(), mal);
            ++leidos;
        }
    ver (leidos >= 10, "ejemplos leidos", juce::String (leidos));

    auto leer = [&] (const char* nombre) { Aaf::Document d; ver (Aaf::read (datos.getChildFile (nombre), {}, d).wasOk(), nombre); return d; };

    // --- Lo que no es un AAF
    {
        Aaf::Document d;
        auto falso = dir.getChildFile ("falso.aaf");
        falso.replaceWithText ("esto no es un AAF");
        ver (Aaf::read (falso, {}, d).failed() && Aaf::read (dir.getChildFile ("no-esta.aaf"), {}, d).failed(), "un archivo que no es AAF se rechaza");
        auto cortado = dir.getChildFile ("cortado.aaf");
        juce::MemoryBlock m;
        datos.getChildFile ("PR_Fades.aaf").loadFileAsData (m);
        cortado.replaceWithData (m.getData(), m.getSize() / 3);
        Aaf::read (cortado, {}, d);
        ver (true, "un AAF cortado por la mitad no cierra el programa");
    }

    // --- Timecode y marcadores
    {
        const auto d = leer ("MC_TC_29.97_DF.aaf");
        ver (d.startTc == "01:00:00;00" && juce::String (d.rate.id) == "2997df" && d.rateSupported, "29,97 drop: TC de inicio y frecuencia", d.startTc + " " + d.rate.id);

        auto e = te::createEmptyEdit (engine, dir.getChildFile ("tc.txstudio"));
        SessionTc::setup (*e, *tc::findRate ("25"), tc::fromFields (0, 59, 0, 0, *tc::findRate ("25")));
        ver (std::abs (d.timelineStart (*e) - 60.0) < 1.0e-9, "en una sesion a 25 que empieza en 00:59:00:00, a los 60 s", juce::String (d.timelineStart (*e), 6));

        const auto m = leer ("MC_Markers.aaf");
        ver (m.markers.size() == 3 && m.markers[0].name == "ABC" && std::abs (m.markers[0].start - 10 * 1001.0 / 30000.0) < 1.0e-6 && m.markers[0].comment.contains ("track A1"), "marcadores con nombre, comentario y sitio");
    }

    // --- Audio que va dentro del AAF
    for (auto* nombre : { "PR_WAV_Internal.aaf", "PR_AIFF_Internal.aaf" })
    {
        const auto d = leer (nombre);
        Aaf::Prepared p;
        const auto r = Aaf::prepare (engine, d, dir, true, p, siempre);
        bool bien = r.wasOk() && ! p.lanes.empty();
        int clips = 0;
        float pico = 0.0f;
        for (auto& l : p.lanes)
            for (auto& i : l.items)
            {
                te::AudioFile af (engine, i.file);
                bien = bien && ! i.missing && af.isValid() && af.getNumChannels() == (l.stereo ? 2 : 1) && af.getLength() + 0.05 >= i.clip->offset + i.clip->length && i.file.isAChildOf (dir);
                if (std::unique_ptr<juce::AudioFormatReader> lector { af.getFormat() != nullptr ? af.getFormat()->createReaderFor (i.file.createInputStream().release(), true) : nullptr })
                {
                    juce::Range<float> n[2];
                    lector->readMaxLevels (0, lector->lengthInSamples, n, juce::jmin (2, (int) lector->numChannels));
                    pico = juce::jmax (pico, n[0].getEnd());
                }
                ++clips;
            }
        ver (bien && clips > 0 && pico > 0.05f && pico < 0.9f, "el audio de dentro sale entero y suena", juce::String (clips) + " clips, pico " + juce::String (pico, 3) + " " + r.getErrorMessage() + p.warnings.joinIntoString ("; "));
    }

    // --- Audio en una carpeta al lado
    {
        const auto d = leer ("PT_WAV_External_sub_directory.aaf");
        ver (d.numMissing() == 0 && d.sources.size() > 0 && d.sources[0].file.isAChildOf (datos), "encuentra el audio en una carpeta junto al AAF");
        Aaf::Prepared p;
        const auto antes = datos.getNumberOfChildFiles (juce::File::findFiles);
        ver (Aaf::prepare (engine, d, dir, false, p, siempre).wasOk() && p.lanes[0].items[0].file.isAChildOf (datos), "sin copiar, se usa donde esta");
        ver (Aaf::prepare (engine, d, dir, true, p, siempre).wasOk() && p.lanes[0].items[0].file.isAChildOf (p.folder) && datos.getNumberOfChildFiles (juce::File::findFiles) == antes, "copiando, va a la carpeta de la sesion y el original no se toca");
        int pasos = 0;
        const auto carpetas = dir.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findDirectories);
        ver (Aaf::prepare (engine, d, dir, true, p, [&pasos] (double, const juce::String&) { return ++pasos < 2; }).failed()
              && dir.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findDirectories) == carpetas, "al cancelar no queda nada en la carpeta");
    }

    // --- 5.1: una pista mono por canal
    {
        const auto d = leer ("PT_Multichannel_5.1_multi_source.aaf");
        Aaf::Prepared p;
        const bool ok = Aaf::prepare (engine, d, dir, true, p, siempre).wasOk();
        int monos = 0;
        for (auto& l : p.lanes) monos += l.stereo ? 0 : 1;
        ver (ok && monos >= 6 && p.lanes[0].name.endsWith (".1"), "el 5.1 va en seis pistas mono", juce::String ((int) p.lanes.size()));
    }

    // --- En la sesion: Premiere con el audio de fuera sin encontrar y luego encontrado
    {
        auto d = leer ("PR_Fades.aaf");
        ver (d.product.contains ("Premiere"), "se sabe con que se hizo", d.product);
        const int faltan = d.numMissing();
        ver (faltan > 0, "avisa del audio que no encuentra", juce::String (faltan));

        // Se le da una carpeta con los dos archivos que usa
        auto medios = dir.getChildFile ("medios").getChildFile (juce::String::fromUTF8 ("sesión 1"));
        medios.createDirectory();
        escribirSeno (medios.getChildFile ("stereo-identif.wav"));
        datos.getChildFile ("1000hz-18dbs16b44.1k.wav").copyFileTo (medios.getChildFile ("1000hz-18dbs16b44.1k.wav"));
        Aaf::locate (d, medios.getParentDirectory());
        ver (d.numMissing() == 0, "y lo encuentra en la carpeta que se le diga, aunque este mas adentro");

        Aaf::Prepared p;
        ver (Aaf::prepare (engine, d, dir, true, p, siempre).wasOk() && p.warnings.isEmpty(), "preparado sin avisos", p.warnings.joinIntoString ("; "));
        ver (p.folder.getNumberOfChildFiles (juce::File::findFiles) == 2, "los dos canales del mismo estereo no se duplican", juce::String (p.folder.getNumberOfChildFiles (juce::File::findFiles)));

        auto e = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
        SessionTc::setup (*e, *tc::findRate ("25"), 0);
        e->getUndoManager().clearUndoHistory();
        const int antes = TrackHelpers::getAudioTracks (*e).size();
        Aaf::apply (*e, d, p, { 0.0, true, true, true });

        ver (juce::String (SessionTc::rate (*e).id) == "2997df" && SessionTc::startText (*e) == "00:00:00;00", "la sesion pasa a los fps y al TC de la secuencia");
        auto* a1 = pista (*e, "Audio 1");
        auto* a2 = pista (*e, "Audio 2");
        ver (a1 != nullptr && a2 != nullptr && ! TrackHelpers::isStereo (*a1) && TrackHelpers::isStereo (*a2), "pistas mono y estereo con su nombre");
        ver (a1 != nullptr && a1->getClips().size() == 7, "siete clips en la primera");

        if (auto* c = clipDe (a1, 1))
            ver (std::abs (inicioDe (c) - 150 * 1001.0 / 30000.0) < 1.0e-6 && std::abs (c->getPosition().getOffset().inSeconds() - 27 * 1001.0 / 30000.0) < 0.001, "en su sitio y con su desfase", juce::String (inicioDe (c), 5));
        if (auto* c = clipDe (a1, 2))
            ver (std::abs (c->getFadeIn().inSeconds() - 0.1001) < 0.001 && c->getFadeInType() == te::AudioFadeCurve::convex && c->getFadeOutType() == te::AudioFadeCurve::convex, "fundido de potencia constante", juce::String (c->getFadeIn().inSeconds(), 4));
        if (auto *x = clipDe (a1, 3), *y = clipDe (a1, 4); x != nullptr && y != nullptr)
        {
            const double comun = x->getPosition().getEnd().inSeconds() - inicioDe (y);
            ver (std::abs (comun - 7357.0 / 22050.0) < 0.001 && std::abs (y->getFadeIn().inSeconds() - comun) < 0.001 && std::abs (x->getFadeOut().inSeconds() - comun) < 0.001, "el fundido cruzado, con los dos clips solapados", juce::String (comun, 4));
        }

        e->getUndoManager().undo();
        ver (TrackHelpers::getAudioTracks (*e).size() == antes && juce::String (SessionTc::rate (*e).id) == "25", "un solo deshacer lo quita todo", juce::String (TrackHelpers::getAudioTracks (*e).size()));

        // En pistas que ya estan: sin tocar lo de antes ni lo de despues, ni su fader
        auto voz = TrackHelpers::addAudioTrack (*e, false, "Voz"), cama = TrackHelpers::addAudioTrack (*e, true, "Cama");
        const auto tono = escribirSeno (dir.getChildFile ("ya estaba.wav"));
        double fin = 0.0;
        for (auto& c : d.tracks[0].clips) fin = juce::jmax (fin, c.start + c.length);
        const double en = 20.0, primero = en + d.tracks[0].clips.front().start;
        te::Clip::Ptr delante = voz->insertWaveClip ("delante", tono, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) }, {} }, false);
        te::Clip::Ptr debajo = voz->insertWaveClip ("debajo", tono, { { te::TimePosition::fromSeconds (primero + 0.5), te::TimePosition::fromSeconds (primero + 1.0) }, {} }, false);
        te::Clip::Ptr detras = voz->insertWaveClip ("detras", tono, { { te::TimePosition::fromSeconds (en + fin + 1.0), te::TimePosition::fromSeconds (en + fin + 2.0) }, {} }, false);
        voz->getVolumePlugin()->setVolumeDb (-7.0f);
        e->getUndoManager().clearUndoHistory();
        const int pistas = TrackHelpers::getAudioTracks (*e).size();
        Aaf::Placement w { en, false, false, false };
        w.destinations.resize (d.tracks.size());
        w.destinations[0].track = voz->itemID;
        w.destinations[1].skip = true;
        Aaf::apply (*e, d, p, w);
        ver (TrackHelpers::getAudioTracks (*e).size() == pistas + (int) d.tracks.size() - 2 && cama->getClips().isEmpty(), "a pistas del proyecto: solo se crean las que no tienen destino", juce::String (TrackHelpers::getAudioTracks (*e).size() - pistas));
        ver (voz->getClips().size() == 2 + (int) d.tracks[0].clips.size() && voz->getClips().contains (delante.get()) && voz->getClips().contains (detras.get()) && ! voz->getClips().contains (debajo.get()),
             "a una pista del proyecto: se conserva lo de antes y lo de despues, y se sustituye lo del medio", juce::String (voz->getClips().size()));
        ver (std::abs (voz->getVolumePlugin()->getVolumeDb() + 7.0f) < 0.05f && voz->getName() == "Voz", "su fader y su nombre no cambian");
        e->getUndoManager().undo();
        ver (voz->getClips().size() == 3 && TrackHelpers::getAudioTracks (*e).size() == pistas, "y se deshace de una vez", juce::String (voz->getClips().size()));
    }

    // --- Ganancias, y lo que falta se queda en su sitio
    {
        const auto d = leer ("PR_Audio_Levels-noBTM.aaf");
        Aaf::Prepared p;
        ver (Aaf::prepare (engine, d, dir, true, p, siempre).wasOk() && ! p.warnings.isEmpty(), "con audio sin encontrar se importa igual y avisa");
        auto e = te::createEmptyEdit (engine, dir.getChildFile ("Niveles.txstudio"));
        SessionTc::setup (*e, *tc::findRate ("25"), 0);
        Aaf::apply (*e, d, p, { 10.0, false, true, true });
        auto* t = pista (*e, "Audio 1");
        auto* c2 = clipDe (t, 1);
        auto* c4 = clipDe (t, 3);
        ver (c2 != nullptr && std::abs (c2->getGainDB() - 6.0f) < 0.05f && std::abs (inicioDe (c2) - 13.0) < 1.0e-6, "ganancia del clip, y colocado donde se pide", c2 != nullptr ? juce::String (c2->getGainDB(), 2) : juce::String());

        if (c4 != nullptr)
        {
            const auto linea = ClipGain::toPoints (ClipGain::ranges (*c4));
            const double dura = c4->getPosition().getLength().inSeconds();
            ver (std::abs (ClipGain::interpolate (linea, 0.3125 * dura) - 10.7f) < 1.2f && ClipGain::interpolate (linea, 0.479167 * dura) < -30.0f, "sus puntos, en la linea de ganancia del clip",
                 juce::String (ClipGain::interpolate (linea, 0.3125 * dura), 1) + " " + juce::String (ClipGain::interpolate (linea, 0.479167 * dura), 1));
        }
    }

    // --- Panorama, mute y solo de las pistas
    {
        const auto d = leer ("PR_Audio_Pan-noBTM.aaf");
        ver (std::abs (d.tracks[0].pan + 0.5f) < 0.01f && d.tracks[1].pan == 0.0f, "panorama de la pista", juce::String (d.tracks[0].pan, 2));
        const auto m = leer ("MC_Track_Solo_Mute.aaf");
        bool mute = false, solo = false;
        for (auto& t : m.tracks) { mute = mute || t.muted; solo = solo || t.solo; }
        ver (mute && solo, "mute y solo");
    }

    // --- Video: su sitio, contando desde donde empieza el clip en la secuencia
    {
        Aaf::Document d;
        d.name = "Video";
        d.startTc = "00:00:00:00";
        auto v = dir.getChildFile ("promo.mov");
        juce::File (juce::String (TXS_TEST_DATA) + "/numerado.mov").copyFileTo (v);
        d.video = Aaf::VideoClip { "promo", "file://localhost/D:/otro/promo.mov", {}, 2.0, false, false };
        Aaf::locate (d, dir);
        auto e = te::createEmptyEdit (engine, dir.getChildFile ("Video.txstudio"));
        Aaf::apply (*e, d, {}, { 5.0, false, true, true });
        const auto cv = Video::clips (*e);
        ver (cv.size() == 1 && Video::fileOf (*e, cv[0]) == v && std::abs (cv[0].start() - 7.0) < 1.0e-9, "el video se busca igual y va a su sitio");

        auto otra = te::createEmptyEdit (engine, dir.getChildFile ("Otro TC.txstudio"));
        d.startTc = "10:00:00:00";
        Aaf::apply (*otra, d, {}, { 0.0, true, true, true, "00:59:30:00" });
        ver (SessionTc::startText (*otra) == "00:59:30:00" && std::abs (Video::clips (*otra)[0].start() - 2.0) < 1.0e-9, "la sesion empieza en el TC elegido, no en el del AAF", SessionTc::startText (*otra));
    }

    // --- AAF danados: cortados, con un sector a cero o con bytes cambiados. Se leen o se dice que no, pero nunca se cierra Studio
    {
        const auto roto = dir.getChildFile ("roto.aaf");
        juce::Random azar (20261224);
        int leidos = 0, rechazados = 0, sinTexto = 0, raros = 0, montados = 0;
        const auto ejemplos = juce::File (juce::String (TXS_TEST_DATA) + "/aaf").findChildFiles (juce::File::findFiles, false, "*.aaf");
        const auto antes = juce::Time::getMillisecondCounter();

        for (int i = 0; i < 240; ++i)
        {
            juce::MemoryBlock m;
            ejemplos[i % ejemplos.size()].loadFileAsData (m);
            const auto n = (int) m.getSize();

            switch (i % 4)
            {
                case 0:  for (int k = 1 + azar.nextInt (30); --k >= 0;) m[(size_t) azar.nextInt (n)] = (char) azar.nextInt (256); break;
                case 1:  std::memset (static_cast<char*> (m.getData()) + 512 * azar.nextInt (n / 512), 0, 512); break;
                case 2:  m.setSize ((size_t) (512 + azar.nextInt (n - 512))); break;
                default: for (int k = 1 + azar.nextInt (5); --k >= 0;)
                         {
                             const juce::uint32 malo[] { 0xffffffff, 0x7fffffff, 0xfffffffe, 1u << 20 };
                             std::memcpy (static_cast<char*> (m.getData()) + 4 * azar.nextInt (n / 4), &malo[azar.nextInt (4)], 4);
                         }
            }

            roto.replaceWithData (m.getData(), m.getSize());
            Aaf::Document d;
            const auto r = Aaf::read (roto, {}, d);

            if (r.failed())
            {
                ++rechazados;
                if (! r.getErrorMessage().contains ("roto.aaf")) ++sinTexto;
                continue;
            }

            ++leidos;
            for (auto& t : d.tracks) for (auto& c : t.clips)
                if (! std::isfinite (c.start) || ! std::isfinite (c.length) || c.length <= 0.0 || c.start < 0.0 || c.start + c.length > 100.0 * 3600.0) ++raros;

            if (i % 8 == 0 || i % 8 == 3)       // y montarlo tampoco lo cierra
            {
                Aaf::Prepared p;
                if (Aaf::prepare (engine, d, dir.getChildFile ("Rotos"), true, p, siempre).wasOk())
                {
                    auto e = te::createEmptyEdit (engine, dir.getChildFile ("Roto.txstudio"));
                    SessionTc::setup (*e, *tc::findRate ("25"), 0);
                    Aaf::apply (*e, d, p, { 0.0, true, true, true });
                    ++montados;
                }
            }
        }

        ver (leidos > 20 && rechazados > 20 && montados > 10, "240 AAF danados: ninguno cierra Studio", juce::String (leidos) + " leidos, " + juce::String (rechazados) + " rechazados, "
             + juce::String (montados) + " montados en " + juce::String (juce::Time::getMillisecondCounter() - antes) + " ms");
        ver (sinTexto == 0, "los rechazados dicen que archivo es", juce::String (sinTexto));
        ver (raros == 0, "ningun clip en un sitio imposible", juce::String (raros));
    }

    dir.deleteRecursively();
    return fallos;
}
