#include "Versions.h"
#include "Markers.h"
#include "ScriptText.h"
#include "WorkProfile.h"
#include "ui/Text.h"
#include <set>

using tx::T;

namespace txs::Versions
{
static const juce::Identifier secondsId ("txPieceSeconds"), versionId ("txPieceVersion"), nameId ("txPieceName");
static constexpr double joined = 0.02;          // clips pegados: el mismo cierre, cortado

bool isTrackName (const juce::String& name)
{
    // «Musica version 2» o «TOT version original» no son la pista de los cierres: dejarian de sonar en la entrega
    static const juce::StringArray other { "mus", "musica", "musicas", "music", "fx", "sfx", "efecto", "efectos", "tot", "total", "totales", "original", "originales", "vo", "ambiente", "ambientes", "stem", "stems" };
    bool named = false;
    for (auto& w : WorkProfile::wordsOf (name))
    {
        if (other.contains (w)) return false;
        named = named || w == "version" || w == "versiones" || w == "cierre" || w == "cierres" || w == "versions";
    }
    return named;
}

te::AudioTrack* track (te::Edit& e)
{
    te::AudioTrack* found = nullptr;
    for (auto* t : te::getAudioTracks (e))
        if (isTrackName (t->getName()) && (found == nullptr || (found->getClips().isEmpty() && ! t->getClips().isEmpty()))) found = t;
    return found;
}

std::vector<Piece> pieces (te::Edit& e)
{
    std::vector<Piece> r;
    for (auto* m : Markers::getCycles (e))
        if (const int s = m->state[secondsId]; s > 0)
        {
            const int version = juce::jmax (1, (int) m->state[versionId]);
            auto name = m->state[nameId].toString();
            const auto shown = m->getName().trim(), lead = juce::String (s) + " ";
            if (shown.startsWith (lead)) name = shown.substring (lead.length()).trim();         // si se le ha cambiado el nombre al marcador, manda ese
            else if (shown == juce::String (s)) name = {};
            r.push_back ({ m->itemID, Markers::timeOf (*m), Markers::endOf (*m), s, version, name });
        }
    std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.seconds != b.seconds ? a.seconds > b.seconds : a.version != b.version ? a.version < b.version : a.start < b.start; });
    return r;
}

std::vector<Piece> piecesByName (te::Edit& e)
{
    std::vector<Piece> r;
    std::map<int, int> versions;
    auto cycles = Markers::getCycles (e);
    std::stable_sort (cycles.begin(), cycles.end(), [] (auto* a, auto* b) { return Markers::timeOf (*a) < Markers::timeOf (*b); });
    for (auto* m : cycles)
    {
        const auto shown = m->getName().trim();
        const auto digits = shown.initialSectionContainingOnly ("0123456789");
        const int s = digits.length() <= 4 ? digits.getIntValue() : 0;
        auto rest = shown.substring (digits.length());
        if (s <= 0 || (rest.isNotEmpty() && ! juce::String (" \"'").containsChar (rest[0])) || std::abs (Markers::endOf (*m) - Markers::timeOf (*m) - s) > 0.05) continue;
        r.push_back ({ m->itemID, Markers::timeOf (*m), Markers::endOf (*m), s, ++versions[s], rest.trimCharactersAtStart (" \"'").trim() });
    }
    std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.seconds != b.seconds ? a.seconds > b.seconds : a.start < b.start; });
    return r;
}

std::vector<Closing> groups (te::AudioTrack& t, double from, double to)
{
    std::vector<te::Clip*> clips;
    for (auto* c : t.getClips())
        if (dynamic_cast<te::AudioClipBase*> (c) != nullptr)
            if (const double at = c->getPosition().getStart().inSeconds(); at >= from - 0.0005 && at < to - 0.0005) clips.push_back (c);
    std::stable_sort (clips.begin(), clips.end(), [] (auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });

    std::vector<Closing> r;
    for (auto* c : clips)
    {
        const double a = c->getPosition().getStart().inSeconds(), z = c->getPosition().getEnd().inSeconds();
        if (r.empty() || a > r.back().end + joined) r.push_back ({ {}, a, z });
        r.back().clips.push_back (c->itemID);
        r.back().end = juce::jmax (r.back().end, z);
    }
    return r;
}

std::vector<Closing> closings (te::Edit& e, int seconds)
{
    auto* t = track (e);
    if (t == nullptr) return {};
    const auto all = pieces (e);
    double from = -1.0, to = std::numeric_limits<double>::max();
    std::set<int> seen;
    std::vector<std::pair<int, double>> firsts;
    for (auto& p : all) if (seen.insert (p.seconds).second) firsts.push_back ({ p.seconds, p.start });
    for (auto& [s, start] : firsts) if (s == seconds) from = start;
    if (from < 0.0) return {};
    for (auto& [s, start] : firsts) if (s != seconds && start > from) to = juce::jmin (to, start);
    return groups (*t, from, to);
}

//==============================================================================
juce::StringArray wordsOf (const juce::String& s)
{
    juce::StringArray r;
    for (auto& w : juce::StringArray::fromTokens (s, " \t\r\n-/", {})) if (const auto x = ScriptText::simple (w); x.isNotEmpty()) r.add (x);
    return r;
}

bool sameWord (const juce::String& a, const juce::String& b)
{
    if (a == b) return true;
    const int n = a.length(), m = b.length();
    if (juce::jmin (n, m) < 5 || std::abs (n - m) > 1 || a.containsOnly ("0123456789")) return false;
    int i = 0;
    while (i < n && i < m && a[i] == b[i]) ++i;
    return a.substring (n >= m ? i + 1 : i) == b.substring (m >= n ? i + 1 : i);
}

static bool has (const juce::StringArray& list, const juce::String& w)
{
    for (auto& x : list) if (sameWord (x, w)) return true;
    return false;
}

static int common (const juce::StringArray& a, const juce::StringArray& b)
{
    std::vector<int> row ((size_t) b.size() + 1, 0);
    for (int i = 0; i < a.size(); ++i)
    {
        int diagonal = 0;
        for (int k = 0; k < b.size(); ++k)
        {
            const int up = row[(size_t) k + 1];
            row[(size_t) k + 1] = sameWord (a[i], b[k]) ? diagonal + 1 : juce::jmax (up, row[(size_t) k]);
            diagonal = up;
        }
    }
    return row.back();
}

double likeness (const juce::String& heard, const juce::StringArray& phrases, int which)
{
    auto said = wordsOf (heard), line = wordsOf (phrases[which]);
    said.removeEmptyStrings();
    line.removeEmptyStrings();
    if (said.isEmpty() || line.isEmpty()) return 0.0;

    // Lo propio de esta frase: lo que no esta en todas
    juce::StringArray own;
    int others = 0;
    for (int i = 0; i < phrases.size(); ++i) others += i != which && phrases[i].trim().isNotEmpty() ? 1 : 0;
    for (auto& w : line)
    {
        int in = 0;
        for (int i = 0; i < phrases.size(); ++i) if (i != which) in += has (wordsOf (phrases[i]), w) ? 1 : 0;
        if (others == 0 || in < others) own.addIfNotAlreadyThere (w);
    }
    int got = 0;
    for (auto& w : own) got += has (said, w) ? 1 : 0;
    // Y lo que se ha oido y es propio de otra, en contra
    int strange = 0;
    for (auto& w : said)
        if (! has (line, w))
            for (int i = 0; i < phrases.size(); ++i) if (i != which && has (wordsOf (phrases[i]), w)) { ++strange; break; }

    const double said1 = (double) common (said, line) / said.size();
    const double own1 = own.isEmpty() ? said1 : (double) got / own.size();
    return juce::jlimit (0.0, 1.0, 0.5 * said1 + 0.5 * own1 - 0.1 * strange);
}

Match match (const juce::StringArray& heard, const juce::StringArray& phrases, int numVersions)
{
    Match r;
    r.closing.assign ((size_t) juce::jmax (1, numVersions), -1);
    const int n = heard.size();
    const int filled = [&] { int k = 0; for (auto& p : phrases) k += p.trim().isNotEmpty() ? 1 : 0; return k; }();
    std::set<int> used;

    if (filled >= 2)
    {
        // El mejor de todos, y asi sucesivamente. Solo si gana con claridad a las demas versiones
        const auto rules = VersionName::factory();
        std::vector<std::vector<double>> score ((size_t) n);
        for (int i = 0; i < n; ++i)
            for (int v = 0; v < numVersions; ++v)
            {
                double s = heard[i].trim().isEmpty() ? 0.0 : likeness (heard[i], phrases, v);
                const auto a = VersionName::of (heard[i], rules), b = VersionName::of (phrases[v], rules);
                if (s > 0.0 && a.isNotEmpty() && a == b) s = juce::jmin (1.0, s + 0.3);
                score[(size_t) i].push_back (s);
            }
        for (;;)
        {
            int best = -1, version = -1;
            double top = 0.5;
            for (int i = 0; i < n; ++i)
            {
                if (used.count (i)) continue;
                for (int v = 0; v < numVersions; ++v)
                {
                    if (r.closing[(size_t) v] >= 0 || score[(size_t) i][(size_t) v] <= top) continue;
                    double next = 0.0;
                    for (int k = 0; k < numVersions; ++k) if (k != v) next = juce::jmax (next, score[(size_t) i][(size_t) k]);
                    if (score[(size_t) i][(size_t) v] - next < 0.08) continue;
                    top = score[(size_t) i][(size_t) v];
                    best = i;
                    version = v;
                }
            }
            if (best < 0) break;
            r.closing[(size_t) version] = best;
            used.insert (best);
        }
        if (! used.empty())
        {
            // Los que faltan, por su orden, solo si queda uno para cada una
            std::vector<int> free, open;
            for (int i = 0; i < n; ++i) if (! used.count (i)) free.push_back (i);
            for (int v = 1; v < numVersions; ++v) if (r.closing[(size_t) v] < 0) open.push_back (v);
            if (! free.empty() && free.size() == open.size())
                for (size_t k = 0; k < free.size(); ++k)
                {
                    r.closing[(size_t) open[k]] = free[k];
                    r.notes.add (T ("Versión ") + juce::String (open[k] + 1) + T (": su cierre no se entiende bien y va por el orden. Escúchalo."));
                }
            else if (! free.empty())
                r.notes.add (juce::String ((int) free.size()) + T (free.size() == 1 ? " cierre no se parece a ninguna versión y no se ha usado." : " cierres no se parecen a ninguna versión y no se han usado."));
            return r;
        }
    }

    // Por el orden: de la segunda version en adelante. Si hay uno mas, el primero es el de la primera
    r.byOrder = true;
    const int skip = n == numVersions ? 1 : 0;
    if (skip == 1) r.closing[0] = 0;
    for (int v = 1; v < numVersions; ++v) if (const int i = v - 1 + skip; i < n) r.closing[(size_t) v] = i;
    if (n > numVersions) r.notes.add (T ("Hay ") + juce::String (n) + T (" cierres para ") + juce::String (numVersions - 1) + T (" versiones: comprueba cuál lleva cada una."));
    return r;
}
} // namespace txs::Versions
