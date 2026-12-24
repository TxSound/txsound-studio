#include "MediaIndex.h"

#include <unordered_map>

namespace txs
{

juce::String MediaIndex::plain (const juce::String& s)
{
    return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúàèìòùâêîôûäëïöüñç_-.\\"), "aeiouaeiouaeiouaeiounc    ");
}

bool MediaIndex::isAudio (const juce::File& f)      { return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;bwf"); }

MediaIndex::MediaIndex (juce::File f) : Thread ("TxSound medios"), store (std::move (f))
{
    load();
    start();
}

MediaIndex::~MediaIndex()                           { stopThread (10000); }

void MediaIndex::addFolder (const juce::File& f)
{
    if (! f.isDirectory())
        return;

    // Una de dentro de otra que ya esta no hace falta; y al reves, la nueva sustituye a las que contiene
    for (auto& p : folders)
        if (f == juce::File (p) || f.isAChildOf (juce::File (p)))
            return;

    for (int i = folders.size(); --i >= 0;)
        if (juce::File (folders[i]).isAChildOf (f)) folders.remove (i);

    folders.add (f.getFullPathName());
    folders.sort (true);
    start();
}

void MediaIndex::removeFolder (const juce::String& path)
{
    if (! folders.contains (path))
        return;

    folders.removeString (path);
    start();
}

void MediaIndex::refresh()                          { start(); }

void MediaIndex::start()
{
    stopThread (10000);
    toScan = folders;
    seen = 0;
    startThread (juce::Thread::Priority::low);
    sendChangeMessage();
}

void MediaIndex::run()
{
    const auto before = std::atomic_load (&items);
    std::unordered_map<std::string, const Item*> known;
    known.reserve (before->size());
    for (auto& i : *before) known.emplace (i.path.toStdString(), &i);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto fresh = std::make_shared<List>();
    fresh->reserve (before->size());

    for (auto& folder : toScan)
    {
        const juce::File root (folder);

        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles | juce::File::ignoreHiddenFiles))
        {
            if (threadShouldExit())
                return;                         // se queda el indice que habia

            const auto f = entry.getFile();

            if (! isAudio (f) || f.getFileName().startsWith ("._"))
                continue;

            ++seen;
            const auto path = f.getFullPathName();
            const auto size = entry.getFileSize(), modified = entry.getModificationTime().toMilliseconds();

            if (auto old = known.find (path.toStdString()); old != known.end() && old->second->size == size && old->second->modified == modified)
            {
                fresh->push_back (*old->second);
                auto& i = fresh->back();
                i.folder = root.getFileName() + "/" + f.getParentDirectory().getRelativePathFrom (root).replaceCharacter ('\\', '/');
            }
            else
            {
                Item i;
                i.path = path;
                i.name = f.getFileNameWithoutExtension();
                i.folder = root.getFileName() + "/" + f.getParentDirectory().getRelativePathFrom (root).replaceCharacter ('\\', '/');
                i.size = size;
                i.modified = modified;

                if (std::unique_ptr<juce::AudioFormatReader> r { formats.createReaderFor (f) }; r != nullptr && r->sampleRate > 0.0)
                {
                    i.seconds = (double) r->lengthInSamples / r->sampleRate;
                    i.rate = r->sampleRate;
                    i.channels = (int) r->numChannels;
                }

                if (i.seconds <= 0.0)
                    continue;                   // no es audio, o esta roto

                fresh->push_back (std::move (i));
            }

            auto& i = fresh->back();
            i.folder = i.folder.endsWith ("/.") ? i.folder.dropLastCharacters (2) : i.folder;
            i.words = plain (i.name + " | " + i.folder);

            // Con muchos, van saliendo
            if (seen % 2000 == 0 && before->empty())
            {
                std::atomic_store (&items, std::shared_ptr<const List> (std::make_shared<List> (*fresh)));
                sendChangeMessage();
            }
        }
    }

    std::sort (fresh->begin(), fresh->end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
    std::atomic_store (&items, std::shared_ptr<const List> (fresh));
    save (*fresh);
    sendChangeMessage();
}

std::vector<MediaIndex::Item> MediaIndex::find (const juce::String& text, const juce::String& folder, int limit) const
{
    const auto all = std::atomic_load (&items);
    auto words = juce::StringArray::fromTokens (plain (text), " ", {});
    words.removeEmptyStrings();
    const auto root = folder.isEmpty() ? juce::String() : juce::File (folder).getFullPathName() + juce::File::getSeparatorString();
    std::vector<Item> inName, inFolder;

    for (auto& i : *all)
    {
        if (root.isNotEmpty() && ! i.path.startsWithIgnoreCase (root))
            continue;

        bool ok = true, name = true;
        for (auto& w : words)
        {
            const int at = i.words.indexOf (w);
            ok = ok && at >= 0;
            name = name && at >= 0 && at < i.words.indexOfChar ('|');
        }

        if (! ok)
            continue;

        auto& to = name ? inName : inFolder;
        if ((int) to.size() < limit) to.push_back (i);
    }

    for (auto& i : inFolder)
        if ((int) inName.size() < limit) inName.push_back (std::move (i));

    return inName;
}

//==============================================================================
void MediaIndex::load()
{
    juce::FileInputStream s (store);

    if (! s.openedOk() || s.readString() != "TxSound medios 1")
        return;

    for (int n = s.readInt(); --n >= 0 && ! s.isExhausted();) folders.add (s.readString());
    auto list = std::make_shared<List>();

    for (int n = s.readInt(); --n >= 0 && ! s.isExhausted();)
    {
        Item i;
        i.path = s.readString();
        i.name = juce::File (i.path).getFileNameWithoutExtension();
        i.folder = s.readString();
        i.seconds = s.readDouble();
        i.rate = s.readDouble();
        i.channels = s.readInt();
        i.size = s.readInt64();
        i.modified = s.readInt64();
        i.words = plain (i.name + " | " + i.folder);
        list->push_back (std::move (i));
    }

    std::atomic_store (&items, std::shared_ptr<const List> (list));
}

void MediaIndex::save (const List& list) const
{
    store.getParentDirectory().createDirectory();
    juce::TemporaryFile temp (store);

    {
        juce::FileOutputStream s (temp.getFile());
        if (! s.openedOk()) return;
        s.writeString ("TxSound medios 1");
        s.writeInt (toScan.size());
        for (auto& f : toScan) s.writeString (f);
        s.writeInt ((int) list.size());

        for (auto& i : list)
        {
            s.writeString (i.path);
            s.writeString (i.folder);
            s.writeDouble (i.seconds);
            s.writeDouble (i.rate);
            s.writeInt (i.channels);
            s.writeInt64 (i.size);
            s.writeInt64 (i.modified);
        }
    }

    temp.overwriteTargetFileWithTemporary();
}

//==============================================================================
static const juce::String mediaPrefix ("txmedia:");

juce::var MediaPiece::toDrag() const
{
    auto* o = new juce::DynamicObject();
    juce::var v (o);
    o->setProperty ("file", file.getFullPathName());
    o->setProperty ("in", in);
    o->setProperty ("out", out);
    o->setProperty ("fadeIn", fadeIn);
    o->setProperty ("fadeOut", fadeOut);
    return mediaPrefix + juce::JSON::toString (v, true);
}

bool MediaPiece::isDrag (const juce::var& v)        { return v.isString() && v.toString().startsWith (mediaPrefix); }

std::optional<MediaPiece> MediaPiece::from (const juce::var& v)
{
    if (! isDrag (v))
        return {};

    const auto o = juce::JSON::parse (v.toString().substring (mediaPrefix.length()));
    MediaPiece p { juce::File (o["file"].toString()), o["in"], o["out"], o["fadeIn"], o["fadeOut"] };
    return p.file.existsAsFile() && p.length() > 0.0 ? std::optional (p) : std::nullopt;
}

} // namespace txs
