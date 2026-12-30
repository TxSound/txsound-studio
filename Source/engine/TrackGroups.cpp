#include "TrackGroups.h"
#include "Automation.h"
#include "Reference.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "ui/Text.h"
#include <map>

using tx::T;

namespace txs::TrackGroups
{
namespace
{
    const juce::Identifier listId ("TXGROUPS"), groupId ("GROUP"), idId ("id"), nameId ("name"), linksId ("links"), onId ("on"), inId ("txGroups");

    juce::ValueTree find (te::Edit& e, int id)
    {
        return e.state.getChildWithName (listId).getChildWithProperty (idId, id);
    }

    Group read (const juce::ValueTree& v)
    {
        return { (int) v[idId], v[nameId].toString(), (int) v.getProperty (linksId, (int) everything), (bool) v.getProperty (onId, true) };
    }

    juce::Array<int> idsOf (const te::AudioTrack& t)
    {
        juce::Array<int> r;
        for (auto& s : juce::StringArray::fromTokens (t.state[inId].toString(), " ", {}))
            if (s.getIntValue() > 0) r.addIfNotAlreadyThere (s.getIntValue());
        return r;
    }

    void write (te::AudioTrack& t, const juce::Array<int>& ids)
    {
        juce::StringArray s;
        for (int i : ids) s.add (juce::String (i));
        if (s.isEmpty()) t.state.removeProperty (inId, &t.edit.getUndoManager());
        else             t.state.setProperty (inId, s.joinIntoString (" "), &t.edit.getUndoManager());
    }

    constexpr float silence = -95.0f;       // por debajo, el fader esta en -inf y no hay de donde medir

    // El gesto en curso: de donde salio cada fader. Asi, si uno toca el fondo y se vuelve a subir, no se pierde la diferencia
    struct Gesture { float leader = 0.0f; std::vector<std::pair<te::AudioTrack::Ptr, float>> others; };
    std::map<te::AutomatableParameter*, Gesture>& gestures()   { static std::map<te::AutomatableParameter*, Gesture> g; return g; }
    bool following = false;
}

const std::vector<Choice>& choices()
{
    static const std::vector<Choice> c {
        { volume, "Volumen", "Los faders se mueven los mismos dB." },
        { mute, "Mute", "" },
        { solo, "Solo", "" },
        { arm, "Armar para grabar", "" },
        { select, "Selección", "Al elegir una pista se eligen todas." },
        { edit, "Edición", "Elegir, mover, cortar, recortar y fundir un clip vale para los que están en el mismo sitio en las demás." } };
    return c;
}

juce::String Group::letter() const
{
    return id <= 26 ? juce::String::charToString ((juce::juce_wchar) ('a' + id - 1)) : "g" + juce::String (id);
}

std::vector<Group> list (te::Edit& e)
{
    std::vector<Group> r;
    for (auto v : e.state.getChildWithName (listId)) r.push_back (read (v));
    std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.id < b.id; });
    return r;
}

std::vector<Group> of (const te::AudioTrack& t)
{
    std::vector<Group> r;
    if (! t.state.hasProperty (inId)) return r;         // lo normal: ni se mira la lista
    for (int i : idsOf (t))
        if (auto v = find (t.edit, i); v.isValid()) r.push_back (read (v));
    return r;
}

Tracks members (te::Edit& e, int id)
{
    Tracks r;
    for (auto* t : te::getAudioTracks (e))
        if (idsOf (*t).contains (id)) r.add (t);
    return r;
}

int create (te::Edit& e, const Tracks& tracks, const juce::String& name, int links)
{
    int id = 1;
    while (find (e, id).isValid()) ++id;
    auto* um = &e.getUndoManager();

    // Si queda alguna pista apuntada a un grupo que ya no esta, no debe aparecer en el nuevo
    for (auto* t : members (e, id)) takeOut (*t, id);

    juce::ValueTree v (groupId);
    v.setProperty (idId, id, nullptr);
    v.setProperty (nameId, name, nullptr);
    v.setProperty (linksId, links, nullptr);
    v.setProperty (onId, true, nullptr);
    e.state.getOrCreateChildWithName (listId, um).appendChild (v, um);
    for (auto* t : tracks) add (*t, id);
    return id;
}

void update (te::Edit& e, const Group& g)
{
    auto v = find (e, g.id);
    auto* um = &e.getUndoManager();
    v.setProperty (nameId, g.name, um);
    v.setProperty (linksId, g.links, um);
}

void remove (te::Edit& e, int id)
{
    for (auto* t : members (e, id)) takeOut (*t, id);
    if (auto v = find (e, id); v.isValid()) v.getParent().removeChild (v, &e.getUndoManager());
}

void add (te::AudioTrack& t, int id)
{
    if (Reference::is (t)) return;
    auto ids = idsOf (t);
    if (ids.addIfNotAlreadyThere (id)) write (t, ids);
}

void takeOut (te::AudioTrack& t, int id)
{
    auto ids = idsOf (t);
    if (ids.removeAllInstancesOf (id) > 0) write (t, ids);
}

void setOn (te::Edit& e, int id, bool on)       { if (auto v = find (e, id); v.isValid()) v.setProperty (onId, on, nullptr); }
bool anyOn (te::Edit& e)                        { for (auto& g : list (e)) if (g.on) return true; return false; }
void setAllOn (te::Edit& e, bool on)            { for (auto& g : list (e)) setOn (e, g.id, on); }

Tracks linked (te::AudioTrack& t, Link what)
{
    Tracks r { &t };
    for (auto& g : of (t))
        if (g.on && (g.links & what) != 0)
            for (auto* m : members (t.edit, g.id))
                if (! Reference::is (*m)) r.addIfNotAlreadyThere (m);
    return r;
}

void parameterEvent (te::AutomatableParameter& p, te::TxsParameterEvent ev, float before)
{
    using Ev = te::TxsParameterEvent;

    if (following || p.getEdit().isLoading() || p.getEdit().getUndoManager().isPerformingUndoRedo()) return;

    auto* plugin = dynamic_cast<te::VolumeAndPanPlugin*> (p.getPlugin());
    if (plugin == nullptr || plugin->volParam.get() != &p) return;
    auto* t = dynamic_cast<te::AudioTrack*> (p.getTrack());
    if (t == nullptr || t->getVolumePlugin() != plugin) return;         // un plugin de volumen en un insert no es el fader

    const juce::ScopedValueSetter<bool> busy (following, true);
    auto paramOf = [] (te::AudioTrack& x) -> te::AutomatableParameter* { auto* v = x.getVolumePlugin(); return v != nullptr ? v->volParam.get() : nullptr; };

    auto start = [&] (float leader)
    {
        Gesture g;
        g.leader = leader;
        if (! isAlone())
            for (auto* x : linked (*t, volume))
                if (x != t && x->getVolumePlugin() != nullptr) g.others.push_back ({ x, x->getVolumePlugin()->getVolumeDb() });
        return g;
    };

    auto move = [&] (const Gesture& g)
    {
        const float now = te::volumeFaderPositionToDB (p.getCurrentBaseValue());
        if (g.leader <= silence) return;

        for (auto& [x, from] : g.others)
            if (auto* q = paramOf (*x); q != nullptr && from > silence)
                q->setParameter (te::decibelsToVolumeFaderPosition (now <= silence ? -100.0f : juce::jlimit (-100.0f, 12.0f, from + now - g.leader)), juce::sendNotification);
    };

    if (ev == Ev::gestureBegin)
    {
        auto g = start (te::volumeFaderPositionToDB (p.getCurrentBaseValue()));
        if (g.others.empty()) return;
        for (auto& o : g.others) if (auto* q = paramOf (*o.first)) q->parameterChangeGestureBegin();
        gestures()[&p] = std::move (g);
        return;
    }

    auto it = gestures().find (&p);

    if (ev == Ev::changed)
    {
        if (it != gestures().end()) move (it->second);
        else if (t->state.hasProperty (inId)) move (start (te::volumeFaderPositionToDB (before)));      // sin toque: rueda, teclado, mesas sin sensor
        return;
    }

    if (it != gestures().end())
    {
        const auto g = std::move (it->second);
        gestures().erase (it);
        for (auto& o : g.others) if (auto* q = paramOf (*o.first)) q->parameterChangeGestureEnd();
    }
}

void pressMute (te::AudioTrack& t)
{
    const bool was = t.isMuted (false);
    for (auto* x : isAlone() ? Tracks { &t } : linked (t, mute))
        if (x->isMuted (false) == was) Automation::pressMute (*x);
}

void pressArm (te::AudioTrack& t)
{
    const bool on = ! TrackHelpers::isArmed (t);
    for (auto* x : isAlone() ? Tracks { &t } : linked (t, arm))
        if (Routing::isSourceTrack (*x)) TrackHelpers::setArmed (*x, on);
}

void forget (te::Edit& e)
{
    std::erase_if (gestures(), [&e] (auto& g) { return std::any_of (g.second.others.begin(), g.second.others.end(), [&e] (auto& o) { return &o.first->edit == &e; }); });
}
} // namespace txs::TrackGroups
