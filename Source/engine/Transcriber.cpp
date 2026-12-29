#include "Transcriber.h"
#include "ClipFormat.h"
#include "ui/Text.h"

namespace txs
{
using tx::T;
static constexpr double rate = 16000.0;

// Siempre con texto: a un Result::fail vacio JUCE le pone «Unknown Error»
static juce::Result stopped()               { return juce::Result::fail (T ("Transcripción cancelada.")); }

Transcriber::Tools Transcriber::Tools::find (te::Engine& engine)
{
    const auto app = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    juce::Array<juce::File> places { app.getChildFile ("Transcripcion"), juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("TxSound/Studio/Transcripcion") };

    if (const auto chosen = engine.getPropertyStorage().getPropertiesFile().getValue ("txTranscriptionFolder"); chosen.isNotEmpty())
        places.insert (0, juce::File (chosen));

    for (auto& p : places)
    {
        Tools t;
       #if JUCE_WINDOWS
        t.program = p.getChildFile ("whisper-cli.exe");
       #else
        t.program = p.getChildFile ("whisper-cli");
       #endif

        for (auto& m : p.findChildFiles (juce::File::findFiles, false, "ggml-*.bin"))
            if (m.getFileName().contains ("silero")) t.vad = m;
            else if (m.getSize() > t.model.getSize()) t.model = m;      // si hay varios, el mas completo

        if (t.isValid())
            return t;
    }

    return {};
}

Transcriber::~Transcriber()
{
    cancel();
    stopThread (15000);
    cancelPendingUpdate();
}

/** Tambien cierra el programa: el hilo esta esperando a que escriba algo y, si no, tardaria en enterarse. */
void Transcriber::cancel()
{
    cancelled = true;
    signalThreadShouldExit();
    const juce::ScopedLock sl (processLock);
    if (process.isRunning()) process.kill();
}

juce::String Transcriber::getStage() const  { const juce::ScopedLock sl (lock); return stage; }
void Transcriber::setStage (const juce::String& s) { const juce::ScopedLock sl (lock); stage = s; }

juce::Result Transcriber::start (te::Edit& e, const Tools& t, const juce::Array<Source>& sources, const juce::String& lang, const juce::String& firstWords)
{
    if (isThreadRunning())      return juce::Result::fail (T ("Ya hay una transcripción en marcha."));
    if (! t.isValid())          return juce::Result::fail (T ("Falta la transcripción: instala «Transcripción para TxSound Studio»."));

    tools = t;
    language = lang;
    hint = firstWords;
    jobs.clear();
    done.clear();

    for (auto& s : sources)
    {
        if (s.clip.isValid())
        {
            if (auto* a = dynamic_cast<te::AudioClipBase*> (te::findClipForID (e, s.clip)))
            {
                const auto p = a->getPosition();
                const auto f = ClipFormat::ownFile (*a);
                const double speed = a->getSpeedRatio();
                Job j { s };
                j.end = p.getLength().inSeconds();
                if (f.existsAsFile()) { j.pieces.push_back ({ f, 0.0, j.end, p.getOffset().inSeconds() * speed, speed, 1.0f }); jobs.push_back (std::move (j)); }
            }
            continue;
        }

        auto* track = dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, s.track));
        if (track == nullptr) continue;

        Job j { s };
        for (auto* c : track->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && ! a->isMuted())
            {
                const auto p = a->getPosition();
                const auto f = ClipFormat::ownFile (*a);
                if (! f.existsAsFile()) continue;
                const double speed = a->getSpeedRatio();
                j.pieces.push_back ({ f, p.getStart().inSeconds(), p.getLength().inSeconds(), p.getOffset().inSeconds() * speed, speed, juce::Decibels::decibelsToGain (a->getGainDB()) });
                j.end = juce::jmax (j.end, p.getEnd().inSeconds());
            }

        if (! j.pieces.empty()) jobs.push_back (std::move (j));
    }

    if (jobs.empty())           return juce::Result::fail (T ("En esas pistas no hay audio."));

    folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-texto-" + juce::Uuid().toString());
    if (! folder.createDirectory()) return juce::Result::fail (T ("No se puede escribir en la carpeta temporal."));

    progress = 0.0;
    cancelled = false;
    startThread (juce::Thread::Priority::low);
    return juce::Result::ok();
}

/** Los clips de la pista en un solo archivo a 16 kHz, cada uno en su sitio, sin sus plugins. */
juce::Result Transcriber::mix (Job& j)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    juce::AudioBuffer<float> all (1, (int) (juce::jmin (j.end, 6.0 * 3600.0) * rate) + 1);
    all.clear();

    for (auto& p : j.pieces)
    {
        if (threadShouldExit()) return stopped();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (p.file));
        if (r == nullptr) continue;

        // Bajar a 16 kHz sin reflejos: filtro antes de quitar muestras
        const double from = r->sampleRate, ratio = from * p.speed / rate;
        const int out0 = juce::jmax (0, (int) (p.start * rate)), total = juce::jmin (all.getNumSamples() - out0, (int) (p.length * rate));
        juce::AudioBuffer<float> in;
        juce::IIRFilter low[2];
        for (auto& f : low) f.setCoefficients (juce::IIRCoefficients::makeLowPass (from, juce::jmin (7200.0, from * 0.45)));
        auto at = (juce::int64) (p.offset * from);

        constexpr int size = 32768;
        double pos = 0.0;           // por donde va, contado desde el principio del bloque; -1 es la ultima del anterior
        float last = 0.0f;
        in.setSize (2, size);

        for (int n = 0; n < total;)
        {
            if (threadShouldExit()) return stopped();
            in.clear();
            r->read (&in, 0, size, at, true, true);
            auto* x = in.getWritePointer (0);
            juce::FloatVectorOperations::add (x, in.getReadPointer (1), size);
            juce::FloatVectorOperations::multiply (x, 0.5f * p.gain, size);
            if (from > rate) for (auto& f : low) f.processSamples (x, size);
            auto* out = all.getWritePointer (0, out0);

            for (; n < total && pos < size - 1; ++n, pos += ratio)
            {
                const int k = (int) std::floor (pos);
                const float a = k < 0 ? last : x[k];
                out[n] += a + (x[k + 1] - a) * (float) (pos - k);
            }

            last = x[size - 1];
            pos -= size;
            at += size;
        }
    }

    // Nivel comodo para reconocer: una voz muy baja se pierde
    if (const float peak = all.getMagnitude (0, all.getNumSamples()); peak > 1.0e-4f) all.applyGain (juce::jmin (20.0f, 0.7f / peak));

    juce::WavAudioFormat wav;
    auto stream = j.wav.createOutputStream();
    std::unique_ptr<juce::AudioFormatWriter> w (stream != nullptr ? wav.createWriterFor (stream.get(), rate, 1, 16, {}, 0) : nullptr);
    if (w == nullptr) return juce::Result::fail (T ("No se puede escribir en la carpeta temporal."));
    stream.release();
    return w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples()) ? juce::Result::ok() : juce::Result::fail (T ("No queda sitio en el disco."));
}

juce::Result Transcriber::listen (bool gpu)
{
    juce::StringArray a { tools.program.getFullPathName(), "-m", tools.model.getFullPathName(), "-l", language.isEmpty() ? "auto" : language, "-np", "-pp", "-ml", "1", "-sow", "-oj",
                          "-t", juce::String (juce::jlimit (1, 12, juce::SystemStats::getNumPhysicalCpus())) };
    if (! gpu) a.add ("-ng");
    if (tools.vad.existsAsFile()) a.addArray ({ "--vad", "-vm", tools.vad.getFullPathName() });
    if (hint.isNotEmpty()) a.addArray ({ "--prompt", hint });
    for (auto& j : jobs) a.addArray ({ "-f", j.wav.getFullPathName() });

    auto& p = process;
    {
        const juce::ScopedLock sl (processLock);
        if (threadShouldExit()) return stopped();
        if (! p.start (a, juce::ChildProcess::wantStdErr)) return juce::Result::fail (T ("No se puede abrir el programa de transcripción."));
    }

    juce::String line, last;
    double before = 0.0;
    int which = 0;

    for (;;)
    {
        char b[512];
        const int n = p.readProcessOutput (b, sizeof (b));      // se queda esperando hasta que escribe algo o termina
        if (threadShouldExit()) { p.kill(); return stopped(); }
        if (n <= 0) { if (! p.isRunning()) break; wait (20); continue; }

        line << juce::String::fromUTF8 (b, n);
        while (line.containsChar ('\n'))
        {
            const auto l = line.upToFirstOccurrenceOf ("\n", false, false).trim();
            line = line.fromFirstOccurrenceOf ("\n", false, false);
            if (l.isNotEmpty()) last = l;
            if (l.contains ("progress ="))
            {
                const double done01 = l.fromLastOccurrenceOf ("=", false, false).getDoubleValue() / 100.0;
                if (done01 < before - 0.3) ++which;         // empieza el archivo siguiente
                before = done01;
                progress = 0.1 + 0.9 * juce::jlimit (0.0, 1.0, (which + done01) / (double) jobs.size());
            }
        }
    }

    p.waitForProcessToFinish (5000);
    bool complete = p.getExitCode() == 0;
    for (auto& j : jobs) complete = complete && j.wav.getSiblingFile (j.wav.getFileName() + ".json").existsAsFile();
    return complete ? juce::Result::ok() : juce::Result::fail (T ("La transcripción no ha terminado bien.") + (last.isNotEmpty() ? T ("\n\nEl programa de transcripción dice: ") + last : juce::String()));
}

void Transcriber::run()
{
    result = juce::Result::ok();

    for (size_t i = 0; i < jobs.size() && result.wasOk(); ++i)
    {
        setStage (T ("Preparando ") + jobs[i].source.name + juce::String (juce::CharPointer_UTF8 ("…")));
        jobs[i].wav = folder.getChildFile (juce::String ((int) i) + ".wav");
        result = mix (jobs[i]);
        progress = 0.1 * (double) (i + 1) / (double) jobs.size();
    }

    if (result.wasOk())
    {
        setStage (T ("Escuchando…"));
        result = listen (true);         // sin tarjeta NVIDIA va por el procesador el solo

        if (result.failed() && ! threadShouldExit())        // tarjeta sin memoria, controlador antiguo...
        {
            setStage (T ("Escuchando, sin la tarjeta gráfica…"));
            result = listen (false);
        }
    }

    if (result.wasOk())
        for (auto& j : jobs)
        {
            const auto json = j.wav.getSiblingFile (j.wav.getFileName() + ".json").loadFileAsString();
            done.push_back ({ j.source, readJson (json), languageIn (json) });
        }

    folder.deleteRecursively();
    triggerAsyncUpdate();
}

void Transcriber::handleAsyncUpdate()
{
    stopThread (5000);
    if (cancelled) { result = stopped(); done.clear(); }        // tambien si justo habia terminado
    if (onFinish) onFinish (result, std::move (done));
    done.clear();
}

juce::String Transcriber::languageIn (const juce::String& text)      { return juce::JSON::parse (text)["result"]["language"].toString(); }

std::vector<ScriptText::Word> Transcriber::readJson (const juce::String& text)
{
    std::vector<ScriptText::Word> r;
    const auto v = juce::JSON::parse (text);

    if (auto* list = v["transcription"].getArray())
        for (auto& i : *list)
        {
            const auto raw = i["text"].toString();
            const auto w = raw.trim();
            const double a = (double) i["offsets"]["from"] / 1000.0, b = (double) i["offsets"]["to"] / 1000.0;

            // Lo que no son palabras: [Musica], (aplausos), notas...
            if (w.isEmpty() || w.startsWithChar ('[') || w.startsWithChar ('(') || w.startsWithChar ('*') || w.startsWith (juce::String::fromUTF8 ("♪"))) continue;

            if (! r.empty() && ScriptText::simple (w).isEmpty()) { r.back().text << w; continue; }      // un signo suelto

            const double from = r.empty() ? a : juce::jmax (a, r.back().start);
            r.push_back ({ w, from, juce::jmax (from + 0.02, b) });
        }

    return r;
}

int Transcriber::place (te::Edit& e, const std::vector<Done>& all, const juce::StringArray& script, bool replace)
{
    int count = 0;

    for (auto& d : all)
    {
        const auto phrases = script.isEmpty() ? ScriptText::phrases (d.words) : ScriptText::align (d.words, script);
        if (phrases.empty()) continue;

        if (replace)
            for (auto& i : Texts::items (e))
                if (i.kind() == d.source.kind && i.end() > phrases.front().start - 0.01 && i.start() < phrases.back().end + 0.01)
                    Texts::remove (e, i);

        for (size_t k = 0; k < phrases.size(); ++k)
        {
            auto& p = phrases[k];
            const double next = k + 1 < phrases.size() ? phrases[k + 1].start : p.end + 1.0;

            // Un poco mas de lo que dura, para que de tiempo a leer la ultima palabra
            Texts::add (e, p.start, juce::jmax (0.2, juce::jmin (p.end + 0.3, next) - p.start), p.text, d.source.kind);
            ++count;
        }
    }

    return count;
}
} // namespace txs
