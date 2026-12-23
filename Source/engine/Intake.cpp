#include "Intake.h"
#include "SessionTimecode.h"
#include "VideoFile.h"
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
    else if (juce::StringArray ({ ".pdf", ".doc", ".docx", ".txt", ".rtf" }).contains (x)) c.documents.add (path);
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
        juce::ZipFile z (f);
        if (z.getNumEntries() == 0) return juce::Result::fail (T ("No se puede abrir ") + f.getFileName() + T (": está vacío o dañado."));
        for (int i = 0; i < z.getNumEntries(); ++i) sortInto (c, z.getEntry (i)->filename);
    }
    else
        return juce::Result::fail (T ("Elige una carpeta o un zip."));

    for (auto* s : { &c.aafs, &c.videos, &c.audios, &c.documents }) s->sortNatural();

    if (c.empty())
        return juce::Result::fail (f.getFileName() + T (" no tiene ningún AAF, vídeo ni audio."));

    return juce::Result::ok();
}

juce::Result unpack (const Contents& c, const juce::File& to, const std::function<bool (double)>& progress)
{
    const bool isNew = ! to.exists();
    auto fail = [&] (const juce::String& why)
    {
        if (isNew) to.deleteRecursively();
        return juce::Result::fail (why);
    };

    juce::ZipFile z (c.source);
    juce::int64 total = 0, done = 0;
    for (int i = 0; i < z.getNumEntries(); ++i) total += z.getEntry (i)->uncompressedSize;

    if (auto r = to.createDirectory(); r.failed())
        return r;

    if (const auto space = to.getBytesFreeOnVolume(); space > 0 && space < total + 200 * 1024 * 1024)
        return fail (T ("No hay sitio en el disco para sacar ") + c.source.getFileName() + ".");

    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        if (! progress ((double) done / (double) juce::jmax ((juce::int64) 1, total)))
            return fail (T ("Cancelado."));

        const auto* entry = z.getEntry (i);
        if (isJunk (entry->filename)) continue;

        // uncompressEntry no deja salir de la carpeta
        if (const auto r = z.uncompressEntry (i, to, false); r.failed())
            return fail (T ("No se ha podido sacar ") + entry->filename + T (" del zip. Puede estar dañado o tener contraseña."));

        done += entry->uncompressedSize;
    }

    return juce::Result::ok();
}

void fromLoose (te::Edit& e, const juce::Array<juce::File>& files, Aaf::Document& d)
{
    d.name = T ("Audios");
    d.rate = SessionTc::rate (e);
    d.startTc = SessionTc::startText (e);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (auto& f : files)
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples == 0) continue;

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

        if (const auto origin = SessionTc::fileOriginSeconds (f))
            if (const double at = *origin - SessionTc::startSeconds (e); *origin > 0.0 && at >= 0.0 && at < 3600.0)
                c.start = at;

        Aaf::Track t;
        t.name = f.getParentDirectory().getFileName();
        t.number = (int) d.tracks.size() + 1;
        t.clips = { c };
        d.sources.push_back (std::move (s));
        d.tracks.push_back (std::move (t));
    }
}

juce::Array<juce::File> unused (const Aaf::Document& d, const juce::Array<juce::File>& files)
{
    juce::Array<juce::File> r;

    for (auto& f : files)
        if (std::none_of (d.sources.begin(), d.sources.end(), [&f] (auto& s) { return s.file == f; })) r.add (f);

    return r;
}

} // namespace txs::Intake
