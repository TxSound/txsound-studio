#include "AafSort.h"
#include "Reference.h"
#include "Routing.h"
#include "Templates.h"
#include "TrackFamily.h"
#include "TrackMatch.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::AafSort
{

namespace
{
const juce::Identifier profileId ("txWorkProfile");
constexpr double tiny = 0.0005;

/** «Música 2» -> «Música». */
juce::String base (const juce::String& name)
{
    const auto t = name.trim();
    const auto cut = t.trimCharactersAtEnd ("0123456789");
    return cut.length() < t.length() && cut.endsWithChar (' ') ? cut.trimEnd() : t;
}


bool overlaps (te::AudioTrack& t, const std::vector<Aaf::Clip>& clips, double zero)
{
    for (auto c : t.getClips())
    {
        const double a = c->getPosition().getStart().inSeconds(), z = c->getPosition().getEnd().inSeconds();
        for (auto& k : clips)
            if (zero + k.start < z - tiny && zero + k.start + k.length > a + tiny) return true;
    }

    return false;
}
} // namespace

void joinPairs (Aaf::Document& d)
{
    for (auto& left : d.tracks)
    {
        if (left.pan > -0.9f || left.panAutomation) continue;

        for (auto& right : d.tracks)
        {
            if (right.pan < 0.9f || right.panAutomation || right.muted != left.muted || std::abs (right.gainDb - left.gainDb) > 0.05f
                 || ! left.automation.empty() || ! right.automation.empty())
                continue;

            for (auto& a : left.clips)
                for (size_t i = 0; i < right.clips.size(); ++i)
                {
                    const auto& b = right.clips[i];
                    const bool same = a.audio.size() == 1 && b.audio.size() == 1 && a.audio[0].source == b.audio[0].source
                                       && a.audio[0].channel == 1 && b.audio[0].channel == 2
                                       && std::abs (a.start - b.start) < tiny && std::abs (a.length - b.length) < tiny && std::abs (a.offset - b.offset) < tiny
                                       && std::abs (a.gainDb - b.gainDb) < 0.05f && a.automation.empty() && b.automation.empty() && a.muted == b.muted
                                       && std::abs (a.fadeIn - b.fadeIn) < tiny && std::abs (a.fadeOut - b.fadeOut) < tiny;
                    if (! same) continue;

                    a.audio.push_back (b.audio[0]);
                    a.centred = true;
                    right.clips.erase (right.clips.begin() + (std::ptrdiff_t) i);
                    break;
                }
        }
    }
}

Kinds listen (const Aaf::Prepared& p, const std::function<bool (double)>& progress)
{
    Kinds kinds;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    int total = 0, done = 0;
    for (auto& l : p.lanes) total += (int) l.items.size();

    for (auto& l : p.lanes)
        for (auto& i : l.items)
        {
            if (! progress ((double) done++ / juce::jmax (1, total))) return {};
            if (i.missing || kinds.count (i.clip) != 0) continue;

            if (std::unique_ptr<juce::AudioFormatReader> r { formats.createReaderFor (i.file) })
                kinds[i.clip] = kindOf (listenTo (*r, i.clip->offset, i.clip->length));
        }

    return kinds;
}

bool isPromo (te::Edit& e)
{
    const auto id = Templates::idOf (e);
    if (id.isEmpty() || id == "spot" || id == "cuna") return true;

    auto has = [&e] (const char* name)
    {
        for (auto* t : te::getAudioTracks (e)) if (TrackFamily::isOne (*t, T (name))) return true;
        return false;
    };
    return has ("Totales") && has ("Locución") && has ("Efectos") && has ("Música");
}

/** La pista de la plantilla para un clip, cuando no es de promo: la que se llama como el, la de su familia, o una nueva con su nombre.
    proposed: lo que dice el perfil de trabajo. Nunca devuelve una pista de promo que la plantilla no tenga. */
static juce::String placeInTemplate (te::Edit& e, const juce::String& clip, const juce::String& source, bool loose, bool stereo, const juce::String& proposed)
{
    for (auto& name : { clip, source })
    {
        const auto wanted = TrackMatch::read (name);
        te::AudioTrack* best = nullptr;
        float top = 1.9f;

        for (auto* t : te::getAudioTracks (e))
        {
            if (! Routing::isSourceTrack (*t) || TrackHelpers::isInstrumentTrack (*t) || Reference::is (*t)) continue;
            const auto there = TrackMatch::read (t->getName());
            if (there.side != 0 && (stereo || wanted.side == 0)) continue;      // a la pista de un solo lado, solo lo que dice que es de ese lado
            if (const float s = TrackMatch::score (wanted, there); s > top) { top = s; best = t; }
        }

        if (best == nullptr) continue;
        // «Voz 2» a Voz 2; «Voz», a la primera de las voces que tenga sitio
        const auto there = TrackMatch::read (best->getName());
        const bool says = ! there.numbers.isEmpty() && wanted.numbers.contains (there.numbers.getLast());
        return says || TrackFamily::of (e, best->getName()).size() < 2 ? best->getName() : TrackFamily::base (best->getName());
    }

    if (proposed.isNotEmpty())
    {
        juce::StringArray tries { proposed };
        const auto k = TrackFamily::key (proposed);
        if (k == "totales") tries.add ("Otros");
        if (k == "efectos") tries.addArray ({ "Ambientes", "Otros" });
        if (WorkProfile::isGuide (proposed)) tries.add ("Referencia");
        for (auto& x : tries) if (! TrackFamily::of (e, x).isEmpty()) return x;
    }

    // Suelto: el nombre de su carpeta, si dice lo que es («Música», «Batería»); si no, el suyo
    return source.trim().isEmpty() || (loose && TrackMatch::read (source).instruments.isEmpty()) ? clip : source;
}

std::unique_ptr<Result> sort (te::Edit& e, const Aaf::Document& d, const Aaf::Prepared& p, const Kinds& kinds, const WorkProfile& profile, const Aaf::Placement& where)
{
    struct Piece { Aaf::Clip clip; Aaf::Prepared::Item item; const Aaf::Track* from = nullptr; bool stereo = false; juce::String to; };
    std::vector<Piece> pieces;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::map<juce::String, bool> stereoFiles;

    for (auto& lane : p.lanes)
        for (auto& item : lane.items)
        {
            Piece x { *item.clip, item, lane.track, false, {} };
            const auto k = kinds.find (item.clip);
            x.to = profile.trackFor (x.clip.name, lane.track->name, k != kinds.end() ? k->second : AudioKind::unknown);

            const auto path = item.file.getFullPathName();
            if (auto s = stereoFiles.find (path); s != stereoFiles.end()) x.stereo = s->second;
            else
            {
                std::unique_ptr<juce::AudioFormatReader> r (item.missing ? nullptr : formats.createReaderFor (item.file));
                x.stereo = stereoFiles[path] = r != nullptr ? r->numChannels > 1 : lane.stereo;
            }

            // Lo que hacia su pista, al clip
            Aaf::addTrackLevel (x.clip, *lane.track);
            x.clip.pan = x.clip.centred ? 0.0f : lane.track->pan;
            x.clip.sortedAs = x.clip.name;
            const int source = x.clip.audio.empty() ? -1 : x.clip.audio[0].source;
            x.clip.sortedFrom = d.name.replaceCharacter ('\t', ' ') + "\t" + juce::String (lane.track->number) + "\t" + lane.track->name.replaceCharacter ('\t', ' ')
                                 + "\t" + (juce::isPositiveAndBelow (source, (int) d.sources.size()) ? d.sources[(size_t) source].name.replaceCharacter ('\t', ' ') : juce::String());
            pieces.push_back (std::move (x));
        }

    // Recien creada con otra plantilla: lo del perfil son pistas de promo, que aqui no pintan nada
    const bool byTemplate = where.followTemplate && ! isPromo (e);
    if (byTemplate)
        for (auto& x : pieces) x.to = placeInTemplate (e, x.clip.name, x.from->name, d.loose, x.stereo, x.to);

    // Lo que no se sabe (falta su archivo y el nombre no dice nada) va con los de su pista del AAF; si no hay, a efectos
    for (auto& x : pieces)
        if (x.to.isEmpty())
        {
            std::map<juce::String, int> votes;
            for (auto& y : pieces) if (y.from == x.from && y.to.isNotEmpty()) ++votes[y.to];
            int top = 0;
            juce::String chosen;
            for (auto& [t, n] : votes) if (n > top) { top = n; chosen = t; }

            for (auto& q : profile.destinations) if (chosen.isEmpty() && q.kind == AudioKind::effect) chosen = q.track;
            x.to = chosen.isNotEmpty() ? chosen : profile.destinations.empty() ? x.from->name : profile.destinations.back().track;
        }

    // Las pistas, en el orden del perfil; las que solo salen de una correccion, despues
    juce::StringArray order;
    for (auto& q : profile.destinations) order.add (q.track);
    for (auto& x : pieces) order.addIfNotAlreadyThere (x.to, true);

    auto r = std::make_unique<Result>();
    r->document = d;
    r->document.tracks.clear();
    r->prepared.folder = p.folder;
    r->prepared.warnings = p.warnings;
    r->where = where;
    r->where.destinations.clear();
    const double zero = where.sessionAtStart ? 0.0 : where.start;

    struct Layer { std::vector<const Piece*> pieces; juce::String to; bool stereo = false; };
    std::vector<Layer> layers;

    for (auto& to : order)
    {
        std::vector<const Piece*> mine;
        for (auto& x : pieces) if (x.to.equalsIgnoreCase (to)) mine.push_back (&x);
        std::stable_sort (mine.begin(), mine.end(), [] (auto* a, auto* b) { return a->clip.start < b->clip.start; });
        const size_t first = layers.size();

        for (auto* x : mine)
        {
            auto fits = [x] (const Layer& l)
            {
                // Se pueden pisar solo lo que dura un fundido cruzado que ya venia en el AAF, tambien si venia contrapeado en dos pistas (0.69)
                for (auto* y : l.pieces)
                {
                    const double over = y->clip.start + y->clip.length - x->clip.start;
                    if (over <= tiny) continue;
                    if (y != l.pieces.back() || over > juce::jmax (x->clip.fadeIn, y->clip.fadeOut) + tiny || over > x->clip.length) return false;
                }
                return true;
            };

            size_t n = first;
            while (n < layers.size() && ! fits (layers[n])) ++n;
            if (n == layers.size()) layers.push_back ({ {}, to, false });
            layers[n].pieces.push_back (x);
            layers[n].stereo = layers[n].stereo || x->stereo;
        }
    }

    r->document.tracks.resize (layers.size());
    r->where.destinations.resize (layers.size());
    juce::StringArray taken;
    juce::Array<te::EditItemID> used;

    for (size_t i = 0; i < layers.size(); ++i)
    {
        auto& layer = layers[i];
        auto& t = r->document.tracks[i];
        t.number = (int) i + 1;
        const auto* rule = profile.find (layer.to);
        if (rule != nullptr) t.colour = juce::Colour (rule->colour);
        t.sortedTo = layer.to;
        for (auto* x : layer.pieces) t.clips.push_back (x->clip);

        // Una pista de la sesion con ese nombre, si tiene sitio. Nunca se borra nada de lo que ya haya
        auto family = TrackFamily::of (e, layer.to);
        if (byTemplate)         // primero la que se llama justo asi
            std::stable_sort (family.begin(), family.end(), [&] (auto* a, auto* b) { return a->getName().equalsIgnoreCase (layer.to) && ! b->getName().equalsIgnoreCase (layer.to); });

        for (auto* there : family)
        {
            if (used.contains (there->itemID) || overlaps (*there, t.clips, zero)) continue;
            t.name = there->getName();
            r->where.destinations[i].track = there->itemID;
            r->where.destinations[i].keep = true;
            used.add (there->itemID);
            break;
        }

        if (t.name.isEmpty()) t.name = TrackFamily::nextName (e, layer.to, taken);

        taken.add (t.name);
    }

    for (size_t i = 0; i < layers.size(); ++i)
    {
        auto& t = r->document.tracks[i];
        Aaf::Prepared::Lane lane { t.name, layers[i].stereo, &t, {} };

        for (size_t n = 0; n < layers[i].pieces.size(); ++n)
        {
            auto item = layers[i].pieces[n]->item;
            item.clip = &t.clips[n];
            lane.items.push_back (item);
        }

        r->prepared.lanes.push_back (std::move (lane));
    }

    if (! byTemplate) r->where.profile = profile.name;      // de mover clips en una banda no se aprende a repartir promos
    return r;
}

juce::String describe (const Result& r)
{
    juce::StringArray s;
    for (auto& t : r.document.tracks) s.add (t.name + ": " + juce::String ((int) t.clips.size()) + (t.clips.size() == 1 ? " clip" : " clips"));
    return s.joinIntoString (T (" · "));
}

juce::String profileOf (const te::Edit& e)      { return e.state[profileId].toString(); }

int learnFrom (te::Edit& e, WorkProfile& p)
{
    int n = 0;

    for (auto* t : te::getAudioTracks (e))
    {
        // Cambiar de nombre una pista del reparto no es mover sus clips
        const auto own = t->state[Aaf::sortedToId].toString();
        const auto here = own.isNotEmpty() ? own : base (t->getName());

        for (auto* c : t->getClips())
        {
            const auto was = c->state[Aaf::sortedToId].toString();
            if (was.isEmpty() || was.equalsIgnoreCase (here)) continue;

            n += p.learn (c->state[Aaf::sortedAsId].toString(), here) ? 1 : 0;
            c->state.setProperty (Aaf::sortedToId, here, nullptr);
        }
    }

    return n;
}

} // namespace txs::AafSort
