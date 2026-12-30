#include "ClipFormat.h"
#include "ClipGain.h"
#include "Routing.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::ClipFormat
{

static const juce::Identifier txStereoSource ("txStereoSource"), txTakes ("TXTAKES"), txMono ("txMono");
static constexpr double sameEdge = 0.0005;          // segundos: bordes que se dan por iguales
static constexpr double maxHandle = 5.0;            // audio de mas que se guarda a cada lado, para poder alargar el clip

using Reader = std::unique_ptr<juce::AudioFormatReader>;

namespace
{
juce::File audioFolder (const te::Edit& e)
{
    auto d = e.editFileRetriever().getParentDirectory().getChildFile ("Audio");
    d.createDirectory();
    return d;
}

Reader open (te::Engine& e, const juce::File& f)
{
    return Reader (f.existsAsFile() ? te::AudioFileUtils::createReaderFor (e, f) : nullptr);
}

juce::Result cannotRead (const juce::File& f)       { return juce::Result::fail (T ("No se puede leer ") + f.getFileName()); }
juce::Result cannotWrite (const juce::File& f)      { return juce::Result::fail (T ("No se puede escribir en ") + f.getFullPathName()); }

int bitsOf (const juce::AudioFormatReader& r)       { return r.usesFloatingPointData || r.bitsPerSample > 24 ? 32 : 24; }

/** Escribe un WAV por bloques, con otro nombre hasta que esta entero. */
juce::Result writeWav (const juce::File& dest, double rate, int chans, int bits, const juce::StringPairArray& meta,
                       juce::int64 total, const std::function<bool (juce::AudioBuffer<float>&, juce::int64 at, int num)>& fill)
{
    const auto partial = dest.getSiblingFile (dest.getFileName() + ".parcial");
    partial.deleteFile();
    bool ok = false;

    if (auto out = partial.createOutputStream())
    {
        juce::WavAudioFormat wav;

        if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (out.get(), rate, (unsigned int) chans, bits, meta, 0) })
        {
            out.release();
            constexpr int block = 16384;
            juce::AudioBuffer<float> b (chans, block);
            ok = true;

            for (juce::int64 at = 0; ok && at < total; at += block)
            {
                const int num = (int) juce::jmin ((juce::int64) block, total - at);
                b.clear();
                ok = fill (b, at, num) && w->writeFromAudioSampleBuffer (b, 0, num);
            }

            ok = ok && w->flush();
        }
    }

    if (ok && partial.moveFileTo (dest))
        return juce::Result::ok();

    partial.deleteFile();
    return cannotWrite (dest);
}

juce::StringPairArray metadata (const juce::String& description, std::optional<double> origin, double rate)
{
    if (! origin)
        return juce::WavAudioFormat::createBWAVMetadata (description, "TxSound Studio", {}, juce::Time::getCurrentTime(), 0, {});

    return juce::WavAudioFormat::createBWAVMetadata (description, "TxSound Studio", {}, juce::Time::getCurrentTime(),
                                                     juce::jmax ((juce::int64) 0, (juce::int64) std::llround (*origin * rate)), {});
}

//==============================================================================
/** Archivo mono con la suma de los canales, o con uno de ellos. Si ya se hizo antes con ese mismo archivo, se aprovecha. */
juce::Result monoFile (te::Engine& engine, const juce::File& folder, const juce::File& source, Mono from, juce::File& result)
{
    auto r = open (engine, source);

    if (r == nullptr || r->numChannels < 2)
        return cannotRead (source);

    const auto mark = "TxSound " + monoName (from) + " " + juce::String::toHexString ((source.getFileName() + juce::String (source.getSize())
                                                                     + juce::String (source.getLastModificationTime().toMilliseconds())).hashCode64());
    const auto name = source.getFileNameWithoutExtension() + (from == Mono::sum ? ".mono" : "." + monoName (from));

    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, name + "*.wav"))
        if (auto old = open (engine, f))
            if (old->numChannels == 1 && old->lengthInSamples == r->lengthInSamples
                 && old->metadataValues.getValue (juce::WavAudioFormat::bwavDescription, {}) == mark)
            {
                result = f;
                return juce::Result::ok();
            }

    result = folder.getNonexistentChildFile (name, ".wav", false);
    const int chans = (int) r->numChannels;
    juce::AudioBuffer<float> in (chans, 16384);

    return writeWav (result, r->sampleRate, 1, bitsOf (*r), metadata (mark, SessionTc::fileOriginSeconds (source), r->sampleRate), r->lengthInSamples,
                     [&] (juce::AudioBuffer<float>& b, juce::int64 at, int num)
                     {
                         if (! r->read (in.getArrayOfWritePointers(), chans, at, num))
                             return false;

                         if (from != Mono::sum)
                         {
                             b.copyFrom (0, 0, in, from == Mono::left ? 0 : 1, 0, num);
                             return true;
                         }

                         for (int c = 0; c < chans; ++c)
                             b.addFrom (0, 0, in, c, 0, num, 1.0f / (float) chans);

                         return true;
                     });
}

juce::Result monoFile (te::Edit& e, const juce::File& source, Mono from, juce::File& result)
{
    return monoFile (e.engine, audioFolder (e), source, from, result);
}

//==============================================================================
juce::File fileIn (te::Edit& e, const juce::ValueTree& v, const juce::Identifier& id)
{
    return te::SourceFileReference::findFileFromString (e, v[id].toString());
}

bool isStereoFile (te::Edit& e, const juce::File& f)
{
    return f.existsAsFile() && te::AudioFile (e.engine, f).getNumChannels() > 1;
}

/** El clip y sus tomas: todo lo que lleva un archivo. */
std::vector<juce::ValueTree> sourcesOf (const te::Clip& c)
{
    std::vector<juce::ValueTree> r;

    for (auto t : c.state.getChildWithName (txTakes))
        r.push_back (t);

    r.push_back (c.state);          // el ultimo
    return r;
}

juce::Result toMono (te::Clip& c)
{
    auto& e = c.edit;
    std::vector<std::pair<juce::ValueTree, juce::String>> changes;

    for (auto& v : sourcesOf (c))
    {
        const auto source = fileIn (e, v, te::IDs::source);

        if (! isStereoFile (e, source))
            continue;

        juce::File mono;

        if (auto r = monoFile (e, source, monoOf (c), mono); r.failed())
            return r;

        changes.push_back ({ v, te::SourceFileReference::findPathFromFile (e, mono, e.editFileRetriever().existsAsFile()) });
    }

    auto* um = &e.getUndoManager();

    for (auto& [v, path] : changes)
    {
        v.setProperty (txStereoSource, v[te::IDs::source], um);
        v.setProperty (te::IDs::source, path, um);
    }

    return juce::Result::ok();
}

/** Vuelve a los archivos estereo de los que salio, si siguen ahi. */
void restoreStereo (te::Clip& c)
{
    auto& e = c.edit;
    auto* um = &e.getUndoManager();
    const auto current = c.state[te::IDs::source].toString();

    // Si estando en mono se eligio otra toma, el estereo que vale es el de esa toma
    for (auto t : c.state.getChildWithName (txTakes))
        if (t[te::IDs::source].toString() == current)
        {
            if (t.hasProperty (txStereoSource)) c.state.setProperty (txStereoSource, t[txStereoSource], um);
            else                                c.state.removeProperty (txStereoSource, um);
        }

    for (auto& v : sourcesOf (c))
        if (v.hasProperty (txStereoSource) && fileIn (e, v, txStereoSource).existsAsFile())
        {
            v.setProperty (te::IDs::source, v[txStereoSource], um);
            v.removeProperty (txStereoSource, um);
        }
}

//==============================================================================
/** Lo que aporta un clip (o un archivo) a uno de los dos canales. Tiempos de la linea de tiempo. */
struct Part
{
    juce::File file;
    bool right = false;
    double origin = 0.0;                    // donde cae el principio del archivo
    double start = 0.0, end = 0.0;
    float gain = 1.0f;                      // con signo: la polaridad
    float gainDb = 0.0f;
    bool inverted = false;
    std::vector<ClipGain::Range> ranges;    // tiempos del archivo
    double fadeIn = 0.0, fadeOut = 0.0;
    te::AudioFadeCurve::Type typeIn = te::AudioFadeCurve::linear, typeOut = te::AudioFadeCurve::linear;
};

/** Interpolacion con seno cardinal (ventana de Kaiser, 64 puntos) para subir la frecuencia de muestreo. El de JUCE baja
    el nivel un 1 % y entrega con retraso; este no, y cada muestra se calcula en su posicion exacta. */
struct Sinc
{
    static constexpr int half = 32, taps = half * 2, phases = 1024;

    Sinc() : table ((size_t) ((phases + 1) * taps))
    {
        auto bessel = [] (double x) { double s = 1.0, k = 1.0; for (int n = 1; n < 40; ++n) { k *= (x / (2.0 * n)) * (x / (2.0 * n)); s += k; } return s; };
        constexpr double beta = 9.0;

        for (int p = 0; p <= phases; ++p)
        {
            auto* row = table.data() + p * taps;
            double sum = 0.0;

            for (int k = 0; k < taps; ++k)
            {
                const double x = (double) (k - half + 1) - (double) p / phases, w = x / half;
                const double s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                row[k] = (float) (std::abs (w) >= 1.0 ? 0.0 : s * bessel (beta * std::sqrt (1.0 - w * w)) / bessel (beta));
                sum += row[k];
            }

            for (int k = 0; k < taps; ++k)
                row[k] = (float) (row[k] / sum);
        }
    }

    /** in apunta a la muestra (posicion - half + 1). */
    float at (const float* in, double fraction) const
    {
        const double p = fraction * phases;
        const int i = juce::jlimit (0, phases - 1, (int) p);
        const float w = (float) (p - i);
        const auto* a = table.data() + i * taps;
        const auto* b = a + taps;
        float s = 0.0f;

        for (int k = 0; k < taps; ++k)
            s += in[k] * (a[k] + w * (b[k] - a[k]));

        return s;
    }

    std::vector<float> table;
};

/** Lee el primer canal desde un instante del archivo, a la frecuencia pedida (nunca menor que la suya). */
struct Feed
{
    Feed (Reader r, double fromSeconds, double outRate)
        : reader (std::move (r)), step (reader->sampleRate / outRate), first (fromSeconds * reader->sampleRate),
          resample (std::abs (step - 1.0) > 1.0e-9)
    {
    }

    bool read (float* dest, int num)
    {
        const double x0 = first + (double) done * step;
        const auto start = resample ? (juce::int64) std::floor (x0) - Sinc::half + 1 : std::llround (first) + done;
        const int need = resample ? (int) std::ceil (num * step) + Sinc::taps + 2 : num;
        in.setSize ((int) reader->numChannels, need, false, false, true);

        if (! reader->read (in.getArrayOfWritePointers(), in.getNumChannels(), start, need))
            return false;

        if (resample)
        {
            static const Sinc sinc;

            for (int n = 0; n < num; ++n)
            {
                const double x = first + (double) (done + n) * step, whole = std::floor (x);
                dest[n] = sinc.at (in.getReadPointer (0, (int) ((juce::int64) whole - Sinc::half + 1 - start)), x - whole);
            }
        }
        else
        {
            juce::FloatVectorOperations::copy (dest, in.getReadPointer (0), num);
        }

        done += num;
        return true;
    }

    Reader reader;
    double step, first;
    bool resample;
    juce::int64 done = 0;
    juce::AudioBuffer<float> in;
};

struct Joined
{
    juce::File file;
    double origin = 0.0, start = 0.0, end = 0.0;
    float gainDb = 0.0f;
    bool inverted = false;
    std::vector<ClipGain::Range> ranges;
    double fadeIn = 0.0, fadeOut = 0.0;
    te::AudioFadeCurve::Type typeIn = te::AudioFadeCurve::linear, typeOut = te::AudioFadeCurve::linear;
    juce::Colour colour;
    juce::String name;
};

bool sameRanges (const Part& a, const Part& b)
{
    return std::equal (a.ranges.begin(), a.ranges.end(), b.ranges.begin(), b.ranges.end(), [&] (auto& x, auto& y)
    {
        return std::abs ((x.start + a.origin) - (y.start + b.origin)) < sameEdge && std::abs ((x.end + a.origin) - (y.end + b.origin)) < sameEdge
            && std::abs (x.db - y.db) < 0.01f;
    });
}

/** Escribe el archivo estereo con esas partes. Lo que es igual en las dos queda fuera, para ponerselo al clip. */
juce::Result render (te::Edit& e, std::vector<Part> parts, const juce::String& name, Joined& j)
{
    double rate = 0.0, fileEnd = 0.0;
    int bits = 24;
    std::vector<Reader> readers;
    j.name = name;
    j.start = parts.front().start;
    j.end = parts.front().end;

    for (auto& p : parts)
    {
        auto r = open (e.engine, p.file);

        if (r == nullptr || r->sampleRate <= 0.0)
            return cannotRead (p.file);

        rate = juce::jmax (rate, r->sampleRate);
        bits = juce::jmax (bits, bitsOf (*r));
        fileEnd = juce::jmax (fileEnd, p.origin + (double) r->lengthInSamples / r->sampleRate);
        j.start = juce::jmin (j.start, p.start);
        j.end = juce::jmax (j.end, p.end);
        readers.push_back (std::move (r));
    }

    double from = j.start, to = j.end;
    const bool pair = parts.size() == 2 && parts[0].right != parts[1].right;

    if (pair)
    {
        auto& a = parts[0];
        auto& b = parts[1];

        if (a.gainDb == b.gainDb && a.inverted == b.inverted && sameRanges (a, b))
        {
            j.gainDb = a.gainDb;
            j.inverted = a.inverted;
            j.ranges = a.ranges;
            a.gain = b.gain = 1.0f;
            b.ranges.clear();
        }

        // Bordes y fundidos iguales: editables, y con audio de mas para poder alargar el clip
        if (std::abs (a.start - b.start) < sameEdge && std::abs (a.fadeIn - b.fadeIn) < sameEdge && a.typeIn == b.typeIn)
        {
            j.fadeIn = a.fadeIn;
            j.typeIn = a.typeIn;
            from = juce::jmin (from, juce::jmax (juce::jmin (a.origin, b.origin), from - maxHandle));
            a.fadeIn = b.fadeIn = 0.0;
            a.start = b.start = from - 1.0;
        }

        if (std::abs (a.end - b.end) < sameEdge && std::abs (a.fadeOut - b.fadeOut) < sameEdge && a.typeOut == b.typeOut)
        {
            j.fadeOut = a.fadeOut;
            j.typeOut = a.typeOut;
            to = juce::jmax (to, juce::jmin (fileEnd, to + maxHandle));
            a.fadeOut = b.fadeOut = 0.0;
            a.end = b.end = to + 1.0;
        }

        if (! j.ranges.empty())
        {
            const double shift = a.origin;      // aun en tiempos del archivo a: abajo, del nuevo
            for (auto& r : j.ranges) { r.start += shift; r.end += shift; }
            a.ranges.clear();
        }
    }

    // En una muestra exacta del primero, para no moverlo ni una fraccion
    from = parts[0].origin + std::floor ((from - parts[0].origin) * rate + 1.0e-6) / rate;
    j.origin = from;
    for (auto& r : j.ranges) { r.start -= from; r.end -= from; }

    // Con ganancia ya aplicada puede pasar de 0 dBFS: en 32 bits flotante no recorta
    for (auto& p : parts)
        if (std::abs (p.gain) != 1.0f || ! p.ranges.empty() || ! pair)
            bits = 32;

    std::vector<std::unique_ptr<Feed>> feeds;
    std::vector<std::vector<ClipGain::Point>> points;

    for (size_t i = 0; i < parts.size(); ++i)
    {
        feeds.push_back (std::make_unique<Feed> (std::move (readers[i]), from - parts[i].origin, rate));
        points.push_back (ClipGain::toPoints (parts[i].ranges));
    }

    auto origin = SessionTc::fileOriginSeconds (parts[0].file);

    if (origin)
        *origin += from - parts[0].origin;

    j.file = audioFolder (e).getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav", false);
    std::vector<float> mono (16384);
    const double half = 0.5 / rate;

    return writeWav (j.file, rate, 2, bits, metadata ("TxSound L y R", origin, rate), (juce::int64) std::ceil ((to - from) * rate - 1.0e-6),
                     [&] (juce::AudioBuffer<float>& b, juce::int64 at, int num)
    {
        for (size_t i = 0; i < parts.size(); ++i)
        {
            const auto& p = parts[i];

            if (! feeds[i]->read (mono.data(), num))
                return false;

            auto out = b.getWritePointer (p.right ? 1 : 0);

            for (int n = 0; n < num; ++n)
            {
                const double t = from + (double) (at + n) / rate;

                if (t < p.start - half || t >= p.end - half)
                    continue;

                float g = p.gain;

                if (! points[i].empty())
                    g *= juce::Decibels::decibelsToGain (ClipGain::interpolate (points[i], t - p.origin));

                if (t < p.start + p.fadeIn)
                    g *= te::AudioFadeCurve::alphaToGainForType (p.typeIn, juce::jlimit (0.0f, 1.0f, (float) ((t - p.start) / p.fadeIn)));

                if (t > p.end - p.fadeOut)
                    g *= te::AudioFadeCurve::alphaToGainForType (p.typeOut, juce::jlimit (0.0f, 1.0f, (float) ((p.end - t) / p.fadeOut)));

                out[n] += mono[(size_t) n] * g;
            }
        }

        return true;
    });
}

te::Clip::Ptr insert (te::AudioTrack& track, const Joined& j)
{
    auto clip = track.insertWaveClip (j.name, j.file, { { te::TimePosition::fromSeconds (j.start), te::TimePosition::fromSeconds (j.end) },
                                                        te::TimeDuration::fromSeconds (j.start - j.origin) }, false);
    if (clip == nullptr)
        return {};

    clip->setAutoCrossfade (true);
    clip->setGainDB (j.gainDb);
    clip->setFadeInType (j.typeIn);
    clip->setFadeOutType (j.typeOut);
    clip->setFadeIn (te::TimeDuration::fromSeconds (j.fadeIn));
    clip->setFadeOut (te::TimeDuration::fromSeconds (j.fadeOut));

    for (auto& r : j.ranges)
        ClipGain::setRange (*clip, r.start, r.end, r.db);

    if (j.inverted)
        ClipGain::setInverted (*clip, true);

    if (! j.colour.isTransparent())
        ClipOps::setColour (*clip, j.colour);

    return clip;
}

//==============================================================================
/** 'L' o 'R' si el nombre acaba en .L, _R, -L, " R"...; si no, 0. */
juce::juce_wchar sideOf (const juce::String& name)
{
    const auto n = name.trim();
    const auto last = n.getLastCharacter();
    return n.length() > 2 && juce::String (". _-").containsChar (n[n.length() - 2]) && juce::String ("LR").containsChar (last) ? last : 0;
}

juce::String withoutSide (const juce::String& name)     { return sideOf (name) != 0 ? name.trim().dropLastCharacters (2).trim() : name; }

bool overlap (const te::Clip& a, const te::Clip& b)
{
    return a.getPosition().getStart().inSeconds() < b.getPosition().getEnd().inSeconds() - sameEdge
        && b.getPosition().getStart().inSeconds() < a.getPosition().getEnd().inSeconds() - sameEdge;
}

/** Las dos pistas de esos clips, por orden de la sesion; vacio si no son dos. */
juce::Array<te::AudioTrack*> tracksOf (const ClipOps::Clips& clips)
{
    juce::Array<te::AudioTrack*> r;

    if (! clips.isEmpty())
        for (auto t : te::getAudioTracks (clips.getFirst()->edit))
            if (std::any_of (clips.begin(), clips.end(), [t] (auto c) { return c->getTrack() == t; }))
                r.add (t);

    return r.size() == 2 ? r : juce::Array<te::AudioTrack*>();
}

/** Fundido del clip. Al arrastrar puede pisar de paso otros clips de su pista: su fundido cruzado con esos no cuenta. */
double fadeOf (const te::AudioClipBase& c, const ClipOps::Clips& clips, bool in)
{
    const auto dir = in ? te::AudioClipBase::ClipDirection::previous : te::AudioClipBase::ClipDirection::next;
    auto other = c.getAutoCrossfade() ? c.getOverlappingClip (dir) : nullptr;

    if (other != nullptr && ! clips.contains (other))
        return (double) c.state.getProperty (in ? te::IDs::fadeIn : te::IDs::fadeOut, 0.0);

    return (in ? c.getFadeIn() : c.getFadeOut()).inSeconds();
}
} // namespace

//==============================================================================
int channels (const te::Clip& c)
{
    const auto f = fileIn (c.edit, c.state, te::IDs::source);
    return f.existsAsFile() ? te::AudioFile (c.edit.engine, f).getNumChannels() : 0;
}

juce::String monoName (Mono m)      { return m == Mono::left ? "L" : m == Mono::right ? "R" : "L+R"; }

Mono monoOf (const te::Clip& c)
{
    const auto v = c.state[txMono].toString();
    return v == "L" ? Mono::left : v == "R" ? Mono::right : Mono::sum;
}

bool isFolded (const te::Clip& c)
{
    auto t = dynamic_cast<const te::AudioTrack*> (c.getTrack());
    return c.state.hasProperty (txStereoSource) && t != nullptr && ! TrackHelpers::isStereo (*t);
}

/** El estereo del que sale lo que suena. El clip guarda el de cuando paso a mono; si despues se eligio otra toma, vale el de esa. */
static juce::var stereoOf (const te::Clip& c)
{
    const auto current = c.state[te::IDs::source].toString();

    for (auto t : c.state.getChildWithName (txTakes))
        if (t[te::IDs::source].toString() == current)
            return t[txStereoSource];

    return c.state[txStereoSource];
}

juce::File ownFile (const te::Clip& c)
{
    if (isFolded (c))
        if (const auto stereo = stereoOf (c).toString(); stereo.isNotEmpty())
            if (auto f = te::SourceFileReference::findFileFromString (c.edit, stereo); f.existsAsFile())
                return f;

    return fileIn (c.edit, c.state, te::IDs::source);
}

juce::Result replaceFile (te::Clip& c, const juce::File& from, const juce::File& to, juce::UndoManager* um, Swaps* before, juce::Array<juce::File>* made)
{
    auto& e = c.edit;
    const bool relative = e.editFileRetriever().existsAsFile();
    auto path = [&] (const juce::File& f) { return te::SourceFileReference::findPathFromFile (e, f, relative); };
    struct Change { juce::ValueTree v; juce::String source, stereo; };
    std::vector<Change> changes;

    for (auto& v : sourcesOf (c))
    {
        const bool whole = v == c.state;
        const auto stereo = whole ? stereoOf (c) : v[txStereoSource];
        const bool folded = isFolded (c) && stereo.toString().isNotEmpty() && te::SourceFileReference::findFileFromString (e, stereo.toString()) == from;

        if (! folded && fileIn (e, v, te::IDs::source) != from)
            continue;

        auto shown = to;

        if (folded)
        {
            if (auto r = monoFile (e, to, monoOf (c), shown); r.failed())
                return r;

            if (made != nullptr)
                made->addIfNotAlreadyThere (shown);
        }

        changes.push_back ({ v, path (shown), folded ? path (to) : juce::String() });
    }

    if (changes.empty())
        return juce::Result::fail (T ("El clip ya no usa ") + from.getFileName());

    for (auto& k : changes)
    {
        if (before != nullptr)
            before->insert_or_assign (k.source, std::make_pair (k.v[te::IDs::source], k.v[txStereoSource]));

        if (k.stereo.isNotEmpty())
            k.v.setProperty (txStereoSource, k.stereo, um);

        k.v.setProperty (te::IDs::source, k.source, um);
    }

    return juce::Result::ok();
}

void swapBack (te::Edit& e, const Swaps& before)
{
    if (before.empty())
        return;

    for (auto t : te::getAudioTracks (e))
        for (auto c : t->getClips())
            for (auto& v : sourcesOf (*c))
                if (auto old = before.find (v[te::IDs::source].toString()); old != before.end())
                {
                    if (old->second.second.isVoid()) v.removeProperty (txStereoSource, nullptr);
                    else                             v.setProperty (txStereoSource, old->second.second, nullptr);

                    v.setProperty (te::IDs::source, old->second.first, nullptr);
                }
}

juce::File audioFolderOf (const te::Edit& e)        { return audioFolder (e); }

juce::Result prepareMono (te::Engine& e, const juce::File& folder, const juce::File& stereo, Mono m)
{
    juce::File made;
    return monoFile (e, folder, stereo, m, made);
}

juce::Result rewrite (te::Engine& engine, const juce::File& source, const juce::File& folder, const juce::String& ending, juce::File& result,
                      const std::function<bool (juce::AudioBuffer<float>&, juce::int64 at, int num)>& change, juce::int64 extra)
{
    auto r = open (engine, source);

    if (r == nullptr || r->numChannels < 1)
        return cannotRead (source);

    result = folder.getNonexistentChildFile (source.getFileNameWithoutExtension() + ending, ".wav", false);
    const int chans = (int) r->numChannels;

    return writeWav (result, r->sampleRate, chans, bitsOf (*r), metadata ("TxSound" + ending, SessionTc::fileOriginSeconds (source), r->sampleRate), r->lengthInSamples + extra,
                     [&] (juce::AudioBuffer<float>& b, juce::int64 at, int num) { return r->read (b.getArrayOfWritePointers(), chans, at, num) && change (b, at, num); });
}

juce::Result setMono (const ClipOps::Clips& clips, Mono m)
{
    struct Change { te::Clip* clip; juce::ValueTree v; juce::String path; };
    std::vector<Change> changes;

    for (auto c : clips)
    {
        if (! isFolded (*c) || monoOf (*c) == m)
            continue;

        for (auto& v : sourcesOf (*c))
        {
            if (! v.hasProperty (txStereoSource))
                continue;

            juce::File f;

            if (auto r = monoFile (c->edit, fileIn (c->edit, v, txStereoSource), m, f); r.failed())
                return r;

            changes.push_back ({ c, v, te::SourceFileReference::findPathFromFile (c->edit, f, c->edit.editFileRetriever().existsAsFile()) });
        }
    }

    for (auto& c : changes)
    {
        auto* um = &c.clip->edit.getUndoManager();

        if (m == Mono::sum) c.clip->state.removeProperty (txMono, um);
        else                c.clip->state.setProperty (txMono, monoName (m), um);

        c.v.setProperty (te::IDs::source, c.path, um);
    }

    return juce::Result::ok();
}

bool needsMono (const te::Clip& c, const te::AudioTrack& t)     { return ! TrackHelpers::isStereo (t) && channels (c) > 1; }

juce::Result fitTo (te::Clip& c, const te::AudioTrack& t)
{
    if (! TrackHelpers::isStereo (t))
        return toMono (c);

    restoreStereo (c);
    return juce::Result::ok();
}

juce::Result move (const std::vector<Move>& moves)
{
    // Primero los archivos: si alguno falla, todo se queda como estaba
    for (auto& m : moves)
        if (! TrackHelpers::isStereo (*m.track))
            for (auto& v : sourcesOf (*m.clip))
                if (const auto f = fileIn (m.clip->edit, v, te::IDs::source); isStereoFile (m.clip->edit, f))
                {
                    juce::File unused;

                    if (auto r = monoFile (m.clip->edit, f, monoOf (*m.clip), unused); r.failed())
                        return r;
                }

    for (auto& m : moves)
    {
        if (auto r = fitTo (*m.clip, *m.track); r.failed())
            return r;

        m.clip->moveTo (*m.track);
    }

    return juce::Result::ok();
}

bool canJoin (const ClipOps::Clips& clips)
{
    const auto tracks = tracksOf (clips);

    if (tracks.isEmpty())
        return false;

    for (auto c : clips)
    {
        auto w = dynamic_cast<te::WaveAudioClip*> (c);

        if (w == nullptr || w->isLooping() || w->getIsReversed() || w->getAutoTempo() || w->getAutoPitch() || w->getPitchChange() != 0.0f
             || std::abs (w->getSpeedRatio() - 1.0) > 1.0e-6 || channels (*c) != 1)
            return false;
    }

    for (auto a : clips)
        for (auto b : clips)
            if (a->getTrack() == tracks[0] && b->getTrack() == tracks[1] && overlap (*a, *b))
                return true;

    return false;
}

bool goesRight (const te::Clip& c, const ClipOps::Clips& clips)
{
    const auto tracks = tracksOf (clips);
    auto all = [&] (te::AudioTrack* t, juce::juce_wchar side)
    {
        return std::all_of (clips.begin(), clips.end(), [&] (auto x) { return x->getTrack() != t || sideOf (x->getName()) == side; });
    };

    if (tracks.isEmpty())
        return false;

    const bool swapped = all (tracks[0], 'R') && all (tracks[1], 'L');
    return (c.getTrack() == tracks[1]) != swapped;
}

juce::Result join (const ClipOps::Clips& clips, te::AudioTrack& track, ClipOps::Clips& made)
{
    if (! canJoin (clips) || ! TrackHelpers::isStereo (track))
        return juce::Result::fail (T ("Hacen falta clips mono de dos pistas, solapados, y una pista estéreo."));

    // Cada grupo de clips que se tocan en el tiempo es un clip estereo
    std::vector<te::Clip::Ptr> sorted (clips.begin(), clips.end());
    std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    std::vector<Joined> results;
    auto fail = [&] (const juce::Result& r) { for (auto& j : results) j.file.deleteFile(); return r; };

    for (size_t i = 0; i < sorted.size();)
    {
        std::vector<Part> parts;
        te::Clip* named = nullptr;
        double end = 0.0;

        for (; i < sorted.size() && (parts.empty() || sorted[i]->getPosition().getStart().inSeconds() < end - sameEdge); ++i)
        {
            auto& c = *dynamic_cast<te::AudioClipBase*> (sorted[i].get());
            const auto pos = c.getPosition();
            Part p;
            p.file = c.getOriginalFile();
            p.right = goesRight (c, clips);
            p.origin = ClipGain::toEdit (c, 0.0);
            p.start = pos.getStart().inSeconds();
            p.end = pos.getEnd().inSeconds();
            p.gainDb = c.getGainDB();
            p.inverted = ClipGain::isInverted (c);
            p.gain = juce::Decibels::decibelsToGain (p.gainDb) * (p.inverted ? -1.0f : 1.0f);
            p.ranges = ClipGain::ranges (c);
            p.fadeIn = fadeOf (c, clips, true);
            p.fadeOut = fadeOf (c, clips, false);
            p.typeIn = c.getFadeInType();
            p.typeOut = c.getFadeOutType();
            parts.push_back (p);
            end = juce::jmax (end, p.end);

            if (named == nullptr || (! p.right && goesRight (*named, clips)))
                named = &c;
        }

        Joined j;
        const auto r = render (track.edit, parts, withoutSide (named->getName()) + ".LR", j);
        j.colour = ClipOps::colour (*named);

        if (r.failed())
            return fail (r);

        results.push_back (j);
    }

    for (auto& c : sorted)
        c->removeFromParent();

    for (auto& j : results)
        if (auto c = insert (track, j))
            made.add (c.get());

    return made.size() == (int) results.size() ? juce::Result::ok() : juce::Result::fail (T ("No se ha podido crear el clip estéreo."));
}

juce::Result joinFiles (const juce::File& a, const juce::File& b, te::AudioTrack& track, double time)
{
    const bool swapped = sideOf (a.getFileNameWithoutExtension()) == 'R' && sideOf (b.getFileNameWithoutExtension()) == 'L';
    std::vector<Part> parts;

    for (auto& f : { swapped ? b : a, swapped ? a : b })
    {
        Part p;
        p.file = f;
        p.right = ! parts.empty();
        p.origin = p.start = time;
        p.end = time + te::AudioFile (track.edit.engine, f).getLength();
        parts.push_back (p);
    }

    Joined j;

    if (auto r = render (track.edit, parts, withoutSide (parts[0].file.getFileNameWithoutExtension()) + ".LR", j); r.failed())
        return r;

    return insert (track, j) != nullptr ? juce::Result::ok() : juce::Result::fail (T ("No se ha podido crear el clip estéreo."));
}

} // namespace txs::ClipFormat
