#include "Delivery.h"
#include "ListenOnly.h"
#include "Identify.h"
#include "Listen.h"
#include "Markers.h"
#include "MeterTapPlugin.h"
#include "Reference.h"
#include "Routing.h"
#include "Sidechain.h"
#include "ScriptText.h"
#include "SessionName.h"
#include "SessionTimecode.h"
#include "Stems.h"
#include "Templates.h"
#include "UserTemplates.h"
#include "Versions.h"
#include "ZipIn.h"
#include "ui/Text.h"
#include <set>

using tx::T;

namespace txs::Delivery
{
namespace
{
const char* const folderName = "Entregas";

const char* idOf (Exporter::Type t)
{
    using X = Exporter::Type;
    return t == X::aiff ? "aiff" : t == X::flac ? "flac" : t == X::ogg ? "ogg" : t == X::mp3 ? "mp3" : "wav";
}

juce::var formatVar (const Exporter::Format& f)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("tipo", idOf (f.type));
    if (f.type == Exporter::Type::mp3) o->setProperty ("kbps", f.kbps); else o->setProperty ("bits", f.bits);
    o->setProperty ("frecuencia", f.rate);
    if (f.mono) o->setProperty ("mono", true);
    return o;
}

Exporter::Format formatFrom (const juce::var& v)
{
    Exporter::Format f;
    for (auto t : { Exporter::Type::wav, Exporter::Type::aiff, Exporter::Type::flac, Exporter::Type::ogg, Exporter::Type::mp3 }) if (v["tipo"].toString() == idOf (t)) f.type = t;
    const int bits = v.getProperty ("bits", 24);
    f.bits = bits == 16 || bits == 32 ? bits : 24;
    f.kbps = juce::jlimit (64, 320, (int) v.getProperty ("kbps", 320));
    f.rate = juce::jlimit (8000.0, 192000.0, (double) v.getProperty ("frecuencia", 48000.0));
    f.mono = v["mono"];
    return f;
}

Template complete()
{
    Template t;
    t.name = T ("Entrega completa");
    t.mailSubject = "{promo}";
    t.mailText = T ("Hola:\n\nAquí tienes {promo}, con sus mezclas, stems y pistas.\n\n{enlace}\n\nUn saludo.");
    return t;
}

Template spot()
{
    Template t;
    t.name = T ("Cuña de radio");
    t.stems = t.tracks = false;
    t.mixFolder = {};
    Exporter::Format mp3;
    mp3.type = Exporter::Type::mp3;
    mp3.kbps = 320;
    t.mixFormats = { {}, mp3 };
    t.sessionLevel = false;
    t.level = Exporter::Level::peak;
    t.truePeak = -1.0f;
    t.mailSubject = "{promo}";
    t.mailText = T ("Hola:\n\nAquí tienes la cuña {promo}, en WAV y en MP3.\n\n{enlace}\n\nUn saludo.");
    return t;
}

/** Una carpeta o un nombre: lo que quede vacio no deja huecos. */
juce::String tidyName (const juce::String& s)
{
    return juce::File::createLegalFileName (juce::StringArray::fromTokens (s.replaceCharacters ("/\\:", "---"), " ", {}).joinIntoString (" ").trim()).trim().trimCharactersAtEnd (". ");
}

juce::String squeeze (juce::String s)
{
    while (s.contains ("  ")) s = s.replace ("  ", " ");
    return s.trim();
}

juce::File into (const juce::File& root, const juce::String& path)
{
    auto f = root;
    for (auto& p : juce::StringArray::fromTokens (path, "/\\", {})) if (const auto n = tidyName (p); n.isNotEmpty()) f = f.getChildFile (n);
    return f;
}


/** Hay algo que suene de esa pista en ese tramo. */
bool sounds (te::AudioTrack& t, double start, double end)
{
    for (auto* c : t.getClips())
        if (! c->isMuted() && c->getPosition().getStart().inSeconds() < end - 0.001 && c->getPosition().getEnd().inSeconds() > start + 0.001) return true;
    return false;
}
} // namespace

//==============================================================================
juce::String Template::label() const        { return profile.isEmpty() ? name : name + T ("  ·  ") + profile; }

juce::String Template::nameOf (const juce::String& track) const
{
    for (auto& [from, to] : names) if (ScriptText::simple (from) == ScriptText::simple (track)) return to;
    const auto t = track.trim();
    return t.startsWithIgnoreCase ("stem ") ? t.substring (5).trim() : t;
}

juce::var toVar (const Template& t)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("stems", t.stems);
    o->setProperty ("pistas", t.tracks);
    o->setProperty ("versiones_solo_en_la_larga", t.versionsOnlyInLongest);
    o->setProperty ("carpeta_mezclas", t.mixFolder);
    o->setProperty ("carpeta_stems", t.stemFolder);
    o->setProperty ("carpeta_pistas", t.trackFolder);
    o->setProperty ("nombre_mezcla", t.mixName);
    o->setProperty ("nombre_canal", t.channelName);
    o->setProperty ("zip", t.zipName);
    juce::Array<juce::var> formats;
    for (auto& f : t.mixFormats) formats.add (formatVar (f));
    o->setProperty ("formatos_mezcla", formats);
    o->setProperty ("formato_canal", formatVar (t.channelFormat));
    o->setProperty ("nivel", t.sessionLevel ? "sesion" : t.level == Exporter::Level::loudness ? "sonoridad" : t.level == Exporter::Level::peak ? "pico" : "ninguno");
    o->setProperty ("lufs", juce::roundToInt (t.lufs * 10.0f) / 10.0);
    o->setProperty ("pico", juce::roundToInt (t.truePeak * 10.0f) / 10.0);
    juce::Array<juce::var> names;
    for (auto& [from, to] : t.names)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("pista", from);
        n->setProperty ("entrega", to);
        names.add (n);
    }
    o->setProperty ("nombres", names);
    o->setProperty ("correo_asunto", t.mailSubject);
    o->setProperty ("correo_texto", t.mailText);
    return o;
}

Template fromVar (const juce::var& v)
{
    Template t = complete();
    auto text = [&] (const char* key, juce::String& to) { if (v.hasProperty (key)) to = v[key].toString(); };
    t.stems = v.getProperty ("stems", true);
    t.tracks = v.getProperty ("pistas", true);
    t.versionsOnlyInLongest = v.getProperty ("versiones_solo_en_la_larga", true);
    text ("carpeta_mezclas", t.mixFolder);
    text ("carpeta_stems", t.stemFolder);
    text ("carpeta_pistas", t.trackFolder);
    text ("nombre_mezcla", t.mixName);
    text ("nombre_canal", t.channelName);
    text ("zip", t.zipName);
    text ("correo_asunto", t.mailSubject);
    text ("correo_texto", t.mailText);
    if (auto* a = v["formatos_mezcla"].getArray(); a != nullptr && ! a->isEmpty())
    {
        t.mixFormats.clear();
        for (auto& x : *a) t.mixFormats.push_back (formatFrom (x));
    }
    if (v["formato_canal"].isObject()) t.channelFormat = formatFrom (v["formato_canal"]);
    const auto level = v["nivel"].toString();
    t.sessionLevel = level.isEmpty() || level == "sesion";
    t.level = level == "pico" ? Exporter::Level::peak : level == "ninguno" ? Exporter::Level::none : Exporter::Level::loudness;
    t.lufs = juce::jlimit (-60.0f, 0.0f, (float) v.getProperty ("lufs", -23.0));
    t.truePeak = juce::jlimit (-20.0f, 0.0f, (float) v.getProperty ("pico", -1.0));
    if (auto* a = v["nombres"].getArray()) for (auto& x : *a) if (x["pista"].toString().isNotEmpty()) t.names[x["pista"].toString()] = x["entrega"].toString();
    return t;
}

std::vector<Template> templates()
{
    std::vector<Template> r { complete(), spot() };
    for (auto& p : WorkProfile::names())
    {
        const auto folder = WorkProfile::root().getChildFile (p).getChildFile (folderName);
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.json");
        files.sort();
        for (auto& f : files)
            if (const auto v = juce::JSON::parse (f.loadFileAsString()); v.isObject())
            {
                auto t = fromVar (v);
                t.name = f.getFileNameWithoutExtension();
                t.profile = p;
                t.file = f;
                r.push_back (t);
            }
    }
    return r;
}

juce::Result save (Template& t, const juce::String& profile, const juce::String& name)
{
    if (const auto r = UserTemplates::checkName (name); r.failed()) return r;
    const auto f = WorkProfile::root().getChildFile (profile).getChildFile (folderName).getChildFile (name.trim() + ".json");
    if (const auto r = f.getParentDirectory().createDirectory(); r.failed()) return r;
    if (! f.replaceWithText (juce::JSON::toString (toVar (t)))) return juce::Result::fail (T ("No se puede escribir ") + f.getFullPathName());
    t.name = name.trim();
    t.profile = profile;
    t.file = f;
    return juce::Result::ok();
}

//==============================================================================
int Plan::notes() const
{
    int n = warnings.size();
    for (auto& r : rows) n += r.note.isNotEmpty() ? 1 : 0;
    return n;
}

juce::String fill (const juce::String& pattern, te::Edit& e, const juce::File& session, int seconds, const juce::String& version, const juce::String& channel)
{
    const auto length = seconds > 0 ? juce::String (seconds) : juce::String();
    return pattern.replace ("{fecha}", SessionName::date (session), true).replace ("{promo}", SessionName::promo (e, session), true)
                  .replace ("{duracion}", length, true).replace ("{version}", version, true).replace ("{canal}", channel, true)
                  .replace ("{sesion}", session.getFileNameWithoutExtension(), true).replace ("{pieza}", squeeze (length + " " + version), true);
}

static std::vector<Versions::Piece> piecesOf (te::Edit& e)
{
    const auto r = Versions::pieces (e);
    return r.empty() ? Versions::piecesByName (e) : r;
}

Plan plan (te::Edit& e, const Template& t, const juce::File& where, bool replace, const juce::File& session)
{
    Plan p;
    auto fail = [&] (const juce::String& s) { p.error = s; return p; };
    const auto pieces = piecesOf (e);
    if (pieces.empty()) return fail (T ("No hay piezas. Pon un marcador de ciclo sobre cada una, con su duración exacta, y que su nombre empiece por ella: «30 Estreno». Con el guion o con un AAF se crean solos."));
    if (t.mixFormats.empty()) return fail (T ("La plantilla no dice en qué formato van las mezclas."));

    const auto promo = tidyName (squeeze (fill ("{fecha} {promo}", e, session)));
    p.folder = where.getChildFile (promo.isEmpty() ? T ("Entrega") : promo);
    // Sin sustituir, nunca encima de otra entrega: ni se pisa nada ni se mezclan dos
    if (! replace)
        for (int n = 2; p.folder.exists() && (! p.folder.isDirectory() || p.folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0); ++n)
            p.folder = where.getChildFile (promo + " (" + juce::String (n) + ")");

    const auto profile = WorkProfile::load (t.profile.isEmpty() ? WorkProfile::general() : t.profile);
    auto* versions = Versions::track (e);
    std::set<juce::String> used;
    auto file = [&] (const juce::String& folder, const juce::String& name, const Exporter::Format& f, juce::String& note)
    {
        const auto base = tidyName (name).substring (0, 150);
        const auto dir = into (p.folder, folder);
        for (int n = 1;; ++n)
        {
            const auto x = dir.getChildFile ((base.isEmpty() ? T ("Sin nombre") : base) + (n > 1 ? " (" + juce::String (n) + ")" : juce::String()) + Exporter::extension (f));
            if (! used.insert (x.getFullPathName().toLowerCase()).second) { note = T ("Hay otro archivo con el mismo nombre."); continue; }
            return x;
        }
    };

    // Los que llevan voz en off: para avisar de una version sin su locucion
    juce::Array<te::AudioTrack*> voices, stems, sources;
    for (auto* k : te::getAudioTracks (e))
    {
        if (Reference::is (*k) || Listen::is (*k) || WorkProfile::isGuide (k->getName())) continue;
        const auto out = Routing::currentOutput (*k).type;
        if (out == Routing::Output::Type::keyOnly) continue;
        if (Routing::isSourceTrack (*k) && k != versions)
        {
            sources.add (k);
            if (Identify::roleOfTrack (k->getName(), profile) == Identify::Role::narration) voices.add (k);
        }
    }
    // Un bus que solo hace de llave no es un stem, aunque por error suene en la mezcla
    juce::StringArray keys;
    for (auto* k : Exporter::stems (e))
        if (! Routing::isSourceTrack (*k) && ! Listen::is (*k))
        {
            if (Routing::kind (*k) == Routing::Kind::fx && ! Sidechain::listeners (*k).isEmpty()) keys.add (T ("«") + k->getName() + T ("»"));
            else stems.add (k);
        }
    if (! keys.isEmpty()) p.warnings.add (keys.joinIntoString (", ") + T (" hace de llave y además suena en la mezcla: las voces salen más altas y los stems no suman. En su salida, elige «Solo llave»."));

    const int longest = pieces.front().seconds;
    std::set<int> seen;
    int missingVersion = 0;
    for (auto& x : pieces)
    {
        const bool first = seen.insert (x.seconds).second;
        const auto shown = squeeze (juce::String (x.seconds) + " " + x.name);
        const double seconds = x.end - x.start;
        auto add = [&] (Kind kind, te::AudioTrack* k, const juce::String& folder, const juce::String& pattern, const Exporter::Format& f, double length)
        {
            Row r;
            r.kind = kind;
            r.piece = shown;
            r.channel = k != nullptr ? k->getName() : juce::String();
            r.marker = x.marker;
            if (k != nullptr) r.track = k->itemID;
            r.seconds = length;
            r.format = f;
            const auto channel = k != nullptr ? t.nameOf (k->getName()) : juce::String();
            if (channel == "-") return static_cast<Row*> (nullptr);
            r.file = file (fill (folder, e, session, x.seconds, x.name, channel), squeeze (fill (pattern, e, session, x.seconds, x.name, channel)), f, r.note);
            p.rows.push_back (std::move (r));
            return &p.rows.back();
        };

        for (auto& f : t.mixFormats)
            if (auto* r = add (Kind::mix, nullptr, t.mixFolder, t.mixName, f, seconds))
            {
                const bool voice = std::any_of (voices.begin(), voices.end(), [&] (auto* k) { return ! k->isMuted (true) && sounds (*k, x.start, x.end); });
                const bool any = std::any_of (sources.begin(), sources.end(), [&] (auto* k) { return sounds (*k, x.start, x.end); });
                if (! any)                                              r->note = T ("Está vacía: no hay ningún clip.");
                else if (std::abs (seconds - x.seconds) > 0.0005)       r->note = T ("No dura lo suyo: ") + juce::String (seconds, 3).replaceCharacter ('.', ',') + T (" s en vez de ") + juce::String (x.seconds) + ".";
                else if (! voices.isEmpty() && ! voice)                 r->note = T ("No tiene locución.");
            }
        if (x.name.isEmpty()) ++missingVersion;
        if (! first) continue;

        if (t.stems)
            for (auto* k : stems)
                if (auto* r = add (Kind::stem, k, t.stemFolder, t.channelName, t.channelFormat, seconds))
                    if (k->isMuted (true)) r->note = T ("Está en Mute: saldrá en silencio.");

        if (t.tracks)
        {
            for (auto* k : sources)
                if (sounds (*k, x.start, x.end))
                    if (auto* r = add (Kind::track, k, t.trackFolder, t.channelName, t.channelFormat, seconds))
                    {
                        if (Routing::isNoOutput (*k))       r->note = T ("No suena en la mezcla: está en «Sin salida».");
                        else if (k->isMuted (true))         r->note = T ("Está en Mute: saldrá en silencio.");
                    }

            if (versions != nullptr && (! t.versionsOnlyInLongest || x.seconds == longest))
                if (const auto l = Versions::closings (e, x.seconds); ! l.empty())
                {
                    double end = x.start;
                    for (auto& c : l) end = juce::jmax (end, c.end);
                    add (Kind::versions, versions, t.trackFolder, t.channelName, t.channelFormat, end - x.start);
                }
        }
    }

    // Windows no admite rutas de mas de 259 signos, y el que escribe pone unos cuantos mas en el temporal
    int most = 0;
    for (auto& r : p.rows) most = juce::jmax (most, r.file.getFullPathName().length());
    if (most > 245)
        return fail (T ("Las rutas de los archivos son demasiado largas para Windows (") + juce::String (most) + T (" signos, y caben 245). Elige una carpeta con una ruta más corta, por ejemplo una en la raíz del disco, o acorta el nombre de la promo."));

    // --- De toda la sesion
    if (missingVersion > 1) p.warnings.add (juce::String (missingVersion) + T (" piezas no tienen nombre de versión: pónselo en su marcador."));
    if (const auto only = ListenOnly::names (e); ! only.isEmpty()) p.warnings.add (T ("Solo escucha en el Master: ") + only.joinIntoString (", ") + T (only.size() == 1 ? ". No va en la entrega." : ". No van en la entrega."));
    if (e.areAnyTracksSolo()) p.warnings.add (T ("Hay pistas en Solo: solo saldría lo que está en Solo. Quítalo antes de entregar."));
    if (t.stems && stems.isEmpty()) p.warnings.add (T ("No hay stems: ninguna pista pasa por un grupo."));
    if (t.stems && ! stems.isEmpty())
    {

        juce::StringArray loose;
        for (auto* k : sources)
            if (Routing::currentOutput (*k).type == Routing::Output::Type::master && ! k->isMuted (true))
                for (auto& x : pieces) if (sounds (*k, x.start, x.end)) { loose.add (T ("«") + k->getName() + T ("»")); break; }
        if (! loose.isEmpty()) p.warnings.add (T ("Van al Master sin pasar por un stem, y la suma no será la mezcla: ") + loose.joinIntoString (", ") + ".");
    }
    juce::StringArray quiet;
    for (auto* k : sources)
        if (k->isMuted (true) && ! Routing::isNoOutput (*k))
            for (auto& x : pieces) if (sounds (*k, x.start, x.end)) { quiet.add (T ("«") + k->getName() + T ("»")); break; }
    if (! quiet.isEmpty()) p.warnings.add (T ("En Mute, no suenan en ninguna mezcla: ") + quiet.joinIntoString (", ") + ".");
    if (versions != nullptr && Routing::currentOutput (*versions).type != Routing::Output::Type::none && ! versions->isMuted (true)
         && std::any_of (pieces.begin(), pieces.end(), [&] (auto& x) { return sounds (*versions, x.start, x.end); }))
        p.warnings.add (T ("«") + versions->getName() + T ("» no entrará en las mezclas ni en los stems, aunque ahora suene."));
    if (replace && p.folder.isDirectory() && p.folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0)
        p.warnings.add (T ("Ya hay una entrega en esa carpeta: se sustituyen los archivos que se llamen igual."));
    return p;
}

//==============================================================================
StemSum compareStems (const juce::File& mix, const juce::Array<juce::File>& stems, const std::function<bool (double)>& progress)
{
    StemSum r;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> whole (formats.createReaderFor (mix));
    std::vector<std::unique_ptr<juce::AudioFormatReader>> parts;
    for (auto& f : stems) parts.emplace_back (formats.createReaderFor (f));
    if (whole == nullptr || parts.empty()) return r;

    // Con alguno en mono, todo en mono: (L+R)/2, como lo escribe Exportar
    bool mono = whole->numChannels < 2;
    juce::int64 length = whole->lengthInSamples;
    for (auto& x : parts)
    {
        if (x == nullptr || std::abs (x->sampleRate - whole->sampleRate) > 0.5) return r;
        mono = mono || x->numChannels < 2;
        length = juce::jmax (length, x->lengthInSamples);
    }

    const int block = juce::jmax (64, juce::roundToInt (whole->sampleRate * 0.05)), chans = mono ? 1 : 2;
    juce::AudioBuffer<float> a (2, block), sum (2, block), one (2, block);
    auto read = [&] (juce::AudioFormatReader& x, juce::AudioBuffer<float>& b, juce::int64 at)
    {
        b.clear();
        x.read (&b, 0, block, at, true, true);          // mas alla del final, silencio. Uno mono llena los dos lados
        if (mono && x.numChannels > 1)
            for (int i = 0; i < block; ++i) b.setSample (0, i, 0.5f * (b.getSample (0, i) + b.getSample (1, i)));
    };

    float peak = 0.0f, worst = -1.0f;
    for (juce::int64 at = 0; at < length; at += block)
    {
        if (progress && ! progress ((double) at / (double) length)) return {};
        read (*whole, a, at);
        sum.clear();
        for (auto& x : parts) { read (*x, one, at); for (int c = 0; c < chans; ++c) sum.addFrom (c, 0, one, c, 0, block); }

        float apart = 0.0f;
        double ea = 0.0, es = 0.0;
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < block; ++i)
            {
                const float x = a.getSample (c, i), y = sum.getSample (c, i);
                apart = juce::jmax (apart, std::abs (x - y));
                ea += x * x;
                es += y * y;
            }
        peak = juce::jmax (peak, apart);
        if (apart <= 0.001f) continue;

        auto level = [&] (double e2) { return juce::jmax (-60.0f, (float) (10.0 * std::log10 (juce::jmax (1.0e-20, e2 / (block * chans))))); };
        if (const float d = level (es) - level (ea); std::abs (d) > worst) { worst = std::abs (d); r.worstDb = d; r.at = (double) at / whole->sampleRate; }
    }

    r.checked = true;
    r.residueDb = juce::Decibels::gainToDecibels (peak, -200.0f);
    return r;
}

namespace
{
struct SumJob : te::ThreadPoolJobWithProgress
{
    struct Item { juce::String piece; double start; juce::File mix; juce::Array<juce::File> stems; StemSum result; };
    SumJob() : ThreadPoolJobWithProgress (T ("Sumando los stems para compararlos con la mezcla")) {}
    ~SumJob() override                               { prepareForJobDeletion(); }
    float getCurrentTaskProgress() override          { return progress.load(); }

    JobStatus runJob() override
    {
        for (size_t i = 0; i < items.size() && ! shouldExit(); ++i)
            items[i].result = compareStems (items[i].mix, items[i].stems, [&] (double x) { progress = (float) (((double) i + x) / (double) items.size()); return ! shouldExit(); });
        return jobHasFinished;
    }

    std::vector<Item> items;
    std::atomic<float> progress { 0.0f };
};

/** La primera version de cada duracion es la que lleva stems: esa es su mezcla. */
void sumStems (te::Edit& e, const Plan& p, Result& r)
{
    SumJob job;
    for (auto& first : p.rows)
    {
        if (first.kind != Kind::stem || std::any_of (job.items.begin(), job.items.end(), [&] (auto& x) { return x.piece == first.piece; })) continue;
        SumJob::Item x { first.piece, 0.0, {}, {}, {} };
        if (auto* m = dynamic_cast<te::MarkerClip*> (te::findClipForID (e, first.marker))) x.start = m->getPosition().getStart().inSeconds();
        const double rate = Exporter::renderRate (first.format);
        for (auto& o : p.rows)
        {
            if (o.marker != first.marker) continue;
            if (o.kind == Kind::stem) x.stems.add (o.file);
            // El que menos ha cambiado: sin comprimir y con mas bits
            if (o.kind == Kind::mix && x.mix == juce::File() && o.format.type != Exporter::Type::mp3 && o.format.type != Exporter::Type::ogg && Exporter::renderRate (o.format) == rate) x.mix = o.file;
        }
        job.items.push_back (std::move (x));
    }
    if (job.items.empty()) return;
    e.engine.getUIBehaviour().runTaskWithProgressBar (job);

    auto comma = [] (double v, int n) { return juce::String (v, n).replaceCharacter ('.', ','); };
    for (auto& x : job.items)
    {
        const auto who = T ("Stems de «") + x.piece + T ("»: ");
        const auto& s = x.result;
        if (! s.checked)        r.stemSums.add (who + T ("no se han podido comparar con la mezcla (hace falta una en WAV, AIFF o FLAC, con la misma frecuencia)."));
        else if (s.same())      r.stemSums.add (who + T ("suman igual que la mezcla."));
        else
        {
            r.stemsDiffer = true;
            const auto when = SessionTc::format (e, x.start + s.at);
            r.stemSums.add (who + (std::abs (s.worstDb) >= 0.05f
                ? T ("se apartan de la mezcla ") + comma (std::abs (s.worstDb), 1) + T (" dB como máximo, en ") + when + (s.worstDb > 0.0f ? T (" (la suma sale más alta).") : T (" (la suma sale más baja)."))
                : T ("tienen el mismo nivel que la mezcla, pero no son idénticos: la resta llega a ") + comma (s.residueDb, 0) + T (" dBFS, y lo peor está en ") + when + "."));
        }
    }
}
} // namespace

Result run (te::Edit& e, const Template& t, const Plan& p, const juce::File& session)
{
    const Exporter::Busy busy;
    Result r;
    r.folder = p.folder;
    if (p.error.isNotEmpty()) { r.error = p.error; return r; }

    Exporter::Job base;
    base.folder = p.folder;
    base.replace = true;                                // los nombres ya estan decididos
    base.level = t.sessionLevel ? (Templates::hasLoudnessTarget (e) ? Exporter::Level::loudness : Exporter::Level::peak) : t.level;
    base.lufs = t.sessionLevel ? Templates::getLoudnessTarget (e) : t.lufs;
    base.truePeak = t.sessionLevel ? Templates::getTruePeakCeiling (e) : t.truePeak;
    auto* versions = Versions::track (e);
    if (versions != nullptr) base.leaveOut.add (versions->itemID);

    auto go = [&] (const Exporter::Job& j)
    {
        const auto x = Exporter::run (e, j);
        for (auto& f : x.files) r.files.push_back (f);
        r.warnings.addArray (x.warnings);
        r.error = x.error;
        r.cancelled = x.cancelled;
        return x.ok;
    };

    // Cada pieza, de un solo pase: su mezcla, sus stems y sus pistas
    juce::Array<te::EditItemID> done;
    for (auto& first : p.rows)
    {
        if (done.contains (first.marker)) continue;
        done.add (first.marker);
        std::vector<Row> own;
        std::set<double> rates;
        for (auto& x : p.rows) if (x.marker == first.marker && x.kind != Kind::versions) { own.push_back (x); rates.insert (Exporter::renderRate (x.format)); }

        for (double rate : rates)
        {
            auto j = base;
            j.what = Exporter::What::cycles;
            j.cycles = { first.marker };
            j.format.rate = rate;
            j.format.mono = std::any_of (own.begin(), own.end(), [] (auto& x) { return x.kind == Kind::mix; }) && std::all_of (own.begin(), own.end(), [] (auto& x) { return x.kind != Kind::mix || x.format.mono; });
            for (auto& x : own) if (x.track.isValid() && Exporter::renderRate (x.format) == rate) j.tracks.addIfNotAlreadyThere (x.track);
            j.place = [&own, rate] (te::AudioTrack* k)
            {
                std::vector<Exporter::Out> outs;
                for (auto& x : own)
                    if (Exporter::renderRate (x.format) == rate && x.track == (k != nullptr ? k->itemID : te::EditItemID()))
                        outs.push_back ({ x.file, x.format, x.kind == Kind::stem });
                return outs;
            };
            if (! go (j)) return r;
        }
    }

    for (auto& x : p.rows)
        if (x.kind == Kind::versions && versions != nullptr)
        {
            auto j = base;
            j.mix = false;
            j.level = Exporter::Level::none;
            j.leaveOut.clear();
            j.what = Exporter::What::range;
            const auto pieces = piecesOf (e);
            const auto own = std::find_if (pieces.begin(), pieces.end(), [&] (auto& y) { return y.marker == x.marker; });
            if (own == pieces.end()) continue;
            j.start = own->start;
            j.end = own->start + x.seconds;
            j.format = x.format;
            j.format.rate = Exporter::renderRate (x.format);
            j.tracks = { versions->itemID };
            for (auto& c : Versions::closings (e, own->seconds)) for (auto id : c.clips) j.onlyClips.add (id);
            j.place = [&x] (te::AudioTrack* k) { return k != nullptr ? std::vector<Exporter::Out> { { x.file, x.format, false } } : std::vector<Exporter::Out>(); };

            // En Mute no sale nada, y casi siempre lo esta: solo importa para lo que suena en la sesion
            const bool muted = versions->isMuted (false);
            if (muted) versions->state.setProperty (te::IDs::mute, false, nullptr);
            const bool ok = go (j);
            if (muted) versions->state.setProperty (te::IDs::mute, true, nullptr);
            if (! ok) return r;
        }

    r.warnings.removeDuplicates (false);

    // Todo lo prometido, en el disco: si falta algo, no se da por buena ni se hace el zip
    juce::StringArray missing;
    for (auto& x : p.rows)
        if (std::none_of (r.files.begin(), r.files.end(), [&] (auto& f) { return f.file == x.file; }) || ! x.file.existsAsFile()) missing.add (x.file.getRelativePathFrom (p.folder));
    if (! missing.isEmpty())
    {
        r.error = T ("La sesión ha cambiado mientras se entregaba, o una pista ya no suena en su pieza. No han salido: ") + missing.joinIntoString (", ") + T (". Míralo y vuelve a entregar.");
        return r;
    }

    sumStems (e, p, r);

    if (const auto name = tidyName (squeeze (fill (t.zipName, e, session))); name.isNotEmpty() && ! r.files.empty())
    {
        juce::Array<juce::File> files;
        for (auto& f : r.files) files.add (f.file);
        const auto zip = p.folder.getChildFile (name + ".zip");
        if (const auto z = makeZip (e.engine, zip, p.folder, files); z.wasOk()) r.zip = zip;
        else if (z.getErrorMessage() == "cancelado") { r.cancelled = true; return r; }
        else { r.error = z.getErrorMessage(); return r; }
    }
    r.ok = true;
    return r;
}

//==============================================================================
namespace
{
struct ZipJob : te::ThreadPoolJobWithProgress
{
    ZipJob (const juce::File& z, const juce::File& r, const juce::Array<juce::File>& f) : ThreadPoolJobWithProgress (T ("Haciendo el zip")), zip (z), root (r), files (f) {}
    ~ZipJob() override                              { prepareForJobDeletion(); }
    float getCurrentTaskProgress() override         { return progress.load(); }

    JobStatus runJob() override
    {
        const auto partial = zip.getSiblingFile (zip.getFileName() + ".parcial");
        partial.deleteFile();
        result = make (partial);
        if (result.wasOk() && ! partial.moveFileTo (zip)) result = juce::Result::fail (T ("No se puede escribir ") + zip.getFullPathName());
        if (result.failed()) partial.deleteFile();
        finished = true;
        return jobHasFinished;
    }

    juce::Result make (const juce::File& partial)
    {
        juce::int64 total = 0;
        for (auto& f : files) total += f.getSize();
        // El que se escribe no llega a 4 GB por archivo ni en total: mejor decirlo que dejar uno que no se abre
        if (total > 4000000000LL) return juce::Result::fail (T ("La entrega pasa de 4 GB: no cabe en un zip. Los archivos están en su carpeta."));
        {
            juce::ZipFile::Builder b;
            for (auto& f : files) b.addFile (f, f.hasFileExtension ("mp3;flac;ogg") ? 0 : 1, f.getRelativePathFrom (root).replaceCharacter ('\\', '/'));
            juce::FileOutputStream out (partial);
            double done = 0.0;
            if (! out.openedOk() || ! b.writeToStream (out, &done)) return juce::Result::fail (T ("No se puede escribir el zip. Comprueba que hay sitio en el disco: ") + zip.getFullPathName());
            out.flush();
            if (out.getStatus().failed()) return juce::Result::fail (T ("No se puede escribir el zip. Comprueba que hay sitio en el disco: ") + zip.getFullPathName());
        }
        progress = 0.5f;
        if (shouldExit()) return juce::Result::fail ("cancelado");

        // Se vuelve a leer: cada archivo, con su nombre, su tamano y su contenido
        const auto bad = juce::Result::fail (T ("El zip no ha salido bien. Los archivos están en su carpeta: comprímelos tú."));
        const auto items = ZipIn::read (partial);
        if ((int) items.size() != files.size()) return bad;
        for (int i = 0; i < files.size(); ++i)
        {
            if (shouldExit()) return juce::Result::fail ("cancelado");
            const auto& f = files.getReference (i);
            const auto name = f.getRelativePathFrom (root).replaceCharacter ('\\', '/');
            const auto it = std::find_if (items.begin(), items.end(), [&] (auto& x) { return x.original == name; });
            if (it == items.end() || it->size != f.getSize()) return bad;
            juce::TemporaryFile check (".tmp");
            if (ZipIn::extract (partial, *it, check.getFile(), [this] (juce::int64) { return ! shouldExit(); }).failed() || ! check.getFile().hasIdenticalContentTo (f)) return shouldExit() ? juce::Result::fail ("cancelado") : bad;
            progress = 0.5f + 0.5f * (float) (i + 1) / (float) files.size();
        }
        return juce::Result::ok();
    }

    const juce::File zip, root;
    const juce::Array<juce::File> files;
    juce::Result result { juce::Result::fail ("cancelado") };
    std::atomic<float> progress { 0.0f };
    bool finished = false;
};
} // namespace

juce::Result makeZip (te::Engine& engine, const juce::File& zip, const juce::File& root, const juce::Array<juce::File>& files)
{
    ZipJob j (zip, root, files);
    engine.getUIBehaviour().runTaskWithProgressBar (j);
    return j.finished ? j.result : juce::Result::fail ("cancelado");
}

juce::String mailText (const Template& t, te::Edit& e, const juce::File& session, const Result& r, const juce::String& link)
{
    juce::StringArray names;
    for (auto& f : r.files) names.add (f.file.getRelativePathFrom (r.folder).replaceCharacter ('\\', '/'));
    return fill (t.mailText, e, session).replace ("{enlace}", link.trim().isEmpty() ? T ("(pega aquí el enlace)") : link.trim(), true).replace ("{archivos}", names.joinIntoString ("\n"), true);
}

juce::URL mail (const Template& t, te::Edit& e, const juce::File& session, const Result& r, const juce::String& link)
{
    auto code = [] (const juce::String& s) { return juce::URL::addEscapeChars (s.replace ("\r\n", "\n").replace ("\n", "\r\n"), false).replace ("+", "%20"); };
    return juce::URL::createWithoutParsing ("mailto:?subject=" + code (squeeze (fill (t.mailSubject, e, session))) + "&body=" + code (mailText (t, e, session, r, link)));
}
} // namespace txs::Delivery
