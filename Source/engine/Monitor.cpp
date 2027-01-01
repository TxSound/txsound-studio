#include "Monitor.h"
#include "OutputCheck.h"
#include "MeterDetector.h"
#include "ConnectStation.h"
#include "Listen.h"
#include "Reference.h"
#include "Solo.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
    const char* pluginsKey = "txMonitorPlugins";
    const char* loadingKey = "txMonitorLoading";
    const char* controlsKey = "txMonitorControls";
    const char* outputKey = "txMonitorOutput";

    std::map<te::Edit*, Monitor*>& instances()      { static std::map<te::Edit*, Monitor*> m; return m; }

    // Los lee el hilo de audio
    std::atomic<float> levelDb { 0.0f }, talkDb { 0.0f }, peaks[2] { 0.0f, 0.0f };
    MeterDetector& detector()       { static MeterDetector d; return d; }
    std::atomic<bool> dimOn { false }, monoOn { false }, muteOn { false };

    /** Lo que pone Studio en la ruta: no se guarda ni se ve. */
    bool isInternal (const juce::ValueTree& v)
    {
        const auto type = v[te::IDs::type].toString();
        return type == MonitorControlPlugin::xmlTypeName || type == ConnectSendPlugin::xmlTypeName || type == ReferencePlugin::xmlTypeName || type == ListenPlugin::xmlTypeName;
    }

    float targetGain()
    {
        if (muteOn || levelDb <= Monitor::minDb)
            return 0.0f;

        return juce::Decibels::decibelsToGain (levelDb + talkDb + (dimOn ? Monitor::dimDb : 0.0f));
    }
}

void Monitor::install()
{
    OutputCheck::install();
    te::txsMonitorPlugins = [] (te::Edit& e) -> te::PluginList*
    {
        auto m = of (e);
        return m != nullptr ? &m->plugins : nullptr;
    };

    te::txsMonitorDevice = [] (te::Edit& e) -> te::OutputDevice* { return of (e) != nullptr ? getOutput (e.engine) : nullptr; };
}

Monitor* Monitor::of (te::Edit& e)
{
    auto it = instances().find (&e);
    return it != instances().end() ? it->second : nullptr;
}

Monitor::Monitor (te::Edit& e) : edit (e), state (te::IDs::MASTERPLUGINS), plugins (e)
{
    auto& settings = edit.engine.getPropertyStorage().getPropertiesFile();

    // Un plugin que cierra Studio al cargarse lo cerraria en todas las sesiones: si paso la ultima vez, se deja fuera
    if (settings.getBoolValue (loadingKey, false))
    {
        settings.removeValue (pluginsKey);
        skipped = true;
    }
    else if (auto xml = settings.getXmlValue (pluginsKey))
    {
        if (auto saved = juce::ValueTree::fromXml (*xml); saved.hasType (state.getType()))
            state = saved;
    }

    for (int i = state.getNumChildren(); --i >= 0;)
        if (isInternal (state.getChild (i)))
            state.removeChild (i, nullptr);

    const bool any = state.getNumChildren() > 0;
    te::EditItemID::remapIDs (state, nullptr, edit);        // sus identificadores no pueden chocar con los de la sesion

    juce::ValueTree control (te::IDs::PLUGIN);
    control.setProperty (te::IDs::type, MonitorControlPlugin::xmlTypeName, nullptr);
    te::EditItemID::readOrCreateNewID (edit, control);
    state.appendChild (control, nullptr);

    // Lo que oyen por Connect sale de aqui, antes de la correccion de sala y del nivel de los monitores
    juce::ValueTree send (te::IDs::PLUGIN);
    send.setProperty (te::IDs::type, ConnectSendPlugin::xmlTypeName, nullptr);
    te::EditItemID::readOrCreateNewID (edit, send);
    state.addChild (send, 0, nullptr);

    if (any)
    {
        settings.setValue (loadingKey, true);
        settings.saveIfNeeded();
    }

    plugins.initialise (state);

    if (any || skipped)
    {
        settings.removeValue (loadingKey);
        settings.saveIfNeeded();
    }

    state.addListener (this);
    watchInstances();
    startTimer (250);
    instances()[&edit] = this;
    Reference::listen (edit, -1);
    Reference::refresh (edit);
    Solo::refresh (edit);           // que las de «Solo escucha» nazcan con su mute
    edit.restartPlayback();
}

void Monitor::updateReferences()
{
    // El orden: las de «Solo escucha» que tambien van a Connect, lo que va a Connect, las demas de «Solo escucha» y A, B y C.
    // Despues, los inserts
    auto same = [] (const juce::ValueTree& v, const te::AudioTrack& t) { return te::EditItemID::fromProperty (v, te::IDs::sidechainSourceID) == t.itemID; };
    auto fresh = [this] (const char* type, const te::AudioTrack& t)
    {
        juce::ValueTree v (te::IDs::PLUGIN), wires (te::IDs::SIDECHAINCONNECTIONS);
        v.setProperty (te::IDs::type, type, nullptr);
        v.setProperty (te::IDs::sidechainSourceID, t.itemID, nullptr);
        te::EditItemID::readOrCreateNewID (edit, v);

        for (int c = 0; c < 4; ++c)         // 0 y 1: la mezcla; 2 y 3: la pista
        {
            juce::ValueTree w (te::IDs::SIDECHAINCONNECTION);
            w.setProperty (te::IDs::srcChan, c, nullptr);
            w.setProperty (te::IDs::dstChan, c, nullptr);
            wires.appendChild (w, nullptr);
        }

        v.appendChild (wires, nullptr);
        return v;
    };

    juce::Array<te::AudioTrack*> shared, own;
    for (auto t : te::getAudioTracks (edit))
        if (Listen::is (*t)) (Listen::isSharedByConnect (*t) ? shared : own).add (t);

    // Lo que sobra, fuera
    const auto send = state.getChildWithProperty (te::IDs::type, ConnectSendPlugin::xmlTypeName);
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto v = state.getChild (i);
        const auto type = v[te::IDs::type].toString();
        bool wanted = true;
        if (type == ReferencePlugin::xmlTypeName)
        {
            auto t = Reference::find (edit, v["txRefSlot"]);
            wanted = t != nullptr && same (v, *t);
        }
        else if (type == ListenPlugin::xmlTypeName)
        {
            auto& list = i < state.indexOf (send) ? shared : own;
            wanted = std::any_of (list.begin(), list.end(), [&] (te::AudioTrack* t) { return same (v, *t); });
        }
        if (! wanted) state.removeChild (i, nullptr);
    }

    // Lo que falta, en su sitio
    auto placeListeners = [&] (const juce::Array<te::AudioTrack*>& list, int from, int to)
    {
        for (auto t : list)
        {
            bool there = false;
            for (int i = from; i < to; ++i) there = there || (state.getChild (i)[te::IDs::type].toString() == ListenPlugin::xmlTypeName && same (state.getChild (i), *t));
            if (! there) { state.addChild (fresh (ListenPlugin::xmlTypeName, *t), to, nullptr); ++to; }
        }
        return to;
    };
    int at = placeListeners (shared, 0, state.indexOf (send)) + 1;
    int end = at;
    while (state.getChild (end)[te::IDs::type].toString() == ListenPlugin::xmlTypeName) ++end;
    at = placeListeners (own, at, end);

    for (int i = 0; i < Reference::slots; ++i)
    {
        auto t = Reference::find (edit, i);
        if (t == nullptr) continue;
        if (! state.getChildWithProperty ("txRefSlot", i).isValid())
        {
            auto v = fresh (ReferencePlugin::xmlTypeName, *t);
            v.setProperty ("txRefSlot", i, nullptr);
            state.addChild (v, at, nullptr);
        }
        ++at;
    }
}

Monitor::~Monitor()
{
    cancelPendingUpdate();
    stopTimer();
    save();
    watchInstances (true);
    state.removeListener (this);

    for (auto p : plugins.getPlugins())
        p->windowState->closeWindowExplicitly();

    instances().erase (&edit);
    edit.getTransport().freePlaybackContext();      // la reproduccion aun los tiene cogidos
    plugins.releaseObjects();
}

/** Se entera de lo que cambia dentro de cada plugin. El plugin se puede volver a crear (al cambiar de tarjeta, por ejemplo). */
void Monitor::watchInstances (bool stop)
{
    std::vector<Watched> now;
    auto instanceOf = [] (te::Plugin* p) { return dynamic_cast<te::ExternalPlugin&> (*p).getAudioPluginInstance(); };

    for (auto& w : watched)
        if (w.instance != nullptr && instanceOf (w.plugin.get()) == w.instance) w.instance->removeListener (this);

    if (! stop)
        for (auto p : plugins.getPlugins())
            if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr)
            {
                auto* i = instanceOf (p);
                if (i != nullptr) i->addListener (this);
                now.push_back ({ p, i });
            }

    watched = std::move (now);
}

void Monitor::markDirty()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (! dirty) firstChange = now;
    lastChange = now;
    dirty = touched = true;
}

void Monitor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    bool open = false, same = true;
    size_t n = 0;

    for (auto p : plugins.getPlugins())
    {
        open = open || p->windowState->pluginWindow != nullptr;
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
        {
            same = same && n < watched.size() && watched[n].plugin.get() == p && watched[n].instance == ext->getAudioPluginInstance();
            ++n;
        }
    }

    if (! same || n != watched.size()) watchInstances();
    if (changes.exchange (false)) markDirty();
    if (open) touched = true;
    const bool closed = windowOpen && ! open;
    windowOpen = open;

    // Un segundo despues del ultimo cambio; si no para de cambiar, cada cinco
    const bool settled = dirty && (now - lastChange >= 1000 || now - firstChange >= 5000);
    if (closed || settled || (open && now - lastLook >= 5000)) save();
}

/** Los ajustes del plugin, a su arbol. Como flushPluginStateToValueTree, pero sin suspender el proceso: se puede hacer sonando. */
static void capture (te::ExternalPlugin& p)
{
    auto* i = p.getAudioPluginInstance();
    if (i == nullptr) return;
    juce::MemoryBlock chunk;
    i->getStateInformation (chunk);
    if (chunk.getSize() == 0) return;                   // no ha sabido darlos: lo que habia sigue valiendo
    if (i->getNumPrograms() > 0) p.state.setProperty (te::IDs::programNum, i->getCurrentProgram(), nullptr);
    p.state.setProperty (te::IDs::state, chunk.toBase64Encoding(), nullptr);
}

void Monitor::save()
{
    {
        const juce::ScopedValueSetter<bool> busy (capturing, true);
        if (changes.exchange (false)) touched = true;

        for (auto p : plugins.getPlugins())
        {
            if (isInternal (p->state)) continue;
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext == nullptr || ! p->state.hasProperty (te::IDs::uid)) p->flushPluginStateToValueTree();
            else if (touched || ! p->state.hasProperty (te::IDs::state)) capture (*ext);
        }
    }

    dirty = false;
    lastLook = juce::Time::getMillisecondCounter();
    auto copy = state.createCopy();

    for (int i = copy.getNumChildren(); --i >= 0;)
    {
        auto c = copy.getChild (i);

        if (isInternal (c))
            copy.removeChild (i, nullptr);
        else
            for (int k = c.getNumChildren(); --k >= 0;)
                if (c.getChild (k).hasType (te::IDs::AUTOMATIONCURVE))      // la escucha no se automatiza
                    c.removeChild (k, nullptr);
    }

    auto& settings = edit.engine.getPropertyStorage().getPropertiesFile();

    const auto xml = copy.getNumChildren() > 0 ? copy.createXml() : nullptr;
    const auto text = xml != nullptr ? xml->toString() : juce::String();
    if (text == written && settings.containsKey (pluginsKey) == (xml != nullptr)) return;

    if (xml == nullptr) settings.removeValue (pluginsKey);
    else                settings.setValue (pluginsKey, xml.get());

    if (settings.saveIfNeeded()) written = text;        // si el disco no deja, se vuelve a intentar
}

double Monitor::getLatency()
{
    double total = 0.0;

    for (auto p : plugins.getPlugins())
        if (p->isEnabled())
            total += p->getLatencySeconds();

    return total;
}

void Monitor::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& i)
{
    if (capturing || ! v.hasType (te::IDs::PLUGIN) || isInternal (v)) return;
    if (i == te::IDs::enabled) triggerAsyncUpdate();
    markDirty();            // los basicos de Studio guardan sus mandos en el arbol
}

void Monitor::listChanged (const juce::ValueTree& parent)
{
    if (capturing) return;
    if (parent == state) triggerAsyncUpdate();
    else markDirty();
}

void Monitor::handleAsyncUpdate()
{
    watchInstances();
    edit.restartPlayback();     // Tracktion solo vigila lo que cuelga de la sesion
    save();
}

//==============================================================================
Monitor::Controls Monitor::get()
{
    return { levelDb, dimOn, monoOn, muteOn };
}

void Monitor::set (te::Engine& engine, Controls c)
{
    levelDb = juce::jlimit (minDb, maxDb, c.levelDb);
    dimOn = c.dim;
    monoOn = c.mono;
    muteOn = c.mute;
    engine.getPropertyStorage().getPropertiesFile().setValue (controlsKey, juce::String (levelDb.load(), 1) + (c.dim ? " dim" : "")
                                                                               + (c.mono ? " mono" : "") + (c.mute ? " mute" : ""));
}

void Monitor::load (te::Engine& engine)
{
    const auto s = juce::StringArray::fromTokens (engine.getPropertyStorage().getPropertiesFile().getValue (controlsKey, "0"), false);
    levelDb = juce::jlimit (minDb, maxDb, s[0].getFloatValue());
    dimOn = s.contains ("dim");
    monoOn = s.contains ("mono");
    muteOn = s.contains ("mute");
}

void Monitor::setTalkDim (float db)     { talkDb = juce::jmin (0.0f, db); }
float Monitor::getTalkDim()             { return talkDb; }
float Monitor::getGain()                { return targetGain(); }

static te::WaveOutputDevice* savedOutput (te::Engine& engine)
{
    const auto id = engine.getPropertyStorage().getPropertiesFile().getValue (outputKey);
    auto& dm = engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveOutDevices() && id.isNotEmpty(); ++i)
        if (auto d = dm.getWaveOutDevice (i); d != nullptr && d->getDeviceID() == id)
            return d;

    return nullptr;
}

te::WaveOutputDevice* Monitor::getOutput (te::Engine& engine)
{
    auto d = savedOutput (engine);
    return d != nullptr && d->isEnabled() && d != engine.getDeviceManager().getDefaultWaveOutDevice() ? d : nullptr;
}

bool Monitor::isOutputMissing (te::Engine& engine)
{
    return engine.getPropertyStorage().getPropertiesFile().getValue (outputKey).isNotEmpty() && savedOutput (engine) == nullptr;
}

void Monitor::setOutput (te::Engine& engine, te::WaveOutputDevice* d)
{
    auto& settings = engine.getPropertyStorage().getPropertiesFile();

    if (d == nullptr || d == engine.getDeviceManager().getDefaultWaveOutDevice())
        settings.removeValue (outputKey);
    else
    {
        settings.setValue (outputKey, d->getDeviceID());

        if (! d->isEnabled())
            d->setEnabled (true);           // Tracktion rehace la lista: d puede dejar de existir
    }

    settings.saveIfNeeded();

    for (auto& i : instances())
        i.first->restartPlayback();
}

float Monitor::getAndResetPeak (int channel)
{
    return juce::Decibels::gainToDecibels (peaks[juce::jlimit (0, 1, channel)].exchange (0.0f), -100.0f);
}

float Monitor::getReading (int channel)     { return detector().get (channel); }

//==============================================================================
const char* MonitorControlPlugin::xmlTypeName = "txmonitor";

MonitorControlPlugin::MonitorControlPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}

MonitorControlPlugin::~MonitorControlPlugin()
{
    notifyListenersOfDeletion();
}

void MonitorControlPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    gain.reset (info.sampleRate, 0.02);
    mono.reset (info.sampleRate, 0.02);
    gain.setCurrentAndTargetValue (targetGain());
    mono.setCurrentAndTargetValue (monoOn ? 1.0f : 0.0f);
}

void MonitorControlPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& b = *fc.destBuffer;
    const int channels = b.getNumChannels(), start = fc.bufferStartSample, n = fc.bufferNumSamples;
    gain.setTargetValue (targetGain());
    mono.setTargetValue (monoOn ? 1.0f : 0.0f);

    // Sin nada que hacer, la senal pasa intacta
    const bool untouched = ! gain.isSmoothing() && ! mono.isSmoothing() && gain.getTargetValue() == 1.0f && mono.getTargetValue() == 0.0f;

    for (int i = 0; i < n && ! untouched; ++i)
    {
        const float g = gain.getNextValue(), m = mono.getNextValue();

        if (channels >= 2 && m > 0.0f)
        {
            auto l = b.getWritePointer (0, start + i), r = b.getWritePointer (1, start + i);
            const float mid = 0.5f * (*l + *r);
            *l += (mid - *l) * m;
            *r += (mid - *r) * m;
        }

        for (int c = 0; c < channels; ++c)
            b.getWritePointer (c, start)[i] *= g;
    }

    for (int c = 0; c < juce::jmin (2, channels); ++c)
    {
        const float p = b.getMagnitude (c, start, n);
        auto prev = peaks[c].load();
        while (p > prev && ! peaks[c].compare_exchange_weak (prev, p)) {}
    }

    if (channels > 0)
        detector().process (b.getReadPointer (0, start), channels > 1 ? b.getReadPointer (1, start) : nullptr, n, sampleRate);

    if (channels == 1)
        peaks[1] = peaks[0].load();
}

} // namespace txs
