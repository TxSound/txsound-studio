// Pruebas del bloque «imprescindible» (0.7.0): llave (sidechain), solos, polaridad, tramos y nivel de un clip.
#include "Tarjeta.h"
#include "engine/ClipLevel.h"
#include "engine/ClipOps.h"
#include "engine/Folders.h"
#include "engine/NewTracks.h"
#include "engine/Routing.h"
#include "engine/Exporter.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/TrackHelpers.h"
#include "engine/Monitor.h"
#include "engine/MeterDetector.h"
#include "engine/MeterTapPlugin.h"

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

/** Escucha: suena despues del master, no entra en lo que se exporta y se guarda con el equipo. */
static void pruebasEscucha()
{
    te::Engine engine ("TxSound Studio Pruebas Escucha", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<MonitorControlPlugin>();
    auto& ajustes = engine.getPropertyStorage().getPropertiesFile();
    for (auto k : { "txMonitorPlugins", "txMonitorLoading", "txMonitorControls" }) ajustes.removeValue (k);
    Monitor::install();
    Monitor::load (engine);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-escucha") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    auto vivir = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto onda = escribir (dir.getChildFile ("tono.wav"), 60.0, [] (double t) { return 0.25f * (float) std::sin (t * 2764.6); });
    Tarjeta tarjeta (engine);

    auto crear = [&] (const char* nombre)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile (nombre));
        for (auto t : te::getAudioTracks (*edit)) edit->deleteTrack (t);
        edit->getMasterVolumePlugin()->setVolumeDb (0.0f);
        TrackHelpers::addAudioTrack (*edit, true, "Tono")->insertWaveClip ("t", onda, { { seg (0), seg (60) }, {} }, false);
        return edit;
    };

    {
        auto edit = crear ("Escucha.txstudio");
        auto& e = *edit;
        const auto antes = mezcla (e, dir.getChildFile ("antes.wav"), 0.0, 2.0);
        auto monitor = std::make_unique<Monitor> (e);
        ver (Monitor::of (e) == monitor.get() && TrackHelpers::getInserts (monitor->getPlugins()).isEmpty(), "escucha: empieza sin inserts");
        auto& tr = e.getTransport();
        e.playInStopEnabled = true;
        tr.ensureContextAllocated (true);
        vivir (300);
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.play (false);
        ver (tarjeta.hasta (1.0), "escucha: reproduce", juce::String (tr.getPosition().inSeconds(), 2));
        auto pico = [&] { vivir (250); tarjeta.pico = 0.0f; Monitor::getAndResetPeak (0); vivir (150); return tarjeta.pico.load(); };
        const float normal = pico();
        ver (normal > 0.2f && normal < 0.26f && std::abs (juce::Decibels::decibelsToGain (Monitor::getAndResetPeak (0)) - normal) < 0.01f, "sin tocar nada, suena igual que el master", juce::String (normal, 4));

        Monitor::set (engine, { -6.0f, false, false, false });
        ver (std::abs (pico() / normal - 0.501f) < 0.01f, "nivel de escucha a -6 dB");
        Monitor::set (engine, { 0.0f, true, false, false });
        ver (std::abs (pico() / normal - 0.1f) < 0.005f, "atenuar baja 20 dB");
        Monitor::set (engine, { 0.0f, false, false, true });
        ver (pico() == 0.0f, "silencio");
        Monitor::set (engine, { 0.0f, false, true, false });
        ver (std::abs (pico() / normal - 1.0f) < 0.01f, "mono: una senal igual en los dos lados no cambia");

        // Un insert que resta 12 dB: se oye, pero no se exporta
        auto p = e.getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {});
        TrackHelpers::insertPluginAt (monitor->getPlugins(), p, 0, true);
        dynamic_cast<te::VolumeAndPanPlugin*> (p.get())->setVolumeDb (-12.0f);
        ver (monitor->getPlugins().size() == 2 && dynamic_cast<MonitorControlPlugin*> (monitor->getPlugins()[1]) != nullptr, "el insert va antes del nivel");
        ver (std::abs (pico() / normal - 0.251f) < 0.01f && tr.isPlaying(), "un insert de escucha se oye al momento, sin parar", juce::String (tarjeta.pico / normal, 3));
        p->setEnabled (false);
        ver (std::abs (pico() / normal - 1.0f) < 0.01f, "y en bypass deja de oirse");
        p->setEnabled (true);
        Monitor::set (engine, { -30.0f, true, true, true });
        tr.stop (false, false);
        tarjeta.stopThread (2000);

        const auto despues = mezcla (e, dir.getChildFile ("despues.wav"), 0.0, 2.0);
        double peor = antes.getNumSamples() == despues.getNumSamples() && antes.getNumSamples() > 90000 ? 0.0 : 9.0;
        for (int i = 0; i < antes.getNumSamples() && peor < 1.0; ++i) peor = juce::jmax (peor, (double) std::abs (antes.getSample (0, i) - despues.getSample (0, i)));
        ver (peor == 0.0, "exportar da exactamente lo mismo, con la escucha silenciada y con inserts", juce::String (peor, 9));
        te::EditFileOperations (e).save (true, true, false);
        ver (! dir.getChildFile ("Escucha.txstudio").loadFileAsString().contains ("txmonitor"), "nada de la escucha va a la sesion");
        monitor.reset();
        ver (Monitor::of (e) == nullptr, "al cerrar la sesion se suelta");
    }

    {
        auto edit = crear ("Otra.txstudio");
        auto monitor = std::make_unique<Monitor> (*edit);
        auto& in = monitor->getPlugins();
        auto v = dynamic_cast<te::VolumeAndPanPlugin*> (in[0]);
        ver (in.size() == 2 && v != nullptr && std::abs (v->getVolumeDb() + 12.0f) < 0.1f, "otra sesion: los mismos inserts con sus ajustes");
        Monitor::set (engine, {});
        Monitor::set (engine, { -30.0f, true, false, true });
        Monitor::load (engine);
        const auto c = Monitor::get();
        ver (std::abs (c.levelDb + 30.0f) < 0.01f && c.dim && ! c.mono && c.mute, "nivel y botones se recuerdan");
        monitor.reset();

        // Si Studio se cerro cargandolos, la vez siguiente no se cargan
        ajustes.setValue ("txMonitorLoading", true);
        monitor = std::make_unique<Monitor> (*edit);
        ver (monitor->wereSkipped() && TrackHelpers::getInserts (monitor->getPlugins()).isEmpty(), "tras un cierre al cargarlos, se dejan fuera");
        monitor.reset();
        monitor = std::make_unique<Monitor> (*edit);
        ver (! monitor->wereSkipped(), "y la siguiente vez ya arranca normal");
        monitor.reset();
    }

    Monitor::set (engine, {});
    dir.deleteRecursively();
}

/** Master y Control Room por pares distintos (0.23): el master sale limpio, y los dos, a la vez. */
static void pruebasControlRoom()
{
    te::Engine engine ("TxSound Studio Pruebas Control Room", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<MonitorControlPlugin>();
    auto& ajustes = engine.getPropertyStorage().getPropertiesFile();
    for (auto k : { "txMonitorPlugins", "txMonitorLoading", "txMonitorControls", "txMonitorOutput" }) ajustes.removeValue (k);
    Monitor::install();
    Monitor::load (engine);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-cr") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    auto vivir = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto onda = escribir (dir.getChildFile ("tono.wav"), 60.0, [] (double t) { return 0.25f * (float) std::sin (t * 2764.6); });
    Tarjeta tarjeta (engine, 4);
    std::atomic<float> distinto { 0.0f };
    tarjeta.alBloque = [&] (const juce::AudioBuffer<float>& b)
    {
        for (int i = 0; i < b.getNumSamples(); ++i) distinto = juce::jmax (distinto.load(), std::abs (b.getSample (0, i) - b.getSample (2, i)));
    };

    auto outs = Routing::getHardwareOutputs (engine);
    ver (outs.size() >= 2, "control room: la tarjeta de prueba tiene dos pares", juce::String (outs.size()));

    if (outs.size() < 2)
        return;

    Routing::setMasterOutput (engine, *outs[0]);
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("CR.txstudio"));
    for (auto t : te::getAudioTracks (*edit)) edit->deleteTrack (t);
    edit->getMasterVolumePlugin()->setVolumeDb (0.0f);
    auto pista = TrackHelpers::addAudioTrack (*edit, true, "Tono");
    pista->insertWaveClip ("t", onda, { { seg (0), seg (60) }, {} }, false);
    auto monitor = std::make_unique<Monitor> (*edit);
    auto& tr = edit->getTransport();
    edit->playInStopEnabled = true;
    tr.ensureContextAllocated (true);
    vivir (300);
    tarjeta.conectar (tr.getCurrentPlaybackContext());
    tr.play (false);
    tarjeta.hasta (1.0);
    float m = 0, c = 0;
    auto medir = [&] { vivir (300); for (auto& p : tarjeta.picos) p = 0.0f; distinto = 0.0f; vivir (200); m = tarjeta.picos[0]; c = tarjeta.picos[2]; };
    auto texto = [&] { return "master " + juce::String (m, 4) + ", control room " + juce::String (c, 4); };

    medir();
    ver (m > 0.2f && c == 0.0f && Monitor::getOutput (engine) == nullptr, "sin elegir otra, la escucha va por el par del master", texto());
    const float normal = m;
    Monitor::setOutput (engine, outs[1]);
    for (int i = 0; i < 50 && tarjeta.picos[2] == 0.0f; ++i) vivir (100);       // con el equipo cargado, el cambio tarda mas en llegar a la tarjeta
    medir();
    ver (casi (m, normal, 0.001) && casi (c, normal, 0.001) && tr.isPlaying(), "con par propio suenan los dos a la vez, sin parar", texto());
    ver (distinto < 1.0e-6f, "y a la misma muestra", juce::String (distinto.load(), 9));

    {
        MeterDetector::setKind (MeterDetector::Kind::rms);
        MeterDetector d;
        te::LevelMeasurer::Client cliente;
        cliente.txsTap = [&] (const juce::AudioBuffer<float>& b, int s, int n) { d.process (b.getReadPointer (0, s), b.getNumChannels() > 1 ? b.getReadPointer (1, s) : nullptr, n, 48000.0); };
        pista->getLevelMeterPlugin()->measurer.addClient (cliente);
        vivir (900);
        const float rmsPista = d.get (0), rmsEscucha = Monitor::getReading (0), pico = juce::Decibels::gainToDecibels (normal);
        ver (casi (rmsPista, pico - 3.01, 0.3) && casi (rmsEscucha, pico - 3.01, 0.3), "los medidores de pista y de escucha reciben la senal", juce::String (rmsPista, 2) + ", " + juce::String (rmsEscucha, 2) + ", pico " + juce::String (pico, 2));
        pista->getLevelMeterPlugin()->measurer.removeClient (cliente);
        MeterDetector::setKind (MeterDetector::Kind::peak);
    }

    Monitor::set (engine, { -6.0f, false, false, false });
    medir();
    ver (casi (m, normal, 0.001) && casi (c / normal, 0.501, 0.01), "el nivel de escucha solo toca el control room", texto());
    Monitor::set (engine, { 0.0f, false, false, true });
    medir();
    ver (casi (m, normal, 0.001) && c == 0.0f, "y su silencio tampoco calla el master", texto());
    Monitor::set (engine, {});

    auto p = edit->getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {});
    TrackHelpers::insertPluginAt (monitor->getPlugins(), p, 0, true);
    dynamic_cast<te::VolumeAndPanPlugin*> (p.get())->setVolumeDb (-12.0f);
    medir();
    ver (casi (m, normal, 0.001) && casi (c / normal, 0.251, 0.01), "la correccion de sala, solo en el control room", texto());
    p->removeFromParent();

    pista->setMute (true);
    edit->clickTrackEnabled = true;
    vivir (500);
    for (auto& x : tarjeta.picos) x = 0.0f;
    vivir (900);
    ver (tarjeta.picos[0] < 0.0001f && tarjeta.picos[2] > 0.01f, "la claqueta, solo en el control room", juce::String (tarjeta.picos[0].load(), 4) + " y " + juce::String (tarjeta.picos[2].load(), 4));
    edit->clickTrackEnabled = false;
    pista->setMute (false);

    bool marcado = false;
    for (auto& o : Routing::outputsFor (*pista)) marcado = marcado || o.label.contains ("Control Room");
    ver (marcado, "en las salidas de las pistas se ve cual es el par del control room");

    // Cambiar la salida principal rehace los dispositivos (y, en la tarjeta simulada, su lista)
    auto cambiar = [&] (int i)
    {
        Routing::setMasterOutput (engine, *Routing::getHardwareOutputs (engine)[i]);
        vivir (300);
        tarjeta.ctx = tr.getCurrentPlaybackContext();
        if (! tr.isPlaying()) tr.play (false);
    };
    cambiar (1);
    medir();
    ver (m == 0.0f && casi (c, normal, 0.001) && Monitor::getOutput (engine) == nullptr, "el master en ese mismo par: suena una vez, no dos", texto());
    cambiar (0);
    medir();
    ver (casi (m, normal, 0.001) && casi (c, normal, 0.001), "y al devolverlo, vuelven a ser dos", texto());

    ajustes.setValue ("txMonitorOutput", "otra tarjeta");
    edit->restartPlayback();
    medir();
    ver (casi (m, normal, 0.001) && c == 0.0f && Monitor::isOutputMissing (engine), "si falta la elegida, la escucha va con el master", texto());
    Monitor::setOutput (engine, nullptr);
    ver (! Monitor::isOutputMissing (engine) && ! ajustes.containsKey ("txMonitorOutput"), "«La del Master» olvida la elegida");

    tr.stop (false, false);
    tarjeta.stopThread (2000);
    p = nullptr;            // antes que la sesion: al destruirse la usan
    pista = nullptr;
    monitor.reset();
    edit.reset();
    dir.deleteRecursively();
}

/** Medidores (0.28): cada tipo contra lo que dice su norma, a 44,1, 48 y 96 kHz y con bloques desiguales. */
static void pruebasMedidores()
{
    using K = MeterDetector::Kind;
    const auto antes = MeterDetector::kind();

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto medir = [sr] (K k, float db, double hz, double segundos, bool unCanal = false, double silencio = 0.0)
        {
            MeterDetector::setKind (k);
            MeterDetector d;
            const int n = juce::roundToInt (sr * segundos), total = n + juce::roundToInt (sr * silencio);
            juce::AudioBuffer<float> b (2, total);
            b.clear();
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < (unCanal ? 1 : 2); ++c)
                    b.setSample (c, i, juce::Decibels::decibelsToGain (db) * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr));

            float mayor = -100.0f;
            for (int i = 0, t = 97; i < total; i += t, t = t == 97 ? 441 : 97)
            {
                d.process (b.getReadPointer (0, i), b.getReadPointer (1, i), juce::jmin (t, total - i), sr);
                mayor = juce::jmax (mayor, d.get (0));
            }
            return std::pair (d.get (0), mayor);
        };
        auto es = [&] (std::pair<float, float> v, double bien, double margen, const char* que) { ver (casi (v.first, bien, margen), que, juce::String (v.first, 2) + " a " + juce::String (sr / 1000.0, 1) + " kHz"); };
        auto llega = [&] (std::pair<float, float> v, double bien, double margen, const char* que) { ver (casi (v.second, bien, margen), que, juce::String (v.second, 2) + " a " + juce::String (sr / 1000.0, 1) + " kHz"); };

        es (medir (K::rms, -10, 1000, 2), -13.01, 0.1, "medidor RMS: un seno, 3 dB bajo su pico");
        es (medir (K::kSystem, -20, 1000, 2), -20.0, 0.1, "medidor K: un seno lee su pico");
        es (medir (K::momentary, -23, 1000, 2), -23.0, 0.1, "LUFS momentanea: seno de referencia de EBU Tech 3341");
        es (medir (K::shortTerm, -23, 1000, 5), -23.0, 0.1, "LUFS a corto plazo: el mismo");
        es (medir (K::momentary, -23, 1000, 2, true), -26.01, 0.1, "LUFS: por un solo canal, 3 dB menos");
        es (medir (K::vu, -18, 1000, 2), -18.0, 0.1, "VU: un seno lee su nivel");
        llega (medir (K::vu, -18, 1000, 0.3), -18.0, 0.2, "VU: en 300 ms ya esta en su sitio");
        llega (medir (K::ppmEbu, -9, 5000, 0.010), -11.0, 0.5, "PPM EBU: rafaga de 10 ms, 2 dB menos");
        llega (medir (K::ppmEbu, -9, 5000, 0.005), -13.0, 0.75, "PPM EBU: rafaga de 5 ms, 4 dB menos");
        es (medir (K::ppmEbu, -9, 1000, 1), -9.0, 0.3, "PPM EBU: tono fijo");
        es (medir (K::ppmEbu, -9, 1000, 1, false, 2.8), -33.0, 1.0, "PPM EBU: cae 24 dB en 2,8 s");
        llega (medir (K::ppmDin, -9, 5000, 0.005), -11.0, 0.5, "PPM DIN: rafaga de 5 ms, 2 dB menos");
        es (medir (K::ppmDin, -9, 1000, 1, false, 1.7), -29.0, 1.0, "PPM DIN: cae 20 dB en 1,7 s");
    }

    MeterDetector::setKind (antes);
}

/** Llave desde varias fuentes (0.17): Locucion y Totales mandan a un bus "solo llave" que no suena; el bus hace de llave
    de un plugin de la Musica. Tambien un grupo como llave. */
static void pruebasLlaveBus (te::Engine& engine, const juce::File& dir)
{
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("LlaveBus.txstudio"));
    auto& e = *edit;
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    Solo::Watcher watcher (e);
    auto vivir = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };

    auto mus = TrackHelpers::addAudioTrack (e, true, "Musica"), loc = TrackHelpers::addAudioTrack (e, false, "Locucion"),
         tot = TrackHelpers::addAudioTrack (e, false, "Totales");
    // Musica todo el rato; la locucion de 1 a 2 s y los totales de 2,5 a 3 s
    mus->insertWaveClip ("m", escribir (dir.getChildFile ("lb-mus.wav"), 4.0, [] (double) { return 0.1f; }), { zona (0, 4), {} }, false);
    loc->insertWaveClip ("l", escribir (dir.getChildFile ("lb-loc.wav"), 4.0, [] (double t) { return t >= 1.0 && t < 2.0 ? 0.2f : 0.0f; }), { zona (0, 4), {} }, false);
    tot->insertWaveClip ("t", escribir (dir.getChildFile ("lb-tot.wav"), 4.0, [] (double t) { return t >= 2.5 && t < 3.0 ? 0.3f : 0.0f; }), { zona (0, 4), {} }, false);

    auto p = e.getPluginCache().createNewPlugin (LlavePlugin::xmlTypeName, {});
    TrackHelpers::insertPluginAt (mus->pluginList, p, 0, false);
    auto mide = [&] { return mezcla (e, dir.getChildFile ("lb.wav"), 0.0, 4.0); };
    const auto base = mide();       // sin llave
    auto en = [] (const juce::AudioBuffer<float>& b, double t) { return b.getMagnitude (0, (int) (t * 48000), 4000); };

    // Candidatas: no la propia musica
    const auto cand = Sidechain::keyBusCandidates (*p);
    ver (cand.contains (loc) && cand.contains (tot) && ! cand.contains (mus), "bus de llave: se ofrecen las otras pistas, no la de la musica");

    e.getUndoManager().beginNewTransaction();
    juce::StringArray saltadas;
    auto bus = Sidechain::newKeyBus (*p, "Llave voz", { loc, tot, mus }, false, &saltadas);
    vivir();
    ver (bus != nullptr && Routing::isKeyOnly (*bus) && Routing::isFx (*bus) && bus->getName() == "Llave voz" && Sidechain::source (*p) == bus,
         "bus de llave: creado, solo llave y puesto como llave");
    ver (bus != nullptr && saltadas == juce::StringArray ("Musica") && Routing::getSends (*loc).size() == 1 && Routing::getSends (*tot).size() == 1
          && ! Routing::isPreFader (*Routing::getSends (*loc)[0]), "bus de llave: un envio post desde locucion y totales; la musica se salta");
    if (bus == nullptr) return;

    ver (Routing::currentOutput (*bus).type == Routing::Output::Type::keyOnly && ! bus->shouldBePlayed() && bus->txsProcessSilently,
         "bus de llave: no suena y se procesa");
    const auto con = mide();
    ver (casi (en (con, 0.5), en (base, 0.5), 0.002), "bus de llave: sin voces, nada cambia", juce::String (en (con, 0.5)) + " / " + juce::String (en (base, 0.5)));
    ver (en (con, 1.5) > en (base, 1.5) + 0.1f && en (con, 2.75) > en (base, 2.75) + 0.15f, "bus de llave: llegan la locucion y los totales",
         juce::String (en (con, 1.5)) + " / " + juce::String (en (base, 1.5)) + " · " + juce::String (en (con, 2.75)) + " / " + juce::String (en (base, 2.75)));

    // El bus no suena: sin llave en el plugin, la mezcla es la de antes
    Sidechain::setSource (*p, nullptr);
    {
        const auto m = mide();
        float peor = 0.0f;
        for (int i = 0; i < juce::jmin (m.getNumSamples(), base.getNumSamples()); ++i) peor = juce::jmax (peor, std::abs (m.getSample (0, i) - base.getSample (0, i)));
        ver (m.getNumSamples() == base.getNumSamples() && peor < 1.0e-6f, "bus de llave: no suena en la mezcla", juce::String (peor, 8));
    }
    ver (Routing::setOutput (*bus, {}) && ! Routing::isKeyOnly (*bus) && bus->shouldBePlayed() && en (mide(), 1.5) > en (base, 1.5) + 0.1f,
         "bus de llave: sacado al master, suena");
    ver (Routing::setOutput (*bus, { Routing::Output::Type::keyOnly, {}, {} }) && ! bus->shouldBePlayed() && casi (en (mide(), 1.5), en (base, 1.5), 0.002),
         "bus de llave: otra vez solo llave, calla");
    Sidechain::setSource (*p, bus);

    // Solo
    Solo::toggle (*mus, true);
    vivir();
    {
        const auto m = mide();
        ver (! loc->shouldBePlayed() && ! tot->shouldBePlayed() && m.getMagnitude (0, 72000, 4000) > m.getMagnitude (0, 24000, 4000) + 0.1f,
             "solo de la musica: la llave del bus sigue llegando");
    }
    Solo::toggle (*bus, true);
    vivir();
    {
        const auto m = mide();
        ver (bus->shouldBePlayed() && ! mus->shouldBePlayed() && en (m, 0.5) < 1.0e-5f && en (m, 1.5) > 0.1f, "solo del bus de llave: se oye la llave sola",
             juce::String (en (m, 0.5)) + " / " + juce::String (en (m, 1.5)));
    }
    Solo::clearAll (e);
    vivir();
    ver (! bus->shouldBePlayed() && mus->shouldBePlayed(), "sin solos: el bus vuelve a callar");

    // Limites
    ver (! Routing::setOutput (*loc, { Routing::Output::Type::keyOnly, {}, {} }) && ! Routing::isKeyOnly (*loc), "una pista de audio no puede ser solo llave");
    {
        bool ofrece = false;
        for (auto& o : Routing::outputsFor (*loc)) ofrece = ofrece || o.type == Routing::Output::Type::keyOnly;
        bool ofreceBus = false;
        for (auto& o : Routing::outputsFor (*bus)) ofreceBus = ofreceBus || o.type == Routing::Output::Type::keyOnly;
        ver (! ofrece && ofreceBus, "solo llave se ofrece en FX y grupos, no en pistas");
    }
    ver (! Exporter::stems (e).contains (bus) && Exporter::stems (e).contains (loc), "el bus de llave no sale como stem");
    {
        auto p2 = e.getPluginCache().createNewPlugin (LlavePlugin::xmlTypeName, {});
        TrackHelpers::insertPluginAt (loc->pluginList, p2, 0, false);
        ver (! Sidechain::setSource (*p2, bus) && ! Sidechain::keyBusCandidates (*p2).contains (mus), "bucle: la locucion no puede usar el bus al que manda");
        p2->removeFromParent();
    }

    // Guardar y abrir
    ver (te::EditFileOperations (e).save (true, true, false), "bus de llave: sesion guardada");
    {
        auto otra = te::loadEditFromFile (engine, dir.getChildFile ("LlaveBus.txstudio"));
        auto t = te::getAudioTracks (*otra);
        auto q = t[0]->pluginList.getPluginsOfType<LlavePlugin>().getFirst();
        const auto m = mezcla (*otra, dir.getChildFile ("lb2.wav"), 0.0, 4.0);
        ver (t.size() == 4 && Routing::isKeyOnly (*t[3]) && q != nullptr && Sidechain::source (*q) == t[3] && ! t[3]->shouldBePlayed()
              && casi (en (m, 1.5), en (con, 1.5), 0.002), "bus de llave: se guarda y al abrir suena igual");
    }

    // Un grupo como llave: la locucion sale por el grupo DIA, que suena y hace de llave
    Sidechain::setSource (*p, nullptr);
    auto dia = Routing::addGroupTrack (e, "DIA");
    Routing::setOutput (*loc, { Routing::Output::Type::group, dia->itemID.toString(), {} });
    ver (Sidechain::setSource (*p, dia) && Sidechain::source (*p) == dia, "un grupo como llave");
    {
        const auto m = mide();
        ver (dia->shouldBePlayed() && casi (en (m, 1.5), en (con, 1.5), 0.005), "grupo como llave: le llega y la locucion suena por el grupo", juce::String (en (m, 1.5)) + " / " + juce::String (en (con, 1.5)));
    }
    Sidechain::setSource (*p, nullptr);
    Routing::setOutput (*loc, {});

    // Deshacer la creacion del bus
    const int antes = te::getAudioTracks (e).size();
    e.getUndoManager().beginNewTransaction();
    auto bus2 = Sidechain::newKeyBus (*p, {}, { tot }, true);
    const auto envios = Routing::getSends (*tot);
    ver (bus2 != nullptr && bus2->getName() == "Llave 2" && envios.size() == 2 && std::any_of (envios.begin(), envios.end(), [] (auto s) { return Routing::isPreFader (*s); }),
         "segundo bus: nombre numerado y envio pre", bus2 != nullptr ? bus2->getName() + " / " + juce::String (envios.size()) : juce::String());
    e.getUndoManager().beginNewTransaction();
    e.getUndoManager().undo();
    vivir();
    ver (te::getAudioTracks (e).size() == antes && Sidechain::source (*p) == nullptr && Routing::getSends (*tot).size() == 1, "bus de llave: un solo deshacer");
}

int pruebasMezcla()
{
    pruebasEscucha();
    pruebasControlRoom();
    te::Engine engine ("TxSound Studio Pruebas Mezcla", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<LlavePlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-mezcla") + "-" + juce::Uuid().toString());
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

    pruebasMedidores();
    pruebasLlaveBus (engine, dir);
    te::txsTrackAudibility = nullptr;
    dir.deleteRecursively();
    return fallos;
}
