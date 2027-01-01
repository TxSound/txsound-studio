// «TxStudioUiTests ordenes [carpeta]» (0.74): las ordenes escritas. Que entiende lo que debe, con faltas y sin tildes; que ante la duda
// no hace nada; que ensena antes lo que va a tocar y lo deshace de una vez; y que «comprueba todo» encuentra lo puesto y no toca nada.
// Con sonidos inventados.
#include "Vigilante.h"
#include "Tarjeta.h"
#include "engine/ClipFormat.h"
#include "engine/ClipGain.h"
#include "engine/Folders.h"
#include "engine/Markers.h"
#include "engine/Orders.h"
#include "engine/PieceCopy.h"
#include "engine/SessionCheck.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/OrdersPanel.h"

using namespace txs;
using What = Orders::What;
using Who = Orders::Who;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
te::TimePosition en (double s)      { return te::TimePosition::fromSeconds (s); }
template <class F> bool hasta (F f, int ms = 30000)
{
    const auto t0 = juce::Time::getMillisecondCounter();
    while (juce::Time::getMillisecondCounter() - t0 < (juce::uint32) ms) { if (f()) return true; esperar (20); }
    return f();
}

/** Algo parecido a una voz: tono con armonicos que se mueve, cuatro silabas por segundo y pausas entre frases. */
double voz (double t, double nivel)
{
    const double frase = std::fmod (t, 2.4);
    if (frase > 1.9) return 0.0;
    const double silaba = std::pow (std::abs (std::sin (juce::MathConstants<double>::pi * 4.0 * t)), 0.7), borde = juce::jmin (1.0, frase * 20.0, (1.9 - frase) * 20.0);
    double x = 0.0;
    const double fase = 6.283185307 * (140.0 * t + 1.5 * std::sin (t * 5.0));
    for (int k = 1; k <= 20; ++k) x += std::sin (fase * k) / std::sqrt ((double) k) * (k * 140 > 400 && k * 140 < 900 ? 1.6 : 1.0);
    return x * silaba * borde * nivel * 0.16;
}

struct Caso { const char* frase; What que; Who quien; double valor; };

void entender()
{
    using namespace Orders;
    const Caso claros[] {
        { "limpia los clics de las voces", What::clicks, Who::voices, 0 },
        { "Limpia los clicks de la voz", What::clicks, Who::voices, 0 },
        { "quita los chasquidos de la locución", What::clicks, Who::voices, 0 },
        { "limpa los clis de las bozes", What::clicks, Who::unsaid, 0 },                 // «clis» y «bozes»: ver abajo
        { "elimina los ruidos de boca del locutor", What::clicks, Who::voices, 0 },
        { "nivela la voz", What::level, Who::voices, 0 },
        { "nibela la locucion", What::level, Who::voices, 0 },
        { "iguala la locución a -23 LUFS", What::level, Who::voices, -23 },
        { "iguala las voces a menos 18", What::level, Who::voices, -18 },
        { "normaliza la música a -23 LUFS", What::normalise, Who::music, -23 },
        { "normalisa la musica a 23 lufs", What::normalise, Who::music, -23 },
        { "normaliza lo elegido a -1 dB de pico", What::normalise, Who::selected, -1 },
        { "normaliza los efectos a −3,5 dB", What::normalise, Who::effects, -3.5 },
        { "normaliza todo a -20 lufs", What::normalise, Who::everything, -20 },
        { "normaliza Música 2 a -20 lufs", What::normalise, Who::track, -20 },
        { "deja la música a -20 LUFS", What::normalise, Who::music, -20 },
        { "detecta los silencios de la locución", What::silences, Who::voices, 0 },
        { "busca los silencios", What::silences, Who::unsaid, 0 },
        { "busca la pista música", What::find, Who::music, 0 },
        { "ve al marcador estreno", What::find, Who::unsaid, 0 },
        { "ajusta la música a 20 segundos", What::fitMusic, Who::music, 0 },
        { "acorta la cancion a 15 s", What::fitMusic, Who::music, 0 },
        { "monta las demás versiones", What::versions, Who::unsaid, 0 },
        { "prepara la entrega", What::deliver, Who::unsaid, 0 },
        { "PREPARA EL ZIP DE ENTREGA", What::deliver, Who::unsaid, 0 },
        { "comprueba todo", What::check, Who::everything, 0 },
        { "comprueba que todo está en niveles", What::check, Who::everything, 0 },
        { "conprueba todo antes de entregar", What::check, Who::everything, 0 },
        { "revisa la sesión", What::check, Who::unsaid, 0 } };
    const juce::StringArray pistas { u ("Locución"), u ("Música"), u ("Música 2"), "FX" };
    juce::StringArray mal;
    for (auto& c : claros)
    {
        const auto r = read (u (c.frase), pistas);
        const bool raro = juce::String (c.frase).contains ("clis");       // demasiadas faltas juntas: basta con que no haga otra cosa
        if (raro) { if (r.order && r.order->what != What::clicks) mal.add (u (c.frase)); continue; }
        if (! r.order || r.order->what != c.que || r.order->who != c.quien || (c.valor != 0 && (! r.order->value || std::abs (*r.order->value - (float) c.valor) > 0.01f)))
            mal.add (u (c.frase) + (r.order ? " -> " + juce::String ((int) r.order->what) + "/" + juce::String ((int) r.order->who) + "/" + juce::String (r.order->value.value_or (0.0f)) : juce::String (" -> no claro ")) + r.missing);
    }
    ver (mal.isEmpty(), "entender: las frases claras, con faltas y sin tildes", mal.joinIntoString (" | "));

    mal.clear();
    for (auto& e : examples()) if (const auto r = read (e.phrase, pistas); ! r.order || r.order->what != e.what) mal.add (e.phrase);
    ver (mal.isEmpty(), "entender: todas las de su propia lista", mal.joinIntoString (" | "));

    // Lo dudoso no se hace
    mal.clear();
    for (auto* s : { "hola", "", "la musica", "limpia la musica", "no quites los clics", "limpia los clics y nivela la voz", "borra la sesion", "borra todo", "borra la pista de voz", "sube la música 3 dB",
                     "baja la voz", "quita la voz de la música", "exporta", "limpia los clics de las voces y de la música", "pon la voz de un robot con eco y reverb", "haz que suene bien", "quita el eco de la voz",
                     "normaliza la voz sin tocar la música a -20 lufs", "manda el correo al cliente", "comprueba los clics", "copia la voz" })
        if (const auto r = read (u (s), pistas); r.order) mal.add (u (s) + " -> " + juce::String ((int) r.order->what));
    ver (mal.isEmpty(), "entender: lo que no esta claro, no se hace", mal.joinIntoString (" | "));

    const auto parecidas = read (u ("limpia la musica"), pistas), nada = read ("hola", pistas);
    ver (! parecidas.similar.empty() && parecidas.similar.size() <= 3 && parecidas.similar[0].what == What::clicks, "entender: ofrece dos o tres parecidas");
    ver (nada.similar.empty(), "entender: si no se parece a nada, no ofrece nada");
    ver (read (u ("normaliza la música"), pistas).missing.isNotEmpty() && read (u ("ajusta la música"), pistas).missing.isNotEmpty() && read ("busca la pista", pistas).missing.isNotEmpty(), "entender: si falta un dato, lo pregunta");
    const auto f = read (u ("ajusta la música a 20,5 segundos"), pistas), b = read ("quita los ruidos de boca de las voces", pistas);
    ver (f.order && std::abs (f.order->seconds - 20.5) < 1.0e-6 && b.order && b.order->mouth, "entender: segundos con coma y ruidos de boca");
}

void piezasSueltas()
{
    std::vector<float> n (1000, 0.1f);
    for (int i = 300; i < 400; ++i) n[(size_t) i] = 0.0f;
    for (int i = 600; i < 650; ++i) n[(size_t) i] = 0.0f;
    for (int i = 900; i < 1000; ++i) n[(size_t) i] = 0.0f;
    const auto h = SessionCheck::gaps (n, 0.8);
    ver (h.size() == 1 && std::abs (h[0].start - 3.0) < 0.02 && std::abs (h[0].end - 4.0) < 0.02, "silencios raros: solo el largo y entre sonidos; el final no cuenta");
    std::vector<float> v (200, 0.01f), m (200, 0.0005f);
    for (int i = 100; i < 140; ++i) m[(size_t) i] = 0.015f;
    const auto t = SessionCheck::masked (v, m);
    ver (t.size() == 1 && std::abs (t[0].start - 5.0) < 0.3 && std::abs (t[0].end - 7.0) < 0.3, "musica que tapa: donde sube, y solo ahi", juce::String ((int) t.size()));
    ver (SessionCheck::masked (std::vector<float> (200, 0.0f), std::vector<float> (200, 0.1f)).empty(), "musica que tapa: sin voz, nada");
}
} // namespace

int pruebasOrdenes (const juce::File& capturas)
{
    entender();
    piezasSueltas();

    const char* app = "TxSound Studio Pruebas Ordenes";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-ordenes-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        dir.getChildFile ("Sesiones").createDirectory();
        studio.setSessionsFolder (dir.getChildFile ("Sesiones"));
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        ver (studio.createSession (u ("Órdenes"), "empty").wasOk(), "ordenes: sesion");
        auto& e = *studio.getEdit();
        for (auto* t : te::getAudioTracks (e)) e.deleteTrack (t);
        auto nueva = [&] (const char* n) { return TrackHelpers::addAudioTrack (e, true, u (n)); };
        auto *loc = nueva (u ("Locución").toRawUTF8()), *mus = nueva (u ("Música").toRawUTF8()), *mus2 = nueva (u ("Música 2").toRawUTF8()), *fx = nueva ("FX");

        // Voz con clics puestos: uno cada 0,7 s
        const auto fVoz = escribir (dir.getChildFile ("voz.wav"), 12.0, [] (double t)
        {
            const double c = std::fmod (t, 0.7) - 0.35;
            const auto golpe = c >= 0.0 && c < 0.00006 ? 0.8 : 0.0;
            return (float) (voz (t, t < 6.0 ? 0.5 : 0.15) + golpe);
        });
        const auto fMus = escribir (dir.getChildFile ("musica.wav"), 30.0, [] (double t) { return (float) ((0.10 * std::sin (6.283185307 * 220.0 * t) + 0.08 * std::sin (6.283185307 * 1100.0 * t) + 0.05 * std::sin (6.283185307 * 2200.0 * t)) * juce::jmin (1.0, t * 50.0)); });
        const auto fRoto = escribir (dir.getChildFile ("roto.wav"), 3.0, [] (double t) { return (float) juce::jlimit (-1.0, 1.0, 1.6 * std::sin (6.283185307 * 200.0 * t)); });
        auto pon = [&] (te::AudioTrack* t, const juce::File& f, double at, double z, double off = 0.0) { return t->insertWaveClip (f.getFileNameWithoutExtension(), f, { { en (at), en (z) }, te::TimeDuration::fromSeconds (off) }, false); };
        auto cVoz = pon (loc, fVoz, 0.0, 12.0);
        auto cMus = pon (mus, fMus, 0.0, 10.0);
        auto cMus2 = pon (mus2, fMus, 20.0, 30.0);
        esperar (500);
        e.getUndoManager().clearUndoHistory();
        esperar (500);
        std::printf ("      deshacer tras esperar: %s\n", e.getUndoManager().getUndoDescriptions().joinIntoString (", ").toRawUTF8());

        auto pedir = [&] (const char* frase)
        {
            if (OrdersPanel::active() == nullptr) commands.invokeDirectly (Cmd::orders, false);
            auto* p = OrdersPanel::active();
            p->ask (u (frase));
            hasta ([&] { return OrdersPanel::active() == nullptr || ! OrdersPanel::active()->isBusy(); }, 120000);
            return OrdersPanel::active() != nullptr ? OrdersPanel::active()->getLines().joinIntoString ("\n") : juce::String();
        };
        auto aceptar = [&]
        {
            OrdersPanel::active()->confirm (true);
            esperar (50);
            hasta ([&] { return ! OrdersPanel::active()->isBusy() && ! OrdersPanel::active()->isWaitingForYes(); }, 120000);
            esperar (100);
            return OrdersPanel::active()->getLines().joinIntoString ("\n");
        };
        auto estado = [&]
        {
            e.flushState();
            auto s = e.state.createCopy();
            s.removeProperty (te::IDs::lastSignificantChange, nullptr);        // la hora del ultimo cambio, que Tracktion apunta con retraso
            return s;
        };
        auto foto = [&] (const char* n)
        {
            if (capturas == juce::File() || OrdersPanel::active() == nullptr) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (OrdersPanel::active()->createComponentSnapshot (OrdersPanel::active()->getLocalBounds()), s);
        };

        // --- Clics
        const auto antes = cVoz->getOriginalFile();
        juce::MemoryBlock intacto, luego;
        antes.loadFileAsData (intacto);
        auto dice = pedir ("limpia los clics de las voces");
        ver (OrdersPanel::active()->isWaitingForYes() && dice.contains (u ("Qué va a tocar")) && dice.contains (u ("«Locución» (1 clip)")) && dice.contains (u ("De-click")), "clics: ensena antes que toca y como se hace a mano", dice);
        ver (cVoz->getOriginalFile() == antes && ! e.getUndoManager().canUndo(), "clics: sin el si, no cambia nada");
        foto ("ordenes-clics.png");
        OrdersPanel::active()->confirm (false);
        ver (! OrdersPanel::active()->isWaitingForYes() && cVoz->getOriginalFile() == antes, "clics: con No, tampoco");
        pedir ("limpia los clics de las voces");
        dice = aceptar();
        const auto reparado = ClipFormat::ownFile (*cVoz);
        ver (dice.startsWith ("Hecho") && ClipRepair::originalOf (*cVoz).existsAsFile() && cVoz->getOriginalFile() != antes, "clics: con el si, el clip usa la copia reparada", dice);
        {
            juce::WavAudioFormat wav;
            auto pico = [&] (const juce::File& f)
            {
                std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
                juce::AudioBuffer<float> b (1, r != nullptr ? (int) r->lengthInSamples : 1);
                if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, false);
                float m = 0.0f;
                for (int k = 9; k < 16; ++k) m = juce::jmax (m, b.getMagnitude (0, (int) ((k * 0.7 + 0.35) * r->sampleRate) - 5, 12));
                return m;
            };
            ver (pico (antes) > 0.6f && pico (cVoz->getOriginalFile()) < 0.4f, "clics: ya no estan", juce::String (pico (antes)) + " -> " + juce::String (pico (cVoz->getOriginalFile())));
        }
        antes.loadFileAsData (luego);
        ver (luego == intacto, "clics: el archivo original no cambia ni un bit");
        ver (OrdersPanel::active()->pressLine ("Deshacer"), "clics: ofrece deshacer");
        esperar (100);
        ver (cVoz->getOriginalFile() == antes && ! e.getUndoManager().canUndo(), "clics: un solo deshacer lo deja como estaba");

        // --- Nivelar y normalizar
        dice = pedir ("nivela la voz");
        ver (dice.contains ("LUFS") && ClipGain::ranges (*cVoz).empty(), "nivelar: dice de cuanto a cuanto, y aun no toca", dice);
        aceptar();
        const auto puntos = ClipGain::ranges (*cVoz).size();
        ver (puntos > 2, "nivelar: puntos en la linea de ganancia", juce::String ((int) puntos));
        e.undo();
        ver (ClipGain::ranges (*cVoz).empty() && std::abs (cVoz->getGainDB()) < 0.001f && ! e.getUndoManager().canUndo(), "nivelar: un solo deshacer");

        dice = pedir (u ("normaliza la música a -30 LUFS").toRawUTF8());
        ver (dice.contains (u ("«Música» (1 clip)")) && dice.contains (u ("«Música 2» (1 clip)")) && dice.contains (u ("−30,0 LUFS")), "normalizar: las dos musicas, a −30", dice);
        cMus->setGainDB (-3.0f);                    // alguien toca la sesion con la propuesta delante
        dice = aceptar();
        ver (dice.contains ("ha cambiado") && std::abs (cMus->getGainDB() + 3.0f) < 0.001f && std::abs (cMus2->getGainDB()) < 0.001f, "normalizar: si la sesion ha cambiado, no toca nada", dice);
        e.undo();
        e.getUndoManager().clearUndoHistory();
        pedir (u ("normaliza Música 2 a -30 LUFS").toRawUTF8());
        aceptar();
        ver (std::abs (cMus->getGainDB()) < 0.001f && cMus2->getGainDB() < -5.0f, "normalizar: solo la pista que se nombra", juce::String (cMus2->getGainDB()));
        e.undo();
        ver (std::abs (cMus2->getGainDB()) < 0.001f, "normalizar: se deshace");

        // --- Buscar
        PieceCopy::addPiece (e, 0.0, 10, 1, {}, "ESTRENO");
        PieceCopy::addPiece (e, 20.0, 10, 1, {}, u ("MAÑANA"));
        dice = pedir ("ve al marcador manana");
        ver (std::abs (e.getTransport().getPosition().inSeconds() - 20.0) < 0.01, "buscar: el marcador, sin su eñe", dice);
        dice = pedir ("busca la pista fx");
        ver (dice.contains ("FX"), "buscar: la pista", dice);
        ver (pedir (u ("busca la pista música").toRawUTF8()).contains (u ("¿Cuál?")), "buscar: si hay varias, pregunta");
        ver (pedir ("busca la pista trombones").contains ("No hay"), "buscar: si no hay, lo dice");

        // --- Lo que no entiende se apunta aqui
        dice = pedir ("quita el eco de la voz");
        ver (dice.contains (u ("no he tocado nada")) && Orders::notUnderstoodFile().loadFileAsString().contains ("quita el eco de la voz") && Orders::notUnderstoodFile().isAChildOf (dir), "lo que no entiende: no toca nada y lo guarda", dice);
        foto ("ordenes-dudas.png");

        // --- Comprueba todo, con fallos puestos
        cMus->setFadeIn (te::TimeDuration::fromSeconds (0.01));  cMus->setFadeOut (te::TimeDuration::fromSeconds (0.01));
        cMus2->setFadeIn (te::TimeDuration::fromSeconds (0.01)); cMus2->setFadeOut (te::TimeDuration::fromSeconds (0.01));
        cVoz->setEnd (en (9.7), true);
        cVoz->setFadeOut (te::TimeDuration::fromSeconds (0.01));
        auto limpio = SessionCheck::look (e);
        juce::StringArray textos;
        auto textosDe = [] (const std::vector<SessionCheck::Notice>& l) { juce::StringArray s; for (auto& n : l) s.add (n.text); return s; };
        ver (limpio.size() == 1 && limpio[0].text.contains (u ("no tiene locución")), "comprobar: en una sesion sana, solo la pieza sin locucion", textosDe (limpio).joinIntoString (" | "));

        auto cRoto = pon (fx, fRoto, 21.0, 23.0, 0.1012);
        mus2->setMute (false);
        cMus2->setEnd (en (27.0), true);                 // hueco de 1,5 s
        auto resto = pon (mus2, fMus, 28.5, 30.0, 12.3456);
        PieceCopy::addPiece (e, 40.0, 5, 1, {}, u ("VACÍA"));
        for (auto* m : Markers::getCycles (e)) if (m->getName().contains ("ESTRENO")) Markers::setRange (*m, 0.0, 9.96);
        cMus->setGainDB (4.0f);
        esperar (400);
        e.getUndoManager().clearUndoHistory();
        const auto previo = estado();
        dice = pedir ("comprueba todo");
        foto ("ordenes-comprueba.png");
        for (auto* s : { "ESTRENO» dura 9,960 s, no 10", "VACÍA» está vacía", "roto» viene recortado", "se queda en silencio 1,5 s", "La música tapa la voz", "empieza de golpe, sin fundido", "LUFS, pico" })
            ver (dice.contains (u (s)), "comprobar: encuentra lo puesto", u (s) + (dice.contains (u (s)) ? juce::String() : "\n" + dice));
        ver (previo.isEquivalentTo (estado()), "comprobar: la sesion, identica");
        ver (! e.getUndoManager().canUndo(), "comprobar: no cambia nada de la sesion", e.getUndoManager().getUndoDescriptions().joinIntoString (", ") + " " + juce::String (e.getUndoManager().getNumberOfUnitsTakenUpByStoredCommands()));
        juce::String linea;
        for (auto& l : OrdersPanel::active()->getLines()) if (l.contains (u ("viene recortado"))) linea = l.upToFirstOccurrenceOf ("\n", false, false);
        ver (OrdersPanel::active()->pressLine (linea) && std::abs (e.getTransport().getPosition().inSeconds() - 21.0) < 0.05 && studio.getSelectionManager().isSelected (cRoto.get()), "comprobar: el aviso lleva a su sitio", juce::String (e.getTransport().getPosition().inSeconds()));
        ver (resto != nullptr, "comprobar: el segundo trozo de musica");

        loc->setSolo (true);
        ver (textosDe (SessionCheck::look (e)).joinIntoString ("|").contains (u ("«Locución» está en Solo")), "comprobar: el solo");
        loc->setSolo (false);
        mus->setMute (true);
        ver (textosDe (SessionCheck::look (e)).joinIntoString ("|").contains (u ("«Música» está en Mute")), "comprobar: el mute");
        mus->setMute (false);

        // --- Cerrar la sesion con la ventana abierta y algo preparado
        OrdersPanel::active()->ask ("nivela la voz");
        cVoz = nullptr; cMus = nullptr; cMus2 = nullptr; cRoto = nullptr; resto = nullptr;
        studio.closeSession();
        ver (hasta ([] { return OrdersPanel::active() == nullptr; }, 5000), "al cerrar la sesion, la ventana se cierra sola");
        juce::ignoreUnused (reparado, textos);
    }
    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos == 0 ? 0 : 1;
}

/** Lo que dice «comprueba todo» de una copia de un trabajo de verdad. No va en las baterias. */
int medirOrdenes (const juce::File& sesion)
{
    const char* app = "TxSound Studio Pruebas Ordenes";
    ajustesSinTarjeta (app);
    StudioEngine studio (app);
    for (auto* n : { "TxSound Ducker.vst3", "TxSound Channel Strip Pro.vst3" })
    {
        const juce::File vst (juce::String ("C:\\Program Files\\Common Files\\VST3\\") + n);
        juce::VST3PluginFormat f;
        juce::OwnedArray<juce::PluginDescription> d;
        if (vst.exists()) f.findAllTypesForFile (d, vst.getFullPathName());
        for (auto* x : d) studio.getEngine().getPluginManager().knownPluginList.addType (*x);
    }
    if (const auto r = studio.openSession (sesion); r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return 1; }
    for (auto* p : te::getAllPlugins (*studio.getEdit(), true)) if (auto* x = dynamic_cast<te::ExternalPlugin*> (p)) std::printf ("plugin %s%s\n", x->getName().toRawUTF8(), x->isMissing() ? ": falta" : "");
    Vigilante::gracia = 120000;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto r = SessionCheck::run (*studio.getEdit());
    std::printf ("%.1f s; mal %d, mirar %d, bien %d %s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, r.count (SessionCheck::Grade::wrong), r.count (SessionCheck::Grade::look), r.count (SessionCheck::Grade::good), r.error.toRawUTF8());
    for (auto& n : r.notices) std::printf ("%d %8.2f %s\n", (int) n.grade, n.start, n.text.toRawUTF8());
    studio.closeSession();
    return 0;
}
