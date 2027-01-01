#include "Listen.h"
#include "Reference.h"
#include "Exporter.h"
#include "ListenOnly.h"
#include "Markers.h"
#include "MeterTapPlugin.h"
#include "Mp3.h"
#include "Routing.h"
#include "Stems.h"
#include "SessionName.h"
#include "Versions.h"
#include "Identify.h"
#include "SessionTimecode.h"
#include "dsp/Loudness.h"
#include "ui/Text.h"
#include <juce_dsp/juce_dsp.h>
#include <tracktion_graph/tracktion_graph.h>
#include <map>
#include <set>

using tx::T;

namespace txs::Exporter
{
namespace
{
constexpr int blockSize = 4096;

/** Pico real (true peak) aproximado con sobremuestreo x4, como pide ITU-R BS.1770. */
struct TruePeakMeter
{
    void prepare (int numChannels)
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numChannels, 2,
                 juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
        os->initProcessing ((size_t) blockSize);
    }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) buffer.getNumChannels(), (size_t) numSamples);
        auto up = os->processSamplesUp (block);

        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            auto* d = up.getChannelPointer (c);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
                peak = juce::jmax (peak, std::abs (d[i]));
        }

        peak = juce::jmax (peak, buffer.getMagnitude (0, numSamples));
    }

    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    float peak = 0.0f;
};

//==============================================================================
/** La senal de una pista durante el render, a un WAV intermedio de 32 bits en coma flotante o a quien la escucha. */
struct Tap
{
    juce::File file;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    Listener listener;
    juce::int64 startSample = 0, remaining = 0, toDrop = 0;
    bool inGraph = false, failed = false;

    bool open (const juce::File& f, double rate, juce::int64 start, juce::int64 length)
    {
        file = f;
        startSample = start;
        remaining = length;
        auto out = f.createOutputStream();

        if (out == nullptr)
            return false;

        writer.reset (juce::WavAudioFormat().createWriterFor (out.get(), rate, 2, 32, {}, 0));

        if (writer != nullptr)
            out.release();

        return writer != nullptr;
    }

    /** Desde el hilo del render, un bloque detras de otro. */
    void write (juce::int64 blockStart, const float* left, const float* right, int n)
    {
        if ((writer == nullptr && listener == nullptr) || blockStart < startSample)      // todavia calentando los plugins
            return;

        const int skip = (int) juce::jmin ((juce::int64) n, toDrop);
        toDrop -= skip;
        const int num = (int) juce::jmin ((juce::int64) (n - skip), remaining);

        if (num <= 0)
            return;

        const float* chans[] = { left + skip, right + skip };
        remaining -= num;

        if (listener != nullptr)
            return listener (chans[0], chans[1], num);

        failed = ! writer->writeFromFloatArrays (chans, 2, num) || failed;
    }
};

/** Deja pasar la senal de la pista tal cual y la copia a su Tap. */
class TapNode final : public te::graph::Node
{
public:
    TapNode (std::unique_ptr<te::graph::Node> n, Tap& t, size_t trackID) : input (std::move (n)), tap (t), id (trackID)
    {
        tap.inGraph = true;
    }

    te::graph::NodeProperties getNodeProperties() override
    {
        auto p = input->getNodeProperties();

        if (p.nodeID != 0)
            te::hash_combine (p.nodeID, id ^ (size_t) 0x5478536f756e64ull);

        return p;
    }

    std::vector<te::graph::Node*> getDirectInputNodes() override    { return { input.get() }; }
    bool isReadyToProcess() override                                { return input->hasProcessed(); }

    void prepareToPlay (const te::graph::PlaybackInitialisationInfo& info) override
    {
        // Lo que retrasan los plugins hasta aqui (el resto de la mezcla lleva su propio retraso)
        tap.toDrop = input->getNodeProperties().latencyNumSamples;
        silence.assign ((size_t) info.blockSize, 0.0f);
    }

    void process (ProcessContext& pc) override
    {
        auto source = input->getProcessedOutput();
        pc.buffers.midi.copyFrom (source.midi);
        setAudioOutput (input.get(), source.audio);

        const auto chans = source.audio.getNumChannels();
        const auto n = (int) pc.numSamples;
        const float* left = chans > 0 ? source.audio.getIterator (0).sample : silence.data();
        tap.write (pc.referenceSampleRange.getStart(), left, chans > 1 ? source.audio.getIterator (1).sample : left, n);
    }

private:
    std::unique_ptr<te::graph::Node> input;
    Tap& tap;
    size_t id;
    std::vector<float> silence;
};

/** Mientras vive, las pistas pedidas llevan su toma en el grafo del render. */
struct ScopedTaps
{
    explicit ScopedTaps (std::map<te::EditItemID, Tap>& taps)
    {
        te::txsRenderTap = [&taps] (te::AudioTrack& t, std::unique_ptr<te::graph::Node> n) -> std::unique_ptr<te::graph::Node>
        {
            auto it = taps.find (t.itemID);

            if (it == taps.end() || n == nullptr)
                return n;

            return std::make_unique<TapNode> (std::move (n), it->second, (size_t) t.itemID.getRawID());
        };
    }

    ~ScopedTaps()           { te::txsRenderTap = nullptr; }
};

//==============================================================================
std::unique_ptr<juce::AudioFormat> makeFormat (Type t)
{
    switch (t)
    {
        case Type::wav:     return std::make_unique<juce::WavAudioFormat>();
        case Type::aiff:    return std::make_unique<juce::AiffAudioFormat>();
        case Type::flac:    return std::make_unique<juce::FlacAudioFormat>();
        case Type::ogg:     return std::make_unique<juce::OggVorbisAudioFormat>();
        case Type::mp3:     break;          // Mp3::createWriter
    }

    return {};
}

int bitsFor (const Format& f)
{
    return f.type == Type::ogg || f.type == Type::mp3 ? 32 : f.type == Type::wav ? f.bits : juce::jmin (24, f.bits);
}

/** El MP3 no pasa de 48 kHz. */
double rateFor (const Format& f)
{
    if (f.type != Type::mp3)    return f.rate;
    return std::fmod (f.rate, 44100.0) == 0.0 ? 44100.0 : 48000.0;
}

/** Los escritores terminan el archivo al destruirse (la cabecera, el final de un FLAC o de un MP3) y ya no pueden decir si
    ese ultimo trozo no ha cabido. Escriben a traves de este, y el archivo lo cierra Studio y lo comprueba. */
struct Through final : juce::OutputStream
{
    Through (juce::FileOutputStream& f, bool& bad) : to (f), failed (bad) {}

    void flush() override                               { to.flush(); }
    bool setPosition (juce::int64 p) override           { return to.setPosition (p); }
    juce::int64 getPosition() override                  { return to.getPosition(); }

    bool write (const void* data, size_t n) override
    {
        const bool full = diskFullAtForTests >= 0 && to.getPosition() + (juce::int64) n > diskFullAtForTests;
        failed = full || ! to.write (data, n) || failed;
        return ! failed;
    }

    juce::FileOutputStream& to;
    bool& failed;
};

using Progress = std::function<bool (double)>;     // false: cancelar

/** Del intermedio al archivo final: ganancia, mono, dither y formato. Se escribe con otro nombre y se renombra al acabar. */
/** Hasta donde llega un render hecho con sitio de sobra para la cola. samples 0: entero. fade: si la cola no acaba a tiempo. */
struct End { juce::int64 samples = 0, fade = 0; };

struct UntilReader final : juce::AudioFormatReader
{
    UntilReader (std::unique_ptr<juce::AudioFormatReader> r, End e) : juce::AudioFormatReader (nullptr, "TxSound"), from (std::move (r)), end (e)
    {
        sampleRate = from->sampleRate;
        bitsPerSample = from->bitsPerSample;
        numChannels = from->numChannels;
        usesFloatingPointData = true;           // el intermedio es siempre de 32 bits en coma flotante
        lengthInSamples = juce::jmin (from->lengthInSamples, end.samples);
    }

    bool readSamples (int* const* dest, int chans, int offset, juce::int64 start, int n) override
    {
        clearSamplesBeyondAvailableLength (dest, chans, offset, start, n, lengthInSamples);
        if (n <= 0) return true;
        const bool ok = from->readSamples (dest, chans, offset, start, n);
        for (int c = 0; end.fade > 0 && c < chans; ++c)
            if (auto* x = reinterpret_cast<float*> (dest[c]))
                for (int i = 0; i < n; ++i)
                    if (const auto left = lengthInSamples - 1 - (start + i); left < end.fade) x[offset + i] *= (float) left / (float) end.fade;
        return ok;
    }

    std::unique_ptr<juce::AudioFormatReader> from;
    const End end;
};

std::unique_ptr<juce::AudioFormatReader> openUntil (std::unique_ptr<juce::AudioFormatReader> r, const End& e)
{
    if (r == nullptr || e.samples <= 0 || (e.samples >= r->lengthInSamples && e.fade <= 0)) return r;
    return std::make_unique<UntilReader> (std::move (r), e);
}

/** La ultima muestra que suena en ese archivo, desde el final y sin pasar de from. -90 dBFS ya es silencio. */
juce::int64 lastSound (const juce::File& f, juce::int64 from)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    if (r == nullptr) return from;
    constexpr int n = 16384;
    const float silence = juce::Decibels::decibelsToGain (-90.0f);
    juce::AudioBuffer<float> b (2, n);
    for (auto end = r->lengthInSamples; end > from;)
    {
        const auto start = juce::jmax (from, end - n);
        const int count = (int) (end - start);
        r->read (&b, 0, count, start, true, true);
        for (int i = count; --i >= 0;)
            if (std::abs (b.getSample (0, i)) > silence || std::abs (b.getSample (1, i)) > silence) return start + i + 1;
        end = start;
    }
    return from;
}

juce::String convert (const juce::File& source, const Format& f, const juce::StringPairArray& meta, FileResult& r, const Progress& progress, const End& until)
{
    const auto writeError = T ("No se puede escribir en ") + r.file.getFullPathName();
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (source));

    // Si el disco se lleno al escribirlo, puede estar corto o sin acabar aunque se deje abrir
    if (reader == nullptr || reader->lengthInSamples <= 0
         || source.getSize() < reader->lengthInSamples * (juce::int64) reader->numChannels * (juce::int64) reader->bitsPerSample / 8)
        return T ("El render intermedio no está completo. Comprueba que hay sitio en el disco: ") + source.getParentDirectory().getParentDirectory().getFullPathName();
    reader = openUntil (std::move (reader), until);

    const auto partial = r.file.getSiblingFile (r.file.getFileName() + ".parcial");
    partial.deleteFile();
    const int bits = bitsFor (f), chans = f.mono ? 1 : 2;
    juce::String error;
    float peak = 0.0f;
    bool cut = false;

    {
        auto disk = partial.createOutputStream();

        if (disk == nullptr)
            return writeError;

        std::unique_ptr<juce::OutputStream> out = std::make_unique<Through> (*disk, cut);
        std::unique_ptr<juce::AudioFormatWriter> writer;

        if (f.type == Type::mp3)
            writer = Mp3::createWriter (out.get(), reader->sampleRate, chans, f.kbps);
        else
            writer.reset (makeFormat (f.type)->createWriterFor (out.get(), reader->sampleRate, (unsigned int) chans, bits, meta,
                                                                f.type == Type::ogg ? 9 : f.type == Type::flac ? 5 : 0));

        if (writer == nullptr)
        {
            out.reset();
            disk.reset();
            partial.deleteFile();
            return T ("Formato de archivo no admitido: ") + describe (f);
        }

        auto* stream = out.release();
        juce::ignoreUnused (stream);
        const float gain = juce::Decibels::decibelsToGain (r.gainDb);
        const float lsb = 1.0f / 32768.0f;
        juce::Random rnd;
        juce::AudioBuffer<float> buffer (2, blockSize);

        for (juce::int64 pos = 0; pos < reader->lengthInSamples && error.isEmpty(); pos += blockSize)
        {
            const int n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
            reader->read (&buffer, 0, n, pos, true, true);

            if (f.mono)
            {
                buffer.addFrom (0, 0, buffer, 1, 0, n);
                buffer.applyGain (0, 0, n, 0.5f);
            }

            for (int c = 0; c < chans; ++c) buffer.applyGain (c, 0, n, gain * r.balance[c]);

            for (int c = 0; c < chans; ++c)
                peak = juce::jmax (peak, buffer.getMagnitude (c, 0, n));

            if (bits == 16)
                for (int c = 0; c < chans; ++c)
                    for (int i = 0; i < n; ++i)
                        buffer.addSample (c, i, (rnd.nextFloat() - rnd.nextFloat()) * lsb);

            const float* data[] = { buffer.getReadPointer (0), buffer.getReadPointer (1) };

            if (! writer->writeFromFloatArrays (data, chans, n))
                error = writeError;
            else if (! progress ((double) pos / (double) reader->lengthInSamples))
                error = "cancelado";
        }

        writer.reset();                 // lo ultimo se escribe aqui
        disk->flush();

        if (error.isEmpty() && (cut || disk->getStatus().failed()))
            error = writeError;
    }

    if (error == writeError)
        error << T ("\nComprueba que hay sitio en el disco.");

    r.seconds = (double) reader->lengthInSamples / reader->sampleRate;
    r.silent = peak <= 1.0e-6f;
    r.clipped = peak > 1.0f && ! (f.type == Type::wav && bits == 32) && f.type != Type::mp3;     // el MP3 se mide descodificado

    if (error.isEmpty() && ! partial.moveFileTo (r.file))
        error = writeError;

    if (error.isNotEmpty())
        partial.deleteFile();

    return error;
}

//==============================================================================
/** ¿Suman los stems la mezcla? (0.71.1) Salvo ganancia, que el master puede llevar la suya. Se mide con lo que se acaba de renderizar. */
struct SumCheck
{
    struct Part { juce::File file; juce::String name; bool asked = false; };
    juce::File mix;
    std::vector<Part> parts;                // los stems pedidos y, sin pedir, todo lo demas que llega al master
    bool masterPlugins = false, quiet = false;      // quiet: solo interesa la ganancia
    double master[2] { 1.0, 1.0 };                  // la ganancia lineal del master, medida

    static constexpr double tolerance = 1.0e-6;     // -60 dB: por debajo, no se oye

    /** Vacio: suman, o no hay nada que comprobar. */
    juce::String run (const End& until, const std::function<bool()>& stop)
    {
        juce::WavAudioFormat wav;
        auto open = [&] (const juce::File& f) { return openUntil (std::unique_ptr<juce::AudioFormatReader> (wav.createReaderFor (f.createInputStream().release(), true)), until); };
        const auto whole = open (mix);
        std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
        for (auto& p : parts) if (readers.push_back (open (p.file)); readers.back() == nullptr) return {};
        if (whole == nullptr) return {};

        constexpr int n = 16384;
        juce::AudioBuffer<float> m (2, n), x (2, n), asked (2, n), all (2, n);
        double mm[2] {}, aa[2] {}, am[2] {}, bb[2] {}, bm[2] {};
        std::vector<double> heard (parts.size(), 0.0);

        for (juce::int64 pos = 0; pos < whole->lengthInSamples; pos += n)
        {
            if (stop()) return {};
            const int count = (int) juce::jmin ((juce::int64) n, whole->lengthInSamples - pos);
            asked.clear();
            all.clear();
            whole->read (&m, 0, count, pos, true, true);
            for (size_t i = 0; i < parts.size(); ++i)
            {
                x.clear();
                readers[i]->read (&x, 0, count, pos, true, true);
                heard[i] = juce::jmax (heard[i], (double) x.getMagnitude (0, count));
                for (int c = 0; c < 2; ++c)
                {
                    all.addFrom (c, 0, x, c, 0, count);
                    if (parts[i].asked) asked.addFrom (c, 0, x, c, 0, count);
                }
            }
            for (int c = 0; c < 2; ++c)
            {
                const auto *pm = m.getReadPointer (c), *pa = asked.getReadPointer (c), *pb = all.getReadPointer (c);
                for (int i = 0; i < count; ++i)
                {
                    const double vm = pm[i], va = pa[i], vb = pb[i];
                    mm[c] += vm * vm; aa[c] += va * va; am[c] += va * vm; bb[c] += vb * vb; bm[c] += vb * vm;
                }
            }
        }

        const double total = mm[0] + mm[1];
        if (total <= 1.0e-9) return {};
        for (int c = 0; c < 2; ++c) if (bb[c] > 0.0) master[c] = juce::jmax (0.0, bm[c] / bb[c]);
        if (quiet) return {};
        auto left = [&] (const double* xx, const double* xm)
        {
            double r = 0.0;
            for (int c = 0; c < 2; ++c) r += mm[c] - (xx[c] > 0.0 ? xm[c] * xm[c] / xx[c] : 0.0);
            return juce::jmax (0.0, r) / total;
        };
        const double off = left (aa, am);
        if (off < tolerance) return {};

        juce::StringArray missing;
        for (size_t i = 0; i < parts.size(); ++i) if (! parts[i].asked && heard[i] > 1.0e-5) missing.add (T ("«") + parts[i].name + T ("»"));

        juce::String s = T ("Los stems no suman la mezcla (diferencia de ") + juce::String (juce::Decibels::gainToDecibels (std::sqrt (off)), 1).replaceCharacter ('.', ',') + T (" dB). ");
        if (! missing.isEmpty())
            s << T (missing.size() == 1 ? "Suena en la mezcla y no está entre los stems: " : "Suenan en la mezcla y no están entre los stems: ") << missing.joinIntoString (", ", 0, 6)
              << (missing.size() > 6 ? T (" y ") + juce::String (missing.size() - 6) + T (" más") : juce::String()) << ".";
        if (missing.isEmpty() || left (bb, bm) >= tolerance)
            s << (missing.isEmpty() ? "" : " ") << (masterPlugins ? T ("Los plugins del Master (o de la carpeta Stems) cambian el sonido de la suma.")
                                                                  : T ("Mira si el Master o la carpeta Stems llevan automatización o plugins."));
        return s;
    }
};

/** Medir y convertir los archivos de una pieza, con barra de progreso y sin bloquear la ventana. */
struct FinishJob : te::ThreadPoolJobWithProgress
{
    struct Item { juce::File source; FileResult result; Format format; bool isMix = false, withMix = false, done = false; };

    FinishJob (const juce::String& name, const Job& j) : ThreadPoolJobWithProgress (name), job (j) {}
    ~FinishJob() override                               { prepareForJobDeletion(); }

    float getCurrentTaskProgress() override             { return progress.load(); }

    JobStatus runJob() override
    {
        if (sum)
        {
            const auto said = sum->run (end, [this] { return shouldExit(); });
            if (said.isNotEmpty()) warnings.add (said);
            for (int c = 0; c < 2; ++c) master[c] = (float) sum->master[c];
            sum.reset();
        }

        // Un archivo por vuelta: entre uno y otro la ventana puede cancelar
        if (next < items.size() && error.isEmpty())
        {
            auto& i = items[next];
            auto& r = i.result;
            const auto base = (float) next / (float) items.size(), step = 1.0f / (float) items.size();
            double unused = 0.0;

            if (i.isMix)
            {
                float lufs = 0.0f, peak = 0.0f;

                if (job.level != Level::none)
                {
                    measureFile (i.source, lufs, peak, unused, i.format.mono, end);

                    if (job.level == Level::peak)
                    {
                        if (peak > -90.0f)
                            r.gainDb = job.truePeak - peak;
                    }
                    else if (lufs > -70.0f)
                    {
                        r.gainDb = job.lufs - lufs;

                        // El pico real resultante no puede pasar del techo
                        if (r.gainDb > job.truePeak - peak)
                        {
                            r.missingDb = r.gainDb - (job.truePeak - peak);
                            r.gainDb = job.truePeak - peak;
                            r.limitedByPeak = true;
                        }
                    }
                }
            }

            // Los stems, como la mezcla de su version: lo que se le ha dado para el nivel y lo que baja o sube el master
            if (i.isMix) mixGain = r.gainDb;
            else if (i.withMix) { r.gainDb = mixGain; for (int c = 0; c < 2; ++c) r.balance[c] = master[c]; }

            // La mezcla no sale con este formato, pero sus stems llevan su nivel: solo se mide
            if (r.file == juce::File())
            {
                ++next;
                if (next >= items.size() || items[next].source != i.source) i.source.deleteFile();
                return next < items.size() ? jobNeedsRunningAgain : (finished = true, jobHasFinished);
            }

            if (r.file.getParentDirectory().createDirectory().failed()) error = T ("No se puede escribir en ") + r.file.getParentDirectory().getFullPathName();
            else error = convert (i.source, i.format, i.format.type == Type::wav ? meta : juce::StringPairArray(), r, [&] (double p)
            {
                progress = base + step * (float) p * 0.9f;
                return ! shouldExit();
            }, end);

            if (error.isEmpty())
            {
                i.done = true;

                double length = 0.0;
                Exporter::measureFile (r.file, r.lufs, r.truePeak, length);
                r.measured = length > 0.0;

                ++next;
                if (next >= items.size() || items[next].source != i.source) i.source.deleteFile();     // uno puede salir en varios formatos
            }
        }

        if (next < items.size() && error.isEmpty())
            return jobNeedsRunningAgain;

        finished = true;
        return jobHasFinished;
    }

    static void measureFile (const juce::File&, float& lufs, float& truePeakDb, double& lengthSeconds, bool asMono, const End& = {});

    const Job& job;
    End end;
    std::vector<Item> items;
    std::unique_ptr<SumCheck> sum;
    juce::StringArray warnings;
    juce::StringPairArray meta;
    size_t next = 0;
    float mixGain = 0.0f, master[2] { 1.0f, 1.0f };
    std::atomic<float> progress { 0.0f };
    juce::String error;
    bool finished = false;
};

void FinishJob::measureFile (const juce::File& file, float& lufs, float& truePeakDb, double& lengthSeconds, bool asMono, const End& until)
{
    lufs = truePeakDb = -100.0f;
    lengthSeconds = 0.0;

    if (file.hasFileExtension ("mp3"))
    {
        tx::LoudnessMeter meter;
        TruePeakMeter tp;
        juce::int64 total = 0;
        double rate = 0.0;

        const bool ok = Mp3::decode (file, [&] (double r, int chans)
        {
            rate = r;
            meter.prepare (r, chans);
            tp.prepare (chans);
        },
        [&] (juce::AudioBuffer<float>& b, int n)
        {
            total += n;
            meter.process (b.getArrayOfReadPointers(), b.getNumChannels(), n);
            tp.process (b, n);
        });

        if (ok)
        {
            lengthSeconds = (double) total / rate;
            lufs = meter.getIntegrated();
            truePeakDb = juce::Decibels::gainToDecibels (tp.peak, -100.0f);
        }

        return;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    auto reader = openUntil (std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (file)), until);

    if (reader == nullptr)
        return;

    const int fileChans = (int) juce::jmin (2u, reader->numChannels);
    const int chans = asMono ? 1 : fileChans;
    lengthSeconds = (double) reader->lengthInSamples / reader->sampleRate;

    tx::LoudnessMeter meter;
    meter.prepare (reader->sampleRate, chans);
    TruePeakMeter tp;
    tp.prepare (chans);
    juce::AudioBuffer<float> whole (fileChans, blockSize);
    juce::AudioBuffer<float> buffer (whole.getArrayOfWritePointers(), chans, blockSize);

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
        whole.clear();
        reader->read (&whole, 0, n, pos, true, fileChans > 1);

        if (asMono && fileChans > 1)
        {
            whole.addFrom (0, 0, whole, 1, 0, n);
            whole.applyGain (0, 0, n, 0.5f);
        }

        meter.process (buffer.getArrayOfReadPointers(), chans, n);
        tp.process (buffer, n);
    }

    lufs = meter.getIntegrated();
    truePeakDb = juce::Decibels::gainToDecibels (tp.peak, -100.0f);
}

//==============================================================================
/** Final del ultimo clip. Edit::getLength cuenta tambien los marcadores, que pueden ir mas alla. */
double contentEnd (te::Edit& e, const Job* j = nullptr)
{
    double end = 0.0;
    for (auto t : te::getAudioTracks (e))
        // Una referencia mas larga no alarga la mezcla, ni una «Sin salida» que no se exporta
        if (! Reference::is (*t) && ! Listen::is (*t) && ! (j != nullptr && Routing::isNoOutput (*t) && ! j->tracks.contains (t->itemID)))
            end = juce::jmax (end, t->getLength().inSeconds());
    return end;
}

juce::String sessionName (te::Edit& e)      { return e.editFileRetriever().getFileNameWithoutExtension(); }

/** Las pistas del trabajo que tienen algo que exportar. Las que no llevan ningun clip van a «empty». */
juce::Array<te::AudioTrack*> tracksOf (te::Edit& e, const Job& j, juce::StringArray* empty = nullptr)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (e))       // en el orden de la sesion
        if (j.tracks.contains (t->itemID) && ! Reference::is (*t) && ! Listen::is (*t))
        {
            if (! Routing::isSourceTrack (*t) || ! t->getClips().isEmpty())     r.add (t);
            else if (empty != nullptr)                                          empty->add (t->getName());
        }

    return r;
}

/** Reparte nombres sin repetir ninguno (tampoco los de este mismo trabajo). */
struct Names
{
    explicit Names (te::Edit& e, const Job& j) : job (j), session (sessionName (e))
    {
        const auto f = e.editFileRetriever();
        date = SessionName::date (f);
        promo = SessionName::promo (e, f);
        for (auto& p : Versions::pieces (e)) versions[p.marker.getRawID()] = { juce::String (p.seconds), p.name };
    }

    juce::File next (const Piece& p, const juce::String& channel)
    {
        const auto v = versions.find (p.marker.getRawID());
        const bool known = p.marker.isValid() && v != versions.end();
        // Un marcador que no es de una pieza: su nombre entero es la version
        const auto base = fileName (job.pattern, Words { session, p.name, channel, date, promo, known ? v->second.first : juce::String(), known ? v->second.second : p.name, ++number });
        const auto ext = extension (job.format);

        for (int i = 1;; ++i)
        {
            const auto f = job.folder.getChildFile ((i == 1 ? base : base + " (" + juce::String (i) + ")") + ext);

            if (used.count (f.getFullPathName().toLowerCase()) == 0 && (job.replace ? ! f.isDirectory() : ! f.exists()))
            {
                used.insert (f.getFullPathName().toLowerCase());
                return f;
            }
        }
    }

    const Job& job;
    juce::String session, date, promo;
    std::map<juce::uint64, std::pair<juce::String, juce::String>> versions;
    std::set<juce::String> used;
    int number = 0;
};

/** Con pistas en el mismo trabajo, la mezcla lleva su nombre para distinguirla. */
juce::String mixChannel (const Job& j)      { return j.tracks.isEmpty() ? juce::String() : T ("Mezcla"); }
} // namespace

//==============================================================================
juce::String extension (const Format& f)
{
    return f.type == Type::aiff ? ".aif" : f.type == Type::flac ? ".flac" : f.type == Type::ogg ? ".ogg" : f.type == Type::mp3 ? ".mp3" : ".wav";
}

juce::String describe (const Format& f)
{
    juce::String s = f.type == Type::ogg ? "OGG 320 kbps" : (f.type == Type::aiff ? "AIFF " : f.type == Type::flac ? "FLAC " : f.type == Type::mp3 ? "MP3 " : "WAV ");

    if (f.type == Type::mp3)            s << f.kbps << " kbps";
    else if (f.type != Type::ogg)       s << bitsFor (f) << " bits";

    const double rate = rateFor (f);
    s << ", " << juce::String (rate / 1000.0, std::fmod (rate, 1000.0) > 0.0 ? 1 : 0).replaceCharacter ('.', ',') << " kHz";
    return f.mono ? s + ", mono" : s;
}

juce::String describe (te::Edit& e, const Job& j)
{
    const auto list = pieces (e, j);
    juce::String s;

    if (j.what == What::session)        s = T ("Toda la sesión");
    else if (j.what == What::range)     s = SessionTc::format (e, j.start) + " - " + SessionTc::format (e, j.end);
    else
    {
        juce::StringArray names;
        for (auto& p : list) names.add (p.name);
        s = names.isEmpty() ? T ("(sin marcadores de ciclo)") : names.joinIntoString (", ", 0, 3);
        if (names.size() > 3) s << T (" y ") << names.size() - 3 << T (" más");
    }

    const int n = tracksOf (e, j).size();
    s << T ("  ·  ") << (j.mix ? T ("Mezcla") : juce::String());

    if (n > 0)
        s << (j.mix ? " y " : "") << n << (n == 1 ? " pista" : " pistas");

    s << T ("  ·  ") << describe (j.format);

    if (j.mix && j.level == Level::loudness)
        s << T ("  ·  ") << juce::String (j.lufs, 1) << " LUFS";
    else if (j.mix && j.level == Level::peak)
        s << T ("  ·  pico a ") << juce::String (j.truePeak, 1) << " dBTP";

    return s + T ("  ·  ") + j.folder.getFileName();
}

std::vector<Piece> pieces (te::Edit& e, const Job& j)
{
    std::vector<Piece> r;

    if (j.what == What::session)
    {
        if (const double end = contentEnd (e, &j); end > 0.0)
            r.push_back ({ {}, 0.0, end });
    }
    else if (j.what == What::range)
    {
        if (j.end > j.start)
            r.push_back ({ "Tramo", j.start, j.end });
    }
    else
    {
        for (auto m : Markers::getCycles (e))
            if (j.cycles.contains (m->itemID))
                r.push_back ({ m->getName(), Markers::timeOf (*m), Markers::endOf (*m), m->itemID });
    }

    return r;
}

double renderRate (const Format& f)     { return rateFor (f); }

juce::String fileName (const juce::String& pattern, const juce::String& session, const juce::String& piece, const juce::String& channel, int number)
{
    return fileName (pattern, Words { session, piece, channel, {}, {}, {}, {}, number });
}

juce::String fileName (const juce::String& pattern, const Words& w)
{
    // Trozos separados por « - »: el que se queda vacio desaparece con su guion
    juce::StringArray parts, kept;
    parts.addTokens (pattern.replace (" - ", "\x01"), "\x01", {});

    for (auto p : parts)
    {
        const bool hadToken = p.containsChar ('{');
        const bool some = p.containsIgnoreCase ("{version}") || p.containsIgnoreCase ("{duracion}") || p.containsIgnoreCase ("{canal}");
        p = p.replace ("{sesion}", w.session, true).replace ("{pieza}", w.piece, true).replace ("{canal}", w.channel, true)
             .replace ("{fecha}", w.date, true).replace ("{promo}", w.promo, true).replace ("{duracion}", w.length, true).replace ("{version}", w.version, true)
             .replace ("{n}", juce::String (w.number).paddedLeft ('0', 2), true).trim();
        while (some && p.contains ("  ")) p = p.replace ("  ", " ");

        if (p.isNotEmpty() || ! hadToken)
            kept.add (p);
    }

    kept.removeEmptyStrings();
    auto s = juce::File::createLegalFileName (kept.joinIntoString (" - ").replaceCharacters ("/\\:", "---")).trim();
    s = s.trimCharactersAtEnd (". ").substring (0, 150);
    return s.isNotEmpty() ? s : juce::File::createLegalFileName (w.session + " " + juce::String (w.number).paddedLeft ('0', 2)).trim();
}

juce::StringArray preview (te::Edit& e, const Job& j)
{
    juce::StringArray r;
    Names names (e, j);
    const auto tracks = tracksOf (e, j);

    for (auto& p : pieces (e, j))
    {
        if (j.mix)
            r.add (names.next (p, mixChannel (j)).getFileName());

        for (auto t : tracks)
            r.add (names.next (p, t->getName()).getFileName());
    }

    return r;
}

juce::Array<te::AudioTrack*> stems (te::Edit& e)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (e))
        if (const auto o = Routing::currentOutput (*t).type; o != Routing::Output::Type::group && o != Routing::Output::Type::keyOnly && o != Routing::Output::Type::reference && o != Routing::Output::Type::none && o != Routing::Output::Type::listen)
        {
            // La carpeta «Stems» no es un stem: lo son los buses que lleva dentro, tambien los que no van al master (0.70)
            if (Stems::isFolder (*t)) r.addArray (Stems::inside (*t)); else r.add (t);
        }

    return r;
}

//==============================================================================
static juce::Array<te::AudioTrack*> intoMaster (te::Edit&, const juce::Array<te::AudioTrack*>& asked);

juce::StringArray check (te::Edit& e, const Job& j)
{
    juce::StringArray r;
    const auto list = pieces (e, j);
    const auto known = Versions::pieces (e);
    const auto profile = WorkProfile::load (WorkProfile::general());
    auto name = [] (te::AudioTrack& t) { return T ("«") + t.getName() + T ("»"); };
    auto sounds = [] (te::AudioTrack& t, const Piece& p)
    {
        for (auto* c : t.getClips()) if (! c->isMuted() && c->getPosition().getStart().inSeconds() < p.end - 0.001 && c->getPosition().getEnd().inSeconds() > p.start + 0.001) return true;
        return false;
    };
    juce::Array<te::AudioTrack*> sources;
    for (auto* t : te::getAudioTracks (e)) if (Routing::isSourceTrack (*t) && ! Reference::is (*t) && ! Listen::is (*t)) sources.add (t);

    if (e.areAnyTracksSolo()) r.add (T ("Hay pistas en Solo: solo saldrá lo que está en Solo."));
    juce::StringArray muted;
    for (auto* t : sources)
        if (t->isMuted (true) && ! Routing::isNoOutput (*t) && ! Versions::isTrackName (t->getName()) && std::any_of (list.begin(), list.end(), [&] (auto& p) { return sounds (*t, p); })) muted.add (name (*t));
    if (! muted.isEmpty()) r.add (T ("En Mute: ") + muted.joinIntoString (", ") + ".");

    if (j.mix && ! known.empty())
    {
        juce::Array<te::AudioTrack*> voices;
        for (auto* t : sources) if (! WorkProfile::isGuide (t->getName()) && ! Versions::isTrackName (t->getName()) && Identify::roleOfTrack (t->getName(), profile) == Identify::Role::narration) voices.add (t);
        juce::StringArray silent, wrong;
        for (auto& p : list)
        {
            const auto k = std::find_if (known.begin(), known.end(), [&] (auto& x) { return x.marker == p.marker && p.marker.isValid(); });
            if (k == known.end()) continue;
            if (std::abs (p.end - p.start - k->seconds) > 0.0005) wrong.add (T ("«") + p.name + T ("» dura ") + juce::String (p.end - p.start, 3).replaceCharacter ('.', ',') + " s");
            if (! voices.isEmpty() && std::none_of (voices.begin(), voices.end(), [&] (auto* t) { return ! t->isMuted (true) && sounds (*t, p); })) silent.add (T ("«") + p.name + T ("»"));
        }
        if (! wrong.isEmpty()) r.add (T ("No duran lo suyo: ") + wrong.joinIntoString (", ") + ".");
        if (! silent.isEmpty()) r.add (T ("Sin locución: ") + silent.joinIntoString (", ") + ".");
    }

    if (const auto only = ListenOnly::names (e); j.mix && ! only.isEmpty())
        r.add (T ("Solo escucha en el Master: ") + only.joinIntoString (", ") + T (only.size() == 1 ? ". No va en lo que se exporta." : ". No van en lo que se exporta."));

    // Con dos buses o mas de los que llegan al master, se espera que sumen la mezcla
    if (j.mix)
    {
        const auto asked = tracksOf (e, j);
        int buses = 0;
        juce::StringArray missing;
        for (auto* t : intoMaster (e, asked))
            if (asked.contains (t)) buses += Routing::isGroup (*t) ? 1 : 0;
            else if (! Routing::isSourceTrack (*t) || std::any_of (list.begin(), list.end(), [&] (auto& p) { return sounds (*t, p); })) missing.add (name (*t));
        if (buses >= 2 && ! missing.isEmpty()) r.add (T ("Los stems no sumarán la mezcla: falta ") + missing.joinIntoString (", ") + ".");
    }
    return r;
}

juce::StringArray notes (const Job& j, const FileResult& f)
{
    juce::StringArray r;

    if (! f.measured)
        r.add (T ("No se ha podido volver a leer el archivo para medirlo."));

    if (f.channel.isEmpty() && j.level == Level::loudness && f.measured && ! f.silent)
    {
        if (f.limitedByPeak)
            r.add (T ("No llega a ") + juce::String (j.lufs, 1) + T (" LUFS sin pasar del techo de ") + juce::String (j.truePeak, 1) + T (" dBTP. Harían falta ")
                    + juce::String (f.missingDb, 1) + T (" dB más. No se ha limitado nada: tú decides si pones un limitador en el master."));
        else if (std::abs (f.lufs - j.lufs) > 1.0f)
            r.add (T ("Fuera de la tolerancia (±1 LU)"));
    }

    if (f.clipped)
        r.add (T ("Pasa de 0 dBFS y recorta: baja el nivel o usa WAV de 32 bits"));

    // Entre el techo y 0 es lo normal: ese margen se deja para la codificacion
    if (j.format.type == Type::mp3 && f.measured && f.truePeak > 0.0f)
        r.add (T ("El MP3, ya descodificado, pasa de 0 dBTP y puede distorsionar al escucharlo. El nivel no se ha tocado."));

    return r;
}

/** El sitio que hay para la cola de una pieza: hasta el siguiente clip. Si alguno sigue sonando en su final, ninguno: no seria la cola,
    sino lo que viene despues. */
static double tailRoom (te::Edit& e, const Job& j, const Piece& piece)
{
    if (! j.tail) return 0.0;
    double most = juce::jlimit (0.1, 120.0, j.tailSeconds);
    for (auto* t : te::getAudioTracks (e))
    {
        if (Reference::is (*t) || Listen::is (*t)) continue;
        for (auto* c : t->getClips())
        {
            const auto p = c->getPosition();
            if (p.getEnd().inSeconds() <= piece.end + 0.0005) continue;
            if (Routing::isNoOutput (*t) && ! j.tracks.contains (t->itemID)) continue;
            most = juce::jmin (most, p.getStart().inSeconds() - piece.end);
        }
    }
    return most < 0.01 ? 0.0 : most;
}

/** Lo que entra en el master: lo que sale a el (o a otro par, que en un render tambien se suma). Un grupo que lleva dentro alguna de las
    pedidas (la carpeta Stems) se abre: cuenta lo que le entra. */
static juce::Array<te::AudioTrack*> intoMaster (te::Edit& e, const juce::Array<te::AudioTrack*>& asked)
{
    auto holds = [&] (te::AudioTrack& t)
    {
        if (asked.contains (&t)) return false;
        for (auto* a : asked)
            for (auto* x = a->getOutput().getDestinationTrack(); x != nullptr; x = x->getOutput().getDestinationTrack())
                if (x == &t) return true;
        return false;
    };
    juce::Array<te::AudioTrack*> r;
    std::function<void (te::AudioTrack&)> add = [&] (te::AudioTrack& t)
    {
        if (! holds (t)) { r.addIfNotAlreadyThere (&t); return; }
        for (auto* x : te::getAudioTracks (e))
            if (const auto o = Routing::currentOutput (*x); o.type == Routing::Output::Type::group && o.id == t.itemID.toString()) add (*x);
    };
    for (auto* t : te::getAudioTracks (e))
        if (const auto o = Routing::currentOutput (*t).type; o == Routing::Output::Type::master || o == Routing::Output::Type::device) add (*t);
    return r;
}

static int running = 0;
bool isRunning()                    { return running > 0; }
Busy::Busy()                        { ++running; }
Busy::~Busy()                       { --running; }

/** Tracktion recuerda que un archivo no estaba, y al exportar lo esperaba para siempre aunque ya hubiera vuelto (una carpeta que se mueve y se
    devuelve, una sesion que se borra y se hace otra con su nombre). Se vuelve a mirar antes de cada pase. */
namespace
{
/** Los que en este pase no van a estar: ni para esperarlos. */
struct Hopeless
{
    static Hopeless& get()                          { static Hopeless h; return h; }
    Hopeless()                                      { te::txsHopeless = [this] (const te::AudioFile& f) { const juce::ScopedLock sl (lock); return files.count (f.getHash()) > 0; }; }
    juce::CriticalSection lock;
    std::set<te::HashCode> files;

    /** Solo mientras dura el pase: despues pueden volver. */
    struct Scope { ~Scope() { auto& h = get(); const juce::ScopedLock sl (h.lock); h.files.clear(); } };
};
}

/** Su archivo no esta o no se puede leer. */
static bool isLost (te::AudioClipBase& c)
{
    const auto f = c.getOriginalFile();
    if (f == juce::File()) return true;
    const te::AudioFile known (c.edit.engine, f);
    return ! f.existsAsFile() || known.getSampleRate() <= 0.0;
}

static void refreshFiles (te::Edit& e)
{
    auto& files = e.engine.getAudioFileManager();
    files.checkFilesForChanges();
    std::set<te::HashCode> lost;
    for (auto* t : te::getAudioTracks (e))
        for (auto* c : t->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && isLost (*a)) { lost.insert (a->getPlaybackFile().getHash()); lost.insert (a->getAudioFile().getHash()); }
    {
        auto& h = Hopeless::get();
        const juce::ScopedLock sl (h.lock);
        h.files = std::move (lost);
    }

    for (auto* t : te::getAudioTracks (e))
        for (auto* c : t->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) files.validateFile (a->getPlaybackFile(), false);
}

Result run (te::Edit& edit, const Job& asked)
{
    const Busy busy;
    Job job (asked);
    job.format.rate = rateFor (job.format);
    Result result;
    const auto list = pieces (edit, job);
    juce::StringArray empty;
    const auto tracks = tracksOf (edit, job, &empty);

    if (job.format.type == Type::mp3 && ! Mp3::available())
        result.error = T ("Este Studio no puede crear MP3.");
    else if (contentEnd (edit, &job) <= 0.0)
        result.error = T ("La sesión está vacía: no hay nada que exportar.");
    else if (list.empty())
        result.error = job.what == What::cycles ? T ("No queda ninguno de los marcadores de ciclo elegidos.") : T ("El tramo está vacío.");
    else if (! job.mix && tracks.isEmpty())
        result.error = T ("Elige al menos la mezcla o una pista con clips.");
    else if (job.folder == juce::File() || ! job.folder.createDirectory())
        result.error = T ("No se puede escribir en la carpeta de destino: ") + job.folder.getFullPathName();

    if (result.error.isNotEmpty())
        return result;

    const Hopeless::Scope until;
    refreshFiles (edit);

    // Un clip que tendria que sonar y no va a sonar: mejor no entregar nada que entregarlo sin el
    juce::StringArray lost;
    for (auto* t : te::getAudioTracks (edit))
    {
        if (Reference::is (*t) || Listen::is (*t) || t->isMuted (true) || (Routing::isNoOutput (*t) && ! tracks.contains (t))) continue;
        for (auto* c : t->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && ! a->isMuted() && isLost (*a)
                 && std::any_of (list.begin(), list.end(), [p = a->getPosition()] (auto& x) { return p.getStart().inSeconds() < x.end - 0.0005 && p.getEnd().inSeconds() > x.start + 0.0005; }))
                lost.addIfNotAlreadyThere (T ("«") + a->getName() + T ("»"));
    }
    if (! lost.isEmpty())
    {
        result.error = (lost.size() == 1 ? T ("Falta el audio de ") : T ("Falta el audio de estos clips: ")) + lost.joinIntoString (", ", 0, 6) + (lost.size() > 6 ? T (" y ") + juce::String (lost.size() - 6) + T (" más") : juce::String())
                         + T (". El archivo no está en su sitio o no se puede leer. Devuélvelo a la carpeta Audio de la sesión, o quita el clip o ponlo en Mute.");
        return result;
    }

    if (tracks.size() + empty.size() < job.tracks.size())
        result.warnings.add (T ("Alguna pista del trabajo ya no está en la sesión."));

    const auto temp = job.folder.getNonexistentChildFile (".txs_exportando", {}, false);

    if (! temp.createDirectory())
    {
        result.error = T ("No se puede escribir en la carpeta de destino: ") + job.folder.getFullPathName();
        return result;
    }

    // Lo que no suena en este trabajo se calla mientras dura. (Quitarlo de tracksToDo no basta: Tracktion las incluye todas.) Sin deshacer
    struct Hush
    {
        explicit Hush (te::Edit& e, const juce::Array<te::EditItemID>& ids)
        {
            for (auto id : ids) if (auto* t = te::findTrackForID (e, id); t != nullptr && ! t->isMuted (false)) { t->state.setProperty (te::IDs::mute, true, nullptr); quiet.add (t); }
        }
        ~Hush()     { for (auto& t : quiet) t->state.setProperty (te::IDs::mute, false, nullptr); }
        juce::Array<te::Track::Ptr> quiet;
    } hush (edit, job.leaveOut);

    Names names (edit, job);

    // Con la mezcla y dos buses o mas de los que llegan al master, son stems: se comprueba que suman lo mismo
    juce::Array<te::AudioTrack*> feeding, unasked;
    if (job.mix)
    {
        const auto into = intoMaster (edit, tracks);
        int buses = 0;
        for (auto* t : into) if (tracks.contains (t)) { feeding.add (t); buses += Routing::isGroup (*t) ? 1 : 0; }
        if (buses < (job.place != nullptr ? 1 : 2)) feeding.clear();
        else for (auto* t : into) if (! tracks.contains (t) && ! job.leaveOut.contains (t->itemID) && unasked.size() < 32) unasked.add (t);
    }

    for (size_t n = 0; n < list.size() && result.error.isEmpty() && ! result.cancelled; ++n)
    {
        auto& piece = list[n];
        const auto what = piece.name.isEmpty() ? sessionName (edit) : piece.name;
        const auto title = T ("Exportando ") + what + (list.size() > 1 ? " (" + juce::String (n + 1) + " de " + juce::String (list.size()) + ")" : juce::String());

        te::Renderer::Parameters p (edit);
        p.destFile = temp.getChildFile ("mezcla.wav");
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;                // coma flotante, sin recortes
        p.sampleRateForAudio = job.format.rate;
        p.blockSizeForAudio = 512;
        const double room = tailRoom (edit, job, piece);
        p.time = { te::TimePosition::fromSeconds (piece.start), te::TimePosition::fromSeconds (piece.end + room) };
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        for (auto id : job.onlyClips) if (auto* c = te::findClipForID (edit, id)) p.allowedClips.add (c);
        p.usePlugins = true;
        p.useMasterPlugins = job.mix;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.destFile.deleteFile();

        std::map<te::EditItemID, Tap> taps;

        auto tapped = tracks;
        for (auto* t : unasked) tapped.addIfNotAlreadyThere (t);

        for (auto t : tapped)
            if (! taps[t->itemID].open (temp.getChildFile ("pista" + t->itemID.toString() + ".wav"), job.format.rate,
                                        te::toSamples (p.time.getStart(), job.format.rate), te::toSamples (p.time.getLength(), job.format.rate)))
                result.error = T ("No se puede escribir en la carpeta de destino: ") + job.folder.getFullPathName();

        if (result.error.isNotEmpty())
            break;

        // Sin el motor en vivo mientras dura: si no, los dos mueven a la vez los mismos plugins y faders
        juce::File rendered;
        {
            edit.getTransport().stop (false, true);
            const te::Edit::ScopedRenderStatus soloRender (edit, true);
            const ScopedTaps scoped (taps);
            rendered = te::Renderer::renderToFile (title, p);
        }

        for (auto& [id, tap] : taps)
        {
            tap.writer.reset();         // cierra el archivo

            if (tap.failed)
                result.error = T ("No se ha podido escribir en el disco (¿está lleno?).");
        }

        if (! rendered.existsAsFile())
        {
            result.cancelled = true;    // Tracktion borra el archivo tambien si falla, y ya ha avisado del motivo
            break;
        }

        FinishJob finish (T ("Guardando ") + what, job);

        // La cola, hasta donde suena lo que mas dura: la mezcla y las pistas salen con el mismo largo
        double grown = 0.0;
        if (room > 0.0)
        {
            const auto exact = te::toSamples (te::TimeDuration::fromSeconds (piece.end - piece.start), job.format.rate), most = te::toSamples (p.time.getLength(), job.format.rate);
            auto last = job.mix ? lastSound (rendered, exact) : exact;
            for (auto& [id, tap] : taps) if (tap.inGraph) last = juce::jmax (last, lastSound (tap.file, juce::jmax (exact, last)));
            const bool cut = last >= most - 1;
            finish.end = { cut ? most : last, cut ? (juce::int64) (juce::jmin (0.25, room / 2.0) * job.format.rate) : 0 };
            grown = (double) (finish.end.samples - exact) / job.format.rate;
            if (cut) result.warnings.add (T ("La cola de «") + what + T ("» no ha llegado al silencio en ") + juce::String (room, 1).replaceCharacter ('.', ',') + T (" s: acaba con un fundido corto."));
        }

        // Con stems que llevan la ganancia de la mezcla, tambien hay que saber cuanto cambia el master
        const bool follow = job.place != nullptr && std::any_of (tracks.begin(), tracks.end(), [&] (auto* t) { const auto l = job.place (t); return std::any_of (l.begin(), l.end(), [] (auto& o) { return o.withMix; }); });
        if (! feeding.isEmpty())
        {
            finish.sum = std::make_unique<SumCheck>();
            finish.sum->mix = rendered;
            finish.sum->quiet = job.place != nullptr && ! follow;
            for (auto* p2 : edit.getMasterPluginList().getPlugins())
                finish.sum->masterPlugins = finish.sum->masterPlugins || (p2->isEnabled() && ! ListenOnly::is (*p2) && dynamic_cast<te::VolumeAndPanPlugin*> (p2) == nullptr && dynamic_cast<te::LevelMeterPlugin*> (p2) == nullptr && dynamic_cast<MeterTapPlugin*> (p2) == nullptr);
            for (auto* list2 : { &feeding, &unasked })
                for (auto* t : *list2)
                    if (auto& tap = taps[t->itemID]; tap.inGraph) finish.sum->parts.push_back ({ tap.file, t->getName(), list2 == &feeding });
        }

        // La mezcla, lo primero: su ganancia es la de los stems
        auto put = [&] (te::AudioTrack* t, const juce::File& source, const juce::String& channel)
        {
            FinishJob::Item i;
            i.source = source;
            i.isMix = t == nullptr;
            i.result.channel = t != nullptr ? t->getName() : juce::String();
            i.format = job.format;
            if (job.place == nullptr) { i.result.file = names.next (piece, channel); finish.items.push_back (i); return; }
            const auto outs = job.place (t);
            if (t == nullptr && outs.empty() && follow && job.level != Level::none) { finish.items.push_back (i); return; }
            for (auto& o : outs)
            {
                i.result.file = o.file;
                i.format = o.format;
                i.format.rate = job.format.rate;
                i.withMix = o.withMix;
                finish.items.push_back (i);
            }
        };
        if (job.mix) put (nullptr, rendered, mixChannel (job));

        for (auto t : tracks)
        {
            auto& tap = taps[t->itemID];

            if (! tap.inGraph)          // una pista sin clips ni nada que suene
            {
                empty.addIfNotAlreadyThere (t->getName());
                continue;
            }

            put (t, tap.file, t->getName());
        }

            finish.meta = juce::WavAudioFormat::createBWAVMetadata (what, "TxSound Studio", {}, juce::Time::getCurrentTime(),
                                                                   (juce::int64) std::llround ((SessionTc::startSeconds (edit) + piece.start) * job.format.rate), {});

        if (result.error.isEmpty() && ! finish.items.empty())
            edit.engine.getUIBehaviour().runTaskWithProgressBar (finish);

        for (auto& w : finish.warnings) result.warnings.addIfNotAlreadyThere (list.size() > 1 ? what + ": " + w : w);

        if (finish.error == "cancelado" || (! finish.finished && ! finish.items.empty()))
            result.cancelled = result.error.isEmpty();
        else if (finish.error.isNotEmpty())
            result.error = finish.error;

        for (auto& i : finish.items)
            if (i.done)
            {
                i.result.tail = grown;
                result.files.push_back (i.result);
            }
    }

    temp.deleteRecursively();

    // El render pasa por la toma de medida del master: su medida integrada ya no es la de la escucha
    if (auto tap = MeterTapPlugin::findOnMaster (edit))
        tap->resetIntegrated();

    if (! empty.isEmpty())
        result.warnings.add (T ("Sin nada que exportar en: ") + empty.joinIntoString (", ") + ".");

    if (edit.areAnyTracksSolo())
        result.warnings.add (T ("Había pistas en solo: se ha exportado solo lo que sonaba."));

    result.ok = result.error.isEmpty() && ! result.cancelled;
    return result;
}

Heard listen (te::Edit& edit, const juce::String& title, double rate, const std::map<te::EditItemID, Listener>& tracks, const Listener& master)
{
    const double end = contentEnd (edit);

    // Lo que ocupan las pistas pedidas. Un grupo, una FX o el master suenan con las demas: la sesion entera
    double from = std::numeric_limits<double>::max(), to = 0.0;

    for (auto t : te::getAudioTracks (edit))
        if (tracks.count (t->itemID) > 0)
        {
            if (! Routing::isSourceTrack (*t)) { from = 0.0; to = end; }
            for (auto c : t->getClips())
            {
                from = juce::jmin (from, c->getPosition().getStart().inSeconds());
                to = juce::jmax (to, c->getPosition().getEnd().inSeconds());
            }
        }

    if (master != nullptr) { from = 0.0; to = end; }
    from = juce::jmax (0.0, from);

    if (to <= from)
        return Heard::all;

    const Hopeless::Scope until;
    refreshFiles (edit);
    juce::TemporaryFile temp (".wav");
    te::Renderer::Parameters p (edit);
    p.destFile = temp.getFile();
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = master != nullptr ? 32 : 16;       // sin master, el archivo no se usa: el menor
    p.sampleRateForAudio = rate;
    p.blockSizeForAudio = 512;
    p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
    p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    p.usePlugins = true;
    p.useMasterPlugins = master != nullptr;
    p.canRenderInMono = false;
    p.checkNodesForAudio = false;

    std::map<te::EditItemID, Tap> taps;

    for (auto& [id, listener] : tracks)
    {
        auto& tap = taps[id];
        tap.listener = listener;
        tap.startSample = te::toSamples (p.time.getStart(), rate);
        tap.remaining = te::toSamples (p.time.getLength(), rate);
    }

    juce::File rendered;
    {
        edit.getTransport().stop (false, true);
        const te::Edit::ScopedRenderStatus soloRender (edit, true);
        const ScopedTaps scoped (taps);
        rendered = te::Renderer::renderToFile (title, p);
    }

    if (auto tap = MeterTapPlugin::findOnMaster (edit))
        tap->resetIntegrated();

    if (! rendered.existsAsFile())
        return Heard::cancelled;

    // Un archivo mas corto que lo pedido es una escucha a medias: no vale como entera
    if (const std::unique_ptr<juce::AudioFormatReader> r (te::AudioFileUtils::createReaderFor (edit.engine, rendered)); r == nullptr || (double) r->lengthInSamples < (to - from) * rate - rate * 0.05)
        return Heard::cancelled;

    if (master != nullptr)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (rendered));

        if (reader == nullptr)
            return Heard::failed;

        juce::AudioBuffer<float> b (2, blockSize);

        for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += blockSize)
        {
            const int n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
            reader->read (&b, 0, n, pos, true, true);
            master (b.getReadPointer (0), b.getReadPointer (1), n);
        }
    }

    return Heard::all;
}

void measureFile (const juce::File& f, float& lufs, float& truePeakDb, double& seconds)
{
    FinishJob::measureFile (f, lufs, truePeakDb, seconds, false);
}

//==============================================================================
namespace
{
const juce::Identifier queueID ("TXEXPORTS"), jobID ("JOB"), lastID ("LAST");

juce::String join (const juce::Array<te::EditItemID>& ids)
{
    juce::StringArray s;
    for (auto i : ids) s.add (i.toString());
    return s.joinIntoString (" ");
}

juce::Array<te::EditItemID> split (const juce::String& text)
{
    juce::Array<te::EditItemID> r;
    for (auto& s : juce::StringArray::fromTokens (text, " ", {}))
        if (s.isNotEmpty())
            r.add (te::EditItemID::fromString (s));
    return r;
}

/** Relativa a la sesion si esta dentro de su carpeta: asi la cola vale tras mover la sesion a otro sitio. */
juce::String storeFolder (te::Edit& e, const juce::File& f)
{
    const auto root = e.editFileRetriever().getParentDirectory();
    return f == root ? "." : f.isAChildOf (root) ? "./" + f.getRelativePathFrom (root).replaceCharacter ('\\', '/') : f.getFullPathName();
}

juce::File loadFolder (te::Edit& e, const juce::String& s)
{
    const auto root = e.editFileRetriever().getParentDirectory();

    if (s == ".")                   return root;
    if (s.startsWith ("./"))        return root.getChildFile (s.substring (2));
    return juce::File::isAbsolutePath (s) ? juce::File (s) : root.getChildFile ("Exportaciones");
}
}

static Job fromTree (te::Edit& e, const juce::ValueTree& v)
{
    Job j;
    j.id = v["id"].toString();
    j.what = (What) juce::jlimit (0, 2, (int) v["what"]);
    j.start = v["start"];
    j.end = v["end"];
    j.cycles = split (v["cycles"].toString());
    j.mix = v["mix"];
    j.tracks = split (v["tracks"].toString());
    j.format.type = (Type) juce::jlimit (0, 4, (int) v["type"]);
    j.format.kbps = juce::jlimit (64, 320, (int) v.getProperty ("kbps", 320));
    j.format.bits = v.getProperty ("bits", 24);
    j.format.rate = juce::jlimit (8000.0, 384000.0, (double) v.getProperty ("rate", 48000.0));
    j.format.mono = v["mono"];
    j.folder = loadFolder (e, v["folder"].toString());
    j.pattern = v["pattern"].toString();
    j.replace = v["replace"];
    j.tail = v["tail"];
    j.tailSeconds = juce::jlimit (0.1, 120.0, (double) v.getProperty ("tailSeconds", 10.0));
    j.done = v["done"];
    j.level = v.hasProperty ("level") ? (Level) juce::jlimit (0, 2, (int) v["level"]) : (bool) v["normalise"] ? Level::loudness : Level::none;
    j.lufs = v.getProperty ("lufs", -16.0f);
    j.truePeak = v.getProperty ("truePeak", -1.0f);
    return j;
}

static juce::ValueTree toTree (te::Edit& e, const Job& j, const juce::Identifier& type)
{
    juce::ValueTree v (type);
    v.setProperty ("id", juce::Uuid().toString(), nullptr);
    v.setProperty ("what", (int) j.what, nullptr);
    v.setProperty ("start", j.start, nullptr);
    v.setProperty ("end", j.end, nullptr);
    v.setProperty ("cycles", join (j.cycles), nullptr);
    v.setProperty ("mix", j.mix, nullptr);
    v.setProperty ("tracks", join (j.tracks), nullptr);
    v.setProperty ("type", (int) j.format.type, nullptr);
    v.setProperty ("bits", j.format.bits, nullptr);
    v.setProperty ("rate", j.format.rate, nullptr);
    v.setProperty ("mono", j.format.mono, nullptr);
    v.setProperty ("kbps", j.format.kbps, nullptr);
    v.setProperty ("folder", storeFolder (e, j.folder), nullptr);
    v.setProperty ("pattern", j.pattern, nullptr);
    v.setProperty ("replace", j.replace, nullptr);
    v.setProperty ("tail", j.tail, nullptr);
    v.setProperty ("tailSeconds", j.tailSeconds, nullptr);
    v.setProperty ("normalise", j.level == Level::loudness, nullptr);        // para las versiones de antes
    v.setProperty ("level", (int) j.level, nullptr);
    v.setProperty ("lufs", j.lufs, nullptr);
    v.setProperty ("truePeak", j.truePeak, nullptr);
    return v;
}

std::vector<Job> queue (te::Edit& e)
{
    std::vector<Job> r;

    for (auto v : e.state.getChildWithName (queueID))
        if (v.hasType (jobID))
            r.push_back (fromTree (e, v));

    return r;
}

void addToQueue (te::Edit& e, const Job& j)
{
    e.state.getOrCreateChildWithName (queueID, nullptr).appendChild (toTree (e, j, jobID), nullptr);
    e.markAsChanged();
}

std::optional<Job> last (te::Edit& e)
{
    if (auto v = e.state.getChildWithName (queueID).getChildWithName (lastID); v.isValid())
        return fromTree (e, v);

    return {};
}

void setLast (te::Edit& e, const Job& j)
{
    auto q = e.state.getOrCreateChildWithName (queueID, nullptr);
    q.removeChild (q.getChildWithName (lastID), nullptr);
    q.appendChild (toTree (e, j, lastID), nullptr);
    e.markAsChanged();
}

void setDone (te::Edit& e, const juce::String& id)
{
    if (auto v = e.state.getChildWithName (queueID).getChildWithProperty ("id", id); v.isValid())
    {
        v.setProperty ("done", true, nullptr);
        e.markAsChanged();
    }
}

void removeFromQueue (te::Edit& e, const juce::String& id)
{
    auto q = e.state.getChildWithName (queueID);

    if (auto v = q.getChildWithProperty ("id", id); v.isValid())
    {
        q.removeChild (v, nullptr);
        e.markAsChanged();
    }
}
} // namespace txs::Exporter
