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
    static inline std::atomic<float> haciaLocucion { -1.0f };

    static const Connect::Api* api()
    {
        static const Connect::Api a { 1, (int) sizeof (Connect::Api),
            [] { return (std::int32_t) quienes.load(); }, [] (std::int32_t, float) {}, [] (const float*, std::int32_t, double) {},
            [] (const std::uint8_t* px, std::int32_t w, std::int32_t h, std::int32_t paso, const char*)
            {
                if (px == nullptr) { ++paradas; return; }
                ++imagenes;
                negra = juce::ByteOrder::littleEndianInt (px + paso * (h / 2) + 4 * (w / 2)) % 0x1000000 == 0;
            },
            [] (float g) { haciaLocucion = g; } };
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
            for (auto h : panel.getChildren()) if (auto x = dynamic_cast<juce::ComboBox*> (h); x != nullptr && HelpCatalog::findTag (x) == "connect.track") lista = x;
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

        // --- La Locucion oye a las Direcciones: abierta en parada y al reproducir, cerrada al grabar
        {
            auto& tr = studio.getEdit()->getTransport();
            auto nivel = [&] { esperar (120); return Enlace::haciaLocucion.load(); };
            auto cerca = [] (float x, float y) { return std::abs (x - y) < 0.005f; };
            ver (c.canSetDirection() && cerca (nivel(), 1.0f) && c.isDirectionOpen(), "connect: en parada, la Locucion oye a Direccion");
            tr.play (false);
            ver (cerca (nivel(), 1.0f), "connect: y al reproducir");
            tr.stop (false, false);
            TrackHelpers::setArmed (*pista ("Locución"), true);
            auto graba = [&]
            {
                tr.setPosition (seg (30.0));
                esperar (200);
                Enlace::haciaLocucion = -1.0f;
                tr.record (false);
                esperar (500);
                const float g = Enlace::haciaLocucion;
                const bool si = tr.isRecording();
                tr.stop (true, false);
                esperar (200);
                return si ? g : -2.0f;
            };
            const float grabando = graba();
            ver (cerca (grabando, 0.0f) && cerca (nivel(), 1.0f), "connect: al grabar se cierra, y al parar se abre", juce::String (grabando));
            auto v = c.getSettings();
            v.toTalentDb = -6.0f;
            c.setSettings (v);
            ver (cerca (nivel(), 0.501f), "connect: a su nivel", juce::String (Enlace::haciaLocucion.load()));
            v.toTalent = ConnectStation::Direction::open;
            c.setSettings (v);
            const float siempre = graba();
            ver (cerca (siempre, 0.501f), "connect: siempre abierta, tambien al grabar", juce::String (siempre));
            v.toTalent = ConnectStation::Direction::closed;
            c.setSettings (v);
            ver (cerca (nivel(), 0.0f) && ! c.isDirectionOpen(), "connect: y cerrada a mano");
            v.toTalent = ConnectStation::Direction::automatic;
            v.toTalentDb = 0.0f;
            c.setSettings (v);
            TrackHelpers::setArmed (*pista ("Locución"), false);

            static Connect::Api vieja = *Enlace::api();
            vieja.size = (int) offsetof (Connect::Api, directionToTalent);
            Connect::setTestApi (&vieja);
            Enlace::haciaLocucion = -1.0f;
            ver (cerca (nivel(), -1.0f) && ! c.canSetDirection() && c.isDirectionOpen(), "connect: con un Connect anterior no se llama a lo que no tiene, y se sabe que esta abierta");
            Connect::setTestApi (Enlace::api());
        }

        // --- Un plugin de Connect puesto a mano: avisa, sin bloquear
        {
            HelpCatalog ayuda;
            AppContext ct { studio, commands, ayuda, main.getLookAndFeel() };
            const int antesVentanas = juce::TopLevelWindow::getNumTopLevelWindows(), modales = juce::ModalComponentManager::getInstance()->getNumModalComponents();
            if (auto q = juce::ModalComponentManager::getInstance()->getModalComponent (0)) std::printf ("       ya habia: %s\n", q->getName().toRawUTF8());
            ConnectPanel::advise (ct);
            ConnectPanel::advise (ct);
            esperar (50);
            ver (juce::TopLevelWindow::getNumTopLevelWindows() == antesVentanas + 1 && juce::ModalComponentManager::getInstance()->getNumModalComponents() == modales, "connect: el aviso sale una vez y no bloquea", juce::String (antesVentanas) + " " + juce::String (juce::TopLevelWindow::getNumTopLevelWindows()) + " " + juce::String (juce::ModalComponentManager::getInstance()->getNumModalComponents()));
            for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
                if (auto w = juce::TopLevelWindow::getTopLevelWindow (i); w->getName() == "TxSound Connect") foto (*w, "83-connect-aviso.png");
            ConnectPanel::closeWindows();
            esperar (50);
        }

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
            esperar (100);
            ver (std::abs (Enlace::haciaLocucion - 1.0f) < 0.005f, "connect: tras cambiar de proyecto grabando, la Locucion vuelve a oir a Direccion");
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

//==============================================================================
// «TxStudioUiTests conexionreal <plugin.vst3>» (0.57): Studio con el Connect de verdad, y personas de verdad (navegadores) al otro lado.
// Lo lleva pruebas\probar.ps1 -Caso studio, de TxSound Connect, por la entrada: una orden por linea y una respuesta que empieza por «> ».
// El plugin es el de pruebas: solo en este PC, sin tunel y sin la configuracion del usuario.
#include <deque>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

int conexionDeVerdad (const juce::File& plugin)
{
    const char* app = "TxSound Studio Pruebas Conexion Real";
    ajustesSinTarjeta (app);
    Tarjeta::velocidad = 1.0;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-conexion-real-" + juce::Uuid().toString());
    dir.createDirectory();

    static std::mutex m;
    static std::deque<std::string> ordenes;
    std::thread ([] { for (std::string l; std::getline (std::cin, l);) { std::lock_guard<std::mutex> g (m); ordenes.push_back (l); }
                      std::lock_guard<std::mutex> g (m); ordenes.push_back ("fin"); }).detach();

    {
        StudioEngine studio (app);
        auto& engine = studio.getEngine();
        auto& c = *ConnectStation::current();
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (engine);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (0, 0, 1400, 860);
        auto& pm = engine.getPluginManager();
        juce::OwnedArray<juce::PluginDescription> hay;
        for (auto f : pm.pluginFormatManager.getFormats())
            if (f->getName() == "VST3") pm.knownPluginList.scanAndAddFile (plugin.getFullPathName(), false, hay, *f);

        const auto tono = escribir (dir.getChildFile ("programa.wav"), 60.0, [] (double t) { return 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * t); });
        juce::File sesiones[2];
        for (int i = 0; i < 2; ++i)
        {
            const juce::String n = i == 0 ? "Uno" : "Dos";
            sesiones[i] = dir.getChildFile (n).getChildFile (n + ".txstudio");
            sesiones[i].getParentDirectory().createDirectory();
            auto e = te::createEmptyEdit (engine, sesiones[i]);
            for (auto t : te::getAudioTracks (*e)) e->deleteTrack (t);
            auto p = TrackHelpers::addAudioTrack (*e, false, "Totales");
            p->insertWaveClip ("Programa", tono, { { seg (0.0), seg (60.0) }, {} }, false);
            TrackHelpers::addAudioTrack (*e, false, juce::String::fromUTF8 ("Locución"));
            te::EditFileOperations (*e).save (false, true, false);
        }
        auto voz = [&] { for (auto t : te::getAudioTracks (*studio.getEdit())) if (ConnectStation::hasVoice (*t)) return t; return (te::AudioTrack*) nullptr; };
        // Nivel en dB de cada tono (programa, Locucion, Direccion, Direccion 2), en el segundo del medio
        auto tonos = [] (const juce::AudioBuffer<float>& b)
        {
            juce::String r;
            const int n = juce::jmin (48000, b.getNumSamples()), i0 = (b.getNumSamples() - n) / 2;
            for (double hz : { 440.0, 700.0, 1000.0, 1300.0 })
            {
                double s = 0, k = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = juce::MathConstants<double>::twoPi * hz * i / 48000.0, w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n);
                    s += w * b.getSample (0, i0 + i) * std::sin (a);
                    k += w * b.getSample (0, i0 + i) * std::cos (a);
                }
                r << juce::String (juce::Decibels::gainToDecibels (n > 0 ? 4.0 * std::sqrt (s * s + k * k) / n : 0.0, -200.0), 1) << " ";
            }
            return r.trim();
        };

        for (bool fin = false; ! fin;)
        {
            esperar (10);
            std::string l;
            { std::lock_guard<std::mutex> g (m); if (! ordenes.empty()) { l = ordenes.front(); ordenes.pop_front(); } }
            if (l.empty()) continue;
            std::istringstream is (l);
            std::string o;
            is >> o;
            juce::String r = "ok";
            auto e = studio.getEdit();

            if (o == "abrir")           { r = c.open(); if (! tarjeta.isThreadRunning()) tarjeta.startThread(); }
            else if (o == "sesion")     { int n = 0; is >> n; r = studio.openSession (sesiones[n]).wasOk() ? "ok" : "fallo"; esperar (200); if (auto t = voz()) TrackHelpers::setArmed (*t, true); }
            else if (o == "cerrar")     studio.closeSession();
            else if (o == "play")       { e->getTransport().setPosition (seg (0.0)); e->getTransport().play (false); }
            else if (o == "stop")       { e->getTransport().stop (false, false); esperar (300); }
            else if (o == "graba")      { e->getTransport().setPosition (seg (1.0)); e->getTransport().record (false); esperar (400); r = e->getTransport().isRecording() ? "ok" : "fallo"; }
            else if (o == "modo")       { int n = 0; float db = 0; is >> n >> db; auto s = c.getSettings(); s.toTalent = (ConnectStation::Direction) n; s.toTalentDb = db; c.setSettings (s); }
            else if (o == "toma")       // lo ultimo grabado en la pista de su voz
            {
                r = "nada";
                if (auto t = voz(); t != nullptr && ! t->getClips().isEmpty())
                    if (auto w = dynamic_cast<te::WaveAudioClip*> (t->getClips().getLast()))
                        if (std::unique_ptr<juce::AudioFormatReader> x (te::AudioFileUtils::createReaderFor (engine, w->getAudioFile().getFile())); x != nullptr)
                        {
                            juce::AudioBuffer<float> b (1, (int) x->lengthInSamples);
                            x->read (&b, 0, b.getNumSamples(), 0, true, false);
                            r = tonos (b);
                        }
            }
            else if (o == "borratoma")  { if (auto t = voz()) while (! t->getClips().isEmpty()) t->getClips().getLast()->removeFromParent(); }
            else if (o == "exporta")    r = tonos (mezcla (*e, dir.getChildFile ("mezcla.wav"), 0.0, 3.0));
            else if (o == "fin")        fin = true;

            if (! fin) std::cout << "> " << r << std::endl;
        }

        c.close();
        tarjeta.stopThread (2000);
        studio.closeSession();
        engine.getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::cout << "> cerrado" << std::endl;
    return 0;
}
