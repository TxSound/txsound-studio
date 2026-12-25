#include "Sidechain.h"
#include "Routing.h"
#include "Reference.h"

namespace txs::Sidechain
{
namespace
{
    struct Buses
    {
        int main = 0, keyFirst = 0, key = 0;    // canales de la entrada normal; primer canal y canales de la llave
    };

    Buses busesOf (te::Plugin& p)
    {
        Buses b;

        if (auto ext = dynamic_cast<te::ExternalPlugin*> (&p))
        {
            auto pi = ext->getAudioPluginInstance();

            if (pi == nullptr)
                return b;

            if (pi->getBusCount (true) > 0)
                b.main = pi->getBus (true, 0)->getNumberOfChannels();

            for (int i = 1; i < pi->getBusCount (true); ++i)
                if (const int n = pi->getBus (true, i)->getNumberOfChannels(); n > 0)
                {
                    b.keyFirst = pi->getChannelIndexInProcessBlockBuffer (true, i, 0);
                    b.key = n;
                    return b;
                }

            // Un instrumento que escucha audio: su entrada es la llave
            if (ext->isSynth() && b.main > 0)
                return { 0, 0, b.main };

            return b;
        }

        juce::StringArray ins, outs;
        p.getChannelNames (&ins, &outs);

        if (dynamic_cast<te::CompressorPlugin*> (&p) != nullptr)
            return { 2, 2, 1 };

        if (ins.size() > 2)
            return { 2, 2, juce::jmin (2, ins.size() - 2) };

        return b;
    }
}

bool canReceive (te::Plugin& p)
{
    return dynamic_cast<te::AudioTrack*> (p.getOwnerTrack()) != nullptr && ! p.isInRack() && busesOf (p).key > 0;
}

te::AudioTrack* source (te::Plugin& p)
{
    const auto id = p.getSidechainSourceID();
    return id.isValid() ? te::findAudioTrackForID (p.edit, id) : nullptr;
}

bool createsLoop (te::Plugin& p, te::AudioTrack& key)
{
    auto owner = dynamic_cast<te::AudioTrack*> (p.getOwnerTrack());
    return owner == nullptr || Routing::createsLoop (key, *owner);
}

bool setSource (te::Plugin& p, te::AudioTrack* key)
{
    auto* um = &p.edit.getUndoManager();

    if (key == nullptr)
    {
        p.state.removeProperty (te::IDs::sidechainSourceID, um);
        p.state.removeChild (p.state.getChildWithName (te::IDs::SIDECHAINCONNECTIONS), um);
        return true;
    }

    const auto b = busesOf (p);

    if (b.key <= 0 || createsLoop (p, *key))
        return false;

    p.state.removeChild (p.state.getChildWithName (te::IDs::SIDECHAINCONNECTIONS), um);

    // Canales 0 y 1: los de la pista del plugin; 2 y 3: los de la llave
    if (b.main > 0)
    {
        p.makeConnection (0, 0, um);
        p.makeConnection (1, b.main > 1 ? 1 : 0, um);
    }

    p.makeConnection (2, b.keyFirst, um);
    p.makeConnection (3, b.keyFirst + (b.key > 1 ? 1 : 0), um);

    if (auto c = dynamic_cast<te::CompressorPlugin*> (&p))
        c->useSidechainTrigger = true;

    p.setSidechainSourceID (key->itemID);
    return true;
}

juce::Array<te::Plugin*> listeners (te::AudioTrack& key)
{
    juce::Array<te::Plugin*> r;

    for (auto t : te::getAudioTracks (key.edit))
        for (auto p : t->pluginList)
            if (p->getSidechainSourceID() == key.itemID)
                r.add (p);

    return r;
}
} // namespace txs::Sidechain

namespace txs::Sidechain
{
juce::Array<te::AudioTrack*> keyBusCandidates (te::Plugin& p)
{
    juce::Array<te::AudioTrack*> r;
    auto owner = dynamic_cast<te::AudioTrack*> (p.getOwnerTrack());

    if (owner == nullptr)
        return r;

    for (auto t : te::getAudioTracks (p.edit))
        if (t != owner && ! Reference::is (*t) && ! Routing::isKeyOnly (*t) && ! Routing::reaches (*owner, *t))
            r.add (t);

    return r;
}

te::AudioTrack* newKeyBus (te::Plugin& p, const juce::String& name, const juce::Array<te::AudioTrack*>& sources, bool preFader,
                           juce::StringArray* skipped)
{
    if (! canReceive (p))
        return nullptr;

    auto bus = Routing::addKeyBus (p.edit, name);

    if (bus == nullptr)
        return nullptr;

    const auto ok = keyBusCandidates (p);

    for (auto s : sources)
    {
        auto send = ok.contains (s) ? Routing::addSend (*s, *bus) : nullptr;

        if (send == nullptr)
        {
            if (skipped != nullptr)
                skipped->add (s->getName());

            continue;
        }

        if (preFader)
            Routing::setPreFader (*send, true);
    }

    setSource (p, bus);
    return bus;
}
} // namespace txs::Sidechain
