#include "ClipSync.h"
#include "Automation.h"
#include "ClipGain.h"
#include "ClipRepair.h"
#include "OfflineChain.h"
#include "SessionFormat.h"
#include "SessionTimecode.h"
#include "Takes.h"
#include "TrackGroups.h"
#include "ui/Text.h"

using tx::T;

namespace txs::ClipSync
{
juce::String whyNot (te::AudioClipBase& c)
{
    if (dynamic_cast<te::WaveAudioClip*> (&c) == nullptr)           return T ("no es un clip de audio");
    if (c.isLooping() || c.getIsReversed())                         return T ("está en bucle o al revés");
    if (std::abs (c.getSpeedRatio() - 1.0) > 1.0e-6)                return T ("está estirado");
    if (! c.getOriginalFile().existsAsFile())                       return T ("falta su archivo");
    return {};
}

Source sourceOf (te::AudioClipBase& c)
{
    // El principio, justo en una muestra del archivo: es desde donde se cuenta el desfase
    const auto p = c.getPosition();
    const double a = p.getOffset().inSeconds(), rate = te::AudioFile (c.edit.engine, c.getOriginalFile()).getSampleRate();
    return { c.itemID, c.getName(), c.getOriginalFile(), rate > 0.0 ? std::round (a * rate) / rate : a, a + p.getLength().inSeconds() };
}

std::optional<SyncFinder::Audio> open (te::Engine& e, const Source& s)
{
    std::shared_ptr<juce::AudioFormatReader> r (s.file.existsAsFile() ? te::AudioFileUtils::createReaderFor (e, s.file) : nullptr);
    if (r == nullptr || r->sampleRate <= 0.0 || r->numChannels < 1) return {};

    const auto first = (juce::int64) std::llround (juce::jmax (0.0, s.a) * r->sampleRate);
    const auto last = juce::jmin ((juce::int64) std::llround (s.b * r->sampleRate), r->lengthInSamples);
    const int chans = juce::jmin (2, (int) r->numChannels);
    auto buffer = std::make_shared<juce::AudioBuffer<float>>();
    bool sum = chans > 1;

    // Un lado del reves (cable mal soldado, M/S sin decodificar): sumados se anulan
    if (sum)
    {
        double both = 0.0, own = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            const int n = (int) juce::jmin ((juce::int64) 8192, last - first);
            if (n <= 0) break;
            buffer->setSize (2, n);
            if (! r->read (buffer->getArrayOfWritePointers(), 2, first + (last - first - n) * i / 12, n)) return {};
            for (int k = 0; k < n; ++k)
            {
                const double x = buffer->getSample (0, k), y = buffer->getSample (1, k);
                both += (x + y) * (x + y) * 0.25;
                own += juce::jmax (x * x, y * y);
            }
        }
        sum = both > 0.05 * own;
    }

    SyncFinder::Audio a;
    a.rate = r->sampleRate;
    a.length = juce::jmax ((juce::int64) 0, last - first);
    a.read = [r, buffer, chans, sum, first, length = a.length] (juce::int64 start, int num, float* dest)
    {
        std::fill (dest, dest + num, 0.0f);
        const auto from = juce::jmax ((juce::int64) 0, start), to = juce::jmin (length, start + num);
        if (from >= to) return true;
        const int n = (int) (to - from);
        buffer->setSize (chans, n, false, false, true);
        if (! r->read (buffer->getArrayOfWritePointers(), chans, first + from, n)) return false;
        float* d = dest + (from - start);
        juce::FloatVectorOperations::copy (d, buffer->getReadPointer (0), n);
        if (sum) { juce::FloatVectorOperations::add (d, buffer->getReadPointer (1), n); juce::FloatVectorOperations::multiply (d, 0.5f, n); }
        return true;
    };
    return a;
}

/** Al reproducir, un archivo a otra frecuencia que la sesion suena dos de sus muestras tarde (el filtro de Tracktion). Medido. */
static double lateness (te::AudioClipBase& c)
{
    const double rate = te::AudioFile (c.edit.engine, c.getOriginalFile()).getSampleRate();
    return rate > 0.0 && std::abs (rate - SessionFormat::of (c.edit).rate) > 0.5 ? 2.0 / rate : 0.0;
}

double startFor (te::AudioClipBase& master, const Source& m, te::AudioClipBase& clip, const Source& s, const SyncFinder::Result& r, bool driftFixed)
{
    // Donde cae ahora el principio de lo analizado de cada uno: puede que lo hayan recortado mientras tanto
    const double lead = ClipGain::toEdit (clip, s.a) - clip.getPosition().getStart().inSeconds();
    const double masterZero = ClipGain::toEdit (master, m.a) + lateness (master) - lateness (clip);
    const double k = r.driftPpm * 1.0e-6;
    if (driftFixed) return masterZero + r.offset - lead * (1.0 + k);
    return masterZero + r.at (r.from) - r.from - lead;
}

bool sameRecording (te::AudioClipBase& a, te::AudioClipBase& b)
{
    const auto fa = a.getOriginalFile(), fb = b.getOriginalFile();
    if (fa == fb) return false;
    const te::AudioFile x (a.edit.engine, fa), y (b.edit.engine, fb);
    if (! x.isValid() || ! y.isValid() || std::abs (x.getSampleRate() - y.getSampleRate()) > 0.5 || std::abs (x.getLength() - y.getLength()) > 0.02) return false;
    const auto ha = SessionTc::fileOriginSeconds (fa), hb = SessionTc::fileOriginSeconds (fb);
    if (ha && hb && std::abs (*ha - *hb) > 0.02) return false;
    auto zero = [] (te::AudioClipBase& c) { return c.getPosition().getStart().inSeconds() - c.getPosition().getOffset().inSeconds(); };
    return std::abs (zero (a) - zero (b)) < 0.03;
}

juce::String whyNotFix (te::AudioClipBase& c)
{
    if (OfflineChain::isActive (c) || ClipRepair::originalOf (c) != juce::File()) return T ("tiene procesado o reparación: fíjalo antes (F7) o quítalo");
    if (Takes::count (c) > 1)                                                     return T ("tiene varias tomas: quédate antes con una");
    return {};
}

juce::Result writeFixed (te::Engine& engine, const juce::File& source, const juce::File& folder, double ppm, juce::File& result, const std::function<bool (double)>& progress)
{
    std::unique_ptr<juce::AudioFormatReader> r (source.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, source) : nullptr);
    const auto cannotRead = juce::Result::fail (T ("No se puede leer ") + source.getFileName());
    if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate <= 0.0) return cannotRead;

    const double stretch = 1.0 + ppm * 1.0e-6, step = 1.0 / stretch;
    const int chans = (int) r->numChannels, bits = r->usesFloatingPointData ? 32 : 24;
    const auto total = (juce::int64) std::llround ((double) r->lengthInSamples * stretch);
    const auto mark = "TxSound deriva " + juce::String (ppm, 4) + " " + juce::String::toHexString ((source.getFileName() + juce::String (source.getSize()) + juce::String (source.getLastModificationTime().toMilliseconds())).hashCode64());
    const auto name = source.getFileNameWithoutExtension() + ".sinc";

    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, name + "*.wav"))
        if (std::unique_ptr<juce::AudioFormatReader> old (te::AudioFileUtils::createReaderFor (engine, f)); old != nullptr && old->lengthInSamples == total
             && old->metadataValues.getValue (juce::WavAudioFormat::bwavDescription, {}) == mark)
        {
            result = f;
            return juce::Result::ok();
        }

    folder.createDirectory();
    const auto cannotWrite = juce::Result::fail (T ("No se puede escribir en ") + folder.getFullPathName());
    if (const auto room = folder.getBytesFreeOnVolume(); room > 0 && room < total * chans * bits / 8 + 100000000)
        return juce::Result::fail (T ("No hay sitio en el disco para la copia de ") + source.getFileName());

    result = folder.getNonexistentChildFile (name, ".wav", false);
    const auto partial = result.getSiblingFile (result.getFileName() + ".parcial");
    partial.deleteFile();
    auto stream = partial.createOutputStream();
    if (stream == nullptr) return cannotWrite;

    const auto origin = SessionTc::fileOriginSeconds (source);
    const auto meta = juce::WavAudioFormat::createBWAVMetadata (mark, "TxSound Studio", {}, juce::Time::getCurrentTime(), (juce::int64) std::llround (origin.value_or (0.0) * r->sampleRate), {});
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), r->sampleRate, (unsigned) chans, bits, meta, 0));
    if (w == nullptr) { stream.reset(); partial.deleteFile(); return cannotWrite; }
    stream.release();

    const SyncFinder::Interpolator sinc (juce::jmin (1.0, stretch));
    constexpr int block = 16384;
    juce::AudioBuffer<float> in, out (chans, block);
    auto problem = juce::Result::ok();

    for (juce::int64 at = 0; at < total && problem.wasOk(); at += block)
    {
        const int num = (int) juce::jmin ((juce::int64) block, total - at);
        const auto first = (juce::int64) std::floor ((double) at * step) - sinc.margin();
        const int need = (int) ((juce::int64) std::ceil ((double) (at + num) * step) + sinc.margin() - first + 1);
        in.setSize (chans, need, false, false, true);
        in.clear();
        if (! r->read (in.getArrayOfWritePointers(), chans, first, need)) { problem = cannotRead; break; }      // fuera del archivo, silencio

        for (int c = 0; c < chans; ++c)
        {
            const float* x = in.getReadPointer (c);
            float* y = out.getWritePointer (c);
            for (int i = 0; i < num; ++i) y[i] = sinc.at (x, first, (double) (at + i) * step);
        }

        if (! w->writeFromAudioSampleBuffer (out, 0, num))                                  problem = cannotWrite;
        else if (progress && ! progress ((double) (at + num) / (double) total))             problem = juce::Result::fail ("cancelado");
    }

    if (problem.wasOk() && ! w->flush()) problem = cannotWrite;
    w.reset();
    if (problem.wasOk() && ! partial.moveFileTo (result)) problem = cannotWrite;
    if (problem.failed()) partial.deleteFile();
    return problem;
}

Company companyOf (te::AudioClipBase& c)
{
    Company r;
    const auto p = c.getPosition();
    auto near = [] (te::TimePosition a, te::TimePosition b) { return std::abs ((a - b).inSeconds()) < 0.002; };

    if (auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack()))
        for (auto* x : TrackGroups::linked (*t, TrackGroups::edit))
            if (x != t)
                for (auto* o : x->getClips())
                    if (near (o->getPosition().getStart(), p.getStart()) && near (o->getPosition().getEnd(), p.getEnd())) r.clips.add (o);

    // El audio de un video se importa con el: el principio de los dos archivos cae en el mismo instante
    const double zero = p.getStart().inSeconds() - p.getOffset().inSeconds();
    for (auto& v : Video::clips (c.edit))
        if (std::abs (v.start() - v.offset() - zero) < 1.5 * (double) SessionTc::rate (c.edit).den / (double) SessionTc::rate (c.edit).num
             && v.start() < p.getEnd().inSeconds() && v.end() > p.getStart().inSeconds())
            r.videos.add (v);
    return r;
}

juce::Result apply (te::Edit& e, te::EditItemID masterId, const std::vector<Move>& moves, juce::StringArray& notes)
{
    auto* um = &e.getUndoManager();
    struct Job { te::AudioClipBase::Ptr clip; const Move* move; double by; bool own; };
    std::vector<Job> jobs;
    juce::Array<Video::Clip> videos;
    std::vector<double> videoBy;

    for (auto& m : moves)
    {
        auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (e, m.clip));
        if (c == nullptr || c->getTrack() == nullptr) return juce::Result::fail (T ("Uno de los clips ya no está."));
        jobs.push_back ({ c, &m, m.start - c->getPosition().getStart().inSeconds(), true });
    }

    // El que manda no se mueve, ni su video
    Company still;
    if (auto* m = dynamic_cast<te::AudioClipBase*> (te::findClipForID (e, masterId))) still = companyOf (*m);
    std::vector<std::pair<te::Clip::Ptr, double>> others;       // MIDI y demas: solo se mueven
    for (size_t i = 0, n = jobs.size(); i < n; ++i)
    {
        if (! jobs[i].move->withCompany) continue;
        const auto [clip, move, by, own] = jobs[i];
        const auto company = companyOf (*clip);
        for (auto* o : company.clips)
        {
            if (o->itemID == masterId || std::any_of (jobs.begin(), jobs.end(), [o] (auto& j) { return j.clip.get() == o; })) continue;
            if (move->ppm != 0.0) notes.addIfNotAlreadyThere (o->getName() + T (": se ha movido con su toma, pero sin corregirle la deriva."));
            if (auto* a = dynamic_cast<te::AudioClipBase*> (o)) jobs.push_back ({ a, move, by, false });
            else                                                others.push_back ({ o, by });
        }
        for (auto& v : company.videos)
            if (! videos.contains (v) && ! still.videos.contains (v)) { videos.add (v); videoBy.push_back (by); }
    }

    ClipOps::Clips all;
    for (auto& j : jobs) all.add (j.clip.get());
    for (auto& o : others) all.add (o.first.get());
    Automation::ClipMove carried (all);

    for (auto& j : jobs)
    {
        auto& c = *j.clip;
        auto p = c.getPosition();
        double start = p.getStart().inSeconds() + j.by, offset = p.getOffset().inSeconds(), length = p.getLength().inSeconds();

        if (j.own && j.move->ppm != 0.0 && j.move->fixed != juce::File())
        {
            const double k = 1.0 + j.move->ppm * 1.0e-6;
            if (const auto r = ClipFormat::replaceFile (c, ClipFormat::ownFile (c), j.move->fixed, um); r.failed()) { um->undoCurrentTransactionOnly(); return r; }
            offset *= k;
            length *= k;
            auto ranges = ClipGain::ranges (c);
            for (auto& g : ranges) { g.start *= k; g.end *= k; }
            if (! ranges.empty()) ClipGain::setRanges (c, ranges);
        }

        if (start < 0.0)
        {
            if (length + start < 0.02) { um->undoCurrentTransactionOnly(); return juce::Result::fail (c.getName() + T (" quedaría entero antes del inicio de la sesión.")); }
            offset -= start;
            length += start;
            start = 0.0;
            notes.addIfNotAlreadyThere (c.getName() + T (": empezaría antes de la sesión. Se ha recortado su principio; sigue en sincronía."));
        }

        c.setPosition ({ { te::TimePosition::fromSeconds (start), te::TimeDuration::fromSeconds (length) }, te::TimeDuration::fromSeconds (offset) });
        if (j.own && j.move->invert) ClipGain::setInverted (c, ! ClipGain::isInverted (c));
    }

    for (auto& [c, by] : others) c->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, c->getPosition().getStart().inSeconds() + by)), false, true);

    for (int i = 0; i < videos.size(); ++i)
    {
        const double to = videos[i].start() + videoBy[(size_t) i], frame = Video::toFrame (e, to);
        Video::setStart (e, videos[i], frame);
        if (std::abs (frame - to) > 0.0005) notes.addIfNotAlreadyThere (T ("El vídeo va siempre en un cuadro entero: ha quedado a ") + juce::String (std::abs (frame - to) * 1000.0, 1).replaceCharacter ('.', ',')
                                                                         + T (" ms de su sitio exacto. Si quieres evitarlo, marca como principal la toma de la cámara."));
    }

    carried.apply();
    return juce::Result::ok();
}

juce::Result writePreview (te::Engine& engine, const Source& master, const Source& other, const SyncFinder::Result& r, double t, bool sides, bool driftFixed, bool invert, const juce::File& result)
{
    const auto a = open (engine, master), b = open (engine, other);
    if (! a || ! b) return juce::Result::fail (T ("No se pueden leer los archivos."));

    constexpr double rate = 48000.0, seconds = 12.0;
    const int n = (int) juce::jmin (seconds * rate, juce::jmax (0.5, r.to - r.from) * rate);
    t = juce::jlimit (r.from, juce::jmax (r.from, r.to - n / rate), t - 0.5 * n / rate);
    std::vector<float> x, y;
    const double k = 1.0 + r.driftPpm * 1.0e-6;

    // Sin corregir la deriva, la segunda corre a su paso: se oye lo que se separan ahi
    const double at = driftFixed ? r.at (t) : r.at (r.from) + (t - r.from);
    if (! SyncFinder::readAt (*a, at, 1.0, rate, n, x) || ! SyncFinder::readAt (*b, t, driftFixed ? 1.0 / k : 1.0, rate, n, y))
        return juce::Result::fail (T ("No se pueden leer los archivos."));

    auto level = [] (std::vector<float>& v)
    {
        double e = 0.0;
        float top = 0.0f;
        for (float s : v) { e += (double) s * s; top = juce::jmax (top, std::abs (s)); }
        const double rms = std::sqrt (e / (double) juce::jmax ((size_t) 1, v.size()));
        const float g = rms < 1.0e-6 ? 0.0f : (float) juce::jmin (0.1 / rms, 0.9 / (double) top);
        for (float& s : v) s *= g;
    };
    level (x);
    level (y);

    juce::AudioBuffer<float> out (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float fade = juce::jmin (1.0f, (float) juce::jmin (i, n - i) / 480.0f);
        const float p = x[(size_t) i] * fade, q = y[(size_t) i] * fade * (invert ? -1.0f : 1.0f);
        out.setSample (0, i, sides ? p : 0.5f * (p + q));
        out.setSample (1, i, sides ? q : 0.5f * (p + q));
    }

    result.deleteFile();
    juce::WavAudioFormat wav;
    auto stream = result.createOutputStream();
    if (stream == nullptr) return juce::Result::fail (T ("No se puede escribir la escucha."));
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));
    if (w == nullptr) return juce::Result::fail (T ("No se puede escribir la escucha."));
    stream.release();
    return w->writeFromAudioSampleBuffer (out, 0, n) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir la escucha."));
}
} // namespace txs::ClipSync
