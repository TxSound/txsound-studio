#include "VoiceSplit.h"
#include "Clipboard.h"
#include "ClipFormat.h"
#include "ClipGain.h"
#include "ui/Text.h"
#include <map>
#include <set>

using tx::T;

namespace txs::VoiceSplit
{
namespace
{
struct Group { std::vector<int> parts; juce::String heard; double start = 0.0, end = 0.0; };

/** Lo dicho, partido en frases del guion: el reparto en el que mas palabras casan. line -1: no es del guion. */
struct Run { size_t from, to; int line; };

std::vector<Run> segment (const std::vector<juce::StringArray>& said, const std::vector<juce::StringArray>& lines, const std::vector<double>& cut)
{
    const size_t n = said.size();
    struct Best { double value = -1.0e9; size_t from = 0; int line = -1; };
    std::vector<Best> best (n + 1);
    best[0].value = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double here = best[i].value;
        if (here - 0.05 > best[i + 1].value) best[i + 1] = { here - 0.05, i, -1 };

        for (int l = 0; l < (int) lines.size(); ++l)
        {
            const auto& line = lines[(size_t) l];
            if (line.isEmpty()) continue;
            std::vector<int> row ((size_t) line.size() + 1, 0);
            int count = 0;
            for (size_t k = i; k < n && count < line.size() * 2 + 6; ++k)
            {
                for (auto& w : said[k])
                {
                    ++count;
                    int diagonal = 0;
                    for (int c = 0; c < line.size(); ++c)
                    {
                        const int up = row[(size_t) c + 1];
                        row[(size_t) c + 1] = Versions::sameWord (w, line[c]) ? diagonal + 1 : juce::jmax (up, row[(size_t) c]);
                        diagonal = up;
                    }
                }
                const int same = row.back();
                if (same == 0 || same * 10 < juce::jmin (count, line.size()) * 4) continue;
                // Lo que falta del guion pesa poco: el titulo no siempre se repite en cada cierre
                const double v = here + same - 0.5 * (count - same) - 0.15 * (line.size() - same) - 1.0 - cut[k + 1];
                if (v > best[k + 1].value) best[k + 1] = { v, i, l };
            }
        }
    }
    std::vector<Run> r;
    for (size_t i = n; i > 0;)
    {
        const auto& b = best[i];
        if (b.line < 0 && ! r.empty() && r.back().line < 0) r.back().from = b.from;
        else r.push_back ({ b.from, i, b.line });
        i = b.from;
    }
    std::reverse (r.begin(), r.end());
    return r;
}

/** Cada grupo, a uno de los tramos de la referencia, sin cruzarse: el reparto en el que mas se parecen las duraciones. */
std::vector<int> pair (const std::vector<Group>& groups, const std::vector<Speech::Segment>& runs)
{
    const size_t n = groups.size(), m = runs.size();
    if (n == 0 || m < n) return {};
    constexpr double never = 1.0e9;
    std::vector<std::vector<double>> cost (n + 1, std::vector<double> (m + 1, never));
    std::vector<std::vector<char>> took (n + 1, std::vector<char> (m + 1, 0));
    for (size_t k = 0; k <= m; ++k) cost[0][k] = 0.15 * (double) k;
    for (size_t i = 1; i <= n; ++i)
        for (size_t k = i; k <= m; ++k)
        {
            const double a = groups[i - 1].end - groups[i - 1].start, b = runs[k - 1].end - runs[k - 1].start;
            const double use = cost[i - 1][k - 1] + std::abs (a - b) / juce::jmax (0.5, juce::jmax (a, b)), skip = cost[i][k - 1] + 0.15 + 0.1 * (runs[k - 1].end - runs[k - 1].start);
            cost[i][k] = juce::jmin (use, skip);
            took[i][k] = use <= skip ? 1 : 0;
        }
    std::vector<int> r (n, -1);
    for (size_t i = n, k = m; i > 0 && k > 0; --k) if (took[i][k]) r[--i] = (int) k - 1;
    return r;
}
} // namespace

Proposal propose (const std::vector<Speech::Segment>& sounding, const std::vector<ScriptText::Word>& words, const ScriptPlan::Plan& plan, const std::vector<Place>& places)
{
    using ScriptPlan::Use;
    Proposal result;
    auto& all = result.parts;
    auto& rows = result.rows;
    if (places.empty() || sounding.empty()) return result;

    // Las lineas distintas de locucion, en el orden del guion. La misma en dos duraciones es una sola
    struct Line { juce::String text; int version = 0; std::set<int> seconds; };
    std::vector<Line> lines;
    for (auto& l : plan.lines)
    {
        if (l.use != Use::narration) continue;
        const auto simple = ScriptText::simple (l.text);
        auto i = std::find_if (lines.begin(), lines.end(), [&] (auto& x) { return x.version == l.version && ScriptText::simple (x.text) == simple; });
        if (i == lines.end()) { lines.push_back ({ l.text, l.version, {} }); i = lines.end() - 1; }
        i->seconds.insert (l.seconds);
    }
    juce::StringArray texts;
    std::vector<juce::StringArray> lineWords, said;
    for (auto& l : lines) { texts.add (l.text); lineWords.push_back (Versions::wordsOf (l.text)); }
    for (auto& w : words) said.push_back (w.text.containsAnyOf (" -/") ? Versions::wordsOf (w.text) : juce::StringArray (ScriptText::simple (w.text)));

    // El silencio entre cada palabra y la siguiente: el mas largo que hay cerca
    struct Gap { double start, end; double length() const { return end - start; } };
    std::vector<Gap> gaps;
    for (size_t i = 1; i < sounding.size(); ++i) gaps.push_back ({ sounding[i - 1].end, sounding[i].start });
    auto gapAt = [&] (size_t i)             // entre la i-1 y la i
    {
        const double a = words[i - 1].end, b = words[i].start, middle = (a + b) * 0.5;
        Gap best { middle, middle };
        for (auto& g : gaps)
            if (g.end > juce::jmin (a, b) - 0.35 && g.start < juce::jmax (a, b) + 0.35 && g.length() > best.length()
                 && (g.start + g.end) * 0.5 > words[i - 1].start && (g.start + g.end) * 0.5 < words[i].end) best = g;
        return best;
    };
    std::vector<double> cut (words.size() + 1, 0.0);
    for (size_t i = 1; i < words.size(); ++i) { const double g = gapAt (i).length(); cut[i] = g >= 0.28 ? 0.0 : g >= 0.08 ? 0.5 : 2.0; }

    std::vector<Group> groups;
    std::vector<int> lineOf;
    std::vector<double> scoreOf;
    double from = 0.0;
    for (auto& x : segment (said, lineWords, cut))
    {
        const auto after = x.to < words.size() ? gapAt (x.to) : Gap { 1.0e9, 1.0e9 };
        const double to = x.to < words.size() ? (after.start + after.end) * 0.5 : 1.0e9;
        Group g;
        for (size_t i = x.from; i < x.to; ++i) g.heard << (g.heard.isEmpty() ? "" : " ") << words[i].text.trim();

        // Lo que suena ahi, partido solo donde hay una pausa de verdad
        std::vector<Speech::Segment> own;
        for (auto& s : sounding)
        {
            const double a = juce::jmax (s.start, from), z = juce::jmin (s.end, to);
            if (z - a < 0.03) continue;
            if (own.empty() || a - own.back().end >= 0.28) own.push_back ({ a, z });
            else own.back().end = z;
        }
        // Un ruido corto y suelto, lejos de lo que dice, no es de la frase
        while (own.size() > 1 && own.front().end < words[x.from].start - 0.15) own.erase (own.begin());
        while (own.size() > 1 && own.back().start > words[x.to - 1].end + 0.35) own.pop_back();
        const double begin = from;
        from = to;
        if (own.empty()) continue;
        // Un poco de aire, sin pisar lo de al lado: el principio de una palabra es muy flojo
        for (auto& s : own)
        {
            double before = juce::jmax (0.0, s.start - 0.1), after2 = s.end + 0.15;
            for (auto& g2 : gaps)
            {
                if (g2.end <= s.start + 0.001 && s.start - g2.end < 0.001)  before = juce::jmax (before, (g2.start + g2.end) * 0.5);
                if (g2.start >= s.end - 0.001 && g2.start - s.end < 0.001)  after2 = juce::jmin (after2, (g2.start + g2.end) * 0.5);
            }
            s = { juce::jmax (before, juce::jmin (s.start, begin)), juce::jmin (after2, juce::jmax (s.end, to)) };
        }
        for (auto& s : own) { g.parts.push_back ((int) all.size()); all.push_back ({ s.start, s.end, {} }); }
        g.start = own.front().start;
        g.end = own.back().end;
        all[(size_t) g.parts.front()].heard = g.heard;
        groups.push_back (g);
        lineOf.push_back (x.line);
        scoreOf.push_back (x.line >= 0 ? Versions::likeness (g.heard, texts, x.line) : 0.0);
    }

    // Varias tomas de lo mismo: vale la ultima que este entera
    std::map<int, int> chosen;
    for (int g = 0; g < (int) groups.size(); ++g)
        if (const int l = lineOf[(size_t) g]; l >= 0)
            if (const auto i = chosen.find (l); i == chosen.end() || scoreOf[(size_t) g] >= scoreOf[(size_t) i->second] - 0.1) chosen[l] = g;

    auto add = [&] (int g, To to, int seconds, double at, bool sure, const juce::String& why)
    {
        Row r;
        r.parts = groups[(size_t) g].parts;
        r.heard = groups[(size_t) g].heard;
        const int l = lineOf[(size_t) g];
        if (l >= 0) { r.line = lines[(size_t) l].text; r.version = lines[(size_t) l].version; }
        r.to = to;
        r.seconds = seconds;
        r.at = at;
        r.sure = sure;
        r.why = why;
        rows.push_back (std::move (r));
    };

    // Las frases de cada pieza
    for (auto& place : places)
    {
        std::vector<int> mine;
        for (int l = 0; l < (int) lines.size(); ++l)
            if (lines[(size_t) l].version <= 1 && (lines[(size_t) l].seconds.count (0) || lines[(size_t) l].seconds.count (place.seconds)))
                if (const auto i = chosen.find (l); i != chosen.end()) mine.push_back (i->second);
        // El cierre, al final, este donde este en el guion
        std::stable_sort (mine.begin(), mine.end(), [&] (int a, int b) { return (lines[(size_t) lineOf[(size_t) a]].version > 0) < (lines[(size_t) lineOf[(size_t) b]].version > 0); });
        if (mine.empty()) continue;

        std::vector<Group> own;
        for (int g : mine) own.push_back (groups[(size_t) g]);
        const auto to = pair (own, place.reference);

        double next = place.start;
        for (size_t k = 0; k < mine.size(); ++k)
        {
            const double length = own[k].end - own[k].start;
            const bool clear = scoreOf[(size_t) mine[k]] >= 0.7;
            if (! to.empty())
            {
                double at = juce::jmax (place.reference[(size_t) to[k]].start, next);
                juce::String why = T ("sobre la locución de referencia");
                bool fits = true;
                if (at + length > place.end) { at = juce::jmax (next, place.end - length); fits = at + length <= place.end + 0.01; why = fits ? T ("adelantada para que quepa") : T ("no cabe hasta el final de la pieza"); }
                add (mine[k], To::piece, place.seconds, at, clear && fits && own.size() == place.reference.size(), why);
                next = at + length;
            }
            else
            {
                // Sin referencia que sirva: repartidas, y la ultima acaba con la pieza
                double left = 0.0;
                for (size_t j = k; j < own.size(); ++j) left += own[j].end - own[j].start;
                const double room = juce::jmax (0.0, place.end - next - left) / (double) (own.size() - k);
                const double at = next + room;
                add (mine[k], To::piece, place.seconds, at, false, T ("sin locución de referencia: repartida, colócala tú"));
                next = at + length;
            }
        }
    }

    // Los cierres de las demas versiones, uno detras de otro bajo la primera pieza
    double at = places.front().start;
    std::vector<int> order;
    for (int l = 0; l < (int) lines.size(); ++l) if (lines[(size_t) l].version > 1 && chosen.count (l)) order.push_back (l);
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return lines[(size_t) a].version < lines[(size_t) b].version; });
    for (int l : order)
    {
        const int g = chosen[l];
        add (g, To::versions, places.front().seconds, at, scoreOf[(size_t) g] >= 0.7, T ("cierre de la versión ") + juce::String (lines[(size_t) l].version));
        at += groups[(size_t) g].end - groups[(size_t) g].start + 0.5;
    }

    // Y lo que no se usa, con su motivo
    for (int g = 0; g < (int) groups.size(); ++g)
    {
        const int l = lineOf[(size_t) g];
        if (l < 0) add (g, To::nowhere, 0, 0.0, false, groups[(size_t) g].heard.trim().isEmpty() ? T ("no se entiende nada") : T ("no está en el guion"));
        else if (chosen[l] != g) add (g, To::nowhere, 0, 0.0, true, T ("otra toma de la misma frase"));
    }
    return result;
}

//==============================================================================
std::vector<Source> sourcesIn (te::AudioTrack& t, double from, double to)
{
    std::vector<Source> r;
    for (auto* c : t.getClips())
        if (auto* a = dynamic_cast<te::WaveAudioClip*> (c); a != nullptr && ! a->isMuted() && std::abs (a->getSpeedRatio() - 1.0) < 1.0e-6)
        {
            const double start = juce::jmax (from, a->getPosition().getStart().inSeconds()), end = juce::jmin (to, a->getPosition().getEnd().inSeconds());
            if (end <= start) continue;
            r.push_back ({ a->getSourceFileReference().getFile(), a->getPosition().getOffset().inSeconds() + start - a->getPosition().getStart().inSeconds(), end - start, start });
        }
    std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return r;
}

std::vector<Speech::Segment> speaking (const std::vector<Source>& sources, double pause, const std::function<bool()>& stop)
{
    std::vector<Speech::Segment> r;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::map<juce::String, std::vector<float>> known;
    for (auto& s : sources)
    {
        if (stop && stop()) return {};
        auto& env = known[s.file.getFullPathName()];
        if (env.empty())
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (s.file));
            if (reader == nullptr) continue;
            env = Speech::envelope (*reader, stop);
        }
        // El umbral, por debajo de lo que suena en este trozo
        const auto a = (size_t) juce::jlimit (0.0, (double) env.size(), s.offset / Speech::hopSeconds), z = (size_t) juce::jlimit (0.0, (double) env.size(), (s.offset + s.length) / Speech::hopSeconds);
        if (z <= a + 4) continue;
        std::vector<float> sorted (env.begin() + (std::ptrdiff_t) a, env.begin() + (std::ptrdiff_t) z);
        std::sort (sorted.begin(), sorted.end());
        const float loud = sorted[(size_t) ((double) sorted.size() * 0.95)];
        if (loud < -55.0f) continue;
        SilenceCut::Settings k;
        k.threshold = juce::jmax (-60.0f, loud - 30.0f);
        k.minimum = pause;
        k.before = juce::jmin (0.03, pause * 0.25);
        k.after = juce::jmin (0.08, pause * 0.4);
        for (auto& x : SilenceCut::sounding (env, s.offset, s.offset + s.length, 0.0f, k))
            if (x.end - x.start > (pause < 0.2 ? 0.04 : 0.25)) r.push_back ({ s.at + x.start - s.offset, s.at + x.end - s.offset });
    }
    return r;
}

//==============================================================================
Applied apply (te::Edit& e, te::AudioClipBase& original, const std::vector<Part>& all, const std::vector<Row>& rows, te::AudioTrack& narration, te::AudioTrack& versions)
{
    Applied done;
    const Clipboard::Keeper keep;

    for (auto& r : rows)
    {
        if (r.to == To::nowhere || r.parts.empty()) continue;
        auto& track = r.to == To::piece ? narration : versions;
        const double first = all[(size_t) r.parts.front()].start;
        for (int i : r.parts)
        {
            const auto& p = all[(size_t) i];
            auto state = original.state.createCopy();
            e.createNewItemID().writeID (state, nullptr);
            state.setProperty (te::IDs::start, r.at + p.start - first, nullptr);
            state.setProperty (te::IDs::length, p.end - p.start, nullptr);
            state.setProperty (te::IDs::offset, p.start, nullptr);
            state.setProperty (te::IDs::mute, false, nullptr);              // el original puede estar callado de un reparto anterior
            state.removeProperty (te::IDs::fadeIn, nullptr);
            state.removeProperty (te::IDs::fadeOut, nullptr);
            if (auto* c = te::insertClipWithState (track, state); c != nullptr && ClipFormat::fitTo (*c, track).wasOk()) { c->setName (r.line.isNotEmpty() ? r.line.substring (0, 60) : original.getName()); ++done.placed; }
            else done.problems.add (r.line);
        }
    }
    if (done.placed > 0)
    {
        original.setMuted (true);
        ClipGain::makeUnique (e);           // cada trozo, con su linea de ganancia: si no, tocar una tocaria todas
    }
    return done;
}
} // namespace txs::VoiceSplit
