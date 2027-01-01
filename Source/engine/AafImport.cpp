#include "AafImport.h"
#include "ClipFormat.h"
#include "Markers.h"
#include "Routing.h"
#include "TrackFamily.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "Video.h"
#include "VideoFile.h"
#include "WorkProfile.h"
#include "ui/Text.h"

#if JUCE_WINDOWS
 #define NOMINMAX 1
 #define WIN32_LEAN_AND_MEAN 1
#endif

extern "C"
{
#include <libaaf.h>
#include <libaaf/utils.h>
}

using tx::T;

namespace tracktion { inline namespace engine { void txsSortPendingClips (Edit&); } }     // ParcheTracktionStudio.cmake

namespace txs::Aaf
{

namespace
{
    juce::String text (const char* s)       { return s != nullptr ? juce::String::fromUTF8 (s) : juce::String(); }
    double ratio (const aafRational_t* r)   { return r == nullptr || r->denominator == 0 ? 0.0 : (double) r->numerator / (double) r->denominator; }

    /** Unidades de edicion a segundos, sin pasar por float (la conversion de LibAAF pierde alguna muestra). */
    double seconds (aafPosition_t v, const aafRational_t* rate)
    {
        return rate == nullptr || rate->numerator == 0 ? 0.0 : (double) v * (double) rate->denominator / (double) rate->numerator;
    }

    float db (double gain)                  { return juce::Decibels::gainToDecibels ((float) gain, -100.0f); }

    /** El aviso llega con el texto ya hecho; solo interesan los avisos y los errores. */
    void logged (aafLog*, void*, int, int type, const char*, const char*, int, const char* message, void* user)
    {
        if (user != nullptr && (type == VERB_ERROR || type == VERB_WARNING))
            if (auto& log = *static_cast<juce::StringArray*> (user); log.size() < 500)
                log.add (text (message).trim());
    }

    struct Handle
    {
        ~Handle()                           { if (aafi != nullptr) aafi_release (&aafi); }
        AAF_Iface* aafi = nullptr;
        juce::StringArray log;
    };

    AAF_Iface* interfaceOf (const Document& d)
    {
        auto* h = static_cast<Handle*> (d.handle.get());
        return h != nullptr ? h->aafi : nullptr;
    }

    /** Puntos de una automatizacion; sus tiempos van de 0 a 1 en la duracion de lo que automatiza. */
    std::vector<ClipGain::Point> pointsOf (const aafiAudioGain& g, double length)
    {
        std::vector<ClipGain::Point> p;
        const bool steps = (g.flags & AAFI_INTERPOL_CONSTANT) != 0;

        for (unsigned i = 0; i < g.pts_cnt; ++i)
        {
            const double t = juce::jlimit (0.0, length, ratio (g.time + i) * length);

            if (steps && ! p.empty() && t - p.back().time > 0.002)
                p.push_back ({ t - 0.001, p.back().db });

            p.push_back ({ t, db (ratio (g.value + i)) });
        }

        std::stable_sort (p.begin(), p.end(), [] (auto& a, auto& b) { return a.time < b.time; });
        return p;
    }

    void readGain (const aafiAudioGain* g, double length, float& constant, std::vector<ClipGain::Point>& points)
    {
        if (g == nullptr || g->pts_cnt == 0 && (g->flags & AAFI_AUDIO_GAIN_CONSTANT) == 0)
            return;

        if ((g->flags & AAFI_AUDIO_GAIN_CONSTANT) != 0)
            constant += db (ratio (g->value));
        else
            points = pointsOf (*g, length);
    }

    Curve curveOf (const aafiTransition& t)
    {
        return (t.flags & AAFI_INTERPOL_POWER) != 0 ? Curve::power : (t.flags & AAFI_INTERPOL_LOG) != 0 ? Curve::log : Curve::linear;
    }

    te::AudioFadeCurve::Type fadeType (Curve c)
    {
        return c == Curve::power ? te::AudioFadeCurve::convex : c == Curve::log ? te::AudioFadeCurve::concave : te::AudioFadeCurve::linear;
    }

    /** Archivos de una carpeta y las que tiene dentro, por nombre. Con limite: puede ser un disco entero. */
    std::multimap<juce::String, juce::File> filesIn (const juce::File& folder)
    {
        std::multimap<juce::String, juce::File> m;

        if (! folder.isDirectory() || folder.getParentDirectory() == folder)
            return m;

        int seen = 0;
        const auto limit = juce::Time::getMillisecondCounter() + 20000;

        for (const auto& f : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles, juce::File::FollowSymlinks::no))
        {
            m.emplace (f.getFile().getFileName().toLowerCase(), f.getFile());

            if (++seen > 50000 || juce::Time::getMillisecondCounter() > limit)
                break;
        }

        return m;
    }

    /** De los que se llaman igual, el que comparte mas carpetas del final con la ruta original. */
    juce::File bestMatch (const std::multimap<juce::String, juce::File>& files, const juce::String& original, const juce::String& name)
    {
        const auto path = pathOf (original).replaceCharacter ('\\', '/').toLowerCase();

        for (auto& wanted : { path.fromLastOccurrenceOf ("/", false, false), name.toLowerCase() })
        {
            if (wanted.isEmpty())
                continue;

            juce::File best;
            int most = -1;

            for (auto [i, end] = files.equal_range (wanted); i != end; ++i)
            {
                const auto other = i->second.getFullPathName().replaceCharacter ('\\', '/').toLowerCase();
                int same = 0;
                while (same < juce::jmin (path.length(), other.length()) && path[path.length() - 1 - same] == other[other.length() - 1 - same]) ++same;
                if (same > most) { most = same; best = i->second; }
            }

            if (best != juce::File())
                return best;
        }

        return {};
    }

    /** La ruta que lleva escrita, si es de este equipo. A un servidor de red no se va sin que lo pida el usuario. */
    juce::File localFile (const juce::String& original)
    {
        const auto path = pathOf (original).replaceCharacter ('/', juce::File::getSeparatorChar());

        if (path.startsWith ("\\\\") || ! juce::File::isAbsolutePath (path))
            return {};

        const juce::File f (path);
        return f.existsAsFile() ? f : juce::File();
    }

    juce::String tcAt (const Document& d, double secondsFromStart)
    {
        const auto first = tc::parse (d.startTc.toStdString(), d.rate).value_or (0);
        return tc::toString (first + tc::nearestFrame (secondsFromStart, d.rate), d.rate);
    }

    juce::String decimal (double v, int places)     { return juce::String (v, places).replaceCharacter ('.', ','); }

    /** La frecuencia de Studio que corresponde a la del AAF. */
    void setRate (Document& d, const aafiTimecode* t, aafPosition_t start)
    {
        const int nominal = t != nullptr && t->fps > 0 ? t->fps : 25;
        const bool drop = t != nullptr && t->drop != 0;
        double real = t != nullptr ? ratio (t->edit_rate) : 25.0;
        const bool framesPerUnit = std::abs (real / nominal - 1.0) < 0.01;

        if (! framesPerUnit)                // unidades de edicion en muestras: la frecuencia, la nominal
        {
            if (real > 0.0) start = (aafPosition_t) std::llround ((double) start * nominal / real);
            real = drop ? nominal * 1000.0 / 1001.0 : nominal;
        }

        d.fps = real;
        d.rateSupported = false;

        for (auto& r : tc::rates())
            if (r.nominal == nominal && r.drop == drop && std::abs ((double) r.num / (double) r.den / real - 1.0) < 0.0002)
            {
                d.rate = r;
                d.rateSupported = true;
            }

        if (d.rateSupported)
        {
            d.startTc = tc::toString (start, d.rate);
            return;
        }

        // 59,94, 60, 100... : el TC se da en cuadros de la mitad (o la fraccion) que Studio si tiene
        const tc::Rate own { "", "", nominal, (std::int64_t) std::llround (real * 1001.0), 1001, drop };
        int div = 1;
        for (auto& r : tc::rates())
            for (int k : { 2, 4 })
                if (r.nominal * k == nominal && r.drop == drop && std::abs ((double) r.num * k / (double) r.den / real - 1.0) < 0.0002 && div == 1)
                {
                    d.rate = r;
                    div = k;
                }

        if (div == 1)
            d.rate = *tc::findRate ("25");

        d.startTc = div > 1 ? tc::toString (start / div, d.rate) : tc::toString (tc::secondsToFrame (tc::frameToSeconds (start, own), d.rate), d.rate);
    }
}

//==============================================================================
juce::String pathOf (const juce::String& uri)
{
    auto t = uri.trim();

    if (! t.startsWithIgnoreCase ("file:"))
        return t;

    t = juce::URL::removeEscapeChars (t.substring (5).replace ("+", "%2B"));
    t = t.replaceCharacter ('\\', '/');

    if (t.startsWith ("//"))
    {
        t = t.substring (2);
        const auto host = t.upToFirstOccurrenceOf ("/", false, false);

        if (host.isEmpty() || host.equalsIgnoreCase ("localhost") || host == "127.0.0.1")
            t = t.substring (host.length());
        else if (host.length() != 2 || host[1] != ':')
            return "//" + t;                                            // esta en un servidor
    }

    if (t.length() > 2 && t[0] == '/' && t[2] == ':')                   // /C:/...
        t = t.substring (1);

    return t;
}

float curveAt (const std::vector<ClipGain::Point>& p, double t)
{
    if (p.empty())              return 0.0f;
    if (t <= p.front().time)    return p.front().db;
    if (t >= p.back().time)     return p.back().db;

    const auto i = std::upper_bound (p.begin(), p.end(), t, [] (double v, const ClipGain::Point& q) { return v < q.time; });
    const auto& a = *(i - 1);
    const auto& b = *i;
    const double x = b.time > a.time ? (t - a.time) / (b.time - a.time) : 1.0;
    const double ga = juce::Decibels::decibelsToGain ((double) a.db), gb = juce::Decibels::decibelsToGain ((double) b.db);
    return db (ga + (gb - ga) * x);
}

std::vector<ClipGain::Range> toRanges (const std::vector<ClipGain::Point>& points, double length)
{
    std::vector<ClipGain::Range> best;

    if (points.empty() || length <= 0.0)
        return best;

    auto wanted = [&] (double t) { return juce::jlimit (ClipGain::minDb, ClipGain::maxDb, curveAt (points, t)); };

    // Un nudo en cada punto del AAF, y entre medias los que hagan falta: el AAF va en recta en amplitud y la linea, en dB
    constexpr double closest = 0.005;
    std::vector<double> knots { 0.0 };

    for (auto& p : points)
        if (p.time > knots.back() + 0.002 && p.time < length - 0.002)
            knots.push_back (p.time);

    knots.push_back (length);

    for (int pass = 0; pass < 14; ++pass)
    {
        best.clear();
        const auto n = knots.size();

        for (size_t i = 0; i < n; ++i)
        {
            // De la mitad del hueco anterior a la mitad del siguiente. Por los lados se sale del clip: dentro no hay rampa desde 0 dB
            const double before = i > 0 ? (knots[i] - knots[i - 1]) * 0.5 : 1.5 * (knots[1] - knots[0]);
            const double after = i + 1 < n ? (knots[i + 1] - knots[i]) * 0.5 : 1.5 * (knots[i] - knots[i - 1]);
            ClipGain::Range r { knots[i] - before, knots[i] + after, wanted (knots[i]), before + after };

            if (! best.empty() && std::abs (best.back().db - r.db) < 0.01f)
            {
                best.back().end = r.end;
                best.back().ramp = best.back().end - best.back().start;
            }
            else
            {
                best.push_back (r);
            }
        }

        const auto line = ClipGain::toPoints (best);
        std::vector<double> finer;

        for (size_t i = 0; i + 1 < n; ++i)
        {
            finer.push_back (knots[i]);
            const double gap = knots[i + 1] - knots[i];
            float worst = 0.0f;

            for (int k = 0; k <= 8; ++k)
            {
                const double t = knots[i] + gap * k / 8.0;
                worst = juce::jmax (worst, std::abs (ClipGain::interpolate (line, t) - wanted (t)));
            }

            if (worst > 1.0f && gap > closest * 2.0)
                finer.push_back (knots[i] + gap * 0.5);
        }

        if (finer.size() + 1 == n || finer.size() > 600)
            break;

        finer.push_back (length);
        knots = std::move (finer);
    }

    best.erase (std::remove_if (best.begin(), best.end(), [] (auto& r) { return std::abs (r.db) < 0.05f; }), best.end());
    return best;
}

//==============================================================================
int Document::numClips() const
{
    int n = 0;
    for (auto& t : tracks) n += (int) t.clips.size();
    return n;
}

int Document::numMissing() const
{
    return (int) std::count_if (sources.begin(), sources.end(), [] (auto& s) { return s.missing(); });
}

double Document::end() const
{
    double e = 0.0;
    for (auto& t : tracks) for (auto& c : t.clips) e = juce::jmax (e, c.start + c.length);
    return e;
}

double Document::timelineStart (const te::Edit& e) const
{
    // Mismo TC, aunque la sesion vaya a otros fps: 10:00:00:12 a 24 es 10:00:00:12,5 a 25
    const auto& session = SessionTc::rate (e);
    const auto frame = tc::parse (startTc.toStdString(), rate).value_or (0);

    if (juce::String (session.id) == rate.id)
        return SessionTc::timelineOf (e, frame);

    const auto parts = juce::StringArray::fromTokens (startTc, ":;", {});
    const auto label = tc::fromFields (parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), 0, session);
    return SessionTc::timelineOf (e, label) + parts[3].getIntValue() * (double) rate.den / (double) rate.num;
}

juce::Result read (const juce::File& aaf, const juce::File& mediaFolder, Document& d, int proToolsOptions)
{
    d = {};
    d.file = aaf;
    d.name = aaf.getFileNameWithoutExtension();

    if (! aaf.existsAsFile())
        return juce::Result::fail (T ("No se encuentra ") + aaf.getFileName() + ".");

    // Un AAF es un archivo compuesto de Microsoft: si no empieza asi, LibAAF no lo va a leer
    {
        static const juce::uint8 signature[] { 0xd0, 0xcf, 0x11, 0xe0, 0xa1, 0xb1, 0x1a, 0xe1 };
        juce::uint8 head[8] {};
        juce::FileInputStream in (aaf);
        if (! in.openedOk() || in.read (head, 8) != 8 || std::memcmp (head, signature, 8) != 0)
            return juce::Result::fail (aaf.getFileName() + T (" no es un AAF, o está dañado."));
    }

    auto handle = std::make_shared<Handle>();
    d.handle = handle;
    auto*& aafi = handle->aafi;
    aafi = aafi_alloc (nullptr);

    if (aafi == nullptr)
        return juce::Result::fail (T ("No hay memoria para leer el AAF."));

    aafi_set_debug (aafi, VERB_WARNING, 0, nullptr, &logged, &handle->log);
    aafi_set_option_int (aafi, "protools", proToolsOptions);

    if (mediaFolder.isDirectory())
        aafi_set_option_str (aafi, "media_location", mediaFolder.getFullPathName().toRawUTF8());

    const bool ok = aafi_load_file (aafi, aaf.getFullPathName().toRawUTF8()) == 0;
    d.log = handle->log;

    if (! ok || aafi->Audio == nullptr)
        return juce::Result::fail (T ("No se puede leer ") + aaf.getFileName() + T (": está dañado o incompleto. Vuelve a exportarlo desde el programa de origen.")
                                     + (d.log.isEmpty() ? juce::String() : " (" + d.log[d.log.size() - 1].trim().trimCharactersAtEnd (".") + ")"));

    if (auto sequence = text (aafi->compositionName); sequence.isNotEmpty())
        d.name = sequence;

    if (aafi->aafd != nullptr)
        d.product = (text (aafi->aafd->Identification.ProductName) + " " + text (aafi->aafd->Identification.ProductVersionString)).trim();

    setRate (d, aafi->Timecode, aafi->Timecode != nullptr ? aafi->Timecode->start : 0);

    // --- Archivos de audio
    std::map<const aafiAudioEssenceFile*, int> index;

    for (auto* f = aafi->Audio->essenceFiles; f != nullptr; f = f->next)
    {
        Source s;
        s.name = text (f->name).isNotEmpty() ? text (f->name) : text (f->unique_name);
        s.original = text (f->original_file_path);
        s.embedded = f->is_embedded != 0;
        s.channels = f->channels;
        s.sampleRate = f->samplerate;
        s.essence = f;

        if (! s.embedded)
        {
            s.file = localFile (s.original);

            if (s.file == juce::File() && f->usable_file_path != nullptr)
                if (const juce::File found (text (f->usable_file_path)); found.existsAsFile())
                    s.file = found;
        }

        index[f] = (int) d.sources.size();
        d.sources.push_back (std::move (s));
    }

    // --- Pistas y clips
    const double total = seconds (aafi->compositionLength, aafi->compositionLength_editRate);

    for (auto* t = aafi->Audio->Tracks; t != nullptr; t = t->next)
    {
        Track track;
        track.number = (int) t->number;
        track.name = text (t->name).trim();
        if (track.name.isEmpty()) track.name = "Audio " + juce::String (t->number);
        track.muted = t->mute != 0;
        track.solo = t->solo != 0;
        readGain (t->gain, total, track.gainDb, track.automation);

        if (t->pan != nullptr)
        {
            if ((t->pan->flags & AAFI_AUDIO_GAIN_CONSTANT) != 0)    track.pan = juce::jlimit (-1.0f, 1.0f, (float) (ratio (t->pan->value) * 2.0 - 1.0));
            else                                                    track.panAutomation = t->pan->pts_cnt > 0;
        }

        for (auto* i = t->timelineItems; i != nullptr; i = i->next)
        {
            if (i->type != AAFI_AUDIO_CLIP || i->data == nullptr)
                continue;

            auto& a = *static_cast<aafiAudioClip*> (i->data);
            Clip c;
            c.start = seconds (a.pos, t->edit_rate);
            c.length = seconds (a.len, t->edit_rate);
            c.offset = juce::jmax (0.0, seconds (a.essence_offset, t->edit_rate));
            c.muted = a.mute != 0;
            c.name = text (a.subClipName);
            readGain (a.gain, c.length, c.gainDb, c.automation);
            readGain (a.automation, c.length, c.gainDb, c.automation);

            for (auto* p = a.essencePointerList; p != nullptr; p = p->next)
                if (auto found = index.find (p->essenceFile); found != index.end())
                {
                    c.audio.push_back ({ found->second, (int) p->essenceChannel });
                    if (c.name.isEmpty()) c.name = d.sources[(size_t) found->second].name;
                }

            if (i->prev != nullptr && i->prev->type == AAFI_TRANS)
                if (auto& f = *static_cast<aafiTransition*> (i->prev->data); (f.flags & (AAFI_TRANS_FADE_IN | AAFI_TRANS_XFADE)) != 0)
                {
                    c.fadeIn = seconds (f.len, t->edit_rate);
                    c.curveIn = curveOf (f);
                }

            if (i->next != nullptr && i->next->type == AAFI_TRANS)
                if (auto& f = *static_cast<aafiTransition*> (i->next->data); (f.flags & (AAFI_TRANS_FADE_OUT | AAFI_TRANS_XFADE)) != 0)
                {
                    c.fadeOut = seconds (f.len, t->edit_rate);
                    c.curveOut = curveOf (f);
                }

            if (c.length > 0.0)
                track.clips.push_back (std::move (c));
        }

        d.tracks.push_back (std::move (track));
    }

    // --- Marcadores
    for (auto* m = aafi->Markers; m != nullptr; m = m->next)
    {
        Marker k;
        k.start = seconds (m->start, m->edit_rate);
        k.length = seconds (juce::jmax ((aafPosition_t) 0, m->length), m->edit_rate);
        k.name = text (m->name).trim();
        k.comment = text (m->comment).trim();
        if (m->RGBColor[0] != 0 || m->RGBColor[1] != 0 || m->RGBColor[2] != 0)
            k.colour = juce::Colour ((juce::uint8) (m->RGBColor[0] >> 8), (juce::uint8) (m->RGBColor[1] >> 8), (juce::uint8) (m->RGBColor[2] >> 8));
        d.markers.push_back (std::move (k));
    }

    // --- Video: LibAAF da el primero de la secuencia
    if (aafi->Video != nullptr && aafi->Video->Tracks != nullptr)
        for (auto* i = aafi->Video->Tracks->timelineItems; i != nullptr && ! d.video; i = i->next)
            if (i->type == AAFI_VIDEO_CLIP && i->data != nullptr)
                if (auto& v = *static_cast<aafiVideoClip*> (i->data); v.Essence != nullptr)
                {
                    VideoClip k;
                    k.name = text (v.Essence->name);
                    k.original = text (v.Essence->original_file_path);
                    k.embedded = v.Essence->is_embedded != 0;
                    k.start = seconds (v.pos - v.essence_offset, aafi->Video->Tracks->edit_rate);
                    k.file = localFile (k.original);
                    k.several = d.log.joinIntoString ("\n").containsIgnoreCase ("only one video clip");
                    d.video = k;
                }

    locate (d, aaf.getParentDirectory());
    if (mediaFolder.isDirectory()) locate (d, mediaFolder);
    return juce::Result::ok();
}

void locate (Document& d, const juce::File& folder)
{
    const bool video = d.video && ! d.video->file.existsAsFile();

    if (d.numMissing() == 0 && ! video)
        return;

    const auto files = filesIn (folder);

    for (auto& s : d.sources)
        if (s.missing())
            s.file = bestMatch (files, s.original, s.name);

    if (video)
        d.video->file = bestMatch (files, d.video->original, d.video->name);
}

//==============================================================================
namespace
{
    /** Los canales que se oyen en un clip, cada uno de un archivo ya localizado. */
    struct Pick
    {
        juce::File file;
        int channel = 1;
        bool operator== (const Pick& o) const   { return file == o.file && channel == o.channel; }
        bool operator< (const Pick& o) const    { return file == o.file ? channel < o.channel : file.getFullPathName() < o.file.getFullPathName(); }
    };

    struct Ready { std::vector<Pick> channels; double rate = 0.0; };    // canal 1, 2... del archivo original

    struct Worker
    {
        Worker (te::Engine& e, const Document& doc, Prepared& p, const std::function<bool (double, const juce::String&)>& f)
            : engine (e), d (doc), out (p), progress (f)
        {
            formats.registerBasicFormats();
        }

        /** Nombre libre en la carpeta de este AAF. */
        juce::File newFile (const juce::String& name, const juce::String& extension) const
        {
            auto stem = juce::File::createLegalFileName (name).trim();
            if (stem.isEmpty()) stem = "audio";
            return out.folder.getNonexistentChildFile (stem.substring (0, 100), extension);
        }

        static juce::String stemOf (const juce::String& name)
        {
            for (auto* x : { ".wav", ".wave", ".aif", ".aiff", ".aifc", ".bwf", ".mp3", ".mxf", ".mov", ".mp4" })
                if (name.endsWithIgnoreCase (x)) return name.dropLastCharacters ((int) std::strlen (x));
            return name;
        }

        /** El archivo de una fuente, ya en su sitio y en un formato que se pueda leer. */
        juce::Result bring (const Source& s, bool copy, Ready& r, double from, double share)
        {
            juce::File f = s.file;
            const auto stem = stemOf (s.name.isNotEmpty() ? s.name : s.file.getFileName());

            if (s.embedded)
            {
                char* made = nullptr;
                auto* aafi = interfaceOf (d);
                auto* essence = static_cast<aafiAudioEssenceFile*> (s.essence);
                const auto dest = newFile (stem, essence->type == AAFI_ESSENCE_TYPE_AIFC ? ".aif" : ".wav");

                if (aafi_extractAudioEssenceFile (aafi, essence, AAFI_EXTRACT_DEFAULT, out.folder.getFullPathName().toRawUTF8(), 0, 0,
                                                  dest.getFileName().toRawUTF8(), &made) != 0)
                    return juce::Result::fail (T ("No se puede sacar del AAF."));

                f = juce::File (text (made));
                std::free (made);
            }

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));

            if (reader == nullptr)                      // MXF, MOV, MP4...: su audio, en WAV
            {
                juce::Array<juce::File> made;
                const auto result = VideoFile::extractAudio (f, out.folder, made, [&] (double p) { return progress (from + p * share, T ("Sacando el audio de ") + s.name); });

                if (s.embedded) f.deleteFile();
                if (result.failed()) return result;
                if (made.isEmpty()) return juce::Result::fail (T ("No lleva audio."));

                for (auto& m : made)
                    if (std::unique_ptr<juce::AudioFormatReader> x { formats.createReaderFor (m) }; x != nullptr)
                    {
                        r.rate = x->sampleRate;
                        for (int c = 1; c <= (int) x->numChannels; ++c) r.channels.push_back ({ m, c });
                    }

                return r.channels.empty() ? juce::Result::fail (T ("No se puede leer.")) : juce::Result::ok();
            }

            if (! s.embedded && copy)
            {
                const auto dest = newFile (stem, f.getFileExtension());
                if (! f.copyFileTo (dest)) { dest.deleteFile(); return juce::Result::fail (T ("No se puede copiar a la carpeta de la sesión.")); }
                f = dest;
            }

            r.rate = reader->sampleRate;
            for (int c = 1; c <= (int) reader->numChannels; ++c) r.channels.push_back ({ f, c });
            return juce::Result::ok();
        }

        /** Archivo con justo esos canales: el original si ya es asi; si no, uno nuevo. */
        juce::Result build (const std::vector<Pick>& picks, const juce::String& name, juce::File& result)
        {
            if (auto done = built.find (picks); done != built.end())
            {
                result = done->second;
                return juce::Result::ok();
            }

            std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
            juce::int64 length = 0;

            for (auto& p : picks)
            {
                readers.emplace_back (formats.createReaderFor (p.file));
                if (readers.back() == nullptr || p.channel > (int) readers.back()->numChannels) return juce::Result::fail (T ("No se puede leer ") + p.file.getFileName());
                length = juce::jmax (length, readers.back()->lengthInSamples);
            }

            bool whole = (int) readers[0]->numChannels == (int) picks.size();
            for (size_t i = 0; i < picks.size(); ++i) whole = whole && picks[i].file == picks[0].file && picks[i].channel == (int) i + 1;

            if (whole)
            {
                built[picks] = result = picks[0].file;
                return juce::Result::ok();
            }

            for (auto& r : readers)
                if (std::abs (r->sampleRate - readers[0]->sampleRate) > 0.5) return juce::Result::fail (T ("Sus canales van a frecuencias distintas."));

            const auto dest = newFile (stemOf (name) + (picks.size() == 1 ? " (canal " + juce::String (picks[0].channel) + ")" : juce::String (" (L+R)")), ".wav");
            const bool isFloat = readers[0]->usesFloatingPointData;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::FileOutputStream> stream (dest.createOutputStream());
            if (stream == nullptr) return juce::Result::fail (T ("No se puede escribir en la carpeta de la sesión."));

            // El TC de origen se conserva
            juce::StringPairArray meta;
            if (const auto t = readers[0]->metadataValues[juce::WavAudioFormat::bwavTimeReference]; t.isNotEmpty()) meta.set (juce::WavAudioFormat::bwavTimeReference, t);

            std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), readers[0]->sampleRate, (unsigned) picks.size(),
                                                                                  isFloat ? 32 : juce::jmax (16, juce::jmin (24, (int) readers[0]->bitsPerSample)), meta, 0));
            if (writer == nullptr) return juce::Result::fail (T ("No se puede escribir el audio."));
            stream.release();

            constexpr int block = 65536;
            juce::AudioBuffer<float> b ((int) picks.size(), block);
            bool ok = true;

            for (juce::int64 at = 0; at < length && ok; at += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, length - at);
                b.clear();

                for (size_t i = 0; i < picks.size() && ok; ++i)
                {
                    juce::AudioBuffer<float> all ((int) readers[i]->numChannels, n);
                    ok = readers[i]->read (all.getArrayOfWritePointers(), all.getNumChannels(), at, n);
                    b.copyFrom ((int) i, 0, all, picks[i].channel - 1, 0, n);
                }

                ok = ok && writer->writeFromAudioSampleBuffer (b, 0, n) && progress (-1.0, {});
            }

            writer.reset();

            if (! ok)
            {
                dest.deleteFile();
                return juce::Result::fail (T ("No se ha podido escribir ") + dest.getFileName());
            }

            built[picks] = result = dest;
            return juce::Result::ok();
        }

        te::Engine& engine;
        const Document& d;
        Prepared& out;
        const std::function<bool (double, const juce::String&)>& progress;
        juce::AudioFormatManager formats;
        std::map<std::vector<Pick>, juce::File> built;
    };
}

juce::Result prepare (te::Engine& engine, const Document& d, const juce::File& sessionFolder, bool copy, Prepared& out,
                      const std::function<bool (double, const juce::String&)>& progress)
{
    out = {};
    const auto audio = sessionFolder.getChildFile ("Audio");
    out.folder = audio.getNonexistentChildFile (juce::File::createLegalFileName (d.name).trim().substring (0, 80), {}, true);

    if (auto r = out.folder.createDirectory(); r.failed())
        return juce::Result::fail (T ("No se puede crear la carpeta del audio: ") + r.getErrorMessage());

    bool cancelled = false;
    double last = 0.0;
    const std::function<bool (double, const juce::String&)> report = [&] (double p, const juce::String& what)
    {
        if (p >= 0.0) last = p;
        cancelled = cancelled || ! progress (last, what);
        return ! cancelled;
    };

    auto giveUp = [&] (const juce::String& why) { out.folder.deleteRecursively(); out.lanes.clear(); return juce::Result::fail (why); };
    Worker w (engine, d, out, report);

    // --- Cada archivo que se usa, una vez
    std::vector<Ready> ready (d.sources.size());
    std::set<int> used;
    for (auto& t : d.tracks) for (auto& c : t.clips) for (auto& a : c.audio) used.insert (a.source);

    int done = 0;
    for (int i : used)
    {
        const auto& s = d.sources[(size_t) i];
        const double from = 0.8 * done++ / (double) used.size();

        if (! report (from, T ("Preparando ") + s.name))
            return giveUp (T ("Cancelado"));

        if (s.missing())
            out.warnings.add (T ("Falta el archivo ") + s.name + (s.original.isNotEmpty() ? " (" + pathOf (s.original) + ")" : juce::String()));
        else if (auto r = w.bring (s, copy, ready[(size_t) i], from, 0.8 / (double) used.size()); r.failed() && ! cancelled)
            out.warnings.add (s.name + ": " + r.getErrorMessage());

        if (cancelled)
            return giveUp (T ("Cancelado"));
    }

    // --- Cada clip, con los canales que le tocan
    int clips = 0;
    const int total = juce::jmax (1, d.numClips());

    for (auto& t : d.tracks)
    {
        if (t.clips.empty())
            continue;

        struct Expanded { std::vector<Pick> picks; bool missing = false; int wanted = 1; };
        std::vector<Expanded> all;
        int width = 1;

        for (auto& c : t.clips)
        {
            Expanded e;
            e.wanted = 0;

            for (auto& a : c.audio)
            {
                const auto& r = ready[(size_t) a.source];
                const auto& s = d.sources[(size_t) a.source];
                const int have = (int) r.channels.size();
                e.wanted += a.channel > 0 ? 1 : juce::jmax (1, have > 0 ? have : s.channels);

                if (have == 0)                          e.missing = true;
                else if (a.channel == 0)                e.picks.insert (e.picks.end(), r.channels.begin(), r.channels.end());
                else                                    e.picks.push_back (r.channels[(size_t) (juce::jmin (a.channel, have) - 1)]);
            }

            e.missing = e.missing || e.picks.empty();
            e.wanted = juce::jmax (1, e.wanted);
            width = juce::jmax (width, e.wanted);
            all.push_back (std::move (e));
        }

        // Studio tiene pistas mono y estereo: con mas canales, una mono por canal
        const bool split = width > 2;
        const size_t first = out.lanes.size();

        for (int i = 0; i < (split ? width : 1); ++i)
            out.lanes.push_back ({ split ? t.name + "." + juce::String (i + 1) : t.name, width == 2, &t, {} });

        if (split)
            out.warnings.add (t.name + T (": tiene ") + juce::String (width) + T (" canales y va en ") + juce::String (width) + T (" pistas mono."));

        for (size_t n = 0; n < t.clips.size(); ++n)
        {
            const auto& c = t.clips[n];
            auto& e = all[n];

            if (! report (0.8 + 0.2 * clips++ / total, T ("Preparando los clips…")))
                return giveUp (T ("Cancelado"));

            for (int i = 0; i < (split ? e.wanted : 1); ++i)
            {
                Prepared::Item item { &c, {}, e.missing };

                if (! e.missing)
                {
                    const auto picks = split ? std::vector<Pick> { e.picks[(size_t) juce::jmin (i, (int) e.picks.size() - 1)] } : e.picks;

                    if (auto r = w.build (picks, c.name, item.file); r.failed())
                    {
                        if (cancelled) return giveUp (T ("Cancelado"));
                        out.warnings.add (c.name + ": " + r.getErrorMessage());
                        item.missing = true;
                    }
                }

                // Lo que falta se queda en su sitio: si se deja ahi un archivo con ese nombre, suena
                if (item.missing)
                    item.file = out.folder.getChildFile (juce::File::createLegalFileName (Worker::stemOf (c.name) + ".wav"));

                out.lanes[first + (size_t) i].items.push_back (item);
            }
        }

        if (t.panAutomation)
            out.warnings.add (t.name + T (": su automatización de panorama no se importa."));
    }

    // Lo que se saco solo para separar canales no hace falta
    std::set<juce::String> kept;
    for (auto& l : out.lanes) for (auto& i : l.items) kept.insert (i.file.getFullPathName());
    for (auto& f : out.folder.findChildFiles (juce::File::findFiles, false))
        if (kept.count (f.getFullPathName()) == 0) f.deleteFile();

    if (d.video)
    {
        if (d.video->embedded && d.video->file == juce::File())     out.warnings.add (T ("El vídeo va dentro del AAF y no se puede sacar: expórtalo aparte."));
        else if (! d.video->file.existsAsFile())                    out.warnings.add (T ("Falta el vídeo ") + d.video->name + T (": impórtalo desde Archivo > Importar > Importar vídeo."));
        if (d.video->several)                                       out.warnings.add (T ("La secuencia tiene varios clips de vídeo: solo se enlaza el primero."));
    }

    return juce::Result::ok();
}

//==============================================================================
/** La linea de un clip con la automatizacion de su pista sumada. */
static std::vector<ClipGain::Point> addCurves (const std::vector<ClipGain::Point>& clip, const std::vector<ClipGain::Point>& track, double start, double length)
{
    if (track.empty())
        return clip;

    std::vector<double> times { 0.0, length };
    for (auto& p : clip)  times.push_back (juce::jlimit (0.0, length, p.time));
    for (auto& p : track) if (p.time > start && p.time < start + length) times.push_back (p.time - start);
    std::sort (times.begin(), times.end());
    times.erase (std::unique (times.begin(), times.end()), times.end());

    std::vector<ClipGain::Point> r;
    for (double t : times) r.push_back ({ t, curveAt (clip, t) + curveAt (track, start + t) });
    return r;
}

const juce::Identifier sortedAsId ("txAafName"), sortedToId ("txAafTrack"), sortedFromId ("txAafFrom"), madeId ("txAafMade");

void addTrackLevel (Clip& c, const Track& t)
{
    c.gainDb += t.automation.empty() ? t.gainDb : 0.0f;
    c.automation = addCurves (c.automation, t.automation, c.start, c.length);
    c.muted = c.muted || t.muted;
}

void apply (te::Edit& e, const Document& d, const Prepared& p, const Placement& where)
{
    e.getUndoManager().beginNewTransaction (T ("Importar AAF"));

    if (where.sessionAtStart)
        if (const auto f = tc::parse ((where.startTc.isNotEmpty() ? where.startTc : d.startTc).toStdString(), d.rate))
            SessionTc::change (e, *tc::findRate (d.rate.id), *f, false);

    const double zero = where.sessionAtStart ? 0.0 : where.start;
    auto at = [] (double t) { return te::TimePosition::fromSeconds (t); };

    if (where.profile.isNotEmpty())
        e.state.setProperty ("txWorkProfile", where.profile, nullptr);

    juce::Array<te::EditItemID> filled;         // si dos pistas del AAF van a la misma, la segunda no borra a la primera

    for (auto& lane : p.lanes)
    {
        const auto n = (size_t) (lane.track - d.tracks.data());
        const auto to = n < where.destinations.size() ? where.destinations[n] : Placement::Destination();
        if (to.skip) continue;

        auto* track = to.track.isValid() ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, to.track)) : nullptr;
        const bool existing = track != nullptr;

        if (existing && ! to.keep && ! filled.contains (to.track))
        {
            double first = std::numeric_limits<double>::max(), last = 0.0;

            for (auto& other : p.lanes)
                if (const auto m = (size_t) (other.track - d.tracks.data()); m < where.destinations.size() && where.destinations[m].track == to.track && ! where.destinations[m].skip)
                    for (auto& item : other.items)
                    {
                        first = juce::jmin (first, juce::jmax (0.0, zero + item.clip->start));
                        last = juce::jmax (last, zero + item.clip->start + item.clip->length);
                    }

            if (last > first)
                te::deleteRegion (*track, { at (first), at (last) });

            filled.add (to.track);
        }

        if (! existing) track = TrackHelpers::addAudioTrack (e, lane.stereo, lane.name, lane.track->colour);
        if (track == nullptr) continue;

        // Una locucion de referencia no debe sonar en la mezcla: su pista nace en «Sin salida». Las que ya estaban, como esten
        if (! existing && WorkProfile::isGuide (lane.track->sortedTo)) Routing::setOutput (*track, { Routing::Output::Type::listen, {}, {} });
        if (! existing && lane.track->sortedTo.isNotEmpty()) TrackFamily::settle (*track, lane.track->sortedTo);       // por el mismo stem que las demas

        auto* um = &e.getUndoManager();
        if (lane.track->sortedTo.isNotEmpty()) track->state.setProperty (sortedToId, lane.track->sortedTo, um);
        if (! existing && lane.track->sortedTo.isNotEmpty()) track->state.setProperty (madeId, true, um);

        for (auto& item : lane.items)
        {
            auto c = *item.clip;

            if (existing)           // el fader de la pista no se toca: su nivel, al clip
                addTrackLevel (c, *lane.track);

            const double start = zero + c.start, end = start + c.length;
            if (end <= 0.0) continue;

            const double from = juce::jmax (0.0, start);        // lo que cae antes de la sesion se recorta
            auto clip = track->insertWaveClip (Worker::stemOf (c.name), item.file, { { at (from), at (end) }, te::TimeDuration::fromSeconds (c.offset + from - start) }, false);
            if (clip == nullptr) continue;

            clip->setAutoCrossfade (true);
            clip->setGainDB (c.gainDb);
            clip->setMuted (c.muted);
            if (c.pan != 0.0f) clip->setPan (c.pan);

            if (c.sortedAs.isNotEmpty())
            {
                clip->state.setProperty (sortedAsId, c.sortedAs, um);
                if (c.sortedFrom.isNotEmpty()) clip->state.setProperty (sortedFromId, c.sortedFrom, um);
                clip->state.setProperty (sortedToId, lane.track->sortedTo, um);
            }

            if (from == start) clip->setFadeIn (te::TimeDuration::fromSeconds (c.fadeIn));
            clip->setFadeOut (te::TimeDuration::fromSeconds (c.fadeOut));
            clip->setFadeInType (fadeType (c.curveIn));
            clip->setFadeOutType (fadeType (c.curveOut));

            if (auto ranges = toRanges (c.automation, c.length); ! ranges.empty())
            {
                for (auto& r : ranges) { r.start += c.offset; r.end += c.offset; }      // la linea va con el archivo
                ClipGain::setRanges (*clip, ranges);
            }

            if (existing)
                if (const auto r = ClipFormat::fitTo (*clip, *track); r.failed())
                    clip->setName (clip->getName() + T (" (sin convertir)"));
        }

        // En orden ya, dentro de este deshacer: de el dependen los fundidos cruzados
        te::txsSortPendingClips (e);

        if (existing)
            continue;

        const auto& t = *lane.track;

        if (auto* v = track->getVolumePlugin())
        {
            v->setVolumeDb (juce::jlimit (-100.0f, 6.0f, t.gainDb));
            if (t.pan != 0.0f) v->setPan (t.pan);

            if (! t.automation.empty() && v->volParam != nullptr)
            {
                // Entre punto y punto la curva es recta en amplitud: con uno cada 3 dB se sigue bien en la escala del fader
                auto& curve = v->volParam->getCurve();
                auto add = [&] (double s, float level)
                {
                    if (zero + s >= 0.0) curve.addPoint (at (zero + s), te::decibelsToVolumeFaderPosition (juce::jlimit (-100.0f, 6.0f, level)), 0.0f);
                };

                for (size_t i = 0; i < t.automation.size(); ++i)
                {
                    const auto& a = t.automation[i];
                    add (a.time, a.db);

                    if (i + 1 < t.automation.size())
                    {
                        const auto& b = t.automation[i + 1];
                        const int n = juce::jlimit (1, 24, juce::roundToInt (std::abs (a.db - b.db) / 3.0f));
                        for (int k = 1; k < n; ++k)
                        {
                            const double s = a.time + (b.time - a.time) * k / n;
                            add (s, curveAt (t.automation, s));
                        }
                    }
                }
            }
        }

        if (t.muted) track->setMute (true);
        if (t.solo)  track->setSolo (true);
    }

    if (where.markers)
        for (auto& m : d.markers)
            if (zero + m.start >= 0.0)
            {
                // De un cuadro o menos es un punto, no un tramo
                auto* k = m.length > 1.5 / d.fps ? Markers::addCycle (e, zero + m.start, zero + m.start + m.length, m.name)
                                                 : Markers::add (e, zero + m.start, m.name);
                if (k == nullptr) continue;
                if (m.comment.isNotEmpty())     Markers::setNote (*k, m.comment);
                if (! m.colour.isTransparent()) Markers::setColour (*k, m.colour);
            }

    if (where.video && d.video && d.video->file.existsAsFile())
    {
        juce::String error;
        const auto source = VideoFile::open (d.video->file, error);
        Video::Info i;
        i.frames = (std::int64_t) (60.0 * i.fps());         // si no se puede abrir, se vera que falta
        Video::add (e, d.video->file, source != nullptr ? source->info() : i, zero + d.video->start);
    }
}

juce::String report (const Document& d, const Prepared* p)
{
    juce::String t;
    t << d.name << "\n" << d.file.getFileName() << (d.product.isNotEmpty() ? " (" + d.product + ")" : juce::String()) << "\n"
      << "Empieza en " << d.startTc << " a " << decimal (d.fps, 3) << " fps"
      << (d.rateSupported ? "" : T (" (Studio no tiene esa frecuencia: el TC se muestra a ") + juce::String::fromUTF8 (d.rate.name) + ")") << "\n";

    for (auto& k : d.tracks)
    {
        t << "\n" << k.name << (k.muted ? "  [mute]" : "") << (k.solo ? "  [solo]" : "");
        if (k.gainDb != 0.0f)       t << "  " << decimal (k.gainDb, 1) << " dB";
        if (k.pan != 0.0f)          t << "  pan " << decimal (k.pan, 2);
        if (! k.automation.empty()) t << T ("  volumen automatizado: ") << (int) k.automation.size() << " puntos";
        t << "\n";

        for (auto& c : k.clips)
        {
            t << "  " << tcAt (d, c.start) << "  " << decimal (c.length, 3) << " s  " << c.name;
            if (c.offset > 0.0)         t << "  desde " << decimal (c.offset, 3) << " s";
            if (c.gainDb != 0.0f)       t << "  " << decimal (c.gainDb, 1) << " dB";
            if (! c.automation.empty()) t << T ("  línea de ganancia: ") << (int) c.automation.size() << " puntos";
            if (c.fadeIn > 0.0)         t << "  entrada " << decimal (c.fadeIn, 3) << " s";
            if (c.fadeOut > 0.0)        t << "  salida " << decimal (c.fadeOut, 3) << " s";
            if (c.muted)                t << "  [mute]";
            t << "\n";
        }
    }

    t << "\nArchivos\n";
    for (auto& s : d.sources)
        t << "  " << s.name << "  " << (s.channels > 0 ? juce::String (s.channels) + " can. " : juce::String()) << (s.sampleRate > 0 ? juce::String ((int) s.sampleRate) + " Hz  " : juce::String())
          << (s.embedded ? T ("dentro del AAF") : s.missing() ? "NO ENCONTRADO: " + pathOf (s.original) : s.file.getFullPathName()) << "\n";

    if (d.video)
        t << T ("\nVídeo: ") << d.video->name << "  desde " << tcAt (d, d.video->start) << "  "
          << (d.video->file.existsAsFile() ? d.video->file.getFullPathName() : d.video->embedded ? T ("dentro del AAF") : "NO ENCONTRADO: " + pathOf (d.video->original)) << "\n";

    if (! d.markers.empty())
    {
        t << "\nMarcadores\n";
        for (auto& m : d.markers) t << "  " << tcAt (d, m.start) << "  " << m.name << (m.comment.isNotEmpty() ? ": " + m.comment : juce::String()) << "\n";
    }

    if (p != nullptr && ! p->warnings.isEmpty())
        t << "\nAvisos\n  " << p->warnings.joinIntoString ("\n  ") << "\n";

    if (! d.log.isEmpty())
        t << "\nMensajes de LibAAF\n  " << d.log.joinIntoString ("\n  ") << "\n";

    return t;
}

} // namespace txs::Aaf
