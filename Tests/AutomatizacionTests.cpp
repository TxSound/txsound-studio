// Pruebas de S2d: curvas, modos de escritura (con la tarjeta simulada, reproduciendo de verdad), mute automatizado,
// envios, ciclo, deshacer, clips que se llevan su automatizacion y lo que suena al exportar.
#include "Tarjeta.h"
#include "MackieEmulator.h"
#include "engine/Automation.h"
#include "engine/ClipGain.h"
#include "engine/Controllers.h"
#include "engine/HuiSurface.h"
#include "engine/Routing.h"
#include "engine/Solo.h"
#include "engine/TrackHelpers.h"

using namespace txs;
using A = Automation;
using M = Automation::Mode;

namespace
{
bool casi (double a, double b, double e)            { return std::abs (a - b) <= e; }
float pos (double db)                               { return te::decibelsToVolumeFaderPosition ((float) db); }
void vivir (int ms)                                 { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Valor de la curva en t, justo despues si en t hay un salto. */
float en (te::AutomatableParameter& p, double t)    { return p.getCurve().getValueAt (seg (t)); }

juce::String puntos (te::AutomatableParameter& p)
{
    juce::String s;
    for (int i = 0; i < juce::jmin (12, p.getCurve().getNumPoints()); ++i)
        s << juce::String (p.getCurve().getPointTime (i).inSeconds(), 2) << "=" << juce::String (p.getCurve().getPointValue (i), 3) << " ";
    return s;
}

void pruebasCurvas (te::Edit& e, te::AudioTrack& t)
{
    // Una rampa con ruido pequeno queda en pocos puntos y no se aparta
    std::vector<A::Point> v;
    for (int i = 0; i <= 1000; ++i) v.push_back ({ i * 0.01, (float) (i < 500 ? i * 0.001 : 1.0 - i * 0.001) + (i % 2 ? 0.0004f : 0.0f) });
    const auto s = A::simplify (v, 0.002f);
    float peor = 0.0f;
    for (auto& q : v)
        for (size_t i = 0; i + 1 < s.size(); ++i)
            if (q.time >= s[i].time && q.time <= s[i + 1].time)
                peor = juce::jmax (peor, std::abs (q.value - (s[i].value + (s[i + 1].value - s[i].value) * (float) ((q.time - s[i].time) / (s[i + 1].time - s[i].time)))));
    ver (s.size() <= 8 && peor <= 0.0021f, "simplificar: 1001 puntos quedan en pocos, sin apartarse", juce::String ((int) s.size()) + " " + juce::String (peor, 4));

    auto& p = *t.getVolumePlugin()->volParam;
    auto& c = p.getCurve();

    A::replaceRegion (p, 2.0, 4.0, { { 2.0, 0.3f }, { 4.0, 0.5f } }, 0.2, 0.8f);
    ver (casi (en (p, 1.0), 0.8, 1e-5) && casi (en (p, 1.999), 0.8, 1e-3) && casi (en (p, 3.0), 0.4, 1e-3) && casi (en (p, 4.2), 0.8, 1e-5) && casi (en (p, 9.0), 0.8, 1e-5),
         "curva vacia: fuera de lo escrito queda el valor que habia", puntos (p));

    A::replaceRegion (p, 2.5, 3.0, { { 2.5, 0.9f }, { 3.0, 0.9f } }, 0.2, 0.0f);
    ver (casi (en (p, 2.4), 0.34, 1e-3) && casi (en (p, 2.75), 0.9, 1e-5) && casi (en (p, 3.2), 0.42, 1e-3) && casi (en (p, 3.7), 0.47, 1e-3),
         "escribir en medio: el resto de la curva no cambia", puntos (p));

    A::deleteRegion (p, 2.45, 3.3);
    ver (casi (en (p, 2.4), 0.34, 1e-3) && casi (en (p, 2.875), 0.3875, 1e-3) && casi (en (p, 3.7), 0.47, 1e-3), "borrar un tramo: recta entre los bordes", puntos (p));

    A::clear (e, &t);
    ver (c.getNumPoints() == 0 && ! A::hasAny (e, &t), "borrar toda la automatizacion de la pista");
}
} // namespace

int pruebasAutomatizacion()
{
    te::Engine engine ("TxSound Studio Pruebas Automatizacion", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<AutoMutePlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-automatizacion") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    {
        Tarjeta tarjeta (engine);
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Auto.txstudio"));
        auto& e = *edit;
        e.playInStopEnabled = true;
        for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
        auto t = TrackHelpers::addAudioTrack (e, false, "Voz");
        auto fx = Routing::addFxTrack (e, "Reverb");
        auto envio = Routing::addSend (*t, *fx);
        const auto wav = escribir (dir.getChildFile ("fijo.wav"), 20.0, [] (double) { return 0.1f; });
        auto clip = t->insertWaveClip ("fijo", wav, { { seg (0.0), seg (20.0) }, {} }, false);

        auto autom = std::make_unique<Automation> (e);
        pruebasCurvas (e, *t);

        auto& vol = *t->getVolumePlugin()->volParam;
        auto& tr = e.getTransport();
        auto& um = e.getUndoManager();
        auto poner = [&] (te::AutomatableParameter& p, float v) { p.setParameter (v, juce::sendNotification); };
        auto parar = [&] { tr.stop (false, false); vivir (60); };
        auto arrancar = [&] (double d)
        {
            tr.setPosition (seg (d));
            vivir (40);
            tr.play (false);
            vivir (30);
            tarjeta.ctx = tr.getCurrentPlaybackContext();
        };

        auto exportar = [&]     // como LoudnessExport: sin el motor en vivo
        {
            const te::Edit::ScopedRenderStatus soloRender (e, true);
            return mezcla (e, dir.getChildFile ("mezcla.wav"), 0.0, 12.0);
        };

        // Nivel que suena, respecto al de la pista con el fader a 0 dB y sin automatizar
        const float base = mezcla (e, dir.getChildFile ("mezcla.wav"), 0.0, 1.0).getMagnitude (0, 1000, 40000);
        ver (base > 0.05f, "mezcla de partida", juce::String (base));
        auto suena = [&] (double a, double b, double db)
        {
            const auto m = exportar();
            const int i = (int) (a * 48000), n = (int) ((b - a) * 48000);
            if (i + n > m.getNumSamples()) return false;
            const float pico = m.getMagnitude (0, i, n);
            if (! (db < -90.0 ? pico < 1.0e-4f : casi (juce::Decibels::gainToDecibels (pico / base), db, 0.6)))
                std::printf ("       de %.2f a %.2f: %.1f dB, se esperaba %.1f\n", a, b, juce::Decibels::gainToDecibels (pico / base), db);
            return db < -90.0 ? pico < 1.0e-4f : casi (juce::Decibels::gainToDecibels (pico / base), db, 0.6);
        };

        tr.ensureContextAllocated();
        tarjeta.conectar (tr.getCurrentPlaybackContext());

        // --- Deshacer un fader (sin automatizacion): el fader y lo guardado van juntos
        vivir (500);
        poner (vol, pos (0.0));
        um.beginNewTransaction();
        poner (vol, pos (-10.0));
        um.beginNewTransaction();
        um.undo();
        ver (casi (t->getVolumePlugin()->getVolumeDb(), 0.0, 0.1), "deshacer un fader mueve el fader", juce::String (t->getVolumePlugin()->getVolumeDb()));

        // --- Lectura: no se escribe nada
        ver (A::mode (e, t) == M::read, "modo por defecto: lectura");
        arrancar (0.0);
        tarjeta.hasta (0.5);
        poner (vol, pos (-3.0));
        vivir (100);
        parar();
        ver (! vol.hasAutomationPoints(), "lectura: mover el fader no escribe");
        poner (vol, pos (0.0));

        // --- Toque: fader a -12 de 2 a 4 s, y al soltar vuelve a 0
        A::setMode (e, t, M::touch);
        ver (A::findMute (*t) != nullptr && ! TrackHelpers::isUserInsert (*A::findMute (*t)) && TrackHelpers::getInserts (t->pluginList).isEmpty(),
             "al escribir hay mute automatizable, y no se ve como insert");
        arrancar (1.0);
        tarjeta.hasta (2.0);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (-12.0));
        tarjeta.hasta (3.0);
        ver (autom->writingPass (vol) != nullptr && casi (vol.getCurrentValue(), pos (-12.0), 1e-4), "toque: mientras se sujeta manda la mano");
        tarjeta.hasta (4.0);
        vol.parameterChangeGestureEnd();
        tarjeta.hasta (5.5);
        ver (autom->writingPass (vol) == nullptr && casi (vol.getCurrentValue(), pos (0.0), 1e-3), "toque: al soltar vuelve", juce::String (vol.getCurrentValue()));
        parar();
        ver (casi (en (vol, 1.5), pos (0.0), 1e-3) && casi (en (vol, 3.0), pos (-12.0), 1e-3) && casi (en (vol, 4.6), pos (0.0), 1e-3) && vol.getCurve().getNumPoints() <= 8,
             "toque: la curva es la escrita, con pocos puntos", puntos (vol));
        ver (suena (0.2, 1.8, 0.0) && suena (2.4, 3.8, -12.0) && suena (4.7, 6.0, 0.0), "exportar: se oye la automatizacion");

        // Los controles la siguen al colocar el cursor, parado
        tr.setPosition (seg (3.0));
        vivir (150);
        ver (casi (t->getVolumePlugin()->getVolumeDb(), -12.0, 0.1), "parado: el fader ensena el valor del cursor", juce::String (t->getVolumePlugin()->getVolumeDb()));
        poner (vol, pos (-30.0));
        vivir (900);
        ver (casi (vol.getCurrentValue(), pos (-12.0), 1e-3), "parado: mover el fader no toca la curva, y vuelve");

        // --- Deshacer y rehacer la pasada
        um.undo();
        vivir (60);
        ver (! vol.hasAutomationPoints() && casi (vol.getCurrentValue(), pos (0.0), 1e-3), "deshacer: se quita la pasada entera y el fader vuelve a su sitio",
             puntos (vol) + juce::String (vol.getCurrentValue()));
        um.redo();
        vivir (60);
        ver (casi (en (vol, 3.0), pos (-12.0), 1e-3), "rehacer");

        // --- Segundo toque dentro del primero: solo cambia su tramo
        arrancar (2.0);
        tarjeta.hasta (2.7);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (6.0));
        tarjeta.hasta (3.2);
        vol.parameterChangeGestureEnd();
        tarjeta.hasta (4.0);
        parar();
        ver (suena (2.3, 2.6, -12.0) && suena (2.9, 3.1, 6.0) && suena (3.5, 3.8, -12.0) && suena (4.7, 6.0, 0.0), "segunda pasada en medio: el resto queda igual", puntos (vol));

        // --- Sin aviso de toque (controladora sin faders tactiles)
        A::clear (e, t);
        poner (vol, pos (0.0));
        arrancar (1.0);
        tarjeta.hasta (2.0);
        poner (vol, pos (-6.0));
        tarjeta.hasta (5.0);
        ver (autom->writingPass (vol) == nullptr, "sin toque: se da por soltado al rato");
        parar();
        ver (casi (en (vol, 2.6), pos (-6.0), 1e-3) && casi (en (vol, 6.0), pos (0.0), 1e-3), "sin toque: se escribe", puntos (vol));

        // --- Enganche: hasta parar
        A::clear (e, t);
        poner (vol, pos (0.0));
        A::setMode (e, t, M::latch);
        arrancar (1.0);
        tarjeta.hasta (2.0);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (-12.0));
        vol.parameterChangeGestureEnd();
        tarjeta.hasta (5.0);
        ver (autom->writingPass (vol) != nullptr, "enganche: sigue escribiendo tras soltar");
        parar();
        ver (casi (en (vol, 4.8), pos (-12.0), 1e-3) && casi (en (vol, 8.0), pos (0.0), 1e-3) && A::mode (e, t) == M::latch, "enganche: hasta parar", puntos (vol));

        // --- Escritura: todo, desde que arranca; al parar pasa a toque
        A::setMode (e, t, M::write);
        tr.setPosition (seg (3.0));
        vivir (100);
        arrancar (3.0);
        tarjeta.hasta (4.5);
        ver (autom->writingPass (vol) != nullptr && autom->writingPass (*t->getVolumePlugin()->panParam) != nullptr && autom->writingPass (*envio->gain) != nullptr
              && autom->writingPass (*A::findMute (*t)->param) != nullptr, "escritura: volumen, panorama, mute y envios sin tocar nada");
        parar();
        ver (A::mode (e, t) == M::touch, "escritura: al parar pasa a toque");
        ver (casi (en (vol, 2.5), pos (-12.0), 1e-3) && casi (en (vol, 4.0), pos (-12.0), 1e-3) && casi (en (vol, 8.0), pos (0.0), 1e-3), "escritura: conserva lo de fuera", puntos (vol));
        A::clear (e, t);
        poner (vol, pos (0.0));

        // --- Mute con el boton M
        arrancar (1.0);
        tarjeta.hasta (2.0);
        A::pressMute (*t);
        vivir (30);
        ver (A::isAutoMuted (*t) && ! t->isMuted (false), "M escribiendo: mute de la automatizacion, no el normal");
        tarjeta.hasta (3.0);
        A::pressMute (*t);
        tarjeta.hasta (4.0);
        parar();
        auto& mute = *A::findMute (*t)->param;
        ver (mute.hasAutomationPoints() && suena (0.3, 1.8, 0.0) && suena (2.3, 2.8, -100.0) && suena (3.3, 5.0, 0.0), "exportar: el mute automatizado calla la pista", puntos (mute));
        A::pressMute (*t);
        ver (t->isMuted (false), "M parado: el mute de siempre");
        t->setMute (false);

        // --- Envio
        envio->setGainDb (0.0f);
        arrancar (1.0);
        tarjeta.hasta (2.0);
        envio->gain->parameterChangeGestureBegin();
        envio->setGainDb (-20.0f);
        tarjeta.hasta (3.0);
        envio->gain->parameterChangeGestureEnd();
        parar();
        ver (casi (en (*envio->gain, 2.7), pos (-20.0), 1e-3) && casi (en (*envio->gain, 6.0), pos (0.0), 1e-3), "envio: se automatiza", puntos (*envio->gain));

        // --- Ciclo: sujetando el fader en varias vueltas
        A::clear (e, t);
        poner (vol, pos (0.0));
        tr.setLoopRange (zona (2.0, 4.0));
        tr.looping = true;
        arrancar (2.0);
        tarjeta.hasta (3.0);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (-12.0));
        tarjeta.hasta (4.6);
        vol.parameterChangeGestureEnd();
        tarjeta.hasta (5.6);
        parar();
        tr.looping = false;
        ver (casi (en (vol, 1.9), pos (0.0), 2e-3) && casi (en (vol, 2.3), pos (-12.0), 2e-3) && casi (en (vol, 2.9), pos (0.0), 2e-3)
              && casi (en (vol, 3.5), pos (-12.0), 2e-3) && casi (en (vol, 4.05), pos (0.0), 2e-3), "ciclo: cada vuelta escribe en su sitio", puntos (vol));

        // --- Parar sin soltar, y cerrar la sesion a media pasada: nada se pierde
        A::clear (e, t);
        poner (vol, pos (0.0));
        arrancar (1.0);
        tarjeta.hasta (2.0);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (-12.0));
        tarjeta.hasta (3.0);
        parar();
        vol.parameterChangeGestureEnd();
        ver (casi (en (vol, 2.5), pos (-12.0), 1e-3) && ! vol.isCurrentlyRecording(), "parar sin soltar: queda escrito", puntos (vol));

        arrancar (5.0);
        tarjeta.hasta (6.0);
        vol.parameterChangeGestureBegin();
        poner (vol, pos (-12.0));
        tarjeta.hasta (7.0);
        tr.stop (false, false);
        autom->finishAll();         // como StudioEngine::closeSession
        vol.parameterChangeGestureEnd();
        ver (casi (en (vol, 6.5), pos (-12.0), 1e-3), "cerrar a media pasada: queda escrito", puntos (vol));
        vivir (60);

        // --- Apagada y suspendida: la curva se conserva pero no actua
        A::setMode (e, t, M::off);
        {
            const auto m = exportar();
            ver (vol.hasAutomationPoints() && nivel (m, 0.3, 0.8) > 0.0f && casi (nivel (m, 6.3, 6.8), nivel (m, 0.3, 0.8), 1e-4), "apagada: la curva no actua");
        }
        A::setMode (e, t, M::read);
        A::setSuspended (e, true);
        ver (A::isSuspended (e), "suspender toda la automatizacion");
        A::setSuspended (e, false);

        // --- Los clips se llevan su automatizacion
        A::clear (e, t);
        poner (vol, pos (0.0));
        envio->setGainDb (0.0f);        // el retorno suma en la mezcla: como al medir la referencia
        clip->setEnd (seg (4.0), true);
        A::replaceRegion (vol, 1.0, 2.0, { { 1.0, pos (-12.0) }, { 2.0, pos (-12.0) } }, 0.0, pos (0.0));
        um.beginNewTransaction();
        ClipOps::Clips clips { clip.get() };
        A::ClipMove mover (clips);
        ClipOps::moveTo (clips, 5.0);
        mover.apply();
        ver (casi (en (vol, 1.5), pos (0.0), 1e-3) && casi (en (vol, 6.5), pos (-12.0), 1e-3) && casi (en (vol, 8.0), pos (0.0), 1e-3), "mover un clip lleva su automatizacion", puntos (vol));
        ver (suena (5.2, 5.8, 0.0) && suena (6.2, 6.8, -12.0) && suena (7.2, 8.5, 0.0), "exportar: suena movida");
        um.undo();
        vivir (30);
        ver (casi (inicioDe (clip.get()), 0.0, 1e-6) && casi (en (vol, 1.5), pos (-12.0), 1e-3) && casi (en (vol, 6.5), pos (0.0), 1e-3), "deshacer: vuelven los dos", puntos (vol));

        A::setFollowsClips (e, false);
        A::ClipMove quieta (clips);
        ClipOps::moveTo (clips, 5.0);
        quieta.apply();
        ver (casi (en (vol, 1.5), pos (-12.0), 1e-3), "se puede pedir que no los siga");
        A::setFollowsClips (e, true);
        ClipOps::moveTo (clips, 0.0);

        // --- Master
        auto& mv = *e.getMasterVolumePlugin()->volParam;
        A::setMode (e, nullptr, M::touch);
        arrancar (1.0);
        tarjeta.hasta (2.0);
        mv.parameterChangeGestureBegin();
        poner (mv, pos (-10.0));
        tarjeta.hasta (3.0);
        mv.parameterChangeGestureEnd();
        parar();
        ver (casi (en (mv, 2.5), pos (-10.0), 1e-3) && A::hasAny (e, nullptr), "master: tambien se automatiza", puntos (mv));

        // --- Desde una controladora: Mackie Control emulada, reproduciendo
        {
            Controllers::openOnlyChosenPorts();     // ningun puerto MIDI real
            Controllers::initialise (engine);
            te::SelectionManager sm (engine);
            auto& ecm = engine.getExternalControllerManager();
            ecm.setCurrentEdit (&e, &sm);
            for (auto c : ecm.getControllers()) { c->currentEditChanged (&e); c->currentSelectionManagerChanged (&sm); }
            auto ctl = Controllers::find (engine, Controllers::mcuName());
            auto mcu = ctl != nullptr ? ctl->getControlSurfaceIfType<StudioMackie>() : nullptr;
            ver (mcu != nullptr, "MCU: superficie disponible");

            if (mcu != nullptr)
            {
                MackieEmulator emu (*mcu, StudioMackie::factoryCurve(), 1.0f);
                auto tocar = [&] (int fader, bool on) { mcu->acceptMidiMessage (0, juce::MidiMessage::noteOn (1, 0x68 + fader, (juce::uint8) (on ? 0x7f : 0))); };
                A::clear (e, t);
                A::setMode (e, t, M::read);
                poner (vol, pos (0.0));

                emu.press (0x18);
                ver (sm.isSelected (t), "MCU: Select elige la pista");
                emu.press (0x4d);
                ver (A::mode (e, t) == M::touch && emu.light (0x4d) && ! emu.light (0x4a), "MCU: el boton Touch pone la pista en toque y se enciende");

                arrancar (1.0);
                tarjeta.hasta (2.0);
                tocar (0, true);
                emu.moveFaderToMark (0, -20.0f);
                tarjeta.hasta (3.0);
                ver (autom->writingPass (vol) != nullptr && ! e.getAutomationRecordManager().isWritingAutomation(), "MCU: con el fader tocado se escribe (y no con el grabador de Tracktion)");
                tocar (0, false);
                tarjeta.hasta (4.0);
                ver (autom->writingPass (vol) == nullptr, "MCU: al soltarlo deja de escribir");
                parar();
                ver (casi (en (vol, 2.7), pos (-20.0), 2e-3) && casi (en (vol, 3.7), pos (0.0), 1e-3), "MCU: la curva tiene lo que hizo el fader", puntos (vol));

                emu.press (0x4a);
                ver (A::mode (e, t) == M::read && emu.light (0x4a), "MCU: Read vuelve a lectura");
                arrancar (2.1);
                tarjeta.hasta (2.4);
                ctl->updateDeviceState();
                ver (casi (emu.faderDb (0), -20.0, 0.3), "MCU: el fader con motor sigue la curva", juce::String (emu.faderDb (0)) + " en pantalla " + juce::String (t->getVolumePlugin()->getVolumeDb()) + " parametro " + juce::String (vol.getCurrentValue()) + " en " + juce::String (tr.getPosition().inSeconds()));
                parar();

                // Mute
                emu.press (0x4e);
                ver (A::mode (e, t) == M::latch && emu.light (0x4e), "MCU: Latch");
                arrancar (1.0);
                tarjeta.hasta (2.0);
                emu.press (0x10);
                tarjeta.hasta (2.6);
                mcu->refreshAutomationLights();
                ver (! t->isMuted (false) && A::isAutoMuted (*t) && emu.light (0x10), "MCU: Mute, reproduciendo, se escribe y se enciende");
                parar();
                auto mu = A::findMute (*t);
                ver (mu != nullptr && en (*mu->param, 2.4) > 0.5f && en (*mu->param, 1.5) < 0.5f, "MCU: el mute queda en la curva");
                emu.press (0x4e);
                ver (A::mode (e, t) == M::read, "MCU: pulsar el modo encendido vuelve a lectura");

                // HUI
                if (auto hc = Controllers::find (engine, HuiSurface::name))
                    if (auto hui = hc->getControlSurfaceIfType<HuiSurface>())
                    {
                        std::vector<juce::MidiMessage> enviados;
                        hui->onSend = [&] (const juce::MidiMessage& m) { enviados.push_back (m); };
                        auto cc = [&] (int a, int b) { hui->acceptMidiMessage (0, juce::MidiMessage (0xb0, a, b)); };
                        auto boton = [&] (int z, int p, bool on) { cc (0x0f, z); cc (0x2f, (on ? 0x40 : 0) | p); };
                        boton (HuiSurface::zoneAutoMode, HuiSurface::autoTouch, true);
                        boton (HuiSurface::zoneAutoMode, HuiSurface::autoTouch, false);
                        bool luz = false;
                        for (size_t i = 1; i < enviados.size(); ++i)
                            luz = luz || (enviados[i - 1].getRawData()[1] == 0x0c && enviados[i - 1].getRawData()[2] == 0x18
                                           && enviados[i].getRawData()[1] == 0x2c && enviados[i].getRawData()[2] == 0x45);
                        ver (A::mode (e, t) == M::touch && luz, "HUI: boton Touch y su luz");
                        arrancar (5.0);
                        tarjeta.hasta (6.0);
                        boton (0, HuiSurface::portFader, true);
                        cc (0x00, 0x20); cc (0x20, 0x00);
                        tarjeta.hasta (7.0);
                        ver (autom->writingPass (vol) != nullptr, "HUI: con el fader tocado se escribe");
                        boton (0, HuiSurface::portFader, false);
                        tarjeta.hasta (7.6);
                        parar();
                        ver (casi (en (vol, 6.7), 0x1000 / 16383.0, 2e-3) && casi (en (vol, 7.5), pos (0.0), 1e-3), "HUI: la curva tiene lo que hizo el fader", puntos (vol));
                        hui->onSend = nullptr;
                    }

                A::clear (e, t);
                A::setMode (e, t, M::read);
                A::replaceRegion (vol, 1.0, 2.0, { { 1.0, pos (-12.0) }, { 2.0, pos (-12.0) } }, 0.0, pos (0.0));
            }

            for (auto c : ecm.getControllers()) { c->currentSelectionManagerChanged (nullptr); c->currentEditChanged (nullptr); }
            ecm.setCurrentEdit (nullptr, nullptr);
        }

        // --- Se guarda con la sesion
        ver (te::EditFileOperations (e).save (true, true, false), "sesion con automatizacion guardada");
        {
            auto otra = te::loadEditFromFile (engine, dir.getChildFile ("Auto.txstudio"));
            auto v = te::getAudioTracks (*otra).getFirst();
            ver (casi (en (*v->getVolumePlugin()->volParam, 1.5), pos (-12.0), 1e-3) && casi (en (*otra->getMasterVolumePlugin()->volParam, 2.5), pos (-10.0), 1e-3)
                  && A::mode (*otra, nullptr) == M::touch && A::findMute (*v) != nullptr, "al abrirla sigue todo");
        }

        tr.stop (false, false);
        tarjeta.stopThread (2000);
        autom.reset();
    }

    te::txsTrackAudibility = nullptr;
    dir.deleteRecursively();
    return fallos;
}
