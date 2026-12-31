#include "Listen.h"
#include "Reference.h"
#include "Routing.h"
#include "Monitor.h"
#include "Sidechain.h"
#include "TrackHelpers.h"

namespace txs::Routing
{

static const juce::Identifier txKindId ("txKind");
static const juce::Identifier txKeyOnlyId ("txKeyOnly"), txNoOutputId ("txNoOutput");
static constexpr int maxAuxBuses = 32;

//==============================================================================
Kind kind (const te::AudioTrack& t)
{
    const auto k = t.state.getProperty (txKindId).toString();

    if (k == "fx")     return Kind::fx;
    if (k == "group")  return Kind::group;

    return TrackHelpers::isInstrumentTrack (t) ? Kind::instrument : Kind::audio;
}

bool isFx (const te::AudioTrack& t)            { return kind (t) == Kind::fx; }
bool isGroup (const te::AudioTrack& t)         { return kind (t) == Kind::group; }
bool isSourceTrack (const te::AudioTrack& t)   { auto k = kind (t); return k == Kind::audio || k == Kind::instrument; }
bool isKeyOnly (const te::AudioTrack& t)       { return ! isSourceTrack (t) && (bool) t.state.getProperty (txKeyOnlyId, false); }

bool isNoOutput (const te::AudioTrack& t)      { return (bool) t.state.getProperty (txNoOutputId, false); }

bool sendsWhileSilent (te::AuxSendPlugin& s)
{
    auto* t = dynamic_cast<te::AudioTrack*> (s.getOwnerTrack());
    if (t == nullptr || ! (isNoOutput (*t) || Listen::is (*t))) return true;
    auto* to = sendDestination (s);
    return to != nullptr && (isKeyOnly (*to) || (Listen::is (*to) && Listen::is (*t)));
}

static te::AuxReturnPlugin* returnOf (te::AudioTrack& t)
{
    for (auto p : t.pluginList)
        if (auto r = dynamic_cast<te::AuxReturnPlugin*> (p))
            return r;

    return nullptr;
}

int fxBus (te::AudioTrack& t)
{
    if (! isFx (t))
        return -1;

    auto r = returnOf (t);
    return r != nullptr ? r->busNumber.get() : -1;
}

te::AudioTrack* findFxTrack (te::Edit& edit, int bus)
{
    if (bus < 0)
        return nullptr;

    for (auto t : te::getAudioTracks (edit))
        if (fxBus (*t) == bus)
            return t;

    return nullptr;
}

juce::Array<te::AudioTrack*> getFxTracks (te::Edit& edit)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (edit))
        if (isFx (*t))
            r.add (t);

    return r;
}

juce::Array<te::AudioTrack*> getGroupTracks (te::Edit& edit)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (edit))
        if (isGroup (*t))
            r.add (t);

    return r;
}

static te::AudioTrack* addBusTrack (te::Edit& edit, const char* kindName, const juce::String& name, juce::Colour colour)
{
    auto tracks = te::getAudioTracks (edit);
    te::Track* last = tracks.isEmpty() ? nullptr : tracks.getLast();
    auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);

    if (track == nullptr)
        return nullptr;

    auto* um = &edit.getUndoManager();
    track->state.setProperty (txKindId, kindName, um);
    TrackHelpers::setStereo (*track, true);
    TrackHelpers::assignInput (*track, nullptr);
    track->setName (name);
    track->setColour (colour);
    return track.get();
}

int freeBus (te::Edit& edit)
{
    int bus = 0;
    while (bus < maxAuxBuses && findFxTrack (edit, bus) != nullptr) ++bus;
    return bus < maxAuxBuses ? bus : -1;
}

te::AudioTrack* addFxTrack (te::Edit& edit, const juce::String& name)
{
    const int bus = freeBus (edit);

    if (bus < 0)
        return nullptr;

    auto track = addBusTrack (edit, "fx", name.isNotEmpty() ? name : "FX " + juce::String (getFxTracks (edit).size() + 1),
                              juce::Colour (0xff9b6fd6));

    if (track == nullptr)
        return nullptr;

    auto plugin = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {});

    if (auto r = dynamic_cast<te::AuxReturnPlugin*> (plugin.get()))
        r->busNumber = bus;

    track->pluginList.insertPlugin (plugin, 0, nullptr);   // el retorno, antes de los inserts
    edit.setAuxBusName (bus, track->getName());
    return track;
}

te::AudioTrack* addKeyBus (te::Edit& edit, const juce::String& name)
{
    int n = 1;

    for (auto t : te::getAudioTracks (edit))
        if (isKeyOnly (*t))
            ++n;

    auto t = addFxTrack (edit, name.isNotEmpty() ? name : (n == 1 ? juce::String ("Llave") : "Llave " + juce::String (n)));

    if (t != nullptr)
    {
        t->setColour (juce::Colour (0xffd6a13f));
        setOutput (*t, { Output::Type::keyOnly, {}, {} });
    }

    return t;
}

te::AudioTrack* addGroupTrack (te::Edit& edit, const juce::String& name)
{
    return addBusTrack (edit, "group", name.isNotEmpty() ? name : "Grupo " + juce::String (getGroupTracks (edit).size() + 1),
                        juce::Colour (0xff3fa7a0));
}

//==============================================================================
juce::Array<te::AuxSendPlugin*> getSends (te::AudioTrack& t)
{
    juce::Array<te::AuxSendPlugin*> r;

    for (auto p : t.pluginList)
        if (auto s = dynamic_cast<te::AuxSendPlugin*> (p))
            r.add (s);

    return r;
}
//==============================================================================
// Bucles: la senal va de una pista a otra por su salida (a un grupo), por un envio (a una FX) o como llave de un plugin

static juce::Array<te::AudioTrack*> feedsDirectly (te::AudioTrack& t)
{
    juce::Array<te::AudioTrack*> r;

    if (auto dest = dynamic_cast<te::AudioTrack*> (t.getOutput().getDestinationTrack()))
        r.addIfNotAlreadyThere (dest);

    for (auto s : getSends (t))
        if (auto fx = findFxTrack (t.edit, s->busNumber.get()))
            r.addIfNotAlreadyThere (fx);

    for (auto p : Sidechain::listeners (t))
        if (auto owner = dynamic_cast<te::AudioTrack*> (p->getOwnerTrack()))
            r.addIfNotAlreadyThere (owner);

    return r;
}

bool reaches (te::AudioTrack& from, te::AudioTrack& to)
{
    juce::Array<te::AudioTrack*> pending { &from }, seen;

    while (! pending.isEmpty())
    {
        auto t = pending.removeAndReturn (pending.size() - 1);

        if (t == &to)
            return true;

        if (seen.contains (t))
            continue;

        seen.add (t);
        pending.addArray (feedsDirectly (*t));
    }

    return false;
}

bool createsLoop (te::AudioTrack& from, te::AudioTrack& to)
{
    return &from == &to || reaches (to, from);
}


static int volumeIndex (te::PluginList& list)
{
    auto all = list.getPlugins();

    for (int i = all.size(); --i >= 0;)
        if (dynamic_cast<te::VolumeAndPanPlugin*> (all.getObjectPointerUnchecked (i)) != nullptr)
            return i;

    return -1;
}

te::AuxSendPlugin* addSend (te::AudioTrack& source, te::AudioTrack& fxTrack)
{
    const int bus = fxBus (fxTrack);

    if (bus < 0 || Reference::is (source) || getSends (source).size() >= maxSends || createsLoop (source, fxTrack))
        return nullptr;

    auto& edit = source.edit;
    auto plugin = edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
    auto send = dynamic_cast<te::AuxSendPlugin*> (plugin.get());

    if (send == nullptr)
        return nullptr;

    send->busNumber = bus;
    send->setGainDb (0.0f);

    // Post-fader: justo detras del fader, tras los envios post que ya haya
    auto& list = source.pluginList;
    int index = volumeIndex (list);
    index = index < 0 ? list.size() : index + 1;

    while (index < list.size() && dynamic_cast<te::AuxSendPlugin*> (list.getPlugins()[index].get()) != nullptr)
        ++index;

    list.insertPlugin (plugin, index, nullptr);
    return send;
}

bool setSendDestination (te::AuxSendPlugin& s, te::AudioTrack& fxTrack)
{
    const int bus = fxBus (fxTrack);
    auto owner = dynamic_cast<te::AudioTrack*> (s.getOwnerTrack());

    if (bus < 0 || owner == nullptr)
        return false;

    if (createsLoop (*owner, fxTrack))
        return false;

    s.busNumber = bus;
    return true;
}

bool isPreFader (te::AuxSendPlugin& s)
{
    if (auto list = s.getOwnerList())
    {
        const int vi = volumeIndex (*list);
        return vi >= 0 && list->indexOf (&s) < vi;
    }

    return false;
}

void setPreFader (te::AuxSendPlugin& s, bool pre)
{
    auto list = s.getOwnerList();

    if (list == nullptr || isPreFader (s) == pre)
        return;

    te::Plugin::Ptr keep (&s);
    s.removeFromParent();
    keep->state.removeProperty ("txBeforeInserts", &s.edit.getUndoManager());       // Stems.h: deja de ir delante de los inserts
    const int vi = volumeIndex (*list);
    list->insertPlugin (keep, vi < 0 ? list->size() : (pre ? vi : vi + 1), nullptr);
}

te::AudioTrack* sendDestination (te::AuxSendPlugin& s)
{
    return findFxTrack (s.edit, s.busNumber.get());
}

//==============================================================================
juce::Array<te::WaveOutputDevice*> getHardwareOutputs (te::Engine& engine)
{
    juce::Array<te::WaveOutputDevice*> r;
    auto& dm = engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
        if (auto d = dm.getWaveOutDevice (i))
            r.add (d);

    return r;
}

juce::String outputName (te::WaveOutputDevice& d)
{
    const int l = d.getLeftChannel(), r = d.getRightChannel();

    if (l >= 0 && r >= 0)
        return "Salida " + juce::String (l + 1) + "-" + juce::String (r + 1);

    if (l >= 0)
        return "Salida " + juce::String (l + 1);

    return d.getName();
}

te::WaveOutputDevice* masterOutput (te::Engine& engine)
{
    return engine.getDeviceManager().getDefaultWaveOutDevice();
}

void setMasterOutput (te::Engine& engine, te::WaveOutputDevice& d)
{
    const auto id = d.getDeviceID();        // al activarla, Tracktion rehace la lista y d puede dejar de existir

    if (! d.isEnabled())
        d.setEnabled (true);

    engine.getDeviceManager().setDefaultWaveOutDevice (id);
}


Output currentOutput (te::AudioTrack& t)
{
    auto& out = t.getOutput();
    Output o;
    o.label = "Master";

    if (isKeyOnly (t))
        return { Output::Type::keyOnly, {}, "Solo llave" };

    if (isNoOutput (t))
        return { Output::Type::none, {}, "Sin salida" };

    if (Listen::is (t))
        return { Output::Type::listen, {}, "Solo escucha" };

    if (const int s = Reference::slotOf (t); s >= 0)
        return { Output::Type::reference, juce::String (s), "Referencia " + Reference::letter (s) };

    if (auto dest = out.getDestinationTrack())
    {
        o.type = Output::Type::group;
        o.id = dest->itemID.toString();
        o.label = dest->getName();
        return o;
    }

    if (out.usesDefaultAudioOut())
        return o;

    if (auto dev = dynamic_cast<te::WaveOutputDevice*> (out.getOutputDevice (false)))
    {
        if (dev == masterOutput (t.edit.engine))
            return o;   // ese par es el del master: suena sumado al master

        o.type = Output::Type::device;
        o.id = dev->getDeviceID();
        o.label = outputName (*dev);
    }

    return o;
}

juce::Array<Output> outputsFor (te::AudioTrack& t)
{
    juce::Array<Output> r;
    r.add ({ Output::Type::master, {}, "Master" });

    // Los grupos que crearian un bucle se listan marcados (el mezclador los muestra y avisa)
    for (auto g : getGroupTracks (t.edit))
        if (g != &t)
            r.add ({ Output::Type::group, g->itemID.toString(), g->getName() + (isKeyOnly (*g) ? " (solo llave)" : ""), createsLoop (t, *g) });

    r.add ({ Output::Type::listen, {}, "Solo escucha" });
    r.add ({ Output::Type::none, {}, "Sin salida" });

    auto master = masterOutput (t.edit.engine), room = Monitor::getOutput (t.edit.engine);

    for (auto d : getHardwareOutputs (t.edit.engine))
        if (d != master)
            r.add ({ Output::Type::device, d->getDeviceID(), outputName (*d) + (d == room ? " (Control Room)" : "") });

    if (! isSourceTrack (t))
        r.add ({ Output::Type::keyOnly, {}, "Solo llave" });
    else if (! TrackHelpers::isInstrumentTrack (t))
        for (int i = 0; i < Reference::slots; ++i)
            if (auto other = Reference::find (t.edit, i); other == nullptr || other == &t)
                r.add ({ Output::Type::reference, juce::String (i), "Referencia " + Reference::letter (i) });

    return r;
}

bool hasOwnOutput (const te::AudioTrack& t)     { return isKeyOnly (t) || isNoOutput (t) || Listen::is (t) || Reference::is (t); }

void copyOutput (te::AudioTrack& to, te::AudioTrack& like)
{
    auto out = currentOutput (like);
    if (out.type == Output::Type::reference || (out.type == Output::Type::keyOnly && isSourceTrack (to))) out = { Output::Type::none, {}, {} };
    setOutput (to, out);
}

/** Lo que sale de la pista llega al master o a una salida, por su salida (no por envios). */
static bool isHeard (te::AudioTrack& t)
{
    auto* x = &t;
    for (int d = 0; x != nullptr && d < 32; ++d)
    {
        if (hasOwnOutput (*x)) return false;
        auto* next = x->getOutput().getDestinationTrack();
        if (next == nullptr) return true;
        x = dynamic_cast<te::AudioTrack*> (next);
    }
    return false;
}

juce::Array<te::AudioTrack*> keysHeard (te::Edit& e)
{
    juce::Array<te::AudioTrack*> r;
    const auto all = te::getAudioTracks (e);

    for (auto* key : all)
    {
        if (! isFx (*key) || ! isHeard (*key) || Sidechain::listeners (*key).isEmpty()) continue;

        // Con un efecto dentro puede ser una reverb que ademas hace de llave, salvo que su nombre diga lo que es
        const auto name = key->getName().toLowerCase();
        const bool named = name.contains ("llave") || name.startsWith ("key") || name.contains ("sidechain");
        if (! named && ! TrackHelpers::getInserts (key->pluginList).isEmpty()) continue;

        for (auto* from : all)
        {
            if (from == key || ! isHeard (*from)) continue;
            bool sends = false;
            for (auto* s : getSends (*from)) sends = sends || (s->isEnabled() && sendDestination (*s) == key);
            if (sends) { r.add (key); break; }
        }
    }

    return r;
}

void installIdRemapping()
{
    static const juce::StringArray ours { "txParent", "txMe", "txCompare", "sidechainSourceID", "txDest" };
    te::EditItemID::applyNewIDsToExternalXML = [] (juce::XmlElement& x, const juce::String& name, const std::map<juce::String, te::EditItemID>& ids)
    {
        if (ours.contains (name))
            if (auto i = ids.find (x.getStringAttribute (name)); i != ids.end()) x.setAttribute (name, i->second.toString());
    };
    te::EditItemID::applyNewIDsToExternalValueTree = [] (juce::ValueTree& v, const juce::Identifier& name, const std::map<juce::String, te::EditItemID>& ids, juce::UndoManager* um)
    {
        if (ours.contains (name.toString()))
            if (auto i = ids.find (v[name].toString()); i != ids.end()) v.setProperty (name, i->second.toVar(), um);
    };
}

static bool setOutputTo (te::AudioTrack&, const Output&);

static void setNoOutput (te::AudioTrack& t, bool on)
{
    if (on == (bool) t.state.getProperty (txNoOutputId, false))
        return;

    if (on) t.state.setProperty (txNoOutputId, true, &t.edit.getUndoManager());
    else    t.state.removeProperty (txNoOutputId, &t.edit.getUndoManager());

    t.edit.updateMuteSoloStatuses();
    t.edit.restartPlayback();           // sus envios se deciden al montar el grafo
}

static void setKeyOnly (te::AudioTrack& t, bool on)
{
    if (on == (bool) t.state.getProperty (txKeyOnlyId, false))
        return;

    if (on) t.state.setProperty (txKeyOnlyId, true, &t.edit.getUndoManager());
    else    t.state.removeProperty (txKeyOnlyId, &t.edit.getUndoManager());

    t.edit.updateMuteSoloStatuses();    // deja de sonar (o vuelve a sonar) al momento
}

bool setOutput (te::AudioTrack& t, const Output& o)
{
    if (o.type == Output::Type::keyOnly && isSourceTrack (t))
        return false;

    if (o.type == Output::Type::reference)
    {
        setNoOutput (t, false);
        Listen::set (t, false);
        const bool was = Reference::is (t);
        if (was) Reference::set (t, -1);
        return Reference::set (t, o.id.getIntValue());
    }

    if (Reference::is (t))              // deja de serlo al darle otra salida; no al meterla en una carpeta
    {
        if (o.type == Output::Type::group) return false;
        Reference::set (t, -1);
    }

    if (! setOutputTo (t, o))
        return false;

    setKeyOnly (t, o.type == Output::Type::keyOnly);
    setNoOutput (t, o.type == Output::Type::none);
    Listen::set (t, o.type == Output::Type::listen);
    return true;
}

static bool setOutputTo (te::AudioTrack& t, const Output& o)
{
    auto& out = t.getOutput();

    switch (o.type)
    {
        case Output::Type::master:
        case Output::Type::reference:
        case Output::Type::none:
        case Output::Type::listen:
        case Output::Type::keyOnly:     // sigue en el grafo, por el master, para que su llave llegue; no suena (Solo.cpp)
            out.setOutputToDefaultDevice (false);
            return true;

        case Output::Type::group:
        {
            auto id = te::EditItemID::fromString (o.id);
            auto g = dynamic_cast<te::AudioTrack*> (te::findTrackForID (t.edit, id));

            if (g == nullptr || ! isGroup (*g) || createsLoop (t, *g))
                return false;

            out.setOutputToTrack (g);
            return true;
        }

        case Output::Type::device:
        {
            auto d = dynamic_cast<te::WaveOutputDevice*> (t.edit.engine.getDeviceManager().findOutputDeviceForID (o.id));

            if (d == nullptr)
                return false;

            if (! d->isEnabled())
                d->setEnabled (true);

            out.setOutputToDeviceID (d->getDeviceID());
            return true;
        }
    }

    return false;
}

//==============================================================================
void prepareForDeletion (te::AudioTrack& t)
{
    auto& edit = t.edit;
    const int bus = fxBus (t);

    for (auto p : Sidechain::listeners (t))
        Sidechain::setSource (*p, nullptr);

    for (auto other : te::getAudioTracks (edit))
    {
        if (other == &t)
            continue;

        if (bus >= 0)
            for (auto s : getSends (*other))
                if (s->busNumber.get() == bus)
                    s->removeFromParent();

        if (other->getOutput().outputsToDestTrack (t))
            other->getOutput().setOutputToDefaultDevice (false);
    }
}

void restoreOutputs (te::Edit& edit)
{
    for (auto t : te::getAudioTracks (edit))
    {
        auto& out = t->getOutput();

        if (out.getDestinationTrack() != nullptr || out.usesDefaultAudioOut())
            continue;

        if (auto d = out.getOutputDevice (false))
        {
            if (! d->isEnabled())
                d->setEnabled (true);
        }
        else
        {
            out.setOutputToDefaultDevice (false);   // esa interfaz no esta: al master
        }
    }
}

} // namespace txs::Routing
