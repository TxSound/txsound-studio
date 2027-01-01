// «TxStudioUiTests fallos11 [parte]» (0.73.2): lo que se guarda de los plugins de la escucha, «Desde carpeta o zip» con todas las
// plantillas, el sitio de las ventanas con varios monitores, y la suma de los stems. Todo inventado.
#include "Tarjeta.h"
#include "engine/Delivery.h"
#include "engine/Monitor.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "engine/UserTemplates.h"
#include "ui/IntakePanel.h"
#include "ui/MainComponent.h"
#include "ui/WindowMemory.h"

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
template <class F> bool hasta (F f, int ms = 20000)
{
    for (int t = 0; t < ms; t += 25) { if (f()) return true; esperar (25); }
    return f();
}
juce::File carpeta (const char* n)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String (n) + juce::Uuid().toString());
    d.createDirectory();
    return d;
}

//==============================================================================
void escucha()
{
    const juce::File vst ("C:\\Program Files\\Common Files\\VST3\\TxSound EQ.vst3");
    if (! vst.exists()) { std::printf ("aviso: sin TxSound EQ instalado, la parte de la escucha no se prueba\n"); return; }

    const char* app = "TxSound Studio Pruebas Fallos Escucha";
    ajustesSinTarjeta (app);
    auto dir = carpeta ("txstudio-fallos-");
    // Solo lo de la escucha: Tracktion escribe ahi lo suyo (puertos MIDI...) cuando quiere
    auto ajustes = [&] { return te::PropertyStorage (app).getPropertiesFile().getFile().loadFileAsString().fromFirstOccurrenceOf ("name=\"txMonitorPlugins\"", false, false).upToFirstOccurrenceOf ("</VALUE>", false, false); };

    juce::String guardado;
    int mando = -1;
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        auto& pm = studio.getEngine().getPluginManager();
        juce::OwnedArray<juce::PluginDescription> hay;
        for (auto* f : pm.pluginFormatManager.getFormats()) if (f->getName() == "VST3") f->findAllTypesForFile (hay, vst.getFullPathName());
        ver (! hay.isEmpty(), "escucha: se encuentra el plugin de prueba");
        if (hay.isEmpty()) return;
        pm.knownPluginList.addType (*hay[0]);

        ver (studio.createSession ("Uno", "voz", "25", 0).wasOk(), "escucha: una sesion");
        const auto uno = studio.getSessionFile();
        auto instancia = [&] () -> juce::AudioPluginInstance*
        {
            auto* m = Monitor::of (*studio.getEdit());
            for (auto p : m->getPlugins()) if (auto* x = dynamic_cast<te::ExternalPlugin*> (p)) return x->getAudioPluginInstance();
            return nullptr;
        };
        auto pon = [&] (float v) { auto* q = instancia()->getParameters()[mando]; q->beginChangeGesture(); q->setValueNotifyingHost (v); q->endChangeGesture(); };
        auto lee = [&] { return instancia() != nullptr ? instancia()->getParameters()[mando]->getValue() : -1.0f; };

        auto* m = Monitor::of (*studio.getEdit());
        TrackHelpers::insertPluginAt (m->getPlugins(), studio.getEdit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *hay[0]), 0, true);
        ver (hasta ([&] { return instancia() != nullptr; }), "escucha: el plugin se abre");
        if (instancia() == nullptr) return;
        auto& ps = instancia()->getParameters();
        for (int i = 0; i < ps.size() && mando < 0; ++i) if (ps[i]->isAutomatable() && ! ps[i]->isDiscrete() && std::abs (ps[i]->getValue() - 0.3f) > 0.05f) mando = i;
        esperar (1500);

        // --- Cierre brusco: lo que hay en el disco al segundo y pico de cambiarlo, sin cerrar nada
        const auto antes = ajustes();
        pon (0.3f);
        ver (hasta ([&] { return ajustes() != antes; }, 4000), "escucha: un cambio se guarda solo, sin cerrar nada");
        const auto medio = ajustes();
        juce::Timer::callAfterDelay (1, [] {});
        esperar (2500);
        ver (ajustes() == medio, "escucha: y sin cambios no se escribe mas");

        // --- Cambiar de sesion justo despues de tocarlo
        pon (0.7f);
        ver (studio.createSession ("Dos", "voz", "25", 0).wasOk() && hasta ([&] { return instancia() != nullptr; }), "escucha: otra sesion");
        ver (std::abs (lee() - 0.7f) < 0.02f, "escucha: lleva el ultimo ajuste, no el de antes", juce::String (lee(), 3));
        ver (studio.openSession (uno).wasOk() && hasta ([&] { return instancia() != nullptr; }) && std::abs (lee() - 0.7f) < 0.02f, "escucha: y al volver a la primera", juce::String (lee(), 3));

        // --- Un preset entero, y cerrar
        auto* i = instancia();
        juce::MemoryBlock preset;
        pon (0.45f);
        esperar (100);
        i->getStateInformation (preset);
        pon (0.9f);
        esperar (1600);
        i->setStateInformation (preset.getData(), (int) preset.getSize());
        i->updateHostDisplay();
        esperar (100);
        ver (std::abs (lee() - 0.45f) < 0.02f, "escucha: el preset entra", juce::String (lee(), 3));
        studio.closeSession();
    }
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        ver (studio.createSession ("Tres", "voz", "25", 0).wasOk(), "escucha: Studio otra vez");
        float v = -1.0f;
        hasta ([&]
        {
            for (auto p : Monitor::of (*studio.getEdit())->getPlugins())
                if (auto* x = dynamic_cast<te::ExternalPlugin*> (p); x != nullptr && x->getAudioPluginInstance() != nullptr) v = x->getAudioPluginInstance()->getParameters()[mando]->getValue();
            return v >= 0.0f;
        });
        ver (std::abs (v - 0.45f) < 0.02f, "escucha: al abrir Studio, el preset sigue", juce::String (v, 3));
    }
    dir.deleteRecursively();
}

//==============================================================================
void plantillas()
{
    const char* app = "TxSound Studio Pruebas Fallos Plantillas";
    ajustesSinTarjeta (app);
    auto dir = carpeta ("txstudio-fallosp-");
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    auto material = dir.getChildFile ("Trabajo");
    int k = 0;
    for (auto* n : { "Voz en off.wav", "Total entrevista.wav", "Efecto puerta.wav", "Musica fondo.wav", "Kick In.wav", "Ambiente calle.wav" })
        escribir (material.getChildFile (n), 2.0, [f = 500.0 + 300.0 * ++k] (double t) { return 0.2f * (float) std::sin (t * f); });

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir.getChildFile ("Sesiones"));
        dir.getChildFile ("Sesiones").createDirectory();
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        Intake::Contents c;
        ver (Intake::look (material, c).wasOk() && c.audios.size() == 6, "plantillas: el material");

        auto trae = [&] (const juce::String& id, const juce::String& nombre)
        {
            juce::String resumen;
            IntakeUi::Hooks h;
            h.onDone = [&] (const juce::String& s) { resumen = s; };
            ver (studio.createSession (nombre, id, "25", 0).wasOk(), ("plantillas: sesion con " + id).toRawUTF8());
            juce::StringArray antes;
            for (auto* t : te::getAudioTracks (*studio.getEdit())) antes.add (t->getName());
            IntakeUi::bring (ctx, c, "General", h);
            ver (hasta ([&] { return resumen.isNotEmpty(); }), ("plantillas: termina con " + id).toRawUTF8(), resumen);
            return antes;
        };

        for (auto& t : Templates::getAll())
        {
            const auto antes = trae (t.id, "P " + t.id);
            juce::StringArray nuevas, donde, promo;
            int clips = 0;
            for (auto* x : te::getAudioTracks (*studio.getEdit()))
            {
                const auto n = x->getName();
                if (! antes.contains (n)) nuevas.add (n);
                if (! antes.contains (n) && juce::StringArray { "Totales", u ("Locución"), "Loc referencia", "Efectos", u ("Música") }.contains (n.trimCharactersAtEnd ("0123456789 ")) && ! antes.contains (n.trimCharactersAtEnd ("0123456789 ") + " 1")) promo.add (n);
                for (auto* cl : x->getClips()) { donde.add (cl->getName() + " > " + n); ++clips; }
            }
            std::printf ("      %s: %s\n", t.id.toRawUTF8(), donde.joinIntoString (" | ").toRawUTF8());
            ver (clips == 6, ("plantillas: entran los seis con " + t.id).toRawUTF8(), juce::String (clips));
            ver (promo.isEmpty() || t.id == "spot" || t.id == "cuna", ("plantillas: sin pistas de promo que no tenga " + t.id).toRawUTF8(), promo.joinIntoString (", "));
            auto va = [&] (const char* clip, const char* pista) { return donde.contains (u (clip) + " > " + u (pista)); };
            if (t.id == "podcast")    ver (va ("Voz en off", "Voz 1") && va ("Musica fondo", "Música 1") && va ("Efecto puerta", "Efectos 2"), "plantillas: podcast, cada cosa en lo suyo");
            if (t.id == "documental") ver (va ("Voz en off", "Narración") && va ("Ambiente calle", "Ambientes") && va ("Musica fondo", "Música 1") && va ("Total entrevista", "Entrevista 1"), "plantillas: documental, cada cosa en lo suyo");
            if (t.id == "mezcla")     ver (va ("Kick In", "Bombo in"), "plantillas: mezcla, el bombo en Bombo in");
            if (t.id == "vacia")      ver (nuevas.size() == 6, "plantillas: vacia, una por archivo y con su nombre", nuevas.joinIntoString (", "));
            if (t.id == "spot")       ver (va ("Voz en off", "Locución") && va ("Total entrevista", "Totales") && va ("Ambiente calle", "Efectos"), "plantillas: la promo, como siempre");
        }

        // --- Una propia hecha desde la vacia
        studio.createSession ("Base", "vacia", "25", 0);
        for (auto* n : { "Voces", "Ruidos" }) TrackHelpers::addAudioTrack (*studio.getEdit(), true, n);
        ver (UserTemplates::saveSession (*studio.getEdit(), "Mi trabajo", "Rara").wasOk(), "plantillas: una propia");
        trae ("perfil:Mi trabajo/Rara", "Con la propia");
        juce::StringArray todas;
        for (auto* x : te::getAudioTracks (*studio.getEdit())) todas.add (x->getName());
        ver (! todas.contains ("Totales") && ! todas.contains (u ("Locución")) && todas.contains ("Voces"), "plantillas: la propia, sin pistas de promo", todas.joinIntoString (", "));

        // --- Exportar: las generales siempre, con y sin las del perfil
        const auto gen = UserTemplates::generalExports();
        juce::StringArray faltan;
        bool bien = gen.size() >= 5;
        for (auto& g : gen) bien = bien && g.isGeneral() && UserTemplates::loadExport (*studio.getEdit(), g, faltan).size() == 1;
        Exporter::Job j;
        ver (bien && faltan.isEmpty() && UserTemplates::saveExport (*studio.getEdit(), { j }, "Mi trabajo", "Una").wasOk() && UserTemplates::exports().size() == 1 && UserTemplates::generalExports().size() == gen.size(), "exportar: las generales salen ademas de la del perfil");
        ver (UserTemplates::loadExport (*studio.getEdit(), gen[0], faltan)[0].lufs == -23.0f, "exportar: y cargan lo suyo");
        Delivery::Template d;
        ver (Delivery::save (d, "Mi trabajo", "La mia").wasOk() && Delivery::templates().size() == 3, "entrega: las dos generales y la del perfil");
    }
    WorkProfile::setRootForTests ({});
    dir.deleteRecursively();
}

//==============================================================================
void ventanas()
{
    using namespace WindowMemory;
    // Cuatro monitores, el principal con otra escala y dos a la izquierda y arriba
    const std::vector<Screen> cuatro {
        { { 0, 0, 3840, 2160 }, { 0, 0, 2560, 1440 }, { 0, 0, 2560, 1400 }, 1.5, true },
        { { -1920, 0, 1920, 1080 }, { -1920, 0, 1920, 1080 }, { -1920, 0, 1920, 1040 }, 1.0, false },
        { { 3840, 0, 1920, 1080 }, { 2560, 0, 1920, 1080 }, { 2560, 0, 1920, 1040 }, 1.0, false },
        { { 0, -1080, 1920, 1080 }, { 0, -1080, 1920, 1080 }, { 0, -1080, 1920, 1040 }, 1.0, false } };
    const std::vector<Screen> uno { cuatro[0] };

    bool exact = false, todas = true;
    for (auto b : { juce::Rectangle<int> (-1800, 100, 900, 600), { 300, 200, 1200, 800 }, { 2700, 90, 800, 500 }, { 200, -900, 1000, 700 }, { -1950, 40, 900, 600 } })
        for (bool max : { false, true })
        {
            const auto p = describe (b, max, cuatro);
            const auto q = Place::parse (p.toString());
            todas = todas && q && *q == p && resolve (*q, cuatro, exact) == b && exact;
        }
    ver (todas, "ventanas: ida y vuelta en los cuatro, con coordenadas negativas y distinta escala");

    const auto izquierda = describe ({ -1800, 100, 900, 600 }, false, cuatro);
    const auto r = resolve (izquierda, uno, exact);
    ver (! exact && uno[0].user.contains (r) && r.getY() >= 32, "ventanas: si su monitor no esta, entera en el principal", r.toString());
    ver (layoutOf (cuatro) != layoutOf (uno) && layoutOf (cuatro) == layoutOf ({ cuatro[3], cuatro[1], cuatro[0], cuatro[2] }), "ventanas: el juego de monitores, sin importar el orden");

    auto dir = carpeta ("txstudio-fallosv-");
    juce::PropertiesFile::Options o;
    juce::PropertiesFile props (dir.getChildFile ("ajustes.xml"), o);
    setScreensForTests (cuatro);
    props.setValue ("viejo", "fs -1209 246 464 281");
    const auto v = load (props, "nueva", "viejo", cuatro);
    ver (v && v->maximised && v->screen == cuatro[1].pixels && v->window.getWidth() > 900, "ventanas: lee lo de antes, y arregla el tamano de sello");

    {
        // Una ventana de verdad, fuera de la vista, con los monitores de mentira
        struct V : juce::DocumentWindow { V() : DocumentWindow ("Prueba", juce::Colours::black, allButtons, false) { setResizable (true, false); addToDesktop (juce::ComponentPeer::windowIsTemporary); } };
        V w;
        w.setBounds (100, 100, 500, 400);
        auto k = std::make_unique<WindowKeeper> (w, props, "v", "");
        ver (! k->restore(), "ventanas: la primera vez, donde la ponga Studio");
        w.setVisible (true);
        k->look(); k->look();
        ver (! props.containsKey ("v"), "ventanas: y eso no se guarda: no la ha puesto el usuario");
        const juce::Rectangle<int> sitio (-1700, 120, 800, 500);
        w.setBounds (sitio);
        k->look(); k->look();
        ver (props.containsKey ("v"), "ventanas: al moverla, si");

        // Se apagan tres monitores: Windows la lleva al principal. Vuelven, y vuelve ella
        setScreensForTests (uno);
        w.setBounds (50, 60, 800, 500);
        for (int i = 0; i < 4; ++i) k->look();
        setScreensForTests (cuatro);
        for (int i = 0; i < 3; ++i) k->look();
        ver (w.getBounds() == sitio, "ventanas: con los monitores de vuelta, a su sitio", w.getBounds().toString());

        k.reset();
        w.setBounds (100, 100, 500, 400);
        k = std::make_unique<WindowKeeper> (w, props, "v", "");
        ver (k->restore() && w.getBounds() == sitio, "ventanas: al abrir otra vez, tambien", w.getBounds().toString());
        bool parada = true;
        k->isPaused = [&] { return parada; };
        w.setBounds (0, 0, 1900, 1000);
        for (int i = 0; i < 4; ++i) k->look();
        ver (k->normalBounds() == sitio, "ventanas: a pantalla completa no se pierde la de antes");
        parada = false;
        w.setBounds (sitio);
        k.reset();
    }
    setScreensForTests ({});

    // --- Cuales estaban abiertas
    const char* app = "TxSound Studio Pruebas Fallos Ventanas";
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        auto abierta = [&] (juce::CommandID id) { juce::ApplicationCommandInfo i (id); commands.getFirstCommandTarget (id)->getCommandInfo (id, i); return (i.flags & juce::ApplicationCommandInfo::isTicked) != 0; };
        auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
        juce::File sesion;
        {
            MainComponent main (studio, commands);
            studio.createSession ("Una", "voz", "25", 0);
            sesion = studio.getSessionFile();
            esperar (500);
            for (auto id : { Cmd::textWindow, Cmd::mediaBrowser, Cmd::channelEditor }) commands.invokeDirectly (id, false);
            esperar (200);
            ver (abierta (Cmd::textWindow) && abierta (Cmd::mediaBrowser), "abiertas: se abren", ajustes.getValue ("txOpenWindows"));
            studio.createSession ("Dos", "voz", "25", 0);
            esperar (600);
            ver (abierta (Cmd::textWindow) && abierta (Cmd::mediaBrowser) && abierta (Cmd::channelEditor), "abiertas: al cambiar de sesion, las mismas", ajustes.getValue ("txOpenWindows"));
            commands.invokeDirectly (Cmd::mediaBrowser, false);
            esperar (200);
            studio.closeSession();
            esperar (400);
        }
        MainComponent main (studio, commands);
        studio.openSession (sesion);
        esperar (700);
        ver (abierta (Cmd::textWindow) && abierta (Cmd::channelEditor) && ! abierta (Cmd::mediaBrowser), "abiertas: al abrir Studio, las que quedaron", ajustes.getValue ("txOpenWindows"));
    }
    dir.deleteRecursively();
}

//==============================================================================
void entrega()
{
    auto dir = carpeta ("txstudio-fallose-");
    auto a = [] (double t) { return 0.2f * (float) std::sin (t * 3000.0); };
    auto b = [] (double t) { return 0.15f * (float) std::sin (t * 1100.0 + 0.4); };
    const auto sa = escribir (dir.getChildFile ("a.wav"), 4.0, a), sb = escribir (dir.getChildFile ("b.wav"), 4.0, b);
    const auto igual = escribir (dir.getChildFile ("igual.wav"), 4.0, [&] (double t) { return a (t) + b (t); });
    const auto ruido = escribir (dir.getChildFile ("ruido.wav"), 4.0, [&] (double t) { return a (t) + b (t) + 0.0005f * (float) std::sin (t * 9000.0); });
    const auto master = escribir (dir.getChildFile ("master.wav"), 4.0, [&] (double t) { return (a (t) + b (t)) * (t >= 2.0 && t < 2.5 ? 0.5f : 1.0f); });
    const auto x = Delivery::compareStems (igual, { sa, sb }), y = Delivery::compareStems (ruido, { sa, sb }), z = Delivery::compareStems (master, { sa, sb });
    ver (x.checked && x.same(), "stems: suman igual", juce::String (x.residueDb, 1));
    ver (y.checked && y.same(), "stems: lo que no llega a -60 dB no cuenta", juce::String (y.residueDb, 1));
    ver (z.checked && ! z.same() && std::abs (z.worstDb - 6.02f) < 0.1f && std::abs (z.at - 2.0) < 0.5, "stems: dice cuanto y donde", juce::String (z.worstDb, 2) + " dB en " + juce::String (z.at, 2));
    ver (! Delivery::compareStems (dir.getChildFile ("nada.wav"), { sa }).checked && ! Delivery::compareStems (igual, {}).checked, "stems: sin mezcla o sin stems, no dice nada");
    dir.deleteRecursively();
}
} // namespace

int pruebasFallos11 (const juce::String& parte)
{
    auto toca = [&] (const char* n) { return parte.isEmpty() || parte == n; };
    if (toca ("escucha"))    escucha();
    if (toca ("plantillas")) plantillas();
    if (toca ("ventanas"))   ventanas();
    if (toca ("entrega"))    entrega();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
