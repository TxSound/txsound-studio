#include "Talkback.h"
#include "Monitor.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
    const char* inputKey  = "txTalkInput";
    const char* gainKey   = "txTalkGain";
    const char* latchKey  = "txTalkLatched";
    const char* dimKey    = "txTalkDim";
    const char* buttonKey = "txTalkButton";
    const char* autoKey   = "txTalkAutomatic";
    const char* autoDimKey = "txTalkAutomaticDim";

    Talkback* instance = nullptr;
    constexpr int maxBlock = 8192;
}

Talkback* Talkback::current()       { return instance; }

Talkback::Talkback (te::Engine& e) : engine (e), devices (e.getDeviceManager().deviceManager), mono ((size_t) maxBlock)
{
    auto& p = engine.getPropertyStorage().getPropertiesFile();
    settings.input = p.getValue (inputKey);
    settings.gainDb = juce::jlimit (minGain, maxGain, (float) p.getDoubleValue (gainKey, 0.0));
    settings.latched = p.getBoolValue (latchKey, false);
    settings.dimDb = juce::jlimit (minDim, 0.0f, (float) p.getDoubleValue (dimKey, -12.0));
    settings.automatic = p.getBoolValue (autoKey, false);
    settings.automaticDim = p.getBoolValue (autoDimKey, false);
    button = Button::fromString (p.getValue (buttonKey));
    gain = juce::Decibels::decibelsToGain (settings.gainDb);

    instance = this;
    devices.addAudioCallback (this);
    startTimerHz (10);
}

Talkback::~Talkback()
{
    stopTimer();
    turn (false, 0.0f);
    devices.removeAudioCallback (this);
    instance = nullptr;
}

void Talkback::setSettings (Settings s)
{
    s.gainDb = juce::jlimit (minGain, maxGain, s.gainDb);
    s.dimDb = juce::jlimit (minDim, 0.0f, s.dimDb);
    const bool modeChanged = s.latched != settings.latched;
    settings = s;
    gain = juce::Decibels::decibelsToGain (s.gainDb);

    auto& p = engine.getPropertyStorage().getPropertiesFile();
    p.setValue (inputKey, s.input);
    p.setValue (gainKey, s.gainDb);
    p.setValue (latchKey, s.latched);
    p.setValue (dimKey, s.dimDb);
    p.setValue (autoKey, s.automatic);
    p.setValue (autoDimKey, s.automaticDim);
    findChannel();

    if (modeChanged || channel < 0)
        held = 0;

    apply();

    sendChangeMessage();
}

//==============================================================================
juce::StringArray Talkback::getInputs() const
{
    juce::StringArray r;

    if (auto d = devices.getCurrentAudioDevice())
    {
        const auto names = d->getInputChannelNames();
        const auto active = d->getActiveInputChannels();

        for (int i = 0; i < names.size(); ++i)
            if (active[i])
                r.add (names[i]);
    }

    r.appendNumbersToDuplicates (false, true);
    return r;
}

void Talkback::findChannel()
{
    channel = settings.input.isNotEmpty() ? getInputs().indexOf (settings.input) : -1;
}

juce::String Talkback::whyNot() const
{
    switch (Connect::state (getEdit ? getEdit() : nullptr))
    {
        case Connect::State::absent:    return T ("Para hablar con la locución hace falta TxSound Connect en la sesión: inserta «TxSound Connect Envio» en el master.");
        case Connect::State::old:       return T ("Esta versión de TxSound Connect no admite el talkback de Studio. Instala la 0.8.0 o posterior.");
        case Connect::State::noSender:  return T ("Falta «TxSound Connect Envio»: insértalo en el master para que te puedan oír.");
        case Connect::State::ready:     break;
    }

    if (devices.getCurrentAudioDevice() == nullptr)
        return T ("No hay ninguna tarjeta de sonido abierta.");

    if (settings.input.isEmpty())
        return T ("Elige a qué entrada está conectado tu micro.");

    if (channel < 0)
        return T ("La entrada «") + settings.input + T ("» no está en la tarjeta que se está usando. Elige otra.");

    return {};
}

//==============================================================================
juce::String Talkback::press (Source s)
{
    if (settings.latched && held != 0)
    {
        stop();
        return {};
    }

    findChannel();

    if (const auto why = whyNot(); why.isNotEmpty())
        return why;

    held |= s;
    apply();
    return {};
}

void Talkback::release (Source s)
{
    if (settings.latched)
        return;                 // enclavado: lo apaga la siguiente pulsacion

    held &= ~s;

    if (held == 0)
        apply();
}

void Talkback::stop()
{
    held = 0;
    apply();
}

bool Talkback::isRecording() const
{
    auto e = getEdit ? getEdit() : nullptr;
    return e != nullptr && e->getTransport().isRecording();
}

void Talkback::apply()
{
    const bool byItself = held == 0 && settings.automatic && ! isRecording() && whyNot().isEmpty();
    const float dim = held != 0 || settings.automaticDim ? settings.dimDb : 0.0f;
    const bool want = held != 0 || byItself;

    if (want != on || (want && (dim != dimNow || Connect::api (getEdit ? getEdit() : nullptr) != talkingTo)))
        turn (want, dim);
}

void Talkback::recordingStarts()
{
    if (isOpenByItself())
        turn (false, 0.0f);
}

void Talkback::turn (bool b, float dim)
{
    auto a = b ? Connect::api (getEdit ? getEdit() : nullptr) : nullptr;
    b = a != nullptr;

    if (talkingTo != nullptr && talkingTo != a)
        talkingTo->talk (0, 0.0f);

    talkingTo = a;
    sink = a;

    if (a != nullptr)
        a->talk (1, dim);

    dimNow = b ? dim : 0.0f;
    Monitor::setTalkDim (dimNow);

    if (std::exchange (on, b) != b)
        sendChangeMessage();
}

void Talkback::timerCallback()
{
    findChannel();

    if (held == 0)
    {
        if (on || settings.automatic)       // el automatico: se abre y se cierra solo, y si se quita la entrada o el plugin
            apply();

        return;
    }

    // Se ha quitado el plugin, se ha cerrado la sesion o la tarjeta ya no tiene esa entrada
    if (Connect::api (getEdit ? getEdit() : nullptr) != talkingTo || whyNot().isNotEmpty())
        stop();

    // Si se cambia de programa con la tecla pulsada, Windows no avisa al soltarla: el micro no puede quedarse abierto
    else if ((held & key) != 0 && ! settings.latched && ! juce::Process::isForegroundProcess())
        release (key);
}

//==============================================================================
void Talkback::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    rate = d != nullptr ? d->getCurrentSampleRate() : 0.0;
    lastGain = 0.0f;
}

void Talkback::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                                 const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)            // se suma a lo que saca la sesion: aqui, nada
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], n);

    const int c = channel;
    const double sampleRate = rate;

    if (! juce::isPositiveAndBelow (c, numIn) || in[c] == nullptr || n <= 0 || sampleRate <= 0.0)
        return;

    auto to = sink.load();
    const float wanted = gain;
    float top = 0.0f;

    for (int start = 0; start < n; start += maxBlock)
    {
        const int count = juce::jmin (maxBlock, n - start);
        const float step = (wanted - lastGain) / (float) count;

        for (int i = 0; i < count; ++i)
        {
            lastGain += step;
            const float v = in[c][start + i] * lastGain;
            mono[(size_t) i] = juce::jlimit (-1.0f, 1.0f, v);
            top = juce::jmax (top, std::abs (v));
        }

        lastGain = wanted;

        if (to != nullptr)
            to->talkAudio (mono.data(), count, sampleRate);
    }

    auto before = peak.load();
    while (top > before && ! peak.compare_exchange_weak (before, top)) {}
}

//==============================================================================
juce::String Talkback::Button::toString() const
{
    return kind == none ? juce::String() : juce::String (kind == mackie ? "mcu " : "hui ") + juce::String (a) + " " + juce::String (b);
}

Talkback::Button Talkback::Button::fromString (const juce::String& s)
{
    const auto t = juce::StringArray::fromTokens (s, " ", {});

    if (t.size() != 3 || (t[0] != "mcu" && t[0] != "hui"))
        return {};

    return { t[0] == "mcu" ? mackie : hui, juce::jlimit (0, 127, t[1].getIntValue()), juce::jlimit (0, 127, t[2].getIntValue()) };
}

juce::String Talkback::Button::name() const
{
    if (kind == none)
        return T ("Ninguno");

    if (kind == hui)
        return T ("HUI: zona ") + juce::String (a) + ", puerto " + juce::String (b);

    if (a >= 0x36 && a <= 0x3d)
        return "F" + juce::String (a - 0x35);

    return T ("Mackie: botón ") + juce::String::toHexString (a).toUpperCase().paddedLeft ('0', 2);
}

void Talkback::setButton (Button b)
{
    stop();
    button = b;
    learning = false;
    engine.getPropertyStorage().getPropertiesFile().setValue (buttonKey, b.toString());
    sendChangeMessage();
}

bool Talkback::surfaceButton (Button b, bool down)
{
    auto t = instance;

    if (t == nullptr)
        return false;

    if (t->learning)
    {
        if (down)
            t->setButton (b);

        return true;
    }

    if (t->button.kind == Button::none || ! (b == t->button))
        return false;

    if (down)
        t->press (surface);         // si no se puede hablar, la luz no se enciende; el motivo se lee en el boton de la pantalla
    else
        t->release (surface);

    return true;
}

int Talkback::lightFor (Button::Kind kind, int& a, int& b)
{
    if (instance == nullptr || instance->button.kind != kind)
        return -1;

    a = instance->button.a;
    b = instance->button.b;
    return instance->on ? 1 : 0;
}

} // namespace txs
