// «TxStudioEngineTests cola» (0.70): exportar con la cola de la reverb.
#include "Tarjeta.h"
#include "engine/Exporter.h"
#include "engine/Markers.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"
#include "engine/UserTemplates.h"

using namespace txs;

namespace
{
/** Una cola que se sabe cuanto dura: un filtro que cae 60 dB cada `caida` segundos. */
struct ColaPlugin : te::Plugin
{
    explicit ColaPlugin (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~ColaPlugin() override                              { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebacola";
    juce::String getName() const override               { return "Cola"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Cola"; }
    double getTailLength() const override               { return 60.0; }
    void initialise (const te::PluginInitialisationInfo&) override  { nivel = 0.0f; }
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext& rc) override
    {
        const float baja = (float) std::pow (0.001, 1.0 / ((double) state.getProperty ("caida", 1.0) * sampleRate));
        for (int i = 0; i < rc.bufferNumSamples; ++i)
        {
            nivel = juce::jmax (nivel * baja, std::abs (rc.destBuffer->getSample (0, rc.bufferStartSample + i)));
            for (int c = 0; c < rc.destBuffer->getNumChannels(); ++c) rc.destBuffer->setSample (c, rc.bufferStartSample + i, nivel);
        }
    }
    float nivel = 0.0f;
};

juce::AudioBuffer<float> leer (const juce::File& f)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    juce::AudioBuffer<float> b (2, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}
}

int pruebasCola()
{
    te::Engine engine ("TxSound Studio Pruebas Cola", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ColaPlugin>();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-cola-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Cola.txstudio"));
        auto& e = *edit;
        for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
        e.getMasterVolumePlugin()->setVolumeDb (0.0f);
        auto voz = TrackHelpers::addAudioTrack (e, true, "Voz"), seca = TrackHelpers::addAudioTrack (e, true, "Seca");
        auto cola = e.getPluginCache().createNewPlugin (ColaPlugin::xmlTypeName, {});
        TrackHelpers::insertPluginAt (voz->pluginList, cola, 0, false);
        const auto wav = escribir (dir.getChildFile ("a.wav"), 4.0, [] (double) { return 0.5f; });
        voz->insertWaveClip ("a", wav, { { seg (0), seg (4) }, {} }, false);
        seca->insertWaveClip ("b", wav, { { seg (0), seg (3) }, {} }, false);

        Exporter::Job j;
        j.tracks = { voz->itemID, seca->itemID };
        j.folder = dir.getChildFile ("E");
        j.format.bits = 32;
        j.replace = true;
        auto largos = [&] (const Exporter::Result& r) { juce::StringArray s; for (auto& f : r.files) s.add (juce::String (leer (f.file).getNumSamples())); return s.joinIntoString (" "); };

        auto r = Exporter::run (e, j);
        ver (r.ok && largos (r) == "192000 192000 192000", "sin la cola: justo hasta el ultimo clip, como siempre", largos (r) + r.error);

        // De 0,5 (y las dos juntas en la mezcla, solo la que cae) a -90 dBFS hay 84 dB: 1,4 s de una caida de 60 dB por segundo
        j.tail = true;
        r = Exporter::run (e, j);
        const auto mezcla = r.ok ? leer (r.files[0].file) : juce::AudioBuffer<float> (2, 0);
        const double de = mezcla.getNumSamples() / 48000.0 - 4.0;
        ver (r.ok && std::abs (de - 1.4) < 0.03, "con la cola: hasta que se apaga, ni mas ni menos", juce::String (de, 3) + " s");
        ver (r.files.size() == 3 && largos (r) == juce::StringArray { juce::String (mezcla.getNumSamples()), juce::String (mezcla.getNumSamples()), juce::String (mezcla.getNumSamples()) }.joinIntoString (" "), "la mezcla y los stems, del mismo largo", largos (r));
        ver (! r.files.empty() && std::abs (r.files[0].tail - de) < 1.0e-3 && r.warnings.isEmpty(), "dice cuanto se ha alargado", r.warnings.joinIntoString (" / "));
        if (r.files.size() == 3)
        {
            const auto v = leer (r.files[1].file), s = leer (r.files[2].file);
            float peor = 0.0f;
            for (int i = 0; i < mezcla.getNumSamples(); ++i) peor = juce::jmax (peor, std::abs (mezcla.getSample (0, i) - v.getSample (0, i) - s.getSample (0, i)));
            ver (peor < 1.0e-5f, "los stems suman la mezcla, tambien en la cola", juce::String (peor, 7));
        }

        // Una cola que no acaba: el maximo elegido, con fundido y aviso
        cola->state.setProperty ("caida", 60.0, nullptr);
        j.tailSeconds = 2.0;
        r = Exporter::run (e, j);
        const auto larga = r.ok ? leer (r.files[0].file) : juce::AudioBuffer<float> (2, 1);
        ver (r.ok && larga.getNumSamples() == 6 * 48000, "cola sin fin: hasta el maximo", juce::String (larga.getNumSamples()));
        ver (std::abs (larga.getSample (0, larga.getNumSamples() - 1)) < 1.0e-4f && larga.getSample (0, larga.getNumSamples() - 13000) > 0.2f, "y acaba con un fundido corto");
        ver (r.warnings.joinIntoString (" ").contains ("cola"), "y avisa", r.warnings.joinIntoString (" / "));

        // Lo exacto sigue siendo exacto, y nunca se mete en la cola lo que viene despues
        cola->state.setProperty ("caida", 1.0, nullptr);
        auto c = Markers::addCycle (e, 1.0, 2.5);
        Exporter::Job k = j;
        k.what = Exporter::What::cycles;
        k.cycles = { c->itemID };
        r = Exporter::run (e, k);
        ver (r.ok && largos (r) == "72000 72000 72000", "un ciclo con clips que siguen: exacto aunque se pida la cola", largos (r));
        k.tail = false;
        r = Exporter::run (e, k);
        ver (r.ok && largos (r) == "72000 72000 72000", "un ciclo sin la cola: exacto", largos (r));
        seca->insertWaveClip ("c", wav, { { seg (4.5), seg (6) }, {} }, false);
        k.what = Exporter::What::range;
        k.start = 0.0;
        k.end = 4.0;
        k.tail = true;
        r = Exporter::run (e, k);
        ver (r.ok && leer (r.files[0].file).getNumSamples() == (int) (4.5 * 48000), "la cola no llega al clip siguiente", largos (r));

        // Lo guardado de antes no la lleva
        Exporter::setLast (e, j);
        auto l = Exporter::last (e);
        ver (l && l->tail && std::abs (l->tailSeconds - 2.0) < 1.0e-9, "se guarda con la sesion");
        std::function<void (juce::ValueTree)> quitar = [&] (juce::ValueTree v)
        {
            v.removeProperty ("tail", nullptr);
            v.removeProperty ("tailSeconds", nullptr);
            for (auto h : v) quitar (h);
        };
        quitar (e.state);
        l = Exporter::last (e);
        ver (l && ! l->tail, "lo guardado antes de la 0.70 sigue acabando donde acababa");
    }
    dir.deleteRecursively();
    return fallos;
}
