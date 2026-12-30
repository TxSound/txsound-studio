// «TxStudioUiTests teclas» (0.61): la barra espaciadora en cualquier ventana, el aviso de otro formato al importar y la
// tarjeta que no esta. Las teclas se mandan como mensajes de Windows a cada ventana, como si las escribiera el teclado.
#include "Tarjeta.h"
#include "engine/Recorder.h"
#include "engine/SoundCard.h"
#include "engine/TrackHelpers.h"
#include "ui/FormatCheck.h"
#include "ui/MainComponent.h"
#include "ui/PlayKey.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 15000)
{
    for (int t = 0; t < ms; t += 40) { if (f()) return true; esperar (40); }
    return f();
}

template <class C> C* dentroDe (juce::Component& c)
{
    if (auto t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto t = dentroDe<C> (*h)) return t;
    return nullptr;
}

/** Pulsa el boton de un aviso de Studio. false si no hay ninguno. */
bool pulsar (const juce::String& texto)
{
    if (auto* a = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()))
        for (auto* h : a->getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (h); b != nullptr && b->getButtonText() == texto)
            {
                b->triggerClick();
                esperar (200);
                return true;
            }
    return false;
}

#if JUCE_WINDOWS
int ajenas = 0;     // barras que han llegado a la ventana de un «plugin»
LRESULT CALLBACK ventanaAjena (HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && w == VK_SPACE) ++ajenas;
    return DefWindowProcW (h, m, w, l);
}
#endif
} // namespace

int pruebasTeclas()
{
    // --- La tarjeta elegida no esta: no se pone otra y se sabe cual falta
    {
        const char* app = "TxSound Studio Pruebas Tarjeta";
        ajustesSinTarjeta (app);
        {
            te::PropertyStorage ajustes (app);
            juce::XmlElement x ("DEVICESETUP");
            x.setAttribute ("deviceType", "Windows Audio");
            x.setAttribute ("audioOutputDeviceName", "Tarjeta que no esta");
            x.setAttribute ("audioInputDeviceName", "Tarjeta que no esta");
            ajustes.setXmlProperty (te::SettingID::audio_device_setup, x);
            ajustes.flushSettingsToDisk();
        }
        for (int vez = 0; vez < 2; ++vez)
        {
            StudioEngine studio (app);
            auto& dm = studio.getEngine().getDeviceManager().deviceManager;
            ver (dm.getCurrentAudioDevice() == nullptr, "tarjeta: si la elegida no esta, no se pone otra");
            ver (SoundCard::missing (studio.getEngine()) == "Tarjeta que no esta", vez == 0 ? "tarjeta: se sabe cual falta" : "tarjeta: la eleccion no se pierde para la proxima vez", SoundCard::missing (studio.getEngine()));
            ver (! SoundCard::retry (studio.getEngine()) && SoundCard::missing (studio.getEngine()).isNotEmpty(), "tarjeta: reintentar sin que haya vuelto sigue avisando");
            esperar (300);
        }
        {
            StudioEngine studio (app);
            juce::ApplicationCommandManager commands;
            MainComponent main (studio, commands);
            int seguir = 0;
            main.checkCard ([&] { ++seguir; });
            esperar (200);
            ver (pulsar ("Reintentar") && seguir == 0, "tarjeta: aviso con reintentar");
            ver (hasta ([] { return dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()) != nullptr; }, 3000) && pulsar ("Seguir sin sonido") && seguir == 1, "tarjeta: y se puede seguir sin sonido");
        }
        const auto orden = SoundCard::byPreference ({ "ASIO4ALL v2", "Generic Low Latency ASIO Driver", "Marca Uno USB ASIO", "Marca Dos ASIO" });
        ver (orden.joinIntoString ("|") == "Marca Uno USB ASIO|Marca Dos ASIO|Generic Low Latency ASIO Driver|ASIO4ALL v2", "tarjeta: primero el ASIO del fabricante y ASIO4ALL al final", orden.joinIntoString ("|"));
    }

    const char* app = "TxSound Studio Pruebas Teclas";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-teclas-") + juce::Uuid().toString());
    dir.createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (studio.getEngine());
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 9000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary);
        main.setVisible (true);
        ver (studio.createSession ("Teclas", "voz", "25", 0).wasOk(), "teclas: sesion nueva");
        auto& e = *studio.getEdit();
        auto& tr = e.getTransport();
        esperar (400);
        tarjeta.conectar (tr.getCurrentPlaybackContext());

       #if JUCE_WINDOWS
        auto barra = [] (HWND h, bool repetida = false) { PostMessageW (h, WM_KEYDOWN, VK_SPACE, repetida ? (LPARAM) ((1 << 30) | 1) : 1); PostMessageW (h, WM_KEYUP, VK_SPACE, (LPARAM) 0xC0000001); esperar (250); };
        auto ventana = [] (juce::Component& c) { auto p = c.getPeer(); return p != nullptr ? (HWND) p->getNativeHandle() : nullptr; };
        auto alterna = [&] (HWND h) { if (h == nullptr) return false; barra (h); const bool uno = tr.isPlaying(); barra (h); const bool dos = tr.isPlaying(); if (dos) tr.stop (false, false); return uno && ! dos; };

        ver (alterna (ventana (main)), "barra: en la ventana principal");
        barra (ventana (main), true);
        ver (! tr.isPlaying(), "barra: dejarla pulsada no la repite");

        // Cada ventana de Studio
        for (auto id : { Cmd::mixerWindow, Cmd::videoWindow, Cmd::mediaBrowser, Cmd::pluginBrowser, Cmd::textWindow, Cmd::channelEditor, Cmd::exportMix, Cmd::settings, Cmd::showMarkers })
        {
            juce::Array<juce::Component*> antes;
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i) antes.add (juce::Desktop::getInstance().getComponent (i));
            commands.invokeDirectly (id, false);
            esperar (500);
            juce::Component* nueva = nullptr;
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                if (auto* c = juce::Desktop::getInstance().getComponent (i); ! antes.contains (c) && dynamic_cast<juce::TopLevelWindow*> (c) != nullptr) nueva = c;
            juce::Component::unfocusAllComponents();
            ver (nueva != nullptr && alterna (ventana (*nueva)), "barra: en cada ventana", commands.getNameOfCommand (id) + (nueva == nullptr ? " (no se abre)" : ""));
            if (auto* d = dynamic_cast<juce::DialogWindow*> (nueva)) { d->closeButtonPressed(); if (d->isCurrentlyModal()) d->exitModalState (0); }
            else if (auto* w = dynamic_cast<juce::DocumentWindow*> (nueva)) w->closeButtonPressed();
            esperar (300);
        }

        // Escribiendo, no
        {
            juce::DocumentWindow w ("Texto", juce::Colours::black, 0);
            auto* t = new juce::TextEditor();
            t->setSize (200, 30);
            w.setContentOwned (t, true);
            w.setTopLeftPosition (-6000, 8000);
            w.setVisible (true);
            t->grabKeyboardFocus();
            esperar (100);
            const bool conFoco = t->hasKeyboardFocus (true);
            if (conFoco) barra (ventana (w));
            ver (! conFoco || ! tr.isPlaying(), "barra: escribiendo en un texto, es del texto", conFoco ? "" : "sin foco: no se ha podido comprobar con la ventana");
            t->setReadOnly (true);
            ver (! conFoco || alterna (ventana (w)), "barra: en un texto que no se puede cambiar, si");
        }

        // Una ventana que no es de JUCE, como la de un plugin de otra marca
        {
            WNDCLASSW c {};
            c.lpfnWndProc = ventanaAjena;
            c.hInstance = GetModuleHandleW (nullptr);
            c.lpszClassName = L"PluginDePrueba";
            RegisterClassW (&c);
            juce::DocumentWindow w ("Plugin", juce::Colours::black, 0);
            w.setBounds (-6000, 8000, 300, 200);
            w.setVisible (true);
            auto hija = CreateWindowExW (0, L"PluginDePrueba", L"", WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, ventana (w), nullptr, c.hInstance, nullptr);
            ver (hija != nullptr && alterna (hija) && ajenas == 0, "barra: en un plugin de otra marca");

            // Se escribe un nombre en un campo dibujado por el plugin: la barra es un espacio
            PostMessageW (hija, WM_KEYDOWN, 'A', 1);
            barra (hija);
            ver (! tr.isPlaying() && ajenas == 1, "barra: escribiendo dentro del plugin, es del plugin");
            PostMessageW (hija, WM_KEYDOWN, VK_RETURN, 1);
            ver (alterna (hija) && ajenas == 1, "barra: y al acabar de escribir, vuelve a reproducir");

            auto campo = CreateWindowExW (0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 100, 100, 30, ventana (w), nullptr, c.hInstance, nullptr);
            barra (campo);
            ver (campo != nullptr && ! tr.isPlaying(), "barra: en un campo de texto de Windows, no");
            DestroyWindow (campo);
            DestroyWindow (hija);
        }
       #endif

        // --- Pre-roll y post-roll en la barra de edicion y en el menu
        {
            auto* barraEd = dentroDe<EditToolbar> (main);
            auto boton = [&] (const char* n) { for (auto* h : barraEd->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (h); b != nullptr && b->getButtonText() == n) return b; return (juce::TextButton*) nullptr; };
            auto *pre = boton ("Pre-roll"), *post = boton ("Post-roll");
            ver (pre != nullptr && post != nullptr && ! pre->getToggleState() && ! post->getToggleState(), "pre-roll: dos botones, apagados en una sesion nueva");
            if (pre != nullptr && post != nullptr)
            {
                pre->triggerClick();
                commands.invokeDirectly (Cmd::togglePostRoll, false);
                esperar (400);
                ver (pre->getToggleState() && post->getToggleState() && Recorder::isPreRollOn (e) && Recorder::isPostRollOn (e), "pre-roll: encendidos, se ve");
                for (int ancho : { 1000, 1100, 1400 })
                {
                    barraEd->setSize (ancho, barraEd->getHeight());
                    int derecha = 0;
                    for (auto* h : barraEd->getChildren()) if (h->isVisible()) derecha = juce::jmax (derecha, h->getRight());
                    bool caben = derecha <= ancho;
                    for (auto* h : barraEd->getChildren()) if (h->isVisible() && h->getWidth() < 40) caben = false;
                    ver (caben, "pre-roll: la barra de edicion cabe entera", juce::String (ancho) + ": " + juce::String (derecha));
                }
                main.resized();
            }
        }

        // --- Importar algo con otro formato: avisa, y convierte una copia en el mismo deshacer
        {
            auto vista = dentroDe<EditView> (main);
            const auto raro = dir.getChildFile ("a 44.wav");
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (raro.createOutputStream().release(), 44100.0, 1, 16, {}, 0));
                juce::AudioBuffer<float> b (1, 88200);
                for (int i = 0; i < 88200; ++i) b.setSample (0, i, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 500.0 * i / 44100.0));
                w->writeFromAudioSampleBuffer (b, 0, 88200);
            }
            const auto huella = raro.loadFileAsString().hashCode64();
            auto pista = TrackHelpers::getAudioTracks (e).getFirst();
            const auto cuantos = pista->getClips().size();
            SessionFormat::set (e, { 48000.0, 24 });
            auto clip = [&] { return dynamic_cast<te::WaveAudioClip*> (pista->getClips().getLast()); };

            vista->importFiles ({ raro.getFullPathName() }, pista, 1.0, EditView::Import::onTrack);
            esperar (200);
            ver (pulsar (juce::String::fromUTF8 ("Dejarlo como está")), "formato: avisa al importar");
            ver (pista->getClips().size() == cuantos + 1 && clip()->getAudioFile().getSampleRate() == 44100.0, "formato: dejarlo como esta");
            e.getUndoManager().undo();
            esperar (100);

            vista->importFiles ({ raro.getFullPathName() }, pista, 1.0, EditView::Import::onTrack);
            esperar (200);
            ver (pulsar ("Convertir una copia"), "formato: ofrece convertir");
            const bool listo = hasta ([&] { return clip() != nullptr && clip()->getAudioFile().getSampleRate() == 48000.0; }, 10000);
            ver (listo && clip()->getAudioFile().getBitsPerSample() == 24 && std::abs (clip()->getPosition().getLength().inSeconds() - 2.0) < 1.0e-6, "formato: el clip usa la copia y dura lo mismo");
            ver (raro.loadFileAsString().hashCode64() == huella, "formato: el original no se toca");
            esperar (200);
            e.getUndoManager().undo();
            ver (pista->getClips().size() == cuantos, "formato: importar y convertir, un solo deshacer", juce::String (pista->getClips().size()));

            FormatCheck::setPolicy (e.engine, FormatCheck::Policy::keep);
            vista->importFiles ({ raro.getFullPathName() }, pista, 5.0, EditView::Import::onTrack);
            esperar (200);
            ver (juce::Component::getCurrentlyModalComponent() == nullptr, "formato: si se elige en Ajustes, no pregunta");
            FormatCheck::setPolicy (e.engine, FormatCheck::Policy::ask);

            // Dos archivos distintos con el mismo nombre y el mismo tamano: cada clip, el suyo
            auto otro = [&] (const char* carpeta, float v) { return escribir (dir.getChildFile (carpeta).getChildFile ("Mezcla.wav"), 1.0, [v] (double) { return v; }); };
            const auto v1 = otro ("Uno", 0.1f), v2 = otro ("Dos", 0.3f), v3 = otro ("Tres", 0.1f);
            juce::Array<juce::File> usados;
            for (auto& f : { v1, v2, v3 })
            {
                vista->importFiles ({ f.getFullPathName() }, pista, 20.0 + 2.0 * usados.size(), EditView::Import::onTrack);
                esperar (100);
                usados.add (clip()->getOriginalFile());
            }
            ver (v1.getSize() == v2.getSize() && usados[0].hasIdenticalContentTo (v1) && usados[1].hasIdenticalContentTo (v2) && usados[0] != usados[1], "importar: el mismo nombre y tamano con otro sonido no se confunde");
            ver (usados[2] == usados[0], "importar: el mismo sonido otra vez usa la copia que ya habia");

            // Uno que no se puede leer: se dice
            const auto roto = dir.getChildFile ("Roto.wav");
            roto.replaceWithText ("esto no es audio");
            const int habia = pista->getClips().size();
            vista->importFiles ({ roto.getFullPathName() }, pista, 40.0, EditView::Import::onTrack);
            esperar (200);
            ver (pista->getClips().size() == habia && juce::Component::getCurrentlyModalComponent() != nullptr, "importar: si no se puede leer, avisa");
            if (auto* m = juce::Component::getCurrentlyModalComponent()) m->exitModalState (0);
            esperar (200);
        }

        tr.stop (false, false);
        tarjeta.stopThread (2000);
        studio.closeSession();
    }

    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
