// Pruebas de las plantillas de sesion (0.19.0): pistas, grupos, carpetas, envios y ducking listo para usar.
#include "Tarjeta.h"
#include "engine/Automation.h"
#include "engine/Basics.h"
#include "engine/ClipGain.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/MeterTapPlugin.h"
#include "Retraso.h"
#include "engine/Listen.h"
#include "engine/Routing.h"
#include "engine/Stems.h"
#include "engine/TrackFamily.h"
#include "engine/TrackGroups.h"
#include "engine/TrackMatch.h"
#include "engine/SessionTimecode.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
#include "PlantillasSumas.h"
}

int pruebasPlantillas()
{
    te::Engine engine ("TxSound Studio Pruebas Plantillas", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<AutoMutePlugin>();
    Solo::install();
    engine.getPluginManager().createBuiltInType<MeterTapPlugin>();
    engine.getPluginManager().createBuiltInType<RetrasoPlugin>();
    Basics::install (engine.getPluginManager());
    auto& conocidos = engine.getPluginManager().knownPluginList;
    conocidos.clear();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-plantillas") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    auto T8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto pista = [&] (te::Edit& e, const char* n) -> te::AudioTrack*
    {
        for (auto t : te::getAudioTracks (e)) if (t->getName() == T8 (n)) return t;
        return nullptr;
    };
    auto salida = [] (te::AudioTrack* t) { return t != nullptr ? Routing::currentOutput (*t).label : juce::String ("(no esta)"); };
    int n = 0;
    auto nueva = [&] (const char* id, juce::String& aviso)
    {
        auto e = te::createEmptyEdit (engine, dir.getChildFile (juce::String (id) + juce::String (++n) + ".txstudio"));
        e->playInStopEnabled = true;
        aviso = Templates::apply (*e, id);
        return e;
    };

    // Todas: se crean enteras, sin bucles, se guardan y se vuelven a abrir igual
    for (auto& t : Templates::getAll())
    {
        juce::String aviso;
        auto e = nueva (t.id.toRawUTF8(), aviso);
        auto pistas = te::getAudioTracks (*e);
        const int extra = t.ducking.track.isNotEmpty() ? 1 : 0;
        bool bien = pistas.size() == (int) t.tracks.size() + extra;

        for (auto& d : t.tracks)
        {
            auto p = pista (*e, d.name.toRawUTF8());
            bien = bien && p != nullptr
                    && Folders::isFolder (*p) == (d.type == Templates::Type::folder)
                    && Routing::isFx (*p) == (d.type == Templates::Type::fx)
                    && Routing::isGroup (*p) == (d.type == Templates::Type::group || d.type == Templates::Type::folder)
                    && (! Routing::isSourceTrack (*p) || TrackHelpers::isStereo (*p) == (d.type == Templates::Type::stereo))
                    && (d.heard == Templates::TrackDef::Heard::listen ? Listen::is (*p) : d.heard == Templates::TrackDef::Heard::none ? Routing::isNoOutput (*p) : salida (p) == (d.into.isNotEmpty() ? d.into : juce::String ("Master")))
                    && (d.into.isEmpty() || ! Folders::isFolder (*pista (*e, d.into.toRawUTF8())) || Folders::parentOf (*p) == pista (*e, d.into.toRawUTF8()))
                    && std::abs (p->getVolumePlugin()->getPan() - d.pan) < 0.01f && (d.level > -90.0f ? std::abs (p->getVolumePlugin()->getVolumeDb() - d.level) < 0.1f : p->getVolumePlugin()->getVolumeDb() < -90.0f)
                    && (d.sendTo.isEmpty() || (Routing::getSends (*p).size() >= 1 && Routing::sendDestination (*Routing::getSends (*p)[0]) == pista (*e, d.sendTo.toRawUTF8())
                                                && std::abs (Routing::getSends (*p)[0]->getGainDb() - d.sendDb) < 0.1f));
        }

        ver (bien, "plantilla completa: pistas, tipos, salidas y envios", t.name + ", " + juce::String (pistas.size()));
        ver (! e->getUndoManager().canUndo(), "y deshacer no la desmonta", t.name);
        te::EditFileOperations (*e).save (true, true, false);
        auto otra = te::loadEditFromFile (engine, e->editFileRetriever());
        auto p2 = te::getAudioTracks (*otra);
        bool igual = p2.size() == pistas.size();
        for (int i = 0; igual && i < p2.size(); ++i) igual = p2[i]->getName() == pistas[i]->getName() && salida (p2[i]) == salida (pistas[i]);
        ver (igual, "se guarda y se abre igual", t.name);
        ver (aviso.isNotEmpty() == (extra > 0), "sin Ducker lo dice, y solo donde hace falta", t.name);
        ver (Templates::describe (t).isNotEmpty() != t.tracks.empty(), "la pantalla de inicio la describe", t.name);
    }

    // Mezcla: los efectos, al 100 % y con el fader abajo: al abrir no suena nada procesado
    {
        juce::String aviso;
        auto e = nueva ("mezcla", aviso);
        Solo::Watcher solos (*e);
        respira();
        auto r = pista (*e, "Voz reverb")->pluginList.getPluginsOfType<BasicReverb>().getFirst();
        auto d = pista (*e, "Voz delay")->pluginList.getPluginsOfType<BasicDelay>().getFirst();
        auto c = pista (*e, "Batería paralelo")->pluginList.getPluginsOfType<BasicCompressor>().getFirst();
        ver (r != nullptr && r->get ("mix") == 100.0f && d != nullptr && d->get ("mix") == 100.0f && c != nullptr && c->get ("mix") == 100.0f, "mezcla: los efectos, solo la senal con efecto");
        ver (Folders::contents (*pista (*e, "Batería")).size() == 14 && Folders::contents (*pista (*e, "Voces")).size() == 5, "mezcla: cada instrumento, en su carpeta con sus efectos");
        ver (std::abs (pista (*e, "Batería room corta")->pluginList.getPluginsOfType<BasicReverb>().getFirst()->get ("decay") - 0.45f) < 0.01f, "mezcla: la room de la bateria es corta");

        const auto w = escribirSeno (dir.getChildFile ("mezcla.wav"));
        auto caja = pista (*e, "Caja arriba");
        caja->insertWaveClip ("c", w, { { seg (0.0), seg (1.0) }, {} }, false);
        auto con = mezcla (*e, dir.getChildFile ("con.wav"), 0.0, 1.5);
        for (auto* s : Routing::getSends (*caja)) s->setMute (true);
        auto sin = mezcla (*e, dir.getChildFile ("sin.wav"), 0.0, 1.5);
        float dif = 0.0f;
        for (int i = 0; i < juce::jmin (con.getNumSamples(), sin.getNumSamples()); ++i) dif = juce::jmax (dif, std::abs (con.getSample (0, i) - sin.getSample (0, i)));
        ver (nivel (sin, 0.2, 0.8) > 0.05f && dif < 1.0e-5f, "mezcla: al abrir, los efectos no se oyen", juce::String (dif, 7));
        for (auto* s : Routing::getSends (*caja)) s->setMute (false);
        pista (*e, "Batería room corta")->getVolumePlugin()->setVolumeDb (0.0f);
        ver (nivel (mezcla (*e, dir.getChildFile ("room.wav"), 0.0, 1.5), 1.02, 1.2) > 0.001f, "mezcla: subiendo un fader, si");
    }

    // Banda
    {
        juce::String aviso;
        auto e = nueva ("banda", aviso);
        Solo::Watcher solos (*e);
        respira();
        auto grupos = TrackGroups::list (*e);
        ver (grupos.size() == 2 && TrackGroups::members (*e, grupos[0].id).size() == 2 && TrackGroups::members (*e, grupos[1].id).contains (pista (*e, "Room R")), "banda: OH y Room, enlazados por parejas", juce::String ((int) grupos.size()));
        auto eco = pista (*e, "Reverb de escucha");
        ver (Routing::sendDestination (*Routing::getSends (*pista (*e, "Voz condensador")).getFirst()) == eco && Listen::is (*eco), "banda: la voz va a la reverb de la escucha");
        const auto w = escribirSeno (dir.getChildFile ("banda.wav"));
        for (auto* n : { "Referencia", "Claqueta" }) pista (*e, n)->insertWaveClip ("r", w, { { seg (0.0), seg (1.0) }, {} }, false);
        ver (nivel (mezcla (*e, dir.getChildFile ("ref.wav"), 0.0, 1.0), 0.2, 0.8) == 0.0f, "banda: la referencia y la claqueta no llegan a la mezcla");
        pista (*e, "Voz dinámico")->insertWaveClip ("v", w, { { seg (0.0), seg (1.0) }, {} }, false);
        const auto b = mezcla (*e, dir.getChildFile ("voz.wav"), 0.0, 2.0);
        ver (nivel (b, 0.2, 0.8) > 0.05f && nivel (b, 1.05, 1.9) == 0.0f, "banda: la reverb de la escucha no se exporta", juce::String (nivel (b, 1.05, 1.9), 6));
    }

    // Spot
    {
        juce::String aviso;
        auto e = nueva ("spot", aviso);
        juce::StringArray nombres;
        for (auto t : te::getAudioTracks (*e)) nombres.add (t->getName());
        ver (nombres.joinIntoString (",") == T8 ("Totales,Totales 2,Totales VO,Locución,Locución versiones,Locución de referencia,Efectos,Efectos 2,Música,Música 2,Stems,Stem Totales,Stem Locución,Stem Efectos,Stem Música,Stem Música sin ducking,Llave"),
             "spot: pistas en su orden", nombres.joinIntoString (","));
        auto llave = pista (*e, "Llave");
        ver (llave != nullptr && Routing::isKeyOnly (*llave) && Routing::reaches (*pista (*e, "Locución"), *llave) && Routing::reaches (*pista (*e, "Totales 2"), *llave)
              && ! Routing::reaches (*pista (*e, "Música"), *llave) && ! Routing::reaches (*pista (*e, "Efectos"), *llave), "spot: Locucion y Totales mandan al bus de llave");
        ver (Templates::getLoudnessTarget (*e) == -23.0f && aviso.contains ("TxSound Ducker") && aviso.contains ("Llave"), "sin Ducker: -23 LUFS y explica como ponerlo");
        ver (Exporter::stems (*e).size() == 5, "spot: «Stems» marca los cinco, no la carpeta", juce::String (Exporter::stems (*e).size()));

        // Una capa nueva sale por el mismo stem que sus hermanas
        auto otra = TrackHelpers::addAudioTrack (*e, true, TrackFamily::nextName (*e, "Efectos"));
        TrackFamily::settle (*otra, "Efectos");
        ver (otra->getName() == "Efectos 3" && salida (otra) == "Stem Efectos" && te::getAudioTracks (*e).indexOf (otra) == te::getAudioTracks (*e).indexOf (pista (*e, "Efectos 2")) + 1, "capa nueva: a su stem y debajo de las suyas", otra->getName() + " " + salida (otra));
        auto familia = [&] (const char* que) { juce::StringArray s; for (auto* t : TrackFamily::of (*e, T8 (que))) s.add (t->getName()); return s.joinIntoString (","); };
        ver (familia ("Loc referencia") == T8 ("Locución de referencia") && familia ("Totales") == "Totales,Totales 2" && familia ("TOT VO") == "Totales VO" && familia ("LOC") == T8 ("Locución") && familia ("FX") == "Efectos,Efectos 2,Efectos 3",
             "familias: cada destino del reparto encuentra sus pistas", familia ("Loc referencia") + " / " + familia ("Totales") + " / " + familia ("TOT VO") + " / " + familia ("LOC") + " / " + familia ("FX"));
        ver (TrackFamily::isLowered (*pista (*e, "Totales VO")) && ! TrackFamily::isLowered (*pista (*e, "Totales")), "Totales VO: ya baja con su fader");
    }

    // Importar por el nombre, en cada una
    {
        const std::vector<std::pair<const char*, std::vector<std::pair<const char*, const char*>>>> casos {
            { "spot", { { "TOT SP 20.wav", "Totales" }, { "SOTS_2.wav", "Totales 2" }, { "TOT_VO.wav", "Totales VO" }, { "LOC 20.wav", "Locución" }, { "LOC VERSIONES.wav", "Locución versiones" }, { "LOC REF.wav", "Locución de referencia" },
                        { "SFX 1.wav", "Efectos" }, { "FX 2.wav", "Efectos 2" }, { "MUS.wav", "Música" }, { "Music 2.wav", "Música 2" } } },
            { "cuna", { { "Totales.wav", "Totales" }, { "VO.wav", "Locución" }, { "LOC VERSIONES.wav", "Locución versiones" }, { "EFECTOS.wav", "Efectos" }, { "musica cuña.wav", "Música" } } },
            { "banda", { { "Kick In.wav", "Bombo in" }, { "Kick Out.wav", "Bombo out" }, { "Snare Top.wav", "Caja arriba" }, { "SNR_BTM.wav", "Caja abajo" }, { "HH.wav", "Hi-hat" }, { "Tom 1.wav", "Tom 1" }, { "Tom 2.wav", "Tom 2" }, { "Floor Tom.wav", "Tom base" },
                         { "OH_L.wav", "OH L" }, { "OH_R.wav", "OH R" }, { "Room L.wav", "Room L" }, { "Room R.wav", "Room R" }, { "Bass DI.wav", "Bajo DI" }, { "Bass On Axis.wav", "Bajo on axis" }, { "GTR 1 DI.wav", "Guitarra 1 DI" }, { "Gtr1 Off Axis.wav", "Guitarra 1 off axis" },
                         { "GTR 2 On Axis.wav", "Guitarra 2 on axis" }, { "Keys.wav", "Teclados" }, { "Vox Dyn.wav", "Voz dinámico" }, { "Vox Cond.wav", "Voz condensador" }, { "BVs Dyn.wav", "Coros dinámico" }, { "Coros cond.wav", "Coros condensador" }, { "Maqueta.wav", "Referencia" }, { "Click.wav", "Claqueta" } } },
            { "mezcla", { { "Kick In.wav", "Bombo in" }, { "Snare Bottom.wav", "Caja abajo" }, { "Bajo off axis.wav", "Bajo off axis" }, { "Guitarra 2 DI.wav", "Guitarra 2 DI" }, { "Teclados.wav", "Teclados" }, { "Voz condensador.wav", "Voz condensador" } } },
            { "podcast", { { "Voz 1.wav", "Voz 1" }, { "Voice 2.wav", "Voz 2" }, { "FX 1.wav", "Efectos 1" }, { "Musica 2.wav", "Música 2" }, { "Otros 1.wav", "Otros 1" } } },
            { "documental", { { "Narrador.wav", "Narración" }, { "ITV 1.wav", "Entrevista 1" }, { "Entrevista 2.wav", "Entrevista 2" }, { "Sonido directo.wav", "Sonido directo" }, { "AMB.wav", "Ambientes" }, { "SFX 2.wav", "Efectos 2" }, { "MUS 1.wav", "Música 1" } } },
            { "programa", { { "LOC.wav", "Locutor" }, { "Dialogo 1.wav", "Diálogos 1" }, { "DX 3.wav", "Diálogos 3" }, { "TOT 2.wav", "Totales 2" }, { "Ambiente 1.wav", "Ambientes 1" }, { "Music 2.wav", "Música 2" } } } };
        for (auto& [id, archivos] : casos)
        {
            juce::String aviso, mal;
            auto e = nueva (id, aviso);
            std::vector<TrackMatch::Source> s;
            for (auto& a : archivos) s.push_back ({ dir.getChildFile (T8 (a.first)), 1, 1.0 });
            const auto filas = TrackMatch::propose (*e, s);
            for (auto& a : archivos)
                for (auto& f : filas)
                    for (auto& x : f.files)
                        if (x.file.getFileName() == T8 (a.first))
                            if (auto* t = te::findTrackForID (*e, f.track); t == nullptr || t->getName() != T8 (a.second)) mal << " " << T8 (a.first) << "->" << (t != nullptr ? t->getName() : juce::String ("nueva"));
            ver (mal.isEmpty(), "importar por el nombre acierta con las pistas de la plantilla", juce::String (id) + mal);
        }
    }

    // Con el Ducker de verdad, si esta instalado: la musica baja con la locucion y con los totales, sin tocar nada
    const juce::File vst ("C:\\Program Files\\Common Files\\VST3\\TxSound Ducker.vst3");
    {
        juce::VST3PluginFormat f;
        juce::OwnedArray<juce::PluginDescription> d;
        if (vst.exists()) f.findAllTypesForFile (d, vst.getFullPathName());
        for (auto x : d) conocidos.addType (*x);
    }

    if (Templates::findDucker (engine) != nullptr)
    {
        sumas (engine, dir, nueva);
        for (auto [id, voces, bus] : { std::tuple ("spot", juce::StringArray { T8 ("Locución"), "Totales" }, "Stem Música"), { "podcast", juce::StringArray { "Voz 1", "Voz 2" }, "Stem Música" }, { "cuna", juce::StringArray { T8 ("Locución"), "Totales" }, "Música" } })
        {
            juce::String aviso;
            auto e = nueva (id, aviso);
            Solo::Watcher solos (*e);
            auto mus = pista (*e, bus);
            auto donde = pista (*e, juce::String (id) == "podcast" ? "Música 1" : "Música");
            auto ducker = TrackHelpers::getInserts (mus->pluginList).getFirst();
            ver (aviso.isEmpty() && ducker != nullptr && ducker->getName().contains ("Ducker") && Sidechain::source (*ducker) == pista (*e, "Llave"), "Ducker en Musica con la llave puesta", juce::String (id) + " " + aviso);
            ver (ducker != nullptr && ducker->getNumWires() == 4, "con sus cuatro conexiones", juce::String (ducker != nullptr ? ducker->getNumWires() : -1));

            const auto w = escribirSeno (dir.getChildFile (juce::String (id) + ".wav"));      // 1 s
            for (int i = 0; i < 6; ++i) donde->insertWaveClip ("m", w, { { seg (i), seg (i + 1) }, {} }, false);
            pista (*e, voces[0].toRawUTF8())->insertWaveClip ("v", w, { { seg (1.0), seg (2.0) }, {} }, false);
            pista (*e, voces[1].toRawUTF8())->insertWaveClip ("v", w, { { seg (4.0), seg (5.0) }, {} }, false);

            // La musica sola, por su pista: exportada como pista suelta
            Exporter::Job j;
            j.what = Exporter::What::range;
            j.start = 0.0; j.end = 6.0;
            j.mix = false;
            j.tracks.add (mus->itemID);
            j.folder = dir.getChildFile (juce::String ("exp-") + id);
            j.replace = true;
            const auto r = Exporter::run (*e, j);
            auto hechos = j.folder.findChildFiles (juce::File::findFiles, true, "*.wav");
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> lector (hechos.isEmpty() ? nullptr : fm.createReaderFor (hechos[0]));
            auto nivel = [&] (double t)
            {
                juce::AudioBuffer<float> b (2, 9600);
                b.clear();
                if (lector != nullptr) lector->read (&b, 0, 9600, (juce::int64) (t * lector->sampleRate), true, true);
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, 9600));
            };
            const float sola = nivel (0.4), v1 = nivel (1.6), medio = nivel (3.6), v2 = nivel (4.6);
            ver (r.ok && std::abs (sola - v1 - 10.0f) < 2.0f && std::abs (sola - v2 - 10.0f) < 2.0f && std::abs (sola - medio) < 1.0f,
                 "la musica baja 10 dB con cada voz y vuelve", juce::String (id) + ": " + juce::String (sola, 1) + " / " + juce::String (v1, 1) + " / " + juce::String (medio, 1) + " / " + juce::String (v2, 1));

            te::EditFileOperations (*e).save (true, true, false);
            auto otra = te::loadEditFromFile (engine, e->editFileRetriever());
            auto d2 = TrackHelpers::getInserts (pista (*otra, bus)->pluginList).getFirst();
            ver (d2 != nullptr && Sidechain::source (*d2) == pista (*otra, "Llave"), "y al volver a abrir sigue puesta", id);
        }
    }
    else
    {
        std::printf ("       (Ducker no instalado: sin probar)\n");
    }

    conocidos.clear();
    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    dir.deleteRecursively();
    return fallos;
}
