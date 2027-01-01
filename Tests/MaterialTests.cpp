// «TxStudioUiTests material [carpeta]» (0.48): plantillas propias de proyecto y de exportacion, y proyecto desde una carpeta o un zip.
#include "Tarjeta.h"
#include "engine/AafSort.h"
#include "engine/Basics.h"
#include "engine/Intake.h"
#include "engine/Markers.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "engine/UserTemplates.h"
#include "engine/Video.h"
#include "ui/IntakePanel.h"
#include "ui/MainComponent.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 20000)
{
    for (int t = 0; t < ms; t += 50) { if (f()) return true; esperar (50); }
    return f();
}

} // namespace

/** El video de prueba (4 s) con otra duracion: se cambia la velocidad en las cabeceras del MOV, la de la pelicula y la de la imagen. */
void videoDe (const juce::File& f, double segundos)
{
    juce::MemoryBlock m;
    juce::File (juce::String::fromUTF8 (TXS_TEST_DATA)).getChildFile ("numerado.mov").loadFileAsData (m);
    auto* d = static_cast<juce::uint8*> (m.getData());
    const auto n = (int) m.getSize();
    auto lento = [&] (int atomo) { auto* p = d + atomo + 4 + 12; const auto t = (juce::uint32) juce::roundToInt (juce::ByteOrder::bigEndianInt (p) * 4.0 / segundos);
                                   for (int k = 0; k < 4; ++k) p[k] = (juce::uint8) (t >> (24 - 8 * k)); };
    int ultimo = -1;
    for (int i = 0; i + 24 < n; ++i)
    {
        if (std::memcmp (d + i, "mvhd", 4) == 0) lento (i);
        if (std::memcmp (d + i, "mdhd", 4) == 0) ultimo = i;
        if (ultimo > 0 && std::memcmp (d + i, "hdlr", 4) == 0) { if (std::memcmp (d + i + 12, "vide", 4) == 0) lento (ultimo); ultimo = -1; }
    }
    f.getParentDirectory().createDirectory();
    f.replaceWithData (m.getData(), m.getSize());
}

int pruebasMaterial (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Material";
    ajustesSinTarjeta (app);
    auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-material-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    dir.getChildFile ("Perfiles/Mi trabajo").createDirectory();

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir.getChildFile ("Sesiones").createDirectory().wasOk() ? dir.getChildFile ("Sesiones") : dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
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
        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (*studio.getEdit())) if (t->getName() == u (n)) return t; return (te::AudioTrack*) nullptr; };

        ver (WorkProfile::names().contains ("Mi trabajo") && WorkProfile::load ("Mi trabajo").name == "Mi trabajo" && WorkProfile::load ("Mi trabajo").destinations.size() == WorkProfile::load ({}).destinations.size(),
             "plantillas: un perfil sin perfil.json reparte como el General");

        // --- Plantilla de proyecto
        ver (studio.createSession ("Origen", "spot", "2997df", 0).wasOk(), "plantillas: sesion de origen");
        {
            auto& e = *studio.getEdit();
            const auto tono = escribir (dir.getChildFile ("tono.wav"), 3.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });
            auto loc = pista ("Locución");
            loc->insertWaveClip ("toma", tono, { { te::TimePosition(), te::TimePosition::fromSeconds (3.0) }, {} }, false);
            loc->getVolumePlugin()->setVolumeDb (-7.0f);
            if (auto eq = e.getPluginCache().createNewPlugin (BasicReverb::xmlTypeName, {})) TrackHelpers::insertPluginAt (loc->pluginList, eq, 0, false);
            Markers::addCycle (e, 0.0, 2.0);
            Exporter::Job j;
            j.tracks = { loc->itemID, pista ("Música")->itemID };
            j.format = { Exporter::Type::wav, 16, 48000.0, true };
            j.folder = studio.getSessionFile().getParentDirectory().getChildFile ("Entrega");
            j.pattern = "{sesion}_{canal}";
            j.level = Exporter::Level::loudness;
            j.lufs = -23.0f;
            Exporter::Job k = j;
            k.what = Exporter::What::cycles;
            k.mix = false;
            k.level = Exporter::Level::peak;
            k.format.type = Exporter::Type::mp3;
            k.format.kbps = 192;
            ver (UserTemplates::saveExport (e, { j, k }, "Mi trabajo", "Entrega TV").wasOk(), "plantillas: guarda la exportacion");
            ver (UserTemplates::saveSession (e, "Mi trabajo", "Promo").wasOk() && UserTemplates::saveSession (e, "Mi trabajo", "a/b").failed() && UserTemplates::saveSession (e, "Mi trabajo", " ").failed(),
                 "plantillas: guarda el proyecto, y no con un nombre que no vale");
            ver (loc->getClips().size() == 1 && ! Markers::getCycles (e).isEmpty(), "plantillas: la sesion abierta se queda igual");
        }

        const auto lista = UserTemplates::sessions();
        ver (lista.size() == 1 && lista[0].name == "Promo" && lista[0].profile == "Mi trabajo", "plantillas: sale en la lista");
        const auto info = lista.empty() ? UserTemplates::Info() : UserTemplates::infoOf (lista[0]);
        ver (info.rateId == "2997df" && info.tracks.contains (u ("Locución")), "plantillas: con sus fps y sus pistas", info.rateId + " " + info.tracks);
        const auto propia = lista.empty() ? juce::String() : lista[0].id();
        ver (studio.createSession ("Desde plantilla", propia, "25", 25 * 3600).wasOk(), "plantillas: se crea una sesion con ella");
        {
            auto& e = *studio.getEdit();
            auto loc = pista ("Locución");
            ver (loc != nullptr && loc->getClips().isEmpty() && Markers::getCycles (e).isEmpty(), "plantillas: sin los clips ni los marcadores");
            ver (loc != nullptr && std::abs (loc->getVolumePlugin()->getVolumeDb() + 7.0f) < 0.05f && loc->pluginList.findFirstPluginOfType<BasicReverb>() != nullptr, "plantillas: con sus niveles y sus plugins");
            ver (Routing::currentOutput (*loc).label == u ("Stem Locución"), "plantillas: y sus salidas", Routing::currentOutput (*loc).label);
            ver (SessionTc::startText (e) == "01:00:00:00" && juce::String (SessionTc::rate (e).id) == "25", "plantillas: el TC, el que se pide", SessionTc::startText (e));
            ver (Templates::getLoudnessTarget (e) == -23.0f, "plantillas: y su sonoridad");
            ver (studio.getSessionFile().getFileNameWithoutExtension() == "Desde plantilla" && studio.getSessionFile().getParentDirectory().getChildFile ("Audio").isDirectory(), "plantillas: en su carpeta");

            // La exportacion, en otra sesion: por los nombres de sus pistas
            const auto ex = UserTemplates::exports();
            juce::StringArray faltan;
            const auto trabajos = ex.size() == 1 ? UserTemplates::loadExport (e, ex[0], faltan) : std::vector<Exporter::Job>();
            ver (trabajos.size() == 2 && faltan.isEmpty(), "plantillas: la exportacion trae sus dos trabajos", juce::String ((int) trabajos.size()));
            if (trabajos.size() == 2)
            {
                auto& j = trabajos[0];
                ver (j.mix && j.tracks.size() == 2 && j.tracks.contains (loc->itemID) && j.format.bits == 16 && j.format.mono && j.pattern == "{sesion}_{canal}" && j.level == Exporter::Level::loudness && j.lufs == -23.0f, "plantillas: con todo lo suyo");
                ver (j.folder == studio.getSessionFile().getParentDirectory().getChildFile ("Entrega"), "plantillas: a la carpeta de esta sesion, no a la de la otra", j.folder.getFullPathName());
                ver (trabajos[1].what == Exporter::What::cycles && ! trabajos[1].mix, "plantillas: y el de los marcadores");
                ver (trabajos[1].level == Exporter::Level::peak && trabajos[1].format.type == Exporter::Type::mp3 && trabajos[1].format.kbps == 192, "plantillas: con su nivel y su MP3");
                // Una plantilla de antes solo dice si se normaliza
                auto vieja = juce::JSON::parse (ex[0].file);
                for (auto& t : *vieja["trabajos"].getArray()) t.getDynamicObject()->removeProperty ("nivel");
                const auto copia = ex[0].file.getSiblingFile ("vieja.json");
                copia.replaceWithText (juce::JSON::toString (vieja));
                juce::StringArray nada;
                const auto antes = UserTemplates::loadExport (e, { "vieja", "Mi trabajo", copia }, nada);
                copia.deleteFile();
                ver (antes.size() == 2 && antes[0].level == Exporter::Level::loudness && antes[1].level == Exporter::Level::none, "plantillas: las de antes siguen valiendo");
            }
            pista ("Música")->setName ("Otra");
            faltan.clear();
            if (ex.size() == 1) UserTemplates::loadExport (e, ex[0], faltan);
            ver (faltan.size() == 1 && faltan[0] == u ("Música"), "plantillas: dice que pista falta", faltan.joinIntoString (","));
        }
        ver (studio.createSession ("Otra", "perfil:Mi trabajo/No existe", "25", 0).failed() && studio.getEdit() != nullptr && ! studio.getSessionsFolder().getChildFile ("Otra").exists(), "plantillas: si ya no esta, lo dice y no cierra nada");

        // --- Carpeta con un AAF, un video, un audio suelto y basura
        auto trabajo = dir.getChildFile (u ("Pieza_Año"));
        const auto datos = juce::File (juce::String::fromUTF8 (TXS_TEST_DATA));
        trabajo.getChildFile ("AAF").createDirectory();
        datos.getChildFile ("aaf/PR_WAV_Internal.aaf").copyFileTo (trabajo.getChildFile ("AAF/pieza.aaf"));
        datos.getChildFile ("numerado.mov").copyFileTo (trabajo.getChildFile ("pieza.mov"));
        escribir (trabajo.getChildFile ("Musica/tema.wav"), 4.0, [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); });
        trabajo.getChildFile ("__MACOSX").createDirectory();
        trabajo.getChildFile ("__MACOSX/._pieza.mov").replaceWithText ("nada");
        trabajo.getChildFile ("guion.pdf").replaceWithText ("%PDF-1.4");

        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        Intake::Contents c;
        ver (Intake::look (trabajo, c).wasOk() && c.aafs.size() == 1 && c.videos.size() == 1 && c.audios.size() == 1 && c.documents.size() == 1 && c.name == u ("Pieza_Año"), "material: mira que trae la carpeta", c.describe());
        ver (c.describe() == u ("1 AAF, 1 vídeo, 1 audio y 1 documento"), "material: y lo dice", c.describe());

        {
            IntakePanel panel (ctx, c);
            panel.setLookAndFeel (&main.getLookAndFeel());
            const auto o = panel.getOptions();
            ver (o.name == u ("Pieza_Año") && o.templateId.isNotEmpty() && o.profile == "General", "material: propone el nombre", o.name + " " + o.templateId + " " + o.profile);
            foto (panel, "90-material.png");
            panel.setLookAndFeel (nullptr);
        }

        juce::String resumen;
        IntakeUi::Hooks h;
        h.onDone = [&] (const juce::String& s) { resumen = s; };

        ver (studio.createSession (c.name, propia, "25", 0).wasOk(), "material: sesion con la plantilla propia");
        IntakeUi::bring (ctx, c, "General", h);
        ver (hasta ([&] { return resumen.isNotEmpty(); }), "material: termina", resumen);
        {
            auto& e = *studio.getEdit();
            int clips = 0;
            for (auto t : te::getAudioTracks (e)) clips += t->getClips().size();
            ver (clips > 0 && AafSort::profileOf (e) == "General", "material: con los clips del AAF repartidos", juce::String (clips) + " | " + resumen);
           #if TXS_FFMPEG
            ver (Video::clips (e).size() == 1 && resumen.contains ("pieza.mov"), "material: con el video de la carpeta");
           #endif
            ver (resumen.contains ("tema") && resumen.contains ("guion.pdf"), "material: dice donde esta el audio de mas y el documento", resumen);
            auto t = pista ("tema");
            ver (t != nullptr && t->getClips().size() == 1 && t->isMuted (false), "material: el audio que el AAF no usa, en su pista y en silencio");
        }
        esperar (400);
        foto (main, "91-material-hecho.png");

        // --- El mismo, en un zip
        auto zip = dir.getChildFile ("pieza.zip");
        {
            juce::ZipFile::Builder b;
            for (const auto& f : juce::RangedDirectoryIterator (trabajo, true)) b.addFile (f.getFile(), 5, f.getFile().getRelativePathFrom (trabajo).replaceCharacter ('\\', '/'));
            juce::FileOutputStream s (zip);
            b.writeToStream (s, nullptr);
        }
        Intake::Contents z;
        ver (Intake::look (zip, z).wasOk() && z.zip && z.describe() == c.describe(), "material: un zip, sin sacarlo", z.describe());
        resumen = {};
        ver (studio.createSession ("Del zip", "vacia", "25", 0).wasOk(), "material: sesion para el zip");
        IntakeUi::bring (ctx, z, "General", h);
        ver (hasta ([&] { return resumen.isNotEmpty(); }), "material: el zip termina", resumen);
        ver (studio.getSessionFile().getParentDirectory().getChildFile ("Material/AAF/pieza.aaf").existsAsFile() && ! studio.getSessionFile().getParentDirectory().getChildFile ("Material/__MACOSX").exists(), "material: se saca en la carpeta de la sesion, sin basura");
        ver (te::getAudioTracks (*studio.getEdit()).size() > 0, "material: y se reparte");

        // --- Solo audios: por su carpeta, y con TC a su sitio
        auto sueltos = dir.getChildFile ("Sueltos");
        escribir (sueltos.getChildFile ("Musica/uno.wav"), 4.0, [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); });
        sueltos.getChildFile ("Narracion").createDirectory();
        escribirBwf (sueltos.getChildFile ("Narracion/dos.wav"), (juce::int64) 48000 * 12);
        Intake::look (sueltos, c);
        resumen = {};
        ver (studio.createSession ("Solo audios", "vacia", "25", 0).wasOk(), "material: sesion para audios sueltos");
        IntakeUi::bring (ctx, c, "General", h);
        ver (hasta ([&] { return resumen.isNotEmpty(); }), "material: los audios terminan", resumen);
        auto loc = pista ("Narracion"), mus = pista ("Musica");       // en una sesion vacia, con el nombre de su carpeta: nada de pistas de promo (0.73.2)
        ver (loc != nullptr && mus != nullptr && loc->getClips().size() == 1 && mus->getClips().size() == 1, "material: cada audio, a la pista de su carpeta", resumen);
        if (loc != nullptr && ! loc->getClips().isEmpty())
            ver (std::abs (loc->getClips()[0]->getPosition().getStart().inSeconds() - 12.0) < 0.05, "material: el que lleva TC, a su TC", juce::String (loc->getClips()[0]->getPosition().getStart().inSeconds()));

        // --- Nada se queda fuera (0.58)
        ver (Intake::likeness ("Spot_20_v2.aaf", "spot 20 FINAL.mov") > 0.6 && Intake::likeness ("spot_20.aaf", "spot_10.mov") < Intake::likeness ("spot_20.aaf", "spot_20s_ref.mov") && Intake::likeness (u ("Campaña.aaf"), "campana.mov") > 0.99
              && Intake::likeness ("uno.aaf", "dos.mov") == 0.0, "nada fuera: lo que se parecen dos nombres");
        {
            using P = Intake::Piece;
            auto dice = [] (const std::vector<Intake::Match>& r) { juce::String s; for (auto& m : r) s << m.video << (m.doubt.isEmpty() ? "" : "?") << " "; return s.trim(); };
            ver (dice (Intake::match ({ P { "a20.aaf", 20.0, {} }, P { "a10.aaf", 10.0, {} } }, { P { "a10.mov", 10.2, {} }, P { "a20.mov", 20.0, {} } })) == "1 0", "nada fuera: por nombre y duracion");
            ver (dice (Intake::match ({ P { "a.aaf", 20.0, {} }, P { "b.aaf", 10.0, {} } }, { P { "x.mov", 10.0, {} }, P { "y.mov", 20.0, {} } })) == "1? 0?", "nada fuera: solo por duracion, y avisa");
            ver (dice (Intake::match ({ P { "a.aaf", 20.0, {} }, P { "b.aaf", 20.0, {} } }, { P { "x.mov", 20.0, {} }, P { "y.mov", 20.0, {} } })) == "0? 1?", "nada fuera: iguales, por orden y avisa");
            ver (dice (Intake::match ({ P { "a.aaf", 20.0, "x.mov" }, P { "b.aaf", 20.0, {} } }, { P { "b.mov", 20.0, {} }, P { "x.mov", 90.0, {} } })) == "1 0", "nada fuera: el que nombra el AAF, manda");
            ver (dice (Intake::match ({ P { "a.aaf", 20.0, {} }, P { "b.aaf", 20.0, {} } }, { P { "b.mov", 20.0, {} } })) == "-1 0", "nada fuera: un AAF sin video");
            ver (dice (Intake::match ({ P { "a.aaf", 20.0, {} } }, { P { "otra.mov", 90.0, {} } })) == "0?", "nada fuera: uno y uno que no se parecen: se pone y avisa");
        }

        auto comprimir = [&] (const juce::File& carpeta)
        {
            auto z = carpeta.getSiblingFile (carpeta.getFileName() + ".zip");
            juce::ZipFile::Builder b;
            for (const auto& f : juce::RangedDirectoryIterator (carpeta, true)) b.addFile (f.getFile(), 5, f.getFile().getRelativePathFrom (carpeta).replaceCharacter ('\\', '/'));
            { juce::FileOutputStream s (z); b.writeToStream (s, nullptr); }
            carpeta.deleteRecursively();        // la crea esta prueba
            return z;
        };
        auto traer = [&] (const juce::File& zipDe, const char* nombre)
        {
            resumen = {};
            Intake::Contents x;
            Intake::look (zipDe, x);
            studio.createSession (nombre, "spot", "25", 0);
            IntakeUi::bring (ctx, x, "General", h);
            const bool bien = hasta ([&] { return resumen.isNotEmpty(); });
            std::printf ("       --- %s\n%s\n", nombre, resumen.toRawUTF8());
            return bien;
        };
        auto marcador = [&] (const char* n) { for (auto k : Markers::getAll (*studio.getEdit())) if (k->getName() == n) return Markers::timeOf (*k); return -1.0; };
        auto video = [&] (const char* n) { for (auto& k : Video::clips (*studio.getEdit())) if (Video::fileOf (*studio.getEdit(), k).getFileName() == n) return k.start(); return -1.0; };
        const auto spot20 = datos.getChildFile ("aaf/PR_Fades.aaf"), spot10 = datos.getChildFile ("aaf/PR_Audio_Levels-noBTM.aaf");     // 21,5 s y 10,9 s
        auto tono = [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); };

        {
            auto k = dir.getChildFile ("Dos piezas");
            k.getChildFile ("AAF").createDirectory();
            spot20.copyFileTo (k.getChildFile ("AAF/pieza_20.aaf"));
            spot10.copyFileTo (k.getChildFile ("AAF/pieza_10.aaf"));
            videoDe (k.getChildFile ("Video/pieza 20 ref.mov"), 21.5);
            videoDe (k.getChildFile ("Video/pieza 10 ref.mov"), 10.9);
            escribir (k.getChildFile ("Totales/totales_doblados.wav"), 5.0, tono);
            k.getChildFile ("proyecto.prproj").replaceWithText ("nada");
            const auto z1 = comprimir (k);
            ver (traer (z1, "Dos AAF"), "nada fuera: dos AAF, dos videos y un audio");
            auto& e = *studio.getEdit();
            const double uno = marcador ("pieza_20"), dos = marcador ("pieza_10");       // desde 0.62, primero la mas larga
            ver (uno == 0.0 && dos >= 25.0 && dos < 26.1, "nada fuera: un marcador por AAF, separados", juce::String (uno) + " " + juce::String (dos));
           #if TXS_FFMPEG
            ver (video ("pieza 20 ref.mov") == uno && std::abs (video ("pieza 10 ref.mov") - dos) < 0.001, "nada fuera: cada video, con su AAF", juce::String (video ("pieza 10 ref.mov")) + " " + juce::String (video ("pieza 20 ref.mov")));
           #endif
            int compartidas = 0, antes = 0, luego = 0;
            juce::StringArray nombres;
            for (auto t : te::getAudioTracks (e))
            {
                nombres.add (t->getName());
                int a1 = 0, a2 = 0;
                if (t->getName() != "totales_doblados")
                    for (auto c1 : t->getClips()) (c1->getPosition().getStart().inSeconds() < dos - 1.0 ? a1 : a2)++;
                antes += a1; luego += a2;
                compartidas += a1 > 0 && a2 > 0 ? 1 : 0;
            }
            auto repetidas = nombres; repetidas.removeDuplicates (true);
            ver (antes > 0 && luego > 0 && compartidas > 0 && repetidas.size() == nombres.size(), "nada fuera: comparten las pistas de la plantilla", juce::String (antes) + " " + juce::String (luego) + " | " + nombres.joinIntoString (", "));
            auto t = pista ("totales_doblados");
            ver (t != nullptr && t->isMuted (false) && t->getClips().size() == 1 && t->getClips()[0]->getPosition().getStart().inSeconds() == 0.0 && t->getColour() == Intake::spareColour,
                 "nada fuera: el audio suelto, en su pista, al inicio, en silencio y en color de aviso");
            ver (resumen.contains ("pieza_10.aaf") && resumen.contains ("pieza_20.aaf") && resumen.contains ("pieza 20 ref.mov") && resumen.contains ("totales_doblados") && resumen.contains ("proyecto.prproj") && ! resumen.contains ("Comprueba que"),
                 "nada fuera: el resumen lo dice todo, y sin dudas que no hay");
            ver (studio.getSessionFile().getSiblingFile (u ("Resumen de la importación.txt")).loadFileAsString().contains ("totales_doblados"), "nada fuera: y queda escrito");
            main.resized();
            commands.invokeDirectly (Cmd::zoomToFit, false);
            esperar (400);
            foto (main, "93-dos-aaf.png");
        }
        {
            auto k = dir.getChildFile ("Video de mas");
            k.createDirectory();
            spot10.copyFileTo (k.getChildFile ("pieza_10.aaf"));
            videoDe (k.getChildFile ("pieza_10.mov"), 10.9);
            videoDe (k.getChildFile ("cabecera.mov"), 6.0);
            const auto z2 = comprimir (k);
            ver (traer (z2, "Video sin AAF"), "nada fuera: un video sin AAF");
           #if TXS_FFMPEG
            ver (video ("pieza_10.mov") == 0.0 && video ("cabecera.mov") >= 15.0 && marcador ("cabecera") == video ("cabecera.mov"), "nada fuera: detras de lo demas, con su marcador", juce::String (video ("cabecera.mov")));
            ver (resumen.contains (u ("cabecera.mov no es de ningún AAF")), "nada fuera: y lo dice");
           #endif
        }
        {
            auto k = dir.getChildFile ("Otros nombres");
            k.createDirectory();
            spot20.copyFileTo (k.getChildFile ("secuencia A.aaf"));
            spot10.copyFileTo (k.getChildFile ("secuencia B.aaf"));
            videoDe (k.getChildFile ("render_0001.mov"), 10.9);
            videoDe (k.getChildFile ("render_0002.mov"), 21.5);
            const auto z3 = comprimir (k);
            ver (traer (z3, "Otros nombres"), "nada fuera: nombres que no coinciden");
           #if TXS_FFMPEG
            ver (video ("render_0002.mov") == marcador ("secuencia A") && std::abs (video ("render_0001.mov") - marcador ("secuencia B")) < 0.001, "nada fuera: se emparejan por la duracion");
            ver (resumen.contains ("Comprueba que") && resumen.contains (u ("la duración coincide, pero el nombre no")), "nada fuera: y pide comprobarlo");
           #endif
        }
        {
            auto k = dir.getChildFile ("AAF roto");
            k.createDirectory();
            k.getChildFile ("roto.aaf").replaceWithText ("no es un AAF");
            spot10.copyFileTo (k.getChildFile ("sano.aaf"));
            videoDe (k.getChildFile ("pieza.mov"), 6.0);
            videoDe (k.getChildFile ("pieza dos.mov"), 7.0);
            escribir (k.getChildFile ("voz/01.wav"), 2.0, tono);
            escribir (k.getChildFile ("musica/01.wav"), 3.0, tono);
            k.getChildFile ("vacio.wav").replaceWithText ("nada");
            const auto z4 = comprimir (k);
            ver (traer (z4, "AAF roto"), "nada fuera: con un AAF roto y un audio roto");
            int sueltas = 0;
            for (auto t : te::getAudioTracks (*studio.getEdit())) sueltas += t->getColour() == Intake::spareColour && t->isMuted (false) ? t->getClips().size() : 0;
            ver (sueltas == 2 && resumen.contains ("roto.aaf") && resumen.contains ("vacio.wav"), "nada fuera: entra lo demas y dice lo que no se puede leer", juce::String (sueltas));
           #if TXS_FFMPEG
            ver (Video::clips (*studio.getEdit()).size() == 2, "nada fuera: y los dos videos");
           #endif
        }

        // --- Lo que no vale
        auto vacia = dir.getChildFile ("Vacia");
        vacia.createDirectory();
        auto malo = dir.getChildFile ("malo.zip");
        malo.replaceWithText ("no es un zip");
        ver (Intake::look (vacia, c).failed() && Intake::look (malo, c).failed() && Intake::look (dir.getChildFile ("tono.wav"), c).failed(), "material: una carpeta vacia, un zip roto y otra cosa se rechazan");
        Intake::look (zip, z);
        ver (Intake::unpack (z, dir.getChildFile ("Cancelado"), [] (double) { return false; }).failed() && ! dir.getChildFile ("Cancelado").exists(), "material: al cancelar no deja nada");

        studio.closeSession();
        foto (main, "92-inicio-carpeta.png");
        esperar (100);
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos == 0 ? 0 : 1;
}
