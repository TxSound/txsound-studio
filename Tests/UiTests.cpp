// Pruebas de la interfaz de S2c: la ventana completa, fuera de la pantalla, con el raton simulado dentro del programa.
// «TxStudioUiTests [carpeta]»: ademas guarda capturas en esa carpeta.
#include "Tarjeta.h"
#include "engine/Automation.h"
#include "engine/ClipGain.h"
#include "engine/ClipOps.h"
#include "engine/Folders.h"
#include "engine/Grid.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/Takes.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/PluginWindow.h"

using namespace txs;

void crearDemo (const juce::File&);

namespace
{
struct Raton
{
    juce::Component& c;
    juce::Time ahora = juce::Time::getCurrentTime();

    static void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void evento (float x, float y, juce::ModifierKeys m)
    {
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys::currentModifiers.withoutFlags (juce::ModifierKeys::allKeyboardModifiers)
                                                   .withFlags (m.getRawFlags() & juce::ModifierKeys::allKeyboardModifiers);     // JUCE toma las teclas de aqui
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        c.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, { x, y }, m,
                                       juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }

    void mover (float x, float y, int mods = 0)     { evento (x, y, mods); esperar (30); }

    void arrastrar (float x1, float y1, float x2, float y2, int mods = 0)
    {
        ahora += juce::RelativeTime::seconds (1.0);     // que no cuente como doble clic
        mover (x1, y1, mods);
        evento (x1, y1, (mods & ~juce::ModifierKeys::ctrlModifier) | juce::ModifierKeys::leftButtonModifier);    // Ctrl, ya arrastrando
        for (int i = 1; i <= 5; ++i)
            mover (x1 + (x2 - x1) * (float) i / 5.0f, y1 + (y2 - y1) * (float) i / 5.0f, mods | juce::ModifierKeys::leftButtonModifier);
        evento (x2, y2, mods);
        esperar (120);
    }

    void clic (float x, float y, int mods = 0, int veces = 1)
    {
        ahora += juce::RelativeTime::seconds (1.0);
        mover (x, y, mods);
        while (--veces >= 0) { evento (x, y, mods | juce::ModifierKeys::leftButtonModifier); evento (x, y, mods); }
        esperar (120);
    }
};

template <typename T> T* buscar (juce::Component& c, std::function<bool (T&)> f = {})
{
    for (auto h : c.getChildren())
    {
        if (! h->isVisible()) continue;
        if (auto t = dynamic_cast<T*> (h)) if (! f || f (*t)) return t;
        if (auto t = buscar<T> (*h, f)) return t;
    }
    return nullptr;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-interfaz-" + juce::Uuid().toString());
    crearDemo (dir);
    const juce::File capturas (argc > 1 ? juce::File (juce::String::fromUTF8 (argv[1])) : juce::File());
    {
        StudioEngine studio ("TxSound Studio Pruebas Interfaz");
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        // Cada proceso en su sitio: Windows no entrega el raton a una ventana tapada por otra
        main.setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), 0, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        studio.openSession (dir.getChildFile ("Demo S2c.txstudio"));
        Raton r { main };
        r.esperar (1500);

        auto foto = [&] (const char* nombre)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (nombre);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (main.createComponentSnapshot (main.getLocalBounds()), o);
        };

        auto& e = *studio.getEdit();
        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (e)) if (t->getName() == juce::String::fromUTF8 (n)) return t; return (te::AudioTrack*) nullptr; };
        auto inicio = [&] (te::Clip* c) { return c->getPosition().getStart().inSeconds(); };
        auto loc = pista ("Locutor"), inv = pista ("Invitada"), mus = pista ("Música"), dia = pista ("Diálogos");
        auto cl = loc->getClips().getFirst(), ci = inv->getClips().getFirst(), cm = mus->getClips().getFirst();
        auto tool = buscar<EditToolbar> (main);
        ver (tool != nullptr && loc && inv && mus && dia, "la sesion se abre con su barra de edicion");

        // Coordenadas de la vista: x = 210 + segundos * 40; las filas, a partir de la regla
        const float filas = (float) main.getLocalPoint (tool, juce::Point<int> (0, tool->getHeight() + 48)).y;
        auto x = [] (double s) { return 210.0f + (float) s * 40.0f; };
        auto fila = [&] (int n) { const float alto[] { 0, 86, 172, 372, 458 }; return filas + alto[n]; };
        foto ("1-edicion.png");

        // Mover clip con rejilla de frames, y sin ella
        r.arrastrar (x (3), fila (1) + 10, x (3) + 47, fila (1) + 10);
        const double fr = inicio (cl) * 25.0;
        ver (std::abs (inicio (cl) - 2.175) < 0.05 && std::abs (fr - std::round (fr)) < 0.001, "arrastrar un clip: cae en un frame", juce::String (inicio (cl)));
        e.getUndoManager().undo();
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "un solo deshacer lo devuelve a su sitio");
        r.arrastrar (x (3), fila (1) + 10, x (3) + 47, fila (1) + 10, juce::ModifierKeys::ctrlModifier);
        ver (std::abs (inicio (cl) - 2.175) < 0.002, "pulsar Ctrl ya arrastrando ignora la rejilla", juce::String (inicio (cl)));
        e.getUndoManager().undo();

        // Varios a la vez
        studio.getSelectionManager().selectOnly (cl);
        studio.getSelectionManager().addToSelection (ci);
        r.arrastrar (x (3), fila (1) + 10, x (5), fila (1) + 10);
        ver (std::abs (inicio (cl) - 3.0) < 1.0e-6 && std::abs (inicio (ci) - 4.0) < 1.0e-6, "arrastrar uno de los seleccionados los mueve todos");
        commands.invokeDirectly (Cmd::nudgeLeft, false);
        ver (std::abs (inicio (cl) - 2.96) < 1.0e-6 && std::abs (inicio (ci) - 3.96) < 1.0e-6, "desplazar un frame");
        commands.invokeDirectly (Cmd::clipToStart, false);
        ver (std::abs (inicio (cl)) < 1.0e-6 && std::abs (inicio (ci) - 1.0) < 1.0e-6, "mover al inicio, en bloque");
        for (int i = 0; i < 3; ++i) e.getUndoManager().undo();
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6 && std::abs (inicio (ci) - 2.0) < 1.0e-6, "tres deshacer: todo en su sitio");
        r.clic (x (3), fila (1) + 10);
        ver (studio.getSelectionManager().getNumObjectsSelected() == 1, "un clic sin arrastrar deja seleccionado solo ese");

        // Linea de ganancia
        auto boton = buscar<juce::TextButton> (main, [] (juce::TextButton& b) { return b.getButtonText() == "Ganancia de clip"; });
        auto centro = main.getLocalPoint (boton, boton->getLocalBounds().getCentre()).toFloat();
        r.clic (centro.x, centro.y);
        ver (boton->getToggleState(), "el boton Ganancia de clip la activa");
        const auto antes = ClipGain::ranges (*cl);
        float px = 0;
        for (float t = 6.0f; t < 9.5f && px == 0; t += 0.05f)      // una silaba sin tocar todavia
        {
            r.mover (x (t), fila (1) + 45);
            if (t < 6.02f) r.esperar (1200);
            r.arrastrar (x (t), fila (1) + 45, x (t), fila (1) + 15);
            if (ClipGain::ranges (*cl).size() > antes.size()) px = x (t);
        }
        auto g = ClipGain::ranges (*cl);
        ver (px > 0 && g.size() == antes.size() + 1 && std::abs (g.back().db - 6.0f) < 0.3f, "arrastrar una palabra 30 px arriba: +6 dB", g.empty() ? "" : juce::String (g.back().db));
        ver (px > 0 && g.back().end - g.back().start > 0.1 && g.back().end - g.back().start < 3.0, "el tramo es una palabra, no todo el clip", juce::String (g.back().end - g.back().start));
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "la linea de ganancia no mueve el clip");
        r.mover (px, fila (1) + 45);
        foto ("2-ganancia.png");
        r.clic (px, fila (1) + 45, 0, 2);
        ver (ClipGain::ranges (*cl).size() == antes.size(), "doble clic la vuelve a 0 dB");
        r.arrastrar (x (2), fila (1) + 45, x (4), fila (1) + 45, juce::ModifierKeys::altModifier);
        r.arrastrar (x (3), fila (1) + 45, x (3), fila (1) + 65);
        g = ClipGain::ranges (*cl);
        ver (std::any_of (g.begin(), g.end(), [] (auto& t) { return std::abs (t.start - 1.0) < 0.05 && std::abs (t.end - 3.0) < 0.05; }), "Alt + arrastrar: tramo a mano");
        r.clic (centro.x, centro.y);

        // Tomas
        r.clic (x (5), fila (2) + 86 + 38 * 2 + 15);
        ver (Takes::current (*ci) == 2, "clic en el carril: suena la toma 3");

        // Solo
        auto solo = [&] (int n, int mods) { const float sx = n == 1 ? 72.0f : n == 2 ? 72.0f : 63.0f; r.clic (sx, fila (n) + 59, mods); };
        solo (1, 0);
        solo (3, juce::ModifierKeys::shiftModifier);
        ver (loc->isSolo (false) && mus->isSolo (false), "Mayus + clic: los solos se suman");
        solo (2, 0);
        ver (! loc->isSolo (false) && ! mus->isSolo (false) && inv->isSolo (false), "clic: solo esa pista");
        foto ("3-tomas-solo.png");
        solo (3, juce::ModifierKeys::altModifier);
        ver (Solo::isSafe (*mus) && ! mus->isSolo (false), "Alt + clic: solo safe");
        solo (3, juce::ModifierKeys::ctrlModifier);
        ver (! Solo::isSafe (*mus), "Ctrl + clic: quita el solo safe");
        commands.invokeDirectly (Cmd::clearSolos, false);
        ver (Solo::count (e) == 0, "quitar todos los solos");

        // Carpetas y orden: Musica a la carpeta, y otra vez fuera arrastrandola al final
        r.arrastrar (150, fila (3) + 15, 150, fila (0) + 43);
        r.esperar (200);
        ver (Folders::parentOf (*mus) == dia, "soltar una cabecera sobre la carpeta la mete dentro");
        foto ("4-carpeta.png");
        e.getUndoManager().undo();
        r.esperar (200);
        ver (Folders::parentOf (*mus) == nullptr, "deshacer la saca");
        r.arrastrar (150, fila (3) + 15, 150, fila (0) + 5);
        r.esperar (200);
        ver (te::getAudioTracks (e).getFirst() == mus && Folders::parentOf (*mus) == nullptr, "arrastrar arriba del todo: primera pista");
        e.getUndoManager().undo();
        r.esperar (200);
        r.clic (24, fila (0) + 18);
        ver (Folders::isCollapsed (*dia) && Folders::visibleTracks (e).size() == 3, "el triangulo pliega la carpeta");
        foto ("5-plegada.png");
        r.clic (24, fila (0) + 18);
        ver (! Folders::isCollapsed (*dia), "y la despliega");

        // --- Tramos (0.7)
        {
            auto info = buscar<InfoBar> (main);
            auto etiqueta = [&] (int n) { std::vector<juce::Label*> l; for (auto h : info->getChildren()) if (auto x = dynamic_cast<juce::Label*> (h); x != nullptr && x->isEditable()) l.push_back (x); return l[(size_t) n]; };
            const int clipsAntes = loc->getClips().size();
            r.clic (x (3), fila (1) + 10);
            r.esperar (900);
            ver (etiqueta (0)->getText() == "00:00:01:00" && etiqueta (1)->getText() == "00:00:10:00", "barra de informacion: TC del clip", etiqueta (0)->getText() + " " + etiqueta (1)->getText());
            etiqueta (0)->setText ("00:00:03:00", juce::sendNotificationSync);
            etiqueta (1)->setText ("00:00:05:00", juce::sendNotificationSync);
            r.esperar (900);
            ver (etiqueta (0)->getText() == "00:00:03:00" && etiqueta (1)->getText() == "00:00:05:00" && loc->getClips().size() == clipsAntes, "escribir inicio y final selecciona un tramo, sin dividir nada");
            foto ("9-tramo.png");
            commands.invokeDirectly (Cmd::invertPolarity, false);
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes + 2 && ClipGain::isInverted (*loc->getClips()[1]) && ! ClipGain::isInverted (*loc->getClips()[0]), "polaridad: solo el tramo");
            foto ("10-polaridad.png");      // pinta por primera vez los clips nuevos: pide su onda
            r.esperar (100);
            foto ("10-polaridad.png");
            e.getUndoManager().undo();
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes && ! ClipGain::isInverted (*loc->getClips()[0]), "un solo deshacer");
            r.arrastrar (x (12), fila (1) + 40, x (14), fila (2) + 40);
            ver (etiqueta (0)->getText().startsWith ("00:00:12") && etiqueta (1)->getText().startsWith ("00:00:14"), "arrastrar en vacio selecciona un tramo");
            r.arrastrar (x (4), fila (1) + 40, x (6), fila (1) + 40, juce::ModifierKeys::altModifier);
            commands.invokeDirectly (Cmd::deleteSelection, false);
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes + 1 && std::abs (loc->getClips()[0]->getPosition().getEnd().inSeconds() - 4.0) < 0.001, "Alt + arrastrar sobre un clip y Supr: borra ese trozo");
            e.getUndoManager().undo();
            r.esperar (100);
            r.clic (x (20), fila (1) + 40);
            cl = loc->getClips().getFirst();
        }

        // --- Automatizacion (S2d)
        {
            using A = Automation;
            auto& vol = *loc->getVolumePlugin()->volParam;
            auto& c = vol.getCurve();
            auto num = [&] { return c.getNumPoints(); };
            auto cuando = [&] (int i) { return c.getPointTime (i).inSeconds(); };
            auto en = [&] (te::AutomatableParameter& p, double t) { return p.getCurve().getValueAt (te::TimePosition::fromSeconds (t)); };
            for (auto k : { mus, inv, dia }) A::setLanes (*k, {});
            r.clic (x (20), fila (1) + 40);     // fuera del clip: elige la pista
            commands.invokeDirectly (Cmd::toggleAutoLanes, false);
            r.esperar (200);
            ver (A::lanes (*loc).size() == 1 && A::lanes (*loc)[0] == A::key (vol) && A::lanes (*mus).isEmpty(), "ver la automatizacion: carril de volumen en la pista elegida");
            const float carril = fila (1) + 86, abajo = carril + 58 - 6, arriba = carril + 6;

            r.clic (x (12), carril + 20);
            ver (num() == 1 && std::abs (cuando (0) - 12.0) < 0.03, "clic en el carril: punto nuevo", juce::String (num()));
            r.clic (x (16), carril + 20);
            r.arrastrar (x (16), carril + 20, x (18), abajo);
            ver (num() == 2 && std::abs (cuando (1) - 18.0) < 0.05 && c.getPointValue (1) < 0.01f, "arrastrar un punto", juce::String (cuando (1)));
            const float v0 = c.getPointValue (0);
            r.arrastrar (x (5), carril + 20, x (5), arriba + 2);
            ver (num() == 2 && c.getPointValue (0) > v0 + 0.1f, "arrastrar la linea la mueve entera", juce::String (c.getPointValue (0)));
            e.getUndoManager().undo();
            ver (num() == 2 && std::abs (c.getPointValue (0) - v0) < 1.0e-4f, "deshacer: un solo paso");

            r.arrastrar (x (13), carril + 40, x (14), carril + 40, juce::ModifierKeys::altModifier);
            const float dentro = en (vol, 13.5), fuera = en (vol, 12.5);
            r.arrastrar (x (13.5), carril + 40, x (13.5), carril + 30);
            ver (en (vol, 13.5) > dentro + 0.1f && std::abs (en (vol, 12.5) - fuera) < 1.0e-3f, "Alt + arrastrar marca un tramo y moverlo no toca lo de fuera");
            foto ("7-automatizacion.png");
            commands.invokeDirectly (Cmd::deleteSelection, false);
            ver (loc->getClips().size() > 0 && std::abs (en (vol, 12.5) - fuera) < 1.0e-3f, "Supr quita el tramo y no los clips");
            const int n = num();
            r.clic (x (12), carril + 20, 0, 2);
            ver (num() == n - 1, "doble clic quita el punto");

            // El mute: se pinta
            auto mu = A::ensureMute (*loc);
            A::setLanes (*loc, { A::key (*mu->param) });
            r.esperar (200);
            r.arrastrar (x (4), carril + 30, x (6), carril + 30);
            ver (en (*mu->param, 5.0) > 0.5f && en (*mu->param, 3.5) < 0.5f && en (*mu->param, 6.5) < 0.5f, "mute: arrastrar calla el tramo");
            r.arrastrar (x (6), carril + 30, x (8), carril + 30);
            ver (en (*mu->param, 7.0) > 0.5f && en (*mu->param, 8.5) < 0.5f, "mute: arrastrar el borde lo alarga");
            foto ("8-automute.png");

            // Un clip se la lleva
            r.arrastrar (x (3), fila (1) + 10, x (5), fila (1) + 10);
            ver (std::abs (inicio (cl) - 3.0) < 1.0e-6 && en (*mu->param, 9.0) > 0.5f && en (*mu->param, 4.5) < 0.5f, "arrastrar un clip lleva su automatizacion");
            e.getUndoManager().undo();
            r.esperar (60);
            ver (std::abs (inicio (cl) - 1.0) < 1.0e-6 && en (*mu->param, 5.0) > 0.5f, "un solo deshacer: vuelven el clip y su automatizacion");
            commands.invokeDirectly (Cmd::toggleAutoLanes, false);
            r.esperar (200);
            ver (A::lanes (*loc).isEmpty() && A::hasAny (e, loc), "ocultar los carriles no borra las curvas");
        }

        commands.invokeDirectly (Cmd::toggleMixer, false);
        r.esperar (600);
        foto ("6-mezcla.png");

        // --- Ventana de un plugin con llave (Ducker, si esta instalado)
        {
            auto vst = juce::File ("C:\\Program Files\\Common Files\\VST3\\TxSound Ducker.vst3");
            juce::VST3PluginFormat f;
            juce::OwnedArray<juce::PluginDescription> d;
            if (vst.exists()) f.findAllTypesForFile (d, vst.getFullPathName());
            if (! d.isEmpty())
            {
                e.engine.getPluginManager().knownPluginList.addType (*d[0]);
                auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d[0]);
                TrackHelpers::insertPluginAt (mus->pluginList, p, 0, false);
                r.esperar (500);
                Sidechain::setSource (*p, loc);
                PluginWindow w (*p);
                r.esperar (300);
                auto ed = w.getEditor();
                auto marco = w.getContentComponent();
                ver (ed != nullptr && marco != nullptr && ed->getParentComponent() == marco && ed->getY() == 28 && marco->getHeight() == ed->getHeight() + 28, "ventana del Ducker: barra de la llave encima del editor");
                auto b = marco != nullptr ? buscar<juce::TextButton> (*marco) : nullptr;
                ver (b != nullptr && b->getButtonText().endsWith ("Locutor"), "y dice cual es", b != nullptr ? b->getButtonText() : juce::String());
                const int ancho = ed->getWidth(), alto = ed->getHeight();
                std::printf ("       (editor %d x %d, se puede cambiar: %d)\n", ancho, alto, ed->allowWindowResizing());
                if (ed->allowWindowResizing())
                {
                    w.setBoundsConstrained (w.getBounds().withSize (w.getWidth() + 120, w.getHeight() + 90));
                    r.esperar (200);
                    ver (ed->getWidth() > ancho && marco->getHeight() == ed->getHeight() + 28 && marco->getWidth() == ed->getWidth(), "cambiar el tamano de la ventana", juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()));
                }
            }
            if (auto p = mus->pluginList.getPluginsOfType<te::ExternalPlugin>().getFirst()) p->removeFromParent();
            r.esperar (100);
        }

        // --- Grabar con la tarjeta simulada: la onda se ve mientras entra
        {
            commands.invokeDirectly (Cmd::toggleMixer, false);
            auto& tr = e.getTransport();
            auto nueva = TrackHelpers::addAudioTrack (e, false, "Prueba");
            Tarjeta tarjeta (e.engine);
            tr.ensureContextAllocated (true);
            r.esperar (300);
            juce::String entrada;
            for (auto in : e.getAllInputDevices())
                if (auto w = dynamic_cast<te::WaveInputDevice*> (&in->owner); w != nullptr && entrada.isEmpty())
                {
                    entrada = w->getName();
                    w->setMonitorMode (te::InputDevice::MonitorMode::off);
                    TrackHelpers::assignInput (*nueva, w);
                }
            TrackHelpers::setArmed (*nueva, true);
            r.esperar (300);
            tarjeta.poner ([] (double u) { return 0.8f * (float) std::abs (std::sin (u * 4.0)); });
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            tr.setPosition (te::TimePosition::fromSeconds (12.0));
            commands.invokeDirectly (Cmd::record, false);
            tarjeta.hasta (18.0);
            ver (tr.isRecording() && Recorder::live (*nueva), "grabando con la ventana abierta", entrada);
            r.esperar (60);
            foto ("11-grabando.png");
            tr.stop (true, false);
            tarjeta.stopThread (2000);
            r.esperar (100);
        }

        studio.saveSession();
        studio.closeSession();
        r.esperar (100);
        main.removeFromDesktop();
    }
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
