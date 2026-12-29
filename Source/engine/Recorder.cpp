#include "Recorder.h"
#include "PreRecord.h"
#include "ConnectStation.h"
#include "Takes.h"
#include "ClipGain.h"
#include "TrackHelpers.h"
#include "Talkback.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

static const juce::Identifier txRecMode ("txRecMode"), txPreRoll ("txPreRoll"), txPreRollOn ("txPreRollOn"), txPostRoll ("txPostRoll"), txPostRollOn ("txPostRollOn"), txLayered ("txLayered");
static std::atomic<bool> muteWhileRecording { true };

static constexpr double minPunch = 0.5, minLoop = 2.0;     // limites de Tracktion

//==============================================================================
static juce::Array<Recorder*>& active()         { static juce::Array<Recorder*> a; return a; }

Recorder::Recorder (te::Edit& e) : edit (e)
{
    muteWhileRecording = mode (edit) == Mode::replace;
    edit.getTransport().addListener (this);
    active().add (this);
    te::txsRecordPreRoll = [] (te::Edit& ed) { return isPreRollOn (ed) ? preRoll (ed) : 0.0; };
    te::txsBeforeRecorded = beforeRecorded;
    te::txsBeforeMaxSeconds = PreRecord::seconds (edit.engine);
}

Recorder::~Recorder()
{
    edit.getTransport().removeListener (this);
    active().removeFirstMatchingValue (this);
}

Recorder::Mode Recorder::mode (const te::Edit& e)
{
    return e.state[txRecMode].toString() == "mix" ? Mode::mix : Mode::replace;
}

void Recorder::setMode (te::Edit& e, Mode m)
{
    e.state.setProperty (txRecMode, m == Mode::mix ? "mix" : "replace", nullptr);
    muteWhileRecording = m == Mode::replace;
}

bool Recorder::shouldMuteWhileRecording()               { return muteWhileRecording; }
bool Recorder::isPunchOn (const te::Edit& e)            { return e.recordingPunchInOut; }

static double rollOf (const te::Edit& e, const juce::Identifier& id)
{
    const double s = e.state.getProperty (id, 2.0);
    return s > 0.0 ? s : 2.0;
}

static void setRoll (te::Edit& e, const juce::Identifier& value, const juce::Identifier& on, double s)
{
    if (s > 0.0) e.state.setProperty (value, juce::jmin (30.0, s), nullptr);
    e.state.setProperty (on, s > 0.0, nullptr);
}

double Recorder::preRoll (const te::Edit& e)            { return rollOf (e, txPreRoll); }
double Recorder::postRoll (const te::Edit& e)           { return rollOf (e, txPostRoll); }
void Recorder::setPreRoll (te::Edit& e, double s)       { setRoll (e, txPreRoll, txPreRollOn, s); }
void Recorder::setPostRoll (te::Edit& e, double s)      { setRoll (e, txPostRoll, txPostRollOn, s); }
void Recorder::setPreRollOn (te::Edit& e, bool on)      { e.state.setProperty (txPreRollOn, on, nullptr); }
void Recorder::setPostRollOn (te::Edit& e, bool on)     { e.state.setProperty (txPostRollOn, on, nullptr); }
bool Recorder::isPostRollOn (const te::Edit& e)         { return e.state.getProperty (txPostRollOn, false); }

bool Recorder::isPreRollOn (const te::Edit& e)
{
    if (e.state.hasProperty (txPreRollOn))
        return e.state[txPreRollOn];

    // Sesion anterior a la 0.61: solo con el pinchazo, y 0 era «Sin»
    return isPunchOn (e) && (double) e.state.getProperty (txPreRoll, 2.0) > 0.0;
}

bool Recorder::isLayered (const te::Clip& c)            { return (bool) c.state.getProperty (txLayered, false); }

static double zoneLength (te::Edit& e)                  { return e.getTransport().getLoopRange().getLength().inSeconds(); }

juce::String Recorder::setPunch (te::Edit& e, bool on)
{
    if (on && zoneLength (e) < minPunch)
        return T ("Marca antes en la regla la zona del pinchazo: arrastra desde el punto de entrada hasta el de salida (medio segundo como mínimo).");

    if (on)
        e.getTransport().looping = false;

    e.recordingPunchInOut = on;
    return {};
}

juce::String Recorder::setLoop (te::Edit& e, bool on)
{
    if (on && zoneLength (e) <= 0.0)
        return T ("Arrastra sobre la regla para marcar la zona que se repetirá.");

    if (on)
        e.recordingPunchInOut = false;

    e.getTransport().looping = on;
    return {};
}

/** Posicion exacta (la del transporte se actualiza unas veces por segundo). */
static double now (te::TransportControl& tr)
{
    if (auto pc = tr.getCurrentPlaybackContext(); pc != nullptr && tr.isPlaying())
        return pc->getPosition().inSeconds();

    return tr.getPosition().inSeconds();
}

juce::String Recorder::press()
{
    auto& tr = edit.getTransport();

    if (tr.isRecording())
    {
        tr.stopRecording (false);       // sale del pinchazo; la reproduccion sigue
        return {};
    }

    if (! TrackHelpers::anyTrackArmed (edit))
        return T ("No hay ninguna pista armada. Pulsa el botón R de la pista que quieres grabar.");

    if (tr.looping && zoneLength (edit) < minLoop)
        return T ("Para grabar en ciclo, la zona debe durar al menos 2 segundos.");

    if (isPunchOn (edit))
    {
        if (zoneLength (edit) < minPunch)
            return T ("La zona del pinchazo debe durar al menos medio segundo.");

        const auto zone = tr.getLoopRange();

        if (tr.isPlaying())
        {
            if (now (tr) >= zone.getStart().inSeconds())
                return T ("El cursor ya ha pasado el punto de entrada. Para, o quita el pinchazo in/out para entrar al vuelo.");
        }
        else
        {
            const double in = zone.getStart().inSeconds(), pre = isPreRollOn (edit) ? preRoll (edit) : 0.0, cursor = tr.getPosition().inSeconds();

            if (pre > 0.0 || cursor > in)
                tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, in - pre)));
        }
    }

    const bool wasPlaying = tr.isPlaying();
    tr.record (false);

    if (! tr.isRecording())
        return T ("No se ha podido empezar a grabar. Comprueba en Ajustes > Audio que la entrada de la pista está activa.");

    // Tracktion da por buena la grabacion aunque no haya podido crear el archivo: sin esto, diria que graba sin grabar nada
    bool anyRecording = false;

    for (auto in : edit.getAllInputDevices())
        anyRecording = anyRecording || in->isRecording();

    if (! anyRecording)
    {
        if (wasPlaying) tr.stopRecording (true);
        else            tr.stop (true, false);

        return T ("No se está grabando: no se ha podido crear el archivo de audio. Comprueba que hay sitio en el disco y que se puede escribir en la carpeta Audio de la sesión.");
    }

    if (isPunchOn (edit))
    {
        if (isPostRollOn (edit))
            stopLater (tr.getLoopRange().getEnd().inSeconds() + postRoll (edit), tr.getLoopRange().getStart().inSeconds());
        else
            startTimer (100);
    }

    return {};
}

bool Recorder::playRange (double start, double end)
{
    auto& tr = edit.getTransport();
    const double pre = isPreRollOn (edit) ? preRoll (edit) : 0.0, post = isPostRollOn (edit) ? postRoll (edit) : 0.0;
    const double cursor = tr.getPosition().inSeconds();

    // Con el cursor llevado a otro sitio se quiere oir desde ahi
    if (tr.isPlaying() || tr.looping || end <= start || pre + post <= 0.0 || cursor < start - pre - 0.001 || cursor > end + post + 0.001)
        return false;

    tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, start - pre)));
    tr.play (false);

    if (tr.isPlaying())
        stopLater (end + post, start);

    return true;
}

void Recorder::stopLater (double at, double back)
{
    stopAt = at;
    backTo = back;
    lastSeen = now (edit.getTransport());
    lastTime = juce::Time::getMillisecondCounter();
    startTimer (15);
}

/** true mientras haya una parada pendiente. */
bool Recorder::checkStop()
{
    if (! stopAt)
        return false;

    auto& tr = edit.getTransport();
    const double at = now (tr);
    const auto time = juce::Time::getMillisecondCounter();
    const bool jumped = at > lastSeen + 0.5 + (time - lastTime) * 0.01;      // se ha llevado el cursor mas alla: ya no toca parar
    lastSeen = at;
    lastTime = time;

    if (! tr.isPlaying() || tr.looping || (tr.isRecording() && ! isPunchOn (edit)) || (jumped && at > *stopAt))
    {
        stopAt.reset();
        return false;
    }

    // Del pinchazo se sale antes: Tracktion necesita 0,8 s despues del out
    if (at < *stopAt || (tr.isRecording() && at <= tr.getLoopRange().getEnd().inSeconds() + 1.0))
        return true;

    stopAt.reset();
    stopTimer();
    tr.stop (false, false);
    tr.setPosition (te::TimePosition::fromSeconds (backTo));
    return false;
}

bool Recorder::pressFor (te::Edit* e)
{
    for (auto r : active())
    {
        if (&r->edit != e)
            continue;

        if (auto m = r->press(); m.isNotEmpty())
            e->engine.getUIBehaviour().showWarningMessage (m);

        return true;
    }

    return false;
}

int Recorder::retrospectiveMinutes (te::Engine& e)
{
    const int seconds = e.getPropertyStorage().getProperty (te::SettingID::retrospectiveRecord, 60);
    return juce::jlimit (1, maxRetrospectiveMinutes, seconds / 60);
}

void Recorder::setRetrospectiveMinutes (te::Engine& e, int minutes)
{
    minutes = juce::jlimit (1, maxRetrospectiveMinutes, minutes);
    e.getPropertyStorage().setProperty (te::SettingID::retrospectiveRecord, minutes * 60);
    auto& dm = e.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto w = dm.getWaveInDevice (i))
            w->updateRetrospectiveBufferLength (minutes * 60.0);
}

int Recorder::retrospectiveMegabytes (te::Engine& e, int minutes)
{
    auto& dm = e.getDeviceManager();
    int channels = 0;

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto w = dm.getWaveInDevice (i); w != nullptr && w->isEnabled() && w->getDeviceType() == te::InputDevice::waveDevice)
            channels += w->getChannelSet().size();

    return juce::roundToInt (channels * dm.getSampleRate() * 60.0 * minutes * sizeof (float) / 1048576.0);
}

juce::String Recorder::recoverLast()
{
    auto& tr = edit.getTransport();

    if (tr.isRecording())
        return T ("Ya se está grabando.");

    if (! TrackHelpers::anyTrackArmed (edit))
        return T ("No hay ninguna pista armada. Pulsa el botón R de la pista en la que quieres recuperar lo último que ha entrado.");

    tr.ensureContextAllocated();
    auto pc = tr.getCurrentPlaybackContext();
    juce::Array<te::Clip*> clips;

    if (pc != nullptr)
    {
        edit.getUndoManager().beginNewTransaction (T ("Grabación retrospectiva"));
        pc->applyRetrospectiveRecord (&clips, true);
    }

    clips.removeAllInstancesOf (nullptr);

    if (clips.isEmpty())
        return T ("Todavía no ha entrado nada por las pistas armadas. Comprueba su entrada en Ajustes > Audio.");

    for (auto c : clips)
        c->state.setProperty (txLayered, true, &edit.getUndoManager());

    if (onRecorded)
        onRecorded();

    return {};
}

std::optional<Recorder::Live> Recorder::live (te::AudioTrack& track)
{
    auto pc = track.edit.getTransport().getCurrentPlaybackContext();

    if (pc == nullptr)
        return {};

    for (auto in : track.edit.getAllInputDevices())
    {
        if (dynamic_cast<te::WaveInputDevice*> (&in->owner) == nullptr || ! in->isRecordingActive (track.itemID))
            continue;

        if (const auto file = in->getRecordingFile (track.itemID); file != juce::File())
        {
            // En ciclo el archivo es continuo: la posicion sin vueltas dice por donde va
            auto wave = track.edit.engine.getRecordingThumbnailManager().getThumbnailFor (file);
            return Live { wave, pc->getUnloopedPosition().inSeconds() - wave->punchInTime.inSeconds() };
        }
    }

    return {};
}

double Recorder::drawnFrom() const
{
    auto& tr = edit.getTransport();
    const double in = tr.getLoopRange().getStart().inSeconds();

    if (isPunchOn (edit))
        return juce::jmax (in, entry);

    if (tr.looping)
        if (auto pc = tr.getCurrentPlaybackContext())
            if (pc->getUnloopedPosition().inSeconds() - pc->getPosition().inSeconds()
                 > entry - (in + std::fmod (juce::jmax (0.0, entry - in), juce::jmax (0.001, zoneLength (edit)))) + 0.01)
                return in;      // ya ha dado la vuelta desde que se entro

    return tr.looping ? in + std::fmod (juce::jmax (0.0, entry - in), juce::jmax (0.001, zoneLength (edit))) : entry;
}

/** Lo que entro antes, a la espera de que Tracktion cree el clip (enseguida). */
void Recorder::beforeRecorded (te::Edit& e, const juce::File& recorded, const juce::AudioBuffer<float>& audio, int overlap, double sampleRate)
{
    for (auto r : active())
        if (&r->edit == &e)
            return r->before.push_back ({ recorded, audio, overlap, sampleRate });
}

void Recorder::timerCallback()
{
    const bool stopping = checkStop();
    auto& tr = edit.getTransport();
    bool waiting = false;

    // Cuanto antes: lo de antes se pisa segun va entrando audio nuevo
    if (tr.isRecording())
        for (auto in : edit.getAllInputDevices())
            waiting = in->txsKeepBefore (PreRecord::seconds (edit.engine)) || waiting;

    if (! tr.isRecording() || ! isPunchOn (edit))
    {
        if (waiting || stopping)
            return;

        stopTimer();
        return;
    }

    // Tracktion graba hasta 0,8 s despues del out (margen de latencia) y recorta el clip en el out
    if (now (tr) > tr.getLoopRange().getEnd().inSeconds() + 1.0)
    {
        if (! stopping) stopTimer();
        tr.stopRecording (false);
        if (stopping) startTimer (15);          // al parar la grabacion se para el reloj
    }
}

//==============================================================================
void Recorder::recordingAboutToStart (te::InputDeviceInstance& in, te::EditItemID target)
{
    // Aqui y no en press(): asi vale tambien si la grabacion la arranca una controladora
    // En ciclo se superpone siempre: lo que hay que sustituir lo decide stackTakes
    auto& tr = edit.getTransport();

    if (auto wi = dynamic_cast<te::WaveInputDevice*> (&in.getInputDevice()))
        wi->setMergeMode (te::WaveInputDevice::getMergeModes()[mode (edit) == Mode::replace && ! tr.looping ? 1 : 0]);

    if (auto pc = tr.getCurrentPlaybackContext())
        entry = pc->getUnloopedPosition().inSeconds() + edit.engine.getDeviceManager().getBlockLength().inSeconds();

    if (te::txsRollingIn)
        entry = in.getPunchInTime (target).inSeconds();         // con pre-roll se graba mas tarde

    if (auto t = Talkback::current())
        t->recordingStarts();       // el automatico se cierra ya, sin esperar a su reloj

    if (auto c = ConnectStation::current())
        c->recordingStarts();       // y Direccion deja de oirse en la Locucion

    before.clear();
    startTimer (100);
}

void Recorder::recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>& clips)
{
    for (auto c : clips)
    {
        if (mode (edit) == Mode::mix)
            c->state.setProperty (txLayered, true, &edit.getUndoManager());

        if (auto wc = dynamic_cast<te::WaveAudioClip*> (c))
        {
            const auto file = te::SourceFileReference::findFileFromString (edit, c->state[te::IDs::source].toString());

            for (auto& b : before)
                if (b.recorded == file)
                    PreRecord::keep (*wc, b.audio, b.overlap, b.sampleRate);

            std::erase_if (before, [&] (const Before& b) { return b.recorded == file; });     // las demas pistas llegan aparte

            if (wc->hasAnyTakes())
                stackTakes (*wc);
        }
    }

    recorded = recorded || ! clips.isEmpty();
    ClipGain::makeUnique (edit);        // sustituir puede haber partido clips con linea de ganancia
}

void Recorder::recordingStopped (te::SyncPoint, bool)
{
    if (! stopAt)
        stopTimer();

    // Al parar, Tracktion avisa dos veces
    if (std::exchange (recorded, false) && onRecorded)
        onRecorded();
}

/** Tracktion graba el ciclo desde el principio de la zona, aunque se entre al vuelo mas tarde (rellena con silencio),
    y lo corta en un archivo por vuelta. Aqui se coloca solo lo grabado de verdad: si se entro a mitad de la zona,
    un clip desde la entrada hasta el final y otro desde el principio hasta la entrada, cada uno con sus tomas. */
void Recorder::stackTakes (te::WaveAudioClip& clip)
{
    juce::Array<juce::File> files;

    for (auto t : clip.state.getChildWithName (te::IDs::TAKES))
        files.addIfNotAlreadyThere (te::SourceFileReference::findFileFromString (edit, t[te::IDs::source].toString()));

    te::Clip::Ptr keep (&clip);
    auto track = clip.getClipTrack();
    const auto name = clip.getName();
    const auto zone = edit.getTransport().getLoopRange();
    const double start = zone.getStart().inSeconds(), length = zone.getLength().inSeconds();

    if (files.isEmpty() || track == nullptr || length <= 0.0)
        return;

    const double entered = juce::jmax (0.0, entry - start);
    const int silent = juce::jlimit (0, files.size() - 1, (int) (entered / length));   // vueltas dadas antes de entrar
    double phase = entered - silent * length;

    if (phase < 0.05 || phase > length - 0.05)
        phase = 0.0;

    files.removeRange (0, silent);

    // Si no se puede leer lo grabado (disco, permisos...), el clip de Tracktion se queda como esta: nunca se pierde una toma
    if (te::AudioFile (edit.engine, files.getFirst()).getLength() < phase + 0.02)
        return;

    clip.removeFromParent();

    auto place = [&] (const juce::Array<juce::File>& takes, double from, double to)
    {
        double longest = 0.0;

        for (auto& f : takes)
            longest = juce::jmax (longest, te::AudioFile (edit.engine, f).getLength());

        to = juce::jmin (to, longest);

        if (takes.isEmpty() || to - from < 0.02)
            return;

        const te::ClipPosition pos { { te::TimePosition::fromSeconds (start + from), te::TimePosition::fromSeconds (start + to) },
                                     te::TimeDuration::fromSeconds (from) };

        if (auto c = track->insertWaveClip (name, takes.getFirst(), pos, mode (edit) == Mode::replace))
        {
            if (mode (edit) == Mode::mix)
                c->state.setProperty (txLayered, true, &edit.getUndoManager());

            if (takes.size() > 1)
                Takes::set (*c, takes, to);
        }
    };

    place (files, phase, length);

    if (phase > 0.0)
    {
        files.remove (0);
        place (files, 0.0, phase);
    }
}

} // namespace txs
