#pragma once
// Audio de las pruebas: archivos, mezcla y una tarjeta de sonido simulada.
#include "Comun.h"

namespace
{
te::TimePosition seg (double s)                 { return te::TimePosition::fromSeconds (s); }
te::TimeRange zona (double a, double b)         { return { seg (a), seg (b) }; }

/** Ajustes de una app de pruebas en los que no hay tarjeta de sonido. */
void ajustesSinTarjeta (const char* app, bool limpiar = true)
{
    te::PropertyStorage ajustes (app);
    if (limpiar) ajustes.getPropertiesFile().clear();
    juce::XmlElement x ("DEVICESETUP");
    x.setAttribute ("deviceType", "Windows Audio");
    x.setAttribute ("audioOutputDeviceName", "");
    x.setAttribute ("audioInputDeviceName", "");
    ajustes.setXmlProperty (te::SettingID::audio_device_setup, x);
    ajustes.flushSettingsToDisk();
}

/** Archivo mono de 24 bits a 48 kHz, con una funcion del tiempo. */
juce::File escribir (const juce::File& f, double dur, std::function<float (double)> v)
{
    juce::WavAudioFormat wav;
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 1, 24, {}, 0));
    juce::AudioBuffer<float> b (1, (int) (dur * 48000.0));
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, v (i / 48000.0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

/** Mezcla de la sesion entre a y b, canal izquierdo a 48 kHz. */
juce::AudioBuffer<float> mezcla (te::Edit& edit, const juce::File& destino, double a, double b)
{
    destino.deleteFile();
    te::Renderer::Parameters p (edit);
    p.destFile = destino;
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = 48000.0;
    p.blockSizeForAudio = 512;
    p.time = zona (a, b);
    p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    p.usePlugins = p.useMasterPlugins = true;
    p.canRenderInMono = p.checkNodesForAudio = false;
    auto f = te::Renderer::renderToFile ("Prueba", p);
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> out;
    if (r == nullptr) return out;
    out.setSize (1, (int) r->lengthInSamples);
    r->read (&out, 0, out.getNumSamples(), 0, true, false);
    return out;
}

float nivel (const juce::AudioBuffer<float>& b, double a, double z)
{
    const int i = (int) (a * 48000.0), n = (int) ((z - a) * 48000.0);
    return i + n <= b.getNumSamples() ? b.getMagnitude (0, i, n) : -1.0f;
}


/** Una tarjeta de sonido simulada: un hilo que pide bloques sin parar, a unas 3 veces el tiempo real. La entrada es
    funcion de la posicion (sin contar las vueltas del ciclo): asi se comprueba tambien que lo grabado cae en su sitio. */
struct Tarjeta : juce::Thread
{
    static constexpr int bloque = 480;
    static constexpr double velocidad = 3.0;
    const int salidas;

    explicit Tarjeta (te::Engine& e, int numSalidas = 2) : Thread ("Tarjeta simulada"), salidas (numSalidas), io (e.getDeviceManager().getHostedAudioDeviceInterface())
    {
        te::HostedAudioDeviceInterface::Parameters p;
        p.sampleRate = 48000.0;
        p.blockSize = bloque;
        p.inputChannels = 1;
        p.outputChannels = salidas;
        io.initialise (p);
        io.prepareToPlay (48000.0, bloque);
        e.getDeviceManager().dispatchPendingUpdates();
        // Va mas deprisa que el tiempo real: sin esto el motor lo toma por una sobrecarga y salta bloques
        e.getDeviceManager().setCpuLimitBeforeMuting (1.0e6);
    }

    ~Tarjeta() override { stopThread (2000); }

    void run() override
    {
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (salidas, bloque);

        for (juce::int64 n = 0; ! threadShouldExit();)
        {
            if (n * 1000.0 * bloque / 48000.0 > (juce::Time::getMillisecondCounterHiRes() - t0) * velocidad)
            {
                wait (1);
                continue;
            }

            {
                const juce::ScopedLock sl (lock);
                const float v = entrada != nullptr && ctx->isPlaying() ? entrada (ctx->getUnloopedPosition().inSeconds() + 1.0e-4) : fijo.load();
                for (int c = 0; c < salidas; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), v, bloque);

                if (porMuestra)
                    for (int i = 0; i < bloque; ++i)
                        for (int c = 0; c < salidas; ++c) b.setSample (c, i, porMuestra (n * bloque + i));
            }

            {
                const juce::ScopedLock sl (lock);       // como en una tarjeta de verdad: no se reinicia a mitad de un bloque
                io.processBlock (b, midi);
            }

            pico = juce::jmax (pico.load(), b.getMagnitude (0, bloque));
            for (int c = 0; c < juce::jmin (4, salidas); ++c) picos[c] = juce::jmax (picos[c].load(), b.getMagnitude (c, 0, bloque));
            if (alBloque) alBloque (b);
            ++n;
        }
    }

    void conectar (te::EditPlaybackContext* c)                  { ctx = c; startThread(); }
    void ponerMuestra (std::function<float (juce::int64)> f)    { const juce::ScopedLock sl (lock); porMuestra = std::move (f); }
    void poner (std::function<float (double)> f)                { const juce::ScopedLock sl (lock); entrada = std::move (f); }

    /** Espera (con la interfaz viva) a que la reproduccion llegue a u segundos, contando las vueltas del ciclo. */
    bool hasta (double u)
    {
        for (int i = 0; i < 800; ++i)
        {
            if (ctx->getUnloopedPosition().inSeconds() >= u) return true;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
        return false;
    }

    te::HostedAudioDeviceInterface& io;
    te::EditPlaybackContext* ctx = nullptr;
    juce::CriticalSection lock;
    std::function<float (double)> entrada;
    std::function<float (juce::int64)> porMuestra;      // cuenta desde que se encendio la tarjeta, suene o no: para comprobar que no falta ni una muestra
    std::atomic<float> fijo { 0.0f };           // sin funcion: esto. No mira ctx, que al exportar se rehace
    std::atomic<float> pico { 0.0f }, picos[4] {};
    std::function<void (const juce::AudioBuffer<float>&)> alBloque;     // en su hilo; se pone antes de conectar
};
} // namespace
