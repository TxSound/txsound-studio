// Pruebas del talkback (S5): la entrada de la tarjeta llega a TxSound Connect (simulado) y a nadie mas.
#include "Tarjeta.h"
#include "engine/Recorder.h"
#include "engine/Talkback.h"
#include "engine/TrackHelpers.h"
#include "engine/Monitor.h"
#include "engine/Controllers.h"
#include "engine/HuiSurface.h"
#include "engine/StudioMackie.h"

using namespace txs;

namespace
{
/** Lo que haria el plugin: apuntar lo que le llega. */
struct Falso
{
    static inline std::atomic<int> quienes { 7 }, encendido { 0 }, muestras { 0 }, imagenes { 0 };
    static inline std::atomic<float> baja { 0.0f }, pico { 0.0f };
    static inline std::atomic<double> frecuencia { 0.0 };
    static inline int ancho = -1, alto = -1;
    static inline juce::uint32 color = 0;

    static const Connect::Api* api()
    {
        static const Connect::Api a { 1, (int) sizeof (Connect::Api),
            [] { return (std::int32_t) quienes.load(); },
            [] (std::int32_t si, float db) { encendido = si; baja = db; },
            [] (const float* m, std::int32_t n, double r)
            {
                muestras += n;
                frecuencia = r;
                float p = pico;
                for (int i = 0; i < n; ++i) p = juce::jmax (p, std::abs (m[i]));
                pico = p;
            },
            [] (const std::uint8_t* px, std::int32_t w, std::int32_t h, std::int32_t paso, const char*)
            {
                ancho = w; alto = h; ++imagenes;
                color = px != nullptr ? juce::ByteOrder::littleEndianInt (px + paso * (h / 2) + 4 * (w / 2)) : 1;
            } };
        return &a;
    }

    static void limpiar()   { muestras = 0; pico = 0.0f; }
};

void esperar (int ms)       { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Una tarjeta como las de verdad, con la entrada y la salida en memoria aparte (en Tarjeta comparten la misma y la sesion
    pisa la entrada). 44,1 kHz, bloques de 256, dos entradas: 0,1 en la primera y 0,25 en la segunda. */
struct TarjetaAparte : public juce::AudioIODevice, private juce::Thread
{
    TarjetaAparte() : AudioIODevice ("Aparte", "Aparte"), Thread ("Tarjeta aparte") {}
    ~TarjetaAparte() override                               { close(); }

    juce::StringArray getOutputChannelNames() override      { return { "Salida 1", "Salida 2" }; }
    juce::StringArray getInputChannelNames() override       { return { "Micro 1", "Micro 2" }; }
    juce::Array<double> getAvailableSampleRates() override  { return { 44100.0 }; }
    juce::Array<int> getAvailableBufferSizes() override     { return { 256 }; }
    int getDefaultBufferSize() override                     { return 256; }
    juce::String open (const juce::BigInteger& i, const juce::BigInteger& o, double, int) override { ins = i; outs = o; abierta = true; return {}; }
    void close() override                                   { stop(); abierta = false; }
    bool isOpen() override                                  { return abierta; }
    void start (juce::AudioIODeviceCallback* c) override    { cb = c; if (c != nullptr) { c->audioDeviceAboutToStart (this); startThread(); } }
    void stop() override                                    { stopThread (2000); if (auto c = std::exchange (cb, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                               { return cb != nullptr; }
    juce::String getLastError() override                    { return {}; }
    int getCurrentBufferSizeSamples() override              { return 256; }
    double getCurrentSampleRate() override                  { return 44100.0; }
    int getCurrentBitDepth() override                       { return 24; }
    juce::BigInteger getActiveOutputChannels() const override   { return outs; }
    juce::BigInteger getActiveInputChannels() const override    { return ins; }
    int getOutputLatencyInSamples() override                { return 0; }
    int getInputLatencyInSamples() override                 { return 0; }

    void run() override
    {
        juce::AudioBuffer<float> todas (2, 256), salida (2, 256);
        while (! threadShouldExit())
        {
            juce::FloatVectorOperations::fill (todas.getWritePointer (0), 0.1f, 256);
            juce::FloatVectorOperations::fill (todas.getWritePointer (1), 0.25f, 256);
            std::vector<const float*> in;                   // solo las activas, seguidas: como las da JUCE
            for (int i = 0; i < 2; ++i) if (ins[i]) in.push_back (todas.getReadPointer (i));
            cb->audioDeviceIOCallbackWithContext (in.data(), (int) in.size(), salida.getArrayOfWritePointers(), 2, 256, {});
            pico = juce::jmax (pico.load(), salida.getMagnitude (0, 256));
            wait (5);
        }
    }

    static inline std::atomic<float> pico { 0.0f };         // lo que sale por los altavoces
    juce::AudioIODeviceCallback* cb = nullptr;
    juce::BigInteger ins, outs;
    bool abierta = false;
};

struct TipoAparte : public juce::AudioIODeviceType
{
    TipoAparte() : AudioIODeviceType ("Aparte") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool) const override          { return { "Aparte" }; }
    int getDefaultDeviceIndex (bool) const override                 { return 0; }
    int getIndexOfDevice (juce::AudioIODevice*, bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override               { return false; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new TarjetaAparte(); }
};

/** Lo que hace la sesion en la tarjeta: escribir en las salidas. */
struct SesionFalsa : public juce::AudioIODeviceCallback
{
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* o, int n, int num, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < n; ++c) juce::FloatVectorOperations::fill (o[c], 0.5f, num);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}
};

/** El camino de la voz, de la entrada de la tarjeta al plugin. */
void pruebasMicro()
{
    te::Engine engine ("TxSound Studio Pruebas Micro", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPropertyStorage().getPropertiesFile().clear();
    auto& dm = engine.getDeviceManager().deviceManager;
    dm.closeAudioDevice();
    dm.addAudioDeviceType (std::make_unique<TipoAparte>());
    dm.setCurrentAudioDeviceType ("Aparte", true);
    SesionFalsa sesion;
    dm.addAudioCallback (&sesion);

    auto abrir = [&] (int entradas)
    {
        juce::AudioDeviceManager::AudioDeviceSetup a;
        a.inputDeviceName = a.outputDeviceName = "Aparte";
        a.useDefaultInputChannels = a.useDefaultOutputChannels = false;
        a.inputChannels.setBit (0, (entradas & 1) != 0);
        a.inputChannels.setBit (1, (entradas & 2) != 0);
        a.outputChannels.setRange (0, 2, true);
        a.sampleRate = 44100.0;
        a.bufferSize = 256;
        return dm.setAudioDeviceSetup (a, true);
    };

    {
        const auto error = abrir (3);
        auto edit = te::createEmptyEdit (engine, juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-micro.txstudio"));
        Talkback talk (engine);
        talk.getEdit = [&] { return edit.get(); };
        Connect::setTestApi (Falso::api());
        Falso::quienes = 7;
        ver (error.isEmpty() && talk.getInputs() == juce::StringArray { "Micro 1", "Micro 2" }, "micro: las dos entradas de la tarjeta", error + talk.getInputs().joinIntoString (" | "));
        auto s = talk.getSettings();
        s.input = "Micro 2";
        talk.setSettings (s);
        Falso::limpiar();
        TarjetaAparte::pico = 0.0f;
        ver (talk.press (Talkback::mouse).isEmpty(), "micro: se puede hablar", talk.whyNot());
        esperar (300);
        ver (Falso::muestras > 2560 && std::abs (Falso::pico - 0.25f) < 0.001f, "micro: llega la entrada elegida, a su nivel", juce::String (Falso::pico.load(), 3) + ", " + juce::String (Falso::muestras.load()) + " muestras");
        ver (Falso::frecuencia == 44100.0, "micro: con la frecuencia de la tarjeta");
        ver (std::abs (TarjetaAparte::pico - 0.5f) < 0.001f, "micro: por los altavoces, solo la sesion", juce::String (TarjetaAparte::pico.load(), 3));
        ver (std::abs (talk.getAndResetPeakDb() + 12.04f) < 0.1f, "micro: el medidor lo marca");
        s.gainDb = 6.0f;
        talk.setSettings (s);
        esperar (100);
        Falso::limpiar();
        esperar (150);
        ver (std::abs (Falso::pico - 0.4988f) < 0.002f && talk.isOn(), "micro: la ganancia se cambia hablando", juce::String (Falso::pico.load(), 3));
        s.gainDb = 40.0f;
        talk.setSettings (s);
        esperar (150);
        ver (Falso::pico == 1.0f, "micro: con demasiada ganancia no pasa del maximo", juce::String (Falso::pico.load(), 3));

        // Se quita la otra entrada en Ajustes: la elegida cambia de sitio entre las abiertas, pero sigue siendo la misma
        s.gainDb = 0.0f;
        talk.setSettings (s);
        talk.stop();
        abrir (2);
        esperar (250);
        Falso::limpiar();
        const auto por = talk.press (Talkback::mouse);
        esperar (200);
        ver (por.isEmpty() && std::abs (Falso::pico - 0.25f) < 0.001f, "micro: con menos entradas abiertas, sigue siendo la elegida", por + juce::String (Falso::pico.load(), 3));
        abrir (1);
        esperar (250);
        ver (! talk.isOn() && talk.whyNot().contains ("Micro 2"), "micro: si se cierra esa entrada, se apaga y lo explica");
        Connect::setTestApi (nullptr);
    }

    dm.removeAudioCallback (&sesion);
    dm.closeAudioDevice();
    engine.getPropertyStorage().getPropertiesFile().clear();
}
}

void pruebasTalkback()
{
    pruebasMicro();

    te::Engine engine ("TxSound Studio Pruebas Talkback", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPropertyStorage().getPropertiesFile().clear();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-talkback") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Hablar.txstudio"));
        te::Edit* abierta = edit.get();
        Tarjeta tarjeta (engine);
        tarjeta.fijo = 0.25f;
        edit->getTransport().ensureContextAllocated();
        Talkback talk (engine);
        talk.getEdit = [&] { return abierta; };
        tarjeta.conectar (edit->getCurrentPlaybackContext());
        esperar (100);

        // --- Lo que hace falta para hablar
        ver (Connect::state (abierta) == Connect::State::absent && talk.press (Talkback::mouse).contains ("Connect") && ! talk.isOn(), "talkback: sin Connect en la sesion no se enciende, y dice que falta");
        Connect::setTestApi (Falso::api());
        Falso::quienes = -1;
        ver (Connect::state (abierta) == Connect::State::noSender && talk.whyNot().isNotEmpty(), "talkback: avisa si falta el Envio");
        Falso::quienes = 7;
        ver (Connect::listenersText (7) == juce::String::fromUTF8 ("Locución, Dirección y Dirección 2") && Connect::listenersText (1) == juce::String::fromUTF8 ("Dirección") && Connect::listenersText (0).isEmpty(), "talkback: dice quien escucha", Connect::listenersText (7));
        ver (talk.whyNot().isNotEmpty() && ! talk.isInputReady(), "talkback: de fabrica no hay ningun micro elegido");

        const auto entradas = talk.getInputs();
        ver (entradas.size() >= 1, "talkback: ve las entradas de la tarjeta", entradas.joinIntoString (" | "));
        auto s = talk.getSettings();
        s.input = entradas[0];
        s.dimDb = -15.0f;
        talk.setSettings (s);
        ver (talk.whyNot().isEmpty() && talk.isInputReady(), "talkback: con el micro elegido, listo", talk.whyNot());

        // --- Momentaneo
        Falso::limpiar();
        esperar (150);
        ver (Falso::muestras == 0 && Falso::encendido == 0, "talkback: apagado, no sale ni una muestra del micro");
        ver (talk.press (Talkback::mouse).isEmpty() && talk.isOn() && Falso::encendido == 1 && Falso::baja == -15.0f && Monitor::getTalkDim() == -15.0f, "talkback: al pulsar se enciende y baja lo demas, alli y aqui");
        tarjeta.pico = 0.0f;
        esperar (200);
        ver (Falso::muestras > 4800 && Falso::frecuencia == 48000.0, "talkback: el micro se envia mientras se pulsa", juce::String (Falso::muestras.load()) + " muestras");
        ver (tarjeta.pico == 0.0f, "talkback: el micro no sale por los altavoces", juce::String (tarjeta.pico.load(), 4));
        s.gainDb = 6.0f;
        talk.setSettings (s);
        esperar (50);
        ver (talk.isOn(), "talkback: cambiar la ganancia no lo apaga");
        talk.press (Talkback::surface);
        talk.release (Talkback::mouse);
        ver (talk.isOn(), "talkback: con dos botones pulsados, sigue hasta soltar los dos");
        talk.release (Talkback::surface);
        ver (! talk.isOn() && Falso::encendido == 0 && Monitor::getTalkDim() == 0.0f, "talkback: al soltar se apaga y todo vuelve a su nivel");
        Falso::limpiar();
        esperar (100);
        ver (Falso::muestras == 0, "talkback: y ya no sale nada");

        // --- Enclavado
        s.latched = true;
        talk.setSettings (s);
        talk.press (Talkback::mouse);
        talk.release (Talkback::mouse);
        ver (talk.isOn(), "talkback enclavado: sigue al soltar");
        talk.press (Talkback::surface);
        talk.release (Talkback::surface);
        ver (! talk.isOn(), "talkback enclavado: se apaga con la segunda pulsacion, desde cualquier boton");

        // --- No se queda abierto
        talk.press (Talkback::mouse);
        abierta = nullptr;
        Connect::setTestApi (nullptr);
        esperar (300);
        ver (! talk.isOn() && Falso::encendido == 0 && Monitor::getTalkDim() == 0.0f, "talkback: si se quita Connect o se cierra la sesion, se apaga");
        abierta = edit.get();
        Connect::setTestApi (Falso::api());
        talk.press (Talkback::mouse);
        s.input = "Otra";
        talk.setSettings (s);
        ver (! talk.isOn() && talk.whyNot().contains ("Otra"), "talkback: si la entrada deja de estar, se apaga y lo explica");
        s.input = entradas[0];
        s.latched = false;
        talk.setSettings (s);

        // --- Automatico: abierto en parada y reproduciendo, cerrado al grabar
        {
            s.automatic = true;
            talk.setSettings (s);
            esperar (150);
            ver (talk.isOn() && talk.isOpenByItself() && Falso::encendido == 1 && Falso::baja == 0.0f && Monitor::getTalkDim() == 0.0f, "talkback automatico: en parada, abierto y sin bajar nada");
            auto& tr = edit->getTransport();
            tr.play (false);
            esperar (250);
            ver (talk.isOpenByItself(), "talkback automatico: reproduciendo, abierto");
            talk.press (Talkback::mouse);
            ver (talk.isOn() && ! talk.isOpenByItself() && Falso::baja == -15.0f, "talkback automatico: al pulsar, ademas baja lo demas");
            talk.release (Talkback::mouse);
            ver (talk.isOpenByItself() && Falso::baja == 0.0f, "talkback automatico: al soltar, sigue abierto");
            tr.stop (false, false);

            auto pista = TrackHelpers::addAudioTrack (*edit, false, "Voz");
            for (auto in : engine.getDeviceManager().getWaveInputDevices())
            {
                in->setFilenameMask (dir.getFullPathName() + juce::File::getSeparatorString() + "%track%_%take%");
                TrackHelpers::assignInput (*pista, in);
                break;
            }
            TrackHelpers::setArmed (*pista, true);
            te::EditFileOperations (*edit).save (true, true, false);
            Recorder rec (*edit);
            esperar (200);
            const auto error = rec.press();
            ver (error.isEmpty() && tr.isRecording() && ! talk.isOn() && Falso::encendido == 0, "talkback automatico: al grabar se cierra en el acto", error);
            esperar (300);
            Falso::limpiar();
            esperar (150);
            ver (! talk.isOn() && Falso::muestras == 0, "talkback automatico: y sigue cerrado mientras se graba");
            talk.press (Talkback::mouse);
            ver (talk.isOn(), "talkback automatico: grabando se puede hablar pulsando");
            talk.release (Talkback::mouse);
            ver (! talk.isOn(), "talkback automatico: y al soltar se vuelve a cerrar");
            tr.stop (false, false);
            esperar (300);
            ver (talk.isOpenByItself(), "talkback automatico: al parar se abre solo");
            s.automaticDim = true;
            talk.setSettings (s);
            ver (Falso::baja == -15.0f, "talkback automatico: si se pide, baja lo demas tambien solo");
            s.automatic = s.automaticDim = false;
            talk.setSettings (s);
            ver (! talk.isOn() && Falso::encendido == 0 && Monitor::getTalkDim() == 0.0f, "talkback automatico: al quitarlo se cierra");
        }

        // --- Controladora
        engine.getPropertyStorage().setProperty (te::SettingID::xtCount, 0);
        Controllers::initialise (engine);
        auto ctl = [&] (const juce::String& n) { auto c = Controllers::find (engine, n); return c != nullptr ? &c->getControlSurface() : nullptr; };
        auto mcu = dynamic_cast<StudioMackie*> (ctl (Controllers::mcuName()));
        auto hui = dynamic_cast<HuiSurface*> (ctl (HuiSurface::name));
        ver (mcu != nullptr && hui != nullptr, "talkback: controladoras de Studio");

        if (mcu != nullptr && hui != nullptr)
        {
            auto nota = [&] (int n, bool baja) { mcu->acceptMidiMessageInt (0, juce::MidiMessage (0x90, n, baja ? 0x7f : 0)); };
            talk.learnButton();
            nota (0x38, true);
            ver (! talk.isLearning() && talk.getButton().name() == "F3" && ! talk.isOn(), "talkback: aprende el boton de la Mackie, sin encenderse", talk.getButton().name());
            nota (0x38, false);
            nota (0x38, true);
            const bool on = talk.isOn();
            nota (0x38, false);
            ver (on && ! talk.isOn(), "talkback: ese boton habla mientras se pulsa");
            nota (0x39, true);
            ver (! talk.isOn(), "talkback: los demas botones, no");
            nota (0x39, false);

            std::vector<juce::MidiMessage> enviados;
            hui->onSend = [&] (const juce::MidiMessage& m) { enviados.push_back (m); };
            auto cc = [&] (int a, int b) { hui->acceptMidiMessage (0, juce::MidiMessage (0xb0, a, b)); };
            auto boton = [&] (int zona, int puerto, bool baja) { cc (0x0f, zona); cc (0x2f, (baja ? 0x40 : 0) | puerto); };
            talk.learnButton();
            boton (0x16, 2, true);
            boton (0x16, 2, false);
            ver (talk.getButton() == Talkback::Button { Talkback::Button::hui, 0x16, 2 }, "talkback: y el de una HUI");
            enviados.clear();
            boton (0x16, 2, true);
            bool luz = false;
            for (size_t i = 0; i + 1 < enviados.size(); ++i)
                luz = luz || (enviados[i].getRawData()[2] == 0x16 && enviados[i + 1].getRawData()[1] == 0x2c && enviados[i + 1].getRawData()[2] == 0x42);
            ver (talk.isOn() && luz, "talkback: y se le enciende la luz");
            boton (0x16, 2, false);
            ver (! talk.isOn(), "talkback: al soltarlo se apaga");
            hui->onSend = nullptr;
        }

        // --- Se recuerda
        {
            const auto guardado = Talkback::Button::fromString (talk.getButton().toString());
            ver (guardado == talk.getButton() && Talkback::Button::fromString ("basura").kind == Talkback::Button::none, "talkback: el boton se guarda");
        }

        // --- Video
        juce::Image imagen (juce::Image::RGB, 64, 36, true, juce::SoftwareImageType());
        imagen.clear (imagen.getBounds(), juce::Colour (0xff204080));
        Connect::sendPicture (*Falso::api(), imagen);
        ver (Falso::ancho == 64 && Falso::alto == 36 && Falso::color == 0xff204080, "video por Connect: la imagen, con sus colores", juce::String::toHexString ((int) Falso::color));
        Connect::sendPicture (*Falso::api(), {});
        ver (Falso::ancho == 640 && Falso::color == 0, "video por Connect: fuera del video, negro");
        Connect::stopPicture (*Falso::api());
        ver (Falso::ancho == 0, "video por Connect: deja de enviarse");

        talk.stop();
        Connect::setTestApi (nullptr);
        edit->getTransport().freePlaybackContext();
    }

    engine.getPropertyStorage().getPropertiesFile().clear();
    dir.deleteRecursively();
}
