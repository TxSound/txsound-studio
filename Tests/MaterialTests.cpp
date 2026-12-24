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
            juce::PNGImageFormat().writeImageToStream (que.createComponentSnapshot (que.getLocalBounds()), s);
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
            ver (Routing::currentOutput (*loc).label == u ("Stem Voces"), "plantillas: y sus salidas", Routing::currentOutput (*loc).label);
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
            ver (resumen.contains ("tema.wav") && resumen.contains ("guion.pdf"), "material: dice lo que no ha puesto y donde esta el documento", resumen);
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
        auto loc = pista ("Locución"), mus = pista ("Música");
        ver (loc != nullptr && mus != nullptr && loc->getClips().size() == 1 && mus->getClips().size() == 1, "material: cada audio, a la pista de su carpeta", resumen);
        if (loc != nullptr && ! loc->getClips().isEmpty())
            ver (std::abs (loc->getClips()[0]->getPosition().getStart().inSeconds() - 12.0) < 0.05, "material: el que lleva TC, a su TC", juce::String (loc->getClips()[0]->getPosition().getStart().inSeconds()));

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
