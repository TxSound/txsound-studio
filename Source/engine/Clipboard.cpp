#include "Clipboard.h"
#include "ClipFormat.h"
#include "ClipGain.h"
#include "Folders.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Clipboard
{
namespace
{
struct Audio
{
    juce::ValueTree state;
    te::EditItemID track;
    int row = 0;                    // cuantas pistas por debajo de la primera
    double start = 0.0, length = 0.0;
    std::vector<Automation::Copied> curves;
};

struct Picture { juce::ValueTree state; double start = 0.0; };

struct Content
{
    std::vector<Audio> audio;
    std::vector<Picture> video;
    double length = 0.0;
    juce::File session;             // de donde sale
};

Content& content()                  { static Content c; return c; }

juce::File sessionOf (const te::Edit& e)    { return e.editFileRetriever ? e.editFileRetriever() : juce::File(); }

/** Las pistas que pueden tener clips, en el orden de la pantalla. */
juce::Array<te::AudioTrack*> rowsOf (te::Edit& e, bool visibleOnly)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : visibleOnly ? Folders::visibleTracks (e) : te::getAudioTracks (e))
        if (Routing::isSourceTrack (*t))
            r.add (t);

    return r;
}

/** Todos los archivos que nombra un clip: el que suena, sus tomas, el estereo si esta en mono y el de antes de reparar. */
juce::Result eachFile (juce::ValueTree v, const std::function<juce::Result (juce::String& path)>& change)
{
    static const juce::Identifier ids[] { te::IDs::source, "txStereoSource", "file", "original" };

    for (auto& id : ids)
        if (auto path = v[id].toString(); path.isNotEmpty())
        {
            if (auto r = change (path); r.failed())
                return r;

            v.setProperty (id, path, nullptr);
        }

    for (auto child : v)
        if (auto r = eachFile (child, change); r.failed())
            return r;

    return juce::Result::ok();
}

/** El archivo, en la carpeta Audio de esta sesion: si viene de otra, se copia. */
juce::Result bring (te::Edit& e, juce::File& f)
{
    const auto folder = ClipFormat::audioFolderOf (e);

    if (! f.existsAsFile() || f.isAChildOf (folder))
        return juce::Result::ok();

    auto dest = folder.getChildFile (f.getFileName());

    if (dest.existsAsFile() && ! dest.hasIdenticalContentTo (f))
        dest = folder.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension(), false);

    if (! dest.existsAsFile() && ! f.copyFileTo (dest))
        return juce::Result::fail (T ("No se puede copiar ") + f.getFileName() + T (" en ") + folder.getFullPathName());

    f = dest;
    return juce::Result::ok();
}
} // namespace

Keeper::Keeper() : kept (std::make_shared<Content> (content())) {}
Keeper::~Keeper()                   { content() = *std::static_pointer_cast<Content> (kept); }

bool isEmpty()                      { return content().audio.empty() && content().video.empty(); }
bool hasAudio()                     { return ! content().audio.empty(); }
void clear()                        { content() = {}; }

bool copy (te::Edit& e, const ClipOps::Clips& clips, const juce::Array<Video::Clip>& videos, std::optional<Span> span)
{
    Content c;
    c.session = sessionOf (e);
    double first = std::numeric_limits<double>::max(), last = 0.0;

    e.flushState();             // lo que los plugins del clip tengan sin escribir

    for (auto clip : clips)
    {
        auto track = dynamic_cast<te::AudioTrack*> (clip->getTrack());

        if (track == nullptr)
            continue;

        const auto pos = clip->getPosition();
        double a = pos.getStart().inSeconds(), b = pos.getEnd().inSeconds();
        const double from = span ? juce::jmax (a, span->start) : a, to = span ? juce::jmin (b, span->end) : b;

        if (to <= from + 1.0e-6)
            continue;

        Audio item { clip->state.createCopy(), track->itemID, 0, from, to - from, {} };
        item.state.setProperty (te::IDs::start, from, nullptr);
        item.state.setProperty (te::IDs::length, to - from, nullptr);
        item.state.setProperty (te::IDs::offset, pos.getOffset().inSeconds() + from - a, nullptr);

        // Por donde se corta no hay fundido, igual que al dividir
        if (from > a + 1.0e-6) item.state.removeProperty (te::IDs::fadeIn, nullptr);
        if (to < b - 1.0e-6)   item.state.removeProperty (te::IDs::fadeOut, nullptr);

        eachFile (item.state, [&e] (juce::String& path)
        {
            if (const auto f = te::SourceFileReference::findFileFromString (e, path); f != juce::File())
                path = f.getFullPathName();

            return juce::Result::ok();
        });

        if (Automation::followsClips (e))
            item.curves = Automation::copy (*track, from, to);

        first = juce::jmin (first, from);
        last = juce::jmax (last, to);
        c.audio.push_back (std::move (item));
    }

    for (auto v : videos)
    {
        if (! v.isValid())
            continue;

        auto s = v.state.createCopy();
        s.setProperty ("file", Video::fileOf (e, v).getFullPathName(), nullptr);
        double from = v.start(), to = v.end();

        if (span)
        {
            from = juce::jmax (from, Video::toFrame (e, span->start));
            to = juce::jmin (to, Video::toFrame (e, span->end));

            if (to <= from + 1.0e-6)
                continue;

            Video::cropCopy (s, from - v.start(), to - from);
        }

        c.video.push_back ({ s, from });
        first = juce::jmin (first, from);
        last = juce::jmax (last, to);
    }

    if (c.audio.empty() && c.video.empty())
        return false;

    if (span)
    {
        first = span->start;
        last = span->end;
    }

    // De que pista es cada uno, contando desde la primera
    auto rows = rowsOf (e, true);
    auto rowOf = [&] (const Audio& i) { for (auto t : rows) if (t->itemID == i.track) return rows.indexOf (t); return -1; };

    if (std::any_of (c.audio.begin(), c.audio.end(), [&] (auto& i) { return rowOf (i) < 0; }))
        rows = rowsOf (e, false);

    int top = std::numeric_limits<int>::max();
    for (auto& i : c.audio) top = juce::jmin (top, i.row = rowOf (i));
    for (auto& i : c.audio) { i.row -= top; i.start -= first; }
    for (auto& i : c.video) i.start -= first;

    c.length = last - first;
    content() = std::move (c);
    return true;
}

juce::Result paste (te::Edit& e, te::AudioTrack* selected, double time, Pasted& made)
{
    const auto& c = content();
    time = juce::jmax (0.0, time);

    if (isEmpty())
        return juce::Result::fail (T ("No hay nada copiado"));

    // A que pista va cada uno
    std::vector<te::AudioTrack*> targets;

    if (! c.audio.empty())
    {
        auto original = [&] (const Audio& i) { return dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, i.track)); };
        const bool own = c.session == sessionOf (e)
                          && std::all_of (c.audio.begin(), c.audio.end(), [&] (auto& i) { return original (i) != nullptr; })
                          && (selected == nullptr || std::any_of (c.audio.begin(), c.audio.end(), [&] (auto& i) { return i.track == selected->itemID; }));
        const auto rows = rowsOf (e, true);
        const int at = selected != nullptr ? rows.indexOf (selected) : -1;

        if (! own && at < 0)
            return juce::Result::fail (T ("Elige antes una pista de audio"));

        int needed = 0;

        for (auto& i : c.audio)
        {
            needed = juce::jmax (needed, i.row + 1);
            targets.push_back (own ? original (i) : rows[at + i.row]);
        }

        if (std::find (targets.begin(), targets.end(), nullptr) != targets.end())
            return juce::Result::fail (T ("Hacen falta ") + juce::String (needed) + T (" pistas de audio desde la elegida"));
    }

    // Los archivos, antes de tocar nada
    const bool relative = sessionOf (e).existsAsFile();
    std::vector<juce::ValueTree> states;

    for (auto& i : c.audio)
    {
        states.push_back (i.state.createCopy());

        auto r = eachFile (states.back(), [&] (juce::String& path)
        {
            if (! juce::File::isAbsolutePath (path))
                return juce::Result::ok();

            juce::File f (path);

            if (c.session != sessionOf (e))
                if (auto copied = bring (e, f); copied.failed())
                    return copied;

            path = te::SourceFileReference::findPathFromFile (e, f, relative);
            return juce::Result::ok();
        });

        if (r.failed())
            return r;
    }

    // Lo que hay debajo se va
    for (size_t n = 0; n < c.audio.size(); ++n)
        te::deleteRegion (*targets[n], { te::TimePosition::fromSeconds (time + c.audio[n].start),
                                         te::TimePosition::fromSeconds (time + c.audio[n].start + c.audio[n].length) });

    for (size_t n = 0; n < c.audio.size(); ++n)
    {
        const auto& i = c.audio[n];
        auto& s = states[n];
        e.createNewItemID().writeID (s, nullptr);
        s.setProperty (te::IDs::start, time + i.start, nullptr);

        auto clip = te::insertClipWithState (*targets[n], s);

        if (clip == nullptr)
            continue;

        if (auto r = ClipFormat::fitTo (*clip, *targets[n]); r.failed())
        {
            made = {};
            e.getUndoManager().undoCurrentTransactionOnly();
            return r;
        }

        made.audio.add (clip);

        if (Automation::followsClips (e))
            Automation::paste (*targets[n], i.curves, time + i.start, i.length, targets[n]->itemID == i.track && c.session == sessionOf (e));
    }

    ClipGain::makeUnique (e);

    for (auto& i : c.video)
        made.video.add (Video::insertCopy (e, i.state, Video::toFrame (e, time + i.start)));

    made.end = time + c.length;
    return juce::Result::ok();
}

} // namespace txs::Clipboard
