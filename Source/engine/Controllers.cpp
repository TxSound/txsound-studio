#include "Controllers.h"
#include "HuiSurface.h"

namespace txs::Controllers
{

static const char* keyProtocol  = "txCtlProtocol";
static const char* keyIn        = "txCtlIn";
static const char* keyOut       = "txCtlOut";
static const char* keyExtIn     = "txCtlExtIn";
static const char* keyExtOut    = "txCtlExtOut";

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

static void enableMidiPorts (te::Engine& engine, const juce::StringArray& ins, const juce::StringArray& outs)
{
    auto& dm = engine.getDeviceManager();

    for (auto& d : dm.getMidiInDevices())
        if (ins.contains (d->getName()) && ! d->isEnabled())
            d->setEnabled (true);

    for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
        if (auto d = dm.getMidiOutDevice (i))
            if (outs.contains (d->getName()) && ! d->isEnabled())
                d->setEnabled (true);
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

    if (find (engine, HuiSurface::name) == nullptr)
        ecm.addController (new HuiSurface (ecm));

    apply (engine, load (engine));
}

void apply (te::Engine& engine, const Settings& s)
{
    auto& ecm = engine.getExternalControllerManager();
    const bool mcu = s.protocol == Protocol::mcu, hui = s.protocol == Protocol::hui;
    const bool ext = mcu && s.extInput.isNotEmpty();

    enableMidiPorts (engine, { s.input, s.extInput }, { s.output, s.extOutput });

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

    save (engine, s);
}

} // namespace txs::Controllers
