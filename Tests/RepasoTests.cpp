// «TxStudioUiTests repaso [carpeta]» (0.73.1): veinte trabajos inventados, del zip que llega al zip que se entrega, con el raton y el
// teclado sobre las ventanas, como los haria una persona. Cuenta cuantas veces hay que pulsar.
// «TxStudioUiTests larga <minutos> <informe>»: lo mismo una y otra vez, con una tarjeta simulada sonando: memoria, archivos que se quedan
// abiertos y tiempos. No va en las baterias.
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/Delivery.h"
#include "engine/ClipFormat.h"
#include "engine/Exporter.h"
#include "engine/Identify.h"
#include "engine/Markers.h"
#include "engine/Routing.h"
#include "engine/SessionName.h"
#include "engine/TrackHelpers.h"
#include "engine/Versions.h"
#include "engine/ZipIn.h"
#include "ui/DeliveryPanel.h"
#include "ui/IntakePanel.h"
#include "ui/MainComponent.h"
#include "ui/ScriptPlanPanel.h"
#if JUCE_WINDOWS
 #include <windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#endif

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
template <class F> bool hasta (F f, int ms = 30000)
{
    const auto t0 = juce::Time::getMillisecondCounter();
    while (juce::Time::getMillisecondCounter() - t0 < (juce::uint32) ms) { if (f()) return true; esperar (30); }
    return f();
}

template <class C> C* dentro (juce::Component& c, const std::function<bool (C&)>& vale)
{
    if (! c.isVisible()) return nullptr;
    if (auto* t = dynamic_cast<C*> (&c); t != nullptr && (vale == nullptr || vale (*t))) return t;
    for (auto* h : c.getChildren()) if (auto* t = dentro<C> (*h, vale)) return t;
    return nullptr;
}

/** En cualquier ventana, la de mas arriba primero. */
template <class C> C* enPantalla (const std::function<bool (C&)>& vale = nullptr)
{
    auto& d = juce::Desktop::getInstance();
    for (int i = d.getNumComponents(); --i >= 0;) if (auto* t = dentro<C> (*d.getComponent (i), vale)) return t;
    return nullptr;
}

/** Quien usa Studio: solo raton y teclado, por la ventana de verdad. */
struct Persona
{
    int veces = 0;
    static inline int perdidos = 0;
    juce::Time ahora = juce::Time::getCurrentTime();
    juce::StringArray pasos;

    void evento (juce::ComponentPeer& p, juce::Point<float> x, int m)
    {
        juce::ModifierKeys::currentModifiers = m;
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        p.handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, x, m, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }

    bool pulsar (juce::Component* c, const juce::String& que)
    {
        if (c == nullptr || ! c->isShowing() || ! c->isEnabled() || c->getPeer() == nullptr) { pasos.add ("NO SE PUEDE: " + que); return false; }
        auto& p = *c->getPeer();
        const auto x = p.globalToLocal (c->localPointToGlobal (c->getLocalBounds().getCentre().toFloat()));
        juce::Component::SafePointer<juce::Component> vivo (c);
        // Tapado por otra cosa no se puede pulsar
        auto* cima = c->getTopLevelComponent();
        auto* debajo = cima->getComponentAt (cima->getLocalPoint (c, c->getLocalBounds().getCentre()));
        if (debajo == nullptr || (debajo != c && ! c->isParentOf (debajo))) { pasos.add ("TAPADO: " + que); return false; }
        ahora += juce::RelativeTime::seconds (1.0);
        struct Oye : juce::Button::Listener { void buttonClicked (juce::Button*) override { llega = true; } bool llega = false; } oye;
        auto* b = dynamic_cast<juce::Button*> (c);
        if (b != nullptr) b->addListener (&oye);
        evento (p, x, 0);
        esperar (30);
        evento (p, x, juce::ModifierKeys::leftButtonModifier);
        esperar (30);
        // Si otro programa toma el raton de verdad entre bajar y soltar, el clic se pierde (tambien a una persona): se vuelve a hacer
        if (vivo != nullptr && vivo->getPeer() == &p) evento (p, x, 0);
        juce::ModifierKeys::currentModifiers = 0;
        esperar (60);
        if (b != nullptr && vivo != nullptr) b->removeListener (&oye);
        if (b != nullptr && ! oye.llega && vivo != nullptr && ++perdidos < 200) { esperar (100); return pulsar (c, que); }
        esperar (60);
        ++veces;
        pasos.add (que);
        return true;
    }

    bool boton (const char* texto, int ms = 15000)
    {
        juce::Button* b = nullptr;
        hasta ([&] { return (b = enPantalla<juce::Button> ([&] (juce::Button& x) { return x.isEnabled() && x.isShowing() && x.getButtonText() == u (texto); })) != nullptr; }, ms);
        esperar (150);
        b = enPantalla<juce::Button> ([&] (juce::Button& x) { return x.isEnabled() && x.isShowing() && x.getButtonText() == u (texto); });
        return pulsar (b, u ("«") + u (texto) + u ("»"));
    }

    void escribir (juce::TextEditor& t, const juce::String& s)
    {
        pulsar (&t, "campo de texto");
        t.grabKeyboardFocus();
        t.selectAll();
        t.insertTextAtCaret (s);
        esperar (30);
    }
};

/** Voz inventada: silabas sobre una fundamental. */
float vozDe (double t, double tono)
{
    const double e = std::pow (std::abs (std::sin (t * 8.0)), 0.6) * (std::fmod (t, 2.4) < 2.0 ? 1.0 : 0.0);
    return (float) (e * (0.16 * std::sin (6.2831853 * tono * t) + 0.09 * std::sin (6.2831853 * tono * 2.0 * t) + 0.06 * std::sin (6.2831853 * tono * 5.0 * t)));
}

struct Encargo
{
    const char* nombre;
    std::vector<int> piezas;
    int versiones;
    bool guion, carpetas = false;
    const char* aaf = nullptr;
    int formato = 0;            // 0: 48 kHz; 1: 44,1
};

const std::vector<Encargo>& encargos()
{
    static const std::vector<Encargo> r {
        { "La casa del faro", { 60, 30 }, 2, true }, { "Noche de lobos", { 30 }, 1, true }, { "El último tren", { 30, 20, 10 }, 3, true }, { "Cuña otoño", { 20 }, 1, false },
        { "Corazón de invierno ñandú", { 30 }, 6, true }, { "Mar adentro sin guion", { 30 }, 2, false }, { "Una sola", { 15 }, 1, true }, { "Doble (final) [v2]", { 30, 15 }, 2, true, true },
        { "Título larguísimo que nadie querría escribir a mano porque no se acaba nunca y sigue y sigue con más palabras hasta que no cabe en ningún sitio", { 30 }, 2, true },
        { "Carpetas dentro", { 30 }, 2, true, true }, { "Con montaje", { 30 }, 1, false, false, "PR_WAV_Internal.aaf" }, { "A 44", { 20 }, 2, true, false, nullptr, 1 }, { "Aviso", { 10 }, 1, true },
        { "100 % ruido & más; ¿sí?", { 30 }, 2, true }, { "Sesenta sola", { 60 }, 1, true }, { "Cinco", { 5 }, 4, true }, { "Tres duraciones", { 60, 30, 15 }, 1, true },
        { "Sin nada claro", { 25 }, 1, false }, { "Diez versiones", { 10 }, 10, true }, { "Punto. Final.", { 30, 10 }, 2, true, true } };
    return r;
}

/** El zip que llega: sueltos o en carpetas, con nombres de los que se ven. */
juce::File zipDe (const juce::File& dir, const Encargo& x, int semilla)
{
    const auto base = dir.getChildFile ("Llega " + juce::String (semilla));
    juce::Random z (semilla);
    std::vector<std::pair<juce::File, juce::String>> dentro;
    const int dura = x.piezas.front();
    auto audio = [&] (const juce::String& n, double s, std::function<float (double)> v)
    {
        const auto f = base.getChildFile (n + ".wav");
        if (x.formato == 0) escribir (f, s, v);
        else
        {
            juce::WavAudioFormat wav;
            f.getParentDirectory().createDirectory();
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 44100.0, 2, 16, {}, 0));
            juce::AudioBuffer<float> b (2, (int) (s * 44100.0));
            for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, v (i / 44100.0)); b.setSample (1, i, 0.9f * v (i / 44100.0)); }
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        dentro.push_back ({ f, (x.carpetas ? u ("Audios órdenes/Más/") : juce::String()) + n + ".wav" });
    };
    if (x.aaf == nullptr)
    {
        audio (u ("Música ") + juce::String (dura), dura, [k = 100.0 + z.nextInt (80)] (double t) { return 0.12f * (float) (std::sin (6.2831853 * k * t) + 0.5 * std::sin (6.2831853 * k * 1.5 * t)) * (float) (0.7 + 0.3 * std::sin (t * 2.0)); });
        audio ("TOT 1", juce::jmin (3.0, dura * 0.3), [] (double t) { return vozDe (t, 190.0); });
        audio (u ("Locución ") + juce::String (dura), juce::jmin (8.0, dura * 0.5), [] (double t) { return vozDe (t, 115.0); });
        audio ("FX golpe", 1.5, [] (double t) { return (float) (0.4 * std::exp (-t * 6.0) * std::sin (6.2831853 * 60.0 * t)); });
    }
    else dentro.push_back ({ juce::File (TXS_TEST_DATA).getChildFile ("aaf").getChildFile (x.aaf), x.aaf });

    if (x.guion)
    {
        static const char* cuando[] { "Estreno el sábado 9 de enero a las 22:00", "Estreno mañana a las 22:00", "Estreno esta noche a las 22:00", "Los jueves a las 22:00", "Próximamente", "Todos los días a las 22:00",
                                      "Estreno el próximo lunes a las 22:00", "Estreno este viernes a las 22:00", "El 3 de marzo a las 22:00", "Muy pronto" };
        juce::StringArray d;
        for (int s : x.piezas) d.add (juce::String (s) + "\"");
        juce::String g = u (x.nombre) + "\n" + d.joinIntoString (", ") + "\nVersiones: " + juce::String (x.versiones) + "\n" + u ("LOC: Una historia que no podrás olvidar.\nTOTAL: Nadie sale de aquí con vida.\n");
        for (int v = 0; v < x.versiones; ++v) g << (x.versiones > 1 ? u ("CIERRE V") + juce::String (v + 1) + ": " : juce::String ("LOC: ")) << u (cuando[v % 10]) << ".\n";
        base.getChildFile ("guion.txt").replaceWithText (g);
        dentro.push_back ({ base.getChildFile ("guion.txt"), "Guion.txt" });
    }

    const auto zip = dir.getChildFile ("Zips").getChildFile (juce::File::createLegalFileName (u (x.nombre)).trimCharactersAtEnd (". ").substring (0, 120) + ".zip");
    zip.getParentDirectory().createDirectory();
    zip.deleteFile();
    juce::ZipFile::Builder b;
    for (auto& [f, n] : dentro) b.addFile (f, 3, n);
    juce::FileOutputStream o (zip);
    b.writeToStream (o, nullptr);
    return zip;
}

juce::AudioBuffer<float> leer (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    for (int k = 0; r == nullptr && f.existsAsFile() && k < 20; ++k) { juce::Thread::sleep (100); r.reset (fm.createReaderFor (f)); }      // el antivirus lo mira al terminar
    juce::AudioBuffer<float> b (2, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}

struct Fila { bool bien = true; juce::String mal, detalle; int veces = 0; double traer = 0.0, montar = 0.0, entregar = 0.0; juce::StringArray pasos; };

Fila hacer (StudioEngine& studio, MainComponent& main, juce::ApplicationCommandManager& commands, const juce::File& dir, const Encargo& x, int numero, const std::function<void (const char*)>& foto = nullptr)
{
    Fila r;
    Persona yo;
    auto mal = [&] (const juce::String& s) { r.bien = false; r.mal << (r.mal.isEmpty() ? "" : "; ") << s; r.pasos = yo.pasos; return r; };
    const auto propio = juce::SystemStats::getEnvironmentVariable ("TXS_PROPIO", {});         // material de verdad: la carpeta o el zip que llega
    const auto zip = propio.isNotEmpty() ? juce::File (propio) : zipDe (dir, x, numero);
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto lleva = [&t0] { const double t = juce::Time::getMillisecondCounterHiRes(); return (t - std::exchange (t0, t)) * 0.001; };

    // --- Llega: el zip, la ventana de crear y el guion
    studio.saveSession();
    main.newFromFolder (zip);
    IntakePanel* llega = nullptr;
    if (! hasta ([&] { return (llega = enPantalla<IntakePanel>()) != nullptr; }, 10000)) return mal ("no se abre la ventana de crear");
    if (foto) foto ("llega");
    if (! x.guion && x.aaf == nullptr && x.versiones > 1)
    {
        // Sin guion, las versiones se eligen en su lista
        juce::ComboBox* cuantas = enPantalla<juce::ComboBox> ([] (juce::ComboBox& c) { return c.getNumItems() >= 6 && c.getItemText (0) == "1"; });
        if (cuantas != nullptr) { cuantas->setSelectedId (x.versiones); ++yo.veces; yo.pasos.add ("versiones"); }
    }
    if (! yo.boton ("Crear")) return mal ("no se puede pulsar «Crear»");
    esperar (200);
    if (auto* a = enPantalla<juce::AlertWindow> ([] (juce::AlertWindow& w) { return w.getAccessibilityHandler() != nullptr && w.getAccessibilityHandler()->getDescription().contains ("demasiado largo"); }))
    {
        // La ventana sigue ahi: se acorta el nombre y listo
        juce::ignoreUnused (a);
        yo.boton ("OK");
        auto* campo = enPantalla<juce::TextEditor> ([&] (juce::TextEditor& t) { return t.findParentComponentOfClass<IntakePanel>() != nullptr; });
        if (campo == nullptr) return mal ("la ventana de crear se ha cerrado");
        yo.escribir (*campo, u ("Título corto"));
        yo.boton ("Crear");
    }
    if (x.guion)
    {
        if (! hasta ([] { return enPantalla<ScriptPlanPanel>() != nullptr; }, 40000)) { juce::String hay; auto& d = juce::Desktop::getInstance(); for (int i = 0; i < d.getNumComponents(); ++i) hay << " «" << d.getComponent (i)->getName() << (d.getComponent (i)->isVisible() ? "" : " oculta") << "»"; if (auto* p = enPantalla<IntakePanel>()) { auto s = juce::File (u ("C:/TxSound/Logs/g1/l1/atasco.png")); s.deleteFile(); juce::FileOutputStream o (s); if (o.openedOk()) juce::PNGImageFormat().writeImageToStream (p->createComponentSnapshot (p->getLocalBounds()), o); } return mal ("no ensena el guion:" + hay); }
        if (foto) foto ("guion");
        if (! yo.boton ("Usar este guion")) return mal ("no se puede aceptar el guion");
    }
    if (! hasta ([] { return enPantalla<juce::Button> ([] (juce::Button& b) { return b.getButtonText() == "OK"; }) != nullptr; }, 60000)) return mal ("no acaba de preparar el proyecto");
    if (foto) foto ("preparado");
    juce::String resumenVisto;
    if (auto* a = enPantalla<juce::AlertWindow>(); a != nullptr && a->getAccessibilityHandler() != nullptr) resumenVisto = a->getAccessibilityHandler()->getDescription();
    yo.boton ("OK");
    r.traer = lleva();
    esperar (400);
    for (int k = 0; k < 6; ++k)          // formato distinto, por ejemplo
    {
        auto* otro = enPantalla<juce::AlertWindow>();
        if (otro == nullptr) break;
        yo.pasos.add ("aviso: " + (otro->getAccessibilityHandler() != nullptr ? otro->getAccessibilityHandler()->getDescription().replaceCharacter ('\n', ' ').substring (0, 160) : otro->getName()));
        if (! yo.pulsar (enPantalla<juce::Button> ([&] (juce::Button& b) { return b.findParentComponentOfClass<juce::AlertWindow>() == otro; }), "aviso")) break;
        esperar (200);
    }
    auto* e = studio.getEdit();
    if (e == nullptr) return mal ("no hay sesion");

    int clips = 0;
    for (auto* t : te::getAudioTracks (*e)) clips += t->getClips().size();
    if (clips == 0) return mal ("no ha entrado ningun clip: " + yo.pasos.joinIntoString (" > ") + " " + resumenVisto);
    const auto piezas = Versions::pieces (*e);
    if (propio.isEmpty() && x.guion && (int) piezas.size() != (int) x.piezas.size() * x.versiones) return mal ("piezas: " + juce::String ((int) piezas.size()));
    for (auto& p : piezas) if (std::abs (p.end - p.start - p.seconds) > 1.0e-6) mal ("una pieza no dura lo suyo");

    auto verClips = [&] (const char* cuando)
    {
        if (juce::SystemStats::getEnvironmentVariable ("TXS_DIAG", {}) != "3") return;
        for (auto* t : te::getAudioTracks (*e)) for (auto* c : t->getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            {
                const auto af = wc->getAudioFile(); const auto pf = wc->getPlaybackFile();
                std::printf ("   %s %s | %s | mudo %d | %.3f+%.3f | %s existe %d valido %d %d Hz | suena %s valido %d\n", cuando, t->getName().toRawUTF8(), c->getName().toRawUTF8(), (int) wc->isMuted(), c->getPosition().getStart().inSeconds(), c->getPosition().getLength().inSeconds(),
                             af.getFile().getFileName().toRawUTF8(), (int) af.getFile().existsAsFile(), (int) af.isValid(), (int) af.getSampleRate(), pf.getFile().getFileName().toRawUTF8(), (int) pf.isValid());
            }
    };
    verClips ("antes de montar");
    // --- Montar las demas versiones
    lleva();
    if (propio.isNotEmpty())
    {
        int n = 0;
        for (auto* t : te::getAudioTracks (*e)) n += t->getClips().size();
        r.detalle << "clips " << n << ", piezas " << (int) piezas.size() << " | ";
        // Lo que tarda en escuchar, sin tocar nada
        const auto a = juce::Time::getMillisecondCounterHiRes();
        hasta ([] { return ! Identify::isPending(); }, 600000);
        r.detalle << "escucha " << juce::String ((juce::Time::getMillisecondCounterHiRes() - a) * 0.001, 0) << " s | ";
        lleva();
    }
    if (! piezas.empty() && x.versiones > 1)
    {
        commands.invokeDirectly (Cmd::mountVersions, true);
        ++yo.veces;
        if (! hasta ([] { return enPantalla<juce::AlertWindow>() != nullptr; }, 20000)) return mal ("montar versiones no dice nada");
        if (foto) foto ("versiones");
        yo.boton ("OK");
    }
    r.montar = lleva();

    // --- Entregar
    if (! piezas.empty() && juce::SystemStats::getEnvironmentVariable ("TXS_DIAG", {}) != "2")
    {
        verClips ("antes de entregar");
        commands.invokeDirectly (Cmd::deliverAll, true);
        ++yo.veces;
        DeliveryPanel* d = nullptr;
        if (! hasta ([&] { return (d = enPantalla<DeliveryPanel>()) != nullptr; }, 20000)) return mal ("no se abre la entrega");
        esperar (100);
        if (d->getPlan().error.contains ("demasiado largas")) { d->setFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txr").getChildFile (juce::String (numero))); yo.veces += 3; yo.pasos.add ("carpeta mas corta"); }
        const auto plan = d->getPlan();
        if (foto) foto ("entrega");
        r.detalle << (int) plan.rows.size() << " archivos" << (plan.warnings.isEmpty() ? juce::String() : " | " + plan.warnings.joinIntoString (" / "));
        if (! yo.boton ("Entregar")) return mal ("no se puede entregar: " + plan.error);
        hasta ([&] { return d->getReport().startsWith (u ("✔")) || d->getReport().startsWith (u ("✘")); }, 60000);
        if (! d->getReport().startsWith (u ("✔"))) mal ("entrega: " + d->getReport().substring (0, 200));
        if (foto) foto ("entregado");
        std::set<juce::String> vistos;
        for (auto& f : plan.rows)
        {
            const auto b = leer (f.file);
            const auto wav = f.file.hasFileExtension ("wav");
            if (! f.file.existsAsFile() || (wav && b.getNumSamples() != juce::roundToInt (f.seconds * (f.format.rate > 0.0 ? f.format.rate : 48000.0)))) mal ("mal " + f.file.getRelativePathFrom (plan.folder) + " " + juce::String (b.getNumSamples()) + " " + juce::String (f.file.getSize()) + " bytes " + d->getReport().replace ("\n", " # "));
            const float m = b.getMagnitude (0, b.getNumSamples());
            if (! std::isfinite (m) || m > 1.0f) mal ("se pasa de 0: " + f.file.getFileName());
            if (f.kind == Delivery::Kind::mix && f.note.isEmpty() && m < 0.001f) mal ("mezcla en silencio: " + f.file.getFileName());
            if (! vistos.insert (f.file.getFullPathName().toLowerCase()).second) mal ("nombre repetido");
        }
        auto* w = d->findParentComponentOfClass<juce::DialogWindow>();
        yo.pulsar (w != nullptr ? w->getCloseButton() : nullptr, "cerrar");
        if (w != nullptr && enPantalla<DeliveryPanel>() != nullptr) { enPantalla<DeliveryPanel>()->findParentComponentOfClass<juce::DialogWindow>()->exitModalState (0); esperar (200); }
    }
    r.entregar = lleva();

    if (juce::SystemStats::getEnvironmentVariable ("TXS_DIAG", {}) == "3")
    {
        esperar (6000);
        std::printf ("%s\n", studio.getSessionFile().getSiblingFile (u ("Qué es cada audio.txt")).loadFileAsString().toRawUTF8());
    }
    // --- Guardar, cerrar y volver a abrir: igual
    juce::String antes, despues;
    auto resumen = [&] (te::Edit& ed) { juce::String s; for (auto* t : te::getAudioTracks (ed)) { s << t->getName() << ":" << (int) Routing::currentOutput (*t).type << ":" << (t->isMuted (false) ? 1 : 0); for (auto* c : t->getClips()) s << "," << juce::String (c->getPosition().getStart().inSeconds(), 5) << "+" << juce::String (c->getPosition().getLength().inSeconds(), 5); s << ";"; } return s; };
    const auto f = studio.getSessionFile();
    antes = resumen (*studio.getEdit());
    studio.saveSession();
    if (const auto o = studio.openSession (f); o.failed()) return mal ("no se vuelve a abrir: " + o.getErrorMessage());
    esperar (100);
    despues = resumen (*studio.getEdit());
    if (antes != despues) mal ("al volver a abrir no es igual");
    r.veces = yo.veces;
    r.pasos = yo.pasos;
    return r;
}

double memoria()
{
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX m {};
    GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &m, sizeof (m));
    return (double) m.PrivateUsage / 1048576.0;
   #else
    return 0.0;
   #endif
}

int abiertos()
{
   #if JUCE_WINDOWS
    DWORD n = 0;
    GetProcessHandleCount (GetCurrentProcess(), &n);
    return (int) n;
   #else
    return 0;
   #endif
}
} // namespace

int pruebasRepaso (const juce::File& capturas)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    Vigilante::gracia = 60000;              // las barras de progreso de una entrega duran mas de 8 s
    const char* app = "TxSound Studio Pruebas Repaso";
    ajustesSinTarjeta (app);
    // Una ruta larga y con tildes, como las de los servidores
    const auto raiz = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-repaso-" + juce::Uuid().toString().substring (0, 8));
    const auto propia = juce::SystemStats::getEnvironmentVariable ("TXS_PROPIA", {});          // donde va lo que sale del material de verdad
    const auto dir = propia.isNotEmpty() ? juce::File (propia) : raiz.getChildFile (u ("Trabajos en común 2026/Producción y promoción/Año nuevo"));
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        dir.getChildFile ("Sesiones").createDirectory();
        studio.setSessionsFolder (dir.getChildFile ("Sesiones"));
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        commands.registerAllCommandsForTarget (&main);
        commands.setFirstCommandTarget (&main);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (0);
        main.setVisible (true);

        int n = 0;
        for (auto& x : encargos())
        {
            ++n;
            if (const auto solo = juce::SystemStats::getEnvironmentVariable ("TXS_SOLO", {}); solo.isNotEmpty() && ! juce::StringArray::fromTokens (solo, ",", {}).contains (juce::String (n))) continue;
            const auto f = hacer (studio, main, commands, dir, x, n, capturas == juce::File() || n != 1 ? std::function<void (const char*)>() : [&] (const char* que)
            {
                auto& d = juce::Desktop::getInstance();
                auto* c = d.getComponent (d.getNumComponents() - 1);
                auto s = capturas.getChildFile (juce::String ("repaso-") + que + ".png");
                s.deleteFile();
                juce::FileOutputStream o (s);
                juce::PNGImageFormat().writeImageToStream (c->createComponentSnapshot (c->getLocalBounds()), o);
            });
            ver (f.bien, (u ("trabajo ") + juce::String (n) + ": " + u (x.nombre).substring (0, 40)).toRawUTF8(), f.mal + "  pulsa " + juce::String (f.veces) + "  " + juce::String (f.traer, 1) + "+" + juce::String (f.montar, 1) + "+" + juce::String (f.entregar, 1) + " s  " + f.detalle);
            if (! f.bien) std::printf ("         pasos: %s\n", f.pasos.joinIntoString (" > ").toRawUTF8());
            // Que un fallo no arrastre a los demas
            for (int i = 0; i < 6; ++i)
                if (auto* w = enPantalla<juce::DialogWindow>()) { w->exitModalState (0); esperar (100); }
                else if (auto* a = enPantalla<juce::AlertWindow>()) { a->exitModalState (0); esperar (100); }
                else break;
        }

        // --- Disco lleno a mitad de la entrega: lo dice, no deja nada a medias y la sesion sigue igual
        if (auto* e = studio.getEdit(); e != nullptr && ! Versions::pieces (*e).empty() && juce::SystemStats::getEnvironmentVariable ("TXS_DIAG", {}) != "2")
        {
            const auto t = Delivery::templates()[0];
            const auto p = Delivery::plan (*e, t, dir.getChildFile ("Lleno"), false, studio.getSessionFile());
            std::vector<bool> antes;
            for (auto* k : te::getAudioTracks (*e)) antes.push_back (k->isMuted (false));
            Exporter::diskFullAtForTests = 300000;
            const auto r = Delivery::run (*e, t, p, studio.getSessionFile());
            Exporter::diskFullAtForTests = -1;
            std::vector<bool> ahora;
            for (auto* k : te::getAudioTracks (*e)) ahora.push_back (k->isMuted (false));
            const auto quedan = p.folder.findChildFiles (juce::File::findFilesAndDirectories, true);
            int archivos = 0;
            for (auto& q : quedan) archivos += q.existsAsFile() ? 1 : 0;
            ver (! r.ok && r.error.isNotEmpty() && archivos == (int) r.files.size() && r.zip == juce::File() && antes == ahora, "disco lleno: lo dice, sin nada a medias y con las pistas como estaban", r.error + " " + juce::String (archivos));
        }
        // --- «Que es cada audio» acaba cuando ya se ha tocado la sesion: lo copiado o movido se queda
        if (auto* e = studio.getEdit(); e != nullptr)
        {
            const WorkProfile p = WorkProfile::load ({});
            std::vector<Identify::Entry> todo;
            std::map<juce::uint64, te::EditItemID> donde;
            te::Clip* movido = nullptr;
            for (auto* t : te::getAudioTracks (*e))
                for (auto* c : t->getClips())
                {
                    if (Identify::roleOfTrack (t->getName(), p) != Identify::Role::narration) continue;
                    if (movido != nullptr) continue;            // uno solo escuchado: los demas son copias suyas
                    movido = c;
                    Identify::Entry x;
                    x.clip = c->itemID;
                    x.heard.clip = c->itemID; x.heard.track = t->itemID; x.heard.start = c->getPosition().getStart().inSeconds(); x.heard.voice = true;
                    x.decision.role = Identify::Role::totales;
                    todo.push_back (x);
                }
            if (movido != nullptr)
            {
                const auto antes = movido->getTrack()->itemID;
                const int n = Identify::keepTouched (*e, todo, p);
                Identify::apply (*e, todo, p);
                ver (n == 1 && movido->getTrack()->itemID == antes, "que es cada audio: lo ya copiado a otra version se queda en su pista", juce::String (n));
                // Sin copias ni cambios, se reparte como siempre
                todo[0].keep = false; todo[0].decision.role = Identify::Role::totales;
                juce::Array<te::Clip*> fuera;
                for (auto* t : te::getAudioTracks (*e)) for (auto* c : t->getClips()) if (c != movido && ClipFormat::ownFile (*c) == ClipFormat::ownFile (*movido)) fuera.add (c);
                for (auto* c : fuera) c->removeFromParent();
                const int m = Identify::keepTouched (*e, todo, p);
                Identify::apply (*e, todo, p);
                ver (m == 0 && movido->getTrack()->itemID != antes, "que es cada audio: sin tocar, se reparte", juce::String (m));

                // --- Una pista que deja de sonar entre el plan y la entrega: no se da por buena
                const auto t = Delivery::templates().front();
                const auto plan = Delivery::plan (*e, t, dir.getChildFile ("Falta"), false, studio.getSessionFile());
                auto* suya = movido->getTrack();
                for (auto* k : te::getAudioTracks (*e)) if (k == suya) for (int i = k->getClips().size(); --i >= 0;) k->getClips()[i]->removeFromParent();
                const auto r = Delivery::run (*e, t, plan, studio.getSessionFile());
                ver (plan.error.isEmpty() && ! r.ok && r.error.contains ("No han salido") && r.zip == juce::File(), "entrega: si falta un archivo previsto, lo dice y no hace el zip", plan.error + r.error);
            }
            else ver (false, "que es cada audio: hay locucion");
        }

        const auto sesion = studio.getSessionFile().getParentDirectory();
        studio.closeSession();
        esperar (300);
        if (juce::SystemStats::getEnvironmentVariable ("TXS_DIAG", {}).isNotEmpty())
            for (int k = 0; k < 12; ++k)
            {
                int n = 0;
                for (auto& q : sesion.findChildFiles (juce::File::findFiles, true, "*.wav")) { const auto z = q.getSiblingFile (q.getFileName() + "x"); if (q.moveFileTo (z)) z.moveFileTo (q); else ++n; }
                std::printf ("   %d s: %d cogidos, hilos %d\n", k, n, juce::Thread::getCurrentThread() != nullptr);
                esperar (1000);
            }
        juce::StringArray cogidos;
        const auto desde = juce::Time::getMillisecondCounter();
        const bool sueltos = hasta ([&]
        {
            cogidos.clear();
            for (auto& q : sesion.findChildFiles (juce::File::findFiles, true)) if (! q.deleteFile()) cogidos.add (q.getRelativePathFrom (sesion));
            return cogidos.isEmpty();
        }, 15000);
        ver (sueltos, "al cerrar no queda ningun archivo cogido", juce::String (juce::Time::getMillisecondCounter() - desde) + " ms " + cogidos.joinIntoString (", "));
        main.removeFromDesktop();
    }
    WorkProfile::setRootForTests ({});
    raiz.deleteRecursively();
    return fallos;
}

/** Exportar cuando a un clip le falta el archivo, no se puede leer, o ha vuelto despues de faltar. */
int pruebasArchivos()
{
    Vigilante::gracia = 15000;
    const char* app = "TxSound Studio Pruebas Archivos";
    ajustesSinTarjeta (app);
    const auto raiz = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-archivos-" + juce::Uuid().toString().substring (0, 8));
    raiz.createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (raiz);
        ver (studio.createSession ("Archivos", "empty").wasOk(), "archivos: sesion");
        auto& e = *studio.getEdit();
        auto* t = TrackHelpers::addAudioTrack (e, true, "Uno");
        const auto f = escribir (raiz.getChildFile ("uno.wav"), 3.0, [] (double s) { return 0.3f * (float) std::sin (6.283185307 * 440.0 * s); });
        const auto g = escribir (raiz.getChildFile ("dos.wav"), 3.0, [] (double s) { return 0.3f * (float) std::sin (6.283185307 * 300.0 * s); });
        auto pon = [&] (const juce::File& x, double a) { return t->insertWaveClip (x.getFileName(), x, { { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (a + 3.0) }, {} }, false); };
        pon (f, 0.0);
        pon (g, 4.0);
        int n = 0;
        auto sale = [&] (const char* que)
        {
            Exporter::Job j;
            j.folder = raiz.getChildFile ("Sale " + juce::String (++n));
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto r = Exporter::run (e, j);
            const double s = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            std::printf ("      %s: %.1f s, %d archivos, %s%s, %.1f LUFS\n", que, s, (int) r.files.size(), r.cancelled ? "cancelado " : "", r.error.toRawUTF8(), r.files.empty() ? 0.0f : r.files[0].lufs);
            return std::pair (r, s);
        };
        const auto bien = sale ("bien").first;
        ver (bien.ok, "archivos: con todo en su sitio", bien.error);
        const auto fuera = raiz.getChildFile ("fuera.wav");
        studio.getEngine().getAudioFileManager().releaseAllFiles();
        ver (g.moveFileTo (fuera), "archivos: se aparta uno");
        const auto sin = sale ("falta uno");
        ver (sin.second < 12.0 && ! sin.first.ok && sin.first.error.contains ("dos.wav"), "archivos: si falta uno, dice cual y no se queda esperando", juce::String (sin.second, 1) + " s " + sin.first.error);
        t->getClips()[1]->setMuted (true);
        const auto callado = sale ("falta, en Mute");
        ver (callado.first.ok && callado.second < 12.0, "archivos: si el que falta no suena, se exporta", callado.first.error);
        t->getClips()[1]->setMuted (false);
        float nivel = 0.0f;
        const auto oido = Exporter::listen (e, "Escucha", 48000.0, {}, [&] (const float* l, const float*, int k) { for (int i = 0; i < k; ++i) nivel = juce::jmax (nivel, std::abs (l[i])); });
        ver (oido == Exporter::Heard::all && nivel > 0.1f, "archivos: escuchar la mezcla tampoco espera", juce::String (nivel));
        fuera.moveFileTo (g);
        {
            // Lo mismo, pero sonando: con el archivo dado por malo, el clip se quedaba mudo hasta exportar o reiniciar
            Tarjeta tarjeta (studio.getEngine(), 2);
            tarjeta.startThread();
            e.getTransport().setPosition (te::TimePosition::fromSeconds (4.0));
            e.getTransport().play (false);
            esperar (2500);
            e.getTransport().stop (false, false);
            tarjeta.stopThread (2000);
            ver (tarjeta.pico > 0.05f, "archivos: si vuelve, suena al reproducir", juce::String (tarjeta.pico.load(), 3));
        }
        const auto vuelve = sale ("ha vuelto");
        ver (vuelve.first.ok && vuelve.second < 12.0 && ! vuelve.first.files.empty() && std::abs (vuelve.first.files[0].lufs - bien.files[0].lufs) < 0.1f, "archivos: si vuelve, suena y se exporta igual", juce::String (vuelve.second, 1) + " s " + vuelve.first.error);
        studio.getEngine().getAudioFileManager().releaseAllFiles();
        g.replaceWithText ("esto no es un audio");
        g.setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::seconds (5));
        const auto roto = sale ("no se lee");
        ver (roto.second < 12.0 && roto.first.error.contains ("dos.wav"), "archivos: si no se puede leer, lo mismo", juce::String (roto.second, 1) + " s " + roto.first.error);
        studio.closeSession();

        {
            // Una sesion que se borra y otra que ocupa su misma ruta, con una exportacion en medio (repasa todo lo que ha visto)
            auto suena = [&]
            {
                Tarjeta tarjeta (studio.getEngine(), 2);
                tarjeta.startThread();
                auto& q = *studio.getEdit();
                q.getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
                q.getTransport().play (false);
                esperar (2000);
                q.getTransport().stop (false, false);
                tarjeta.stopThread (2000);
                return tarjeta.pico.load();
            };
            const auto h = raiz.getChildFile ("misma ruta.wav");
            auto haz = [&] (const char* nombre)
            {
                escribir (h, 3.0, [] (double s) { return 0.3f * (float) std::sin (6.283185307 * 440.0 * s); });
                studio.createSession (nombre, "empty");
                TrackHelpers::addAudioTrack (*studio.getEdit(), true, "Uno")->insertWaveClip ("h", h, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (3.0) }, {} }, false);
            };
            haz ("Una");
            const float antes = suena();
            studio.closeSession();
            h.deleteFile();
            studio.getEngine().getAudioFileManager().checkFilesForChanges();   // lo que hace cada exportacion
            haz ("Otra");
            const float ahora = suena();
            ver (antes > 0.05f && ahora > 0.05f, "archivos: otro audio en la misma ruta suena", juce::String (antes, 3) + " " + juce::String (ahora, 3));
            studio.closeSession();
        }

        // El nombre mas largo que se deja poner: se guarda, se vuelve a abrir y no deja temporales
        const auto sesiones = studio.getSessionsFolder();
        const auto sitio = (190 - sesiones.getFullPathName().length() - 1) / 2;
        const auto largo = juce::String::repeatedString (u ("Título muy largo "), 12).substring (0, sitio - 1) + "z";
        const int avisos = Vigilante::cerrados;
        const auto hecha = studio.createSession (largo, "empty");
        studio.saveSession();
        const auto archivo = studio.getSessionFile();
        studio.closeSession();
        ver (hecha.wasOk() && archivo.existsAsFile() && studio.openSession (archivo).wasOk() && Vigilante::cerrados == avisos, "archivos: una sesion con el nombre mas largo que cabe se guarda", juce::String (archivo.getFullPathName().length()) + " " + hecha.getErrorMessage());
        studio.closeSession();
        ver (archivo.getParentDirectory().findChildFiles (juce::File::findFiles, false).size() == 1, "archivos: al guardar no quedan temporales");
    }
    raiz.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos == 0 ? 0 : 1;
}

int pruebaLarga (double minutos, const juce::File& informe)
{
    if (const int s = juce::SystemStats::getEnvironmentVariable ("TXS_GRACIA", "0").getIntValue(); s > 0) Vigilante::gracia = s * 1000; else
    Vigilante::gracia = 120000;
    const char* app = "TxSound Studio Pruebas Larga";
    ajustesSinTarjeta (app);
    const auto raiz = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-larga-" + juce::Uuid().toString().substring (0, 8));
    raiz.createDirectory();
    WorkProfile::setRootForTests (raiz.getChildFile ("Perfiles"));
    informe.deleteFile();
    auto apunta = [&] (const juce::String& s) { informe.appendText (s + "\r\n"); std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); };
    {
        StudioEngine studio (app);
        const auto sesiones = raiz.getChildFile ("Sesiones");
        sesiones.createDirectory();
        studio.setSessionsFolder (sesiones);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        commands.registerAllCommandsForTarget (&main);
        commands.setFirstCommandTarget (&main);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (0);
        main.setVisible (true);
        Tarjeta::velocidad = 1.0;
        Tarjeta tarjeta (studio.getEngine(), 2);
        tarjeta.startThread();
        const auto fin = juce::Time::getMillisecondCounterHiRes() + minutos * 60000.0;
        juce::Array<juce::File> hechas;
        apunta ("vuelta; minuto; memoria MB; abiertos; traer s; entregar s; abrir s; cogidos; fallos; clics perdidos");
        const double inicio = juce::Time::getMillisecondCounterHiRes();
        for (int v = 1; juce::Time::getMillisecondCounterHiRes() < fin; ++v)
        {
            static const int solo = juce::SystemStats::getEnvironmentVariable ("TXS_SOLO", "0").getIntValue();   // siempre el mismo encargo
            const auto& x = encargos()[solo > 0 ? (size_t) (solo - 1) : (size_t) (v - 1 + juce::SystemStats::getEnvironmentVariable ("TXS_DESDE", "0").getIntValue()) % (size_t) juce::jlimit (1, (int) encargos().size(), juce::SystemStats::getEnvironmentVariable ("TXS_VUELTAS", "99").getIntValue())];
            const auto f = hacer (studio, main, commands, raiz, x, v);
            if (! f.bien) { ++fallos; apunta (u ("FALLO en «") + u (x.nombre).substring (0, 30) + u ("»: ") + f.mal); }
            for (int i = 0; i < 6; ++i)
                if (auto* w = enPantalla<juce::DialogWindow>()) { w->exitModalState (0); esperar (100); } else if (auto* a = enPantalla<juce::AlertWindow>()) { a->exitModalState (0); esperar (100); } else break;

            // Sonar un rato, tocar y deshacer
            if (auto* e = studio.getEdit())
            {
                tarjeta.pico = 0.0f;
                double desde = 1.0e9, hasta1 = 0.0;      // un AAF puede empezar en la hora 1
                for (auto* t : te::getAudioTracks (*e)) for (auto* c : t->getClips()) { desde = juce::jmin (desde, c->getPosition().getStart().inSeconds()); hasta1 = juce::jmax (hasta1, c->getPosition().getEnd().inSeconds()); }
                e->getTransport().setPosition (te::TimePosition::fromSeconds (hasta1 > 0.0 ? desde : 0.0));
                e->getTransport().play (false);
                juce::String como;
                for (int k = 0; k < 12; ++k) { esperar (1000); como << (e->getTransport().isPlaying() ? " >" : " .") << juce::String (e->getTransport().getPosition().inSeconds(), 1) << "/" << juce::String (tarjeta.pico.load(), 3); }
                const bool suena = (e->getTransport().isPlaying() || hasta1 - desde < 13.0) && tarjeta.pico > 0.001f;
                for (int i = 0; i < 40; ++i)
                {
                    auto tracks = te::getAudioTracks (*e);
                    auto* t = tracks[i % tracks.size()];
                    e->getUndoManager().beginNewTransaction ("vuelta");
                    if (! t->getClips().isEmpty()) t->getClips()[0]->setStart (te::TimePosition::fromSeconds (0.01 * i), false, true);
                    if (auto* k = t->getVolumePlugin()) k->setVolumeDb (-(float) (i % 12));
                    esperar (50);
                }
                for (int i = 0; i < 40; ++i) e->getUndoManager().undo();
                e->getTransport().stop (false, false);
                if (! suena && f.bien) { ++fallos; juce::String q; for (auto* t : te::getAudioTracks (*e)) for (auto* c : t->getClips()) q << "; " << t->getName() << (t->isMuted (true) ? " [mute]" : "") << " " << c->getName() << " " << juce::String (c->getPosition().getStart().inSeconds(), 1) << "-" << juce::String (c->getPosition().getEnd().inSeconds(), 1); apunta ("FALLO: no suena" + como + ", pico " + juce::String (tarjeta.pico, 5) + (e->getTransport().isPlaying() ? "" : ", parado") + q.substring (0, 900)); }
                hechas.addIfNotAlreadyThere (studio.getSessionFile());
            }

            // Cambiar de sesion, a una de las de antes
            const double a = juce::Time::getMillisecondCounterHiRes();
            if (hechas.size() > 1) { studio.saveSession(); if (studio.openSession (hechas[hechas.size() - 2]).failed()) { ++fallos; apunta ("FALLO: no abre una de antes"); } }
            const double abrir = (juce::Time::getMillisecondCounterHiRes() - a) * 0.001;
            esperar (300);
            // Las viejas se borran enteras: si algo sigue cogido, no se puede
            int cogidos = 0;
            while (hechas.size() > 3) { if (const auto vieja = hechas[0].getParentDirectory(); ! hasta ([&] { return vieja.deleteRecursively(); }, 15000)) { ++cogidos; ++fallos; juce::StringArray q; for (auto& z : vieja.findChildFiles (juce::File::findFiles, true)) q.add (z.getFileName()); apunta ("FALLO: archivos cogidos en " + vieja.getFileName() + ": " + q.joinIntoString (", ")); } hechas.remove (0); }
            raiz.getChildFile ("Zips").deleteRecursively();
            raiz.getChildFile ("Llega " + juce::String (v)).deleteRecursively();
            apunta (juce::String (v) + "; " + juce::String ((juce::Time::getMillisecondCounterHiRes() - inicio) / 60000.0, 1) + "; " + juce::String (memoria(), 0) + "; " + juce::String (abiertos()) + "; " + juce::String (f.traer, 1) + "; " + juce::String (f.entregar, 1) + "; "
                     + juce::String (abrir, 2) + "; " + juce::String (cogidos) + "; " + juce::String (fallos) + "; " + juce::String (Persona::perdidos));
        }
        tarjeta.stopThread (2000);
        studio.closeSession();
        main.removeFromDesktop();
    }
    WorkProfile::setRootForTests ({});
    raiz.deleteRecursively();
    return fallos;
}
