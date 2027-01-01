#include "Intake.h"
#include "SessionTimecode.h"
#include "VideoFile.h"
#include "ZipIn.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Intake
{

namespace
{
constexpr int most = 5000;                  // una carpeta con mas no es la de un trabajo

/** Lo que dejan los sistemas y los programas al lado, que no es material. */
bool isJunk (const juce::String& path)
{
    for (auto& part : juce::StringArray::fromTokens (path.replaceCharacter ('\\', '/'), "/", {}))
        if (part.startsWith (".") || part == "__MACOSX" || part.equalsIgnoreCase ("Thumbs.db") || part.equalsIgnoreCase ("desktop.ini"))
            return true;

    return false;
}

void sortInto (Contents& c, const juce::String& path)
{
    if (isJunk (path)) return;
    const auto x = path.fromLastOccurrenceOf (".", true, false).toLowerCase();

    if (x == ".aaf") c.aafs.add (path);
    else if (juce::StringArray ({ ".mov", ".mp4", ".m4v", ".mxf", ".avi", ".mkv", ".mpg", ".mpeg", ".mts", ".wmv", ".webm" }).contains (x)) c.videos.add (path);
    else if (juce::StringArray ({ ".wav", ".wave", ".bwf", ".aif", ".aiff", ".aifc", ".flac", ".ogg", ".mp3" }).contains (x)) c.audios.add (path);
    else if (juce::StringArray ({ ".pdf", ".doc", ".docx", ".odt", ".rtf", ".txt", ".pages" }).contains (x)) c.documents.add (path);
    else if (! path.endsWithChar ('/') && ! path.endsWithChar ('\\')) c.others.add (path);
}

/** Las palabras de un nombre de archivo: sin tildes, los numeros aparte y sin las que no distinguen una pieza de otra. */
juce::StringArray words (const juce::String& name)
{
    static const juce::StringArray empty ({ "aaf", "video", "vid", "ref", "referencia", "reference", "audio", "final", "def", "definitivo", "master", "copia", "copy",
                                            "offline", "online", "export", "mezcla", "mix", "mov", "mp4", "mxf", "h264", "prores", "hd", "uhd", "fps", "para", "de", "la", "el", "v" });
    auto s = name.contains (".") ? name.upToLastOccurrenceOf (".", false, false) : name;
    s = s.toLowerCase();
    const auto from = juce::String::fromUTF8 ("áàäâéèëêíìïîóòöôúùüûñç"), to = juce::String ("aaaaeeeeiiiioooouuuunc");
    s = s.replaceCharacters (from, to).replace ("h264", " ").replace ("h.264", " ");

    juce::StringArray out;
    juce::String now;
    auto flush = [&]
    {
        if (now.isNotEmpty() && juce::CharacterFunctions::isDigit (now[0]))
        {
            now = now.trimCharactersAtStart ("0");
            if (now.isEmpty()) now = "0";
        }
        if (now.isNotEmpty() && ! empty.contains (now)) out.add (now);
        now = {};
    };

    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        const bool digit = juce::CharacterFunctions::isDigit (c);
        if (! digit && ! juce::CharacterFunctions::isLetter (c)) { flush(); continue; }
        if (now.isNotEmpty() && juce::CharacterFunctions::isDigit (now.getLastCharacter()) != digit) flush();
        now << juce::String::charToString (c);
    }

    flush();
    return out;
}

juce::String count (int n, const char* one, const char* many)       { return juce::String (n) + " " + T (n == 1 ? one : many); }
} // namespace

juce::String Contents::describe() const
{
    juce::StringArray s;
    if (! aafs.isEmpty())      s.add (count (aafs.size(), "AAF", "AAF"));
    if (! videos.isEmpty())    s.add (count (videos.size(), "vídeo", "vídeos"));
    if (! audios.isEmpty())    s.add (count (audios.size(), "audio", "audios"));
    if (! documents.isEmpty()) s.add (count (documents.size(), "documento", "documentos"));

    if (s.size() < 2) return s.joinIntoString ({});
    const auto last = s[s.size() - 1];
    s.remove (s.size() - 1);
    return s.joinIntoString (", ") + " y " + last;
}

juce::Result look (const juce::File& f, Contents& c)
{
    c = {};
    c.source = f;
    c.name = f.isDirectory() ? f.getFileName() : f.getFileNameWithoutExtension();
    if (c.name.length() > 60) c.name = c.name.substring (0, 61).upToLastOccurrenceOf (" ", false, false).substring (0, 60).trimCharactersAtEnd (" -_.,");      // el de la sesion: que quepa en la ruta

    if (f.isDirectory())
    {
        int n = 0;
        for (const auto& i : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
        {
            if (++n > most) return juce::Result::fail (T ("Esa carpeta tiene demasiados archivos. Elige la de un solo trabajo."));
            sortInto (c, i.getFile().getRelativePathFrom (f));
        }
    }
    else if (f.hasFileExtension ("zip") && f.existsAsFile())
    {
        c.zip = true;
        const auto items = ZipIn::read (f);
        if (items.empty()) return juce::Result::fail (T ("No se puede abrir ") + f.getFileName() + T (": está vacío o dañado."));
        for (auto& i : items) if (! i.folder) sortInto (c, i.path);
    }
    else
        return juce::Result::fail (T ("Elige una carpeta o un zip."));

    for (auto* s : { &c.aafs, &c.videos, &c.audios, &c.documents }) s->sortNatural();

    if (c.empty())
        return juce::Result::fail (f.getFileName() + T (" no tiene ningún AAF, vídeo ni audio."));

    return juce::Result::ok();
}

juce::Result unpack (const Contents& c, const juce::File& to, const std::function<bool (double)>& progress, juce::StringArray* failed)
{
    const bool isNew = ! to.exists();
    auto fail = [&] (const juce::String& why)
    {
        if (isNew) to.deleteRecursively();
        return juce::Result::fail (why);
    };

    const auto items = ZipIn::read (c.source);
    int out = 0, wanted = 0;
    juce::String why;
    juce::int64 total = 0, done = 0;
    for (auto& i : items) if (! i.folder && ! isJunk (i.path)) total += i.size;

    if (auto r = to.createDirectory(); r.failed())
        return r;

    if (const auto space = to.getBytesFreeOnVolume(); space > 0 && space < total + 200 * 1024 * 1024)
        return fail (T ("No hay sitio en el disco para sacar ") + c.source.getFileName() + ".");

    for (auto& i : items)
    {
        if (i.folder || i.path.isEmpty() || isJunk (i.path)) continue;
        bool go = true;
        ++wanted;
        const auto r = ZipIn::extract (c.source, i, to.getChildFile (i.path), [&] (juce::int64 n) { return go = progress ((double) (done + n) / (double) juce::jmax ((juce::int64) 1, total)); });
        if (! go) return fail (T ("Cancelado."));
        done += i.size;
        if (r.wasOk()) { ++out; continue; }

        // Uno que no sale no para a los demas: se dice cual y por que
        why = i.path + ": " + r.getErrorMessage() + ".";
        if (failed != nullptr) failed->add (why);
    }

    if (wanted > 0 && out == 0) return fail (T ("No se ha podido sacar nada del zip. ") + why);
    return juce::Result::ok();
}

const juce::Colour spareColour (0xffe08a2c);

namespace
{
juce::Array<juce::File> collect (te::Edit& e, const juce::Array<juce::File>& files, Aaf::Document& d, bool spare)
{
    juce::Array<juce::File> unreadable;
    d.name = T ("Audios");
    d.loose = true;
    d.rate = SessionTc::rate (e);
    d.startTc = SessionTc::startText (e);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (auto& f : files)
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples == 0) { unreadable.add (f); continue; }

        Aaf::Source s;
        s.name = f.getFileName();
        s.original = f.getFullPathName();
        s.file = f;
        s.channels = (int) r->numChannels;
        s.sampleRate = r->sampleRate;

        Aaf::Clip c;
        c.name = f.getFileNameWithoutExtension();
        c.length = (double) r->lengthInSamples / r->sampleRate;
        c.audio = { { (int) d.sources.size(), 0 } };

        if (const auto origin = spare ? std::nullopt : SessionTc::fileOriginSeconds (f))
            if (const double at = *origin - SessionTc::startSeconds (e); *origin > 0.0 && at >= 0.0 && at < 3600.0)
                c.start = at;

        Aaf::Track t;
        t.name = spare ? f.getFileNameWithoutExtension() : f.getParentDirectory().getFileName();
        t.number = (int) d.tracks.size() + 1;
        t.muted = spare;
        if (spare) t.colour = spareColour;
        t.clips = { c };
        d.sources.push_back (std::move (s));
        d.tracks.push_back (std::move (t));
    }

    return unreadable;
}
} // namespace

juce::Array<juce::File> fromLoose (te::Edit& e, const juce::Array<juce::File>& files, Aaf::Document& d)     { return collect (e, files, d, false); }

juce::Array<juce::File> asSpare (te::Edit& e, const juce::Array<juce::File>& files, Aaf::Document& d)
{
    auto r = collect (e, files, d, true);
    d.name = T ("Audios sin usar");
    return r;
}

juce::Array<juce::File> unused (const Aaf::Document& d, const juce::Array<juce::File>& files, const juce::File& root)
{
    auto uses = [&root] (const Aaf::Source& s, const juce::File& f)
    {
        return s.file == f || (root != juce::File() && s.file.existsAsFile() && ! s.file.isAChildOf (root) && s.file.getFileName().equalsIgnoreCase (f.getFileName())
                               && s.file.hasIdenticalContentTo (f));
    };

    juce::Array<juce::File> r;

    for (auto& f : files)
        if (std::none_of (d.sources.begin(), d.sources.end(), [&] (auto& s) { return uses (s, f); })) r.add (f);

    return r;
}

//==============================================================================
double likeness (const juce::String& a, const juce::String& b)
{
    if (a.upToLastOccurrenceOf (".", false, false).equalsIgnoreCase (b.upToLastOccurrenceOf (".", false, false))) return 1.0;
    auto x = words (a), y = words (b);
    if (x.isEmpty() || y.isEmpty()) return 0.0;
    const int all = x.size() + y.size();
    int same = 0;

    for (auto& w : x)
        if (const int i = y.indexOf (w); i >= 0) { ++same; y.remove (i); }

    return 2.0 * same / all;
}

std::vector<Match> match (const std::vector<Piece>& aafs, const std::vector<Piece>& videos)
{
    // El audio de un AAF puede acabar algo antes que la imagen: por eso la duracion es un parecido, no una igualdad
    auto lasts = [] (const Piece& a, const Piece& v)
    {
        if (a.seconds <= 0.0 || v.seconds <= 0.0) return 0.0;
        const double d = std::abs (a.seconds - v.seconds), longest = juce::jmax (a.seconds, v.seconds);
        return d <= 0.5 ? 1.0 : d <= juce::jmax (2.0, longest * 0.02) ? 0.8 : d <= longest * 0.1 ? 0.4 : 0.0;
    };
    auto says = [] (const Piece& a, const Piece& v) { return a.video.isNotEmpty() && a.video.equalsIgnoreCase (v.name); };
    auto score = [&] (size_t a, size_t v) { return (says (aafs[a], videos[v]) ? 10.0 : 0.0) + 2.0 * likeness (aafs[a].name, videos[v].name) + lasts (aafs[a], videos[v]); };

    std::vector<Match> r (aafs.size());
    std::vector<bool> taken (videos.size(), false);

    for (size_t round = 0; round < juce::jmin (aafs.size(), videos.size()); ++round)
    {
        int a = -1, v = -1;
        double best = -1.0;

        for (size_t i = 0; i < aafs.size(); ++i)
            for (size_t k = 0; k < videos.size(); ++k)
                if (r[i].video < 0 && ! taken[k] && score (i, k) > best + 1.0e-9) { best = score (i, k); a = (int) i; v = (int) k; }

        taken[(size_t) v] = true;
        r[(size_t) a].video = v;
    }

    for (size_t i = 0; i < aafs.size(); ++i)
    {
        auto& m = r[i];
        if (m.video < 0) continue;
        const auto k = (size_t) m.video;
        if (says (aafs[i], videos[k])) continue;

        const double name = likeness (aafs[i].name, videos[k].name), time = lasts (aafs[i], videos[k]), mine = score (i, k);
        bool rival = false;
        for (size_t o = 0; o < videos.size(); ++o) rival = rival || (o != k && score (i, o) > mine - 0.25);
        for (size_t o = 0; o < aafs.size(); ++o)   rival = rival || (o != i && score (o, k) > mine - 0.25);

        if (name < 0.3 && time < 0.8)   m.doubt = T ("no coinciden ni el nombre ni la duración");
        else if (rival)                 m.doubt = T ("hay otro que se le parece igual");
        else if (time < 0.4)            m.doubt = T ("el nombre coincide, pero la duración no");
        else if (name < 0.3)            m.doubt = T ("la duración coincide, pero el nombre no");
    }

    return r;
}

} // namespace txs::Intake
