#include "Solo.h"
#include "Routing.h"
#include "Listen.h"
#include "Reference.h"
#include "Sidechain.h"
#include "TrackGroups.h"
#include <set>

namespace txs::Solo
{

static const juce::Identifier txSoloSafe ("txSoloSafe");
static const juce::Identifier txKeyOnly ("txKeyOnly");      // Routing: bus "solo llave"
static const juce::Identifier txNoOutput ("txNoOutput");    // Routing: «Sin salida»
static const juce::Identifier txReference ("txReference");  // Reference: su salida es la escucha
static const juce::Identifier txListenId ("txListen"), txListenConnectId ("txListenConnect");     // Listen: «Solo escucha»

namespace
{
    struct Sets { std::set<const te::Track*> audible, silent; };

    struct Graph
    {
        struct Node { te::AudioTrack* track = nullptr; te::AudioTrack* out = nullptr; juce::Array<te::AudioTrack*> sends, keys; };     // keys: pistas a cuyos plugins hace de llave
        std::vector<Node> nodes;

        explicit Graph (te::Edit& edit)
        {
            std::map<int, te::AudioTrack*> buses;
            const auto tracks = te::getAudioTracks (edit);

            for (auto t : tracks)
                if (const int b = Routing::fxBus (*t); b >= 0)
                    buses[b] = t;

            for (auto t : tracks)
            {
                Node n;
                n.track = t;
                n.out = dynamic_cast<te::AudioTrack*> (t->getOutput().getDestinationTrack());

                for (auto s : Routing::getSends (*t))
                    if (auto i = buses.find (s->busNumber.get()); i != buses.end() && ! s->isMute())
                        n.sends.add (i->second);

                for (auto p : Sidechain::listeners (*t))
                    if (auto owner = dynamic_cast<te::AudioTrack*> (p->getOwnerTrack()))
                        n.keys.addIfNotAlreadyThere (owner);

                nodes.push_back (std::move (n));
            }
        }

        const Node* find (const te::Track* t) const
        {
            for (auto& n : nodes)
                if (n.track == t)
                    return &n;

            return nullptr;
        }

        /** Todo lo que recibe la senal de t. */
        void downstream (const te::Track* t, std::set<const te::Track*>& r) const
        {
            if (! r.insert (t).second)
                return;

            if (auto n = find (t))
            {
                if (n->out != nullptr)
                    downstream (n->out, r);

                for (auto s : n->sends)
                    downstream (s, r);
            }
        }

        /** Lo que hace falta para que t tenga senal: por salida suena; por envio se procesa sin sonar. */
        void upstream (const te::Track* t, bool silently, Sets& r, std::set<std::pair<const te::Track*, bool>>& seen) const
        {
            if (! seen.insert ({ t, silently }).second)
                return;

            (silently ? r.silent : r.audible).insert (t);

            for (auto& n : nodes)
            {
                if (n.out == t)                 upstream (n.track, false, r, seen);     // su salida va solo a t
                if (feeds (n, t))               upstream (n.track, true, r, seen);
            }
        }

        static bool feeds (const Node& n, const te::Track* t)
        {
            auto same = [t] (te::AudioTrack* o) { return o == t; };
            return std::any_of (n.sends.begin(), n.sends.end(), same) || std::any_of (n.keys.begin(), n.keys.end(), same);
        }

        /** Las llaves de todo lo que suena se procesan, aunque no suenen. */
        void addKeys (Sets& r, std::set<std::pair<const te::Track*, bool>>& seen) const
        {
            for (auto t : std::set<const te::Track*> (r.audible))
                for (auto& n : nodes)
                    if (std::any_of (n.keys.begin(), n.keys.end(), [t] (te::AudioTrack* o) { return o == t; }))
                        upstream (n.track, true, r, seen);
        }
    };

    Sets compute (te::Edit& edit)
    {
        Graph g (edit);
        Sets r;
        std::set<std::pair<const te::Track*, bool>> seen;

        for (auto& n : g.nodes)
        {
            if (n.track->isSolo (false))
            {
                g.downstream (n.track, r.audible);
                g.upstream (n.track, false, r, seen);
            }
            else if (isSafe (*n.track))
            {
                r.audible.insert (n.track);

                // Un bus en safe tiene que poder llegar al master por los grupos que haya detras
                for (auto d = n.out; d != nullptr && r.audible.insert (d).second;)
                {
                    auto next = g.find (d);
                    d = next != nullptr ? next->out : nullptr;
                }
            }
        }

        g.addKeys (r, seen);
        return r;
    }
}

void install()
{
    te::txsTrackAudibility = [] (te::Track& t, bool anySolo, bool& audible, bool& silently)
    {
        auto at = dynamic_cast<te::AudioTrack*> (&t);

        if (at == nullptr)
            return;

        // Una referencia no suena en la mezcla nunca: llega a la escucha por su lado
        if (Reference::is (*at))
        {
            audible = Reference::isMeasuring();
            silently = true;
            return;
        }

        // «Solo escucha»: nunca en el master. En los monitores, como una pista cualquiera: su mute y los solos mandan
        if (Listen::is (*at))
        {
            bool heard = ! at->isMuted (true), needed = false;
            if (heard && anySolo)
            {
                const auto r = compute (t.edit);
                heard = r.audible.count (&t) > 0;
                needed = r.silent.count (&t) > 0;
            }
            Listen::setHeard (*at, heard);
            audible = false;
            silently = heard || needed;
            return;
        }

        // «Sin salida»: no suena nunca, tampoco en solo, pero se procesa (llaves y exportarla sola)
        if (Routing::isNoOutput (*at))
        {
            audible = false;
            silently = true;
            return;
        }

        // Bus "solo llave": se procesa siempre (su llave tiene que llegar) y no suena; puesto en solo, se oye
        if (Routing::isKeyOnly (*at) && ! (anySolo && at->isSolo (false) && ! at->isMuted (true)))
        {
            audible = false;
            silently = true;
            return;
        }

        if (! anySolo)
            return;

        if (at->isMuted (true))
        {
            audible = false;
            return;
        }

        const auto r = compute (t.edit);
        audible = r.audible.count (&t) > 0;
        silently = ! audible && r.silent.count (&t) > 0;
    };
}

int count (te::Edit& edit)
{
    int n = 0;

    for (auto t : te::getAudioTracks (edit))
        if (t->isSolo (false))
            ++n;

    return n;
}

void clearAll (te::Edit& edit)
{
    for (auto t : te::getAudioTracks (edit))
        if (t->isSolo (false))
            t->setSolo (false);
}

void toggle (te::AudioTrack& t, bool exclusive)
{
    const bool was = t.isSolo (false);

    if (! exclusive)
    {
        t.setSolo (! was);
        return;
    }

    const bool wasOnly = was && count (t.edit) == 1;

    for (auto o : te::getAudioTracks (t.edit))
        if (o != &t && o->isSolo (false))
            o->setSolo (false);

    t.setSolo (! wasOnly);
}

void follow (te::AudioTrack& t)
{
    if (isSafe (t) || Reference::is (t) || count (t.edit) == 0) return;

    const auto wanted = TrackGroups::linked (t, TrackGroups::solo);

    // Primero se pone el nuevo y luego se quitan los otros: en ningun momento se queda la sesion sin solo, que seria oirlo todo
    for (auto* o : wanted)
        if (! isSafe (*o) && ! o->isSolo (false)) o->setSolo (true);
    for (auto* o : te::getAudioTracks (t.edit))
        if (! wanted.contains (o) && o->isSolo (false)) o->setSolo (false);
}

bool isSafe (const te::AudioTrack& t)      { return (bool) t.state.getProperty (txSoloSafe, false); }

void setSafe (te::AudioTrack& t, bool on)
{
    if (on)
        t.setSolo (false);

    if (on) t.state.setProperty (txSoloSafe, true, &t.edit.getUndoManager());
    else    t.state.removeProperty (txSoloSafe, &t.edit.getUndoManager());

    refresh (t.edit);
}

Light light (te::AudioTrack& t)
{
    if (t.isSolo (false))   return Light::solo;
    if (isSafe (t))         return Light::safe;

    return t.edit.areAnyTracksSolo() && t.shouldBePlayed() ? Light::linked : Light::off;
}

void refresh (te::Edit& edit)              { edit.updateMuteSoloStatuses(); }

//==============================================================================
Watcher::Watcher (te::Edit& e) : edit (e), state (e.state)
{
    state.addListener (this);
    refresh (edit);
}

Watcher::~Watcher()
{
    cancelPendingUpdate();
    state.removeListener (this);
}

static bool matters (const juce::ValueTree& v)
{
    return v.hasType (te::IDs::TRACK) || v.hasType (te::IDs::OUTPUTDEVICES) || v.hasType (te::IDs::DEVICE)
        || (v.hasType (te::IDs::PLUGIN) && (v[te::IDs::type].toString().startsWith ("aux") || v.hasProperty (te::IDs::sidechainSourceID)));
}

void Watcher::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    // Tambien al deshacer: los envios de una «Sin salida» se deciden al montar el grafo, y dependen de si su bus es de solo llave
    if (v.hasType (te::IDs::TRACK) && (id == txNoOutput || id == txKeyOnly || id == txListenId))
        edit.restartPlayback();

    if (v.hasType (te::IDs::TRACK) ? id == txNoOutput || id == txSoloSafe || id == txKeyOnly || id == txReference || id == txListenId || id == txListenConnectId
                                   : id == te::IDs::sidechainSourceID ? true
                                   : v.hasType (te::IDs::PLUGIN) ? matters (v) && (id == te::IDs::busNum || id == te::IDs::volume)
                                                                 : matters (v))
        triggerAsyncUpdate();
}

void Watcher::valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& c)            { if (matters (c)) triggerAsyncUpdate(); }
void Watcher::valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& c, int)     { if (matters (c)) triggerAsyncUpdate(); }

void Watcher::handleAsyncUpdate()
{
    Reference::refresh (edit);
    refresh (edit);     // sin solo es barato, y hace falta al deshacer un "solo llave"
}

} // namespace txs::Solo
