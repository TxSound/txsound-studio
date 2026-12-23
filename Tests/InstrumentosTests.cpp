// Instrumentos de verdad en una pista de instrumento, cargados como desde el mezclador. A mano, porque depende de lo que
// haya instalado: «TxStudioUiTests instrumento "Nombre"», uno por proceso. Usa la lista de plugins de Studio en este PC
// (solo la lee). Si la interfaz deja de contestar 20 s, escribe donde esta parada.
#include "Tarjeta.h"
#include "Pila.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/PluginWindow.h"

using namespace txs;

namespace
{
/** Vigila el hilo principal desde otro. */
struct Vigilante : juce::Thread, juce::Timer
{
    Vigilante() : Thread ("Vigilante")
    {
       #if JUCE_WINDOWS
        DuplicateHandle (GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &principal, 0, FALSE, DUPLICATE_SAME_ACCESS);
       #endif
        startTimer (200);
        startThread();
    }
    ~Vigilante() override { stopThread (1000); }
    void timerCallback() override { visto = juce::Time::getMillisecondCounter(); }
    void run() override
    {
        while (! threadShouldExit())
        {
            wait (500);
            if (juce::Time::getMillisecondCounter() - visto.load() < 20000) continue;
            std::printf ("FALLO  la interfaz lleva 20 s sin contestar, en: %s\n", paso.load());
           #if JUCE_WINDOWS
            for (int i = 0; i < 2; ++i)
            {
                CONTEXT c {};
                c.ContextFlags = CONTEXT_FULL;
                SuspendThread (principal);
                GetThreadContext (principal, &c);
                ResumeThread (principal);
                EXCEPTION_RECORD r {};
                EXCEPTION_POINTERS p { &r, &c };
                imprimirPila (&p);
                Sleep (1500);
            }
           #endif
            std::fflush (stdout);
            std::_Exit (4);
        }
    }
    std::atomic<juce::uint32> visto { juce::Time::getMillisecondCounter() };
    std::atomic<const char*> paso { "" };
   #if JUCE_WINDOWS
    HANDLE principal = nullptr;
   #endif
};

const juce::XmlElement* lista (const juce::XmlElement& x)
{
    if (x.hasTagName ("KNOWNPLUGINS") && x.getNumChildElements() > 0) return &x;
    for (auto c : x.getChildIterator()) if (auto l = lista (*c)) return l;
    return nullptr;
}
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

int pruebasInstrumento (const juce::String& nombre, bool conFoco)
{
    const char* app = "TxSound Studio Pruebas Instrumento";
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-instrumento-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        te::PropertyStorage ajustes (app);
        ajustes.getPropertiesFile().clear();
        juce::XmlElement x ("DEVICESETUP");
        x.setAttribute ("deviceType", "Windows Audio");
        x.setAttribute ("audioOutputDeviceName", "");
        x.setAttribute ("audioInputDeviceName", "");
        ajustes.setXmlProperty (te::SettingID::audio_device_setup, x);
        ajustes.flushSettingsToDisk();
    }
    Vigilante v;
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        auto conocidos = juce::parseXML (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TxSound Studio/Settings.xml"));
        auto& pm = studio.getEngine().getPluginManager();
        if (conocidos != nullptr) if (auto l = lista (*conocidos)) pm.knownPluginList.recreateFromXml (*l);
        std::unique_ptr<juce::PluginDescription> d;
        for (auto& t : pm.knownPluginList.getTypes()) if (t.isInstrument && t.name == nombre) d = std::make_unique<juce::PluginDescription> (t);
        if (d == nullptr) { std::printf ("no esta: %s\n", nombre.toRawUTF8()); return 2; }

        Tarjeta tarjeta (studio.getEngine());
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 0, 1400, 860);
        main.addToDesktop (conFoco ? 0 : juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        v.paso = "crear la sesion";
        studio.createSession ("Instrumento", "vacia", "25", 0);
        auto e = studio.getEdit();
        auto pista = TrackHelpers::addInstrumentTrack (*e, "Teclas");
        commands.invokeDirectly (Cmd::toggleMixer, false);
        esperar (500);
        e->getTransport().ensureContextAllocated();
        tarjeta.fijo = 0.0f;
        tarjeta.conectar (e->getCurrentPlaybackContext());
        esperar (300);

        v.paso = "cargarlo";
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto p = e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d);
        std::printf ("creado en %d ms\n", (int) (juce::Time::getMillisecondCounterHiRes() - t0));
        v.paso = "ponerlo en la pista";
        TrackHelpers::setInstrument (*pista, p);
        std::printf ("puesto en %d ms\n", (int) (juce::Time::getMillisecondCounterHiRes() - t0));
        p->windowState->lastWindowBounds = juce::Rectangle<int> (-5000, 100, 600, 400);
        v.paso = "abrir su ventana";
        p->showWindowExplicitly();
        std::printf ("ventana en %d ms\n", (int) (juce::Time::getMillisecondCounterHiRes() - t0));
        v.paso = "con la ventana abierta";
        esperar (4000);
        auto ext = dynamic_cast<te::ExternalPlugin*> (p.get());
        ver (ext != nullptr && ext->getAudioPluginInstance() != nullptr && p->windowState->isWindowShowing(), "cargado y con su ventana", ext != nullptr ? ext->getLoadError() : juce::String());

        v.paso = "tocar una nota";
        auto clip = pista->insertMIDIClip ("nota", { seg (0.5), seg (3.0) }, nullptr);
        for (int n : { 48, 60, 64, 67 }) clip->getSequence().addNote (n, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (4.0), 110, 0, nullptr);
        esperar (200);
        tarjeta.pico = 0.0f;
        e->getTransport().play (false);
        esperar (2500);
        std::printf ("pico al tocar: %.4f\n", tarjeta.pico.load());
        v.paso = "parar";
        e->getTransport().stop (false, false);
        esperar (300);
        v.paso = "cerrar la ventana";
        p->windowState->closeWindowExplicitly();
        esperar (300);
        v.paso = "deshacer";
        e->getUndoManager().undo();
        esperar (500);
        v.paso = "cerrar la sesion";
        tarjeta.stopThread (2000);
        p = nullptr; ext = nullptr; clip = nullptr;
        studio.saveSession();
        studio.closeSession();
        esperar (500);
        v.paso = "salir";
    }
    esperar (300);
    dir.deleteRecursively();
    std::printf (fallos ? "FALLOS: %d\n" : "Todo bien\n", fallos);
    return fallos ? 1 : 0;
}
