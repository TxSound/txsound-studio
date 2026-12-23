#include "MidiIn.h"
#include "Controllers.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::MidiIn
{
namespace
{
const juce::Identifier txMidiIn ("txMidiIn");

struct Wanted
{
    bool everything = false;
    juce::StringArray ports, opened;        // opened: los que ya se han intentado abrir (uno ocupado no se reintenta en bucle)
};

Wanted& wanted()                { static Wanted w; return w; }

juce::Array<te::AudioTrack*> instrumentTracks (te::Edit& e)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (e))
        if (TrackHelpers::isInstrumentTrack (*t))
            r.add (t);

    return r;
}

te::MidiInputDevice* find (te::Engine& engine, const juce::String& choice)
{
    if (choice.isEmpty())
        return nullptr;

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (choice == all)
        {
            if (auto v = dynamic_cast<te::VirtualMidiInputDevice*> (d.get()); v != nullptr && v->getDeviceID() == "all_midi_in")
                return v;
        }
        else if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()) != nullptr && d->getName() == choice)
        {
            return d->isEnabled() ? d.get() : nullptr;
        }
    }

    return nullptr;
}

void openPorts (te::Engine& engine)
{
    auto& w = wanted();
    juce::StringArray present;

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        const auto name = d->getName();

        if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()) == nullptr)
            continue;

        present.add (name);

        if (Controllers::isControllerPort (engine, name) || isWanted (name) == w.opened.contains (name))
            continue;

        if (isWanted (name)) w.opened.add (name);
        else                 w.opened.removeString (name);

        d->setEnabled (isWanted (name));
    }

    // Los desenchufados se vuelven a abrir cuando vuelvan
    for (int i = w.opened.size(); --i >= 0;)
        if (! present.contains (w.opened[i]))
            w.opened.remove (i);
}
} // namespace

juce::StringArray ports (te::Engine& engine)
{
    auto r = Controllers::midiInputs (engine);

    for (int i = r.size(); --i >= 0;)
        if (Controllers::isControllerPort (engine, r[i]))
            r.remove (i);

    return r;
}

juce::String chosen (const te::AudioTrack& t)       { return t.state[txMidiIn].toString(); }

juce::String describe (const juce::String& choice)
{
    return choice.isEmpty() ? T ("Sin entrada") : choice == all ? T ("Todos los teclados") : choice;
}

bool isWanted (const juce::String& port)            { return wanted().everything || wanted().ports.contains (port); }

void choose (te::AudioTrack& t, const juce::String& choice)
{
    auto* um = &t.edit.getUndoManager();

    if (choice.isEmpty()) t.state.removeProperty (txMidiIn, um);
    else                  t.state.setProperty (txMidiIn, choice, um);

    sync (t.edit, um);
}

void setUp (te::AudioTrack& t)
{
    choose (t, all);

    if (t.edit.getTransport().isRecording())
        return;

    for (auto other : instrumentTracks (t.edit))
        if (other != &t && TrackHelpers::isArmed (*other))
            TrackHelpers::setArmed (*other, false);

    TrackHelpers::setArmed (t, true);
}

te::MidiInputDevice* device (te::AudioTrack& t)     { return find (t.edit.engine, chosen (t)); }

bool play (te::AudioTrack& t, const juce::MidiMessage& m)
{
    auto d = device (t);

    if (d == nullptr)
        return false;

    d->handleIncomingMidiMessage (m, d->getMPESourceID());
    return true;
}

Missing missing (te::AudioTrack& t)
{
    if (TrackHelpers::getInstrument (t) == nullptr)     return Missing::instrument;
    if (chosen (t).isEmpty())                           return Missing::input;
    if (device (t) == nullptr)                          return Missing::keyboard;
    return TrackHelpers::isArmed (t) ? Missing::nothing : Missing::arm;
}

void sync (te::Edit& e, juce::UndoManager* um)
{
    auto& w = wanted();
    w.everything = false;
    w.ports.clear();
    const auto tracks = instrumentTracks (e);

    for (auto t : tracks)
    {
        if (const auto c = chosen (*t); c == all)  w.everything = true;
        else if (c.isNotEmpty())                   w.ports.addIfNotAlreadyThere (c);
    }

    openPorts (e.engine);

    for (auto t : tracks)
    {
        auto want = device (*t);

        if (want == nullptr && chosen (*t).isNotEmpty())
            continue;                               // desconectado: al volver, Tracktion lo deja como estaba

        const bool armed = TrackHelpers::isArmed (*t);
        bool connected = false;

        for (auto in : e.getAllInputDevices())
            if (in->getTargets().contains (t->itemID))
            {
                if (&in->getInputDevice() == want) connected = true;
                else [[maybe_unused]] auto r = in->removeTarget (t->itemID, um);
            }

        if (want == nullptr || connected)
            continue;

        want->setMonitorMode (te::InputDevice::MonitorMode::automatic);     // suena mientras la pista esta armada
        want->setEnabled (true);
        e.getTransport().ensureContextAllocated();

        for (auto in : e.getAllInputDevices())
            if (&in->getInputDevice() == want)
            {
                [[maybe_unused]] auto r = in->setTarget (t->itemID, false, um, 0);
                in->setRecordingEnabled (t->itemID, armed);
                break;
            }
    }
}

Watcher::Watcher (te::Edit& e) : edit (e)
{
    sync (edit);
    edit.engine.getDeviceManager().addChangeListener (this);
}

Watcher::~Watcher()
{
    edit.engine.getDeviceManager().removeChangeListener (this);
    wanted().everything = false;
    wanted().ports.clear();
    openPorts (edit.engine);
}
} // namespace txs::MidiIn
