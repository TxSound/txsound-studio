#include "TrackHelpers.h"
#include "Stems.h"
#include "PanLaw.h"
#include "MidiIn.h"
#include "MeterTapPlugin.h"
#include "Monitor.h"
#include "Automation.h"
#include "TrackGain.h"
#include "Listen.h"
#include "Reference.h"
#include "ConnectStation.h"

namespace txs::TrackHelpers
{

static const juce::Identifier txChannelsId ("txChannels");
static const char* inputLayoutKey = "txInputLayoutApplied";
static const juce::Identifier txInstrumentId ("txInstrument");

//==============================================================================
bool isStereo (const te::AudioTrack& t)
{
    return (int) t.state.getProperty (txChannelsId, 1) == 2;
}

void setStereo (te::AudioTrack& t, bool stereo)
{
    t.state.setProperty (txChannelsId, stereo ? 2 : 1, &t.edit.getUndoManager());
    PanLaw::applyTo (t, ! stereo);
}

bool isInstrumentTrack (const te::AudioTrack& t)
{
    return (bool) t.state.getProperty (txInstrumentId, false);
}

te::Plugin* getInstrument (te::AudioTrack& t)
{
    for (auto p : t.pluginList.getPlugins())
        if ((bool) p->state.getProperty (txInstrumentId, false))
            return p;

    return nullptr;
}

void setInstrument (te::AudioTrack& t, te::Plugin::Ptr plugin)
{
    if (plugin == nullptr)
        return;

    if (auto old = getInstrument (t))
        old->removeFromParent();

    plugin->state.setProperty (txInstrumentId, true, &t.edit.getUndoManager());
    t.pluginList.insertPlugin (plugin, 0, nullptr);
}

juce::Colour defaultColour (int n)
{
    // Mismos tonos que la paleta de la interfaz, alternados para que pistas vecinas se distingan
    static const juce::uint32 c[] = { 0xff4f8be0, 0xffe0524f, 0xff4caf6a, 0xffe8c547, 0xff9b6fd6, 0xffe8803a, 0xff3fb8d8,
                                      0xffd86fc0, 0xff9bc53d, 0xffb08a5a, 0xff3fa7a0, 0xffe0708a, 0xff6c6fe0, 0xff8a9aa8 };
    return juce::Colour (c[juce::jmax (0, n) % (int) std::size (c)]);
}

te::AudioTrack* addInstrumentTrack (te::Edit& edit, const juce::String& name)
{
    auto tracks = te::getAudioTracks (edit);
    te::Track* last = tracks.isEmpty() ? nullptr : tracks.getLast();
    auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);

    if (track == nullptr)
        return nullptr;

    track->setColour (defaultColour (tracks.size()));
    setStereo (*track, true);
    track->state.setProperty (txInstrumentId, true, &edit.getUndoManager());
    track->setName (name.isNotEmpty() ? name : "Instrumento " + juce::String (tracks.size() + 1));
    assignInput (*track, nullptr);
    MidiIn::setUp (*track);
    return track.get();
}

juce::Array<te::AudioTrack*> getAudioTracks (te::Edit& edit)
{
    return te::getAudioTracks (edit);
}

te::AudioTrack* addAudioTrack (te::Edit& edit, bool stereo, const juce::String& name, juce::Colour colour)
{
    auto tracks = te::getAudioTracks (edit);
    te::Track* last = tracks.isEmpty() ? nullptr : tracks.getLast();

    auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);

    if (track == nullptr)
        return nullptr;

    setStereo (*track, stereo);
    track->setName (name.isNotEmpty() ? name : (stereo ? "Audio est " : "Audio ") + juce::String (tracks.size() + 1));

    track->setColour (colour.isTransparent() ? defaultColour (tracks.size()) : colour);

    assignInput (*track, freeInput (*track, stereo));
    return track.get();
}

te::WaveInputDevice* freeInput (te::AudioTrack& track, bool stereo)
{
    auto& edit = track.edit;
    auto inputs = getInputsFor (edit.engine, stereo);
    juce::Array<te::WaveInputDevice*> used;

    for (auto t : te::getAudioTracks (edit))
        if (t != &track)
            if (auto in = getAssignedInput (*t))
                used.add (in);

    te::WaveInputDevice* chosen = nullptr;

    for (auto in : inputs)
        if (! used.contains (in) && ! ConnectStation::isVoice (*in)) { chosen = in; break; }       // la de Connect se elige, no toca

    if (chosen == nullptr && ! inputs.isEmpty() && ! ConnectStation::isVoice (*inputs.getFirst()))
        chosen = inputs.getFirst();

    return chosen;
}

//==============================================================================
void applyDefaultInputLayout (te::Engine& engine)
{
    auto& props = engine.getPropertyStorage().getPropertiesFile();

    if (props.getBoolValue (inputLayoutKey, false))
        return;

    auto& dm = engine.getDeviceManager();

    if (auto device = dm.deviceManager.getCurrentAudioDevice())
    {
        const int numIns = device->getInputChannelNames().size();

        for (int ch = 0; ch < numIns; ch += 2)
            dm.setDeviceInChannelStereo (ch, false);

        props.setValue (inputLayoutKey, true);
    }
}

juce::Array<te::WaveInputDevice*> getInputsFor (te::Engine& engine, bool stereo)
{
    juce::Array<te::WaveInputDevice*> result;
    auto& dm = engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto wi = dm.getWaveInDevice (i))
            if (wi->isEnabled() && wi->getDeviceType() == te::InputDevice::waveDevice
                 && (wi->isStereoPair() == stereo || ConnectStation::isVoice (*wi)))
                result.add (wi);        // su voz, mono, vale tambien en una pista estereo

    return result;
}

te::WaveInputDevice* getAssignedInput (te::AudioTrack& t)
{
    for (auto instance : t.edit.getAllInputDevices())
        if (instance->getTargets().contains (t.itemID))
            if (auto wi = dynamic_cast<te::WaveInputDevice*> (&instance->getInputDevice()))
                return wi;

    return nullptr;
}

void assignInput (te::AudioTrack& t, te::WaveInputDevice* device)
{
    auto& edit = t.edit;
    auto* um = &edit.getUndoManager();
    const bool wasArmed = isArmed (t);

    for (auto instance : edit.getAllInputDevices())
        if (instance->getTargets().contains (t.itemID))
            [[maybe_unused]] auto r = instance->removeTarget (t.itemID, um);

    if (device == nullptr)
        return;

    device->setEnabled (true);
    edit.getTransport().ensureContextAllocated();

    for (auto instance : edit.getAllInputDevices())
    {
        if (&instance->getInputDevice() == device)
        {
            [[maybe_unused]] auto res = instance->setTarget (t.itemID, false, um, 0);
            instance->setRecordingEnabled (t.itemID, wasArmed);
            break;
        }
    }
}

void restoreInputs (te::Edit& edit)
{
    for (auto t : te::getAudioTracks (edit))
    {
        if (isInstrumentTrack (*t) || t->state.getProperty ("txKind").toString().isNotEmpty())   // instrumento, FX o grupo
            continue;

        auto current = getAssignedInput (*t);
        auto valid = getInputsFor (edit.engine, isStereo (*t));

        if (current == nullptr || ! valid.contains (current))
        {
            valid.removeIf ([] (auto w) { return ConnectStation::isVoice (*w); });      // la de Connect se elige, no toca
            assignInput (*t, valid.isEmpty() ? nullptr : valid.getFirst());
        }
    }
}

//==============================================================================
bool isArmed (te::AudioTrack& t)
{
    for (auto instance : t.edit.getAllInputDevices())
        if (instance->getTargets().contains (t.itemID))
            return instance->isRecordingEnabled (t.itemID);

    return false;
}

void setArmed (te::AudioTrack& t, bool arm)
{
    arm = arm && ! Reference::is (t);


    for (auto instance : t.edit.getAllInputDevices())
        if (instance->getTargets().contains (t.itemID))
            instance->setRecordingEnabled (t.itemID, arm);
}

bool anyTrackArmed (te::Edit& edit)
{
    for (auto t : te::getAudioTracks (edit))
        if (isArmed (*t))
            return true;

    return false;
}

//==============================================================================
bool isUserInsert (te::Plugin& p)
{
    return dynamic_cast<te::VolumeAndPanPlugin*> (&p) == nullptr
        && dynamic_cast<te::LevelMeterPlugin*> (&p) == nullptr
        && dynamic_cast<MeterTapPlugin*> (&p) == nullptr
        && dynamic_cast<MonitorControlPlugin*> (&p) == nullptr
        && dynamic_cast<ConnectSendPlugin*> (&p) == nullptr
        && dynamic_cast<ReferencePlugin*> (&p) == nullptr
        && dynamic_cast<ListenPlugin*> (&p) == nullptr
        && dynamic_cast<AutoMutePlugin*> (&p) == nullptr
        && dynamic_cast<TrackGainPlugin*> (&p) == nullptr
        && dynamic_cast<te::AuxSendPlugin*> (&p) == nullptr      // envios: van en su propia seccion
        && dynamic_cast<te::AuxReturnPlugin*> (&p) == nullptr    // retorno de una pista FX
        && ! (bool) p.state.getProperty (txInstrumentId, false);
}

juce::Array<te::Plugin*> getInserts (te::PluginList& list)
{
    juce::Array<te::Plugin*> result;

    for (auto p : list.getPlugins())
        if (isUserInsert (*p))
            result.add (p);

    return result;
}

static const juce::Identifier txSlotId ("txSlot");

/** Las ranuras de getInserts, por orden: cada una por detras de la anterior y, si hay sitio, donde diga el plugin. */
static std::vector<int> slotsOf (const juce::Array<te::Plugin*>& inserts)
{
    std::vector<int> r;
    int next = 0;
    for (int i = 0; i < inserts.size(); ++i)
    {
        const int last = juce::jmax (next, maxInserts - (inserts.size() - i));      // que quepan los que faltan
        next = juce::jlimit (next, last, (int) inserts[i]->state.getProperty (txSlotId, next));
        r.push_back (next++);
    }
    return r;
}

/** Escribe en cada insert la ranura en la que esta, antes de poner o quitar otro. */
static void pinSlots (te::PluginList& list)
{
    const auto inserts = getInserts (list);
    const auto slots = slotsOf (inserts);
    for (int i = 0; i < inserts.size(); ++i)
        if (! inserts[i]->state.hasProperty (txSlotId) || (int) inserts[i]->state[txSlotId] != slots[(size_t) i])
            inserts[i]->state.setProperty (txSlotId, slots[(size_t) i], &inserts[i]->edit.getUndoManager());
}

int slotOf (te::Plugin& p)
{
    auto* list = p.getOwnerList();
    if (list == nullptr) return -1;
    const auto inserts = getInserts (*list);
    const int i = inserts.indexOf (&p);
    return i >= 0 ? slotsOf (inserts)[(size_t) i] : -1;
}

te::Plugin* insertAt (te::PluginList& list, int slot)
{
    const auto inserts = getInserts (list);
    const auto slots = slotsOf (inserts);
    for (int i = 0; i < inserts.size(); ++i) if (slots[(size_t) i] == slot) return inserts[i];
    return nullptr;
}

std::array<te::Plugin*, maxInserts> insertSlots (te::PluginList& list)
{
    std::array<te::Plugin*, maxInserts> r {};
    const auto inserts = getInserts (list);
    const auto slots = slotsOf (inserts);
    for (int i = 0; i < inserts.size(); ++i) if (juce::isPositiveAndBelow (slots[(size_t) i], maxInserts)) r[(size_t) slots[(size_t) i]] = inserts[i];
    return r;
}

int freeSlot (te::PluginList& list)
{
    const auto slots = slotsOf (getInserts (list));
    if (slots.empty()) return 0;
    if (slots.back() + 1 < maxInserts) return slots.back() + 1;
    for (int i = 0; i < maxInserts; ++i) if (std::find (slots.begin(), slots.end(), i) == slots.end()) return i;
    return -1;
}

void keepSettings (te::Plugin& p)
{
    // Lo apunta con un paso de deshacer que no debe quedar: ni suelto, ni al deshacer lo anterior con los ajustes de antes
    auto& um = p.edit.getUndoManager();
    um.beginNewTransaction();
    p.flushPluginStateToValueTree();
    if (um.getNumActionsInCurrentTransaction() == 0) return;
    const auto now = p.state.createCopy();
    um.undoCurrentTransactionOnly();
    for (int i = 0; i < now.getNumProperties(); ++i) p.state.setProperty (now.getPropertyName (i), now.getProperty (now.getPropertyName (i)), nullptr);
}

void keepSettings (te::AudioTrack& t)
{
    for (auto p : t.pluginList) if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr) keepSettings (*p);
}

void removeInsert (te::Plugin& p)
{
    if (auto* list = p.getOwnerList()) pinSlots (*list);
    p.removeFromParent();
}

int removeInserts (const juce::Array<te::AudioTrack*>& tracks)
{
    int n = 0;

    for (auto t : tracks)
        for (auto p : getInserts (t->pluginList))
        {
            p->removeFromParent();
            ++n;
        }

    return n;
}

void insertPluginAt (te::PluginList& list, te::Plugin::Ptr plugin, int slot, bool isMaster)
{
    if (plugin == nullptr)
        return;

    pinSlots (list);
    auto inserts = getInserts (list);
    const auto slots = slotsOf (inserts);
    int index = -1;

    for (int i = 0; i < inserts.size() && index < 0; ++i)
        if (slots[(size_t) i] >= slot)
            index = list.indexOf (inserts[i]);

    if (index < 0)
    {
        // Antes del fader (pistas) o antes de la toma de medida (master): inserts pre-fader
        auto all = list.getPlugins();

        for (int i = 0; i < all.size(); ++i)
        {
            auto* p = all.getObjectPointerUnchecked (i);

            // (y antes de los envios pre-fader: como en Pro Tools, los envios salen tras los inserts)
            if ((! isMaster && (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr
                                  || dynamic_cast<AutoMutePlugin*> (p) != nullptr
                                  || (dynamic_cast<te::AuxSendPlugin*> (p) != nullptr && ! Stems::isBeforeInserts (*p))))
                 || dynamic_cast<MeterTapPlugin*> (p) != nullptr
                 || dynamic_cast<MonitorControlPlugin*> (p) != nullptr)
            {
                index = i;
                break;
            }
        }

        if (index < 0)
            index = list.size();
    }

    plugin->state.setProperty (txSlotId, juce::jlimit (0, maxInserts - 1, slot), &plugin->edit.getUndoManager());
    list.insertPlugin (plugin, index, nullptr);
    pinSlots (list);
}

} // namespace txs::TrackHelpers
