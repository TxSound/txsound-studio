#include "ConnectStation.h"
#include "OutputCheck.h"
#include "InputMonitor.h"
#include "Monitor.h"
#include "Routing.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
    const char* const settingsKey = "txConnectStation";
    const char* const usedKey = "txConnectUsed";            // desde la primera vez, su voz sale en las listas de entradas
    const char* const openingKey = "txConnectOpening";
    const char* const senderKey = "txConnectState.envio";
    const char* const voiceKey = "txConnectState.locucion";
    const char* const senderName = "TxSound Connect Envio";
    const char* const voiceName = "TxSound Connect Locucion";
    const char* const returnName = "TxSound Connect Retorno";
    const juce::Identifier trackId ("txConnectTrack");      // «none»: se ha elegido que en ninguna

    ConnectStation* instance = nullptr;
    std::atomic<bool> inputShown { false };

    // Lo ultimo que se sabe de la reproduccion, para el TC de la copia de seguridad de su voz
    std::atomic<double> playPosition { 0.0 }, playOrigin { 0.0 }, playFps { 25.0 };
    std::atomic<bool> playMoving { false };
    std::atomic<juce::uint32> playSeen { 0 };

    juce::String plain (const juce::String& s)
    {
        return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúàèòü"), "aeiouaeou");
    }
}

std::function<std::unique_ptr<juce::AudioPluginInstance> (const juce::String&)> ConnectStation::makeForTests;

struct ConnectStation::Head : public juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        const bool fresh = juce::Time::getMillisecondCounter() - playSeen.load() < 500;
        const double t = playPosition;
        p.setTimeInSeconds (t);
        p.setTimeInSamples ((juce::int64) std::llround (t * rate));
        p.setIsPlaying (fresh && playMoving);
        p.setBpm (120.0);
        p.setTimeSignature (TimeSignature { 4, 4 });
        p.setFrameRate (FrameRate().withBaseRate ((int) std::ceil (playFps - 1.0e-6)).withPullDown (std::abs (playFps - std::round (playFps)) > 0.01));
        p.setEditOriginTime (playOrigin.load());
        return p;
    }

    std::atomic<double> rate { 48000.0 };
};

//==============================================================================
ConnectStation* ConnectStation::current()       { return instance; }

void ConnectStation::install (te::Engine& e)
{
    inputShown = e.getPropertyStorage().getPropertiesFile().getBoolValue (usedKey, false);

    te::txsExtraInputs = [] (std::vector<te::WaveDeviceDescription>& all)
    {
        if (inputShown)
            all.push_back (te::WaveDeviceDescription (T ("Locución (Connect)"), te::txsExtraChannel, -1, true));
    };

    te::txsExtraAudio = [] (int num) -> const float*    { return instance != nullptr ? instance->takeVoice (num) : nullptr; };
}

ConnectStation::ConnectStation (te::Engine& e)
    : engine (e), devices (e.getDeviceManager().deviceManager), head (std::make_unique<Head>()), direct ((size_t) maxBlock * 2)
{
    const auto v = juce::JSON::parse (engine.getPropertyStorage().getPropertiesFile().getValue (settingsKey));
    settings.openAtStart = v.getProperty ("openAtStart", false);
    settings.chooseTrack = v.getProperty ("chooseTrack", true);
    settings.toTalent = (Direction) juce::jlimit (0, 2, (int) v.getProperty ("toTalent", 0));
    settings.toTalentDb = juce::jlimit (minDb, maxDb, (float) v.getProperty ("toTalentDb", 0.0f));

    for (int i = 0; i < numWho; ++i)
    {
        settings.db[i] = juce::jlimit (minDb, maxDb, (float) v.getProperty ("db" + juce::String (i), 0.0f));
        settings.mute[i] = v.getProperty ("mute" + juce::String (i), false);
    }

    instance = this;
    devices.addAudioCallback (this);
    startTimerHz (30);
}

ConnectStation::~ConnectStation()
{
    stopTimer();
    close();
    devices.removeAudioCallback (this);
    instance = nullptr;
}

void ConnectStation::setSettings (const Settings& s)
{
    settings = s;
    auto* o = new juce::DynamicObject();
    o->setProperty ("openAtStart", s.openAtStart);
    o->setProperty ("chooseTrack", s.chooseTrack);
    o->setProperty ("toTalent", (int) s.toTalent);
    o->setProperty ("toTalentDb", settings.toTalentDb = juce::jlimit (minDb, maxDb, s.toTalentDb));

    for (int i = 0; i < numWho; ++i)
    {
        o->setProperty ("db" + juce::String (i), settings.db[i] = juce::jlimit (minDb, maxDb, s.db[i]));
        o->setProperty ("mute" + juce::String (i), s.mute[i]);
    }

    engine.getPropertyStorage().getPropertiesFile().setValue (settingsKey, juce::JSON::toString (juce::var (o), true));
    updateGains();
    sendDirection (isRecording());
    sendChangeMessage();
}

//==============================================================================
bool ConnectStation::isRecording() const
{
    auto e = getEdit ? getEdit() : nullptr;
    return e != nullptr && e->getTransport().isRecording();
}

static bool opensTo (const ConnectStation::Settings& s, bool recording)
{
    return s.toTalent == ConnectStation::Direction::open || (s.toTalent == ConnectStation::Direction::automatic && ! recording);
}

bool ConnectStation::canSetDirection() const    { return Connect::hasDirectionLevel (Connect::api (getEdit ? getEdit() : nullptr)); }
bool ConnectStation::isDirectionOpen() const    { return ! canSetDirection() || opensTo (settings, isRecording()); }

/** Se repite con el reloj: al volver a conectar, Connect empieza con todo abierto. */
void ConnectStation::sendDirection (bool recording)
{
    if (auto a = Connect::api (getEdit ? getEdit() : nullptr); Connect::hasDirectionLevel (a))
        a->directionToTalent (opensTo (settings, recording) ? juce::Decibels::decibelsToGain (settings.toTalentDb) : 0.0f);
}

void ConnectStation::recordingStarts()
{
    if (isOpen())
        sendDirection (true);
}

//==============================================================================
static std::unique_ptr<juce::PluginDescription> describe (te::Engine& engine, const juce::String& name)
{
    for (auto& d : engine.getPluginManager().knownPluginList.getTypes())
        if (d.name == name && d.pluginFormatName == "VST3" && (juce::File (d.fileOrIdentifier).exists()))
            return std::make_unique<juce::PluginDescription> (d);

    return {};
}

/** Instalado, pero sin buscar todavia los plugins en Ajustes. */
static juce::File installedFile (te::Engine& engine)
{
    for (auto format : engine.getPluginManager().pluginFormatManager.getFormats())
        if (format->getName() == "VST3")
        {
            const auto paths = format->getDefaultLocationsToSearch();

            for (int i = 0; i < paths.getNumPaths(); ++i)
                if (auto f = paths[i].getChildFile ("TxSound Connect.vst3"); f.exists())
                    return f;
        }

    return {};
}

bool ConnectStation::isAvailable() const
{
    return makeForTests || isOpen() || describe (engine, senderName) != nullptr || installedFile (engine).exists();
}

std::unique_ptr<juce::AudioPluginInstance> ConnectStation::create (const juce::String& name, juce::String& path, juce::String& error)
{
    if (makeForTests)
        return makeForTests (name);

    auto& pm = engine.getPluginManager();
    auto d = describe (engine, name);

    if (d == nullptr)
        if (const auto file = installedFile (engine); file.exists())
            for (auto format : pm.pluginFormatManager.getFormats())
                if (format->getName() == "VST3")
                {
                    juce::OwnedArray<juce::PluginDescription> found;
                    pm.knownPluginList.scanAndAddFile (file.getFullPathName(), false, found, *format);
                    d = describe (engine, name);
                }

    if (d == nullptr)
    {
        error = T ("No se encuentra TxSound Connect. Instálalo y vuelve a intentarlo.");
        return {};
    }

    path = d->fileOrIdentifier;
    const double r = rate > 0.0 ? rate.load() : 48000.0;
    return pm.pluginFormatManager.createPluginInstance (*d, r, maxBlock, error);
}

juce::String ConnectStation::open()
{
    if (isOpen())
        return {};

    if (auto e = getEdit ? getEdit() : nullptr; e != nullptr && e->getTransport().isRecording())
        return T ("Se está grabando. Abre la conexión al terminar.");

    auto& props = engine.getPropertyStorage().getPropertiesFile();
    props.setValue (openingKey, true);
    props.saveIfNeeded();

    juce::String error, path, other;
    auto s = create (senderName, path, error);
    auto v = s != nullptr ? create (voiceName, other, error) : nullptr;
    std::unique_ptr<juce::AudioPluginInstance> r[2];

    for (int i = 0; i < 2 && v != nullptr; ++i)
        if ((r[i] = create (returnName, other, error)) != nullptr)
            for (auto p : r[i]->getParameters())
                if (p->getName (64) == "Fuente")
                    p->setValueNotifyingHost ((float) i);       // Direccion o Direccion 2

    props.removeValue (openingKey);
    props.saveIfNeeded();

    if (s == nullptr || v == nullptr || r[0] == nullptr || r[1] == nullptr)
        return error.isNotEmpty() ? error : T ("No se ha podido abrir TxSound Connect.");

    if (path.isNotEmpty())
        Connect::setStation (path);

    auto put = [this] (Box& b, std::unique_ptr<juce::AudioPluginInstance> p, const char* key)
    {
        p->setPlayHead (head.get());
        const juce::SpinLock::ScopedLockType l (b.lock);
        b.plugin = std::move (p);
        if (key != nullptr) restoreState (key, b);
        if (rate > 0.0) b.prepare (rate);
    };
    put (voice, std::move (v), voiceKey);
    put (returns[0], std::move (r[0]), nullptr);
    put (returns[1], std::move (r[1]), nullptr);
    put (sender, std::move (s), senderKey);

    showInput();
    lastSearch = 0;
    timerCallback();

    if (auto e = getEdit ? getEdit() : nullptr)
        sessionOpened (*e);

    sendChangeMessage();
    return {};
}

void ConnectStation::openAtStart()
{
    auto& props = engine.getPropertyStorage().getPropertiesFile();

    // La ultima vez Studio se cerro cargando Connect: esta no se abre solo
    if (props.getBoolValue (openingKey, false))
    {
        props.removeValue (openingKey);
        return;
    }

    if (settings.openAtStart && isAvailable())
        if (const auto error = open(); error.isNotEmpty())
            engine.getUIBehaviour().showWarningAlert ("TxSound Connect", error);
}

void ConnectStation::close()
{
    if (! isOpen())
        return;

    if (closeWindows)
        closeWindows();

    keepState (senderKey, sender);
    keepState (voiceKey, voice);
    Connect::setStation ({});

    // Fuera del cerrojo: cerrar la conexion puede tardar unos segundos
    for (auto b : { &voice, &returns[0], &returns[1], &sender })
    {
        std::unique_ptr<juce::AudioPluginInstance> old;

        {
            const juce::SpinLock::ScopedLockType l (b->lock);
            old = std::move (b->plugin);
        }

        old.reset();
    }

    sendChangeMessage();
}

void ConnectStation::keepState (const char* key, Box& b)
{
    juce::MemoryBlock m;
    b.plugin->getStateInformation (m);
    engine.getPropertyStorage().getPropertiesFile().setValue (key, m.toBase64Encoding());
}

void ConnectStation::restoreState (const char* key, Box& b)
{
    juce::MemoryBlock m;

    if (m.fromBase64Encoding (engine.getPropertyStorage().getPropertiesFile().getValue (key)) && ! m.isEmpty())
        b.plugin->setStateInformation (m.getData(), (int) m.getSize());
}

/** Su voz, en la lista de entradas del motor. A partir de la primera vez, siempre: las sesiones la recuerdan. */
void ConnectStation::showInput()
{
    if (inputShown.exchange (true))
        return;

    engine.getPropertyStorage().getPropertiesFile().setValue (usedKey, true);
    auto& dm = engine.getDeviceManager();
    dm.rescanWaveDeviceList();
    dm.dispatchPendingUpdates();

    if (onInputsChanged)
        onInputsChanged();
}

bool ConnectStation::isRateWrong() const    { return rate > 0.0 && std::abs (rate - 48000.0) > 1.0; }

//==============================================================================
bool ConnectStation::isVoice (const te::InputDevice& d)
{
    auto w = dynamic_cast<const te::WaveInputDevice*> (&d);
    return w != nullptr && ! w->getChannels().empty() && w->getChannels().front().indexInDevice == te::txsExtraChannel;
}

bool ConnectStation::hasVoice (te::AudioTrack& t)
{
    auto in = TrackHelpers::getAssignedInput (t);
    return in != nullptr && isVoice (*in);
}

te::WaveInputDevice* ConnectStation::getVoiceInput() const
{
    auto& dm = engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto w = dm.getWaveInDevice (i); w != nullptr && isVoice (*w))
            return w;

    return nullptr;
}

te::AudioTrack* ConnectStation::getVoiceTrack (te::Edit& e) const
{
    for (auto t : te::getAudioTracks (e))
        if (hasVoice (*t))
            return t;

    return nullptr;
}

void ConnectStation::setVoiceTrack (te::Edit& e, te::AudioTrack* track)
{
    e.getUndoManager().beginNewTransaction (T ("Pista de la Locución"));

    for (auto t : te::getAudioTracks (e))
        if (t != track && hasVoice (*t))
            TrackHelpers::assignInput (*t, nullptr);

    if (track != nullptr && ! hasVoice (*track))
        TrackHelpers::assignInput (*track, getVoiceInput());

    if (track != nullptr) e.state.removeProperty (trackId, nullptr);
    else                  e.state.setProperty (trackId, "none", nullptr);

    e.restartPlayback();
    updateGains();
    sendChangeMessage();
}

bool ConnectStation::soundsLikeVoiceTrack (const juce::String& name)
{
    const auto words = juce::StringArray::fromTokens (plain (name).replaceCharacters ("_-.()[]", "       "), " ", {});
    bool found = false;

    for (auto& w : words)
    {
        if (w.startsWith ("ref") || w == "guia" || w.startsWith ("tot"))
            return false;       // ni las referencias ni los totales se graban encima

        found = found || w == "loc" || w == "vo" || w == "voz" || w.startsWith ("locuc") || w.startsWith ("locut");
    }

    return found;
}

te::AudioTrack* ConnectStation::guessVoiceTrack (te::Edit& e)
{
    for (auto t : te::getAudioTracks (e))
        if (! TrackHelpers::isInstrumentTrack (*t) && Routing::isSourceTrack (*t) && soundsLikeVoiceTrack (t->getName()))
            return t;

    return nullptr;
}

void ConnectStation::sessionOpened (te::Edit& e)
{
    playOrigin = SessionTc::startSeconds (e);
    playFps = (double) SessionTc::rate (e).num / (double) SessionTc::rate (e).den;
    lastSearch = 0;

    // Si la sesion ya la trae, o se ha dicho que en ninguna, no se toca
    if (! isOpen() || ! settings.chooseTrack || getVoiceTrack (e) != nullptr || e.state[trackId].toString() == "none" || ! pluginsIn (e).isEmpty())
        return;

    if (auto t = guessVoiceTrack (e))
        if (auto in = getVoiceInput())
        {
            e.getUndoManager().beginNewTransaction (T ("Pista de la Locución"));
            TrackHelpers::assignInput (*t, in);
            e.restartPlayback();
        }
}

juce::Array<te::Plugin*> ConnectStation::pluginsIn (te::Edit& e)
{
    juce::Array<te::Plugin*> r;

    for (auto p : te::getAllPlugins (e, false))
        if (auto x = dynamic_cast<te::ExternalPlugin*> (p); x != nullptr && x->desc.name.startsWith ("TxSound Connect"))
            r.add (p);

    return r;
}

void ConnectStation::removePluginsFrom (te::Edit& e)
{
    e.getUndoManager().beginNewTransaction (T ("Quitar los plugins de Connect"));
    juce::ReferenceCountedArray<te::Plugin> all;
    for (auto p : pluginsIn (e)) all.add (p);
    for (auto p : all) p->removeFromParent();
    if (current() != nullptr) current()->lastSearch = 0;
}

//==============================================================================
void ConnectStation::timerCallback()
{
    if (! isOpen())
        return;

    // Recorrer los plugins de la sesion en cada vuelta no hace falta
    if (const auto now = juce::Time::getMillisecondCounter(); lastSearch == 0 || now - lastSearch > 400)
    {
        lastSearch = now;
        bool s = false, v = false, r = false;

        if (auto e = getEdit ? getEdit() : nullptr)
            for (auto p : pluginsIn (*e))
            {
                const auto name = dynamic_cast<te::ExternalPlugin*> (p)->desc.name;
                s = s || name == senderName;
                v = v || name == voiceName;
                r = r || name == returnName;
            }

        senderInEdit = s;
        voiceInEdit = v;
        returnInEdit = r;
    }

    updateGains();
    sendDirection (isRecording());
}

void ConnectStation::updateGains()
{
    const float monitor = Monitor::getGain();
    auto level = [&] (Who w) { return settings.mute[w] ? 0.0f : juce::Decibels::decibelsToGain (settings.db[w]) * monitor; };

    // Su voz: sin sesion, o si ninguna pista la tiene, siempre. Si no, lo que diga el altavoz de la pista, con su fader y su mute
    float track = 1.0f;

    if (auto e = getEdit ? getEdit() : nullptr)
    {
        bool any = false;
        float top = 0.0f;

        for (auto t : te::getAudioTracks (*e))
            if (hasVoice (*t))
            {
                any = true;

                if (InputMonitor::isHeard (*t) && ! t->isMuted (true))
                    top = juce::jmax (top, t->getVolumePlugin() != nullptr ? juce::Decibels::decibelsToGain (t->getVolumePlugin()->getVolumeDb()) : 1.0f);
            }

        if (any)
            track = top;
    }

    gains[talent] = voiceInEdit ? 0.0f : level (talent) * track;
    gains[direction] = returnInEdit ? 0.0f : level (direction);
    gains[direction2] = returnInEdit ? 0.0f : level (direction2);

    // Por donde salen los monitores
    auto out = Monitor::getOutput (engine);
    if (out == nullptr) out = engine.getDeviceManager().getDefaultWaveOutDevice();

    if (out != nullptr && ! out->getChannels().empty())
    {
        outLeft = out->getChannels().front().indexInDevice;
        outRight = out->getChannels().back().indexInDevice;
    }
}

//==============================================================================
bool ConnectStation::Box::process (int num)
{
    const juce::SpinLock::ScopedTryLockType l (lock);

    if (! l.isLocked() || plugin == nullptr || plugin->isSuspended())
        return false;

    midi.clear();
    juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), channels, num);
    plugin->processBlock (part, midi);
    return true;
}

void ConnectStation::Box::prepare (double r)
{
    if (plugin == nullptr)
        return;

    plugin->setNonRealtime (false);
    plugin->releaseResources();
    plugin->prepareToPlay (r, maxBlock);
    channels = juce::jlimit (2, maxChannels, juce::jmax (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()));
}

void ConnectStation::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    const double r = d != nullptr ? d->getCurrentSampleRate() : 0.0;
    rate = r;
    head->rate = r > 0.0 ? r : 48000.0;
    directCount = 0;

    if (r > 0.0)
        for (auto b : { &sender, &voice, &returns[0], &returns[1] })
        {
            const juce::SpinLock::ScopedLockType l (b->lock);
            b->prepare (r);
        }
}

const float* ConnectStation::takeVoice (int num)
{
    if (num > maxBlock)
        return nullptr;

    if (directCount + num > (int) direct.size())
        directCount = 0;                    // nadie lo esta sacando por los monitores

    voice.buffer.clear();

    if (voiceInEdit || ! voice.process (num))
        voice.buffer.clear();               // la lee el plugin de la sesion, o no hay conexion

    auto from = voice.buffer.getReadPointer (0);
    std::copy (from, from + num, direct.begin() + directCount);
    directCount += num;
    return from;
}

void ConnectStation::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)        // se suma a lo que saca la sesion
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], n);

    const int left = outLeft, right = outRight;

    auto play = [&] (Who w, const float* from, int start, int num)
    {
        const float wanted = gains[w], step = (wanted - lastGain[w]) / (float) num;
        float g = lastGain[w], top = 0.0f;

        for (int i = 0; i < num; ++i)
        {
            g += step;
            const float v = from[i] * g;
            top = juce::jmax (top, std::abs (from[i]));
            if (juce::isPositiveAndBelow (left, numOut) && out[left] != nullptr) out[left][start + i] += v;
            if (right != left && juce::isPositiveAndBelow (right, numOut) && out[right] != nullptr) out[right][start + i] += v;
        }

        lastGain[w] = wanted;
        auto before = peaks[w].load();
        while (top > before && ! peaks[w].compare_exchange_weak (before, top)) {}
    };

    for (int start = 0; start < n; start += maxBlock)
    {
        const int num = juce::jmin (maxBlock, n - start);

        // La acaba de leer el motor para la pista. Si no lo ha hecho (sin entrada en la lista, o parado), se lee aqui
        if (directCount < num)
            takeVoice (num - directCount);

        play (talent, direct.data(), start, num);
        std::copy (direct.begin() + juce::jmin (num, directCount), direct.begin() + directCount, direct.begin());
        directCount = juce::jmax (0, directCount - num);

        for (int i = 0; i < 2; ++i)
        {
            returns[i].buffer.clear();

            if (! returnInEdit && returns[i].process (num))
                play (i == 0 ? direction : direction2, returns[i].buffer.getReadPointer (0), start, num);
        }
    }

    OutputCheck::heard (OutputCheck::connect, out, numOut, n);
}

void ConnectStation::sendProgramme (const juce::AudioBuffer<float>& b, int start, int num, double seconds, bool playing)
{
    playPosition = seconds;
    playMoving = playing;
    playSeen = juce::Time::getMillisecondCounter();
    auto s = instance;

    if (s == nullptr || s->senderInEdit || b.getNumChannels() == 0)
        return;

    for (int done = 0; done < num; done += maxBlock)
    {
        const int n = juce::jmin (maxBlock, num - done);

        for (int c = 0; c < s->sender.buffer.getNumChannels(); ++c)
            s->sender.buffer.copyFrom (c, 0, b, juce::jmin (c, b.getNumChannels() - 1), start + done, n);

        s->sender.process (n);
    }
}

//==============================================================================
const char* ConnectSendPlugin::xmlTypeName = "txconnectsend";

void ConnectSendPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer != nullptr && fc.bufferNumSamples > 0 && ! fc.isRendering)
        ConnectStation::sendProgramme (*fc.destBuffer, fc.bufferStartSample, fc.bufferNumSamples, fc.editTime.getStart().inSeconds(), fc.isPlaying);
}

} // namespace txs
