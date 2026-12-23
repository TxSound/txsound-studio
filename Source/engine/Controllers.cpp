#include "Controllers.h"
#include "HuiSurface.h"
#include "MidiIn.h"
#include "StudioMackie.h"

namespace txs::Controllers
{

static const char* keyProtocol  = "txCtlProtocol";
static const char* keyIn        = "txCtlIn";
static const char* keyOut       = "txCtlOut";
static const char* keyExtIn     = "txCtlExtIn";
static const char* keyExtOut    = "txCtlExtOut";
static const char* keyCurve    = "txCtlCurve";

juce::String mcuName()   { return "Mackie Control Universal"; }
juce::String xtName()    { return mcuName() + " XT #1"; }

juce::String protocolName (Protocol p)
{
    switch (p)
    {
        case Protocol::mcu:  return "Mackie Control";
        case Protocol::hui:  return "HUI";
        case Protocol::none: break;
    }

    return juce::String::fromUTF8 ("Ninguna");
}

Settings load (te::Engine& engine)
{
    auto& p = engine.getPropertyStorage().getPropertiesFile();
    Settings s;
    const auto proto = p.getValue (keyProtocol);
    s.protocol = proto == "mcu" ? Protocol::mcu : proto == "hui" ? Protocol::hui : Protocol::none;
    s.input = p.getValue (keyIn);
    s.output = p.getValue (keyOut);
    s.extInput = p.getValue (keyExtIn);
    s.extOutput = p.getValue (keyExtOut);
    return s;
}

void save (te::Engine& engine, const Settings& s)
{
    auto& p = engine.getPropertyStorage().getPropertiesFile();
    p.setValue (keyProtocol, s.protocol == Protocol::mcu ? "mcu" : s.protocol == Protocol::hui ? "hui" : "none");
    p.setValue (keyIn, s.input);
    p.setValue (keyOut, s.output);
    p.setValue (keyExtIn, s.extInput);
    p.setValue (keyExtOut, s.extOutput);
    p.saveIfNeeded();
}

te::ExternalController* find (te::Engine& engine, const juce::String& name)
{
    for (auto c : engine.getExternalControllerManager().getControllers())
        if (c->getName() == name)
            return c;

    return nullptr;
}

juce::StringArray midiInputs (te::Engine& engine)
{
    juce::StringArray r;

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
        if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()) != nullptr)
            r.addIfNotAlreadyThere (d->getName());

    return r;
}

juce::StringArray midiOutputs (te::Engine& engine)
{
    juce::StringArray r;
    auto& dm = engine.getDeviceManager();

    for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
        if (auto d = dm.getMidiOutDevice (i))
            if (d->getName().isNotEmpty())
                r.addIfNotAlreadyThere (d->getName());

    return r;
}

static bool isChosen (const Settings& s, const juce::String& port)
{
    return s.protocol != Protocol::none && port.isNotEmpty()
            && (port == s.input || port == s.output
                 || (s.protocol == Protocol::mcu && (port == s.extInput || port == s.extOutput)));
}

void openOnlyChosenPorts()
{
    te::txsMidiPortWanted = [] (te::Engine& e, const juce::String& port) { return isChosen (load (e), port) || MidiIn::isWanted (port); };
}

bool isControllerPort (te::Engine& engine, const juce::String& port)    { return isChosen (load (engine), port); }

static void enableMidiPorts (te::Engine& engine, const Settings& s)
{
    auto& dm = engine.getDeviceManager();

    for (auto& d : dm.getMidiInDevices())
        if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()) != nullptr)
            d->setEnabled (isChosen (s, d->getName()) || MidiIn::isWanted (d->getName()));

    for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
        if (auto d = dm.getMidiOutDevice (i))
            d->setEnabled (isChosen (s, d->getName()));
}

static void assign (te::ExternalController* c, const juce::String& in, const juce::String& out)
{
    if (c == nullptr)
        return;

    if (c->getMidiInputDevice (0) != in)    c->setMidiInputDevice (0, in);
    if (c->getBackChannelDevice (0) != out) c->setBackChannelDevice (0, out);
}

void initialise (te::Engine& engine)
{
    auto& ecm = engine.getExternalControllerManager();

    // En la controladora van todas las pistas de la sesion (audio, instrumento, FX y grupos), en su orden
    ecm.isVisibleOnControlSurface = [] (const te::Track& t) { return dynamic_cast<const te::AudioTrack*> (&t) != nullptr; };

    // Mackie Control: el de Studio (StudioMackie), no el de Tracktion. Sus extensores los crea apply();
    // el numero guardado se pone a 0 para que setXTCount los cree de nuevo sobre este MCU
    if (find (engine, mcuName()) == nullptr)
    {
        engine.getPropertyStorage().setProperty (te::SettingID::xtCount, 0);
        ecm.addController (new StudioMackie (ecm));
    }

    StudioMackie::setCurve (StudioMackie::curveFromString (engine.getPropertyStorage().getPropertiesFile().getValue (keyCurve)));

    if (find (engine, HuiSurface::name) == nullptr)
        ecm.addController (new HuiSurface (ecm));

    if (isMidiLogEnabled (engine))
        setMidiLogEnabled (engine, true);

    apply (engine, load (engine));
}

void apply (te::Engine& engine, const Settings& s)
{
    auto& ecm = engine.getExternalControllerManager();
    const bool mcu = s.protocol == Protocol::mcu, hui = s.protocol == Protocol::hui;
    const bool ext = mcu && s.extInput.isNotEmpty();

    save (engine, s);       // antes de abrir puertos: openOnlyChosenPorts lo consulta
    enableMidiPorts (engine, s);

    // Primero se liberan los puertos (un puerto solo puede tenerlo una controladora)
    if (! mcu)  { assign (find (engine, xtName()), {}, {}); assign (find (engine, mcuName()), {}, {}); }
    if (! hui)  assign (find (engine, HuiSurface::name), {}, {});

    if (ecm.getXTCount (mcuName()) != (ext ? 1 : 0))
    {
        if (! ext)
            assign (find (engine, xtName()), {}, {});

        ecm.setXTCount (mcuName(), ext ? 1 : 0);
        ecm.refreshXTOrder();
    }

    if (mcu)
    {
        assign (find (engine, mcuName()), s.input, s.output);
        assign (find (engine, xtName()), ext ? s.extInput : juce::String(), ext ? s.extOutput : juce::String());
    }

    if (hui)
        assign (find (engine, HuiSurface::name), s.input, s.output);

    ecm.midiInOutDevicesChanged();

    // Tracktion solo pasa la sesion a las controladoras activas al abrirla: si se activa una con la
    // sesion ya abierta, se le pasa ahora (si no, bancos y transporte no responderian hasta reabrirla)
    auto& ui = engine.getUIBehaviour();
    ecm.setCurrentEdit (ui.getCurrentlyFocusedEdit(), ui.getCurrentlyFocusedSelectionManager());

    sendMackieQuery (engine, s);
}

} // namespace txs::Controllers

//==============================================================================
// Registro MIDI
namespace txs::Controllers
{

static const char* keyLog = "txCtlLog";

namespace
{
    struct MidiLog
    {
        juce::CriticalSection lock;
        std::unique_ptr<juce::FileOutputStream> out;
        juce::int64 written = 0;
        static constexpr juce::int64 maxBytes = 20 * 1024 * 1024;

        static MidiLog& get() { static MidiLog l; return l; }

        static juce::String hex (const juce::MidiMessage& m)
        {
            return juce::String::toHexString (m.getRawData(), m.getRawDataSize(), 1).toUpperCase();
        }

        static bool isMeter (const juce::MidiMessage& m)
        {
            const auto* d = m.getRawData();
            const int status = d[0] & 0xf0;
            return status == 0xd0 || status == 0xa0;   // medidores Mackie (D0) y HUI (A0): muchisimos por segundo
        }

        void open()
        {
            const juce::ScopedLock sl (lock);
            auto f = midiLogFile();
            f.getParentDirectory().createDirectory();
            auto prev = f.getSiblingFile ("controladora-midi-anterior.txt");
            prev.deleteFile();
            f.moveFileTo (prev);   // el registro de la vez anterior se conserva
            out = std::make_unique<juce::FileOutputStream> (f);

            if (out->failedToOpen())
            {
                out.reset();
                return;
            }

            written = 0;
            line ("TxSound Studio " + juce::JUCEApplication::getInstance()->getApplicationVersion()
                  + " - registro MIDI de la controladora - " + juce::Time::getCurrentTime().toString (true, true, true, true));
            line ("Hora          Sentido  Puerto                          Bytes (hex)");
        }

        void close()
        {
            const juce::ScopedLock sl (lock);

            if (out != nullptr)
                line ("Registro detenido.");

            out.reset();
        }

        void line (const juce::String& s)
        {
            if (out == nullptr || written > maxBytes)
                return;

            auto text = s + "\r\n";
            out->writeText (text, false, false, nullptr);
            out->flush();
            written += text.length();

            if (written > maxBytes)
                out->writeText ("(Registro lleno: 20 MB.)\r\n", false, false, nullptr);
        }

        void message (bool in, const juce::String& port, const juce::MidiMessage& m)
        {
            if (isMeter (m))
                return;

            const juce::ScopedLock sl (lock);

            if (out == nullptr)
                return;

            const auto t = juce::Time::getCurrentTime();
            line (t.formatted ("%H:%M:%S.") + juce::String (t.getMilliseconds()).paddedLeft ('0', 3)
                  + (in ? "  ENTRA   " : "  SALE    ") + port.paddedRight (' ', 32) + hex (m));
        }
    };
}

juce::File midiLogFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
              .getChildFile ("TxSound Studio").getChildFile ("Registros").getChildFile ("controladora-midi.txt");
}

bool midiLogAvailable()
{
   #if TXS_TRACKTION_MIDI_LOG
    return true;
   #else
    return false;
   #endif
}

bool isMidiLogEnabled (te::Engine& engine)
{
    return midiLogAvailable() && engine.getPropertyStorage().getPropertiesFile().getBoolValue (keyLog, false);
}

void setMidiLogEnabled (te::Engine& engine, bool on)
{
    on = on && midiLogAvailable();
    auto& p = engine.getPropertyStorage().getPropertiesFile();
    p.setValue (keyLog, on);
    p.saveIfNeeded();

   #if TXS_TRACKTION_MIDI_LOG
    if (on)
    {
        MidiLog::get().open();
        te::txsControlSurfaceMidiLog = [] (bool in, const juce::String& port, const juce::MidiMessage& m)
        {
            MidiLog::get().message (in, port, m);
        };
    }
    else
    {
        te::txsControlSurfaceMidiLog = nullptr;
        MidiLog::get().close();
    }
   #endif
}

void sendMackieQuery (te::Engine& engine, const Settings& s)
{
    if (s.protocol != Protocol::mcu)
        return;

    auto& dm = engine.getDeviceManager();

    auto send = [&] (const juce::String& port, uint8_t model)
    {
        if (port.isEmpty())
            return;

        for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
            if (auto d = dm.getMidiOutDevice (i))
                if (d->getName() == port && d->isEnabled())
                {
                    const uint8_t q[] = { 0xf0, 0x00, 0x00, 0x66, model, 0x00, 0xf7 };   // consulta de dispositivo
                    juce::MidiMessage m (q, (int) sizeof (q));

                   #if TXS_TRACKTION_MIDI_LOG
                    if (te::txsControlSurfaceMidiLog)
                        te::txsControlSurfaceMidiLog (false, port, m);
                   #endif

                    d->fireMessage (m);
                }
    };

    send (s.output, 0x14);       // Mackie Control
    send (s.extOutput, 0x15);    // extensor XT
}

void reconnect (te::Engine& engine)
{
    auto s = load (engine);

    for (auto c : engine.getExternalControllerManager().getControllers())
        if (c->isEnabled())
        {
            c->getControlSurface().initialiseDevice (true);
            c->updateDeviceState();
        }

    sendMackieQuery (engine, s);
}

} // namespace txs::Controllers

namespace txs::Controllers
{

void setFaderCurve (te::Engine& engine, const std::vector<StudioMackie::CurvePoint>& c)
{
    StudioMackie::setCurve (c);
    auto& p = engine.getPropertyStorage().getPropertiesFile();
    p.setValue (keyCurve, StudioMackie::curveToString (StudioMackie::getCurve()));
    p.saveIfNeeded();
    engine.getExternalControllerManager().updateDeviceState();   // los motores van a su sitio con la escala nueva
}

bool hasFaderCurve()   { return ! StudioMackie::getCurve().empty(); }

} // namespace txs::Controllers
