#include "Identify.h"
#include "AafImport.h"
#include "ClipFormat.h"
#include "Listen.h"
#include "Intake.h"
#include "Routing.h"
#include "TrackFamily.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "ui/Text.h"
#include <juce_dsp/juce_dsp.h>

namespace txs::Identify
{
using tx::T;
using ScriptPlan::Use;

juce::String nameOf (Role r)
{
    switch (r)
    {
        case Role::totales:     return T ("Totales");
        case Role::narration:   return T ("Locución");
        case Role::original:    return T ("Totales VO");
        case Role::reference:   return T ("Locución de referencia");
        case Role::music:       return T ("Música");
        case Role::effects:     break;
    }
    return T ("Efectos");
}

juce::String nameOf (Trust t)   { return T (t == Trust::high ? "Alta" : t == Trust::medium ? "Media" : "Baja"); }

//==============================================================================
//==============================================================================
//  Pruebas que suman (0.69): el nombre, el guion, lo que dice, el idioma, como suena, los vecinos de su pista y el otro AAF
//==============================================================================
namespace
{
enum { tot, orig, ref, narr, mus, fx, numRoles };
constexpr Role roleAt[numRoles] { Role::totales, Role::original, Role::reference, Role::narration, Role::music, Role::effects };
int indexOf (Role r)    { for (int i = 0; i < numRoles; ++i) if (roleAt[i] == r) return i; return fx; }

struct Score
{
    std::array<double, numRoles> v {};
    struct Reason { int role; double points; juce::String text; };
    std::vector<Reason> reasons;

    void add (int role, double points, const juce::String& why = {})
    {
        v[(size_t) role] += points;
        if (points > 0.0 && why.isNotEmpty()) reasons.push_back ({ role, points, why });
    }

    std::array<double, numRoles> chances() const
    {
        const double top = *std::max_element (v.begin(), v.end());
        std::array<double, numRoles> p {};
        double sum = 0.0;
        for (int i = 0; i < numRoles; ++i) sum += p[(size_t) i] = std::exp (juce::jmax (-30.0, v[(size_t) i] - top));
        for (auto& x : p) x /= sum;
        return p;
    }
};

/** Voz, musica o efectos: por grupos, para lo que no distingue entre las voces. */
double groupChance (const std::array<double, numRoles>& p, int role)     { return role < mus ? p[tot] + p[orig] + p[ref] + p[narr] : p[(size_t) role]; }
} // namespace

std::optional<Role> roleInName (const juce::String& name, const WorkProfile& p)
{
    const auto w = WorkProfile::wordsOf (name);
    auto has = [&w] (std::initializer_list<const char*> list) { for (auto* x : list) for (auto& k : w) if (k.startsWith (x)) return true; return false; };
    if (w.isEmpty()) return {};
    const bool own = w.contains ("vo") || has ({ "original" }) || w.contains ("vose");
    if (has ({ "ref", "guia", "scratch" }) && has ({ "loc", "voz", "off", "narra", "guia", "scratch" })) return Role::reference;
    if (has ({ "tot", "sot", "dialog", "entrevista", "interview", "directo" })) return own ? Role::original : Role::totales;
    if (own && has ({ "audio", "version", "video", "pelicula" })) return Role::original;
    if (const auto t = p.trackFor (name, {}, AudioKind::unknown); t.isNotEmpty()) return roleOfTrack (t, p);
    return {};
}

std::vector<Decision> decide (const std::vector<Heard>& all, const ScriptPlan::Plan& plan, const juce::String& wanted)
{
    const auto totales = plan.textOf (Use::totales), narration = plan.textOf (Use::narration), spoken = plan.spokenText();
    const auto language = wanted.isNotEmpty() ? wanted : ScriptPlan::languageOf (spoken.joinIntoString (" "));
    std::vector<int> spokenUse;             // de cada linea hablada: 1, Totales
    for (auto& l : plan.lines) if (l.use != Use::silent) spokenUse.push_back (l.use == Use::totales ? 1 : 0);

    struct State { bool foreign = false, both = false, matched = false, unknownVoice = false; int line = -1; double t = 0.0, n = 0.0; juce::String fixed; };
    const size_t count = all.size();
    std::vector<Decision> r (count);
    std::vector<State> s (count);
    std::vector<Score> own (count);

    auto percent = [] (double x) { return juce::String (juce::roundToInt (x * 100.0)) + " %"; };
    auto isVoiceRole = [] (Role x) { return x == Role::totales || x == Role::narration || x == Role::original || x == Role::reference; };
    auto readAs = [] (const Heard& h) { return h.fromAaf ? ref : narr; };      // lo que se dice de Locucion en un AAF es la referencia

    // --- 1. Lo que dice cada uno por si solo
    for (size_t i = 0; i < count; ++i)
    {
        const auto& h = all[i];
        auto& q = own[i];
        q.add (indexOf (h.before), h.movedByHand ? 12.0 : 0.8, h.movedByHand ? T ("Lo pusiste tú ahí.") : juce::String());

        if (h.learned)                  q.add (indexOf (*h.learned), 9.0, T ("Ese nombre ya lo corregiste antes."));
        else if (h.byName)
        {
            const int k = indexOf (*h.byName);
            q.add (k == narr ? readAs (h) : k, 3.2, T ("Por su nombre."));
        }
        if (h.byTrack)                  q.add (indexOf (*h.byTrack) == narr ? readAs (h) : indexOf (*h.byTrack), 1.5, T ("Por el nombre de su pista en el AAF."));

        const double sureness = h.end - h.start < 0.35 ? 0.4 : 1.0;
        if (h.kind == AudioKind::music)        { q.add (mus, 2.6, T ("Suena a música.")); for (int k = tot; k <= narr; ++k) q.add (k, -1.2); q.add (fx, 0.4); }
        else if (h.kind == AudioKind::effect)  { q.add (fx, 2.0 * sureness, T ("Suena a efecto.")); q.add (mus, h.end - h.start > 6.0 ? 0.3 : -0.8); for (int k = tot; k <= narr; ++k) q.add (k, -1.0 * sureness); }
        else if (h.kind == AudioKind::voice)   { for (int k = tot; k <= narr; ++k) q.add (k, 2.0); q.add (mus, -1.5); q.add (fx, -1.5); }

        // Entre musica y efectos, lo que dura: una musica sale de un archivo largo y suena un rato; un golpe o un barrido, no
        if (const double length = h.end - h.start; h.fromAaf && h.kind != AudioKind::voice)
        {
            const double whole = juce::jmax (length, h.fileSeconds);
            if (whole < 3.0)                         { q.add (fx, 1.8, T ("Es un sonido corto.")); q.add (mus, -1.4); }
            else if (whole > 40.0)                   { q.add (mus, 1.4, T ("Es un trozo de un archivo largo.")); }
            if (length > 9.0)                        { q.add (mus, 1.2, T ("Dura mucho para ser un efecto.")); }
        }

        if (h.words.empty())
        {
            s[i].unknownVoice = h.voice;
            continue;
        }

        auto& x = s[i];
        x.t = ScriptText::found (h.words, totales);
        x.n = ScriptText::found (h.words, narration);
        const double best = juce::jmax (x.t, x.n);
        const bool brief = h.words.size() < 3, sung = h.kind == AudioKind::music;
        const bool other = language.isNotEmpty() && h.language.isNotEmpty() && h.language != language;
        const double needed = (other ? 0.75 : 0.6) + (sung && h.words.size() < 5 ? 0.2 : 0.0);

        if (best >= needed)
        {
            ScriptText::found (h.words, spoken, &x.line);
            x.matched = true;
            x.both = std::abs (x.t - x.n) < 0.12;
            const double weight = brief ? 5.0 : 8.0;
            const auto why = [&] (Role to) { return T ("Coincide con el guion en ") + nameOf (to == Role::totales ? Role::totales : Role::narration) + " (" + percent (best) + ")."; };
            q.add (mus, -3.0); q.add (fx, -3.0);
            if (x.both)          { q.add (tot, 4.0); q.add (readAs (h), 4.0); }
            else if (x.t > x.n)  q.add (tot, weight * x.t, why (Role::totales));
            else                 q.add (readAs (h), weight * x.n, why (Role::narration));
            if (! x.both) for (int k = tot; k <= narr; ++k) if (k != (x.t > x.n ? (int) tot : readAs (h))) q.add (k, -2.0);
        }
        else if (sung)              // la letra de una cancion no la saca de Musica
        {
            q.add (mus, h.words.size() >= 5 ? 1.5 : 0.5, T ("Tiene letra, pero no está en el guion: es una canción."));
        }
        else if (other && h.voice)
        {
            x.foreign = true;
            q.add (orig, 2.0); q.add (ref, 2.1); q.add (tot, -2.5); q.add (narr, -2.5);
        }
        else if (h.voice && ! brief && ! spoken.isEmpty())
        {
            // En el idioma de la sesion y fuera del guion: un total que no se ha escrito, antes que una locucion
            if (h.fromAaf) { q.add (tot, 1.2); }
            x.fixed = x.t + x.n >= 0.75 && juce::jmin (x.t, x.n) >= 0.25 ? T ("Lleva Totales y Locución juntos: puede hacer falta dividirlo.") : T ("Es voz, pero lo que dice no está en el guion.");
        }
        else if (h.voice && other) { q.add (orig, 1.0); q.add (ref, 1.0); }
    }

    // Dos sonidos de punta a punta de la pieza, a la vez, y los dos parecen musica: es la mezcla de efectos y la musica (0.72)
    {
        std::map<int, std::pair<double, double>> span;
        for (auto& h : all)
            if (h.fromAaf) { auto i = span.emplace (h.piece, std::make_pair (h.start, h.end)).first; i->second.first = juce::jmin (i->second.first, h.start); i->second.second = juce::jmax (i->second.second, h.end); }
        for (auto& [piece, at] : span)
        {
            // La musica puede haber llegado suelta, o ya unida en estereo: vale para comparar, pero solo se decide lo del montaje
            std::vector<size_t> whole;
            double calm = 1.0e9;
            const double length = at.second - at.first;
            for (size_t i = 0; i < count; ++i)
                if (const auto& h = all[i]; h.kind == AudioKind::music && h.roughness >= 0.0 && h.end - h.start > 9.0
                     && juce::jmin (h.end, at.second) - juce::jmax (h.start, at.first) > 0.8 * length && (! h.fromAaf || h.piece == piece))
                {
                    whole.push_back (i);
                    calm = juce::jmin (calm, h.roughness);
                }
            for (auto i : whole)
                if (const auto& h = all[i]; h.fromAaf && ! h.movedByHand && ! h.learned && ! h.byName && h.roughness > calm + 0.8)
                {
                    own[i].add (fx, 4.0, T ("Suena de principio a fin a la vez que la música, y es más ruidoso y entrecortado: es la mezcla de efectos."));
                    own[i].add (mus, -1.0);
                }
        }
    }

    // --- 2. En otro idioma: por su sitio
    auto shared = [&all] (size_t a, size_t b)
    {
        const double o = juce::jmin (all[a].end, all[b].end) - juce::jmax (all[a].start, all[b].start);
        return juce::jmax (0.0, o) / juce::jmax (0.05, juce::jmin (all[a].end - all[a].start, all[b].end - all[b].start));
    };
    // Un clip largo pisa a todos: lo que cuenta es cuando habla (0.72). Que parte de sus palabras cae dentro de esos clips
    auto speaksIn = [&all] (size_t i, const std::vector<size_t>& others)
    {
        double said = 0.0, in = 0.0;
        for (auto& w : all[i].words)
        {
            const double a = all[i].start + w.start, z = juce::jmin (all[i].start + w.end, a + 0.5);        // la ultima palabra antes de una pausa dura hasta la siguiente
            said += juce::jmax (0.0, z - a);
            double most = 0.0;
            for (auto k : others) most = juce::jmax (most, juce::jmin (z, all[k].end) - juce::jmax (a, all[k].start));
            in += juce::jmax (0.0, most);
        }
        return said > 0.0 ? in / said : 0.0;
    };
    std::vector<size_t> open;
    std::vector<int> partners (count, -1);
    std::vector<bool> firm (count, false);

    for (size_t i = 0; i < count; ++i)
    {
        if (! s[i].foreign) continue;
        double overT = 0.0, overN = 0.0;
        int partner = -1;
        for (size_t k = 0; k < count; ++k)
        {
            if (k == i || s[k].foreign || s[k].line < 0) continue;
            const double o = shared (i, k);
            const bool total = s[k].t > s[k].n;
            if (total && o > overT)  { overT = o; partner = (int) k; }
            if (! total) overN = juce::jmax (overN, o);
        }

        const auto said = T ("Voz en otro idioma (") + all[i].language + ")";

        // Mas larga que el Total con el que va: si habla en los huecos, no es su version original
        if (overT >= 0.5 && partner >= 0 && all[i].end - all[i].start > 1.6 * (all[(size_t) partner].end - all[(size_t) partner].start) && all[i].words.size() >= 3)
        {
            std::vector<size_t> totals;
            for (size_t k = 0; k < count; ++k) if (k != i && ! s[k].foreign && s[k].line >= 0 && s[k].t > s[k].n) totals.push_back (k);
            if (const double with = speaksIn (i, totals); with < 0.4)
            {
                firm[i] = with < 0.2;
                own[i].add (ref, 7.0, said + T (", y habla en los huecos de los Totales."));
                continue;
            }
        }
        if (overT >= 0.5 && overT > overN + 0.2)
        {
            partners[i] = partner;
            firm[i] = overT >= 0.7;
            own[i].add (orig, 7.0, said + T (", a la vez que un Total doblado."));
            continue;
        }
        if (overN >= 0.5 && overN > overT + 0.2)
        {
            firm[i] = overN >= 0.7;
            own[i].add (ref, 7.0, said + T (", donde va la Locución."));
            continue;
        }

        // Entre la voz reconocida de antes y la de despues: que pide el guion en medio
        int before = -1, after = -1;
        double tb = -1.0e9, ta = 1.0e9;
        for (size_t k = 0; k < count; ++k)
        {
            if (s[k].line < 0 || s[k].foreign) continue;
            const double middle = (all[i].start + all[i].end) * 0.5, m = (all[k].start + all[k].end) * 0.5;
            if (all[k].piece != all[i].piece) continue;
            if (m <= middle && m > tb && middle - m < 40.0) { tb = m; before = s[k].line; }
            if (m > middle && m < ta && m - middle < 40.0)  { ta = m; after = s[k].line; }
        }

        int mostly = -1;                    // 1 Totales, 0 Locucion, 2 de las dos
        auto look = [&] (int from, int to) { for (int x = juce::jmax (0, from); x < juce::jmin (to, (int) spokenUse.size()); ++x) mostly = mostly < 0 || mostly == spokenUse[(size_t) x] ? spokenUse[(size_t) x] : 2; };
        if (before >= 0 && after > before + 1) look (before + 1, after);
        else if (before < 0 && after > 0)      look (after - 1, after);
        else if (before >= 0 && after < 0)     look (before + 1, before + 2);

        if (mostly == 0 || mostly == 1)
        {
            own[i].add (mostly == 1 ? orig : ref, 3.0, said + T (", en el sitio donde el guion pone ") + T (mostly == 1 ? "Totales." : "Locución."));
            continue;
        }

        // Si los Totales de esta pieza estan todos en el idioma de la sesion, una voz en otro que no va con ninguno es la referencia
        bool dubbed = false, alone = true;
        for (size_t k = 0; k < count; ++k)
            if (k != i && all[k].piece == all[i].piece)
            {
                dubbed = dubbed || (s[k].matched && s[k].t > s[k].n);
                alone = alone && ! (all[k].voice && shared (i, k) > 0.2);
            }
        if (dubbed && alone && all[i].fromAaf)
        {
            own[i].add (ref, 2.4, said + T (" y sin un Total doblado a la vez."));
            continue;
        }
        open.push_back (i);
    }

    // Todo en otro idioma: si hay tantos clips como lineas habladas de una pieza, van en su orden
    if (! open.empty())
    {
        std::map<int, std::vector<size_t>> perPiece;
        for (size_t i = 0; i < count; ++i) if (s[i].foreign) perPiece[all[i].piece].push_back (i);

        for (auto& [piece, order] : perPiece)
        {
            std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return all[a].start < all[b].start; });
            if (! std::all_of (order.begin(), order.end(), [&] (size_t i) { return std::find (open.begin(), open.end(), i) != open.end(); })) continue;

            std::set<std::pair<int, int>> tried;
            for (auto& first : plan.lines)
            {
                if (first.use == Use::silent || ! tried.insert ({ first.seconds, first.version }).second) continue;
                std::vector<int> uses;
                for (auto& l : plan.lines)
                    if (l.use != Use::silent && l.seconds == first.seconds && (l.version == first.version || l.version == 0 || first.version == 0)) uses.push_back (l.use == Use::totales ? 1 : 0);
                if (uses.empty() || order.size() != uses.size()) continue;

                for (size_t k = 0; k < order.size(); ++k)
                    own[order[k]].add (uses[k] == 1 ? orig : ref, 3.0, T ("Voz en otro idioma (") + all[order[k]].language + T ("): hay tantas como líneas del guion, y por orden le toca ") + T (uses[k] == 1 ? "Totales." : "Locución."));
                open.erase (std::remove_if (open.begin(), open.end(), [&] (size_t i) { return std::find (order.begin(), order.end(), i) != order.end(); }), open.end());
                break;
            }
        }
    }
    for (auto i : open) s[i].fixed = T ("Voz en otro idioma (") + all[i].language + T ("). Su sitio no aclara si es Totales VO o locución de referencia.");

    // --- 3. Lo que ayudan los demas: los vecinos de su pista, su mismo archivo y lo que pasa en el otro AAF
    std::map<juce::String, std::vector<size_t>> lanes, files, names;

    // El programa de montaje puede llamar igual a todo: si dos archivos distintos con ese nombre suenan a la vez, el nombre no dice nada
    std::set<juce::String> vague;
    for (size_t i = 0; i < count; ++i)
        for (size_t k = i + 1; k < count; ++k)
            if (all[i].source.isNotEmpty() && all[i].source == all[k].source && all[i].piece == all[k].piece && all[i].file != all[k].file && all[i].lane != all[k].lane
                 && shared (i, k) > 0.2) vague.insert (all[i].source);
    std::vector<juce::String> plainWords (count);
    for (size_t i = 0; i < count; ++i)
    {
        if (all[i].lane.isNotEmpty()) lanes[all[i].lane].push_back (i);
        if (all[i].file.isNotEmpty()) files[juce::File::createLegalFileName (all[i].source.isNotEmpty() && vague.count (all[i].source) == 0 ? all[i].source : all[i].file).toLowerCase()].push_back (i);
        for (auto& w : all[i].words) plainWords[i] << ScriptText::simple (w.text);
        if (plainWords[i].length() > 12) names[plainWords[i]].push_back (i);
    }
    for (auto& [k, l] : lanes) std::sort (l.begin(), l.end(), [&] (size_t a, size_t b) { return all[a].start < all[b].start; });

    std::vector<std::array<double, numRoles>> p (count);
    for (size_t i = 0; i < count; ++i) p[i] = own[i].chances();
    auto now = own;

    for (int round = 0; round < 3; ++round)
    {
        now = own;
        for (auto& [key, l] : lanes)
        {
            if (l.size() < 2) continue;
            for (size_t k = 0; k < l.size(); ++k)
            {
                // Una pista mezclada no dice nada de lo que hay en ella: cuenta lo de acuerdo que estan los demas
                std::array<double, numRoles> mean {};
                for (size_t o = 0; o < l.size(); ++o) if (o != k) for (int j = 0; j < numRoles; ++j) mean[(size_t) j] += p[l[o]][(size_t) j] / (double) (l.size() - 1);
                double purity = 0.0;
                for (int j = 0; j < numRoles; ++j) purity = juce::jmax (purity, mean[(size_t) j]);
                const double weight = juce::jlimit (0.0, 1.0, (purity - 0.45) / 0.5) * juce::jmin (1.0, 0.5 + 0.25 * (double) (l.size() - 1));
                for (int j = 0; j < numRoles; ++j) now[l[k]].add (j, 1.6 * weight * (mean[(size_t) j] - 0.2), T ("Va con los demás de su pista."));
            }
        }
        for (auto& [key, l] : files)
            for (size_t k = 0; k < l.size() && l.size() > 1; ++k)
                for (int j = 0; j < numRoles; ++j)
                {
                    double most = 0.0; bool elsewhere = false;
                    for (auto o : l) if (o != l[k]) if (const double c = groupChance (p[o], j); c > most) { most = c; elsewhere = all[o].piece != all[l[k]].piece; }
                    now[l[k]].add (j, 2.2 * (most - 0.33), elsewhere ? T ("El mismo audio está más claro en el otro AAF.") : T ("Otros trozos del mismo archivo lo son."));
                }
        for (auto& [key, l] : names)        // dicen lo mismo, palabra por palabra
            for (size_t k = 0; k < l.size() && l.size() > 1; ++k)
                for (int j = 0; j < numRoles; ++j)
                {
                    double most = 0.0;
                    for (auto o : l) if (o != l[k]) most = juce::jmax (most, p[o][(size_t) j]);
                    now[l[k]].add (j, 2.0 * (most - 0.33), T ("Dice lo mismo que otro que está más claro."));
                }
        for (auto i : open)                 // la voz que se repite ayuda, pero no es prueba
            for (size_t k = 0; k < count; ++k)
            {
                if (k == i || ! s[k].foreign || std::find (open.begin(), open.end(), k) != open.end()) continue;
                const bool sameFile = all[k].file == all[i].file && all[i].file.isNotEmpty();
                const bool samePitch = all[k].pitch > 0.0 && all[i].pitch > 0.0 && std::abs (std::log2 (all[k].pitch / all[i].pitch)) < 0.08;
                if (sameFile || samePitch) for (int j : { (int) orig, (int) ref }) now[i].add (j, 0.5 * p[k][(size_t) j], T ("Se parece a otra voz que lo es."));
            }
        for (size_t i = 0; i < count; ++i) p[i] = now[i].chances();
    }

    // --- 4. El veredicto, con su porque
    for (size_t i = 0; i < count; ++i)
    {
        const auto& h = all[i];
        auto& d = r[i];
        const auto& q = now[i];
        int best = 0;
        for (int k = 1; k < numRoles; ++k) if (q.v[(size_t) k] > q.v[(size_t) best] + 1.0e-9) best = k;
        double second = -1.0e9;
        for (int k = 0; k < numRoles; ++k) if (k != best && ! (best == ref && k == narr && h.fromAaf)) second = juce::jmax (second, q.v[(size_t) k]);
        const double margin = q.v[(size_t) best] - second;

        const bool strange = ! h.fromAaf && ! h.voice;         // musica o efectos que ha ordenado el usuario: no se tocan
        d.role = strange || (s[i].unknownVoice && ! h.fromAaf) ? h.before : roleAt[best];
        if (d.role == Role::narration && h.fromAaf && h.byName != Role::narration && ! h.movedByHand) d.role = Role::reference;
        d.trust = margin >= 3.5 ? Trust::high : margin >= 1.5 ? Trust::medium : Trust::low;
        d.partner = d.role == Role::original ? partners[i] : -1;

        if (strange) { d.trust = Trust::medium; d.why = T ("Por su nombre y por cómo suena, como siempre."); continue; }

        std::vector<Score::Reason> why;
        for (auto& x : q.reasons) if (roleAt[x.role] == d.role) why.push_back (x);
        std::stable_sort (why.begin(), why.end(), [] (auto& a, auto& b) { return a.points > b.points; });
        juce::StringArray text;
        for (auto& x : why) if (text.size() < 2 && x.points > 0.35) text.addIfNotAlreadyThere (x.text);
        d.why = text.joinIntoString (" ");

        if (s[i].both)                                      { d.trust = Trust::low; d.why = T ("Lo que dice está igual en Totales y en Locución."); }
        else if (s[i].foreign)
        {
            // Entre VO y referencia solo es seguro si va a la vez que algo reconocido
            if (std::find (open.begin(), open.end(), i) != open.end())  { d.trust = juce::jmin (d.trust, margin >= 2.5 ? Trust::medium : Trust::low); d.why = s[i].fixed + (text.isEmpty() ? juce::String() : " " + d.why); }
            else if (! firm[i] && ! h.byName && ! h.learned)            d.trust = Trust::medium;
        }
        else if (s[i].fixed.isNotEmpty())                   { d.trust = h.learned || h.byName ? juce::jmin (d.trust, Trust::medium) : Trust::low; d.why = s[i].fixed + (text.isEmpty() ? juce::String() : " " + d.why); }
        else if (s[i].unknownVoice)                         { d.trust = Trust::low; d.why = h.listened ? T ("Parece voz, pero no se entiende nada.") : T ("Parece voz y no se ha podido escuchar."); }
        else if (! isVoiceRole (d.role) && ! h.learned && ! h.byName && ! h.movedByHand)   d.trust = juce::jmin (d.trust, Trust::medium);      // solo de oido, nunca es seguro
        else if (s[i].matched && h.words.size() < 3)        d.trust = juce::jmin (d.trust, Trust::medium);
        if (d.why.isEmpty())                                d.why = T ("No hay nada claro que lo diga.");
    }

    // Una referencia limpia, en el idioma de la sesion y con todas las lineas: podria ser la definitiva. No se decide
    if (! narration.isEmpty())
    {
        std::map<int, std::vector<size_t>> perPiece;
        for (size_t i = 0; i < count; ++i)
            if (r[i].role == Role::reference && all[i].fromAaf && s[i].matched && ! (language.isNotEmpty() && all[i].language.isNotEmpty() && all[i].language != language)) perPiece[all[i].piece].push_back (i);
        for (auto& [piece, l] : perPiece)
        {
            int clean = 0; double close = 0.0;
            for (auto i : l) { clean += all[i].cleanDb >= 45.0 ? 1 : 0; close += s[i].n / (double) l.size(); }
            if (l.size() < 2 || clean * 10 < (int) l.size() * 8 || close < 0.9) continue;
            for (auto i : l) { r[i].trust = Trust::low; r[i].why = T ("Dice la Locución del guion y está grabada con mucha calidad: podría ser la definitiva. Si lo es, cámbiala a Locución."); }
        }
    }

    // Una referencia y los VO, callados hasta saber mas (en una pista de «Solo escucha» la referencia suena: put)
    for (auto& d : r) d.mute = d.role == Role::reference || d.role == Role::original;
    return r;
}

//==============================================================================
std::vector<float> readMono (const juce::File& f, double start, double length)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->sampleRate <= 0.0 || length <= 0.0) return {};

    const double ratio = r->sampleRate / 16000.0;
    const int n = (int) (length * 16000.0), in = (int) (n * ratio) + 8;
    juce::AudioBuffer<float> b (2, in);
    b.clear();
    r->read (&b, 0, in, (juce::int64) (start * r->sampleRate), true, true);
    auto* x = b.getWritePointer (0);
    juce::FloatVectorOperations::add (x, b.getReadPointer (1), in);
    juce::FloatVectorOperations::multiply (x, 0.5f, in);
    if (ratio > 1.0)
        for (int k = 0; k < 2; ++k)
        {
            juce::IIRFilter low;
            low.setCoefficients (juce::IIRCoefficients::makeLowPass (r->sampleRate, 6500.0));
            low.processSamples (x, in);
        }

    std::vector<float> out ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double p = i * ratio;
        const int k = (int) p;
        out[(size_t) i] = x[k] + (x[k + 1] - x[k]) * (float) (p - k);
    }
    return out;
}

double pitchOf (const std::vector<float>& x, double rate)
{
    const int size = (int) (rate * 0.04), step = (int) juce::jmax (rate * 0.02, (double) x.size() / 200.0), low = (int) (rate / 400.0), high = (int) (rate / 70.0);
    std::vector<double> found;

    for (size_t at = 0; at + (size_t) (size + high) < x.size(); at += (size_t) step)
    {
        double e0 = 0.0;
        for (int i = 0; i < size; ++i) e0 += x[at + (size_t) i] * x[at + (size_t) i];
        if (e0 / size < 1.0e-5) continue;
        double best = 0.0;
        int lag = 0;
        for (int k = low; k <= high; ++k)
        {
            double c = 0.0, e = 0.0;
            for (int i = 0; i < size; i += 2) { c += x[at + (size_t) i] * x[at + (size_t) (i + k)]; e += x[at + (size_t) (i + k)] * x[at + (size_t) (i + k)]; }
            const double v = 2.0 * c / std::sqrt (e0 * 2.0 * e + 1.0e-12);
            if (v > best * 1.05) { best = v; lag = k; }     // a igualdad, el mas corto: no la octava de abajo
        }
        if (best > 0.6 && lag > low) found.push_back (rate / lag);
    }

    if (found.size() < 8) return 0.0;
    std::nth_element (found.begin(), found.begin() + (std::ptrdiff_t) (found.size() / 2), found.end());
    return found[found.size() / 2];
}

double cleanlinessOf (const std::vector<float>& x, double rate)
{
    // Lo fuerte frente a lo que queda en las pausas
    const size_t hop = (size_t) (rate * 0.02);
    std::vector<double> level;
    for (size_t i = 0; i + hop <= x.size(); i += hop)
    {
        double e = 1.0e-12;
        for (size_t k = i; k < i + hop; ++k) e += x[k] * x[k];
        level.push_back (10.0 * std::log10 (e / (double) hop));
    }
    if (level.size() < 20) return 0.0;
    std::sort (level.begin(), level.end());
    return level[level.size() * 9 / 10] - level[level.size() / 20];
}

Blend blendOf (const std::vector<float>& mix, const std::vector<float>& inside, double rate, const std::function<bool()>& stop)
{
    Blend b;
    const size_t n = juce::jmin (mix.size(), inside.size(), (size_t) (rate * 30.0));
    if (n < (size_t) (rate * 0.7)) return b;            // demasiado corto para saberlo

    double ei = 0.0, em = 0.0;
    for (size_t i = 0; i < n; ++i) { ei += inside[i] * inside[i]; em += mix[i] * mix[i]; }
    if (ei / (double) n < 1.0e-8 || em / (double) n < 1.0e-8) return b;

    int order = 1;
    while (((size_t) 1 << order) < n * 2) ++order;
    const size_t size = (size_t) 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> a (size * 2, 0.0f), c (size * 2, 0.0f);
    std::copy_n (mix.begin(), n, a.begin());
    std::copy_n (inside.begin(), n, c.begin());
    fft.performRealOnlyForwardTransform (a.data());
    if (stop && stop()) return b;
    fft.performRealOnlyForwardTransform (c.data());

    // Correlacion con el espectro igualado: si va dentro, un pico muy fino en su sitio
    const size_t from = (size_t) (150.0 / rate * (double) size), to = (size_t) (5000.0 / rate * (double) size);
    std::vector<float> x (size * 2, 0.0f);
    for (size_t k = from; k < juce::jmin (to, size / 2); ++k)
    {
        const std::complex<float> m (a[k * 2], a[k * 2 + 1]), v (c[k * 2], c[k * 2 + 1]);
        const auto z = m * std::conj (v);
        const float w = std::abs (z);
        if (w < 1.0e-20f) continue;
        const auto u = z / w;
        x[k * 2] = u.real(); x[k * 2 + 1] = u.imag();
        x[(size - k) * 2] = u.real(); x[(size - k) * 2 + 1] = -u.imag();
    }
    fft.performRealOnlyInverseTransform (x.data());

    const int reach = (int) (rate * 0.5);
    double sum = 0.0;
    float peak = 0.0f;
    int lag = 0;
    for (int k = -reach; k <= reach; ++k)
    {
        const float v = x[(size_t) ((k + (int) size) % (int) size)];
        sum += v * v;
        if (v > peak) { peak = v; lag = k; }
    }
    b.clarity = peak / std::sqrt (sum / (2 * reach + 1) + 1.0e-30);

    // Y a que nivel va
    double cross = 0.0, own = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const auto j = (std::ptrdiff_t) i + lag;
        if (j < 0 || j >= (std::ptrdiff_t) n) continue;
        cross += mix[(size_t) j] * inside[i];
        own += inside[i] * inside[i];
    }
    b.level = juce::Decibels::gainToDecibels (cross / juce::jmax (1.0e-12, own), -100.0);
    b.state = b.clarity > 9.0 && b.level > -30.0 ? Blend::State::yes : b.clarity < 6.5 ? Blend::State::no : Blend::State::doubt;
    return b;
}

//==============================================================================
Role roleOfTrack (const juce::String& track, const WorkProfile& p)
{
    const auto w = WorkProfile::wordsOf (track);
    auto has = [&w] (std::initializer_list<const char*> list) { for (auto* x : list) for (auto& k : w) if (k.startsWith (x)) return true; return false; };

    if (has ({ "ref", "guia", "scratch" }) && ! has ({ "mus" })) return Role::reference;
    if (has ({ "mus" })) return Role::music;                    // «Música sin ducking», «Mús. original»
    if (has ({ "tot", "sot", "dialog", "entrevista", "directo" }))
        return w.contains ("vo") || w.contains ("original") ? Role::original : Role::totales;
    if (has ({ "loc", "narra", "voz" }) || w.contains ("off") || w.contains ("vo")) return Role::narration;

    for (int n = 0; n < 2; ++n)
        if (auto* d = p.find (n == 0 ? track : track.trimCharactersAtEnd ("0123456789 ")))
            return d->kind == AudioKind::music ? Role::music : d->kind == AudioKind::voice ? Role::narration : Role::effects;

    return has ({ "mus", "bso", "tema", "sintonia" }) ? Role::music : Role::effects;
}

juce::String trackFor (Role r, const WorkProfile& p)
{
    for (auto& d : p.destinations) if (roleOfTrack (d.track, p) == r) return d.track;
    return r == Role::reference ? T ("Loc referencia") : nameOf (r);
}

static const juce::Identifier mutedId ("txIdentifiedMute"), gainId ("txIdentifiedGain");

static juce::Result put (te::Edit& e, Entry& x, const WorkProfile& p)
{
    auto* clip = dynamic_cast<te::AudioClipBase*> (te::findClipForID (e, x.clip));
    if (clip == nullptr) return juce::Result::fail (T ("El clip ya no está."));
    auto* from = dynamic_cast<te::AudioTrack*> (clip->getTrack());
    if (from == nullptr) return juce::Result::fail (T ("El clip ya no está."));
    auto* um = &e.getUndoManager();
    const auto to = trackFor (x.decision.role, p);
    const double a = clip->getPosition().getStart().inSeconds(), z = clip->getPosition().getEnd().inSeconds();
    const auto family = TrackFamily::of (e, to);

    if (! family.contains (from))
    {
        te::AudioTrack* target = nullptr;
        for (auto* t : family)
        {
            bool free = target == nullptr;
            for (auto* k : t->getClips())
            {
                // Solo se pisan lo que dura un fundido cruzado
                const double ka = k->getPosition().getStart().inSeconds(), kz = k->getPosition().getEnd().inSeconds();
                const double over = juce::jmin (z, kz) - juce::jmax (a, ka);
                if (over <= 0.0005) continue;
                auto* w = dynamic_cast<te::AudioClipBase*> (k);
                const bool crossed = w != nullptr && ((ka < a && kz < z && over <= juce::jmax (w->getFadeOut().inSeconds(), clip->getFadeIn().inSeconds()) + 0.0005)
                                                      || (ka > a && kz > z && over <= juce::jmax (w->getFadeIn().inSeconds(), clip->getFadeOut().inSeconds()) + 0.0005));
                free = free && crossed;
            }
            if (free) target = t;
        }

        const bool fresh = target == nullptr;
        if (fresh)
        {
            const auto* d = p.find (to);
            target = TrackHelpers::addAudioTrack (e, TrackHelpers::isStereo (*from), TrackFamily::nextName (e, to), d != nullptr ? juce::Colour (d->colour) : juce::Colour());
        }
        if (target == nullptr) return juce::Result::fail (T ("No se puede crear la pista."));
        if (fresh && x.decision.role == Role::reference) Routing::setOutput (*target, { Routing::Output::Type::listen, {}, {} });
        if (fresh) TrackFamily::settle (*target, to);
        const auto r = ClipFormat::move ({ { clip, target } });
        if (r.failed()) { if (fresh) e.deleteTrack (target); return r; }
        clip->state.setProperty (Aaf::sortedToId, to, um);

        // Se quita la pista vacia de los audios sin usar (en naranja y en Mute, puesta por Studio para el). Una del usuario, nunca
        if (from->isMuted (false) && from->getClips().isEmpty() && from->getColour() == Intake::spareColour
             && TrackHelpers::getInserts (from->pluginList).isEmpty() && Routing::getSends (*from).isEmpty()) e.deleteTrack (from);
    }

    // En una pista «Solo escucha» se oye para sincronizar y no llega a la mezcla; en una «Sin salida» no suena: no hace falta callar el clip
    if (auto* at = dynamic_cast<te::AudioTrack*> (clip->getTrack()); at != nullptr && x.decision.role == Role::reference) x.decision.mute = ! Routing::isNoOutput (*at) && ! Listen::is (*at);

    // El silencio y el nivel que ponemos nosotros se pueden quitar luego; los del usuario no se tocan
    const bool ours = clip->state[mutedId];
    if (x.decision.mute && ! clip->isMuted()) { clip->setMuted (true); clip->state.setProperty (mutedId, true, um); }
    else if (! x.decision.mute && ours)       { clip->setMuted (false); clip->state.removeProperty (mutedId, um); }

    // Si el fader de la pista ya baja la version original (Totales VO), no se baja dos veces
    if (auto* at = dynamic_cast<te::AudioTrack*> (clip->getTrack()); at != nullptr && x.decision.gainDb < 0.0f && TrackFamily::isLowered (*at)) x.decision.gainDb = 0.0f;
    const float was = clip->state[gainId];
    if (std::abs (was - x.decision.gainDb) > 0.001f)
    {
        clip->setGainDB (clip->getGainDB() - was + x.decision.gainDb);
        if (x.decision.gainDb != 0.0f) clip->state.setProperty (gainId, x.decision.gainDb, um); else clip->state.removeProperty (gainId, um);
    }
    return juce::Result::ok();
}

static std::set<const void*>& pending()     { static std::set<const void*> s; return s; }       // solo desde el hilo principal
bool isPending()                            { return ! pending().empty(); }
void setPending (const void* who, bool on)  { if (on) pending().insert (who); else pending().erase (who); }

int keepTouched (te::Edit& e, std::vector<Entry>& all, const WorkProfile& p)
{
    std::set<juce::uint64> known;
    for (auto& x : all) known.insert (x.clip.getRawID());
    // Clips que no estaban al empezar: si llevan el mismo audio, son copias (las demas versiones ya montadas)
    std::set<juce::String> copied;
    for (auto* t : te::getAudioTracks (e))
        for (auto* c : t->getClips())
            if (dynamic_cast<te::AudioClipBase*> (c) != nullptr && known.count (c->itemID.getRawID()) == 0) copied.insert (ClipFormat::ownFile (*c).getFullPathName().toLowerCase());

    int n = 0;
    for (auto& x : all)
    {
        auto* c = te::findClipForID (e, x.clip);
        if (c == nullptr || c->getTrack() == nullptr || ! x.heard.track.isValid()) continue;
        const bool moved = c->getTrack()->itemID != x.heard.track || std::abs (c->getPosition().getStart().inSeconds() - x.heard.start) > 0.0005;
        const bool copy = copied.count (ClipFormat::ownFile (*c).getFullPathName().toLowerCase()) > 0;
        if (! moved && ! copy) continue;
        const auto here = roleOfTrack (c->getTrack()->getName(), p);
        if (here == x.decision.role) continue;              // ya esta donde tocaba
        x.keep = true;
        x.decision = { here, Trust::medium, moved ? T ("Lo has movido mientras se escuchaba: se queda donde está.") : T ("Ya estaba copiado en otra versión al acabar de escuchar: se queda donde está, igual que su copia."), c->isMuted(), -1, 0.0f };
        ++n;
    }
    return n;
}

juce::StringArray apply (te::Edit& e, std::vector<Entry>& all, const WorkProfile& p)
{
    juce::StringArray problems;
    for (auto& x : all)
        if (! x.keep && (x.heard.voice || (x.heard.fromAaf && x.decision.role != x.heard.before)))      // la musica y los efectos que ha puesto el usuario se quedan como estan
            if (const auto r = put (e, x, p); r.failed()) problems.add (x.heard.name + ": " + r.getErrorMessage());

    // Las pistas que creo el reparto y se han quedado vacias
    for (auto* t : te::getAudioTracks (e))
        if (t->state[Aaf::madeId] && t->getClips().isEmpty() && TrackHelpers::getInserts (t->pluginList).isEmpty() && Routing::getSends (*t).isEmpty()) e.deleteTrack (t);
    return problems;

}

juce::Result change (te::Edit& e, Entry& x, Role role, const WorkProfile& p)
{
    auto was = x.decision;
    x.decision.role = role;
    x.decision.mute = role == Role::reference;
    x.decision.gainDb = role == Role::original ? was.gainDb : 0.0f;
    if (role == Role::original && was.role != Role::original) x.decision.mute = true;
    x.decision.trust = Trust::high;
    x.decision.why = T ("Lo has elegido tú.");
    const auto r = put (e, x, p);
    if (r.failed()) x.decision = was;
    return r;
}

juce::String report (te::Edit& e, const std::vector<Entry>& all)
{
    juce::String s;
    for (auto& x : all)
        s << SessionTc::format (e, x.heard.start) << "  " << x.heard.name << T (" → ") << nameOf (x.decision.role) << T (" · seguridad ") << nameOf (x.decision.trust).toLowerCase()
          << (x.decision.mute ? T (" · en Mute") : x.decision.role == Role::reference ? T (" · Solo escucha") : juce::String()) << " · " << x.decision.why << "\n";
    return s;
}

//==============================================================================
Listener::Listener() : Thread ("Identificar audios") {}

Listener::~Listener()
{
    onFinish = nullptr;
    setPending (this, false);
    cancel();
    stopThread (15000);
    cancelPendingUpdate();
}

void Listener::cancel()
{
    cancelled = true;
    signalThreadShouldExit();
    transcriber.cancel();
}

double Listener::getProgress() const    { return step == Step::words ? 0.1 + 0.8 * transcriber.getProgress() : step == Step::kinds ? 0.1 * progress : 0.9 + 0.1 * progress; }
juce::String Listener::getStage() const { return step == Step::words ? transcriber.getStage() : T (step == Step::kinds ? "Buscando qué clips son voz…" : "Comprobando si la VO ya va mezclada…"); }

juce::Result Listener::start (te::Edit& e, const Transcriber::Tools& t, const ScriptPlan::Plan& p, const WorkProfile& profile, const juce::String& lang, const std::set<juce::uint64>& only)
{
    if (running)            return juce::Result::fail (T ("Ya se están identificando los audios."));
    if (! t.isValid())      return juce::Result::fail (T ("Falta la transcripción: instala «Transcripción para TxSound Studio»."));
    if (p.isEmpty())        return juce::Result::fail (T ("Hace falta un guion para saber qué es cada voz."));

    edit = e.getWeakRef();
    tools = t;
    plan = p;
    language = lang;
    underDub = profile.originalUnderDub;
    items.clear();
    decisions.clear();
    juce::StringArray pieces;

    for (auto* track : te::getAudioTracks (e))
        for (auto* c : track->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && (only.empty() || only.count (c->itemID.getRawID()) > 0))
            {
                Item i;
                i.file = ClipFormat::ownFile (*a);
                const auto pos = a->getPosition();
                const double speed = a->getSpeedRatio();
                i.heard.clip = c->itemID;
                i.heard.track = track->itemID;
                i.heard.name = c->getName();
                i.heard.file = i.file.getFullPathName();
                i.heard.start = pos.getStart().inSeconds();
                i.heard.end = pos.getEnd().inSeconds();
                i.heard.before = roleOfTrack (track->getName(), profile);
                i.offset = pos.getOffset().inSeconds() * speed;
                i.length = pos.getLength().inSeconds() * speed;
                i.gain = juce::Decibels::decibelsToGain (a->getGainDB());
                i.named = i.heard.before != Role::music && i.heard.before != Role::effects;
                // Del reparto de un AAF: con que nombre venia, de que pista y de que AAF
                if (const auto was = c->state[Aaf::sortedAsId].toString(); was.isNotEmpty())
                {
                    const auto from = juce::StringArray::fromTokens (c->state[Aaf::sortedFromId].toString(), "\t", {});
                    i.heard.fromAaf = from[2] != "-";                      // audios sueltos: no son de un montaje
                    i.heard.source = from[3];
                    i.heard.lane = from[0] + "\t" + from[1];
                    if (! pieces.contains (from[0])) pieces.add (from[0]);
                    i.heard.piece = pieces.indexOf (from[0]);
                    const auto words = WorkProfile::wordsOf (was).joinIntoString (" ");
                    if (auto l = profile.learned.find (words); l != profile.learned.end()) i.heard.learned = roleOfTrack (l->second, profile);
                    else i.heard.byName = roleInName (was, profile);
                    if (! i.heard.byName && ! i.heard.learned) i.heard.byName = roleInName (from[3], profile);
                    i.heard.byTrack = roleInName (from[2], profile);
                    // Lo que ya se ha cambiado de pista a mano manda
                    const auto here = track->getName().trim().trimCharactersAtEnd ("0123456789").trim(), then = c->state[Aaf::sortedToId].toString();
                    i.heard.movedByHand = then.isNotEmpty() && ! here.equalsIgnoreCase (then) && ! track->state[Aaf::sortedToId].toString().equalsIgnoreCase (then);
                }
                items.push_back (std::move (i));
            }

    if (items.empty())      return juce::Result::fail (T ("No hay audio en la sesión."));
    cancelled = false;
    running = true;
    setPending (this, true);
    step = Step::kinds;
    progress = 0.0;
    startThread (juce::Thread::Priority::low);
    return juce::Result::ok();
}

void Listener::run()
{
    if (step == Step::kinds)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (size_t i = 0; i < items.size() && ! threadShouldExit(); ++i)
        {
            auto& x = items[i];
            if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (x.file) }; r != nullptr && x.length > 0.25)
            {
                const auto sounds = listenTo (*r, x.offset, x.length, [this] { return threadShouldExit(); });
                const auto kind = kindOf (sounds);
                x.heard.roughness = 20.0 * sounds.flat + 5.0 * sounds.pauses + juce::jmin (30.0f, sounds.glide) / 30.0;
                // Lo que ya estaba con las voces se escucha siempre; lo demas, solo si suena a voz
                x.heard.kind = kind;
                x.heard.fileSeconds = (double) r->lengthInSamples / r->sampleRate;
                x.heard.voice = kind == AudioKind::voice || (x.named && kind != AudioKind::music);
                // Una voz con musica debajo suena a musica, y una muy corta, a efecto: se escuchan tambien, salvo que su nombre ya lo diga
                const auto says = x.heard.learned ? x.heard.learned : x.heard.byName;
                x.transcribe = x.heard.voice || (x.heard.fromAaf && ! (says && (*says == Role::music || *says == Role::effects)) && x.length > 0.8);
                if (x.heard.voice)
                {
                    const auto sound = readMono (x.file, x.offset, juce::jmin (12.0, x.length));
                    x.heard.pitch = pitchOf (sound, 16000.0);
                    x.heard.cleanDb = cleanlinessOf (sound, 16000.0);
                }

            }
            progress = (double) (i + 1) / (double) items.size();
        }
    }
    else
    {
        for (size_t i = 0; i < items.size() && ! threadShouldExit(); ++i)
        {
            progress = (double) i / (double) items.size();
            auto& d = decisions[i];
            if (d.role != Role::original) continue;
            if (d.partner < 0)
            {
                d.why << T (" No hay doblaje a la vez con el que compararlo: en Mute.");
                continue;
            }

            const auto &vo = items[i], &dub = items[(size_t) d.partner];
            // blendOf mira 30 s: leer mas solo gasta memoria (una hora de entrevista, mas de 1 GB)
            const double a = juce::jmax (vo.heard.start, dub.heard.start), z = juce::jmin (vo.heard.end, dub.heard.end, a + 30.0);
            const auto r = blendOf (readMono (dub.file, dub.offset + a - dub.heard.start, z - a), readMono (vo.file, vo.offset + a - vo.heard.start, z - a), 16000.0, [this] { return threadShouldExit(); });

            if (r.state == Blend::State::yes)
                d.why << T (" Ya va mezclado por debajo del doblaje: en Mute, para no doblarlo.");
            else if (r.state == Blend::State::no)
            {
                d.mute = false;
                d.gainDb = underDub;
                d.why << T (" No va mezclado en el doblaje: se pone por debajo, a ") << juce::String (underDub, 0) << " dB.";
            }
            else
            {
                d.trust = juce::jmin (d.trust, Trust::medium);
                d.why << T (" No está claro si ya va mezclado en el doblaje: en Mute. Escúchalo.");
            }
        }
    }
    triggerAsyncUpdate();
}

void Listener::handleAsyncUpdate()
{
    stopThread (15000);
    if (cancelled) return finish (juce::Result::fail (T ("Identificación cancelada. Los audios se quedan como estaban.")));
    if (step == Step::blends) return finish (juce::Result::ok());

    step = Step::words;
    progress = 0.0;
    juce::Array<Transcriber::Source> sources;
    for (auto& i : items) if (i.transcribe) sources.add ({ {}, i.heard.name, {}, i.heard.clip });
    if (sources.isEmpty()) return transcribed (juce::Result::ok(), {});

    transcriber.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> d) { transcribed (r, std::move (d)); };
    auto* e = dynamic_cast<te::Edit*> (edit.get());
    if (e == nullptr) return finish (juce::Result::fail (T ("La sesión se ha cerrado.")));
    if (const auto r = transcriber.start (*e, tools, sources, "auto"); r.failed()) finish (r);
}

void Listener::transcribed (juce::Result r, std::vector<Transcriber::Done> done)
{
    if (r.failed() || cancelled) return finish (cancelled ? juce::Result::fail (T ("Identificación cancelada. Los audios se quedan como estaban.")) : r);

    for (auto& d : done)
        for (auto& i : items)
            if (i.heard.clip == d.source.clip) { i.heard.words = d.words; i.heard.language = d.language; i.heard.listened = true; }
    for (auto& i : items)
        if (i.transcribe && ! i.heard.voice && i.heard.kind != AudioKind::music && i.heard.words.size() >= 3 && ScriptText::found (i.heard.words, plan.spokenText()) >= 0.6) i.heard.voice = true;

    std::vector<Heard> all;
    for (auto& i : items) all.push_back (i.heard);
    decisions = decide (all, plan, language);
    step = Step::blends;
    progress = 0.0;
    startThread (juce::Thread::Priority::low);
}

void Listener::finish (juce::Result r)
{
    running = false;
    setPending (this, false);
    std::vector<Entry> all;
    if (r.wasOk()) for (size_t i = 0; i < items.size(); ++i) all.push_back ({ items[i].heard.clip, items[i].heard, decisions[i] });
    if (onFinish) onFinish (r, std::move (all));
}

} // namespace txs::Identify
