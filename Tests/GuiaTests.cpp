// Pruebas del Asistente guiado (0.41.0): rutas, pasos que se marcan solos y a que boton o menu lleva cada uno.
// «TxStudioUiTests guia [carpeta]»: aparte de las demas, con su propia ventana.
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/ClipGain.h"
#include "engine/Guide.h"
#include "engine/Markers.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/GuidePanel.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
juce::String t8 (const char* s) { return juce::String::fromUTF8 (s); }

template <typename C> C* dentro (juce::Component& raiz)
{
    for (auto h : raiz.getChildren())
    {
        if (auto c = dynamic_cast<C*> (h)) return c;
        if (auto c = dentro<C> (*h)) return c;
    }
    return nullptr;
}

/** Todas las combinaciones de respuestas de una ruta. */
std::vector<Guide::Progress> combinaciones (const Guide::Route& r)
{
    Guide::Progress p;
    p.route = r.id;
    std::vector<Guide::Progress> todas { p };
    for (auto& q : r.questions)
    {
        std::vector<Guide::Progress> mas;
        for (auto& a : todas) for (auto& o : q.options) { auto b = a; b.answers.set (q.id, o.id); mas.push_back (b); }
        todas = std::move (mas);
    }
    return todas;
}
}

int pruebasGuia (const juce::File& capturas)
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-guia-" + juce::Uuid().toString());
    dir.createDirectory();
    const char* nombre = "TxSound Studio Pruebas Guia";
    {
        te::PropertyStorage ajustes (nombre);
        ajustes.getPropertiesFile().clear();
        juce::XmlElement x ("DEVICESETUP");
        x.setAttribute ("deviceType", "Windows Audio");
        x.setAttribute ("audioOutputDeviceName", "");
        x.setAttribute ("audioInputDeviceName", "");
        ajustes.setXmlProperty (te::SettingID::audio_device_setup, x);
        ajustes.flushSettingsToDisk();
    }
    {
        StudioEngine studio (nombre);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;

        // Con su barra de menus, como la ventana de verdad
        struct Ventana : juce::DocumentWindow { Ventana() : DocumentWindow ("guia", juce::Colours::black, 0, false) {} };
        auto ventana = std::make_unique<Ventana>();
        ventana->setUsingNativeTitleBar (false);
        ventana->setTitleBarHeight (0);
        auto main = new MainComponent (studio, commands);
        ventana->setContentOwned (main, true);
        ventana->setMenuBar (main);
        ventana->setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), 3000, 1400, 860);
        ventana->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        ventana->setVisible (true);
        esperar (300);

        auto foto = [&] (const char* f)
        {
            if (capturas == juce::File()) return;
            auto file = capturas.getChildFile (f);
            file.deleteFile();
            juce::FileOutputStream o (file);
            juce::PNGImageFormat().writeImageToStream (ventana->createComponentSnapshot (ventana->getLocalBounds()), o);
        };
        auto cerrarAvisos = [] { for (int i = juce::ModalComponentManager::getInstance()->getNumModalComponents(); --i >= 0;)
                                     if (auto a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (i))) a->exitModalState (0); };

        // --- Los textos: todas las rutas con todas las respuestas
        HelpCatalog ayuda;
        const auto ids = ayuda.ids();
        juce::StringArray mal;
        int combinadas = 0;
        for (auto& r : Guide::routes())
        {
            if (Templates::find (r.templateId) == nullptr) mal.add (r.id + ": plantilla");
            for (auto& p : combinaciones (r))
            {
                ++combinadas;
                const auto pasos = p.steps();
                if (! p.isAnswered() || pasos.size() < 8 || ! p.loudness().isArray() || Templates::find (p.templateId()) == nullptr) mal.add (r.id + ": respuestas");
                if (pasos.empty() || pasos.front().done != "sesion" || pasos.back().id != "comprobar") mal.add (r.id + ": principio o final");
                juce::StringArray vistos;
                for (auto& s : pasos)
                {
                    const auto todo = s.title + s.text + s.why + s.track + s.done;
                    if (s.id.isEmpty() || vistos.contains (s.id)) mal.addIfNotAlreadyThere (r.id + ": repetido " + s.id);
                    vistos.add (s.id);
                    if (s.title.isEmpty() || ! s.text.endsWithChar ('.') || ! s.why.endsWithChar ('.') || todo.contains ("{") || todo.contains ("  ")) mal.addIfNotAlreadyThere (r.id + ": texto de " + s.id);
                    if (s.target.isNotEmpty() && ! ids.contains (s.target)) mal.addIfNotAlreadyThere (r.id + ": senala " + s.target);
                    if (s.command.isNotEmpty() && GuidePanel::commandFor (s.command) == 0) mal.addIfNotAlreadyThere (r.id + ": orden " + s.command);
                    if (s.view.isNotEmpty() && s.view != "edicion" && s.view != "mezcla") mal.addIfNotAlreadyThere (r.id + ": vista " + s.view);
                }
            }
        }
        ver (Guide::routes().size() == 5 && mal.isEmpty(), "las cinco rutas, con todas las respuestas, estan completas", juce::String (combinadas) + " " + mal.joinIntoString ("; "));

        // --- La pantalla de inicio
        auto guia = dentro<GuidePanel> (*main);
        auto inicio = dentro<StartScreen> (*main);
        ver (guia != nullptr && ! guia->isVisible() && inicio != nullptr, "cerrado hasta que se pide");
        inicio->onGuide();
        esperar (100);
        ver (guia->isShowing() && guia->getWidth() == GuidePanel::width && inicio->getRight() <= guia->getX(), "se abre a un lado, sin tapar nada");
        foto ("60-guia-inicio.png");
        guia->choose ("spot");
        esperar (50);
        foto ("61-guia-pregunta.png");
        guia->answer ("partida", "video");
        guia->answer ("voz", "grabar");
        guia->answer ("destino", "web");
        esperar (400);
        auto plantilla = dynamic_cast<juce::ComboBox*> (guia->pointingAt());
        ver (guia->getSteps().size() == 25 - 2 && plantilla != nullptr && plantilla->getText() == juce::String::fromUTF8 ("Spot o promo de TV"), "contestadas las preguntas, elige la plantilla y la senala", juce::String ((int) guia->getSteps().size()));
        foto ("62-guia-crear.png");

        // --- Al crear la sesion pasa al paso siguiente, con la sonoridad que se ha dicho
        ver (studio.createSession ("Guia", "spot", "25", 0).wasOk(), "crear la sesion");
        esperar (500);
        cerrarAvisos();
        esperar (100);
        auto e = studio.getEdit();
        ver (e != nullptr && guia->getProgress().step == 1 && std::abs (Templates::getLoudnessTarget (*e) + 14.0f) < 0.01f, "sigue en el paso 2, y la entrega va a -14 LUFS", juce::String (guia->getProgress().step) + ", " + juce::String (e != nullptr ? Templates::getLoudnessTarget (*e) : 0.0f));
        auto barra = ventana->getMenuBarComponent();
        ver (guia->pointingAt() != nullptr && guia->pointingAt()->getParentComponent() == barra && barra->getIndexOfChildComponent (guia->pointingAt()) == 0, "lo que solo esta en un menu, senala su nombre");
        foto ("63-guia-menu.png");

        // --- Cada paso, en cada ruta: lleva a algo que se ve
        juce::StringArray perdidos, sinMenu;
        int senalados = 0;
        for (auto& r : Guide::routes())
            for (auto& p : combinaciones (r))
            {
                guia->choose (r.id);
                for (auto& q : r.questions) guia->answer (q.id, p.answers[q.id]);
                for (int i = 0; i < (int) guia->getSteps().size(); ++i)
                {
                    const auto& s = guia->getSteps()[(size_t) i];
                    // La barra de sesiones recientes solo esta en la pantalla de inicio, y las dos primeras rutas llevan otra plantilla
                    if (s.target.startsWith ("start.") || (s.target.isEmpty() && s.command.isEmpty())) continue;
                    guia->go (i);
                    esperar (5);
                    ++senalados;
                    if (guia->pointingAt() == nullptr || ! guia->pointingAt()->isShowing()) perdidos.addIfNotAlreadyThere (s.id + " (" + s.target + s.command + ")");
                    if (const auto id = GuidePanel::commandFor (s.command))
                    {
                        bool esta = false;
                        for (int m = 0; m < main->getMenuBarNames().size() && ! esta; ++m)
                        {
                            const auto menu = main->getMenuForIndex (m, {});
                            for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();) esta = esta || it.getItem().itemID == id;
                        }
                        if (! esta) sinMenu.addIfNotAlreadyThere (s.command);
                    }
                }
            }
        ver (perdidos.isEmpty(), "todos los pasos llevan a un boton o a un menu que se ve", juce::String (senalados) + " " + perdidos.joinIntoString ("; "));
        ver (sinMenu.isEmpty(), "y sus ordenes estan en los menus", sinMenu.joinIntoString (", "));

        // --- Se marcan solos al hacerlos
        auto ir = [&] (const char* id)
        {
            for (int i = 0; i < (int) guia->getSteps().size(); ++i)
                if (guia->getSteps()[(size_t) i].id == id) { guia->go (i); esperar (300); return true; }
            return false;
        };
        guia->choose ("spot");
        guia->answer ("partida", "video");
        guia->answer ("voz", "grabar");
        guia->answer ("destino", "tv");
        auto voz = Guide::track (*e, t8 ("Locución")), musica = Guide::track (*e, t8 ("Música"));
        ver (voz != nullptr && musica != nullptr, "la plantilla tiene las pistas de las que habla");

        struct Caso { const char* paso; std::function<void()> hacer; };
        const auto wav = escribirSeno (dir.getChildFile ("seno.wav"));
        te::Clip::Ptr clip;
        const std::vector<Caso> casos {
            { "marcas", [&] { Markers::add (*e, 1.0); } },
            { "grabar", [&] { clip = voz->insertWaveClip ("v", wav, { { seg (1.0), seg (2.0) }, {} }, false).get(); } },
            { "fundidos", [&] { dynamic_cast<te::WaveAudioClip*> (clip.get())->setFadeIn (te::TimeDuration::fromSeconds (0.1)); } },
            { "nivelar", [&] { ClipGain::setRange (*clip, 0.0, 0.5, 3.0f); } },
            { "eqVoz", [&] { TrackHelpers::insertPluginAt (voz->pluginList, e->getPluginCache().createNewPlugin (BasicEq::xmlTypeName, {}), 0, false); } },
            { "compVoz", [&] { TrackHelpers::insertPluginAt (voz->pluginList, e->getPluginCache().createNewPlugin (BasicCompressor::xmlTypeName, {}), 1, false); } },
            { "musica", [&] { musica->insertWaveClip ("m", wav, { { seg (0.0), seg (1.0) }, {} }, false); } },
            { "exportar", [&] { Guide::exported (*e); } } };
        for (auto& c : casos)
        {
            const bool esta = ir (c.paso), antes = guia->isStepDone();
            c.hacer();
            esperar (600);
            ver (esta && ! antes && guia->isStepDone(), "se marca solo al hacerlo", c.paso);
            if (juce::String (c.paso) == "eqVoz") foto ("64-guia-hecho.png");
        }
        ver (ir ("grabar") && ! guia->isStepDone(), "volver a grabar pide una toma nueva");
        ver (ir ("musica") && guia->isStepDone(), "lo que ya estaba, sale hecho al llegar");
        foto ("65-guia-paso.png");

        // --- Se guarda con la sesion
        ir ("faders");
        const auto antes = guia->getProgress();
        const auto archivo = studio.getSessionFile();
        clip = nullptr;                         // sin clips sueltos: los suyos se van con la sesion
        studio.closeSession();
        esperar (200);
        ver (! guia->getProgress().isValid() && guia->pointingAt() == nullptr, "al cerrar la sesion vuelve al principio");
        studio.openSession (archivo);
        esperar (400);
        cerrarAvisos();
        ver (guia->getProgress().route == "spot" && guia->getProgress().step == antes.step && guia->getProgress().answers == antes.answers, "al volver a abrirla sigue donde estaba", juce::String (guia->getProgress().step));

        // --- Con la Mezcla en otra ventana tambien la encuentra
        commands.invokeDirectly (Cmd::mixerWindow, false);
        esperar (400);
        ir ("faders");
        ver (guia->pointingAt() != nullptr && ! ventana->isParentOf (guia->pointingAt()) && guia->pointingAt()->isShowing(), "con la Mezcla aparte, senala en su ventana");
        commands.invokeDirectly (Cmd::mixerWindow, false);
        esperar (300);

        // --- Cerrarlo
        commands.invokeDirectly (Cmd::guide, false);
        esperar (100);
        ver (! guia->isVisible() && guia->pointingAt() == nullptr, "F1 lo cierra, y deja de senalar");
        studio.closeSession();
        esperar (100);
        ventana->setMenuBar (nullptr);
        ventana.reset();
    }
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
