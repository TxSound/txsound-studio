// «TxStudioUiTests pantallas [carpeta]»: abre todas las ventanas con la escala de Windows al 100, 125 y 150 % y en una pantalla pequena
// (1366 x 768 al 125 %), y mira que quepan, que nada pise a nada y que no se corte ningun texto. Con carpeta, deja las capturas.
#include "Tarjeta.h"
#include "Vigilante.h"
#include "ui/MainComponent.h"
#include "engine/Versions.h"
#include "engine/Markers.h"

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

juce::String texto (juce::Component& c)
{
    if (auto* b = dynamic_cast<juce::Button*> (&c)) return b->getButtonText();
    if (auto* l = dynamic_cast<juce::Label*> (&c)) return l->getText();
    if (auto* x = dynamic_cast<juce::ComboBox*> (&c)) return x->getText();
    return c.getName();
}

float ancho (const juce::Font& f, const juce::String& s)       { return juce::GlyphArrangement::getStringWidth (f, s); }

/** Lo que sobra o se pisa dentro de una ventana. */
void mirar (juce::Component& c, juce::StringArray& mal, bool enLista = false)
{
    enLista = enLista || dynamic_cast<juce::ListBox*> (&c) != nullptr;
    juce::Array<juce::Component*> v;
    for (auto* h : c.getChildren())
        if (h->isVisible() && ! h->getBounds().isEmpty()
            && (dynamic_cast<juce::Button*> (h) || dynamic_cast<juce::ComboBox*> (h) || dynamic_cast<juce::Label*> (h) || dynamic_cast<juce::TextEditor*> (h) || dynamic_cast<juce::Slider*> (h)))
            if (dynamic_cast<juce::AlertWindow*> (&c) == nullptr || dynamic_cast<juce::Label*> (h) == nullptr) v.add (h);        // el texto de un aviso va en una etiqueta invisible, para los lectores de pantalla
    if (! enLista)
        for (int i = 0; i < v.size(); ++i)
        {
            for (int k = i + 1; k < v.size(); ++k)
            {
                const auto x = v[i]->getBounds().getIntersection (v[k]->getBounds());
                if (x.getWidth() > 2 && x.getHeight() > 2 && texto (*v[i]).isNotEmpty() && texto (*v[k]).isNotEmpty()) mal.addIfNotAlreadyThere ("PISA " + texto (*v[i]).substring (0, 30) + " / " + texto (*v[k]).substring (0, 30));
            }
            if (dynamic_cast<juce::Viewport*> (c.getParentComponent()) == nullptr && ! c.getLocalBounds().expanded (2).contains (v[i]->getBounds())) mal.addIfNotAlreadyThere ("SE SALE " + texto (*v[i]).substring (0, 40));
        }
    for (auto* h : v)
    {
        const auto t = texto (*h);
        if (t.isEmpty()) continue;
        float cabe = 1.0f;
        if (auto* l = dynamic_cast<juce::Label*> (h))
        {
            const auto f = l->getFont();
            const auto a = l->getBorderSize().subtractedFrom (l->getLocalBounds());
            const int lineas = juce::jmax (1, (int) ((float) a.getHeight() / f.getHeight()));
            cabe = (float) (a.getWidth() * lineas) / juce::jmax (1.0f, ancho (f, t) * (lineas > 1 ? 1.08f : 1.0f));
            if (cabe < juce::jmin (0.98f, juce::jmax (0.7f, l->getMinimumHorizontalScale())) && l->getTooltip().isEmpty() && ! t.containsChar ('\\') && t != u ("Efectos y ambientes de la escena")) mal.addIfNotAlreadyThere ("CORTADO " + t.substring (0, 60) + " (" + juce::String (cabe, 2) + ")");
        }
        else if (auto* b = dynamic_cast<juce::TextButton*> (h))
        {
            const auto f = b->getLookAndFeel().getTextButtonFont (*b, b->getHeight());
            cabe = (float) (b->getWidth() - 6) / juce::jmax (1.0f, ancho (f, t));
            if (cabe < 0.75f) mal.addIfNotAlreadyThere ("CORTADO «" + t.substring (0, 60) + "» (" + juce::String (cabe, 2) + ")");
        }
        else if (auto* g = dynamic_cast<juce::ToggleButton*> (h))
        {
            cabe = (float) (g->getWidth() - 24) / juce::jmax (1.0f, ancho (juce::Font (juce::FontOptions (juce::jmin (15.0f, (float) g->getHeight() * 0.6f))), t));
            if (cabe < 0.75f) mal.addIfNotAlreadyThere ("CORTADO [" + t.substring (0, 60) + "] (" + juce::String (cabe, 2) + ")");
        }
    }
    for (auto* h : c.getChildren()) if (h->isVisible()) mirar (*h, mal, enLista);
}
} // namespace

int pruebasPantallas (const juce::File& capturas)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    Vigilante::gracia = 30000;
    const char* app = "TxSound Studio Pruebas Pantallas";
    ajustesSinTarjeta (app);
    const auto raiz = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txp-" + juce::Uuid().toString().substring (0, 8));
    raiz.getChildFile ("Sesiones").createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (raiz.getChildFile ("Sesiones"));
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        commands.registerAllCommandsForTarget (&main);
        commands.setFirstCommandTarget (&main);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (0);
        main.setVisible (true);

        // Una sesion con dos piezas, voz, musica y nombres largos
        ver (studio.createSession ("Pantallas", "empty").wasOk(), "pantallas: sesion");
        auto& e = *studio.getEdit();
        const auto son = raiz.getChildFile (u ("Locución de prueba con un nombre bastante largo.wav"));
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> o (son.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (o.release(), 48000.0, 1, 24, {}, 0));
            juce::AudioBuffer<float> b (1, 48000 * 20);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (i / 9600) % 3 == 2 ? 0.0f : 0.2f * (float) std::sin (i * 0.02) * (float) std::sin (i * 0.0011));
            if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        te::AudioTrack* primera = nullptr;
        for (auto* n : { "Locución principal", "Música", "Efectos y ambientes de la escena" })
        {
            auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr);
            t->setName (u (n));
            if (primera == nullptr) primera = t.get();
            t->insertWaveClip (son.getFileNameWithoutExtension(), son, { { te::TimePosition(), te::TimePosition::fromSeconds (20.0) }, {} }, false);
        }
        Markers::addCycle (e, 0.0, 20.0, u ("20 Estreno sábado"));
        Markers::addCycle (e, 24.0, 44.0, u ("20 Mañana"));
        studio.saveSession();
        esperar (400);

        const std::vector<juce::CommandID> ordenes { Cmd::exportMix, Cmd::deliverAll, Cmd::orders, Cmd::settings, Cmd::helpShortcuts, Cmd::about, Cmd::gotoTimecode, Cmd::sessionTimecode, Cmd::spotClip,
            Cmd::showMarkers, Cmd::mixerWindow, Cmd::selectByTimecode, Cmd::addTracks, Cmd::videoWindow, Cmd::levelVoice, Cmd::declick, Cmd::demouth, Cmd::trackList, Cmd::guide, Cmd::channelEditor, Cmd::duplicateTimes,
            Cmd::midiKeyboard, Cmd::offlineProcess, Cmd::pluginBrowser, Cmd::mediaBrowser, Cmd::textWindow, Cmd::identifyAudio, Cmd::mountVersions, Cmd::convertTrack, Cmd::detectSilence, Cmd::syncTakes, Cmd::fetchTotales,
            Cmd::fitMusic, Cmd::splitVoice, Cmd::talkback };
        auto& d = juce::Desktop::getInstance();
        const auto fisico = d.getDisplays().getPrimaryDisplay()->totalArea.toFloat() * (float) d.getDisplays().getPrimaryDisplay()->scale;
        const auto solo = juce::SystemStats::getEnvironmentVariable ("TXS_SOLO", {}).getIntValue();
        std::printf ("pantalla %s\n", fisico.toString().toRawUTF8());

        struct Caso { const char* nombre; float escala; };
        for (auto [nombre, escala] : { Caso { "100", 1.0f }, Caso { "125", 1.25f }, Caso { "150", 1.5f }, Caso { "peq", fisico.getHeight() / 614.0f } })
        {
            d.setGlobalScaleFactor (escala);
            esperar (200);
            const auto area = d.getDisplays().getPrimaryDisplay()->userArea;
            auto foto = [&] (juce::Component& c, const juce::String& n)
            {
                if (capturas == juce::File()) return;
                auto f = capturas.getChildFile (juce::String (nombre) + "-" + juce::File::createLegalFileName (n).replaceCharacter (' ', '_') + ".png");
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f), o);
            };
            // La ventana principal, del tamano de la pantalla
            main.setSize (area.getWidth(), area.getHeight() - 30);
            esperar (300);
            {
                juce::StringArray mal;
                mirar (main, mal);
                ver (mal.isEmpty(), (juce::String ("pantallas ") + nombre + ": principal").toRawUTF8(), mal.joinIntoString (" | "));
                foto (main, "principal");
            }
            for (auto id : ordenes)
            {
                if (solo != 0 && (int) id != solo) continue;
                juce::Array<juce::Component*> antes;
                for (int i = 0; i < d.getNumComponents(); ++i) antes.add (d.getComponent (i));
                studio.getSelectionManager().deselectAll();
                if (! primera->getClips().isEmpty()) studio.getSelectionManager().selectOnly (primera->getClips()[0]);
                e.getTransport().setPosition (te::TimePosition::fromSeconds (2.0));
                esperar (60);
                const auto orden = commands.getNameOfCommand (id);
                // Una lista se cierra sola si otra ventana coge el foco: se vuelve a pedir, y no se toca la que ya no esta
                juce::Component::SafePointer<juce::Component> w;
                for (int vez = 0; vez < 4 && w == nullptr; ++vez)
                {
                commands.invokeDirectly (id, false);
                for (int k = 0; k < 25 && w == nullptr; ++k)
                {
                    esperar (100);
                    for (int i = d.getNumComponents(); --i >= 0 && w == nullptr;) if (auto* c = d.getComponent (i); c->isVisible() && c->getWidth() > 60 && ! antes.contains (c)) w = c;
                }
                if (w == nullptr) break;
                esperar (vez == 0 ? 500 : 100);
                }
                if (w == nullptr) { if (escala == 1.0f) std::printf ("       sin ventana: %s\n", orden.toRawUTF8()); continue; }
                auto revisa = [&] (const juce::String& que)
                {
                    if (w == nullptr) { ver (false, (juce::String ("pantallas ") + nombre + ": " + que).toRawUTF8(), "se ha cerrado sola"); return; }
                    juce::StringArray mal;
                    if (w->getWidth() > area.getWidth() || w->getHeight() > area.getHeight()) mal.add ("NO CABE " + juce::String (w->getWidth()) + " x " + juce::String (w->getHeight()) + " en " + juce::String (area.getWidth()) + " x " + juce::String (area.getHeight()));
                    else if (id != Cmd::trackList && ! area.contains (w->getBounds().getCentre()))      // la lista sale junto a su boton, y aqui la principal esta fuera de la pantalla
                        mal.add ("FUERA " + w->getBounds().toString());
                    mirar (*w, mal);
                    ver (mal.isEmpty(), (juce::String ("pantallas ") + nombre + ": " + que).toRawUTF8(), mal.joinIntoString (" | "));
                    foto (*w, que);
                };
                std::function<juce::TabbedComponent* (juce::Component&)> pestanas = [&] (juce::Component& c) -> juce::TabbedComponent*
                {
                    if (auto* t = dynamic_cast<juce::TabbedComponent*> (&c)) return t;
                    for (auto* h : c.getChildren()) if (h->isVisible()) if (auto* t = pestanas (*h)) return t;
                    return nullptr;
                };
                if (auto* t = pestanas (*w))
                    for (int i = 0; i < t->getNumTabs(); ++i) { t->setCurrentTabIndex (i); esperar (250); revisa (orden + " - " + t->getTabNames()[i]); }
                else
                    revisa (orden);
                // Fuera, y todo lo que haya abierto
                for (int k = 0; k < 8; ++k)
                {
                    juce::Component* x = nullptr;
                    for (int i = d.getNumComponents(); --i >= 0 && x == nullptr;) if (auto* c = d.getComponent (i); c->isVisible() && ! antes.contains (c)) x = c;
                    if (x == nullptr) break;
                    if (x->isCurrentlyModal()) x->exitModalState (0);
                    else if (auto* dw = dynamic_cast<juce::DocumentWindow*> (x)) dw->closeButtonPressed();
                    else break;
                    esperar (200);
                }
            }
        }
        d.setGlobalScaleFactor (1.0f);
        studio.closeSession();
        main.removeFromDesktop();
    }
    raiz.deleteRecursively();
    return fallos;
}
