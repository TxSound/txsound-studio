// Pruebas de las plantillas de sesion (0.19.0): pistas, grupos, carpetas, envios y ducking listo para usar.
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/ClipGain.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/MeterTapPlugin.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"

using namespace txs;

int pruebasPlantillas()
{
    te::Engine engine ("TxSound Studio Pruebas Plantillas", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<MeterTapPlugin>();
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
                    && salida (p) == (d.into.isNotEmpty() ? d.into : juce::String ("Master"))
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

    // Mezcla: reverb y delay al 100 % de efecto (sin senal directa)
    {
        juce::String aviso;
        auto e = nueva ("mezcla", aviso);
        auto r = pista (*e, "Reverb")->pluginList.getPluginsOfType<BasicReverb>().getFirst();
        auto d = pista (*e, "Delay")->pluginList.getPluginsOfType<BasicDelay>().getFirst();
        ver (r != nullptr && r->get ("mix") == 100.0f && d != nullptr && d->get ("mix") == 100.0f, "reverb y delay, solo la senal con efecto");
        ver (Folders::contents (*pista (*e, "Batería")).size() == 3 && Folders::contents (*pista (*e, "Voces")).size() == 2, "bateria y voces, en sus carpetas");
    }

    // Spot de TV
    {
        juce::String aviso;
        auto e = nueva ("spot", aviso);
        juce::StringArray nombres;
        for (auto t : te::getAudioTracks (*e)) nombres.add (t->getName());
        ver (nombres.joinIntoString (",") == T8 ("Totales,Locución,Efectos,Música,Stem Voces,Stem Efectos,Stem Música,Llave"), "spot: pistas en su orden", nombres.joinIntoString (","));
        auto llave = pista (*e, "Llave");
        ver (llave != nullptr && Routing::isKeyOnly (*llave) && Routing::reaches (*pista (*e, "Locución"), *llave) && Routing::reaches (*pista (*e, "Totales"), *llave)
              && ! Routing::reaches (*pista (*e, "Música"), *llave) && ! Routing::reaches (*pista (*e, "Efectos"), *llave), "spot: Locucion y Totales mandan al bus de llave");
        ver (Templates::getLoudnessTarget (*e) == -23.0f && aviso.contains ("TxSound Ducker") && aviso.contains ("Llave"), "sin Ducker: -23 LUFS y explica como ponerlo");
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
        for (auto [id, voces] : { std::pair ("spot", juce::StringArray { T8 ("Locución"), "Totales" }), { "podcast", juce::StringArray { "Locutor 1", "Locutor 2" } } })
        {
            juce::String aviso;
            auto e = nueva (id, aviso);
            Solo::Watcher solos (*e);
            auto mus = pista (*e, "Música");
            auto ducker = TrackHelpers::getInserts (mus->pluginList).getFirst();
            ver (aviso.isEmpty() && ducker != nullptr && ducker->getName().contains ("Ducker") && Sidechain::source (*ducker) == pista (*e, "Llave"), "Ducker en Musica con la llave puesta", juce::String (id) + " " + aviso);
            ver (ducker != nullptr && ducker->getNumWires() == 4, "con sus cuatro conexiones", juce::String (ducker != nullptr ? ducker->getNumWires() : -1));

            const auto w = escribirSeno (dir.getChildFile (juce::String (id) + ".wav"));      // 1 s
            for (int i = 0; i < 6; ++i) mus->insertWaveClip ("m", w, { { seg (i), seg (i + 1) }, {} }, false);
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
            auto d2 = TrackHelpers::getInserts (pista (*otra, "Música")->pluginList).getFirst();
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
