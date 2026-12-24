// «TxStudioUiTests conexion [carpeta]» (0.46): TxSound Connect a nivel de Studio. La conexion se abre una vez y sigue viva al
// cerrar una sesion y abrir otra. Con plugins de Connect de mentira y una tarjeta de sonido simulada.
#include "Tarjeta.h"
#include "engine/ConnectStation.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "ui/ConnectPanel.h"
#include "ui/MainComponent.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Enlace
{
    static inline std::atomic<int> quienes { 7 }, imagenes { 0 }, paradas { 0 };
    static inline bool negra = false;

    static const Connect::Api* api()
    {
        static const Connect::Api a { 1, (int) sizeof (Connect::Api),
            [] { return (std::int32_t) quienes.load(); }, [] (std::int32_t, float) {}, [] (const float*, std::int32_t, double) {},
            [] (const std::uint8_t* px, std::int32_t w, std::int32_t h, std::int32_t paso, const char*)
            {
                if (px == nullptr) { ++paradas; return; }
                ++imagenes;
                negra = juce::ByteOrder::littleEndianInt (px + paso * (h / 2) + 4 * (w / 2)) % 0x1000000 == 0;
            } };
        return &a;
    }
};

/** Un plugin de Connect de mentira: la Locucion y las Direcciones dan un valor fijo; el Envio apunta lo que le llega. */
struct PluginFalso : public juce::AudioPluginInstance
{
    explicit PluginFalso (const juce::String& n) : AudioPluginInstance (BusesProperties().withInput ("E", juce::AudioChannelSet::stereo()).withOutput ("S", juce::AudioChannelSet::stereo())), nombre (n)
    {
        addHostedParameter (std::make_unique<Fuente>());
        ++vivos;
    }
    ~PluginFalso() override                                 { --vivos; }

    struct Fuente : public HostedParameter
    {
        float v = 0.0f;
        float getValue() const override                     { return v; }
        void setValue (float x) override                    { v = x; }
        float getDefaultValue() const override              { return 0.0f; }
        juce::String getName (int) const override           { return "Fuente"; }
        juce::String getLabel() const override              { return {}; }
        float getValueForText (const juce::String& s) const override { return s.getFloatValue(); }
        juce::String getParameterID() const override        { return "0"; }
    };

    const juce::String getName() const override             { return nombre; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = nombre; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        if (nombre.endsWith ("Envio"))
        {
            enviado = juce::jmax (enviado.load(), b.getMagnitude (0, b.getNumSamples()));
            bloques += 1;

            if (auto h = getPlayHead())
                if (auto p = h->getPosition())
                    if (p->getIsPlaying()) segundos = p->getTimeInSeconds().orFallback (-1.0);
            return;
        }
        const float v = nombre.endsWith ("Locucion") ? voz.load() : getParameters()[0]->getValue() > 0.5f ? dir2.load() : dir1.load();
        for (int c = 0; c < b.getNumChannels(); ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), v, b.getNumSamples());
    }
    double getTailLengthSeconds() const override            { return 0.0; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    juce::AudioProcessorEditor* createEditor() override     { return nullptr; }
    bool hasEditor() const override                         { return false; }
    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override { m.append (enlace.toRawUTF8(), enlace.getNumBytesAsUTF8()); }
    void setStateInformation (const void* d, int n) override { enlace = juce::String::fromUTF8 ((const char*) d, n); }

    const juce::String nombre;
    juce::String enlace;                                    // lo que se guarda: el enlace de la sala
    static inline std::atomic<float> voz { 0.0f }, dir1 { 0.0f }, dir2 { 0.0f }, enviado { 0.0f };
    static inline std::atomic<double> segundos { -1.0 };
    static inline std::atomic<int> vivos { 0 }, bloques { 0 };
};

} // namespace

int pruebasConexion (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Conexion";
    ajustesSinTarjeta (app);
    ConnectStation::makeForTests = [] (const juce::String& n) { return std::make_unique<PluginFalso> (n); };
    Connect::setTestApi (Enlace::api());
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-conexion") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    using PF = PluginFalso;

    {
        StudioEngine studio (app);
        auto& engine = studio.getEngine();
        auto& c = *ConnectStation::current();
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (engine);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), 6000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        auto foto = [&] (juce::Component& que, const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (que.createComponentSnapshot (que.getLocalBounds()), o);
        };
        std::function<ConnectButton* (juce::Component&)> boton = [&] (juce::Component& que) -> ConnectButton*
        {
            for (auto h : que.getChildren())
                if (h->isVisible())
                {
                    if (auto x = dynamic_cast<ConnectButton*> (h)) return x;
                    if (auto x = boton (*h)) return x;
                }
            return nullptr;
        };

        auto sesion = [&] (const char* nombre, std::initializer_list<const char*> pistas)
        {
            const auto f = dir.getChildFile (nombre).getChildFile (juce::String (nombre) + ".txstudio");
            f.getParentDirectory().createDirectory();
            auto e = te::createEmptyEdit (engine, f);
            for (auto t : te::getAudioTracks (*e)) e->deleteTrack (t);
            for (auto p : pistas) TrackHelpers::addAudioTrack (*e, false, juce::String::fromUTF8 (p));
            te::EditFileOperations (*e).save (false, true, false);
            return f;
        };
        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (*studio.getEdit())) if (t->getName() == juce::String::fromUTF8 (n)) return t; return (te::AudioTrack*) nullptr; };
        const auto a = sesion ("Uno", { "Totales", "Loc Ref", "Locución" }), b = sesion ("Dos", { "Música", "Voz en off" }), sin = sesion ("Tres", { "Efectos" });

        // --- Nombres
        for (auto n : { "Locución", "LOC", "LOC 2", "Locutora", "Voz en off", "VO" }) ver (ConnectStation::soundsLikeVoiceTrack (juce::String::fromUTF8 (n)), "connect: es una pista de locucion", n);
        for (auto n : { "Loc_ref", "Total voz", "Totales", "Localizaciones", "Música", "Voces", "Guía voz" }) ver (! ConnectStation::soundsLikeVoiceTrack (juce::String::fromUTF8 (n)), "connect: no es una pista de locucion", n);

        // --- Abrir sin sesion
        ver (c.getVoiceInput() == nullptr && ! c.isOpen(), "connect: de entrada, cerrada y sin entrada nueva en la lista");
        ver (c.open().isEmpty() && c.isOpen() && PF::vivos == 4, "connect: se abre sin ninguna sesion", juce::String (PF::vivos.load()));
        ver (c.getVoiceInput() != nullptr, "connect: su voz es una entrada mas");
        dynamic_cast<PF*> (c.getSender())->enlace = "sala-123";
        PF::voz = 0.2f;
        tarjeta.startThread();
        esperar (400);
        tarjeta.pico = 0.0f;
        esperar (200);
        ver (std::abs (tarjeta.pico - 0.2f) < 0.01f, "connect: sin sesion, a la Locucion se la oye", juce::String (tarjeta.pico.load(), 3));

        esperar (700);
        ver (boton (main) != nullptr && boton (main)->getToggleState() && boton (main)->getButtonText().contains ("3"), "connect: en la pantalla de inicio se ve abierta y con cuantos hay", boton (main) != nullptr ? boton (main)->getButtonText() : juce::String());
        foto (main, "80-connect-inicio.png");
        commands.invokeDirectly (Cmd::talkback, false);
        esperar (50);
        if (auto t = Talkback::current()) t->stop();

        // --- Primera sesion
        ver (studio.openSession (a).wasOk(), "connect: abre la primera sesion");
        esperar (300);
        ver (pista ("Locución") != nullptr && ConnectStation::hasVoice (*pista ("Locución")) && ! ConnectStation::hasVoice (*pista ("Loc Ref")) && ! ConnectStation::hasVoice (*pista ("Totales")), "connect: su voz entra sola en la pista de locucion");
        ver (PF::vivos == 4 && c.isOpen(), "connect: abrir una sesion no toca la conexion");
        for (auto t : te::getAudioTracks (*studio.getEdit())) ver (TrackHelpers::getInserts (t->pluginList).isEmpty(), "connect: no se ve ningun plugin en la pista", t->getName());

        esperar (700);
        ver (boton (main) != nullptr && boton (main)->getWidth() >= ConnectButton::width - 4 && boton (main)->getToggleState(), "connect: y en el transporte");
        foto (main, "81-connect-sesion.png");
        {
            HelpCatalog ayuda;
            AppContext ct { studio, commands, ayuda, main.getLookAndFeel() };
            ConnectPanel panel (ct);
            panel.setLookAndFeel (&main.getLookAndFeel());
            ver (panel.statusText().contains (T ("Dirección 2")), "connect: el panel dice quien esta", panel.statusText());
            juce::ComboBox* lista = nullptr;
            for (auto h : panel.getChildren()) if (auto x = dynamic_cast<juce::ComboBox*> (h)) lista = x;
            ver (lista != nullptr && lista->getText() == T ("Locución") && lista->getNumItems() == 4, "connect: y en que pista entra", lista != nullptr ? lista->getText() : juce::String());
            foto (panel, "82-connect-panel.png");
            panel.setLookAndFeel (nullptr);
        }
        PF::enviado = 0.0f; PF::bloques = 0; tarjeta.pico = 0.0f;
        esperar (300);
        ver (PF::bloques > 5 && PF::enviado < 1.0e-6f, "connect: su voz no vuelve a ella en la mezcla que se le envia", juce::String (PF::enviado.load(), 4));
        ver (std::abs (tarjeta.pico - 0.2f) < 0.02f, "connect: en parada se la oye, sin armar la pista y una sola vez", juce::String (tarjeta.pico.load(), 3));

        pista ("Locución")->getVolumePlugin()->setVolumeDb (-6.0f);
        esperar (300);
        tarjeta.pico = 0.0f;
        esperar (150);
        ver (std::abs (tarjeta.pico - 0.1f) < 0.01f, "connect: sigue el fader de su pista", juce::String (tarjeta.pico.load(), 3));
        pista ("Locución")->getVolumePlugin()->setVolumeDb (0.0f);

        // Las Direcciones: a los monitores, y con su volumen
        PF::voz = 0.0f; PF::dir1 = 0.1f; PF::dir2 = 0.3f;
        auto ajustes = c.getSettings();
        ajustes.mute[ConnectStation::direction2] = true;
        c.setSettings (ajustes);
        esperar (300);
        PF::enviado = 0.0f; tarjeta.pico = 0.0f;
        esperar (200);
        ver (std::abs (tarjeta.pico - 0.1f) < 0.01f && PF::enviado < 1.0e-6f, "connect: a Direccion se la oye, Direccion 2 en silencio, y no van a la mezcla", juce::String (tarjeta.pico.load(), 3) + " " + juce::String (PF::enviado.load(), 3));
        PF::dir1 = PF::dir2 = 0.0f;
        ajustes.mute[ConnectStation::direction2] = false;
        c.setSettings (ajustes);

        // --- Grabar, y cambiar de sesion
        auto grabar = [&] (const char* nombre, float valor)
        {
            auto& tr = studio.getEdit()->getTransport();
            PF::voz = valor;
            PF::enviado = 0.0f;
            TrackHelpers::setArmed (*pista (nombre), true);
            tr.setPosition (seg (0.0));
            esperar (200);
            tr.record (false);
            esperar (900);
            ver (tr.isRecording(), "connect: graba", nombre);
            tr.stop (false, false);
            esperar (400);
            PF::voz = 0.0f;
            const auto clips = pista (nombre)->getClips();
            auto w = clips.isEmpty() ? nullptr : dynamic_cast<te::WaveAudioClip*> (clips.getFirst());
            float nivelGrabado = -1.0f;
            juce::File archivo;

            if (w != nullptr)
            {
                archivo = w->getAudioFile().getFile();
                std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, archivo));
                if (l != nullptr)
                {
                    juce::AudioBuffer<float> m ((int) l->numChannels, (int) l->lengthInSamples);
                    l->read (&m, 0, m.getNumSamples(), 0, true, true);
                    nivelGrabado = m.getMagnitude (0, m.getNumSamples());
                }
            }
            ver (std::abs (nivelGrabado - valor) < 0.005f, "connect: su voz queda grabada en la pista", juce::String (nombre) + " " + juce::String (nivelGrabado, 3));
            ver (archivo.isAChildOf (studio.getSessionFile().getParentDirectory()), "connect: en la carpeta de su sesion", archivo.getFullPathName());
            ver (PF::enviado < 1.0e-6f, "connect: y mientras graba tampoco se oye a si misma", juce::String (PF::enviado.load(), 4));
            TrackHelpers::setArmed (*pista (nombre), false);
        };
        grabar ("Locución", 0.25f);

        // Al reproducir, a ella le llega lo grabado
        PF::segundos = -1.0;
        studio.getEdit()->getTransport().setPosition (seg (0.0));
        studio.getEdit()->getTransport().play (false);
        PF::enviado = 0.0f;
        esperar (200);
        ver (std::abs (PF::enviado - 0.25f * 0.7071f) < 0.01f, "connect: lo que se reproduce si le llega, con los 3 dB del panorama", juce::String (PF::enviado.load(), 3));
        ver (PF::segundos > 0.0, "connect: con su posicion, para el TC de las copias", juce::String (PF::segundos.load(), 2));
        PF::voz = 0.6f;
        tarjeta.pico = 0.0f;
        esperar (60);
        studio.getEdit()->getTransport().stop (false, false);
        PF::voz = 0.0f;
        auto antes = c.getSender();
        studio.closeSession();
        ver (studio.getEdit() == nullptr && c.isOpen() && PF::vivos == 4, "connect: al cerrar la sesion la conexion sigue viva");
        ver (Connect::state (nullptr) == Connect::State::ready && Connect::listeners (nullptr) == 7, "connect: y se sabe quien sigue ahi");
        ver (studio.openSession (b).wasOk(), "connect: abre otra sesion");
        esperar (300);
        ver (c.getSender() == antes && dynamic_cast<PF*> (antes)->enlace == "sala-123", "connect: es la misma conexion, con el mismo enlace");
        ver (ConnectStation::hasVoice (*pista ("Voz en off")), "connect: su voz entra en la pista de esta sesion");
        grabar ("Voz en off", 0.3f);

        // Cambiar de proyecto sin parar de grabar: lo grabado se queda en el suyo, y la conexion ni se entera
        {
            auto conectada = c.getSender();
            TrackHelpers::setArmed (*pista ("Voz en off"), true);
            const auto tomas = pista ("Voz en off")->getClips().size();
            studio.getEdit()->getTransport().setPosition (seg (20.0));
            PF::voz = 0.35f;
            esperar (200);
            studio.getEdit()->getTransport().record (false);
            esperar (800);
            ver (studio.getEdit()->getTransport().isRecording(), "connect: graba para cambiar sin parar");
            const auto audios = a.getSiblingFile ("Audio").getNumberOfChildFiles (juce::File::findFiles);
            ver (studio.openSession (a).wasOk() && ! studio.getEdit()->getTransport().isRecording(), "connect: se cambia de proyecto grabando");
            esperar (300);
            ver (c.getSender() == conectada && c.isOpen() && PF::vivos == 4 && a.getSiblingFile ("Audio").getNumberOfChildFiles (juce::File::findFiles) == audios, "connect: la conexion es la misma, y en el otro proyecto no entra nada");
            tarjeta.pico = 0.0f;
            esperar (200);
            ver (std::abs (tarjeta.pico - 0.35f) < 0.03f || tarjeta.pico > 0.05f, "connect: y se la sigue oyendo", juce::String (tarjeta.pico.load(), 3));

            for (int i = 0; i < 6; ++i)
            {
                studio.openSession (i % 2 == 0 ? b : a);
                studio.getEdit()->getTransport().play (false);
                esperar (40);
            }
            ver (c.getSender() == conectada && c.isOpen() && PF::vivos == 4, "connect: seis cambios seguidos y sigue abierta", juce::String (PF::vivos.load()));

            PF::voz = 0.0f;
            studio.openSession (b);
            ver (pista ("Voz en off") != nullptr && pista ("Voz en off")->getClips().size() == tomas + 1, "connect: la toma a medias esta en su proyecto", juce::String (pista ("Voz en off")->getClips().size()));
            studio.getEdit()->getTransport().stop (false, false);
            TrackHelpers::setArmed (*pista ("Voz en off"), false);
            esperar (200);
        }

        // Elegir otra pista, o ninguna: la sesion lo recuerda
        c.setVoiceTrack (*studio.getEdit(), pista ("Música"));
        ver (c.getVoiceTrack (*studio.getEdit()) == pista ("Música") && ! ConnectStation::hasVoice (*pista ("Voz en off")), "connect: se elige otra pista, y solo una la tiene");
        ver (studio.openSession (b).wasOk() && ConnectStation::hasVoice (*pista ("Música")), "connect: la sesion recuerda la pista elegida");
        c.setVoiceTrack (*studio.getEdit(), nullptr);
        ver (studio.openSession (b).wasOk() && c.getVoiceTrack (*studio.getEdit()) == nullptr, "connect: y tambien que en ninguna");
        ver (studio.openSession (sin).wasOk() && c.getVoiceTrack (*studio.getEdit()) == nullptr, "connect: sin pista de locucion no se inventa una");
        auto nueva = TrackHelpers::addAudioTrack (*studio.getEdit(), false, "Nueva");
        ver (nueva != nullptr && ! ConnectStation::hasVoice (*nueva), "connect: una pista nueva no se queda con su voz");

        // --- El video: entre un proyecto y otro, en negro, sin que Connect deje de recibirlo
        {
            Video::Info info;
            info.width = 640; info.height = 360; info.frames = 250;
            commands.invokeDirectly (Cmd::videoWindow, false);
            Video::add (*studio.getEdit(), dir.getChildFile ("no-esta.mp4"), info, 0.0);
            esperar (400);
            ver (Enlace::imagenes > 0, "connect: con video en la sesion, se envia", juce::String (Enlace::imagenes.load()));
            Enlace::paradas = Enlace::imagenes = 0;
            studio.closeSession();
            esperar (400);
            ver (Enlace::paradas == 0 && Enlace::imagenes > 0 && Enlace::negra, "connect: al cerrar la sesion el video sigue, en negro", juce::String (Enlace::paradas.load()) + " " + juce::String (Enlace::imagenes.load()));
            ver (studio.openSession (sin).wasOk() && c.isOpen(), "connect: y se abre la siguiente");
            esperar (300);
            commands.invokeDirectly (Cmd::videoWindow, false);
        }

        // La exportacion no lleva la toma ni las voces en directo
        PF::voz = PF::dir1 = 0.4f;
        const int van = PF::bloques;
        auto m = mezcla (*studio.getEdit(), dir.getChildFile ("mezcla.wav"), 0.0, 1.0);
        ver (m.getNumSamples() == 0 || m.getMagnitude (0, m.getNumSamples()) < 1.0e-6f, "connect: ni su voz ni la de Direccion salen en la exportacion", juce::String (van));
        PF::voz = PF::dir1 = 0.0f;

        // --- Cerrar y volver a abrir
        bool cerradas = false;
        c.closeWindows = [&] { cerradas = PF::vivos == 4; };
        c.close();
        ver (! c.isOpen() && PF::vivos == 0 && cerradas, "connect: al desconectar se quitan los plugins, despues de cerrar sus ventanas");
        c.closeWindows = nullptr;
        ver (c.open().isEmpty() && dynamic_cast<PF*> (c.getSender())->enlace == "sala-123", "connect: al volver a abrir, el mismo enlace");
        ajustes = c.getSettings();
        ajustes.openAtStart = true;
        ajustes.db[ConnectStation::direction] = -9.0f;
        c.setSettings (ajustes);
        tarjeta.stopThread (2000);
        studio.closeSession();
        main.removeFromDesktop();
        esperar (100);
    }

    ver (PF::vivos == 0, "connect: al cerrar Studio se cierra todo", juce::String (PF::vivos.load()));
    ajustesSinTarjeta (app, false);         // la simulada ya no esta: que no abra la del equipo

    {
        StudioEngine studio (app);
        auto& c = *ConnectStation::current();
        ver (c.getSettings().openAtStart && c.getSettings().db[ConnectStation::direction] == -9.0f && ! c.isOpen(), "connect: recuerda los ajustes");
        Tarjeta otra (studio.getEngine());      // sin tarjeta abierta no hay lista de entradas
        ver (c.getVoiceInput() != nullptr, "connect: y la entrada sigue en la lista, aunque este cerrada");
        otra.stopThread (2000);
        c.openAtStart();
        ver (c.isOpen() && dynamic_cast<PF*> (c.getSender())->enlace == "sala-123", "connect: se abre sola al arrancar, con el enlace de siempre");
        c.close();
        studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txConnectOpening", true);
        c.openAtStart();
        ver (! c.isOpen(), "connect: si la ultima vez Studio se cerro al abrirla, esta no se abre sola");
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    ConnectStation::makeForTests = nullptr;
    Connect::setTestApi (nullptr);
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
