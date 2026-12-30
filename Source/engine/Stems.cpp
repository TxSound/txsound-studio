#include "Stems.h"
#include "Folders.h"
#include "Routing.h"
#include "Sidechain.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Stems
{
static const juce::Identifier folderId ("txStems"), beforeId ("txBeforeInserts"), meId ("txMe"), dipId ("txMeDucker");

bool isFolder (const te::AudioTrack& t)          { return (bool) t.state[folderId]; }
void setFolder (te::AudioTrack& t, bool on)      { if (on) t.state.setProperty (folderId, true, &t.edit.getUndoManager()); else t.state.removeProperty (folderId, &t.edit.getUndoManager()); }

juce::Array<te::AudioTrack*> inside (te::AudioTrack& folder, bool all)
{
    juce::Array<te::AudioTrack*> r;
    for (auto* t : Folders::contents (folder))
    {
        if (Folders::parentOf (*t) != &folder) continue;
        const auto out = Routing::currentOutput (*t);
        const bool sums = out.type == Routing::Output::Type::group && out.id == folder.itemID.toString();
        if (sums || (all && out.type == Routing::Output::Type::none)) r.add (t);
    }
    return r;
}

bool isBeforeInserts (const te::Plugin& p)       { return (bool) p.state[beforeId]; }

void setBeforeInserts (te::AuxSendPlugin& s)
{
    auto* list = s.getOwnerList();
    if (list == nullptr) return;
    te::Plugin::Ptr keep (&s);
    s.removeFromParent();
    keep->state.setProperty (beforeId, true, &s.edit.getUndoManager());
    list->insertPlugin (keep, 0, nullptr);
}

//==============================================================================
void setMe (te::AudioTrack& me, te::AudioTrack& music)      { me.state.setProperty (meId, music.itemID, &me.edit.getUndoManager()); }
bool isMe (const te::AudioTrack& t)                         { return t.state.hasProperty (meId); }

static te::AudioTrack* musicOf (te::AudioTrack& me)
{
    return dynamic_cast<te::AudioTrack*> (te::findTrackForID (me.edit, te::EditItemID::fromVar (me.state[meId])));
}

static te::AuxSendPlugin* sendTo (te::AudioTrack& from, te::AudioTrack& me)
{
    for (auto* s : Routing::getSends (from)) if (Routing::sendDestination (*s) == &me) return s;
    return nullptr;
}

static te::Plugin* ownDucker (te::AudioTrack& me)
{
    for (auto* p : me.pluginList) if ((bool) p->state[dipId]) return p;
    return nullptr;
}

/** El que baja la musica: el primer insert de su bus con una llave. */
static te::Plugin* ducker (te::AudioTrack& music)
{
    for (auto* p : TrackHelpers::getInserts (music.pluginList)) if (Sidechain::source (*p) != nullptr) return p;
    return nullptr;
}

Dip dipOf (te::AudioTrack& me)
{
    if (ownDucker (me) != nullptr) return Dip::everything;
    auto* music = musicOf (me);
    auto* s = music != nullptr ? sendTo (*music, me) : nullptr;
    return s == nullptr || isBeforeInserts (*s) ? Dip::none : Dip::music;
}

juce::Result setDip (te::AudioTrack& me, Dip wanted)
{
    if (wanted == dipOf (me)) return juce::Result::ok();
    auto* music = musicOf (me);
    auto* s = music != nullptr ? sendTo (*music, me) : nullptr;
    if (s == nullptr) return juce::Result::fail (T ("La música ya no llega a este stem: añade un envío desde el stem de Música."));
    auto* original = ducker (*music);
    if (wanted != Dip::none && original == nullptr)
        return juce::Result::fail (T ("En «") + music->getName() + T ("» no hay ningún Ducker con la llave puesta. Ponlo y vuelve a elegirlo aquí."));

    if (auto* own = ownDucker (me)) TrackHelpers::removeInsert (*own);

    if (wanted == Dip::music)
    {
        // Detras del Ducker y del fader, como suena en el master
        te::Plugin::Ptr keep (s);
        s->removeFromParent();
        keep->state.removeProperty (beforeId, &me.edit.getUndoManager());
        auto all = music->pluginList.getPlugins();
        int at = all.size();
        for (int i = all.size(); --i >= 0;) if (dynamic_cast<te::VolumeAndPanPlugin*> (all[i].get()) != nullptr) { at = i + 1; break; }
        music->pluginList.insertPlugin (keep, at, nullptr);
        return juce::Result::ok();
    }

    if (! isBeforeInserts (*s)) setBeforeInserts (*s);
    if (wanted == Dip::none) return juce::Result::ok();

    // El mismo Ducker, con los mismos ajustes y la misma llave
    original->flushPluginStateToValueTree();
    auto state = original->state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, me.edit);
    state.setProperty (dipId, true, nullptr);
    auto copy = me.edit.getPluginCache().createNewPlugin (state);
    if (copy == nullptr) return juce::Result::fail (T ("No se puede copiar el Ducker de la música."));
    TrackHelpers::insertPluginAt (me.pluginList, copy, 0, false);
    if (Sidechain::source (*copy) == nullptr) Sidechain::setSource (*copy, Sidechain::source (*original));
    return juce::Result::ok();
}

juce::String nameOf (Dip d)
{
    return d == Dip::none ? T ("Sin ducking") : d == Dip::music ? T ("Ducking: música") : T ("Ducking: todo");
}
} // namespace txs::Stems
