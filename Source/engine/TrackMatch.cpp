#include "TrackMatch.h"
#include "ClipFormat.h"
#include "Reference.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "ui/Text.h"
#include <cmath>
#include <map>

using tx::T;

namespace txs::TrackMatch
{
namespace
{
    /** La primera de cada fila es el nombre comun. Con «+», dos palabras seguidas. */
    const std::vector<juce::StringArray>& dictionary()
    {
        static const std::vector<juce::StringArray> d {
            { "kick", "bombo", "bd", "kik", "kck", "kd", "bass+drum" },
            { "snare", "caja", "sn", "sd", "snr" },
            { "hihat", "hh", "hat", "hats", "hi+hat", "charles", "charli", "charleston" },
            { "overhead", "oh", "ohs", "overheads", "over+head", "aereo", "aereos" },
            { "room", "rooms", "sala", "ambiente", "ambientes", "amb", "ambience", "atmos" },
            { "tom", "toms", "timbal", "timbales" },
            { "floor", "base", "goliat" },
            { "ride" }, { "crash", "plato", "platos", "cymbal", "cymbals" },
            { "drums", "bateria", "drum", "drumkit" }, { "perc", "percusion", "percussion" },
            { "bass", "bajo", "bajos", "bs" },
            { "guitar", "guitarra", "guitarras", "guitars", "gtr", "gtrs", "gt", "git", "guit" },
            { "acoustic", "acustica", "ac", "acu" }, { "electric", "electrica", "elec", "el" },
            { "keys", "teclado", "teclados", "key", "kbd", "keyboard" }, { "piano", "pno" }, { "organ", "organo", "hammond" },
            { "synth", "sinte", "sintetizador", "syn", "synths" }, { "pad", "pads" },
            { "strings", "cuerdas", "cuerda", "str" }, { "brass", "metales" }, { "sax", "saxo", "saxofon" }, { "trumpet", "trompeta", "tpt" },
            { "violin", "violines", "vln" }, { "cello", "chelo", "violonchelo", "vc" },
            { "vocal", "voz", "voces", "vox", "vocals", "voice", "voc", "vx" }, { "choir", "coro", "coros", "bv", "bvs", "bgv", "bgvs", "backing" },
            { "lead", "principal", "solista", "ld" },
            { "click", "claqueta", "metronomo" }, { "loop", "loops" },
            { "music", "musica", "mus" }, { "effects", "efectos", "fx", "sfx", "efecto" }, { "narration", "locucion", "loc", "locutor", "locutora", "narracion", "narrador", "narrator", "voiceover", "voice+over", "vo", "off" },
            // Audiovisual (0.70)
            { "totals", "totales", "total", "tot", "sot", "sots", "tot+sp" },
            { "original", "tot+vo", "totales+vo", "total+vo", "sot+vo", "version+original" },
            { "versions", "versiones", "vers", "cierres" },
            { "reference", "referencia", "ref", "guia", "maqueta" },
            { "dialogue", "dialogos", "dialogo", "dialog", "dial", "dx", "dlg" },
            { "interview", "entrevista", "entrevistas", "itv" },
            { "location", "sonido+directo", "directo" },
            { "others", "otros", "otro", "varios" },
            // Donde esta el micro
            { "in", "dentro", "inside" }, { "out", "fuera", "outside" }, { "top", "arriba", "up" }, { "bottom", "abajo", "bot", "btm", "under" },
            { "di", "linea", "line", "direct" }, { "on", "on+axis", "onaxis" }, { "offaxis", "off+axis" },
            { "dynamic", "dinamico", "dyn", "din" }, { "condenser", "condensador", "cond", "cdr" } };
        return d;
    }

    const std::map<juce::String, juce::String>& canon()
    {
        static const auto m = []
        {
            std::map<juce::String, juce::String> r;
            for (auto& row : dictionary()) for (auto& w : row) r[w] = row[0];
            return r;
        }();
        return m;
    }

    bool isQualifier (const juce::String& w)      // dicen como es, no que es
    {
        return w == "floor" || w == "acoustic" || w == "electric" || w == "lead" || w == "loop"
            || w == "versions" || w == "in" || w == "out" || w == "top" || w == "bottom"
            || w == "di" || w == "on" || w == "offaxis" || w == "dynamic" || w == "condenser";
    }

    juce::StringArray tokens (const juce::String& raw)
    {
        juce::String clean;
        juce::juce_wchar last = 0;

        for (auto p = raw.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            const bool letter = juce::CharacterFunctions::isLetter (c), digit = juce::CharacterFunctions::isDigit (c);
            const bool wasLetter = juce::CharacterFunctions::isLetter (last), wasDigit = juce::CharacterFunctions::isDigit (last);

            // «KickIn», «Tom1», «03Caja»
            if ((letter && wasDigit) || (digit && wasLetter)
                 || (letter && wasLetter && juce::CharacterFunctions::isUpperCase (c) && ! juce::CharacterFunctions::isUpperCase (last)))
                clean << ' ';

            clean << (letter || digit ? juce::String::charToString (c) : juce::String (" "));
            last = c;
        }

        auto r = juce::StringArray::fromTokens (clean.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúàèìòùäëïöüâêîôûãõçñ"), "aeiouaeiouaeiouaeiouaocn"), " ", {});
        r.removeEmptyStrings();
        return r;
    }
}

Name read (const juce::String& raw)
{
    Name n;
    auto t = tokens (raw);

    for (int i = 0; i < t.size(); ++i)
    {
        auto w = t[i];

        if (w.containsOnly ("0123456789"))
        {
            if (w.length() < 6) n.numbers.add (w.getIntValue());
            continue;
        }

        if (w == "l" || w == "left" || w == "izq" || w == "izquierda" || w == "izquierdo")      { n.side = 'L'; continue; }
        if (w == "r" || w == "right" || w == "dcha" || w == "der" || w == "derecha" || w == "derecho") { n.side = 'R'; continue; }

        if (i + 1 < t.size())
            if (auto two = canon().find (w + "+" + t[i + 1]); two != canon().end())
            {
                n.words.addIfNotAlreadyThere (two->second);
                n.instruments.addIfNotAlreadyThere (two->second);
                ++i;
                continue;
            }

        auto known = canon().find (w);

        // «OHL», «GTRR»: el lado pegado al nombre
        if (known == canon().end() && w.length() >= 3 && (w.endsWithChar ('l') || w.endsWithChar ('r')))
            if (auto cut = canon().find (w.dropLastCharacters (1)); cut != canon().end())
            {
                n.side = w.endsWithChar ('l') ? 'L' : 'R';
                known = cut;
            }

        if (known != canon().end())
        {
            w = known->second;
            n.instruments.addIfNotAlreadyThere (w);
        }

        n.words.addIfNotAlreadyThere (w);
    }

    return n;
}

float score (const Name& f, const Name& t)
{
    float s = 0.0f;
    bool says = false;

    for (auto& w : f.words)
        if (t.words.contains (w))
        {
            const bool instrument = f.instruments.contains (w) && ! isQualifier (w);
            says = says || instrument || (w.length() >= 3 && ! isQualifier (w));
            s += instrument ? 4.0f : 1.5f;
        }

    // El mismo nombre, aunque sea solo «Lead», «Loop» o «Acustica»
    const bool clash = ! f.numbers.isEmpty() && ! t.numbers.isEmpty() && f.numbers.getLast() != t.numbers.getLast();
    if (! says && (f.words.isEmpty() || f.words != t.words || clash)) return 0.0f;

    // Dos instrumentos distintos no son el mismo aunque compartan otra palabra: «Guitar room» y «Drum room»
    for (auto* pair : { &f, &t })
        for (auto& w : pair->instruments)
            if (! (pair == &f ? t : f).words.contains (w)) s -= isQualifier (w) ? 0.5f : 2.0f;

    for (auto& w : t.words) if (! f.words.contains (w) && ! t.instruments.contains (w)) s -= 0.2f;

    if (! f.numbers.isEmpty() && ! t.numbers.isEmpty())
        s += f.numbers.contains (t.numbers.getLast()) ? 0.6f : -0.3f;

    if (f.side != 0 && t.side != 0) s += f.side == t.side ? 0.8f : -3.0f;
    return juce::jmax (0.0f, s);
}

juce::String Row::name() const
{
    if (files.empty()) return {};
    const auto n = files[0].file.getFileNameWithoutExtension();
    if (files.size() < 2) return n;

    // Sin el lado: «OH_L» -> «OH»
    const auto other = files[1].file.getFileNameWithoutExtension();
    int same = 0;
    while (same < n.length() && same < other.length() && n[same] == other[same]) ++same;
    int back = 0;
    while (back < n.length() - same && back < other.length() - same && n[n.length() - 1 - back] == other[other.length() - 1 - back]) ++back;
    const auto r = (n.substring (0, same).trimCharactersAtEnd (" _-.(") + n.substring (n.length() - back)).trim();
    return r.isNotEmpty() ? r : n;
}

std::vector<Row> propose (te::Edit& e, const std::vector<Source>& files)
{
    struct Track { te::AudioTrack* t; Name name; bool stereo; };
    std::vector<Track> tracks;

    for (auto* t : te::getAudioTracks (e))
        if (Routing::kind (*t) == Routing::Kind::audio && ! Reference::is (*t))
            tracks.push_back ({ t, read (t->getName()), TrackHelpers::isStereo (*t) });

    std::vector<Name> names;
    for (auto& f : files) names.push_back (read (f.file.getFileNameWithoutExtension()));

    auto best = [&] (const Name& n, char side) -> const Track*
    {
        const Track* r = nullptr;
        float top = 0.0f;
        for (auto& t : tracks)
            if (side == 0 || t.name.side == side)
                if (const float s = score (n, t.name); s > top) { top = s; r = &t; }
        return r;
    };

    std::vector<Row> rows;
    std::vector<Name> rowNames;
    std::vector<bool> used (files.size(), false);

    for (size_t i = 0; i < files.size(); ++i)
    {
        if (used[i]) continue;
        Row row;
        row.files.push_back (files[i]);
        auto n = names[i];

        // L y R de lo mismo, los dos mono y del mismo largo: uno solo, salvo que la sesion tenga una pista para cada lado.
        // Mejor con los mismos numeros («Tom 1 L» y «Tom 1 R»); si no, «06 OH L» y «07 OH R» tambien, si no hay duda de cual es
        if (n.side != 0 && files[i].channels == 1)
        {
            std::vector<size_t> same, similar;
            for (size_t k = i + 1; k < files.size(); ++k)
                if (! used[k] && files[k].channels == 1 && names[k].side != 0 && names[k].side != n.side && names[k].words == n.words
                     && std::abs (files[k].seconds - files[i].seconds) < 0.05)
                    (names[k].numbers == n.numbers ? same : similar).push_back (k);

            const auto& other = ! same.empty() ? same : similar;
            const bool sure = ! same.empty() || (similar.size() == 1 && std::count_if (names.begin(), names.end(), [&n] (auto& x) { return x.side == n.side && x.words == n.words; }) == 1);

            if (sure)
                for (const size_t k : { other.front() })
                {
                    const auto *l = best (names[i], names[i].side), *r = best (names[k], names[k].side);
                    if (l != nullptr && r != nullptr && l != r && ! l->stereo && ! r->stereo) break;
                    used[k] = true;
                    row.files.push_back (files[k]);
                    if (n.side == 'R') std::swap (row.files[0], row.files[1]);
                    n.side = 0;
                }
        }

        rows.push_back (std::move (row));
        rowNames.push_back (n);
    }

    // Primero lo mas parecido; cada pista, una vez. A igualdad, por el orden en que estan
    struct Pair { float s; size_t row, track; };
    std::vector<Pair> pairs;
    for (size_t i = 0; i < rows.size(); ++i)
        for (size_t k = 0; k < tracks.size(); ++k)
            if (float s = score (rowNames[i], tracks[k].name); s >= 1.0f)
                pairs.push_back ({ s + (rows[i].isStereo() == tracks[k].stereo ? 0.3f : 0.0f), i, k });
    std::stable_sort (pairs.begin(), pairs.end(), [] (auto& a, auto& b) { return a.s > b.s + 1.0e-4f; });

    std::vector<bool> taken (tracks.size(), false);
    for (auto& p : pairs)
        if (! taken[p.track] && ! rows[p.row].track.isValid())
        {
            taken[p.track] = true;
            rows[p.row].track = tracks[p.track].t->itemID;
        }

    return rows;
}

juce::StringArray apply (te::Edit& e, const std::vector<Row>& rows, double time)
{
    juce::StringArray problems;
    const auto start = te::TimePosition::fromSeconds (time);

    for (auto& row : rows)
    {
        if (row.skip || row.files.empty()) continue;
        auto* track = row.track.isValid() ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, row.track)) : nullptr;
        const bool fresh = track == nullptr;
        if (fresh) track = TrackHelpers::addAudioTrack (e, row.isStereo(), row.name());
        if (track == nullptr) { problems.add (row.name()); continue; }

        juce::Result r = juce::Result::ok();

        if (row.files.size() == 2 && TrackHelpers::isStereo (*track))
            r = ClipFormat::joinFiles (row.files[0].file, row.files[1].file, *track, time);
        else
            for (auto& f : row.files)       // un par en una pista mono elegida a mano: los dos, uno encima del otro
            {
                auto clip = track->insertWaveClip (f.file.getFileNameWithoutExtension(), f.file, { { start, start + te::TimeDuration::fromSeconds (f.seconds) }, {} }, false);
                if (clip == nullptr) { r = juce::Result::fail (T ("no se ha podido crear el clip")); break; }
                clip->setAutoCrossfade (true);
                if (ClipFormat::needsMono (*clip, *track))
                    if (r = ClipFormat::fitTo (*clip, *track); r.failed()) { clip->removeFromParent(); break; }
            }

        if (r.failed())
        {
            problems.add (row.name() + ": " + r.getErrorMessage());
            if (fresh) e.deleteTrack (track);
        }
    }

    return problems;
}
} // namespace txs::TrackMatch
