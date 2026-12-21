// Pruebas del bloque «imprescindible» (0.7.0): llave (sidechain), solos, polaridad, tramos y nivel de un clip.
#include "Tarjeta.h"
#include "engine/ClipLevel.h"
#include "engine/ClipOps.h"
#include "engine/Folders.h"
#include "engine/NewTracks.h"
#include "engine/Routing.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
bool casi (double a, double b, double e)            { return std::abs (a - b) <= e; }

/** Plugin con llave: deja en la salida lo que entra por ella, y suma su propia entrada muy baja (0,1). */
struct LlavePlugin : te::Plugin
{
    explicit LlavePlugin (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~LlavePlugin() override                             { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txprueballave";
    juce::String getName() const override               { return "Llave"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Llave"; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    int getNumOutputChannelsGivenInputs (int) override  { return 2; }
    void getChannelNames (juce::StringArray* in, juce::StringArray* out) override
    {
        if (in != nullptr) in->addArray ({ "L", "R", "Llave L", "Llave R" });
        if (out != nullptr) out->addArray ({ "L", "R" });
    }
    void applyToBuffer (const te::PluginRenderContext& rc) override
    {
        auto& b = *rc.destBuffer;
        for (int c = 0; c < juce::jmin (2, b.getNumChannels()); ++c)
        {
            b.applyGain (c, rc.bufferStartSample, rc.bufferNumSamples, 0.1f);
            if (b.getNumChannels() >= 4)
                b.addFrom (c, rc.bufferStartSample, b, c + 2, rc.bufferStartSample, rc.bufferNumSamples);
        }
    }
};
}

int pruebasMezcla()
{
    te::Engine engine ("TxSound Studio Pruebas Mezcla", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<LlavePlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txstudio-pruebas-mezcla", {});
    dir.createDirectory();

    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Mezcla.txstudio"));
        auto& e = *edit;
        for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
        auto mus = TrackHelpers::addAudioTrack (e, true, "Musica"), voz = TrackHelpers::addAudioTrack (e, false, "Voz"), otra = TrackHelpers::addAudioTrack (e, false, "Otra");
        Solo::Watcher watcher (e);
        // La musica suena todo el rato a 0,1; la voz, de 1 a 2 s a 0,2
        auto wMus = escribir (dir.getChildFile ("mus.wav"), 4.0, [] (double) { return 0.1f; });
        auto wVoz = escribir (dir.getChildFile ("voz.wav"), 4.0, [] (double t) { return t >= 1.0 && t < 2.0 ? 0.2f : 0.0f; });
        mus->insertWaveClip ("mus", wMus, { { seg (0), seg (4) }, {} }, false);
        voz->insertWaveClip ("voz", wVoz, { { seg (0), seg (4) }, {} }, false);
        auto suena = [&] (double t) { return mezcla (e, dir.getChildFile ("m.wav"), 0.0, 4.0).getMagnitude (0, (int) (t * 48000), 4000); };
        auto vivir = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };
        const float m0 = suena (0.5), mv = suena (1.5);
        const float ganVoz = (mv - m0) / 0.2f, ganMus = m0 / 0.1f;

        // --- Llave
        auto p = e.getPluginCache().createNewPlugin (LlavePlugin::xmlTypeName, {});
        TrackHelpers::insertPluginAt (mus->pluginList, p, 0, false);
        ver (p != nullptr && Sidechain::canReceive (*p) && Sidechain::source (*p) == nullptr, "llave: un plugin con segunda entrada la admite");
        ver (Sidechain::setSource (*p, voz) && Sidechain::source (*p) == voz && Sidechain::listeners (*voz).size() == 1, "llave: la voz a un plugin de la musica");
        voz->setMute (true);
        const float con = suena (1.5), sin = suena (0.5);
        ver (con > 0.05f && sin < 0.03f, "llave: le llega, aunque la voz este en mute", juce::String (con) + " / " + juce::String (sin));
        voz->setMute (false);
        const auto entero = mezcla (e, dir.getChildFile ("m.wav"), 0.0, 4.0);
        ver (casi (entero.getMagnitude (0, 72000, 4000), con + 0.2f * ganVoz, 0.01), "llave: sin mute, ademas suena la voz", juce::String (entero.getMagnitude (0, 72000, 4000)));

        // Bucles
        ver (Routing::reaches (*voz, *mus) && Sidechain::createsLoop (*p, *mus), "llave: cuenta como conexion; una pista no es su propia llave");
        auto p2 = e.getPluginCache().createNewPlugin (LlavePlugin::xmlTypeName, {});
        TrackHelpers::insertPluginAt (voz->pluginList, p2, 0, false);
        ver (! Sidechain::setSource (*p2, mus) && Sidechain::source (*p2) == nullptr, "llave: el bucle musica <-> voz no se permite");
        p2->removeFromParent();
        auto g = Routing::addGroupTrack (e, "Grupo");
        ver (Routing::setOutput (*mus, { Routing::Output::Type::group, g->itemID.toString(), {} }) && Sidechain::createsLoop (*p, *g), "llave: tampoco a traves de un grupo");

        // Solo: la llave se procesa sin sonar
        Solo::toggle (*mus, true);
        vivir();
        ver (casi (suena (1.5), con, 0.005) && ! voz->shouldBePlayed(), "solo de la musica: la llave le sigue llegando y la voz no suena", juce::String (suena (1.5)));
        Solo::toggle (*voz, true);
        vivir();
        ver (voz->isSolo (false) && ! mus->isSolo (false) && ! mus->shouldBePlayed() && casi (suena (1.5), 0.2f * ganVoz, 0.005), "solo de la voz: la musica con su llave no suena", juce::String (suena (1.5)));
        Solo::toggle (*otra, false);
        ver (voz->isSolo (false) && otra->isSolo (false), "solo sumado");
        Solo::toggle (*voz, true);
        ver (voz->isSolo (false) && ! otra->isSolo (false), "solo exclusivo: de varias, se queda esa");
        Solo::toggle (*voz, true);
        ver (Solo::count (e) == 0, "y otra vez: ninguna");
        vivir();

        // Guardar, deshacer y borrar
        ver (te::EditFileOperations (e).save (true, true, false), "llave: sesion guardada");
        {
            auto otraSesion = te::loadEditFromFile (engine, dir.getChildFile ("Mezcla.txstudio"));
            auto t = te::getAudioTracks (*otraSesion);
            auto q = t[0]->pluginList.getPluginsOfType<LlavePlugin>().getFirst();
            ver (q != nullptr && Sidechain::source (*q) == t[1] && q->getNumWires() == 4, "llave: se guarda en la sesion");
        }
        Routing::prepareForDeletion (*voz);
        ver (Sidechain::source (*p) == nullptr && p->getNumWires() == 0, "llave: al borrar la pista que la daba, se quita");
        ver (suena (1.5) > 0.0f, "llave: y sigue sonando");
        p->removeFromParent();
        juce::ignoreUnused (ganMus);

        // Ducker instalado (si esta): su bus de llave se ve
        {
            auto vst = juce::File ("C:\\Program Files\\Common Files\\VST3\\TxSound Ducker.vst3");
            juce::VST3PluginFormat f;
            juce::OwnedArray<juce::PluginDescription> d;

            if (vst.exists())
                f.findAllTypesForFile (d, vst.getFullPathName());

            for (auto x : d)
                engine.getPluginManager().knownPluginList.addType (*x);

            if (auto ext = d.isEmpty() ? nullptr : e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d[0]))
            {
                TrackHelpers::insertPluginAt (mus->pluginList, ext, 0, false);
                for (int i = 0; i < 50 && ! Sidechain::canReceive (*ext); ++i) vivir();
                voz->setMute (true);
                auto nivel = [&] (double t) { return mezcla (e, dir.getChildFile ("m.wav"), 0.0, 4.0).getRMSLevel (0, (int) (t * 48000), 9600); };
                const float sinLlave = nivel (1.6);
                ver (Sidechain::canReceive (*ext) && Sidechain::setSource (*ext, voz) && ext->getNumWires() == 4, "Ducker instalado: admite la llave");
                const float conLlave = nivel (1.6), antes = nivel (0.6);
                ver (sinLlave > 0.01f && conLlave < sinLlave * 0.8f && antes > sinLlave * 0.9f, "Ducker instalado: baja la musica solo cuando habla la voz",
                     juce::String (antes) + " / " + juce::String (conLlave) + " / sin llave " + juce::String (sinLlave));
                voz->setMute (false);
                ext->removeFromParent();
            }
            else
            {
                std::printf ("       (Ducker no instalado: sin probar)\n");
            }
        }

        // Los otros plugins TxSound con llave, si estan instalados: a que entrada del plugin llega
        for (auto [nombre, entrada] : { std::pair ("TxSound Smooth", 2), { "TxSound Trigger", 2 }, { "TxSound Trigger MIDI", 0 }, { "TxSound EQ", -1 } })
        {
            auto vst = juce::File ("C:\\Program Files\\Common Files\\VST3").getChildFile (juce::String (nombre) + ".vst3");
            juce::VST3PluginFormat f;
            juce::OwnedArray<juce::PluginDescription> d;

            if (! vst.exists())
                continue;

            f.findAllTypesForFile (d, vst.getFullPathName());

            if (d.isEmpty())
                continue;

            engine.getPluginManager().knownPluginList.addType (*d[0]);
            auto ext = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d[0]);
            TrackHelpers::insertPluginAt (mus->pluginList, ext, 0, false);
            for (int i = 0; i < 50 && dynamic_cast<te::ExternalPlugin&> (*ext).getAudioPluginInstance() == nullptr; ++i) vivir();
            ver (dynamic_cast<te::ExternalPlugin&> (*ext).getAudioPluginInstance() != nullptr, (juce::String (nombre) + ": cargado").toRawUTF8());

            if (entrada < 0)
            {
                ver (! Sidechain::canReceive (*ext), (juce::String (nombre) + ": no tiene llave y no se ofrece").toRawUTF8());
            }
            else
            {
                const bool puesta = Sidechain::canReceive (*ext) && Sidechain::setSource (*ext, voz);
                bool llega = false;
                for (int i = 0; puesta && i < ext->getNumWires(); ++i)
                    llega = llega || (ext->getWire (i)->sourceChannelIndex == 2 && ext->getWire (i)->destChannelIndex == entrada);
                ver (llega, (juce::String (nombre) + ": recibe la llave").toRawUTF8());
                mezcla (e, dir.getChildFile ("m.wav"), 0.0, 1.0);
            }

            ext->removeFromParent();
        }

        // --- Polaridad y tramos
        auto a = TrackHelpers::addAudioTrack (e, false, "A"), b = TrackHelpers::addAudioTrack (e, false, "B");
        for (auto t : { mus, voz, otra }) t->setMute (true);
        auto rampa = escribir (dir.getChildFile ("rampa.wav"), 4.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });
        auto ca = a->insertWaveClip ("a", rampa, { { seg (0), seg (4) }, {} }, false), cb = b->insertWaveClip ("b", rampa, { { seg (0), seg (4) }, {} }, false);
        const float dos = suena (2.0);
        ClipGain::setInverted (*cb, true);
        const float nulo = suena (2.0);
        ver (dos > 0.1f && nulo < 1.0e-4f, "polaridad: un clip y su copia invertida se anulan", juce::String (dos) + " -> " + juce::String (nulo));
        ClipGain::setRange (*cb, 1.0, 3.0, -6.0f);
        ver (ClipGain::isInverted (*cb) && suena (2.0) > dos * 0.2f && suena (2.0) < dos * 0.3f, "polaridad y linea de ganancia a la vez", juce::String (suena (2.0) / dos));
        ClipGain::setInverted (*cb, false);
        ver (! ClipGain::isInverted (*cb) && suena (0.5) > dos * 0.98f, "polaridad: normal otra vez");
        ClipGain::clear (*cb);

        e.getUndoManager().beginNewTransaction();
        auto trozos = ClipOps::isolate (e, { a, b }, 1.0, 2.0);
        ver (trozos.size() == 2 && a->getClips().size() == 3 && cerca (inicioDe (trozos[0]), 1.0) && cerca (ClipOps::endOf (trozos), 2.0), "tramo: se separa en las dos pistas");
        ClipGain::setInverted (*trozos[1], true);
        const auto m = mezcla (e, dir.getChildFile ("m.wav"), 0.0, 4.0);
        ver (m.getMagnitude (0, 60000, 24000) < 1.0e-4f && m.getMagnitude (0, 24000, 20000) > dos * 0.98f && m.getMagnitude (0, 110000, 20000) > dos * 0.98f, "tramo: solo cambia lo de dentro");
        e.getUndoManager().undo();
        ver (a->getClips().size() == 1 && b->getClips().size() == 1, "tramo: un solo deshacer");
        ver (ClipOps::isolate (e, { a }, 0.0, 4.0).size() == 1 && a->getClips().size() == 1, "tramo: si coincide con el clip no lo divide");
        ver (ClipOps::within ({ a, b }, 5.0, 6.0).isEmpty(), "tramo vacio");
        juce::ignoreUnused (ca);

        // --- Saltar de clip en clip
        b->insertWaveClip ("b2", rampa, { { seg (6), seg (8) }, {} }, false);
        auto borde = [&] (double t, bool adelante) { return ClipOps::nextEdge ({ b }, t, adelante).value_or (-1.0); };
        ver (cerca (borde (0.0, true), 4.0) && cerca (borde (4.0, true), 6.0) && cerca (borde (6.0, true), 8.0) && borde (8.0, true) < 0.0
              && cerca (borde (7.0, false), 6.0) && cerca (borde (4.0, false), 0.0), "saltar de clip en clip: inicios y finales");

        // --- Varias pistas a la vez
        {
            using N = NewTracks::Type;
            const int antes = te::getAudioTracks (e).size();
            e.getUndoManager().beginNewTransaction();
            auto n = NewTracks::create (e, { { N::mono, 3, "Voz" }, { N::stereo, 1, "Cama" }, { N::fx, 2, {} }, { N::group, 1, {} }, { N::folder, 1, "Escena" }, { N::instrument, 1, {} } });
            ver (n.size() == 9 && te::getAudioTracks (e).size() == antes + 9, "nuevas pistas: nueve de seis tipos");
            ver (n.size() == 9 && n[0]->getName() == "Voz 1" && n[2]->getName() == "Voz 3" && n[3]->getName() == "Cama" && TrackHelpers::isStereo (*n[3])
                  && ! TrackHelpers::isStereo (*n[0]) && Routing::isFx (*n[4]) && Routing::isGroup (*n[6]) && Folders::isFolder (*n[7]) && TrackHelpers::isInstrumentTrack (*n[8]),
                 "nuevas pistas: nombres y tipos");
            e.getUndoManager().undo();
            ver (te::getAudioTracks (e).size() == antes, "nuevas pistas: un solo deshacer");
        }

        // --- Nivel
        auto ruido = escribir (dir.getChildFile ("nivel.wav"), 4.0, [] (double t) { return (t < 2.0 ? 0.5f : 0.05f) * (float) std::sin (t * 6283.185); });
        auto cn = a->insertWaveClip ("n", ruido, { { seg (10), seg (14) }, {} }, false);
        auto todo = ClipLevel::measure (ClipLevel::pieceOf (*cn, 0.0, 100.0));
        ver (todo && casi (todo->peakDb, -6.02, 0.1), "nivel: pico del clip entero", todo ? juce::String (todo->peakDb) : "");
        auto fin = ClipLevel::measure (ClipLevel::pieceOf (*cn, 12.5, 13.5));
        ver (fin && casi (fin->peakDb, -26.02, 0.1), "nivel: pico de un tramo", fin ? juce::String (fin->peakDb) : "");
        cn->setGainDB (3.0f);
        ClipGain::setRange (*cn, 2.2, 4.0, 6.0f);
        fin = ClipLevel::measure (ClipLevel::pieceOf (*cn, 12.5, 13.5));
        ver (fin && casi (fin->peakDb, -17.02, 0.1) && fin->lufs < -10.0f && fin->lufs > -30.0f, "nivel: cuenta la ganancia del clip y la linea de ganancia", fin ? juce::String (fin->peakDb) : "");
    }

    te::txsTrackAudibility = nullptr;
    dir.deleteRecursively();
    return fallos;
}
