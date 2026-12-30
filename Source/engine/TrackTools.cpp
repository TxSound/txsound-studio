#include "TrackTools.h"
#include "Automation.h"
#include "ClipFormat.h"
#include "Folders.h"
#include "Reference.h"
#include "Routing.h"
#include "Sidechain.h"
#include "ui/Text.h"

using tx::T;

namespace txs::TrackTools
{
namespace
{
/** Los carriles de automatizacion que se ven de un plugin se van con el, y vuelven al deshacer. */
void moveLanes (te::AudioTrack& from, te::AudioTrack& to, const juce::String& id)
{
    auto left = Automation::lanes (from), there = Automation::lanes (to);
    juce::StringArray gone;
    for (int i = left.size(); --i >= 0;)
        if (left[i].startsWith (id + ":")) { gone.insert (0, left[i]); left.remove (i); }
    if (gone.isEmpty()) return;
    auto* um = &from.edit.getUndoManager();
    there.addArray (gone);
    from.state.setProperty ("txAutoLanes", left.joinIntoString ("|"), um);
    to.state.setProperty ("txAutoLanes", there.joinIntoString ("|"), um);
}
} // namespace

Moved moveInsert (te::Plugin& p, te::PluginList& to, int slot, bool isMaster, bool copy)
{
    auto* from = p.getOwnerList();
    if (from == nullptr || ! TrackHelpers::isUserInsert (p)) return { {}, T ("Ese plugin no se puede mover.") };

    const te::Plugin::Ptr keep (&p);
    auto& e = p.edit;
    slot = juce::jlimit (0, TrackHelpers::maxInserts - 1, slot);
    const bool same = from == &to;

    if ((copy || ! same) && TrackHelpers::getInserts (to).size() >= TrackHelpers::maxInserts)
        return { {}, T ("Esa pista ya tiene los cinco inserts ocupados.") };

    if (same && ! copy)
    {
        const int was = TrackHelpers::slotOf (p);
        if (was == slot) return { keep, {} };
        const te::Plugin::Ptr other (TrackHelpers::insertAt (to, slot));
        TrackHelpers::removeInsert (p);
        if (other != nullptr) TrackHelpers::removeInsert (*other);
        TrackHelpers::insertPluginAt (to, keep, slot, isMaster);
        if (other != nullptr) TrackHelpers::insertPluginAt (to, other, was, isMaster);
        return { keep, {} };
    }

    auto* source = dynamic_cast<te::AudioTrack*> (p.getOwnerTrack());
    te::Plugin::Ptr placed (keep);

    if (copy)
    {
        p.flushPluginStateToValueTree();
        auto state = p.state.createCopy();
        te::EditItemID::remapIDs (state, nullptr, e);
        placed = e.getPluginCache().createNewPlugin (state);
        if (placed == nullptr) return { {}, T ("No se puede copiar ese plugin.") };
    }
    else
        TrackHelpers::removeInsert (p);

    TrackHelpers::insertPluginAt (to, placed, slot, isMaster);

    auto* owner = dynamic_cast<te::AudioTrack*> (placed->getOwnerTrack());
    if (! copy && source != nullptr && owner != nullptr) moveLanes (*source, *owner, placed->itemID.toString());

    if (owner == nullptr && Sidechain::source (*placed) != nullptr)
    {
        const auto name = Sidechain::source (*placed)->getName();
        Sidechain::setSource (*placed, nullptr);
        return { placed, T ("Se ha quitado la llave «") + name + T ("»: en el master no se puede usar.") };
    }

    if (auto* key = Sidechain::source (*placed); key != nullptr && (key == owner || (owner != nullptr && Sidechain::createsLoop (*placed, *key))))
    {
        const auto name = key->getName();
        Sidechain::setSource (*placed, nullptr);
        return { placed, T ("Se ha quitado la llave «") + name + T ("»: en esta pista formaría un bucle.") };
    }
    return { placed, {} };
}

//==============================================================================
bool canDuplicate (const te::AudioTrack& t)     { return ! Folders::isFolder (t); }

te::AudioTrack* duplicate (te::AudioTrack& t, bool withClips)
{
    if (! canDuplicate (t)) return nullptr;

    auto& e = t.edit;
    const int bus = Routing::isFx (t) ? Routing::freeBus (e) : -1;
    if (Routing::isFx (t) && bus < 0) return nullptr;

    t.flushStateToValueTree();
    auto state = t.state.createCopy();

    if (! withClips)
        for (int i = state.getNumChildren(); --i >= 0;)
            if (te::Clip::isClipState (state.getChild (i))) state.removeChild (i, nullptr);

    std::map<te::EditItemID, te::EditItemID> ids;
    te::EditItemID::remapIDs (state, nullptr, e, &ids);
    state.removeProperty (te::IDs::solo, nullptr);

    auto lanes = juce::StringArray::fromTokens (state["txAutoLanes"].toString(), "|", {});
    for (auto& l : lanes)
        for (auto& [old, now] : ids)
            if (l.startsWith (old.toString() + ":")) { l = now.toString() + l.substring (old.toString().length()); break; }
    if (state.hasProperty ("txAutoLanes")) state.setProperty ("txAutoLanes", lanes.joinIntoString ("|"), nullptr);

    // La copia de una referencia no es otra referencia, y no debe empezar a sonar en la mezcla
    const bool reference = Reference::is (t);
    if (reference) state.removeProperty ("txReference", nullptr);

    juce::StringArray names;
    for (auto* x : te::getAudioTracks (e)) names.add (x->getName());
    auto name = t.getName() + T (" (copia)");
    for (int i = 2; names.contains (name); ++i) name = t.getName() + T (" (copia ") + juce::String (i) + ")";
    state.setProperty (te::IDs::name, name, nullptr);

    auto* track = dynamic_cast<te::AudioTrack*> (e.insertTrack (te::TrackInsertPoint (nullptr, &t), state, nullptr).get());
    if (track == nullptr) return nullptr;

    if (bus >= 0)
        for (auto* p : track->pluginList)
            if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p))
            {
                r->busNumber = bus;
                e.setAuxBusName (bus, track->getName());
            }

    if (reference) Routing::setOutput (*track, { Routing::Output::Type::none, {}, {} });
    return track;
}

//==============================================================================
bool canConvert (const te::AudioTrack& t)       { return Routing::kind (t) == Routing::Kind::audio; }

juce::Result convert (te::AudioTrack& t, bool stereo)
{
    if (! canConvert (t))                           return juce::Result::fail (T ("Solo se convierten las pistas de audio."));
    if (TrackHelpers::isStereo (t) == stereo)       return juce::Result::ok();

    TrackHelpers::setStereo (t, stereo);
    for (auto* c : t.getClips())
        if (const auto r = ClipFormat::fitTo (*c, t); r.failed())
        {
            TrackHelpers::setStereo (t, ! stereo);
            for (auto* k : t.getClips()) ClipFormat::fitTo (*k, t);
            return r;
        }

    // Su entrada era del otro formato
    if (TrackHelpers::getAssignedInput (t) != nullptr) TrackHelpers::assignInput (t, TrackHelpers::freeInput (t, stereo));
    return juce::Result::ok();
}

juce::StringArray notFor (te::AudioTrack& t, bool stereo)
{
    juce::StringArray r;
    for (auto* p : TrackHelpers::getInserts (t.pluginList))
    {
        auto* x = dynamic_cast<te::ExternalPlugin*> (p);
        auto* i = x != nullptr ? x->getAudioPluginInstance() : nullptr;
        if (i == nullptr || i->getBusCount (true) == 0 || i->getBusCount (false) == 0) continue;
        const auto set = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
        auto l = i->getBusesLayout();
        l.inputBuses.getReference (0) = set;
        l.outputBuses.getReference (0) = set;
        bool ok = i->checkBusesLayoutSupported (l);
        if (! ok && ! stereo) { l.outputBuses.getReference (0) = juce::AudioChannelSet::stereo(); ok = i->checkBusesLayoutSupported (l); }
        if (! ok) r.addIfNotAlreadyThere (p->getName());
    }
    return r;
}
} // namespace txs::TrackTools
