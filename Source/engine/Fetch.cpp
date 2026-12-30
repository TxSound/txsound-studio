#include "Fetch.h"
#include "Identify.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Fetch
{
juce::Array<juce::File> audiosIn (const juce::File& folder, int most)
{
    juce::Array<juce::File> r;
    for (const auto& x : juce::RangedDirectoryIterator (folder, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg;*.w64", juce::File::findFiles))
    {
        const auto f = x.getFile();
        if (x.isHidden() || f.getFileName().startsWithChar ('.')) continue;
        r.add (f);
        if (r.size() >= most) break;
    }
    r.sort();
    return r;
}

std::optional<Found> find (const std::vector<ScriptText::Word>& words, const juce::String& line)
{
    const int n = juce::StringArray::fromTokens (line, " \t", {}).size(), total = (int) words.size();
    if (n == 0 || total == 0) return {};
    std::optional<Found> best;
    double points = 0.0;
    const int least = juce::jmax (1, n * 7 / 10), top = juce::jmin (total, n + juce::jmax (1, n * 3 / 10));

    for (int from = 0; from < total; ++from)
        for (int size = least; size <= top && from + size <= total; ++size)
        {
            // Un silencio largo dentro: son dos cosas
            bool broken = false;
            for (int k = from + 1; k < from + size && ! broken; ++k) broken = words[(size_t) k].start - words[(size_t) k - 1].end > 2.5;
            if (broken) break;
            const std::vector<ScriptText::Word> part (words.begin() + from, words.begin() + from + size);
            const double like = ScriptText::found (part, { line }), score = like - 0.02 * std::abs (size - n);
            if (like < 0.7 || score <= points + 1.0e-6) continue;
            points = score;
            // Margen sin entrar en la palabra de al lado
            const double before = from > 0 ? words[(size_t) from - 1].end : 0.0, after = from + size < total ? words[(size_t) (from + size)].start : 1.0e9;
            Found f;
            f.line = line;
            f.likeness = like;
            f.start = juce::jmax (0.0, before, part.front().start - 0.12);
            f.end = juce::jmin (juce::jmax (after, part.back().end), part.back().end + 0.25);
            best = f;
        }
    return best;
}

std::vector<Found> choose (const std::vector<Transcriber::Done>& done, const std::vector<juce::File>& files, const juce::StringArray& lines)
{
    std::vector<Found> r;
    for (auto& line : lines)
    {
        std::optional<Found> best;
        for (auto& d : done)
        {
            const int n = d.source.name.getIntValue();
            if (! juce::isPositiveAndBelow (n, (int) files.size())) continue;
            if (auto f = find (d.words, line); f && (! best || f->likeness > best->likeness + 0.02)) { f->file = files[(size_t) n]; best = f; }
        }
        if (best) r.push_back (*best);
    }
    return r;
}

Search::Search (te::Engine& e) : engine (e)
{
    transcriber.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> done)
    {
        auto found = r.wasOk() ? choose (done, files, lines) : std::vector<Found>();
        if (onFinish) onFinish (r, std::move (found));
    };
}

Search::~Search()       { transcriber.onFinish = nullptr; transcriber.cancel(); }

juce::Result Search::start (const Transcriber::Tools& tools, const std::vector<juce::File>& f, const juce::StringArray& l)
{
    if (! tools.isValid()) return juce::Result::fail (T ("Falta la transcripción: instala «Transcripción para TxSound Studio»."));
    if (l.isEmpty())       return juce::Result::fail (T ("El guion no pide ningún Total."));
    if (f.empty())         return juce::Result::fail (T ("Elige al menos un audio."));
    files = f;
    lines = l;
    desk = te::createEmptyEdit (engine, juce::File());
    auto* track = te::getAudioTracks (*desk).getFirst();
    if (track == nullptr) track = desk->insertNewAudioTrack (te::TrackInsertPoint ({}), nullptr).get();
    if (track == nullptr) return juce::Result::fail (T ("No se puede leer ninguno de esos audios."));

    juce::Array<Transcriber::Source> sources;
    double at = 0.0;
    for (size_t i = 0; i < files.size(); ++i)
    {
        const double length = te::AudioFile (engine, files[i]).getLength();
        if (length <= 0.0) continue;
        if (auto c = track->insertWaveClip (juce::String ((int) i), files[i], { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + length) }, {} }, false))
            sources.add ({ track->itemID, juce::String ((int) i), {}, c->itemID });
        at += length + 1.0;
    }
    if (sources.isEmpty()) return juce::Result::fail (T ("No se puede leer ninguno de esos audios."));
    return transcriber.start (*desk, tools, sources, ScriptPlan::languageOf (lines.joinIntoString (" ")), lines.joinIntoString (" "));
}

Put place (te::Edit& e, const std::vector<Found>& found, const juce::StringArray& lines)
{
    Put r;
    e.getUndoManager().beginNewTransaction (T ("Traer Totales de otro trabajo"));
    const auto folder = e.editFileRetriever().getParentDirectory().getChildFile ("Audio");
    folder.createDirectory();
    std::map<juce::String, juce::File> own;
    for (auto& l : lines) if (std::none_of (found.begin(), found.end(), [&l] (auto& f) { return f.line == l; })) r.missing.add (l);

    for (auto& f : found)
    {
        auto& to = own[f.file.getFullPathName()];
        if (to == juce::File())
        {
            to = f.file.isAChildOf (e.editFileRetriever().getParentDirectory()) ? f.file : folder.getNonexistentChildFile (f.file.getFileNameWithoutExtension(), f.file.getFileExtension(), false);
            if (to != f.file && ! f.file.copyFileTo (to)) { r.problems.add (T ("No se puede copiar ") + f.file.getFileName()); to = juce::File(); continue; }
            r.copies += to != f.file ? 1 : 0;
        }

        // En cada sitio donde esta su texto; si no esta en la pista de textos, al principio
        std::vector<double> places;
        for (auto& t : Texts::items (e)) if (ScriptText::simple (t.text()) == ScriptText::simple (f.line)) places.push_back (t.start());
        if (places.empty()) places.push_back (0.0);
        const bool stereo = te::AudioFile (e.engine, to).getNumChannels() > 1;

        for (double at : places)
        {
            const double end = at + f.end - f.start;
            te::AudioTrack* track = nullptr;
            int last = 0;
            for (auto* t : te::getAudioTracks (e))
            {
                const auto n = t->getName().trim();
                const bool one = n.equalsIgnoreCase ("Totales") || (n.startsWithIgnoreCase ("Totales ") && n.substring (8).trim().containsOnly ("0123456789"));
                if (! one || ! Routing::isSourceTrack (*t)) continue;
                last = juce::jmax (last, juce::jmax (1, n.substring (7).getIntValue()));
                bool free = track == nullptr && TrackHelpers::isStereo (*t) == stereo;
                for (auto* c : t->getClips()) free = free && (c->getPosition().getEnd().inSeconds() <= at + 0.0005 || c->getPosition().getStart().inSeconds() >= end - 0.0005);
                if (free) track = t;
            }
            if (track == nullptr) track = TrackHelpers::addAudioTrack (e, stereo, last == 0 ? juce::String ("Totales") : "Totales " + juce::String (last + 1));
            if (track == nullptr) { r.problems.add (T ("No se puede crear la pista.")); continue; }
            if (auto c = track->insertWaveClip (f.line.substring (0, 40), to, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (end) }, te::TimeDuration::fromSeconds (f.start) }, false))
            {
                c->setFadeIn (te::TimeDuration::fromSeconds (0.01));
                c->setFadeOut (te::TimeDuration::fromSeconds (0.02));
                ++r.placed;
            }
        }
    }
    return r;
}
} // namespace txs::Fetch
