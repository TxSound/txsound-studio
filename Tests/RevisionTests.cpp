// «TxStudioUiTests revision» (0.65.1): lo que salio al revisar de la 0.61 a la 0.65, cada cosa con su prueba.
// «TxStudioUiTests combina»: funciones que hasta ahora se habian probado por separado, usadas juntas en la misma sesion.
#include "Tarjeta.h"
#include "engine/Automation.h"
#include "engine/Basics.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Identify.h"
#include "engine/Intake.h"
#include "engine/Markers.h"
#include "engine/PieceCopy.h"
#include "engine/SessionFormat.h"
#include "engine/Sidechain.h"
#include "engine/SoundCard.h"
#include "engine/StudioEngine.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"
#include "engine/TrackTools.h"
#include "engine/Video.h"
#include "engine/WorkProfile.h"
#include "ui/Dialogs.h"
#include "ui/EditView.h"
#include "ui/MainComponent.h"

using namespace txs;

void videoDe (const juce::File&, double segundos);       // MaterialTests.cpp

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
float seno (double t)               { return 0.25f * (float) std::sin (t * 2764.6); }

template <class C> C* dentroDe (juce::Component& c)
{
    if (auto* t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto* t = dentroDe<C> (*h)) return t;
    return nullptr;
}

/** Tarjeta de mentira con varias frecuencias: no suena, solo dice cual tiene. */
struct TarjetaFalsa : juce::AudioIODevice
{
    TarjetaFalsa() : AudioIODevice ("Falsa", "Falsa") {}
    juce::StringArray getOutputChannelNames() override              { return { "1", "2" }; }
    juce::StringArray getInputChannelNames() override               { return { "1" }; }
    juce::Array<double> getAvailableSampleRates() override          { return { 44100.0, 48000.0, 96000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override             { return { 512 }; }
    int getDefaultBufferSize() override                             { return 512; }
    juce::String open (const juce::BigInteger& i, const juce::BigInteger& o, double r, int) override
    {
        in = i; out = o; rate = r > 0.0 ? r : 48000.0; abierta = true;
        return {};
    }
    void close() override                                           { stop(); abierta = false; }
    bool isOpen() override                                          { return abierta; }
    void start (juce::AudioIODeviceCallback* c) override            { cb = c; if (cb != nullptr) cb->audioDeviceAboutToStart (this); }
    void stop() override                                            { if (auto* c = std::exchange (cb, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                                       { return cb != nullptr; }
    juce::String getLastError() override                            { return {}; }
    int getCurrentBufferSizeSamples() override                      { return 512; }
    double getCurrentSampleRate() override                          { return rate; }
    int getCurrentBitDepth() override                               { return 24; }
    juce::BigInteger getActiveOutputChannels() const override       { return out; }
    juce::BigInteger getActiveInputChannels() const override        { return in; }
    int getOutputLatencyInSamples() override                        { return 0; }
    int getInputLatencyInSamples() override                         { return 0; }

    double rate = 48000.0;
    bool abierta = false;
    juce::BigInteger in, out;
    juce::AudioIODeviceCallback* cb = nullptr;
};

struct TipoFalso : juce::AudioIODeviceType
{
    TipoFalso() : AudioIODeviceType ("Falso") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool) const override          { return { "Falsa" }; }
    int getDefaultDeviceIndex (bool) const override                 { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override               { return false; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new TarjetaFalsa(); }
};

float picoEntre (te::Edit& e, const juce::File& dir, double a, double z)
{
    auto b = mezcla (e, dir.getChildFile ("m.wav"), a, z);
    return b.getMagnitude (0, b.getNumSamples());
}
} // namespace

//==============================================================================
static void revisaTarjeta (const juce::File& dir)
{
    const char* app = "TxSound Studio Pruebas Revision Tarjeta";
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        auto& engine = studio.getEngine();
        auto& dm = engine.getDeviceManager().deviceManager;
        auto& f = engine.getPropertyStorage();
        dm.addAudioDeviceType (std::make_unique<TipoFalso>());
        auto poner = [&] (double rate, bool elegida)
        {
            dm.setCurrentAudioDeviceType ("Falso", elegida);
            auto s = dm.getAudioDeviceSetup();
            s.inputDeviceName = s.outputDeviceName = "Falsa";
            s.sampleRate = rate;
            const auto r = dm.setAudioDeviceSetup (s, elegida);
            esperar (100);
            return r.isEmpty();
        };
        auto va = [&] { esperar (100); return dm.getCurrentAudioDevice() != nullptr ? dm.getCurrentAudioDevice()->getCurrentSampleRate() : 0.0; };

        f.removeProperty (te::SettingID::audio_device_setup);
        ver (poner (48000.0, false) && va() == 48000.0, "tarjeta: la de mentira, a 48", juce::String (va()));
        f.removeProperty (te::SettingID::audio_device_setup);

        // Una sesion antigua: sin su frecuencia guardada
        studio.createSession ("Antigua", "vacia", "25", 0);
        studio.getEdit()->state.removeProperty ("txSampleRate", nullptr);
        ver (! SessionFormat::isStored (*studio.getEdit()), "tarjeta: la sesion antigua no guarda la suya");
        studio.saveSession();
        const auto antigua = studio.getSessionFile();
        StudioEngine::Sound a44;
        a44.format.rate = 44100.0;
        studio.createSession ("Cuarenta y cuatro", "vacia", "25", 0, a44);
        ver (va() == 44100.0, "tarjeta: la sesion a 44,1 la pone a la suya", juce::String (va()));
        // La prueba arranca con «ninguna» elegida: lo que no puede aparecer es esta
        f.removeProperty (te::SettingID::audio_device_setup);
        SoundCard::useRate (engine, 96000.0);
        SoundCard::useRate (engine, 44100.0);
        esperar (200);
        const auto x = f.getXmlProperty (te::SettingID::audio_device_setup);
        ver (x == nullptr || ! x->toString().contains ("Falsa"), "tarjeta: y no queda como elegida por el usuario", x != nullptr ? x->toString (juce::XmlElement::TextFormat().singleLine()) : juce::String());
        studio.saveSession();
        studio.openSession (antigua);
        ver (va() == 48000.0 && SessionFormat::of (*studio.getEdit()).rate == 48000.0, "tarjeta: una sesion antigua vuelve a la que tenia puesta el usuario", juce::String (va()));

        // Dos sesiones seguidas con la suya: la del usuario es la de antes de la primera
        StudioEngine::Sound a96;
        a96.format.rate = 96000.0;
        studio.createSession ("Una", "vacia", "25", 0, a44);
        studio.createSession ("Otra", "vacia", "25", 0, a96);
        ver (va() == 96000.0, "tarjeta: a 96");
        studio.openSession (antigua);
        ver (va() == 48000.0, "tarjeta: con dos entre medias, tambien", juce::String (va()));

        // Si el usuario la cambia despues, manda lo suyo
        studio.createSession ("Mas", "vacia", "25", 0, a44);
        poner (96000.0, true);
        studio.openSession (antigua);
        ver (va() == 96000.0, "tarjeta: si el usuario la ha cambiado, no se toca", juce::String (va()));
        studio.closeSession();
        f.getPropertiesFile().clear();
    }
}

int pruebasRevision()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-revision-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    revisaTarjeta (dir);

    const char* app = "TxSound Studio Pruebas Revision";
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (studio.getEngine());
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        const auto onda = escribir (dir.getChildFile ("tono.wav"), 40.0, seno);
        const Routing::Output nada { Routing::Output::Type::none, {}, {} }, llave { Routing::Output::Type::keyOnly, {}, {} };

        // --- «Sin salida» con un envio a un bus que pasa de solo llave a sonar, reproduciendo
        {
            studio.createSession ("Llave", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto& um = e.getUndoManager();
            auto* a = TrackHelpers::addAudioTrack (e, false, "A");
            a->insertWaveClip ("a", onda, { zona (0, 40), {} }, false);
            auto* bus = Routing::addKeyBus (e, "Llave");
            Routing::addSend (*a, *bus);
            Routing::setOutput (*a, nada);
            esperar (200);
            tarjeta.conectar (e.getTransport().getCurrentPlaybackContext());
            e.getTransport().play (false);
            auto suena = [&] { esperar (700); tarjeta.pico = 0.0f; esperar (400); return tarjeta.pico.load(); };
            ver (suena() < 0.001f, "sin salida: a un bus de solo llave, no se oye");
            um.beginNewTransaction();
            Routing::setOutput (*bus, {});
            const float sonando = suena();
            ver (sonando < 0.001f, "sin salida: si el bus pasa a sonar, sigue sin oirse, sin parar", juce::String (sonando, 4));
            um.undo();
            esperar (300);
            Routing::setOutput (*a, {});
            ver (suena() > 0.05f, "sin salida: la pista sonaba de verdad", juce::String (tarjeta.pico.load(), 3));
            e.getTransport().stop (false, false);
            tarjeta.stopThread (2000);
        }

        // --- Mover un plugin y deshacerlo: su carril vuelve. Y con llave, al master
        {
            studio.createSession ("Mover", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto& um = e.getUndoManager();
            auto *a = TrackHelpers::addAudioTrack (e, true, "A"), *b = TrackHelpers::addAudioTrack (e, true, "B"), *c = TrackHelpers::addAudioTrack (e, false, "C");
            auto ducker = Basics::create (e, BasicDucker::xmlTypeName);
            TrackHelpers::insertPluginAt (a->pluginList, ducker, 1, false);
            Sidechain::setSource (*ducker, c);
            te::AutomatableParameter::Ptr p;
            for (auto& i : Automation::items (e, a)) if (i.kind == Automation::Kind::plugin && p == nullptr) p = i.param;
            ver (p != nullptr, "mover: el plugin tiene algo que automatizar");
            if (p != nullptr)
            {
                p->getCurve().addPoint (seg (1.0), p->getCurrentValue(), 0.0f);
                const juce::StringArray carril { Automation::key (*p) };
                Automation::setLanes (*a, carril);
                um.beginNewTransaction();
                TrackTools::moveInsert (*ducker, b->pluginList, 0, false, false);
                ver (Automation::lanes (*b) == carril && Automation::lanes (*a).isEmpty(), "mover: el carril se va con el plugin");
                um.undo();
                esperar (100);
                ver (TrackHelpers::insertAt (a->pluginList, 1) != nullptr && Automation::lanes (*a) == carril && ! Automation::lanes (*b).contains (carril[0]), "mover: deshacer devuelve el plugin y su carril",
                     Automation::lanes (*a).joinIntoString ("|") + " / " + Automation::lanes (*b).joinIntoString ("|"));
            }
            if (auto* d = TrackHelpers::insertAt (a->pluginList, 1))
            {
                um.beginNewTransaction();
                const auto r = TrackTools::moveInsert (*d, e.getMasterPluginList(), 0, true, false);
                ver (r.plugin != nullptr && Sidechain::source (*r.plugin) == nullptr && r.problem.isNotEmpty(), "mover: al master, la llave se quita y se dice", r.problem);
                um.undo();
                esperar (100);
                auto* otra = TrackHelpers::insertAt (a->pluginList, 1);
                ver (otra != nullptr && Sidechain::source (*otra) == c, "mover: y deshacer la devuelve");
            }
        }

        // --- Identificar audios no borra pistas del usuario
        {
            studio.createSession ("Audios", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            const WorkProfile perfil;
            auto prueba = [&] (bool deStudio)
            {
                auto* t = TrackHelpers::addAudioTrack (e, false, deStudio ? "Suelto" : "Mia");
                t->setMute (true);
                if (deStudio) t->setColour (Intake::spareColour);
                Identify::Entry x;
                x.clip = t->insertWaveClip ("x", onda, { zona (0, 2), {} }, false)->itemID;
                x.heard.name = "x";
                const auto id = t->itemID;
                const auto r = Identify::change (e, x, Identify::Role::reference, perfil);
                auto* k = te::findClipForID (e, x.clip);
                ver (r.wasOk() && k != nullptr && k->getTrack()->itemID != id, "identificar: el clip va a su pista", r.getErrorMessage());
                return te::findTrackForID (e, id) != nullptr;
            };
            ver (prueba (false), "identificar: una pista del usuario en Mute que se queda vacia no se borra");
            ver (! prueba (true), "identificar: la naranja que puso Studio, si");
        }

        // --- Montar versiones: o todas o ninguna
        {
            studio.createSession ("Versiones", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto* t = TrackHelpers::addAudioTrack (e, false, "A");
            t->insertWaveClip ("a", onda, { zona (0, 5), {} }, false);
            PieceCopy::addPiece (e, 0.0, 30, 1);
            PieceCopy::addPiece (e, 60.0, 30, 2);
            PieceCopy::addPiece (e, 20.0, 30, 3);          // mal puesto a mano: pisa a la primera
            const auto r = PieceCopy::mountVersions (e);
            ver (r.copied == 0 && ! r.problems.isEmpty() && t->getClips().size() == 1, "versiones: si una no cabe, no queda ninguna a medias, y lo dice",
                 juce::String (r.copied) + ", " + juce::String (t->getClips().size()) + " clips, " + r.problems.joinIntoString ("; "));
        }

        // --- Pegar una pieza recorta los textos de al lado; y la pieza copiada es de su sesion
        {
            studio.createSession ("Pieza A", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto* t = TrackHelpers::addAudioTrack (e, false, "A");
            t->insertWaveClip ("a", onda, { zona (0, 5), {} }, false);
            Markers::addCycle (e, 0.0, 10.0, "Pieza A");
            Texts::add (e, 18.0, 4.0, "Antes", {});
            Texts::add (e, 28.0, 4.0, "Despues", {});
            Texts::add (e, 24.0, 2.0, "Debajo", {});
            e.getUndoManager().beginNewTransaction();
            ver (PieceCopy::copyTo (e, 0.0, 10.0, 20.0, "Copia").wasOk(), "pieza: se copia");
            const auto ts = Texts::items (e);
            ver (ts.size() == 2 && ts[0].text() == "Antes" && std::abs (ts[0].end() - 20.0) < 0.05 && ts[1].text() == "Despues" && std::abs (ts[1].start() - 30.0) < 0.05 && std::abs (ts[1].end() - 32.0) < 0.05,
                 "pieza: los textos que asoman se recortan, no se pierden", juce::String (ts.size()));
            e.getUndoManager().undo();
            ver (Texts::items (e).size() == 3, "pieza: deshacer los deja como estaban");

            auto* vista = dentroDe<EditView> (main);
            e.getTransport().setPosition (seg (2.0));
            vista->copyPiece();
            const auto numero = Markers::getCycles (e)[0]->itemID;
            studio.createSession ("Pieza B", "vacia", "25", 0);
            auto& e2 = *studio.getEdit();
            TrackHelpers::addAudioTrack (e2, false, "A")->insertWaveClip ("a", onda, { zona (0, 5), {} }, false);
            Markers::addCycle (e2, 0.0, 10.0, "Pieza B");
            ver (Markers::getCycles (e2)[0]->itemID == numero, "pieza: las dos llevan el mismo numero, que es lo que se prueba");
            const int antes = Markers::getCycles (e2).size();
            e2.getTransport().setPosition (seg (50.0));
            vista->pastePiece();
            ver (Markers::getCycles (e2).size() == antes, "pieza: en otra sesion no se pega otra pieza con el mismo numero");
        }

        // --- «Mostrar todas las pistas» con una escondida solo en Mezcla
        {
            auto& e = *studio.getEdit();
            auto* t = TrackHelpers::addAudioTrack (e, false, "A");
            juce::ApplicationCommandInfo i (Cmd::showAllTracks);
            main.getCommandInfo (Cmd::showAllTracks, i);
            ver ((i.flags & juce::ApplicationCommandInfo::isDisabled) != 0, "ocultar: sin ninguna oculta, la orden esta apagada");
            Folders::setHidden (*t, Folders::View::mix, true);
            i.flags = 0;
            main.getCommandInfo (Cmd::showAllTracks, i);
            ver ((i.flags & juce::ApplicationCommandInfo::isDisabled) == 0, "ocultar: con una solo en Mezcla, se puede");
            commands.invokeDirectly (Cmd::showAllTracks, false);
            ver (Folders::isVisible (*t, Folders::View::mix), "ocultar: y la muestra");
        }

        // --- Quitar un plugin y deshacer pasado un rato: con los ajustes de ahora, y sin pasos de mas
        {
            auto& e = *studio.getEdit();
            auto& um = e.getUndoManager();
            auto& pm = studio.getEngine().getPluginManager();
            const juce::File vst ("C:/Program Files/Common Files/VST3/TxSound Smooth.vst3");
            juce::OwnedArray<juce::PluginDescription> d;
            for (auto* f : pm.pluginFormatManager.getFormats()) if (vst.exists() && f->fileMightContainThisPluginType (vst.getFullPathName())) f->findAllTypesForFile (d, vst.getFullPathName());
            auto* t = te::getAudioTracks (e).getLast();
            if (! d.isEmpty()) pm.knownPluginList.addType (*d[0]);
            te::Plugin::Ptr p = d.isEmpty() ? nullptr : e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d[0]);
            if (p != nullptr) TrackHelpers::insertPluginAt (t->pluginList, p, 0, false);
            for (int i = 0; i < 100 && p != nullptr && dynamic_cast<te::ExternalPlugin&> (*p).getAudioPluginInstance() == nullptr; ++i) esperar (50);
            ver (! vst.exists() || (p != nullptr && dynamic_cast<te::ExternalPlugin&> (*p).getAudioPluginInstance() != nullptr), "plugin: se carga el de TxSound instalado",
                 juce::String (d.size()) + " " + (p != nullptr ? dynamic_cast<te::ExternalPlugin&> (*p).getLoadError() : juce::String ("no se crea")));
            if (p != nullptr && dynamic_cast<te::ExternalPlugin&> (*p).getAudioPluginInstance() != nullptr)
            {
                auto parametro = [] (te::Plugin& q) -> juce::AudioProcessorParameter*
                {
                    if (auto* x = dynamic_cast<te::ExternalPlugin&> (q).getAudioPluginInstance())
                        for (auto* y : x->getParameters()) if (y->isAutomatable() && ! y->isDiscrete()) return y;
                    return nullptr;
                };
                auto* y = parametro (*p);
                const float nuevo = y->getValue() > 0.5f ? 0.25f : 0.75f;
                um.beginNewTransaction ("Antes");
                t->setName ("Con plugin");
                y->setValueNotifyingHost (nuevo);
                esperar (200);
                TrackHelpers::keepSettings (*p);
                um.beginNewTransaction ("Quitar plugin");
                TrackHelpers::removeInsert (*p);
                p = nullptr;
                esperar (2500);                     // Tracktion suelta los que no usa nadie
                um.undo();
                esperar (300);
                auto* q = TrackHelpers::insertAt (t->pluginList, 0);
                auto* z = q != nullptr ? parametro (*q) : nullptr;
                ver (z != nullptr && std::abs (z->getValue() - nuevo) < 0.02f, "plugin: deshacer lo devuelve con los ajustes de ahora", z != nullptr ? juce::String (z->getValue(), 3) + " de " + juce::String (nuevo, 3) : "no esta");
                ver (um.getUndoDescription() == "Antes", "plugin: apuntarlos no deja un paso de deshacer de mas", um.getUndoDescription());
            }
            else
                std::printf ("       (sin TxSound Smooth instalado: no se prueba quitar un VST3)\n");
        }

        // --- Todas las ordenes estan en algun menu: montar versiones faltaba
        {
            juce::Array<juce::CommandID> todas;
            main.getAllCommands (todas);
            juce::StringArray faltan;
            for (auto id : todas)
            {
                bool esta = id == Cmd::cycleScroll;         // solo por teclado: sus tres modos si estan
                for (int i = 0; i < main.getMenuBarNames().size() && ! esta; ++i)
                {
                    const auto m = main.getMenuForIndex (i, {});
                    for (juce::PopupMenu::MenuItemIterator it (m, true); it.next();) esta = esta || it.getItem().itemID == id;
                }
                juce::ApplicationCommandInfo info (id);
                main.getCommandInfo (id, info);
                if (! esta) faltan.add (info.shortName);
            }
            std::printf ("       ordenes fuera de los menus: %s\n", faltan.joinIntoString (" | ").toRawUTF8());
            ver (! faltan.contains (u ("Montar las demás versiones copiando la primera")), "menus: montar las demas versiones esta en Edicion");
        }

        // --- La ventana de inicio lee el material sin congelarse
        {
            const auto m = dir.getChildFile ("Material");
            for (int i = 0; i < 60; ++i)
            {
                juce::WavAudioFormat wav;
                const auto f = m.getChildFile ("sub" + juce::String (i % 5)).getChildFile (juce::String (i) + ".wav");
                f.getParentDirectory().createDirectory();
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 44100.0, 1, 24, {}, 0));
                juce::AudioBuffer<float> b (1, 4410);
                b.clear();
                w->writeFromAudioSampleBuffer (b, 0, 4410);
            }
            StartScreen inicio (ctx);
            inicio.setSize (1200, 800);
            inicio.propose ({ m });
            ver (inicio.isProposing(), "inicio: lee el material por detras");
            for (int i = 0; i < 200 && inicio.isProposing(); ++i) esperar (50);
            ver (! inicio.isProposing() && inicio.getSound().format.rate == 44100.0, "inicio: y propone su frecuencia", juce::String (inicio.getSound().format.rate));
            auto otra = std::make_unique<StartScreen> (ctx);
            otra->propose ({ m });
            otra.reset();
            esperar (300);
            ver (true, "inicio: cerrarla a medias no la deja colgada");
        }
        studio.closeSession();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}

//==============================================================================
int pruebasCombina()
{
    const char* app = "TxSound Studio Pruebas Combina";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (u ("txstudio-combina-ñ-") + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        const Routing::Output nada { Routing::Output::Type::none, {}, {} };
        auto pistaDe = [&] (const char* n) -> te::AudioTrack* { for (auto* t : te::getAudioTracks (*studio.getEdit())) if (t->getName() == u (n)) return t; return nullptr; };
        /** «. A . B .»: que hay en cada ranura, con su frecuencia de corte. */
        auto ranuras = [] (te::AudioTrack& t)
        {
            juce::StringArray s;
            for (int i = 0; i < TrackHelpers::maxInserts; ++i)
            {
                auto* p = TrackHelpers::insertAt (t.pluginList, i);
                s.add (p == nullptr ? juce::String (".") : p->getPluginType());
            }
            return s.joinIntoString (" ");
        };

        // --- Huecos + duplicar + «Sin salida» + a estereo + guardar, cerrar y abrir
        {
            studio.createSession ("Uno", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto& um = e.getUndoManager();
            auto* a = TrackHelpers::addAudioTrack (e, false, "A");
            const auto onda = escribir (studio.getSessionFile().getSiblingFile ("Audio").getChildFile ("tono.wav"), 8.0, seno);
            a->insertWaveClip ("a", onda, { zona (0, 6), {} }, false);
            TrackHelpers::insertPluginAt (a->pluginList, Basics::create (e, Basics::all()[0]->type), 1, false);
            TrackHelpers::insertPluginAt (a->pluginList, Basics::create (e, BasicDucker::xmlTypeName), 3, false);
            auto* llave = TrackHelpers::addAudioTrack (e, false, "Llave");
            Sidechain::setSource (*TrackHelpers::insertAt (a->pluginList, 3), llave);
            a->getVolumePlugin()->volParam->getCurve().addPoint (seg (1.0), 0.5f, 0.0f);
            a->getVolumePlugin()->volParam->getCurve().addPoint (seg (4.0), 0.7f, 0.0f);
            const auto antes = ranuras (*a);
            um.beginNewTransaction();
            auto* b = TrackTools::duplicate (*a, true);
            ver (b != nullptr && ranuras (*b) == antes && antes.startsWith (".") && Sidechain::source (*TrackHelpers::insertAt (b->pluginList, 3)) == llave, "junto: la copia, con los mismos huecos y su llave", antes);
            if (b == nullptr) return 1;
            um.beginNewTransaction();
            Routing::setOutput (*b, nada);
            um.beginNewTransaction();
            const auto r = TrackTools::convert (*b, true);
            ver (r.wasOk() && TrackHelpers::isStereo (*b) && ranuras (*b) == antes && Routing::isNoOutput (*b), "junto: a estereo, sigue sin salida y con sus ranuras", r.getErrorMessage());
            const float pico = picoEntre (e, dir, 0.0, 5.0);
            Routing::setOutput (*a, nada);
            ver (picoEntre (e, dir, 0.0, 5.0) == 0.0f, "junto: con las dos sin salida, silencio");
            Routing::setOutput (*a, {});
            const auto nombre = b->getName();
            studio.saveSession();
            const auto f = studio.getSessionFile();
            studio.closeSession();
            ver (studio.openSession (f).wasOk(), "junto: se abre");
            auto *a2 = pistaDe ("A"), *b2 = pistaDe (nombre.toRawUTF8());
            ver (a2 != nullptr && b2 != nullptr && ranuras (*a2) == antes && ranuras (*b2) == antes, "junto: al abrir, cada plugin en su ranura", b2 != nullptr ? ranuras (*b2) : juce::String ("no esta"));
            if (a2 == nullptr || b2 == nullptr) return 1;
            ver (Routing::isNoOutput (*b2) && ! Routing::isNoOutput (*a2) && TrackHelpers::isStereo (*b2) && ! TrackHelpers::isStereo (*a2) && b2->getClips().size() == 1, "junto: salida, formato y clips");
            ver (Sidechain::source (*TrackHelpers::insertAt (b2->pluginList, 3)) == pistaDe ("Llave") && b2->getVolumePlugin()->volParam->getCurve().getNumPoints() == 2, "junto: llave y automatizacion");
            const float otra = picoEntre (*studio.getEdit(), dir, 0.0, 5.0);
            ver (pico > 0.01f && std::abs (otra - pico) < 0.0005f, "junto: suena igual que antes de cerrar", juce::String (pico, 4) + " " + juce::String (otra, 4));

            // Stems con pistas sin salida
            auto& e2 = *studio.getEdit();
            auto* g = Routing::addGroupTrack (e2, "Grupo");
            Routing::setOutput (*a2, { Routing::Output::Type::group, g->itemID.toString(), {} });
            const auto s = Exporter::stems (e2);
            ver (s.contains (g) && ! s.contains (a2) && ! s.contains (b2), "stems: el grupo si; la que va dentro y la sin salida, no", juce::String (s.size()));
            Exporter::Job j;
            j.folder = dir.getChildFile ("Stems");
            j.mix = true;
            for (auto* t : s) j.tracks.add (t->itemID);
            auto x = Exporter::run (e2, j);
            float mezclaPico = -200.0f, grupoPico = -300.0f;
            for (auto& y : x.files) { if (y.channel.isEmpty()) mezclaPico = y.truePeak; if (y.channel == "Grupo") grupoPico = y.truePeak; }
            ver (x.ok && std::abs (mezclaPico - grupoPico) < 0.2f, "stems: suman la mezcla, sin la que no tiene salida", x.error + " " + juce::String (mezclaPico, 2) + " " + juce::String (grupoPico, 2));
            j.mix = false;
            j.tracks = { b2->itemID, g->itemID };
            j.folder = dir.getChildFile ("Stems 2");
            x = Exporter::run (e2, j);
            bool todas = x.ok && x.files.size() == 2;
            for (auto& y : x.files) todas = todas && ! y.silent && std::abs (y.seconds - x.files[0].seconds) < 0.001;
            ver (todas, "stems: si se marca a mano, sale con sonido y dura lo mismo que las demas", x.error);
        }

        // --- Una pieza con video, automatizacion y textos, y deshacerla entera
        {
            studio.createSession ("Dos", "vacia", "25", 0);
            auto& e = *studio.getEdit();
            auto& um = e.getUndoManager();
            auto* a = TrackHelpers::addAudioTrack (e, false, "A");
            const auto onda = escribir (studio.getSessionFile().getSiblingFile ("Audio").getChildFile ("tono.wav"), 40.0, seno);
            a->insertWaveClip ("a", onda, { zona (1, 9), {} }, false);
            a->insertWaveClip ("fuera", onda, { zona (28, 45), {} }, false);
            auto* mudo = TrackHelpers::addAudioTrack (e, false, "Ref");
            mudo->insertWaveClip ("r", onda, { zona (2, 4), {} }, false);
            Routing::setOutput (*mudo, nada);
            a->getVolumePlugin()->volParam->getCurve().addPoint (seg (2.0), 0.4f, 0.0f);
            a->getVolumePlugin()->volParam->getCurve().addPoint (seg (8.0), 0.8f, 0.0f);
            const auto mov = dir.getChildFile ("v.mov");
            videoDe (mov, 10.0);
            Video::Info vi;
            vi.frames = 250;
            const bool hay = mov.existsAsFile();
            if (hay) Video::add (e, mov, vi, 0.0);
            Texts::add (e, 1.0, 2.0, "Hola", {});
            auto* m = Markers::addCycle (e, 0.0, 10.0, "Pieza");
            juce::ignoreUnused (m);
            esperar (100);
            const auto estado = [&] { juce::String s; for (auto* t : te::getAudioTracks (e)) { for (auto* c : t->getClips()) s << t->getName() << juce::String (c->getPosition().getStart().inSeconds(), 3) << "-" << juce::String (c->getPosition().getEnd().inSeconds(), 3) << " "; s << t->getVolumePlugin()->volParam->getCurve().getNumPoints() << ";"; }
                                         return s + juce::String (Video::clips (e).size()) + "v" + juce::String (Texts::items (e).size()) + "t" + juce::String (Markers::getCycles (e).size()) + "m"; };
            const auto antes = estado();
            um.beginNewTransaction();
            ver (PieceCopy::copyTo (e, 0.0, 10.0, 30.0, "Pieza (copia)").wasOk(), "pieza: se copia encima de un clip largo");
            const auto despues = estado();
            ver (despues.contains ("28.000-30.000") && despues.contains ("31.000-39.000") && despues.contains ("40.000-45.000") && despues.contains ("32.000-34.000"), "pieza: lo de alrededor se queda, y el clip largo cede el sitio", despues);
            ver (Video::clips (e).size() == (hay ? 2 : 0) && Texts::items (e).size() == 2 && std::abs (Texts::items (e)[1].start() - 31.0) < 0.05 && Markers::getCycles (e).size() == 2, "pieza: con video, texto y marcador");
            const auto& curva = a->getVolumePlugin()->volParam->getCurve();
            ver (std::abs (curva.getValueAt (seg (32.0)) - 0.4f) < 0.01f && std::abs (curva.getValueAt (seg (38.0)) - 0.8f) < 0.01f, "pieza: con su automatizacion", juce::String (curva.getValueAt (seg (32.0)), 2) + " " + juce::String (curva.getValueAt (seg (38.0)), 2));
            um.undo();
            esperar (100);
            ver (estado() == antes, "pieza: un solo deshacer lo deja todo como estaba", estado() == antes ? juce::String() : "\n  antes " + antes + "\n  ahora " + estado());
            um.redo();
            esperar (100);
            ver (estado() == despues, "pieza: y rehacer la repite");
            studio.saveSession();
            const auto f = studio.getSessionFile();
            studio.closeSession();
            studio.openSession (f);
            ver (Video::clips (*studio.getEdit()).size() == (hay ? 2 : 0) && Texts::items (*studio.getEdit()).size() == 2 && Markers::getCycles (*studio.getEdit()).size() == 2 && pistaDe ("A") != nullptr && pistaDe ("A")->getClips().size() == 4,
                 "pieza: se guarda y se abre igual", pistaDe ("A") != nullptr ? juce::String (pistaDe ("A")->getClips().size()) : juce::String());
        }

        // --- Sesion a 44,1 con material a 48
        {
            StudioEngine::Sound a44;
            a44.format.rate = 44100.0;
            a44.format.bits = 24;
            studio.createSession ("Tres", "vacia", "25", 0, a44);
            auto& e = *studio.getEdit();
            const auto audio = studio.getSessionFile().getSiblingFile ("Audio");
            const auto onda = escribir (audio.getChildFile ("a48.wav"), 10.0, [] (double t) { return 0.25f * (float) std::sin (t * juce::MathConstants<double>::twoPi * 1000.0); });
            auto* a = TrackHelpers::addAudioTrack (e, false, "A");
            auto clip = a->insertWaveClip ("a", onda, { zona (0, 10), {} }, false);
            ver (SessionFormat::of (e).rate == 44100.0 && SessionFormat::different (e, { clip.get() }).size() == 1, "44,1: el archivo a 48 se reconoce como distinto");
            Exporter::Job j;
            j.folder = dir.getChildFile ("A 44");
            j.format.rate = 44100.0;
            /** Ciclos por segundo contando los pasos por cero, y lo que dura. */
            auto mide = [&]
            {
                const auto r = Exporter::run (e, j);
                if (! r.ok || r.files.empty()) return juce::String ("error ") + r.error;
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> l (fm.createReaderFor (r.files[0].file));
                juce::AudioBuffer<float> b (2, (int) l->lengthInSamples);
                l->read (&b, 0, b.getNumSamples(), 0, true, true);
                int n = 0;
                const int de = (int) l->sampleRate, hasta = (int) l->sampleRate * 9;
                for (int i = de; i < hasta; ++i) if (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f) ++n;
                return juce::String (l->sampleRate, 0) + " " + juce::String (juce::roundToInt (n / 8.0)) + " Hz " + juce::String (l->lengthInSamples / l->sampleRate, 2) + " s";
            };
            const auto sin = mide();
            ver (sin == "44100 1000 Hz 10.00 s", "44,1: sin convertir, al mismo tono y con la misma duracion", sin);
            juce::File copia;
            const auto r = SessionFormat::convert (studio.getEngine(), onda, audio, SessionFormat::of (e), copia, [] (double) { return true; });
            ver (r.wasOk() && SessionFormat::of (studio.getEngine(), copia)->rate == 44100.0, "44,1: se convierte", r.getErrorMessage());
            e.getUndoManager().beginNewTransaction();
            ver (SessionFormat::replace (e, { clip.get() }, { { onda.getFullPathName(), copia } }).wasOk() && SessionFormat::different (e, { clip.get() }).isEmpty(), "44,1: y se cambia en la sesion");
            esperar (300);
            const auto con = mide();
            ver (con == sin, "44,1: convertido, suena igual", con);
            studio.saveSession();
            const auto f = studio.getSessionFile();
            clip = nullptr;         // un clip no puede vivir mas que su sesion
            studio.closeSession();
            studio.openSession (f);
            ver (SessionFormat::isStored (*studio.getEdit()) && SessionFormat::of (*studio.getEdit()).rate == 44100.0, "44,1: la sesion se abre a la suya");
        }
        studio.closeSession();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
