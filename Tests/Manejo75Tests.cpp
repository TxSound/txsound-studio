// «TxStudioUiTests manejo75 [parte]» (0.75): salir sin guardar, cursor, flechas, pistas nuevas, Intro y Esc, panorama, seleccionar todo,
// «Solo escucha» en el Master, que textos salen en la imagen, los atajos de Ableton y los micros de la misma toma. Todo inventado.
#include "Tarjeta.h"
#include "engine/Autosave.h"
#include "engine/ClipGain.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/ListenOnly.h"
#include "engine/SameTake.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/MainKey.h"
#include "ui/Notice.h"
#include "ui/PanText.h"
#include "ui/SyncPanel.h"
#include "Vigilante.h"

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
juce::File carpeta (const char* n)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String (n) + juce::Uuid().toString());
    d.createDirectory();
    return d;
}
juce::Component* conAyuda (juce::Component& c, const juce::String& id)
{
    for (auto* k : c.getChildren())
    {
        if (HelpCatalog::isTagged (*k, id)) return k;
        if (auto* x = conAyuda (*k, id)) return x;
    }
    return nullptr;
}
EditView* edicionDe (juce::Component& c)
{
    for (auto* k : c.getChildren())
    {
        if (auto* v = dynamic_cast<EditView*> (k)) return v;
        if (auto* x = edicionDe (*k)) return x;
    }
    return nullptr;
}
juce::MouseEvent raton (juce::Component& c, juce::Point<float> p, juce::Point<float> desde, int clics = 1)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0, 0, 0, 0, 0, &c, &c, t, desde, t, clics, p != desde };
}
/** La pregunta que hay en pantalla: pulsa el boton con ese texto. */
bool pulsa (const juce::String& texto)
{
    auto* w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
    if (w == nullptr) return false;
    for (auto* k : w->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == texto) { b->triggerClick(); esperar (150); return true; }
    return false;
}
bool pregunta()                     { return dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()) != nullptr; }

struct Sala
{
    Sala (const char* app) : nombre (app)
    {
        ajustesSinTarjeta (app);
        studio = std::make_unique<StudioEngine> (app);
        studio->setSessionsFolder (dir);
        main = std::make_unique<MainComponent> (*studio, commands);
        main->setBounds (-6000, 9000, 1400, 860);
        main->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main->setVisible (true);
    }
    ~Sala() { studio->closeSession(); main.reset(); studio.reset(); dir.deleteRecursively(); }
    te::Edit& e()                   { return *studio->getEdit(); }
    te::AudioTrack* pista (int i)   { return te::getAudioTracks (e())[i]; }
    void orden (juce::CommandID c)  { commands.invokeDirectly (c, false); esperar (60); }
    juce::String nombres()          { juce::StringArray r; for (auto* t : te::getAudioTracks (e())) r.add (t->getName()); return r.joinIntoString (","); }

    juce::String nombre;
    juce::File dir = carpeta ("txstudio-manejo-");
    juce::ApplicationCommandManager commands;
    std::unique_ptr<StudioEngine> studio;
    std::unique_ptr<MainComponent> main;
};

//==============================================================================
void sesion()
{
    Sala s ("TxSound Studio Pruebas Manejo Sesion");
    auto& st = *s.studio;
    ver (st.createSession ("Uno", "voz", "25", 0).wasOk(), "salir: una sesion");
    const auto uno = st.getSessionFile();
    esperar (900);
    ver (! st.hasUnsaved(), "salir: recien creada, nada sin guardar");
    st.closeSession();
    st.openSession (uno);
    esperar (900);
    ver (! st.hasUnsaved(), "salir: recien abierta, tampoco");
    s.orden (Cmd::closeSession);
    ver (st.getEdit() == nullptr && ! pregunta(), "salir: sin cambios, cierra sin preguntar");

    auto cambia = [&] (const char* n) { st.openSession (uno); esperar (500); s.e().getUndoManager().beginNewTransaction(); s.pista (0)->setName (n); esperar (60); };
    auto enDisco = [&] (const char* n) { return uno.loadFileAsString().contains (n); };

    cambia ("Cambio A");
    s.orden (Cmd::closeSession);
    ver (pregunta() && pulsa ("Cancelar") && st.getEdit() != nullptr && ! enDisco ("Cambio A"), "salir: con cambios pregunta, y Cancelar no toca nada");
    s.orden (Cmd::closeSession);
    ver (pulsa ("No guardar") && st.getEdit() == nullptr && ! enDisco ("Cambio A"), "salir: No guardar deja el archivo como estaba");
    const auto copias = Autosave::copies (uno);
    ver (! copias.empty() && copias.front().file.loadFileAsString().contains ("Cambio A") && ! Autosave::pending (uno), "salir: y lo de ahora queda en la ultima copia automatica");

    cambia ("Cambio B");
    s.orden (Cmd::closeSession);
    ver (pulsa ("Guardar") && st.getEdit() == nullptr && enDisco ("Cambio B"), "salir: Guardar guarda");

    cambia ("Cambio C");
    int fuera = 0;
    s.main->askToQuit ([&] { ++fuera; });
    esperar (60);
    ver (pulsa ("Cancelar") && fuera == 0 && st.getEdit() != nullptr, "cerrar Studio: Cancelar lo deja abierto");
    s.main->askToQuit ([&] { ++fuera; });
    esperar (60);
    ver (pulsa ("No guardar") && fuera == 1 && ! enDisco ("Cambio C"), "cerrar Studio: No guardar sale sin guardar");
    cambia ("Cambio D");
    s.main->askToQuit ([&] { ++fuera; });
    esperar (60);
    ver (pulsa ("Guardar") && fuera == 2 && enDisco ("Cambio D"), "cerrar Studio: Guardar guarda y sale");
}

//==============================================================================
void edicion()
{
    Sala s ("TxSound Studio Pruebas Manejo Edicion");
    s.studio->createSession ("Uno", "vacia", "25", 0);
    esperar (300);
    auto& e = s.e();
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
    for (auto* n : { "A", "B", "C" }) TrackHelpers::addAudioTrack (e, false, n);
    auto& vista = *edicionDe (*s.main);
    esperar (200);

    // --- Pistas nuevas
    vista.selectTrack (s.pista (0));
    s.orden (Cmd::addMonoTrack);
    ver (te::getAudioTracks (e).size() == 4 && vista.getSelectedTrack() == s.pista (1) && s.pista (0)->getName() == "A" && s.pista (2)->getName() == "B", "pistas: la nueva, justo debajo de la elegida", s.nombres());
    vista.selectTrack (nullptr);
    s.orden (Cmd::addStereoTrack);
    ver (vista.getSelectedTrack() == te::getAudioTracks (e).getLast(), "pistas: sin elegida, al final", s.nombres());
    auto* f = Folders::add (e, "Carpeta");
    Folders::moveInto (*s.pista (0), f);
    auto* a = [&] { for (auto* t : te::getAudioTracks (e)) if (t->getName() == "A") return t; return (te::AudioTrack*) nullptr; }();
    esperar (100);
    vista.selectTrack (a);
    s.orden (Cmd::addMonoTrack);
    ver (Folders::parentOf (*vista.getSelectedTrack()) == f && vista.getSelectedTrack()->getOutput().getDestinationTrack() == f, "pistas: dentro de la carpeta de la elegida, y sale por ella");
    vista.selectTrack (f);
    s.orden (Cmd::addGroupTrack);
    ver (Folders::parentOf (*vista.getSelectedTrack()) == nullptr && te::getAudioTracks (e).indexOf (vista.getSelectedTrack()) == te::getAudioTracks (e).indexOf (f) + 1 + Folders::contents (*f).size(), "pistas: con una carpeta elegida, debajo de lo que lleva dentro", s.nombres());
    e.getUndoManager().undo();
    esperar (50);

    // --- Flechas
    vista.selectTrack (s.pista (0));
    for (int i = 0; i < 3; ++i) s.orden (Cmd::trackDown);
    ver (vista.getSelectedTrack() == s.pista (3), "flechas: abajo, tres veces");
    s.orden (Cmd::trackUp);
    ver (vista.getSelectedTrack() == s.pista (2), "flechas: arriba");
    for (int i = 0; i < 30; ++i) s.commands.invokeDirectly (Cmd::trackUp, false);
    ver (vista.getSelectedTrack() == s.pista (0), "flechas: en la primera se queda");

    // --- Seleccionar todo
    const auto wav = escribir (s.dir.getChildFile ("x.wav"), 1.0, [] (double t) { return 0.2f * (float) std::sin (t * 2000.0); });
    for (int i = 0; i < 3; ++i) s.pista (i + 1)->insertWaveClip ("x", wav, { zona (i, i + 1.0), {} }, false);
    s.orden (Cmd::selectAll);
    int clips = 0;
    for (auto* t : te::getAudioTracks (e)) clips += t->getClips().size();
    ver (clips == 3 && s.studio->getSelectionManager().getItemsOfType<te::Clip>().size() == 3, "todo: los clips de la sesion");

    // --- El cursor, por su triangulo
    auto* regla = conAyuda (*s.main, "edit.ruler");
    ver (regla != nullptr, "cursor: la regla");
    if (regla != nullptr)
    {
        auto& tr = e.getTransport();
        tr.setPosition (seg (2.0));
        tr.setLoopRange (zona (0.0, 1.0));
        const float y = (float) regla->getHeight() - 4.0f;
        float x = 0.0f;
        // Donde esta el triangulo: se busca con el raton, por el cursor que ensena
        for (float k = 0.0f; k < (float) regla->getWidth(); k += 1.0f) { regla->mouseMove (raton (*regla, { k, y }, { k, y })); if (regla->getMouseCursor() == juce::MouseCursor::LeftRightResizeCursor) { x = k + 8.0f; break; } }
        ver (x > 0.0f, "cursor: el triangulo se puede coger");
        regla->mouseDown (raton (*regla, { x, y }, { x, y }));
        ver (std::abs (tr.getPosition().inSeconds() - 2.0) < 1.0e-6, "cursor: al cogerlo no salta");
        regla->mouseDrag (raton (*regla, { x + 60.0f, y }, { x, y }));
        regla->mouseDrag (raton (*regla, { x + 120.0f, y }, { x, y }));
        regla->mouseUp (raton (*regla, { x + 120.0f, y }, { x, y }));
        const double t = tr.getPosition().inSeconds();
        ver (t > 2.1 && std::abs (tr.getLoopRange().getEnd().inSeconds() - 1.0) < 1.0e-6, "cursor: se mueve con el raton, sin tocar el ciclo", juce::String (t, 3));
    }
}

//==============================================================================
void teclas()
{
    // --- Panorama
    struct C { const char* t; double v; };
    bool bien = true;
    for (auto c : { C { "L30", -0.3 }, { "R30", 0.3 }, { "C", 0.0 }, { "-30", -0.3 }, { "30", 0.3 }, { "l 100", -1.0 }, { "30R", 0.3 }, { "I50", -0.5 }, { "d 20", 0.2 }, { "+15", 0.15 }, { "0", 0.0 }, { "500", 1.0 }, { "12,5", 0.125 } })
    { const auto v = PanText::read (c.t); if (! v || std::abs (*v - c.v) > 1.0e-9) { bien = false; std::printf ("      %s -> %s\n", c.t, v ? juce::String (*v).toRawUTF8() : "nada"); } }
    ver (bien && ! PanText::read ("") && ! PanText::read ("hola") && ! PanText::read ("L") && ! PanText::read ("3.3.3") && ! PanText::read ("--3"), "panorama: entiende lo que se escribe, y lo que no, no lo pone");
    for (int i = -100; i <= 100; ++i) bien = bien && PanText::read (PanText::write (i / 100.0)) && std::abs (*PanText::read (PanText::write (i / 100.0)) - i / 100.0) < 1.0e-9;
    ver (bien, "panorama: lo que ensena la barra se puede volver a escribir");

    // --- Atajos
    for (auto& id : Shortcuts::getProfileIds())
        ver (Shortcuts::findClashes (id).isEmpty() && Shortcuts::commandFor (id, juce::KeyPress (juce::KeyPress::upKey)) == Cmd::trackUp && Shortcuts::commandFor (id, juce::KeyPress (juce::KeyPress::downKey)) == Cmd::trackDown
               && Shortcuts::commandFor (id, juce::KeyPress ('a', juce::ModifierKeys::ctrlModifier, 0)) == Cmd::selectAll, ("atajos: flechas y Ctrl+A, sin choques, en " + id).toRawUTF8(), Shortcuts::findClashes (id).joinIntoString (", "));
    auto de = [] (juce::juce_wchar k, int m) { return Shortcuts::commandFor ("ableton", juce::KeyPress ((int) k, juce::ModifierKeys (m), 0)); };
    using M = juce::ModifierKeys;
    ver (Shortcuts::getProfileIds().contains ("ableton") && Shortcuts::commandFor ("ableton", juce::KeyPress (juce::KeyPress::F9Key)) == Cmd::record && de ('e', M::ctrlModifier) == Cmd::split && de ('l', M::ctrlModifier) == Cmd::toggleLoop
           && de ('r', M::ctrlModifier | M::shiftModifier) == Cmd::exportMix && de ('o', 0) == Cmd::toggleClick && de ('a', 0) == Cmd::toggleAutoLanes, "atajos: los de Ableton");

    // --- Intro y Esc
    Sala s ("TxSound Studio Pruebas Manejo Teclas");
    const juce::KeyPress intro (juce::KeyPress::returnKey), esc (juce::KeyPress::escapeKey);
    struct Panel : juce::Component
    {
        Panel() { for (juce::Component* c : std::initializer_list<juce::Component*> { &ok, &no, &una, &varias }) { addAndMakeVisible (c); c->setBounds (0, 0, 50, 20); } varias.setMultiLine (true); varias.setReturnKeyStartsNewLine (true); ok.onClick = [this] { ++si; }; no.onClick = [this] { ++fuera; }; MainKey::accept (ok); MainKey::cancel (no); setSize (200, 100); }
        juce::TextButton ok { "Vale" }, no { "No" };
        juce::TextEditor una, varias;
        int si = 0, fuera = 0;
    } p;
    p.addToDesktop (juce::ComponentPeer::windowIsTemporary);
    p.setTopLeftPosition (-6000, 9000);
    p.setVisible (true);
    esperar (50);
    ver (MainKey::press (p, intro) && MainKey::press (p, esc) && (esperar (50), p.si == 1 && p.fuera == 1), "Intro: el boton principal; Esc: cancelar");
    p.una.grabKeyboardFocus();
    ver (MainKey::press (p, intro) && (esperar (50), p.si == 2), "Intro: tambien escribiendo en un campo de una linea");
    p.varias.grabKeyboardFocus();
    if (juce::Component::getCurrentlyFocusedComponent() == &p.varias) ver (! MainKey::press (p, intro), "Intro: en un texto de varias lineas, cambia de linea");
    p.ok.setEnabled (false);
    p.una.grabKeyboardFocus();
    ver (! MainKey::press (p, intro), "Intro: con el boton apagado, nada");
    p.ok.setEnabled (true);
    MainKey::accept (p.ok, false);
    ver (! MainKey::press (p, intro) && p.si == 2, "Intro: si va a sobrescribir, hay que pulsarlo");
    p.setVisible (false);

    int borrado = 0;
    txs::danger ("Borrar", "Algo", "Borrar", nullptr, [&] { ++borrado; });
    esperar (50);
    auto* w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
    ver (w != nullptr && static_cast<juce::Component&> (*w).keyPressed (intro) && (esperar (150), borrado == 0) && ! pregunta(), "Intro: en lo que borra, cancela");
    txs::danger ("Borrar", "Algo", "Borrar", nullptr, [&] { ++borrado; });
    esperar (50);
    ver (pulsa ("Borrar") && borrado == 1, "  y pulsando, borra");

    // Las preguntas de tres botones tambien tienen principal
    int tres = -1;
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Tres").withMessage ("x").withButton ("Uno").withButton ("Dos").withButton ("Tres"), [&] (int r) { tres = r; });
    esperar (50);
    w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
    ver (w != nullptr && static_cast<juce::Component&> (*w).keyPressed (intro) && (esperar (150), tres == 1), "Intro: en una pregunta de tres botones, el primero", juce::String (tres));
}

//==============================================================================
void escucha()
{
    Sala s ("TxSound Studio Pruebas Manejo Escucha");
    s.studio->createSession ("Uno", "vacia", "25", 0);
    esperar (300);
    auto& e = s.e();
    const auto wav = escribir (s.dir.getChildFile ("x.wav"), 2.0, [] (double t) { return 0.25f * (float) std::sin (t * 2764.6); });
    auto* t = TrackHelpers::addAudioTrack (e, false, "A");
    t->insertWaveClip ("x", wav, { zona (0.0, 2.0), {} }, false);
    const auto sin = nivel (mezcla (e, s.dir.getChildFile ("sin.wav"), 0.0, 2.0), 0.5, 1.5);

    auto& master = e.getMasterPluginList();
    auto p = e.getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {});
    ver (p != nullptr, "solo escucha: un plugin en el Master");
    if (p == nullptr) return;
    TrackHelpers::insertPluginAt (master, p, 0, true);
    dynamic_cast<te::VolumeAndPanPlugin*> (p.get())->setVolumeDb (-12.0f);
    esperar (100);
    const auto normal = nivel (mezcla (e, s.dir.getChildFile ("normal.wav"), 0.0, 2.0), 0.5, 1.5);
    ListenOnly::set (*p, true);
    const auto solo = nivel (mezcla (e, s.dir.getChildFile ("solo.wav"), 0.0, 2.0), 0.5, 1.5);
    ver (sin > 0.1f && std::abs (normal / sin - 0.2512f) < 0.01f && std::abs (solo / sin - 1.0f) < 0.0001f, "solo escucha: normal, entra en la mezcla; marcado, no", juce::String (sin, 4) + " " + juce::String (normal, 4) + " " + juce::String (solo, 4));
    Exporter::Job j;
    ver (ListenOnly::names (e).size() == 1 && Exporter::check (e, j).joinIntoString (" ").contains ("Solo escucha en el Master"), "solo escucha: al exportar se avisa de que no va");
    const auto f = s.studio->getSessionFile();
    s.studio->saveSession();
    p = nullptr;            // nada de la sesion se queda en la mano al cerrarla
    s.studio->closeSession();
    s.studio->openSession (f);
    esperar (300);
    ver (ListenOnly::names (s.e()).size() == 1, "solo escucha: se guarda con la sesion");

    // --- Que textos salen en la imagen
    auto& e2 = s.e();
    Texts::add (e2, 1.0, 2.0, "Habla", "locucion");
    Texts::add (e2, 1.0, 2.0, "Suena", "totales");
    Texts::add (e2, 5.0, 2.0, "Luego habla", "locucion");
    Texts::Style st;
    using Show = Texts::Style::Show;
    auto mira = [&] (Show w, double en) { st.show = w; return Texts::lookAt (e2, en, st); };
    ver (mira (Show::all, 1.5).contains ("Habla") && mira (Show::all, 1.5).contains ("Suena"), "textos: todo");
    ver (mira (Show::narration, 1.5).contains ("Habla") && ! mira (Show::narration, 1.5).contains ("Suena"), "textos: solo la locucion");
    ver (! mira (Show::totales, 1.5).contains ("Habla") && mira (Show::totales, 1.5).contains ("Suena") && mira (Show::totales, 4.0).isEmpty() && mira (Show::narration, 4.0).isNotEmpty(), "textos: solo los Totales, tambien en el aviso de entrada");
    auto& props = s.studio->getEngine().getPropertyStorage().getPropertiesFile();
    st.show = Show::totales;
    st.save (props);
    ver (Texts::Style::load (props).show == Show::totales, "textos: se recuerda");
}

//==============================================================================
void micros()
{
    Sala s ("TxSound Studio Pruebas Manejo Micros");
    s.studio->createSession ("Uno", "vacia", "25", 0);
    esperar (300);
    auto& e = s.e();

    // Una caja inventada: golpes de distinto nivel, con parche arriba y bordonera abajo, del reves y 0,42 ms mas tarde, y algo de ruido propio
    juce::Random azar (7);
    std::vector<double> golpes, fuerza;
    for (double t = 0.3; t < 19.0; t += 0.45 + 0.1 * azar.nextDouble()) { golpes.push_back (t); fuerza.push_back (0.25 + 0.6 * azar.nextDouble()); }
    std::vector<float> ruido (48000);
    for (auto& v : ruido) v = azar.nextFloat() * 2.0f - 1.0f;
    auto golpe = [&] (double t, bool abajo)
    {
        double v = 0.0;
        for (size_t i = 0; i < golpes.size(); ++i)
        {
            const double d = t - golpes[i];
            if (d < 0.0 || d > 0.4) continue;
            const double n = ruido[(size_t) (d * 48000.0)], parche = std::sin (d * 1250.0) * std::exp (-d * 22.0) + 0.6 * std::sin (d * 2300.0) * std::exp (-d * 35.0);
            v += fuerza[i] * (abajo ? 0.5 * parche + 0.35 * n * std::exp (-d * 18.0) : 0.8 * parche + 0.1 * n * std::exp (-d * 40.0));
        }
        return v * 0.5;
    };
    constexpr double tarde = 0.00042;
    juce::Random r1 (1), r2 (2);
    const auto arriba = escribir (s.dir.getChildFile ("arriba.wav"), 20.0, [&] (double t) { return (float) (golpe (t, false) + 0.001 * (r1.nextDouble() - 0.5)); });
    const auto abajo = escribir (s.dir.getChildFile ("abajo.wav"), 20.0, [&] (double t) { return (float) (-golpe (t - tarde, true) + 0.001 * (r2.nextDouble() - 0.5)); });
    const auto otro = escribir (s.dir.getChildFile ("otro.wav"), 12.0, [&] (double t) { return (float) golpe (t, false); });
    auto pon = [&] (const char* n, const juce::File& f, double dur) { return dynamic_cast<te::AudioClipBase*> (TrackHelpers::addAudioTrack (e, false, n)->insertWaveClip (n, f, { zona (4.0, 4.0 + dur), {} }, false).get()); };
    auto *a = pon ("Caja arriba", arriba, 20.0), *b = pon ("Caja abajo", abajo, 20.0), *c = pon ("Otra", otro, 12.0);
    ver (ClipSync::sameRecording (*a, *b) && ! ClipSync::sameRecording (*a, *c), "micros: reconoce los de la misma grabacion");

    auto& sel = s.studio->getSelectionManager();
    auto espera = [] { for (int i = 0; i < 600 && SyncPanel::active() != nullptr && SyncPanel::active()->isBusy(); ++i) esperar (40); esperar (80); };
    auto abre = [&] (std::initializer_list<te::Clip*> l) { sel.deselectAll(); for (auto* k : l) sel.addToSelection (k); s.commands.invokeDirectly (Cmd::syncTakes, false); esperar (40); espera(); return SyncPanel::active(); };

    auto* p = abre ({ a, c });
    ver (p != nullptr && ! p->isSameTake(), "micros: con otra grabacion no se propone");
    if (p != nullptr) p->close();
    esperar (150);

    p = abre ({ a, b });
    ver (p != nullptr && p->isSameTake(), "micros: con los de la misma toma, si");
    if (p == nullptr) return;
    const int otra = 1 - p->getMaster();
    const auto r = p->getRows()[(size_t) otra];
    const double mueve = otra == 1 ? -tarde : tarde;
    ver (r.result.found() && r.use && r.result.driftPpm == 0.0 && r.result.jumps.empty() && std::abs (r.by - mueve) < 0.00005, "micros: ni deriva ni saltos, y el retardo que es", juce::String (r.by * 1000.0, 4) + " ms, " + juce::String (r.result.agreeing) + "/" + juce::String (r.result.points));
    ver (r.result.polarity == SyncFinder::Polarity::inverted && ! r.turn && r.turnedDb > r.plainDb + 3.0, "micros: dice que invertida suma mas, y no la invierte sola", juce::String (r.plainDb, 1) + " / " + juce::String (r.turnedDb, 1));
    ver (p->fixPolarity.isEnabled() && ! p->fixDrift.isEnabled() && p->fixDrift.getButtonText().contains ("no hace falta") && p->both.getButtonText().startsWith ("Suma"), "micros: la polaridad se puede tocar siempre, y lo apagado dice por que", p->fixPolarity.getButtonText());
    p->listen (true);
    espera();
    ver (p->sides.getButtonText() == "Parar", "micros: se oye la suma con inversion");
    p->listen (true);
    p->fixPolarity.setToggleState (true, juce::dontSendNotification);
    p->fixPolarity.onClick();
    ver (p->getRows()[(size_t) otra].turn, "micros: se invierte a mano");
    const double antes = b->getPosition().getStart().inSeconds();
    p->accept.triggerClick();
    esperar (300);
    auto* movido = otra == 1 ? b : a;
    ver (SyncPanel::active() == nullptr && std::abs (movido->getPosition().getStart().inSeconds() - 4.0 - mueve) < 0.00005 && ClipGain::isInverted (*movido), "micros: aplicado", juce::String (b->getPosition().getStart().inSeconds() - antes, 6));
    e.getUndoManager().undo();

    p = abre ({ a, b });
    if (p == nullptr) return;
    p->setSameTake (false);
    espera();
    ver (! p->fixPolarity.isEnabled() ? p->fixPolarity.getButtonText().contains (":") : true, "micros: en el modo de siempre, apagado tambien lo explica", p->fixPolarity.getButtonText());
    p->close();
    esperar (200);
}
} // namespace

int pruebasManejo75 (const juce::String& parte)
{
    auto toca = [&] (const char* n) { return parte.isEmpty() || parte == n; };
    if (toca ("sesion"))    sesion();
    if (toca ("edicion"))   edicion();
    if (toca ("teclas"))    teclas();
    if (toca ("escucha"))   escucha();
    if (toca ("micros"))    micros();
    std::printf ("%d fallos\n", fallos);
    return fallos == 0 ? 0 : 1;
}
