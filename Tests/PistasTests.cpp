// «TxStudioUiTests pistas [carpeta]» (0.44): pista de instrumento, guardar como, duplicar, quitar plugins, tramos de video y
// desplazar la vista al arrastrar. Con la ventana completa y una tarjeta de sonido simulada, sin MIDI ni audio de verdad.
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/ClipOps.h"
#include "engine/Clipboard.h"
#include "engine/MidiIn.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"
#include "engine/Video.h"
#include "ui/InstrumentPanel.h"
#include "ui/MainComponent.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Dedo
{
    juce::Component& c;
    juce::Time ahora = juce::Time::getCurrentTime();

    void evento (float x, float y, int m)
    {
        juce::ModifierKeys::currentModifiers = m;
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        c.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, { x, y }, m, juce::MouseInputSource::defaultPressure,
                                       juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }

    void bajar (float x, float y, int m = 0)    { ahora += juce::RelativeTime::seconds (1.0); evento (x, y, m); esperar (30); evento (x, y, m | juce::ModifierKeys::leftButtonModifier); }
    void llevar (float x, float y, int m = 0)   { evento (x, y, m | juce::ModifierKeys::leftButtonModifier); esperar (30); }
    void soltar (float x, float y, int m = 0)   { evento (x, y, m); esperar (100); }

    void arrastrar (float x1, float y1, float x2, float y2, int m = 0)
    {
        bajar (x1, y1, m);
        for (int i = 1; i <= 5; ++i) llevar (x1 + (x2 - x1) * (float) i / 5.0f, y1 + (y2 - y1) * (float) i / 5.0f, m);
        soltar (x2, y2, m);
    }
};

template <typename T> T* dentro (juce::Component& c, std::function<bool (T&)> f = {})
{
    for (auto h : c.getChildren())
    {
        if (! h->isVisible()) continue;
        if (auto t = dynamic_cast<T*> (h)) if (! f || f (*t)) return t;
        if (auto t = dentro<T> (*h, f)) return t;
    }
    return nullptr;
}

struct Barras : Video::Source
{
    Video::Info i;
    Barras() { i.width = 160; i.height = 90; i.frames = 250; }
    const Video::Info& info() const override { return i; }
    juce::Image frame (std::int64_t) override { return juce::Image (juce::Image::RGB, 160, 90, true, juce::SoftwareImageType()); }
};
}

int pruebasPistas (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Pistas";
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-pistas-" + juce::Uuid().toString());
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
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (studio.getEngine());
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), -3000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        auto foto = [&] (juce::Component& c, const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
        };
        ver (studio.createSession ("Prueba", "vacia", "25", 0).wasOk(), "sesion nueva");
        if (studio.getEdit() == nullptr) return 1;
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
        Dedo r { main };
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };

        // ------------------------------------------------------------ Pista de instrumento
        {
            commands.invokeDirectly (Cmd::addInstrumentTrack, false);
            auto a = te::getAudioTracks (e).getLast();
            ver (a != nullptr && TrackHelpers::isInstrumentTrack (*a) && MidiIn::chosen (*a) == MidiIn::all && TrackHelpers::isArmed (*a), "instrumento: la pista nueva sale armada y con todos los teclados");
            if (a == nullptr) return 1;
            ver (MidiIn::missing (*a) == MidiIn::Missing::instrument, "instrumento: dice que falta el instrumento");
            te::Plugin::Ptr p = e.getPluginCache().createNewPlugin ("4osc", {});
            ver (p != nullptr, "instrumento: hay uno para probar");
            if (p == nullptr) return 1;
            um.beginNewTransaction();
            TrackHelpers::setInstrument (*a, p);
            ver (MidiIn::missing (*a) == MidiIn::Missing::nothing, "instrumento: con el, no falta nada", shortStatus (MidiIn::missing (*a)));

            e.getTransport().ensureContextAllocated();
            tarjeta.conectar (e.getCurrentPlaybackContext());
            esperar (400);
            auto suena = [&] (te::AudioTrack& t)
            {
                esperar (300);
                tarjeta.pico = 0.0f;
                const bool va = MidiIn::play (t, juce::MidiMessage::noteOn (1, 60, 0.9f));
                esperar (300);
                const float v = tarjeta.pico;
                MidiIn::play (t, juce::MidiMessage::noteOff (1, 60, 0.0f));
                esperar (700);
                return va ? v : -1.0f;
            };
            const float armada = suena (*a);
            ver (armada > 0.01f, "instrumento: al tocar, suena sin hacer nada mas", juce::String (armada, 4));
            tarjeta.pico = 0.0f;
            esperar (200);
            ver (tarjeta.pico < 0.001f, "instrumento: al soltar la tecla, se calla", juce::String (tarjeta.pico.load(), 4));
            TrackHelpers::setArmed (*a, false);
            esperar (500);
            tarjeta.pico = 0.0f;
            esperar (200);
            ver (tarjeta.pico < 0.001f, "instrumento: al desarmar, nada suena", juce::String (tarjeta.pico.load(), 4));
            const float sin = suena (*a);
            ver (sin >= 0.0f && sin < 0.001f && MidiIn::missing (*a) == MidiIn::Missing::arm, "instrumento: sin armar no suena, y lo dice", juce::String (sin, 4));
            TrackHelpers::setArmed (*a, true);

            // La segunda: la primera deja de sonar a la vez
            commands.invokeDirectly (Cmd::addInstrumentTrack, false);
            auto b = te::getAudioTracks (e).getLast();
            ver (b != a && TrackHelpers::isArmed (*b) && ! TrackHelpers::isArmed (*a), "instrumento: al crear otra, la de antes se desarma");
            um.beginNewTransaction();
            MidiIn::choose (*b, {});
            ver (MidiIn::missing (*b) == MidiIn::Missing::instrument && MidiIn::device (*b) == nullptr && ! MidiIn::play (*b, juce::MidiMessage::noteOn (1, 60, 0.9f)), "instrumento: sin entrada no le llega nada");
            um.undo();
            ver (MidiIn::chosen (*b) == MidiIn::all && MidiIn::device (*b) != nullptr, "instrumento: deshacer le devuelve la entrada");
            um.beginNewTransaction();
            MidiIn::choose (*a, "Teclado que no existe");
            ver (MidiIn::missing (*a) == MidiIn::Missing::keyboard && MidiIn::isWanted ("Teclado que no existe"), "instrumento: teclado sin conectar, se queda esperandolo");
            MidiIn::choose (*a, MidiIn::all);
            TrackHelpers::setArmed (*b, false);
            TrackHelpers::setArmed (*a, true);
            ver (suena (*a) > 0.01f, "instrumento: y al volver a todos, suena");

            // Grabar lo que se toca
            studio.getRecorder()->press();
            esperar (300);
            ver (e.getTransport().isRecording(), "instrumento: se puede grabar solo con el armado");
            for (int n : { 60, 64, 67 })
            {
                MidiIn::play (*a, juce::MidiMessage::noteOn (1, n, 0.8f));
                esperar (120);
                MidiIn::play (*a, juce::MidiMessage::noteOff (1, n, 0.0f));
                esperar (60);
            }
            e.getTransport().stop (false, false);
            esperar (400);
            auto mc = dynamic_cast<te::MidiClip*> (a->getClips().getFirst());
            ver (mc != nullptr && mc->getSequence().getNumNotes() == 3, "instrumento: lo tocado queda en un clip MIDI", mc != nullptr ? juce::String (mc->getSequence().getNumNotes()) : juce::String ("sin clip"));

            // El clip, con el raton
            auto vista = dentro<EditView> (main);
            ver (vista != nullptr, "la edicion, a la vista");
            if (mc == nullptr || vista == nullptr) return 1;
            vista->rebuildIfNeeded();
            um.beginNewTransaction();
            mc->setPosition ({ zona (2.0, 5.0), {} });
            esperar (200);
            auto px = [&] (double s) { return (float) main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), 0.0f)).x; };
            const auto cabecera = dentro<MidiButton> (*vista, [&] (MidiButton& x) { return x.isShowing(); });
            ver (cabecera != nullptr, "instrumento: la cabecera lleva su boton de entrada MIDI");
            if (cabecera == nullptr) return 1;
            const float y = (float) main.getLocalPoint (cabecera, juce::Point<int> (0, 12)).y;
            auto ini = [&] { return mc->getPosition().getStart().inSeconds(); };
            auto fin = [&] { return mc->getPosition().getEnd().inSeconds(); };
            r.arrastrar (px (3), y, px (4), y);
            ver (std::abs (ini() - 3.0) < 0.05 && std::abs (fin() - 6.0) < 0.05 && studio.getSelectionManager().isSelected (mc), "clip MIDI: se mueve arrastrando", juce::String (ini()));
            r.arrastrar (px (fin()) - 2, y, px (8), y);
            ver (std::abs (fin() - 8.0) < 0.1 && std::abs (ini() - 3.0) < 0.05, "clip MIDI: el borde derecho lo alarga", juce::String (fin()));
            foto (main, "70-instrumento.png");
            e.getTransport().setPosition (seg (4.0));
            commands.invokeDirectly (Cmd::split, false);
            ver (a->getClips().size() == 2, "clip MIDI: se divide en el cursor", juce::String (a->getClips().size()));
            um.undo();
            studio.getSelectionManager().selectOnly (mc);
            commands.invokeDirectly (Cmd::duplicate, false);
            ver (a->getClips().size() == 2 && std::abs (a->getClips()[1]->getPosition().getStart().inSeconds() - fin()) < 0.01, "clip MIDI: se duplica detras");
            commands.invokeDirectly (Cmd::deleteSelection, false);
            ver (a->getClips().size() == 1, "clip MIDI: Supr quita el elegido");

            // A otra pista: solo si es de instrumento
            auto voz = TrackHelpers::addAudioTrack (e, false, "Voz");
            esperar (200);
            const float alto = 86.0f;
            r.arrastrar (px (4), y, px (4), y + 2 * alto);
            ver (mc->getTrack() == a && voz->getClips().isEmpty(), "clip MIDI: a una pista de audio no se puede llevar");
            r.arrastrar (px (4), y, px (4), y + alto);
            ver (mc->getTrack() == b, "clip MIDI: a otra de instrumento, si");
            um.undo();

            // Menu y teclado en pantalla
            auto menu = cabecera->buildMenu();
            juce::StringArray textos;
            for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();) textos.add (it.getItem().text);
            const auto todo = textos.joinIntoString ("|");
            ver (todo.contains ("1. Instrumento") && todo.contains ("2. Entrada MIDI") && todo.contains ("3. Escuchar") && todo.contains (T ("Teclado en pantalla")) && todo.contains (T ("Todos los teclados")),
                 "instrumento: el menu lleva los pasos", todo);
            vista->selectTrack (a);
            KeyboardPanel teclado (ctx, [a] { return a; });
            teclado.setLookAndFeel (&main.getLookAndFeel());
            ver (teclado.getStatus().startsWith ("Lista"), "teclado en pantalla: dice que esta lista", teclado.getStatus());
            foto (teclado, "71-teclado.png");
            TrackHelpers::setArmed (*a, false);
            esperar (300);
            auto arreglar = dentro<juce::TextButton> (teclado, [] (juce::TextButton& t) { return HelpCatalog::findTag (&t) == "keyboard.fix"; });
            ver (arreglar != nullptr && teclado.getStatus().contains ("(R)"), "teclado en pantalla: sin armar, dice que falta y ofrece arreglarlo", teclado.getStatus());
            foto (teclado, "72-teclado-falta.png");
            if (arreglar != nullptr) arreglar->onClick();
            ver (TrackHelpers::isArmed (*a), "teclado en pantalla: y lo arregla");
            const auto ids = ayuda.ids();
            for (auto* id : { "track.midi", "keyboard.panel", "keyboard.octave", "keyboard.fix", "edit.midiClip", "aaf.destination" }) ver (ids.contains (id), "ayuda nueva", id);
            teclado.setLookAndFeel (nullptr);
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (300);
            foto (main, "73-instrumento-mezcla.png");
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (200);

            // Audio: al desarmar deja de oirse la entrada, tambien si la sesion se abrio con la pista ya armada
            const auto entradas = TrackHelpers::getInputsFor (studio.getEngine(), false);
            ver (! entradas.isEmpty(), "hay una entrada para probar");
            if (! entradas.isEmpty()) 
            {
                entradas.getFirst()->setMonitorMode (te::InputDevice::MonitorMode::automatic);     // la simulada nace en «siempre»; las de verdad, en automatico
                TrackHelpers::assignInput (*voz, entradas.getFirst());
            }
            TrackHelpers::setArmed (*voz, true);
            tarjeta.fijo = 0.25f;
            auto oido = [&] { esperar (400); tarjeta.pico = 0.0f; esperar (200); return tarjeta.pico.load(); };
            const float con = oido();
            {
                const juce::ScopedLock sl (tarjeta.lock);
                e.getTransport().freePlaybackContext();
                e.getTransport().ensureContextAllocated();
                tarjeta.ctx = e.getCurrentPlaybackContext();
            }
            const float rehecho = oido();
            TrackHelpers::setArmed (*voz, false);
            const float despues = oido();
            ver (con > 0.05f && rehecho > 0.05f && despues < 0.001f, "audio: al desarmar deja de oirse la entrada", juce::String (con, 3) + " / " + juce::String (rehecho, 3) + " / " + juce::String (despues, 3));
            tarjeta.fijo = 0.0f;
            tarjeta.stopThread (2000);
            studio.getSelectionManager().deselectAll();
        }

        // ------------------------------------------------------------ Duplicar, tramos y desplazar la vista
        {
            while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
            auto wav = escribir (studio.getSessionFile().getParentDirectory().getChildFile ("Audio").getChildFile ("tono.wav"), 4.0, [] (double t) { return 0.3f * (float) std::sin (t * 2000.0); });
            juce::Array<te::AudioTrack*> ts;
            for (int i = 0; i < 14; ++i) ts.add (TrackHelpers::addAudioTrack (e, false, "P" + juce::String (i + 1)));
            te::Clip::Ptr c = ts[0]->insertWaveClip ("tono", wav, { zona (1.0, 3.0), {} }, false);
            auto vista = dentro<EditView> (main);
            if (vista == nullptr) return 1;
            esperar (300);
            auto px = [&] (double s) { return (float) main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), 0.0f)).x; };

            // El portapapeles del usuario no se toca al duplicar
            studio.getSelectionManager().selectOnly (c.get());
            commands.invokeDirectly (Cmd::copy, false);
            te::Clip::Ptr otro = ts[1]->insertWaveClip ("otro", wav, { zona (0.0, 1.0), {} }, false);
            studio.getSelectionManager().selectOnly (otro.get());
            vista->duplicateSelection (5);
            ver (ts[1]->getClips().size() == 6 && std::abs (ts[1]->getClips()[5]->getPosition().getStart().inSeconds() - 5.0) < 1.0e-6, "duplicar 5 veces: seguidas", juce::String (ts[1]->getClips().size()));
            um.undo();
            ver (ts[1]->getClips().size() == 1, "duplicar: un solo deshacer");
            vista->selectTrack (ts[2]);
            studio.getSelectionManager().deselectAll();
            e.getTransport().setPosition (seg (10.0));
            commands.invokeDirectly (Cmd::paste, false);
            ver (ts[2]->getClips().size() == 1 && ts[2]->getClips()[0]->getName() == "tono", "duplicar no cambia lo que hubiera copiado");

            // Quitar los plugins
            for (int i = 0; i < 3; ++i)
                if (auto q = e.getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {}))
                    TrackHelpers::insertPluginAt (ts[i % 2]->pluginList, q, i / 2, false);
            const int de = TrackHelpers::getInserts (ts[0]->pluginList).size() + TrackHelpers::getInserts (ts[1]->pluginList).size();
            vista->selectTrack (ts[0]);
            commands.invokeDirectly (Cmd::removePlugins, false);
            ver (de == 3 && TrackHelpers::getInserts (ts[0]->pluginList).isEmpty() && TrackHelpers::getInserts (ts[1]->pluginList).size() == 1 && ts[0]->getVolumePlugin() != nullptr,
                 "quitar todos los plugins: solo los de la pista elegida, y el fader se queda");
            um.undo();
            ver (TrackHelpers::getInserts (ts[0]->pluginList).size() == 2, "y deshacer los devuelve");

            // Arrastrar hasta el borde derecho y dejar el raton quieto alli: la vista sigue sola
            const float y0 = (float) main.getLocalPoint (vista, juce::Point<int> (0, EditView::infoHeight)).y;
            auto cab = dentro<juce::Label> (*vista, [] (juce::Label& l) { return l.getText() == "P1"; });
            ver (cab != nullptr && y0 > 0, "la primera pista, a la vista");
            if (cab == nullptr) return 1;
            const float fila1 = (float) main.getLocalPoint (cab, juce::Point<int> (0, 12)).y;
            const double antes = c->getPosition().getStart().inSeconds();
            const float derecha = (float) main.getLocalPoint (vista, juce::Point<int> (vista->getWidth() - 20, 0)).x;
            r.bajar (px (2.0), fila1);
            r.llevar (px (2.0) + 40, fila1);
            r.llevar (derecha, fila1);
            const double visto = c->getPosition().getStart().inSeconds();
            for (int i = 0; i < 30; ++i) r.llevar (derecha + (float) (i % 2), fila1);      // aqui no hay repeticion: el boton del raton de verdad no esta pulsado
            const double luego = c->getPosition().getStart().inSeconds();
            ver (visto > antes + 5.0 && luego > visto + 2.0, "arrastrar fuera por la derecha: la vista se desplaza y el clip sigue al raton", juce::String (visto, 2) + " -> " + juce::String (luego, 2));
            r.soltar (derecha, fila1);
            ver (std::abs (px (c->getPosition().getStart().inSeconds() + 1.0) - derecha) < 60.0f, "y se queda bajo el raton", juce::String (px (c->getPosition().getStart().inSeconds() + 1.0) - derecha));
            um.undo();
            e.getTransport().setPosition (seg (0.0));
            vista->revealCursor();
            esperar (100);

            // Hacia abajo, a una pista que no se veia
            const float abajo = (float) main.getLocalPoint (vista, juce::Point<int> (0, vista->getHeight() - 18)).y;
            r.bajar (px (2.0), fila1);
            r.llevar (px (2.0), fila1 + 40);
            for (int i = 0; i < 90; ++i) r.llevar (px (2.0) + (float) (i % 2), abajo);
            r.soltar (px (2.0), abajo);
            const int destino = ts.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack()));
            ver (destino >= 9 && std::abs (c->getPosition().getStart().inSeconds() - antes) < 0.05, "arrastrar hacia abajo: llega a las pistas que no se veian", "pista " + juce::String (destino + 1));
            um.undo();
            vista->rebuildIfNeeded();
        }

        // ------------------------------------------------------------ Video: tramos
        {
            const auto archivo = dir.getChildFile ("pieza.mov");
            archivo.replaceWithText ("falso");
            um.beginNewTransaction();
            Video::add (e, archivo, Barras().info(), 2.0);          // de 2 a 12 s
            auto vista = dentro<EditView> (main);
            esperar (300);
            auto& pv = vista->getVideoLane();
            auto px = [&] (double s) { return (float) main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), 0.0f)).x; };
            const float y = (float) main.getLocalPoint (&pv, juce::Point<int> (0, 20)).y;
            r.arrastrar (px (4), y, px (6), y, juce::ModifierKeys::altModifier);
            ver (vista->hasTimeSelection(), "video: Alt + arrastrar sobre el clip marca un tramo");
            foto (main, "74-video-tramo.png");
            commands.invokeDirectly (Cmd::copy, false);
            commands.invokeDirectly (Cmd::deleteSelection, false);
            auto cs = Video::clips (e);
            ver (cs.size() == 2 && cerca (cs[0].end(), 4.0) && cerca (cs[1].start(), 6.0) && cerca (cs[1].offset(), 4.0), "video: Supr quita solo el tramo", juce::String (cs.size()));
            e.getTransport().setPosition (seg (20.0));
            commands.invokeDirectly (Cmd::paste, false);
            cs = Video::clips (e);
            bool pegado = false;
            for (auto& k : cs) pegado = pegado || (cerca (k.start(), 20.0) && cerca (k.end(), 22.0) && cerca (k.offset(), 2.0));
            ver (cs.size() == 3 && pegado, "video: y se pega recortado");
            e.getTransport().setPosition (seg (3.0));
            r.bajar (px (2.5), y); r.soltar (px (2.5), y);
            e.getTransport().setPosition (seg (3.0));
            commands.invokeDirectly (Cmd::trimStart, false);
            ver (cerca (Video::clips (e)[0].start(), 3.0) || std::any_of (Video::clips (e).begin(), Video::clips (e).end(), [] (auto& k) { return cerca (k.start(), 3.0) && cerca (k.offset(), 1.0); }),
                 "video: cortar hasta el inicio en el cursor");
            commands.invokeDirectly (Cmd::duplicate, false);
            ver (Video::clips (e).size() == 4, "video: duplicar", juce::String (Video::clips (e).size()));
            for (auto& q : Video::clips (e)) Video::remove (e, q);
        }

        // ------------------------------------------------------------ Guardar como
        {
            const auto uno = studio.getSessionFile();
            studio.saveSession();
            const auto textoUno = uno.loadFileAsString();
            te::getAudioTracks (e).getFirst()->setName ("Cambiada");
            ver (studio.canSaveAs ("Prueba", uno.getParentDirectory()).failed() && studio.canSaveAs (" ", uno.getParentDirectory()).failed(), "guardar como: no pisa otra ni vale sin nombre");
            const auto r1 = studio.saveSessionAs ("Prueba v2", uno.getParentDirectory());
            ver (r1.wasOk() && studio.getSessionName() == "Prueba v2" && studio.getEdit() == &e, "guardar como, en la misma carpeta: sigue abierta, con el otro nombre", r1.getErrorMessage());
            ver (uno.loadFileAsString() == textoUno && studio.getSessionFile().loadFileAsString().contains ("Cambiada"), "guardar como: la de antes se queda como estaba");

            const auto carpeta = dir.getChildFile ("Copia aparte");
            const auto desde = studio.getSessionFile().getParentDirectory();
            const auto r2 = StudioEngine::copySessionFiles (desde, carpeta, [] (double) { return true; });
            const auto r3 = r2.wasOk() ? studio.saveSessionAs ("Copia aparte", carpeta) : r2;
            ver (r3.wasOk() && studio.getSessionFile().getParentDirectory() == carpeta && studio.getEdit() != nullptr, "guardar como, en otra carpeta: se abre la nueva", r3.getErrorMessage());
            bool suyo = false, ajeno = false;
            if (auto n = studio.getEdit())
                for (auto t : te::getAudioTracks (*n))
                    for (auto k : t->getClips())
                        if (auto w = dynamic_cast<te::WaveAudioClip*> (k))
                        {
                            const auto f = w->getOriginalFile();
                            suyo = suyo || (f.existsAsFile() && f.isAChildOf (carpeta));
                            ajeno = ajeno || ! f.isAChildOf (carpeta);
                        }
            ver (suyo && ! ajeno, "guardar como: usa su propio audio, no el de la original");
            ver (carpeta.findChildFiles (juce::File::findFiles, true, "*.txstudio").size() == 1, "guardar como: no arrastra las otras sesiones");
            int veces = 0;
            const auto cortada = dir.getChildFile ("Cortada");
            ver (StudioEngine::copySessionFiles (carpeta, cortada, [&] (double) { return ++veces < 1; }).failed() && ! cortada.exists(), "guardar como: al cancelar no deja nada");
        }

        esperar (200);
        studio.closeSession();
        main.removeFromDesktop();
        esperar (200);
    }
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
