// «TxStudioUiTests entrega [carpeta]» (0.73): la entrega completa, con sus carpetas, sus nombres, sus duraciones, los stems que suman la
// mezcla entregada, la pista de versiones, el zip y el correo. Tambien «Limpiar», los avisos de antes de exportar, el inicio en compases,
// la fecha delante y la onda rectificada. Con sonidos inventados.
// «TxStudioUiTests medirentrega <sesion> <carpeta> <plantilla.json>»: lo mismo con una copia de un trabajo ya hecho. Solo da cifras.
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/Delivery.h"
#include "engine/Exporter.h"
#include "engine/Listen.h"
#include "engine/Markers.h"
#include "engine/PieceCopy.h"
#include "engine/Routing.h"
#include "engine/SessionName.h"
#include "engine/Sidechain.h"
#include "engine/TrackHelpers.h"
#include "engine/Versions.h"
#include "engine/ZipIn.h"
#include "ui/DeliveryPanel.h"
#include "ui/Dialogs.h"
#include "ui/EditView.h"
#include "ui/ExportDialog.h"
#include "ui/MainComponent.h"

using namespace txs;
using OT = Routing::Output::Type;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
te::TimePosition en (double s)      { return te::TimePosition::fromSeconds (s); }

template <class C> C* dentroDe (juce::Component& c)
{
    if (auto* t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto* t = dentroDe<C> (*h)) return t;
    return nullptr;
}

juce::AudioBuffer<float> leer (const juce::File& f)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    juce::AudioBuffer<float> b (2, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}

/** Lo que se aparta de la mezcla la suma de esos archivos, en dB frente a ella. */
double resto (const juce::File& mezcla, const juce::Array<juce::File>& stems)
{
    auto m = leer (mezcla);
    double total = 0.0, queda = 0.0;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < m.getNumSamples(); ++i) total += (double) m.getSample (c, i) * m.getSample (c, i);
    for (auto& f : stems)
    {
        auto s = leer (f);
        if (s.getNumSamples() != m.getNumSamples()) return 100.0;
        for (int c = 0; c < 2; ++c) m.addFrom (c, 0, s, c, 0, m.getNumSamples(), -1.0f);
    }
    for (int c = 0; c < 2; ++c) for (int i = 0; i < m.getNumSamples(); ++i) queda += (double) m.getSample (c, i) * m.getSample (c, i);
    return 10.0 * std::log10 (juce::jmax (1.0e-20, queda) / juce::jmax (1.0e-20, total));
}

juce::String rutas (const Delivery::Plan& p)
{
    juce::StringArray r;
    for (auto& x : p.rows) r.add (x.file.getRelativePathFrom (p.folder).replaceCharacter ('\\', '/'));
    return r.joinIntoString ("\n         ");
}

void igual (const juce::String& hay, const juce::String& debe, const char* que)     { ver (hay == debe, que, hay == debe ? juce::String() : "\n         hay:\n         " + hay + "\n         debe:\n         " + debe); }
} // namespace

int pruebasEntrega (const juce::File& capturas)
{
    Vigilante::gracia = 60000;   // exportar con el PC ocupado puede pasar de los 8 s normales
    const char* app = "TxSound Studio Pruebas Entrega";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-entrega-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    dir.getChildFile ("Perfiles/Mi trabajo").createDirectory();

    // --- Nombres
    {
        const Exporter::Words w { "sesion", "30 EST SAB 0000", "MUS", "260115", "LA CASA", "30", "EST SAB 0000", 3 };
        igual (Exporter::fileName ("{fecha} {promo} {duracion} {version}", w), "260115 LA CASA 30 EST SAB 0000", "nombres: la mezcla");
        igual (Exporter::fileName ("{fecha} {promo} {duracion} {canal}", w), "260115 LA CASA 30 MUS", "nombres: un stem");
        auto sin = w;
        sin.version = {};
        igual (Exporter::fileName ("{promo} {duracion} {version} {canal}", sin), "LA CASA 30 MUS", "nombres: lo vacio no deja huecos");
        igual (Exporter::fileName ("{sesion} - {pieza} - {canal}", "S", "P", "", 1), "S - P", "nombres: las fichas de antes, igual");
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
        auto imagen = [] (juce::Component& que)
        {
            juce::Image i (juce::Image::RGB, que.getWidth(), que.getHeight(), true, juce::SoftwareImageType());
            juce::Graphics g (i);
            g.fillAll (juce::Colour (0xff1b1e23));
            g.drawImageAt (que.createComponentSnapshot (que.getLocalBounds()), 0, 0);
            return i;
        };
        auto foto = [&] (juce::Component& que, const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (imagen (que), s);
        };

        ver (studio.createSession (u ("260115 La casa del faró ENE 2026"), "empty").wasOk(), "entrega: sesion");
        auto& e = *studio.getEdit();
        for (auto* t : te::getAudioTracks (e)) e.deleteTrack (t);
        const auto archivo = studio.getSessionFile();
        e.getMasterVolumePlugin()->setVolumeDb (-3.0f);

        // Cuatro piezas: dos de 4 s y dos de 2 s. Los cierres de la primera se salen de ella y pisan la segunda
        auto nueva = [&] (const char* n) { return TrackHelpers::addAudioTrack (e, true, u (n)); };
        auto *tot = nueva ("TOT"), *loc = nueva ("LOC"), *mus = nueva ("MUS"), *ref = nueva ("Loc referencia"), *ver2 = nueva ("Loc versiones"), *vacia = nueva ("FX");
        auto grupo = [&] (const char* n) { return Routing::addGroupTrack (e, u (n)); };
        auto *sTot = grupo ("Stem Totales"), *sLoc = grupo ("Stem Locución"), *sMus = grupo ("Stem Música");
        Routing::addKeyBus (e, "Llave");
        auto a = [] (te::AudioTrack* t, te::AudioTrack* g) { Routing::setOutput (*t, { OT::group, g->itemID.toString(), {} }); };
        a (tot, sTot); a (loc, sLoc); a (mus, sMus); a (vacia, sMus);
        Routing::setOutput (*ref, { OT::listen, {}, {} });
        ver2->setMute (true);
        sMus->getVolumePlugin()->setPan (0.3f);

        const std::pair<double, int> sitios[] { { 0.0, 4 }, { 5.0, 4 }, { 10.0, 2 }, { 13.0, 2 } };
        for (int i = 0; i < 4; ++i) PieceCopy::addPiece (e, sitios[i].first, sitios[i].second, 1 + i % 2, {}, i % 2 == 0 ? "EST SAB 0000" : u ("MAÑ 0000"));
        auto tono = [&] (const char* n, double hz, float nivel) { return escribir (dir.getChildFile (n), 8.0, [=] (double t) { return nivel * (float) std::sin (6.283185307 * hz * t) * (float) (0.6 + 0.4 * std::sin (t * 9.0)); }); };
        const auto fTot = tono ("a.wav", 310, 0.2f), fLoc = tono ("b.wav", 440, 0.25f), fMus = tono ("c.wav", 120, 0.3f), fCie = tono ("d.wav", 700, 0.25f);
        auto pon = [&] (te::AudioTrack* t, const juce::File& f, double at, double z, double off = 0.0) { t->insertWaveClip ("x", f, { { en (at), en (z) }, te::TimeDuration::fromSeconds (off) }, false); };
        for (auto& [at, s] : sitios)
        {
            pon (tot, fTot, at + 0.2, at + 1.1);
            pon (mus, fMus, at, at + s);
            pon (ref, fLoc, at, at + s);
            if (at != 5.0) pon (loc, fLoc, at + 1.2, at + s - 0.1);
        }
        pon (ver2, fCie, 0.5, 1.5);
        pon (ver2, fCie, 3.0, 6.25, 1.0);               // se sale de la pieza y pisa la segunda
        pon (ver2, fCie, 10.5, 11.5);                   // de la de 2 s: no es de la larga

        // --- La plantilla, guardada en el perfil y vuelta a leer
        Delivery::Template t;
        t.names = { { u ("Stem Música"), "MUS" }, { "Stem Totales", "TOT" }, { "Stem Locucion", "LOC" }, { "Loc versiones", "LOC VERSIONES" } };
        t.sessionLevel = false;
        t.lufs = -20.0f;
        t.mailSubject = u ("{promo} · entrega");
        t.mailText = u ("Hola: aquí está {promo} & más.\n{enlace}\n100 % listo");
        ver (Delivery::save (t, "Mi trabajo", "TV").wasOk(), "plantilla: se guarda en el perfil");
        const auto todas = Delivery::templates();
        ver (todas.size() == 3 && todas[2].name == "TV" && todas[2].profile == "Mi trabajo" && juce::JSON::toString (Delivery::toVar (todas[2])) == juce::JSON::toString (Delivery::toVar (t)), "plantilla: y vuelve igual, tras las dos de fabrica");
        t = todas[2];

        // --- Lo que va a salir
        const auto destino = dir.getChildFile ("Entregas");
        auto p = Delivery::plan (e, t, destino, false, archivo);
        const auto x = u ("260115 LA CASA DEL FARO ");
        juce::String debe;
        for (auto s : { "4/MIXES/#4 EST SAB 0000.wav", "4/STEMS/#4 TOT.wav", "4/STEMS/#4 LOC.wav", "4/STEMS/#4 MUS.wav", "4/TRACKS/#4 TOT.wav", "4/TRACKS/#4 LOC.wav", "4/TRACKS/#4 MUS.wav", "4/TRACKS/#4 LOC VERSIONES.wav",
                        "4/MIXES/#4 MAÑ 0000.wav", "2/MIXES/#2 EST SAB 0000.wav", "2/STEMS/#2 TOT.wav", "2/STEMS/#2 LOC.wav", "2/STEMS/#2 MUS.wav", "2/TRACKS/#2 TOT.wav", "2/TRACKS/#2 LOC.wav", "2/TRACKS/#2 MUS.wav",
                        "2/MIXES/#2 MAÑ 0000.wav" })
            debe << (debe.isEmpty() ? "" : "\n         ") << u (s).replace ("#", x);
        igual (rutas (p), debe, "lista: mezclas de todas, stems y pistas de la primera, versiones solo en la larga; ni referencia, ni llave, ni vacias");
        ver (p.folder == destino.getChildFile (x.trim()) && p.error.isEmpty() && p.warnings.isEmpty(), "lista: su carpeta, sin avisos de mas", p.folder.getFileName() + " " + p.error + p.warnings.joinIntoString (" / "));
        ver (p.rows[8].note == u ("No tiene locución.") && p.notes() == 1, "lista: avisa de la version sin locucion", juce::String (p.notes()) + " " + p.rows[8].note);
        {
            auto dos = t;
            dos.versionsOnlyInLongest = false;
            const auto q = Delivery::plan (e, dos, destino, false, archivo);
            ver (q.rows.size() == 18 && std::abs (q.rows.back().seconds - 2.0) < 1.0, "lista: con la opcion quitada, tambien en la corta");
        }

        // --- Sale, y es lo que tiene que ser
        const auto r = Delivery::run (e, t, p, archivo);
        ver (r.ok && r.files.size() == p.rows.size(), "entrega: sale todo", juce::String ((int) r.files.size()) + " " + r.error + r.warnings.joinIntoString (" / "));
        bool todos = true, largos = true;
        juce::String malos;
        for (auto& f : p.rows)
        {
            todos = todos && f.file.existsAsFile();
            const int hay = leer (f.file).getNumSamples(), tiene = juce::roundToInt (f.seconds * 48000.0);
            if (hay != tiene) { largos = false; malos << f.file.getFileName() << " " << hay << "/" << tiene << "  "; }
        }
        ver (todos && largos, "entrega: cada archivo dura lo suyo a la muestra", malos);
        ver (p.rows[7].kind == Delivery::Kind::versions && std::abs (p.rows[7].seconds - 6.25) < 1.0e-6, "versiones: hasta el final de su ultimo cierre", juce::String (p.rows[7].seconds, 4));
        {
            const auto v = leer (p.rows[7].file);
            ver (v.getMagnitude (0, 48000 * 6 - 4800, 4800) > 0.01f && v.getMagnitude (0, 0, 23000) < 1.0e-5f && v.getMagnitude (0, 73000, 70000) < 1.0e-5f && ver2->isMuted (false), "versiones: suena entera aunque la pista este en Mute, y se queda en Mute");
        }
        for (auto i : { 0, 8, 9, 16 })
        {
            float lufs = 0, pico = 0;
            double s = 0;
            Exporter::measureFile (p.rows[(size_t) i].file, lufs, pico, s);
            ver (std::abs (lufs + 20.0f) < 0.15f, "mezclas: a su sonoridad", juce::String (lufs, 2));
        }
        const double larga = resto (p.rows[0].file, { p.rows[1].file, p.rows[2].file, p.rows[3].file }), corta = resto (p.rows[9].file, { p.rows[10].file, p.rows[11].file, p.rows[12].file });
        ver (larga < -90.0 && corta < -90.0, "stems: sumados son la mezcla entregada, con su normalizacion y el master", juce::String (larga, 1) + " y " + juce::String (corta, 1) + " dB");
        {
            // Las pistas salen con su nivel: la voz original, tal cual
            const auto pistas = leer (p.rows[4].file), original = leer (fTot);
            ver (std::abs (pistas.getMagnitude (0, 0, pistas.getNumSamples()) / original.getMagnitude (0, 0, 43000) - 1.0f) < 0.02f, "pistas: con su nivel");
        }

        // --- El zip
        const auto dentro = ZipIn::read (r.zip);
        ver (r.zip.getFileName() == u ("LA CASA DEL FARO.zip") && dentro.size() == p.rows.size() && dentro[0].original == p.rows[0].file.getRelativePathFrom (p.folder).replaceCharacter ('\\', '/'), "zip: con el nombre de la promo y todo dentro", r.zip.getFileName() + " " + juce::String ((int) dentro.size()));
        ver (p.folder.findChildFiles (juce::File::findFilesAndDirectories, false, "*.parcial;.txs*").isEmpty(), "zip: no queda nada a medias");
        {
            const auto conTildes = dir.getChildFile (u ("tíldes/Canción ñ.txt"));
            conTildes.getParentDirectory().createDirectory();
            conTildes.replaceWithText ("hola");
            const auto z = dir.getChildFile (u ("Prueba ñ.zip"));
            ver (Delivery::makeZip (studio.getEngine(), z, dir, { conTildes }).wasOk() && ZipIn::read (z)[0].original == u ("tíldes/Canción ñ.txt"), "zip: con tildes en carpetas y archivos");
            ver (Delivery::makeZip (studio.getEngine(), dir.getChildFile ("no.zip"), dir, { dir.getChildFile ("no existe.wav") }).failed() && ! dir.getChildFile ("no.zip").exists(), "zip: si falta algo, lo dice y no lo deja");
        }

        // --- El correo
        {
            const auto m = Delivery::mail (t, e, archivo, r, "https://ejemplo.invalid/a?b=1&c=2").toString (true);
            const auto cuerpo = juce::URL::removeEscapeChars (m.fromFirstOccurrenceOf ("&body=", false, false));
            ver (m.startsWith ("mailto:?subject=") && cuerpo == u ("Hola: aquí está LA CASA DEL FARO & más.\r\nhttps://ejemplo.invalid/a?b=1&c=2\r\n100 % listo") && ! m.fromFirstOccurrenceOf ("&body=", false, false).containsAnyOf ("&+ "), "correo: asunto, texto y enlace, bien escritos", m);
        }

        // --- Otra vez: ni se pisa ni se mezcla
        p = Delivery::plan (e, t, destino, false, archivo);
        ver (p.folder.getFileName() == x.trim() + " (2)", "otra entrega: en otra carpeta", p.folder.getFileName());
        p = Delivery::plan (e, t, destino, true, archivo);
        ver (p.folder.getFileName() == x.trim() && p.warnings.size() == 1, "sustituir: en la misma, y lo avisa", p.warnings.joinIntoString (" / "));

        // --- Avisos
        ver2->setMute (false);
        tot->setSolo (true);
        mus->setMute (true);
        Routing::setOutput (*vacia, { OT::master, {}, {} });
        pon (vacia, fTot, 0.0, 1.0);
        if (auto* m = Markers::getCycles (e)[2]) Markers::setRange (*m, 10.0, 12.5);
        p = Delivery::plan (e, t, destino, false, archivo);
        const auto avisos = p.warnings.joinIntoString (" ");
        ver (avisos.contains ("Solo") && avisos.contains (u ("«MUS»")) && avisos.contains (u ("«FX»")) && avisos.contains (u ("«Loc versiones»")), "avisos: Solo, Mute, lo que no pasa por un stem y la pista de versiones que suena", avisos);
        ver (std::any_of (p.rows.begin(), p.rows.end(), [] (auto& f) { return f.note.contains (u ("2,500 s en vez de 2")); }), "avisos: la pieza que no dura lo suyo");
        {
            Exporter::Job j;
            j.what = Exporter::What::cycles;
            for (auto* m : Markers::getCycles (e)) j.cycles.add (m->itemID);
            j.tracks = { sTot->itemID, sLoc->itemID, sMus->itemID };
            const auto c = Exporter::check (e, j).joinIntoString (" ");
            ver (c.contains ("Solo") && c.contains ("Mute") && c.contains (u ("No duran lo suyo")) && c.contains (u ("Sin locución")) && c.contains (u ("falta")), "Exportar: los mismos avisos", c);
        }
        tot->setSolo (false);
        mus->setMute (false);
        e.deleteTrack (vacia);
        if (auto* m = Markers::getCycles (e)[2]) Markers::setRange (*m, 10.0, 12.0);

        // La pista de versiones, aunque suene, no entra en las mezclas
        {
            const auto antes = leer (r.files[0].file);
            const auto q = Delivery::plan (e, t, destino, false, archivo);
            const auto s = Delivery::run (e, t, q, archivo);
            const auto ahora = leer (q.rows[0].file);
            float peor = 0.0f;
            for (int i = 0; i < juce::jmin (antes.getNumSamples(), ahora.getNumSamples()); ++i) peor = juce::jmax (peor, std::abs (antes.getSample (0, i) - ahora.getSample (0, i)));
            ver (s.ok && antes.getNumSamples() == ahora.getNumSamples() && peor < 1.0e-5f, "versiones: no entran en la mezcla aunque suenen", juce::String (peor, 7));
        }

        // --- Repaso (0.73.1): los stems a otra frecuencia que la mezcla llevan el mismo nivel que ella
        {
            auto otra = t;
            otra.mixFormats = { t.mixFormats[0] };
            otra.mixFormats[0].rate = 44100.0;
            const auto q = Delivery::plan (e, otra, dir.getChildFile ("Otra frecuencia"), false, archivo);
            const auto s = Delivery::run (e, otra, q, archivo);
            const auto primero = std::find_if (r.files.begin(), r.files.end(), [] (auto& f) { return f.file.getParentDirectory().getFileName() == "STEMS"; })->file;
            const auto antes = leer (primero), ahora = leer (q.rows[1].file);
            const float a = antes.getRMSLevel (0, 0, antes.getNumSamples()), b = ahora.getRMSLevel (0, 0, ahora.getNumSamples());
            ver (s.ok && s.files.size() == q.rows.size() && a > 0.001f && std::abs (juce::Decibels::gainToDecibels (b / a)) < 0.1f, "stems a otra frecuencia que la mezcla: con su mismo nivel", juce::String (juce::Decibels::gainToDecibels (b / a), 2) + " dB");
        }
        // --- Mientras se exporta, con pistas calladas a proposito, no se guarda ninguna copia de la sesion
        {
            Exporter::Job j;
            j.folder = dir.getChildFile ("Copia");
            j.what = Exporter::What::range;
            j.start = 0.0;
            j.end = 1.0;
            j.leaveOut = { mus->itemID };
            Autosave guardian (e);
            bool callada = false, copia = true;
            j.place = [&] (te::AudioTrack*) { callada = mus->isMuted (false); e.markAsChanged(); copia = guardian.copyNow(); return std::vector<Exporter::Out>(); };
            Exporter::run (e, j);
            ver (callada && ! copia && ! mus->isMuted (false) && ! Exporter::isRunning(), "exportar: no se guarda copia con las pistas calladas, y al acabar vuelven");
        }
        // --- Una musica con «version» en el nombre es musica: tiene que salir
        ver (! Versions::isTrackName (u ("Música versión 2")) && ! Versions::isTrackName ("TOT VERSION ORIGINAL") && ! Versions::isTrackName ("FX version corta") && Versions::isTrackName ("Loc versiones") && Versions::isTrackName ("Versiones"), "versiones: «Musica version 2» no es la pista de los cierres");
        // --- Studio se cierra de golpe grabando con la zona prestada: al abrir, vuelve la de antes
        {
            e.state.setProperty ("txZoneLent", "1.500000 4.250000", nullptr);
            e.recordingPunchInOut = true;
            e.getTransport().setLoopRange ({ en (7.0), en (8.0) });
            Recorder::recoverZone (e);
            const auto z = e.getTransport().getLoopRange();
            ver (! e.recordingPunchInOut && std::abs (z.getStart().inSeconds() - 1.5) < 1.0e-6 && std::abs (z.getEnd().inSeconds() - 4.25) < 1.0e-6 && ! e.state.hasProperty ("txZoneLent"), "zona prestada: se recupera al abrir");
        }

        // --- La cuna: WAV y MP3 de todas, al techo
        {
            auto c = Delivery::templates()[1];
            const auto q = Delivery::plan (e, c, dir.getChildFile (u ("Cuñas")), false, archivo);
            const auto s = Delivery::run (e, c, q, archivo);
            int wav = 0, mp3 = 0;
            bool techo = true;
            for (auto& f : s.files) { (f.file.hasFileExtension ("mp3") ? mp3 : wav)++; techo = techo && f.truePeak < -0.7f && (f.file.hasFileExtension ("mp3") || std::abs (f.truePeak + 1.0f) < 0.15f); }
            ver (s.ok && wav == 4 && mp3 == 4 && techo, "cuña: todas en WAV y en MP3, con el pico a -1", juce::String (wav) + " " + juce::String (mp3) + " " + s.error);
        }

        // --- La ventana
        {
            DeliveryPanel panel (ctx);
            panel.setFolder (dir.getChildFile ("Desde la ventana"));
            panel.setTemplate (2);
            panel.promo.setText ("OTRO NOMBRE", true);
            esperar (400);
            ver (panel.getPlan().rows.size() == 17 && panel.getPlan().rows[0].file.getFileName().contains ("OTRO NOMBRE") && SessionName::promo (e, archivo) == "OTRO NOMBRE", "ventana: el nombre de la promo se cambia y se guarda", rutas (panel.getPlan()) + SessionName::promo (e, archivo));
            {
                std::function<int (juce::Component&)> cajas = [&] (juce::Component& c) { int n = 0; for (auto* h : c.getChildren()) n += (dynamic_cast<juce::TextEditor*> (h) != nullptr && h->isShowing() == false && h->getWidth() > 60 && h->getHeight() > 15 ? 1 : 0) + cajas (*h); return n; };
                ver (cajas (panel) >= 10, "ventana: la tabla de nombres se ve", juce::String (cajas (panel)));
            }
            foto (panel, "entrega-1-antes.png");
            panel.deliver();
            ver (panel.getReport().startsWith (u ("✔")) && panel.getReport().contains ("zip"), "ventana: un boton y sale todo", panel.getReport().substring (0, 200));
            panel.link.setText ("https://ejemplo.invalid/1", true);
            ver (panel.mail().toString (true).contains ("ejemplo.invalid"), "ventana: el enlace llega al correo");
            foto (panel, "entrega-2-despues.png");
            SessionName::setPromo (e, {});
        }

        // --- Limpiar
        {
            const auto cuantos = dir.getChildFile ("Entregas").getNumberOfChildFiles (juce::File::findFiles, "*") + (int) dir.getChildFile ("Entregas").findChildFiles (juce::File::findFiles, true).size();
            ExportComponent w (ctx, { 1.0, 2.0, true, {} });
            w.addToQueue();
            foto (w, "entrega-3-exportar.png");
            ver (Exporter::queue (e).size() == 1 && w.job().what == Exporter::What::range, "limpiar: antes, un tramo y un trabajo en la cola");
            w.clean();
            const auto j = w.job();
            ver (Exporter::queue (e).empty() && j.what == Exporter::What::session && j.cycles.isEmpty() && j.tracks.isEmpty() && j.mix, "limpiar: ni cola, ni piezas, ni pistas, ni tramo");
            ver (cuantos == dir.getChildFile ("Entregas").getNumberOfChildFiles (juce::File::findFiles, "*") + (int) dir.getChildFile ("Entregas").findChildFiles (juce::File::findFiles, true).size(), "limpiar: no borra archivos");
        }

        // --- La onda rectificada: desde abajo, y nada por encima de donde llega su pico
        {
            auto& v = *dentroDe<EditView> (main);
            esperar (600);
            const auto normal = imagen (v);
            v.toggleWaveRectified();
            esperar (300);
            const auto recta = imagen (v);
            int distintos = 0;
            for (int y = 0; y < normal.getHeight(); y += 2) for (int k = 0; k < normal.getWidth(); k += 2) distintos += normal.getPixelAt (k, y) != recta.getPixelAt (k, y) ? 1 : 0;
            ver (EditView::isWaveRectified (e) && distintos > 500, "onda rectificada: cambia lo que se ve", juce::String (distintos));
            foto (v, "entrega-4-rectificada.png");
            v.toggleWaveRectified();
            esperar (300);
            ver (! EditView::isWaveRectified (e), "onda rectificada: y vuelve");
        }
        studio.closeSession();

        // --- Sesion nueva: en compases y con la fecha delante
        StudioEngine::Sound s;
        s.firstBar = 5;
        ver (studio.createSession ("Compases", "empty", "25", 0, s).wasOk(), "compases: sesion nueva");
        {
            auto& n = *studio.getEdit();
            juce::String error;
            ver (SessionTc::display (n) == SessionTc::Display::bars && SessionTc::formatAs (n, 0.0, SessionTc::Display::bars) == "5 | 1 | 000", "compases: empieza en el que se dice", SessionTc::formatAs (n, 0.0, SessionTc::Display::bars));
            const auto seis = SessionTc::parseBars (n, "6", error), uno = SessionTc::parseBars (n, "1", error);
            ver (seis && std::abs (*seis - 2.0) < 1.0e-6 && ! uno && error.contains ("5"), "compases: lo que se escribe cuenta igual", error);
        }
        studio.closeSession();
        StartScreen inicio (ctx);
        inicio.setBounds (0, 0, 1300, 800);
        foto (inicio, "entrega-5-inicio.png");
        inicio.setBounds (0, 0, 1000, 600);
        foto (inicio, "entrega-6-inicio-pequena.png");
    }
    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    return fallos;
}

//==============================================================================
int medirEntrega (const juce::File& sesion, const juce::File& destino, const juce::File& plantilla)
{
    const char* app = "TxSound Studio Pruebas Medir3";
    ajustesSinTarjeta (app);
    StudioEngine studio (app);
    if (const auto r = studio.openSession (sesion); r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return 1; }
    auto& e = *studio.getEdit();
    auto t = Delivery::fromVar (juce::JSON::parse (plantilla.loadFileAsString()));
    // «llave»: con la llave ya puesta en «Solo llave», como hay que dejarla
    if (juce::SystemStats::getEnvironmentVariable ("TXS_LLAVE", {}).isNotEmpty())
        for (auto* k : te::getAudioTracks (e)) if (Routing::kind (*k) == Routing::Kind::fx && ! Sidechain::listeners (*k).isEmpty()) Routing::setOutput (*k, { OT::keyOnly, {}, {} });
    for (auto* x : e.getMasterPluginList().getPlugins()) if (x->isEnabled()) std::printf ("master: %s\n", x->getName().toRawUTF8());
    const auto p = Delivery::plan (e, t, destino, false, sesion);
    for (auto& w : p.warnings) std::printf ("aviso: %s\n", w.toRawUTF8());
    if (p.error.isNotEmpty()) { std::printf ("%s\n", p.error.toRawUTF8()); return 1; }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto r = Delivery::run (e, t, p, sesion);
    std::printf ("%d archivos de %d en %.0f s; zip %s\n%s%s\n", (int) r.files.size(), (int) p.rows.size(), (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, r.zip.existsAsFile() ? "bien" : "no", r.error.toRawUTF8(), r.warnings.joinIntoString ("\n").toRawUTF8());
    std::map<int, juce::File> mezcla;
    std::map<int, juce::Array<juce::File>> stems;
    for (auto& f : r.files)
    {
        const auto it = std::find_if (p.rows.begin(), p.rows.end(), [&] (auto& x) { return x.file == f.file; });
        const int s = juce::roundToInt (it->seconds);
        if (it->kind == Delivery::Kind::mix && mezcla.count (s) == 0) mezcla[s] = f.file;
        if (it->kind == Delivery::Kind::stem)
            if (auto* k = dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, it->track)); k == nullptr || Routing::currentOutput (*k).type != OT::none) stems[s].add (f.file);
        std::printf ("%-90s %8.3f s %9lld bytes %6.1f LUFS %5.1f dBTP %+5.1f dB  %s\n", f.file.getRelativePathFrom (r.folder).toRawUTF8(), f.seconds, (long long) f.file.getSize(), f.lufs, f.truePeak, f.gainDb, it->note.toRawUTF8());
    }
    for (auto& [s, l] : stems) std::printf ("stems de %d: la suma se aparta %.1f dB (los que van al Master)\n", s, resto (mezcla[s], l));
    studio.closeSession();
    return 0;
}
