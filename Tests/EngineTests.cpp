// Pruebas de integracion del timecode con el motor real (Tracktion Engine), sin interfaz ni audio.
//   TxStudioEngineTests            (trabaja en una carpeta temporal que borra al acabar)
// No toca los ajustes ni las sesiones de TxSound Studio: usa su propio nombre de motor.
#include <tracktion_engine/tracktion_engine.h>
#include "engine/QuietErrors.h"
#include "engine/SessionTimecode.h"
#include "engine/Markers.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"
#include "engine/Normalize.h"
#include "engine/Controllers.h"
#include "engine/HuiSurface.h"
#include "engine/StudioMackie.h"
#include "Pila.h"
#include "Vigilante.h"
#include "engine/FaderCalibrator.h"
#include "MackieEmulator.h"
#include "Comun.h"

namespace te = tracktion;
using namespace txs;

void crearDemo (const juce::File&);
int pruebasVideo();                                      // VideoTests.cpp (S3)
int pruebasAaf (const juce::File& ejemplosDeLibAAF);     // AafTests.cpp (S4)
void pruebasTalkback();                                  // TalkTests.cpp (S5)
void pruebasBasicos();                                   // BasicosTests.cpp (0.40)
int probarAaf (const juce::File& aaf, const juce::File& medios);
void pruebasVoz (const juce::String& archivo);
void pruebasRepara();
int pruebasFormato();                                    // FormatoTests.cpp (clips mono y estereo)
int pruebasEdicion (bool edicion, bool grabacion);       // EdicionTests.cpp (S2c)
int pruebasAutomatizacion();                             // AutomatizacionTests.cpp (S2d)
int pruebasExportar();                                   // ExportarTests.cpp (marcadores de ciclo, exportacion y cola)
int pruebasMezcla();                                     // MezclaTests.cpp (llave, solos, polaridad)
int pruebasAutoguardado();                               // AutoguardadoTests.cpp (copias y recuperacion)
int pruebasMusica (int cuantas);                             // MusicaTests.cpp (ajustar musica a una duracion)
int pruebasCola();                                          // ColaTests.cpp (exportar con la cola de la reverb)
int pruebasTomasSeguras (int veces);                     // TomasSegurasTests.cpp (grabar tras exportar, cambios de dispositivo)
int pruebasPlantillas();                                 // PlantillasTests.cpp (plantillas de sesion)
int pruebasTarjetas();                                   // TarjetasTests.cpp (relojes y tarjetas agregadas)
int pruebasTarjetaAgregada();

static int pruebasBase()
{
    auto uiPropia = std::make_unique<UiPruebas>();
    auto& ui = *uiPropia;
    // Cada ejecucion, con su carpeta temporal: a la vez, unas borraban los archivos de otras
   #if JUCE_WINDOWS
    const auto temporal = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-" + juce::Uuid().toString());
    temporal.createDirectory();
    _wputenv_s (L"TMP", temporal.getFullPathName().toWideCharPointer());
    const juce::ScopeGuard borrarTemporal { [&] { temporal.deleteRecursively(); } };
   #endif
    te::Engine engine ("TxSound Studio Pruebas", std::move (uiPropia), std::make_unique<MotorPruebas>());

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-" + juce::Uuid().toString());
    dir.createDirectory();
    auto sesion = dir.getChildFile ("Prueba.txstudio");

    {
        auto edit = te::createEmptyEdit (engine, sesion);
        auto& e = *edit;
        SessionTc::AbsoluteClips absolutos (e);

        // --- Sesion por defecto: 25 fps, 00:00:00:00
        SessionTc::setup (e, tc::defaultRate(), 0);
        juce::String err;
        ver (SessionTc::format (e, 0.0) == "00:00:00:00", "sesion nueva empieza en 00:00:00:00");
        ver (std::string (SessionTc::rate (e).id) == "25", "25 fps por defecto");
        ver (cerca (*SessionTc::parse (e, "00:00:10:00", err), 10.0), "TC 00:00:10:00 = 10 s de la linea de tiempo");
        ver (SessionTc::format (e, 10.0) == "00:00:10:00" && SessionTc::format (e, 10.039) == "00:00:10:00"
             && SessionTc::format (e, 10.04) == "00:00:10:01", "contador: cuadro que contiene el instante");
        ver (! SessionTc::parse (e, "00:00:10:25", err) && err.isNotEmpty(), "TC no valido: error explicado");

        // --- Clip colocado en un TC
        auto track = te::getAudioTracks (e).getFirst();
        if (track == nullptr) { e.ensureNumberOfAudioTracks (1); track = te::getAudioTracks (e).getFirst(); }
        auto wavA = escribirBwf (dir.getChildFile ("a.wav"), (juce::int64) 48000 * (10 * 3600 + 2));   // TC origen 10:00:02:00
        auto clip = track->insertWaveClip ("a", wavA, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);
        ver (clip != nullptr, "clip insertado");

        auto t = SessionTc::parse (e, "00:00:05:12", err);
        clip->setStart (te::TimePosition::fromSeconds (*t), false, true);
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:00:05:12", "clip colocado en 00:00:05:12 queda en ese TC");
        ver (cerca (clip->getPosition().getLength().inSeconds(), 2.0), "colocar no cambia la duracion");

        // --- Inicio 10:00:00:00 manteniendo el TC de los clips
        auto r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("10:00:00:00", tc::defaultRate()), true);
        ver (r.failed() && SessionTc::startText (e) == "00:00:00:00", "inicio posterior a un clip: se rechaza sin tocar nada");
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:00:05:12", "... y el clip sigue en su TC");

        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("00:00:00:00", tc::defaultRate()), true);   // sin cambio
        clip->setStart (te::TimePosition::fromSeconds (*SessionTc::parse (e, "00:01:00:00", err)), false, true);
        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("00:00:30:00", tc::defaultRate()), true);
        ver (r.wasOk() && SessionTc::startText (e) == "00:00:30:00", "inicio cambiado a 00:00:30:00");
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:01:00:00" && cerca (inicioDe (clip.get()), 30.0),
             "mantener TC: el clip sigue en 00:01:00:00 (30 s desde el inicio)");
        ver (! SessionTc::parse (e, "00:00:29:24", err), "TC anterior al inicio: se rechaza");
        ver (cerca (SessionTc::parse (e, "1:30", err).value_or (-1), 60.0), "minutos y segundos sin la hora: la de la sesion");
        ver (! SessionTc::parse (e, "0:10", err) && err.isNotEmpty(), "minutos y segundos de antes del inicio: se rechaza");
        {
            auto otra = te::createEmptyEdit (engine, dir.getChildFile ("Hora.txstudio"));
            SessionTc::change (*otra, tc::defaultRate(), *tc::parse ("09:59:50:00", tc::defaultRate()), false);
            ver (cerca (SessionTc::parse (*otra, "0:05", err).value_or (-1), 15.0) && cerca (SessionTc::parse (*otra, "59:55", err).value_or (-1), 5.0), "sesion que empieza en 09:59:50:00: 0:05 es 10:00:05:00");
        }
        ver (cerca (SessionTc::parseMinSec ("1:30,5", err).value_or (-1), 90.5) && cerca (SessionTc::parseMinSec ("90", err).value_or (-1), 90.0)
              && cerca (SessionTc::parseMinSec ("1:00:05", err).value_or (-1), 3605.0), "minutos y segundos: 1:30,5, 90 y 1:00:05");
        ver (! SessionTc::parseMinSec ("1:75", err) && ! SessionTc::parseMinSec ("", err) && ! SessionTc::parseMinSec ("1.2.3", err) && ! SessionTc::parseMinSec ("hola", err) && err.isNotEmpty(),
             "minutos y segundos no validos: error explicado");

        // --- Mantener en su sitio: cambia el TC del clip
        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("10:00:00:00", tc::defaultRate()), false);
        ver (r.wasOk() && cerca (inicioDe (clip.get()), 30.0) && SessionTc::format (e, 30.0) == "10:00:30:00",
             "mantener en su sitio: el clip pasa a 10:00:30:00");

        // --- TC de origen BWF
        const auto origen = SessionTc::fileOriginSeconds (wavA);
        ver (origen && cerca (*origen, 10 * 3600 + 2.0), "lee el TC de origen del BWF (10:00:02:00)");
        ver (! SessionTc::fileOriginSeconds (dir.getChildFile ("no-existe.wav")), "archivo sin TC: nada");
        const auto f = tc::nearestFrame (*origen + clip->getPosition().getOffset().inSeconds(), SessionTc::rate (e));
        clip->setStart (te::TimePosition::fromSeconds (SessionTc::timelineOf (e, f)), false, true);
        ver (SessionTc::format (e, inicioDe (clip.get())) == "10:00:02:00", "clip en su TC de origen: 10:00:02:00");

        // --- Otra frecuencia: el clip no se mueve en el tiempo
        r = SessionTc::change (e, *tc::findRate ("2997df"), *tc::parse ("00:00:00;00", *tc::findRate ("2997df")), false);
        ver (r.wasOk() && cerca (inicioDe (clip.get()), 2.0), "cambio a 29,97 DF sin mover el clip");
        ver (SessionTc::format (e, 0.0) == "00:00:00;00", "29,97 DF se muestra con ';'");

        // --- Marcadores
        auto m2 = Markers::add (e, 20.0, "Logo");
        auto m1 = Markers::add (e, 5.0);
        ver (m1 != nullptr && m2 != nullptr && Markers::getAll (e).size() == 2, "dos marcadores creados");
        ver (Markers::getAll (e)[0] == m1 && m1->getName().startsWith ("Marcador"), "ordenados por tiempo, con nombre automatico");
        ver (Markers::next (e, 5.0) == m2 && Markers::previous (e, 20.0) == m1 && Markers::next (e, 20.0) == nullptr,
             "siguiente y anterior");
        Markers::move (*m2, *SessionTc::parse (e, "00:00:30;00", err));
        ver (SessionTc::format (e, Markers::timeOf (*m2)) == "00:00:30;00", "marcador movido a un TC");
        auto& tempo = *e.tempoSequence.getTempo (0);
        tempo.setBpm (90.0);
        ver (SessionTc::format (e, Markers::timeOf (*m2)) == "00:00:30;00", "el marcador no se mueve si cambia el tempo");
        ver (cerca (inicioDe (clip.get()), 2.0) && clip->getSyncType() == te::Clip::syncAbsolute, "el clip de audio tampoco (anclado al tiempo)");
        Markers::rename (*m1, "  Entra locucion ");
        ver (m1->getName() == "Entra locucion", "renombrar");

        // --- Guardar y volver a abrir
        SessionTc::setDisplay (e, SessionTc::Display::bars);
        ver (te::EditFileOperations (e).save (true, true, false), "sesion guardada");
    }

    {
        auto edit = te::loadEditFromFile (engine, sesion);
        ver (edit != nullptr, "sesion abierta de nuevo");
        if (edit != nullptr)
        {
            ver (std::string (SessionTc::rate (*edit).id) == "2997df" && SessionTc::startText (*edit) == "00:00:00;00",
                 "fps e inicio se guardan en la sesion");
            ver (SessionTc::display (*edit) == SessionTc::Display::bars, "formato del contador se guarda");
            auto c = te::getAudioTracks (*edit).getFirst()->getClips().getFirst();
            ver (c != nullptr && cerca (inicioDe (c), 2.0), "el clip sigue en su sitio");
            auto ms = Markers::getAll (*edit);
            ver (ms.size() == 2 && ms[0]->getName() == "Entra locucion" && ms[1]->getName() == "Logo"
                 && SessionTc::format (*edit, Markers::timeOf (*ms[1])) == "00:00:30;00", "los marcadores se guardan");
        }
    }

    // --- Mezcla para post (S2b): FX, grupos, envios y salidas
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Mezcla.txstudio"));
        auto& e = *edit;
        auto seno = escribirSeno (dir.getChildFile ("seno.wav"));

        auto voz = TrackHelpers::addAudioTrack (e, true, "Voz");
        voz->insertWaveClip ("seno", seno, { { {}, te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto reverb = Routing::addFxTrack (e, "Reverb");
        auto delay = Routing::addFxTrack (e);
        auto dialogo = Routing::addGroupTrack (e, "DIA");
        auto stems = Routing::addGroupTrack (e);

        ver (Routing::kind (*voz) == Routing::Kind::audio && Routing::isFx (*reverb) && Routing::isGroup (*dialogo),
             "tipos de pista: audio, FX y grupo");
        ver (Routing::fxBus (*reverb) == 0 && Routing::fxBus (*delay) == 1 && Routing::findFxTrack (e, 1) == delay,
             "cada pista FX tiene su propio bus aux");
        ver (delay->getName() == "FX 2" && stems->getName() == "Grupo 2", "nombres automaticos");
        ver (TrackHelpers::getAssignedInput (*reverb) == nullptr && TrackHelpers::getAssignedInput (*dialogo) == nullptr,
             "FX y grupos sin entrada fisica");

        // Envios
        auto envio = Routing::addSend (*voz, *reverb);
        ver (envio != nullptr && Routing::getSends (*voz).size() == 1 && Routing::sendDestination (*envio) == reverb,
             "envio de la voz a la reverb");
        ver (! Routing::isPreFader (*envio), "el envio nace post-fader");
        ver (Routing::addSend (*reverb, *reverb) == nullptr, "una FX no se envia a si misma");
        ver (TrackHelpers::getInserts (voz->pluginList).isEmpty() && TrackHelpers::getInserts (reverb->pluginList).isEmpty(),
             "envios y retornos no ocupan inserts");
        TrackHelpers::insertPluginAt (voz->pluginList, e.getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {}), 0, false);
        Routing::setPreFader (*envio, true);
        auto lista = voz->pluginList.getPlugins();
        ver (Routing::isPreFader (*envio) && lista.indexOf (TrackHelpers::getInserts (voz->pluginList)[0]) < lista.indexOf (envio),
             "envio pre-fader, despues de los inserts");
        Routing::setPreFader (*envio, false);
        ver (! Routing::isPreFader (*envio), "y vuelta a post-fader");

        // Salidas
        ver (Routing::currentOutput (*voz).type == Routing::Output::Type::master, "las pistas salen al master por defecto");
        Routing::Output aDia { Routing::Output::Type::group, dialogo->itemID.toString(), {} };
        ver (Routing::setOutput (*voz, aDia) && Routing::currentOutput (*voz).type == Routing::Output::Type::group
             && Routing::currentOutput (*voz).label == "DIA", "voz al grupo DIA");
        Routing::Output aStems { Routing::Output::Type::group, stems->itemID.toString(), {} };
        ver (Routing::setOutput (*dialogo, aStems), "grupo DIA a otro grupo");
        ver (! Routing::setOutput (*stems, aDia) && Routing::currentOutput (*stems).type == Routing::Output::Type::master,
             "un grupo no puede salir a otro que ya le alimenta (bucle)");
        bool marcaBucle = false, ofreceseMisma = false;
        for (auto& o : Routing::outputsFor (*stems))
        {
            marcaBucle = marcaBucle || (o.id == dialogo->itemID.toString() && o.loop);
            ofreceseMisma = ofreceseMisma || o.id == stems->itemID.toString();
        }
        ver (marcaBucle && ! ofreceseMisma, "la lista de salidas marca los bucles y no se ofrece a si misma");
        Routing::setOutput (*dialogo, {});

        // La senal pasa de verdad (render como Exportar)
        auto render = dir.getChildFile ("render.wav");
        envio->setMute (true);   // primero solo el camino directo
        ver (picoDelRender (e, render) > 0.2f, "render: voz -> grupo DIA -> master suena");
        dialogo->setMute (true);
        ver (picoDelRender (e, render) < 0.001f, "render: grupo DIA silenciado -> silencio");
        dialogo->setMute (false);
        envio->setMute (false);
        voz->getVolumePlugin()->setVolumeDb (-100.0f);
        ver (picoDelRender (e, render) < 0.001f, "render: fader de la voz a -inf y envio post-fader -> silencio");
        Routing::setPreFader (*envio, true);
        ver (picoDelRender (e, render) > 0.2f, "render: envio pre-fader -> suena por la reverb");
        reverb->setMute (true);
        ver (picoDelRender (e, render) < 0.001f, "render: pista FX silenciada -> silencio");
        reverb->setMute (false);

        // Borrar pistas
        Routing::prepareForDeletion (*reverb);
        e.deleteTrack (reverb);
        ver (Routing::getSends (*voz).isEmpty(), "borrar la FX quita los envios que iban a ella");
        Routing::prepareForDeletion (*dialogo);
        e.deleteTrack (dialogo);
        ver (Routing::currentOutput (*voz).type == Routing::Output::Type::master, "borrar el grupo devuelve sus pistas al master");

        // Guardar y abrir
        auto otraFx = Routing::addFxTrack (e, "Sala");
        Routing::addSend (*voz, *otraFx);
        Routing::setOutput (*voz, aStems);
        ver (te::EditFileOperations (e).save (true, true, false), "sesion de mezcla guardada");
        auto otra = te::loadEditFromFile (engine, dir.getChildFile ("Mezcla.txstudio"));
        auto pista = [&] (const char* nombre) -> te::AudioTrack* { for (auto t : te::getAudioTracks (*otra)) if (t->getName() == nombre) return t; return nullptr; };
        auto v2 = pista ("Voz");
        auto sala = pista ("Sala");
        auto sends2 = v2 != nullptr ? Routing::getSends (*v2) : juce::Array<te::AuxSendPlugin*>();
        ver (v2 != nullptr && sala != nullptr && Routing::isFx (*sala) && Routing::isFx (*pista ("FX 2")) && Routing::isGroup (*pista ("Grupo 2"))
             && sends2.size() == 1 && Routing::sendDestination (*sends2[0]) == sala
             && Routing::currentOutput (*v2).label == "Grupo 2", "tipos, envios y salidas se guardan");
    }

    // --- Buses entre si (S2c): grupo -> grupo, FX -> grupo, envios desde FX y grupos, sin bucles
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Buses.txstudio"));
        auto& e = *edit;
        auto seno = escribirSeno (dir.getChildFile ("seno-buses.wav"));

        auto voz = TrackHelpers::addAudioTrack (e, true, "Voz");
        voz->insertWaveClip ("seno", seno, { { {}, te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto otra = TrackHelpers::addAudioTrack (e, false, "Otra");
        ver (! voz->getColour().isTransparent() && voz->getColour() != otra->getColour(),
             "las pistas nuevas tienen color propio y distinto de la vecina");

        auto a = Routing::addGroupTrack (e, "A");
        auto b = Routing::addGroupTrack (e, "B");
        auto fx1 = Routing::addFxTrack (e, "FX1");
        auto fx2 = Routing::addFxTrack (e, "FX2");
        auto aGrupo = [] (te::AudioTrack* g) { return Routing::Output { Routing::Output::Type::group, g->itemID.toString(), {} }; };

        ver (Routing::setOutput (*voz, aGrupo (a)) && Routing::setOutput (*a, aGrupo (b)), "voz -> A -> B");
        ver (! Routing::setOutput (*b, aGrupo (a)), "B -> A rechazado (bucle)");
        ver (Routing::createsLoop (*b, *a) && Routing::createsLoop (*b, *voz) && ! Routing::createsLoop (*voz, *b),
             "deteccion de bucles a varios pasos");
        ver (Routing::setOutput (*fx1, aGrupo (b)), "FX -> grupo");
        ver (Routing::addSend (*b, *fx1) == nullptr, "B no puede enviar a una FX que sale por B (bucle)");
        ver (Routing::addSend (*fx1, *fx2) != nullptr, "FX1 envia a FX2");
        ver (Routing::addSend (*fx2, *fx1) == nullptr && Routing::addSend (*fx2, *fx2) == nullptr,
             "FX2 no puede volver a FX1 ni a si misma");
        auto envioA = Routing::addSend (*a, *fx2);
        ver (envioA != nullptr, "un grupo envia a una FX");
        ver (! Routing::setSendDestination (*Routing::getSends (*fx1)[0], *fx1) && Routing::sendDestination (*Routing::getSends (*fx1)[0]) == fx2,
             "cambiar el destino a uno que forma bucle no cambia nada");

        auto render = dir.getChildFile ("render-buses.wav");
        auto& envioFx1 = *Routing::getSends (*fx1)[0];
        envioA->setMute (true);
        envioFx1.setMute (true);
        ver (picoDelRender (e, render) > 0.2f, "render: voz -> A -> B -> master suena");
        b->setMute (true);
        ver (picoDelRender (e, render) < 0.001f, "render: B silenciado -> silencio");
        b->setMute (false);
        b->getVolumePlugin()->setVolumeDb (-100.0f);
        ver (picoDelRender (e, render) < 0.001f, "render: fader de B a -inf -> silencio");

        // El grupo A envia (pre-fader) a FX2, que sale al master: suena aunque el fader de B este a -inf.
        // (Silenciar un grupo silencia tambien lo que entra en el, envios incluidos: asi lo hace Tracktion.)
        envioA->setMute (false);
        Routing::setPreFader (*envioA, true);
        ver (picoDelRender (e, render) > 0.2f, "render: envio desde un grupo suena");
        envioA->removeFromParent();

        // Voz (fader a -inf) -> envio pre a FX1 -> B
        voz->getVolumePlugin()->setVolumeDb (-100.0f);
        auto envioVoz = Routing::addSend (*voz, *fx1);
        Routing::setPreFader (*envioVoz, true);
        b->getVolumePlugin()->setVolumeDb (0.0f);
        ver (picoDelRender (e, render) > 0.2f, "render: FX -> grupo suena");
        b->setMute (true);
        ver (picoDelRender (e, render) < 0.001f, "render: FX -> grupo silenciado -> silencio");

        // FX1 -> FX2 -> master
        b->setMute (false);
        b->getVolumePlugin()->setVolumeDb (-100.0f);
        envioFx1.setMute (false);
        Routing::setPreFader (envioFx1, true);
        ver (picoDelRender (e, render) > 0.2f, "render: envio de FX a FX suena");
    }

    // --- Controladoras (S8): HUI propio y Mackie Control de Tracktion, recibiendo MIDI como desde la superficie
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Controladora.txstudio"));
        auto& e = *edit;
        te::SelectionManager sm (engine);
        ui.enFoco = &e;
        ui.seleccion = &sm;

        while (te::getAudioTracks (e).size() < 16)
            TrackHelpers::addAudioTrack (e, false, "Pista " + juce::String (te::getAudioTracks (e).size() + 1));

        auto pistas = te::getAudioTracks (e);
        pistas[0]->setName ("Locucion");

        Controllers::openOnlyChosenPorts();
        Controllers::initialise (engine);
        ver (te::txsMidiPortWanted && ! te::txsMidiPortWanted (engine, "Un puerto de otro programa"), "los puertos MIDI que no son de la controladora no se abren");
        {
            const auto antes = Controllers::load (engine);
            Controllers::Settings s;
            s.protocol = Controllers::Protocol::mcu;
            s.input = "Superficie";
            Controllers::save (engine, s);
            ver (te::txsMidiPortWanted (engine, "Superficie") && ! te::txsMidiPortWanted (engine, "Otra"), "el puerto elegido para la controladora si se abre");
            Controllers::save (engine, antes);
        }
        auto& ecm = engine.getExternalControllerManager();
        ecm.setCurrentEdit (&e, &sm);
        ver (ecm.getNumChannelTracks() == 16, "la controladora ve las 16 pistas");

        auto huiCtl = Controllers::find (engine, HuiSurface::name);
        auto hui = huiCtl != nullptr ? huiCtl->getControlSurfaceIfType<HuiSurface>() : nullptr;
        ver (hui != nullptr, "superficie HUI registrada en Tracktion");

        // Sin puerto MIDI real la controladora no esta activa: se le da la sesion a mano (en la app la recibe al activarse)
        for (auto c : ecm.getControllers())
        {
            c->currentEditChanged (&e);
            c->currentSelectionManagerChanged (&sm);
        }

        if (hui != nullptr)
        {
            std::vector<juce::MidiMessage> enviados;
            hui->onSend = [&] (const juce::MidiMessage& m) { enviados.push_back (m); };
            auto cc = [&] (int a, int b) { hui->acceptMidiMessage (0, juce::MidiMessage (0xb0, a, b)); };
            auto boton = [&] (int zona, int puerto) { cc (0x0f, zona); cc (0x2f, 0x40 | puerto); cc (0x0f, zona); cc (0x2f, puerto); };
            auto enviado = [&] (std::initializer_list<int> bytes)
            {
                for (auto& m : enviados)
                    if (m.getRawDataSize() == (int) bytes.size() && std::equal (bytes.begin(), bytes.end(), m.getRawData()))
                        return true;
                return false;
            };

            // Faders: 14 bits (alto y bajo)
            cc (0x00, 0x40); cc (0x20, 0x00);
            ver (std::abs (pistas[0]->getVolumePlugin()->getSliderPos() - 0x2000 / 16383.0f) < 0.002f, "HUI: fader 1 mueve el volumen de la pista 1");
            cc (0x07, 0x7f); cc (0x27, 0x7f);
            ver (pistas[7]->getVolumePlugin()->getSliderPos() > 0.99f, "HUI: fader 8 al maximo");

            boton (0, HuiSurface::portMute);
            ver (pistas[0]->isMuted (false), "HUI: mute del canal 1");
            boton (0, HuiSurface::portMute);
            ver (! pistas[0]->isMuted (false), "HUI: y quitarlo");
            boton (1, HuiSurface::portSolo);
            ver (pistas[1]->isSolo (false), "HUI: solo del canal 2");
            pistas[1]->setSolo (false);
            boton (2, HuiSurface::portSelect);
            ver (sm.isSelected (pistas[2]), "HUI: select del canal 3");

            cc (0x43, 0x45);   // V-Pot 4: +5
            ver (pistas[3]->getVolumePlugin()->getPan() > 0.05f, "HUI: V-Pot mueve el panoramico");
            boton (3, HuiSurface::portVSel);
            ver (std::abs (pistas[3]->getVolumePlugin()->getPan()) < 0.001f, "HUI: pulsar el V-Pot centra el panoramico");

            boton (HuiSurface::zoneChannelNav, 3);   // banco a la derecha: canales 9-16
            boton (0, HuiSurface::portMute);
            ver (pistas[8]->isMuted (false) && ! pistas[0]->isMuted (false), "HUI: banco siguiente, el canal 1 es la pista 9");
            pistas[8]->setMute (false);
            boton (HuiSurface::zoneChannelNav, 0);   // un canal a la izquierda
            boton (0, HuiSurface::portMute);
            ver (pistas[7]->isMuted (false), "HUI: canal a canal");
            pistas[7]->setMute (false);
            boton (HuiSurface::zoneChannelNav, 1);   // banco a la izquierda (vuelve al principio)

            auto& tc = e.getTransport();
            const bool cicloAntes = tc.looping;
            boton (HuiSurface::zoneTransport2, 3);
            ver (tc.looping != cicloAntes, "HUI: LOOP alterna el ciclo");
            tc.looping = false;
            tc.setPosition (te::TimePosition::fromSeconds (5.0));
            boton (HuiSurface::zoneTransport, 3);
            ver (tc.getPosition().inSeconds() < 0.001, "HUI: STOP parado vuelve al inicio");

            // Lo que se envia a la superficie
            enviados.clear();
            hui->initialiseDevice (true);
            ver (enviado ({ 0x90, 0x00, 0x00 }), "HUI: envia el ping");
            hui->moveFader (2, 1.0f);
            ver (enviado ({ 0xb0, 0x02, 0x7f }) && enviado ({ 0xb0, 0x22, 0x7f }), "HUI: mueve el fader motorizado");
            hui->updateSoloAndMute (3, te::Track::muteLit, true);
            ver (enviado ({ 0xb0, 0x0c, 0x03 }) && enviado ({ 0xb0, 0x2c, 0x42 }), "HUI: enciende la luz de mute");
            hui->faderBankChanged (0, { "Locucion" });
            bool nombre = false;
            for (auto& m : enviados)
                if (m.isSysEx() && m.getSysExDataSize() == 11 && juce::String ((const char*) m.getSysExData() + 7, 4) == "Locu")
                    nombre = true;
            ver (nombre, "HUI: nombre de 4 letras en la pantalla del canal");
            hui->initialiseDevice (false);
            hui->onSend = nullptr;
        }

        // Mackie Control (el de Tracktion): pitch bend = fader, nota 0x10 = mute
        if (auto mcuCtl = Controllers::find (engine, Controllers::mcuName()))
        {
            auto& mcu = mcuCtl->getControlSurface();
            mcu.acceptMidiMessage (0, juce::MidiMessage::pitchWheel (2, 0x3fff));
            ver (pistas[1]->getVolumePlugin()->getSliderPos() > 0.99f, "MCU: fader 2 mueve el volumen de la pista 2");
            mcu.acceptMidiMessage (0, juce::MidiMessage::noteOn (1, 0x12, (juce::uint8) 0x7f));
            mcu.acceptMidiMessage (0, juce::MidiMessage::noteOn (1, 0x12, (juce::uint8) 0x00));
            ver (pistas[2]->isMuted (false), "MCU: mute del canal 3");

            // Escala de fabrica: Mackie Control estandar (0 dB al 75 %, tope +10, que en Studio se queda en +6)
            ver (dynamic_cast<StudioMackie*> (&mcu) != nullptr, "MCU: es el Mackie de Studio");
            const float q0 = 0.75f;
            ver (std::abs (StudioMackie::toSurface (te::decibelsToVolumeFaderPosition (0.0f)) - q0) < 0.001f
                 && StudioMackie::toSurface (0.0f) == 0.0f && std::abs (StudioMackie::toSurface (1.0f) - 0.9f) < 0.001f
                 && StudioMackie::toStudio (1.0f) > 0.999f,
                 "MCU: escala de fabrica, 0 dB, -inf y +6");
            ver (StudioMackie::isValidCurve (StudioMackie::factoryCurve())
                 && std::abs (te::volumeFaderPositionToDB (StudioMackie::toStudio (0.5f)) + 10.0f) < 0.05f
                 && std::abs (te::volumeFaderPositionToDB (StudioMackie::toStudio (0.25f)) + 30.0f) < 0.05f,
                 "MCU: escala de fabrica, marcas de -10 y -30");
            ver (std::abs (StudioMackie::toStudio (StudioMackie::toSurface (0.3f)) - 0.3f) < 0.0001f, "MCU: escala reversible");
            mcu.acceptMidiMessage (0, juce::MidiMessage::pitchWheel (2, juce::roundToInt (q0 * 16383.0f)));
            ver (std::abs (pistas[1]->getVolumePlugin()->getVolumeDb()) < 0.05f, "MCU: fader en el 0 dB de la superficie = 0 dB");
            ver (StudioMackie::panText (0.0f) == "<C>" && StudioMackie::panText (-0.5f) == "L50" && StudioMackie::panText (0.25f) == "R25",
                 "MCU: texto de panoramico");
            // Escala calibrada por puntos (asistente): interpolacion en los dos sentidos
            {
                using P = StudioMackie::CurvePoint;
                std::vector<P> c { { 12, 0.98f }, { 6, 0.92f }, { 0, 0.84f }, { -5, 0.77f }, { -10, 0.70f }, { -20, 0.56f },
                                   { -30, 0.42f }, { -40, 0.30f }, { -60, 0.14f }, { StudioMackie::bottomDb, 0.0f } };
                Controllers::setFaderCurve (engine, c);
                auto pos = [] (float db) { return te::decibelsToVolumeFaderPosition (db); };
                ver (Controllers::hasFaderCurve() && std::abs (StudioMackie::toSurface (pos (-20.0f)) - 0.56f) < 0.002f
                     && std::abs (StudioMackie::toSurface (pos (0.0f)) - 0.84f) < 0.002f,
                     "MCU: escala calibrada, Studio a la superficie en las marcas");
                ver (std::abs (te::volumeFaderPositionToDB (StudioMackie::toStudio (0.63f)) - (-15.0f)) < 0.05f,
                     "MCU: escala calibrada, entre marcas (-15 dB)");
                ver (StudioMackie::toStudio (0.0f) == 0.0f && StudioMackie::toSurface (0.0f) == 0.0f
                     && std::abs (te::volumeFaderPositionToDB (StudioMackie::toStudio (0.98f)) - 6.0f) < 0.01f,
                     "MCU: escala calibrada, extremos (abajo y +12 limitado a +6)");
                ver (std::abs (StudioMackie::toStudio (StudioMackie::toSurface (pos (-33.0f))) - pos (-33.0f)) < 0.0005f,
                     "MCU: escala calibrada reversible");
                ver (StudioMackie::curveFromString (StudioMackie::curveToString (c)).size() == c.size(), "MCU: escala guardada y leida");
                std::vector<P> mala { { 0, 0.8f }, { -10, 0.9f } };
                ver (! StudioMackie::isValidCurve (mala), "MCU: escala no creciente rechazada");
                mcu.acceptMidiMessage (0, juce::MidiMessage::pitchWheel (2, juce::roundToInt (0.56f * 16383.0f)));
                ver (std::abs (pistas[1]->getVolumePlugin()->getVolumeDb() + 20.0f) < 0.1f, "MCU: fader en la marca -20 = -20 dB");
                StudioMackie::setCalibrating (true);
                const float antes = pistas[0]->getVolumePlugin()->getSliderPos();
                mcu.acceptMidiMessage (0, juce::MidiMessage::pitchWheel (1, 9000));
                ver (pistas[0]->getVolumePlugin()->getSliderPos() == antes && std::abs (StudioMackie::getLastRawFader1() - 9000 / 16383.0f) < 0.0001f,
                     "MCU: calibrando, el fader 1 se lee sin mover la pista");
                StudioMackie::setCalibrating (false);
                Controllers::setFaderCurve (engine, {});
                ver (! Controllers::hasFaderCurve(), "MCU: escala de fabrica");
            }

            // Completar las marcas saltadas
            {
                const auto b = StudioMackie::bottomDb;
                auto c = StudioMackie::completeCurve ({ { 0, 0.7f }, { -10, 0.5f } }, 0.9f);
                ver (c.size() == 4 && c.front().db == b && c.front().q == 0.0f && std::abs (c.back().db - 10.0f) < 0.01f && c.back().q == 0.9f,
                     "calibrar: sin +12/+6, el tope es el maximo real con su nivel");
                c = StudioMackie::completeCurve ({ { 0, 0.7f }, { -10, 0.6f } }, 1.0f);
                ver (c.back().db == 12.0f && std::abs (c.back().q - 0.82f) < 0.001f, "calibrar: el tope nunca pasa de +12");
                ver (StudioMackie::completeCurve ({ { 0, 0.7f } }, 0.9f).empty() && StudioMackie::completeCurve ({}, 0.9f).empty(),
                     "calibrar: con una sola marca no hay escala");

                using R = FaderCalibrator::Result;
                FaderCalibrator k;
                ver (k.capture (-1.0f) == R::noPosition && k.skip() == R::noPosition && k.isTopStep(), "calibrar: el paso del maximo no se salta");
                k.capture (0.9f);
                while (! k.isLastStep()) k.skip();
                ver (k.skip() == R::tooFew && k.capture (0.0f) == R::tooFew, "calibrar: saltarlo todo no vale");
                k.back();
                ver (! k.isLastStep() && k.capture (0.4f) == R::ok, "calibrar: atras y capturar");
            }

            // Asistente completo con una superficie emulada: otra escala y un fader que no llega a +12
            if (auto* sm8 = dynamic_cast<StudioMackie*> (&mcu))
            {
                const auto b = StudioMackie::bottomDb;
                MackieEmulator emu (*sm8, { { 12, 1.0f }, { 6, 0.90f }, { 0, 0.79f }, { -5, 0.70f }, { -10, 0.60f }, { -20, 0.44f },
                                            { -30, 0.31f }, { -40, 0.21f }, { -60, 0.08f }, { b, 0.0f } }, 0.95f);   // tope real: +9
                const std::vector<float> impresas { 12, 6, 0, -5, -10, -20, -30, -40, -60 };
                auto nivel = [&] (int pista) { return pistas[pista]->getVolumePlugin()->getVolumeDb(); };

                StudioMackie::setCalibrating (true);
                FaderCalibrator k;
                emu.moveFader (0, 1.0f);
                auto r = k.capture (StudioMackie::getLastRawFader1());

                while (r == FaderCalibrator::Result::ok)
                {
                    const float m = k.currentMark();
                    const bool laTiene = std::find (impresas.begin(), impresas.end(), m) != impresas.end();

                    if (m == b)             { emu.moveFader (0, 0.0f); r = k.capture (StudioMackie::getLastRawFader1()); }
                    else if (! laTiene || emu.heightOf (m) > 0.95f)   r = k.skip();
                    else                    { emu.moveFaderToMark (0, m); r = k.capture (StudioMackie::getLastRawFader1()); }
                }

                StudioMackie::setCalibrating (false);
                ver (r == FaderCalibrator::Result::finished, "emulador: asistente terminado saltando +12, +10 y +5");
                const auto curva = k.curve();
                ver (curva.size() == 10 && std::abs (curva.back().db - 9.0f) < 0.5f && std::abs (curva.back().q - 0.95f) < 0.001f,
                     "emulador: tope calculado con el maximo real del fader (sobre +9)");
                Controllers::setFaderCurve (engine, curva);

                bool lee = true, mueve = true;

                for (float db : { 6.0f, 3.0f, 0.0f, -2.5f, -5.0f, -7.0f, -10.0f, -15.0f, -20.0f, -25.0f, -30.0f, -35.0f, -40.0f, -50.0f, -60.0f })
                {
                    emu.moveFaderToMark (1, db);
                    lee = lee && std::abs (nivel (1) - db) < 0.15f;
                    pistas[2]->getVolumePlugin()->setVolumeDb (db);
                    mcu.moveFader (2, pistas[2]->getVolumePlugin()->getSliderPos());
                    mueve = mueve && std::abs (emu.faderDb (2) - db) < 0.15f;
                }

                ver (lee, "emulador: el fader en cada marca (y entre marcas) da ese nivel en Studio");
                ver (mueve, "emulador: el motor va a la altura que marca ese nivel en la superficie");
                emu.moveFader (1, 1.0f);
                ver (std::abs (nivel (1) - 6.0f) < 0.05f && std::abs (emu.faderPos (1) - 0.95f) < 0.001f, "emulador: arriba del todo, +6 de Studio, sin tironear del motor");
                emu.moveFader (1, 0.0f);
                ver (pistas[1]->getVolumePlugin()->getSliderPos() == 0.0f, "emulador: abajo del todo, -inf");
                emu.moveFaderToMark (8, -10.0f);
                ver (std::abs (e.getMasterVolumePlugin()->getVolumeDb() + 10.0f) < 0.15f, "emulador: el fader master usa la misma escala");
                e.getMasterVolumePlugin()->setVolumeDb (0.0f);

                // Escala de fabrica con una Mackie estandar, y el resto de la superficie
                Controllers::setFaderCurve (engine, {});
                emu.moveFader (3, 0.5f);
                ver (std::abs (nivel (3) + 10.0f) < 0.1f, "emulador: escala de fabrica, 50 % = -10 dB");
                pistas[2]->setMute (false);
                emu.press (0x12);
                mcuCtl->updateDeviceState();
                mcu.faderBankChanged (0, { "Locucion", "Dos", "Tres", "Cuatro", "Cinco", "Seis", "Siete", "Ocho" });
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);   // la pantalla se envia de forma asincrona
                ver (pistas[2]->isMuted (false) && emu.light (0x12) && ! emu.light (0x11), "emulador: luz de mute del canal 3");
                ver (emu.text (0, 0).startsWith ("Locuc") && emu.text (1, 0) == "<C>", "emulador: nombre y panoramico en la pantalla");
                emu.press (0x12);
            }
        }
        else
        {
            ver (false, "MCU disponible");
        }

        // Ajustes: se guardan y el extensor XT se crea y se quita
        Controllers::Settings s;
        s.protocol = Controllers::Protocol::mcu;
        s.input = "Puerto 1";
        s.extInput = "Puerto 2";
        Controllers::apply (engine, s);
        auto leido = Controllers::load (engine);
        ver (leido.protocol == Controllers::Protocol::mcu && leido.input == "Puerto 1" && leido.extInput == "Puerto 2",
             "ajustes de controladora guardados");
        ver (Controllers::find (engine, Controllers::xtName()) != nullptr, "extensor XT creado (canales 9-16)");
        Controllers::apply (engine, {});
        ver (Controllers::find (engine, Controllers::xtName()) == nullptr && Controllers::load (engine).protocol == Controllers::Protocol::none,
             "sin controladora: extensor quitado");

        ecm.setCurrentEdit (nullptr, nullptr);
        ui.enFoco = nullptr;
        ui.seleccion = nullptr;
    }

    // --- Normalizar: medidas de un seno de 1 kHz a -6 dBFS (estereo, 3 s)
    {
        auto f = dir.getChildFile ("seno-norm.wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 2, 24, {}, 0));
            juce::AudioBuffer<float> b (2, 3 * 48000);
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / 48000.0));
            b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        auto m = Normalize::measure (*r, 0, r->lengthInSamples);
        ver (m && std::abs (m->peakDb + 6.02f) < 0.05f, "normalizar: pico del seno -6,0 dBFS");
        ver (m && std::abs (m->rmsDb + 9.03f) < 0.05f, "normalizar: RMS del seno -9,0 dBFS");
        ver (m && m->lufs > -7.5f && m->lufs < -5.5f, "normalizar: sonoridad integrada del seno (unos -6,7 LUFS)");
        {
            // El mismo seno en un archivo mono: por defecto, el archivo (un canal, 3 dB menos), como Nuendo; en la mezcla, lo mismo que en estereo
            const auto fm1 = dir.getChildFile ("seno-mono.wav");
            juce::AudioBuffer<float> b (1, (int) r->lengthInSamples), dos (2, (int) r->lengthInSamples);
            r->read (&dos, 0, dos.getNumSamples(), 0, true, true);
            b.copyFrom (0, 0, dos, 0, 0, b.getNumSamples());
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w1 (wav.createWriterFor (fm1.createOutputStream().release(), 48000.0, 1, 24, {}, 0));
                w1->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            std::unique_ptr<juce::AudioFormatReader> r1 (fm.createReaderFor (fm1));
            auto uno = Normalize::measure (*r1, 0, r1->lengthInSamples), dosLados = Normalize::measure (*r1, 0, r1->lengthInSamples, true);
            ver (uno && m && std::abs (uno->lufs - m->lufs + 3.01f) < 0.05f && std::abs (uno->rmsDb - m->rmsDb) < 0.05f, "normalizar: un mono mide por defecto como el archivo, igual que Nuendo", uno ? juce::String (uno->lufs, 2) : "");
            ver (dosLados && m && std::abs (dosLados->lufs - m->lufs) < 0.05f, "normalizar: con la opcion, un mono mide como suena en la mezcla");
        }
        Normalize::Settings s { Normalize::Mode::peak, -1.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) - 5.02f) < 0.05f, "pico a -1 dBFS: +5,0 dB");
        s = { Normalize::Mode::rms, -20.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) + 10.97f) < 0.05f, "RMS a -20 dBFS: -11,0 dB");
        s = { Normalize::Mode::lufs, -23.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) - (-23.0f - m->lufs)) < 0.001f, "LUFS a -23: objetivo menos la medida");
        std::unique_ptr<juce::AudioFormatReader> r2 (fm.createReaderFor (f));
        auto corto = Normalize::measure (*r2, 0, 4800);   // 0,1 s: demasiado corto para la integrada
        ver (corto && ! Normalize::gainFor (*corto, s) && Normalize::gainFor (*corto, { Normalize::Mode::peak, -1.0f }),
             "clip de 0,1 s: sin LUFS (no se toca) pero si pico");
        juce::PropertiesFile::Options o;
        o.applicationName = "txstudio-pruebas-normalizar";
        o.folderName = dir.getFullPathName();
        juce::PropertiesFile p (dir.getChildFile ("ajustes.xml"), o);
        Normalize::save (p, { Normalize::Mode::lufs, -24.0f });
        auto l = Normalize::load (p);
        ver (l.mode == Normalize::Mode::lufs && std::abs (l.target + 24.0f) < 0.001f, "se recuerda el ultimo ajuste");
    }

    dir.deleteRecursively();
    return fallos;
}

// Sin argumentos se ejecutan todas; "base", "edicion", "grabacion", "automatizacion" o "mezcla", solo esas (se pueden lanzar a la vez)
int oirCarpeta (const juce::File&);                       // AafTests.cpp (0.47)
void pruebasReparto();
int pruebasAzar (int semilla, bool paso);                            // AzarTests.cpp (0.67.2)
int pruebasExacto();
int pruebasSincro();                                      // SincroTests.cpp (0.67.2)
int pruebasSesionNueva();                                 // SesionNuevaTests.cpp (0.65)
int pruebasSilencio();                                    // EdicionMasTests.cpp (0.64)
int pruebasSincronizar (const juce::String&);                                 // SincronizarTests.cpp (0.68)
int pruebasRanuras();                                     // RanurasTests.cpp (0.63)
int pruebasGuion();                                       // GuionTests.cpp (0.62)

int pruebasTrabajos (const juce::File& voces, const juce::File& salida, int primero, int cuantos);     // TrabajosTests.cpp

int main (int argc, char** argv)
{
    txs::QuietErrors::apply (true);          // ninguna prueba se queda esperando un clic
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::SystemStats::setApplicationCrashHandler ([] (void* ep)
    {
        std::printf ("FALLO  cierre inesperado en el hilo %s\n", juce::MessageManager::existsAndIsCurrentThread() ? "principal" : "secundario");
        imprimirPila (ep);
        std::fflush (stdout);
        std::_Exit (3);
    });
    juce::ScopedJuceInitialiser_GUI juce;
    const juce::String que (argc > 1 ? argv[1] : "");

    if (que == "demo" && argc > 2)
    {
        crearDemo (juce::File (juce::String::fromUTF8 (argv[2])));
        return 0;
    }

    if (que == "oir" && argc > 2)
        return oirCarpeta (juce::File (juce::String::fromUTF8 (argv[2])));

    if (que == "trabajos" && argc > 3)
        return pruebasTrabajos (juce::File (juce::String::fromUTF8 (argv[2])), juce::File (juce::String::fromUTF8 (argv[3])), argc > 5 ? juce::String (argv[5]).getIntValue() : 0, argc > 4 ? juce::String (argv[4]).getIntValue() : 36);

    const Vigilante vigilante (que.isEmpty() ? 1800 : 300);

    if (que == "vigilante")
        return pruebasVigilante (argc > 2) ? 1 : 0;

    if (que.isEmpty() || que == "base")
        pruebasBase();

    if (que.isEmpty() || que == "sesionnueva")
        pruebasSesionNueva();

    if (que.isEmpty() || que == "silencio")
        pruebasSilencio();

    if (que.isEmpty() || que == "sincronizar")
        pruebasSincronizar (argc > 2 ? argv[2] : "");

    if (que.isEmpty() || que == "ranuras")
        pruebasRanuras();

    if (que.isEmpty() || que == "guion")
        pruebasGuion();

    if (que.isEmpty() || que == "reparto")
        pruebasReparto();

    if (que.isEmpty() || que == "exportar")
        pruebasExportar();

    if (que.isEmpty() || que == "musica")
        pruebasMusica (argc > 2 ? juce::String (argv[2]).getIntValue() : 48);

    if (que.isEmpty() || que == "cola")
        pruebasCola();

    if (que.isEmpty() || que == "autoguardado")
        pruebasAutoguardado();

    if (que.isEmpty() || que == "azar")
        pruebasAzar (argc > 2 ? juce::String (argv[2]).getIntValue() : 1, argc > 3);

    if (que.isEmpty() || que == "exacto")
        pruebasExacto();

    if (que.isEmpty() || que == "sincro")
        pruebasSincro();

    if (que.isEmpty() || que == "tomas")
        pruebasTomasSeguras (argc > 2 ? juce::String (argv[2]).getIntValue() : 60);

    if (que.isEmpty() || que == "plantillas")
        pruebasPlantillas();

    if (que.isEmpty() || que == "video")
        pruebasVideo();

    // aaf [archivo.aaf [carpeta del audio]]; con la carpeta test de LibAAF, todos sus ejemplos
    if (que == "aaf" && argc > 2 && juce::String::fromUTF8 (argv[2]).endsWithIgnoreCase (".aaf"))
        return probarAaf (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[2])),
                          argc > 3 ? juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[3])) : juce::File());

    if (que.isEmpty() || que == "aaf")
        pruebasAaf (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (que.isEmpty() || que == "talkback")
        pruebasTalkback();

    if (que.isEmpty() || que == "formato")
        pruebasFormato();

    if (que.isEmpty() || que == "mezcla")
        pruebasMezcla();

    if (que.isEmpty() || que == "edicion" || que == "grabacion")
        pruebasEdicion (que != "grabacion", que != "edicion");

    if (que.isEmpty() || que == "automatizacion")
        pruebasAutomatizacion();

    if (que.isEmpty() || que == "repara")
        pruebasRepara();

    if (que.isEmpty() || que == "voz")
        pruebasVoz (argc > 2 ? juce::String::fromUTF8 (argv[2]) : juce::String());

    if (que.isEmpty() || que == "basicos")
        pruebasBasicos();

    if (que.isEmpty() || que == "tarjetas")
    {
        fallos += pruebasTarjetas();
        fallos += pruebasTarjetaAgregada();
    }

    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos ? 1 : 0;
}
