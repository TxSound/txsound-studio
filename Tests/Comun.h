#pragma once
// Lo comun a las pruebas con el motor real.
#include "engine/Routing.h"
#include <tracktion_engine/tracktion_engine.h>
#include <cstdio>

namespace te = tracktion;

inline int fallos = 0;
inline void ver (bool ok, const char* que, const juce::String& valor = {})
{
    std::printf ("%s  %s%s\n", ok ? "bien " : "FALLO", que, valor.isEmpty() ? "" : (" [" + valor + "]").toRawUTF8());
    if (! ok) ++fallos;
}

inline bool cerca (double a, double b) { return std::abs (a - b) < 1.0e-6; }

/** WAV de 2 s a 48 kHz con marca de tiempo BWF (muestras desde medianoche). */
inline juce::File escribirBwf (const juce::File& f, juce::int64 timeReference)
{
    juce::WavAudioFormat wav;
    juce::StringPairArray meta;
    meta.set (juce::WavAudioFormat::bwavTimeReference, juce::String (timeReference));
    meta.set (juce::WavAudioFormat::bwavDescription, "prueba");
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 1, 24, meta, 0));
    juce::AudioBuffer<float> b (1, 96000);
    b.clear();
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

/** Ejecuta las tareas (render) en el mismo hilo: el UIBehaviour por defecto no las ejecuta. */
struct UiPruebas : public te::UIBehaviour
{
    te::Edit* enFoco = nullptr;
    te::SelectionManager* seleccion = nullptr;
    te::Edit* getCurrentlyFocusedEdit() override                         { return enFoco; }
    te::SelectionManager* getCurrentlyFocusedSelectionManager() override { return seleccion; }

    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
    {
        while (job.runJob() != juce::ThreadPoolJob::jobHasFinished) {}
    }
};

/** Como en la app: ninguna controladora de Tracktion (Mackie y HUI los anade Controllers). */
struct MotorPruebas : public te::EngineBehaviour
{
    // Sin abrir la tarjeta de sonido ni los puertos MIDI: las pruebas renderizan sin dispositivos
    bool autoInitialiseDeviceManager() override { return false; }
    bool interpolateAutomation() override { return false; }
    bool shouldProcessAuxSendWhenTrackIsMuted (te::AuxSendPlugin& s) override { return txs::Routing::sendsWhileSilent (s); }
    bool arePluginsRemappedWhenTempoChanges() override { return false; }

    ControlSurfaces getDesiredControlSurfaces() override
    {
        ControlSurfaces c;
        c.mackieMCU = c.mackieC4 = c.iconProG2 = c.tranzport = c.alphaTrack = c.remoteSL = c.remoteSLCompact = c.automap = false;
        return c;
    }
};

inline double inicioDe (te::Clip* c) { return c->getPosition().getStart().inSeconds(); }

/** WAV estereo de 1 s a 48 kHz: seno de 1 kHz a -6 dBFS. */
inline juce::File escribirSeno (const juce::File& f)
{
    juce::WavAudioFormat wav;
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 2, 24, {}, 0));
    juce::AudioBuffer<float> b (2, 48000);

    for (int i = 0; i < b.getNumSamples(); ++i)
        b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / 48000.0));

    b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

/** Renderiza la mezcla del primer segundo (como Exportar) y devuelve el pico. */
inline float picoDelRender (te::Edit& edit, const juce::File& destino)
{
    destino.deleteFile();
    te::Renderer::Parameters p (edit);
    p.destFile = destino;
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = 48000.0;
    p.blockSizeForAudio = 512;
    p.time = { te::TimePosition(), te::TimePosition::fromSeconds (1.0) };
    p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    p.usePlugins = true;
    p.useMasterPlugins = true;
    p.canRenderInMono = false;
    p.checkNodesForAudio = false;

    auto f = te::Renderer::renderToFile ("Prueba", p);
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));

    if (r == nullptr)
        return -1.0f;

    juce::Range<float> rangos[2];
    r->readMaxLevels (0, r->lengthInSamples, rangos, 2);
    return juce::jmax (rangos[0].getEnd(), -rangos[0].getStart(), rangos[1].getEnd(), -rangos[1].getStart());
}

