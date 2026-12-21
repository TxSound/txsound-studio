#include "LoudnessExport.h"
#include "MeterTapPlugin.h"
#include "dsp/Loudness.h"
#include <juce_dsp/juce_dsp.h>

namespace txs::LoudnessExport
{

namespace
{
    /** Pico real (true peak) aproximado con sobremuestreo x4, como pide ITU-R BS.1770. */
    struct TruePeakMeter
    {
        void prepare (int numChannels, int blockSize)
        {
            os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numChannels, 2,
                     juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
            os->initProcessing ((size_t) blockSize);
        }

        void process (juce::AudioBuffer<float>& buffer, int numSamples)
        {
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(),
                                                (size_t) buffer.getNumChannels(), (size_t) numSamples);
            auto up = os->processSamplesUp (block);

            for (size_t c = 0; c < up.getNumChannels(); ++c)
            {
                auto* d = up.getChannelPointer (c);

                for (size_t i = 0; i < up.getNumSamples(); ++i)
                    peak = juce::jmax (peak, std::abs (d[i]));
            }

            for (int c = 0; c < buffer.getNumChannels(); ++c)
                for (int i = 0; i < numSamples; ++i)
                    peak = juce::jmax (peak, std::abs (buffer.getSample (c, i)));
        }

        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        float peak = 0.0f;
    };

    constexpr int blockSize = 4096;
}

void measureFile (const juce::File& file, float& lufs, float& truePeakDb, double& lengthSeconds)
{
    lufs = -100.0f;
    truePeakDb = -100.0f;
    lengthSeconds = 0.0;

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));

    if (reader == nullptr)
        return;

    const int numChans = (int) juce::jmin (2u, reader->numChannels);
    lengthSeconds = (double) reader->lengthInSamples / reader->sampleRate;

    tx::LoudnessMeter meter;
    meter.prepare (reader->sampleRate, numChans);
    TruePeakMeter tp;
    tp.prepare (numChans, blockSize);

    juce::AudioBuffer<float> buffer (numChans, blockSize);

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
        buffer.clear();
        reader->read (&buffer, 0, n, pos, true, numChans > 1);
        meter.process (buffer.getArrayOfReadPointers(), numChans, n);
        tp.process (buffer, n);
    }

    lufs = meter.getIntegrated();
    truePeakDb = juce::Decibels::gainToDecibels (tp.peak, -100.0f);
}

Result exportMix (te::Edit& edit, const Settings& s)
{
    Result result;

    const auto length = edit.getLength();

    if (length <= te::TimeDuration())
    {
        result.error = "La sesion esta vacia: no hay nada que exportar.";
        return result;
    }

    if (! s.destination.getParentDirectory().createDirectory())
    {
        result.error = "No se puede escribir en la carpeta de destino.";
        return result;
    }

    // 1) Render intermedio en coma flotante de 32 bits (sin recortes)
    auto temp = s.destination.getSiblingFile (s.destination.getFileNameWithoutExtension() + "_tmp_render.wav");
    temp.deleteFile();

    te::Renderer::Parameters p (edit);
    p.destFile = temp;
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = s.sampleRate;
    p.blockSizeForAudio = 512;
    p.time = { te::TimePosition(), te::TimePosition() + length };
    p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    p.usePlugins = true;
    p.useMasterPlugins = true;
    p.canRenderInMono = false;
    p.checkNodesForAudio = false;

    // Sin el motor en vivo mientras dura: si no, los dos mueven a la vez los mismos plugins y faders
    juce::File rendered;
    {
        edit.getTransport().stop (false, true);
        const te::Edit::ScopedRenderStatus soloRender (edit, true);
        rendered = te::Renderer::renderToFile ("Exportando la mezcla", p);
    }

    if (! rendered.existsAsFile())
    {
        result.error = "No se ha podido renderizar la mezcla.";
        return result;
    }

    // El render pasa por la toma de medida del master: su medida integrada ya no es la de la escucha
    if (auto tap = MeterTapPlugin::findOnMaster (edit))
        tap->resetIntegrated();

    // 2) Medida
    measureFile (rendered, result.sourceLufs, result.sourceTruePeak, result.lengthSeconds);

    float gainDb = 0.0f;

    if (s.normaliseLoudness && result.sourceLufs > -70.0f)
    {
        gainDb = s.targetLufs - result.sourceLufs;

        // El pico real resultante no puede pasar del techo
        const float maxGain = s.truePeakCeiling - result.sourceTruePeak;

        if (gainDb > maxGain)
        {
            gainDb = maxGain;
            result.limitedByTruePeak = true;
        }
    }

    result.appliedGainDb = gainDb;

    // 3) Archivo final con la ganancia aplicada (y dither TPDF si es de 16 bits)
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (rendered));

    if (reader == nullptr)
    {
        result.error = "No se ha podido leer el render intermedio.";
        return result;
    }

    s.destination.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out (s.destination.createOutputStream());

    if (out == nullptr)
    {
        result.error = "No se puede crear el archivo de destino.";
        return result;
    }

    juce::WavAudioFormat wav;
    const auto numChans = (int) reader->numChannels;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), reader->sampleRate,
                                                                         (unsigned int) numChans, s.bitDepth, {}, 0));
    if (writer == nullptr)
    {
        result.error = "Formato de archivo no admitido.";
        return result;
    }

    out.release();

    const float gain = juce::Decibels::decibelsToGain (gainDb);
    const bool dither = s.bitDepth == 16;
    const float lsb = 1.0f / 32768.0f;
    juce::Random rnd;
    juce::AudioBuffer<float> buffer (numChans, blockSize);

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
        reader->read (&buffer, 0, n, pos, true, true);
        buffer.applyGain (0, n, gain);

        if (dither)
            for (int c = 0; c < numChans; ++c)
                for (int i = 0; i < n; ++i)
                    buffer.addSample (c, i, (rnd.nextFloat() - rnd.nextFloat()) * lsb);

        writer->writeFromAudioSampleBuffer (buffer, 0, n);
    }

    writer.reset();
    reader.reset();
    rendered.deleteFile();

    // 4) Comprobacion del resultado (lo que el alumno debe verificar siempre)
    double len = 0.0;
    measureFile (s.destination, result.finalLufs, result.finalTruePeak, len);
    result.ok = true;
    return result;
}

} // namespace txs::LoudnessExport
