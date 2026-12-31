// «TxStudioUiTests real [carpeta]» (0.71.1): lo que fallo en un trabajo de verdad, rehecho con sonidos inventados. La llave que suena en la
// mezcla, zips con tildes, pre-roll y post-roll con teclas y raton, carpeta Stems de una plantilla propia, ventanas, lista atenuada y guion.
#include "Tarjeta.h"
#include "engine/ClipOps.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Intake.h"
#include "engine/Listen.h"
#include "engine/Markers.h"
#include "engine/Monitor.h"
#include "engine/OutputCheck.h"
#include "engine/Recorder.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/ScriptPlan.h"
#include "engine/Sidechain.h"
#include "engine/Stems.h"
#include "engine/TrackFamily.h"
#include "engine/TrackHelpers.h"
#include "engine/UserTemplates.h"
#include "engine/WorkProfile.h"
#include "engine/ZipIn.h"
#include "ui/Dialogs.h"
#include "ui/EditView.h"
#include "ui/ExportDialog.h"
#include "ui/MainComponent.h"
#include "ui/PlayKey.h"
#include "ui/WindowPlace.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

using namespace txs;
using OT = Routing::Output::Type;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
te::TimePosition en (double s)      { return te::TimePosition::fromSeconds (s); }
template <class F> bool hasta (F f, int ms = 15000) { for (int t = 0; t < ms; t += 40) { if (f()) return true; esperar (40); } return f(); }

template <class C> C* dentroDe (juce::Component& c)
{
    if (auto t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto t = dentroDe<C> (*h)) return t;
    return nullptr;
}

te::AudioTrack* pista (te::Edit& e, const juce::String& n)
{
    for (auto* t : te::getAudioTracks (e)) if (t->getName() == n) return t;
    return nullptr;
}

//==============================================================================
/** Un zip hecho byte a byte, como lo escribe cada programa: sin comprimir, con el nombre y la marca que se le digan. */
struct Zip
{
    juce::MemoryOutputStream datos, indice;
    int cuantos = 0;

    static juce::uint32 crc (const juce::MemoryBlock& b)
    {
        juce::uint32 c = ~0u;
        for (size_t i = 0; i < b.getSize(); ++i) { c ^= (juce::uint8) b[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0u); }
        return ~c;
    }

    void mete (const std::string& nombre, const juce::String& texto, bool utf8, bool roto = false)
    {
        juce::MemoryBlock b (texto.toRawUTF8(), texto.getNumBytesAsUTF8());
        const auto donde = (int) datos.getDataSize();
        const auto suma = (int) (crc (b) ^ (roto ? 1u : 0u));
        auto comun = [&] (juce::MemoryOutputStream& o)
        {
            o.writeShort (20); o.writeShort (utf8 ? 0x800 : 0); o.writeShort (0); o.writeInt (0);
            o.writeInt (suma); o.writeInt ((int) b.getSize()); o.writeInt ((int) b.getSize());
            o.writeShort ((short) nombre.size()); o.writeShort (0);
        };
        datos.writeInt (0x04034b50); comun (datos);
        datos.write (nombre.data(), nombre.size());
        datos.write (b.getData(), b.getSize());
        indice.writeInt (0x02014b50); indice.writeShort (20); comun (indice);
        indice.writeShort (0); indice.writeShort (0); indice.writeShort (0); indice.writeInt (0); indice.writeInt (donde);
        indice.write (nombre.data(), nombre.size());
        ++cuantos;
    }

    juce::File guarda (const juce::File& f)
    {
        const int donde = (int) datos.getDataSize(), largo = (int) indice.getDataSize();
        datos.write (indice.getData(), indice.getDataSize());
        datos.writeInt (0x06054b50); datos.writeShort (0); datos.writeShort (0); datos.writeShort ((short) cuantos); datos.writeShort ((short) cuantos);
        datos.writeInt (largo); datos.writeInt (donde); datos.writeShort (0);
        f.replaceWithData (datos.getData(), datos.getDataSize());
        return f;
    }
};

void zips (const juce::File& dir)
{
    auto saca = [&] (const juce::File& z, const char* a, juce::StringArray& mal)
    {
        Intake::Contents c;
        juce::StringArray r;
        if (const auto x = Intake::look (z, c); x.failed()) return juce::StringArray { "look: " + x.getErrorMessage() };
        const auto to = dir.getChildFile (a);
        if (const auto x = Intake::unpack (c, to, [] (double) { return true; }, &mal); x.failed()) return juce::StringArray { "unpack: " + x.getErrorMessage() };
        for (auto& f : to.findChildFiles (juce::File::findFiles, true)) r.add (f.getRelativePathFrom (to).replaceCharacter ('\\', '/'));
        r.sort (false);
        return r;
    };
    const auto bien = u ("GUIÓN CRÍTICO (v2).txt|ÁUDIOS (año)/señal ñ (1).wav");
    juce::StringArray mal;

    {
        Zip z;          // Mac: UTF-8 sin la marca y con las tildes sueltas
        z.mete ("GUIO\xcc\x81N CRI\xcc\x81TICO (v2).txt", "LOC: uno", false);
        z.mete ("A\xcc\x81UDIOS (an\xcc\x83o)/sen\xcc\x83\x61l n\xcc\x83 (1).wav", "x", false);
        z.mete ("__MACOSX/._GUIO\xcc\x81N CRI\xcc\x81TICO (v2).txt", "x", false);
        auto r = saca (z.guarda (dir.getChildFile ("mac.zip")), "mac", mal);
        ver (r.joinIntoString ("|") == bien && mal.isEmpty(), "zip de Mac: tildes, enes y paréntesis", r.joinIntoString ("|") + mal.joinIntoString (","));
    }
    {
        Zip z;          // 7-Zip: con la marca
        z.mete ("GUI\xc3\x93N CR\xc3\x8dTICO (v2).txt", "LOC: uno", true);
        z.mete ("\xc3\x81UDIOS (a\xc3\xb1o)/se\xc3\xb1\x61l \xc3\xb1 (1).wav", "x", true);
        auto r = saca (z.guarda (dir.getChildFile ("7z.zip")), "7z", mal);
        ver (r.joinIntoString ("|") == bien, "zip con la marca UTF-8", r.joinIntoString ("|"));
    }
    {
        Zip z;          // Windows en espanol: pagina 850, sin marca y con las barras al reves
        z.mete ("GUI\xe0N CR\xd6TICO (v2).txt", "LOC: uno", false);
        z.mete ("\xb5UDIOS (a\xa4o)\\se\xa4\x61l \xa4 (1).wav", "x", false);
        auto r = saca (z.guarda (dir.getChildFile ("win.zip")), "win", mal);
        ver (r.joinIntoString ("|") == bien, "zip de Windows con la página 850", r.joinIntoString ("|"));
    }
    {
        Zip z;          // uno roto no para a los demas, y los signos que Windows no admite se cambian
        z.mete ("bueno.txt", "LOC: uno", true);
        z.mete ("roto.wav", "x", true, true);
        z.mete ("que: \"raro\"?.wav", "x", true);
        z.mete ("../fuera.wav", "x", true);
        auto r = saca (z.guarda (dir.getChildFile ("mixto.zip")), "mixto", mal);
        ver (r.contains ("bueno.txt") && r.size() >= 2 && ! dir.getChildFile ("fuera.wav").exists(), "zip: uno que falla no para a los demás", r.joinIntoString ("|"));
        ver (mal.size() >= 1 && mal.joinIntoString (" ").contains ("roto"), "zip: y se dice cuál", mal.joinIntoString (" | "));
    }
}

//==============================================================================
void guiones()
{
    using ScriptPlan::Use;
    auto lee = [] (const char* t) { return ScriptPlan::read (ScriptText::cellsOf (juce::StringArray::fromLines (u (t)))); };
    const auto p = lee ("LA CASA DEL NORTE\n30\nTOTAL: Lo recuerdo todo.\nLOC/GRAF: NADIE VOLVIÓ\nTOTAL: Era mi casa.\nVERSIONES\nLa casa del norte, estreno el lunes 4 de mayo a las 22:00\n"
                        "La casa del norte, estreno el próximo lunes a las 22:00\nLa casa del norte, mañana a las 22:00\nLa casa del norte, los lunes a las 22:00\n15 \nTOTAL: Lo recuerdo todo.\nLOC/GRAF: NADIE VOLVIÓ");
    ver (p.title == "LA CASA DEL NORTE" && p.durations == std::vector<int> { 30, 15 }, "guion: «30» y «15» solos son las duraciones", p.title + " " + juce::String ((int) p.durations.size()));
    int treinta = 0, quince = 0, loc = 0, cierres = 0;
    for (auto& l : p.lines)
    {
        treinta += l.seconds == 30 ? 1 : 0;
        quince += l.seconds == 15 ? 1 : 0;
        loc += l.use == Use::narration && l.text == u ("NADIE VOLVIÓ") ? 1 : 0;
        cierres += l.seconds == 0 && l.version > 0 && l.use == Use::narration ? 1 : 0;
    }
    ver (treinta == 3 && quince == 2, "guion: lo que sigue es de esa duración", juce::String (treinta) + " " + juce::String (quince));
    ver (loc == 2, "guion: LOC/GRAF es locución, sin la etiqueta", juce::String (loc));
    ver (cierres == 4 && p.versions == 4, "guion: cada línea de VERSIONES es una, y para todas las duraciones", juce::String (cierres) + " de " + juce::String (p.versions));
    ver (! p.warnings.joinIntoString (" ").contains (u ("duración")), "guion: y no avisa de que falten", p.warnings.joinIntoString (" | "));

    const auto q = lee ("PIEZA\n30\"\nGRAF/LOC: Uno\nGFX + LOC: Dos\nGFX: Tres\nCIERRES\n1. Este lunes\n2. Mañana");
    int dichas = 0;
    for (auto& l : q.lines) dichas += l.use == Use::narration ? 1 : 0;
    ver (dichas == 4 && q.versions == 2, "guion: la etiqueta doble vale en cualquier orden, y los cierres numerados siguen igual", juce::String (dichas) + " " + juce::String (q.versions));
    ver (lee ("PIEZA\nLOC: Uno\n7\nLOC: Dos").durations.empty(), "guion: un número suelto que no es una duración, no cuenta");
}

//==============================================================================
Exporter::Result exporta (te::Edit& e, const juce::File& carpeta, const juce::Array<te::AudioTrack*>& t)
{
    Exporter::Job j;
    j.folder = carpeta;
    for (auto* x : t) j.tracks.add (x->itemID);
    return Exporter::run (e, j);
}

void llaves (StudioEngine& studio, MainComponent& main, const juce::File& dir)
{
    studio.createSession ("Llaves", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    auto& um = e.getUndoManager();
    const auto audio = studio.getSessionFile().getSiblingFile ("Audio");
    auto tono = [&] (const char* n, double hz) { return escribir (audio.getChildFile (n), 6.0, [hz] (double t) { return 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * t); }); };
    auto *voz = TrackHelpers::addAudioTrack (e, true, "Voz"), *mus = TrackHelpers::addAudioTrack (e, true, u ("Música")), *ref = TrackHelpers::addAudioTrack (e, true, "Ref");
    voz->insertWaveClip ("v", tono ("v.wav", 440.0), { { en (0), en (6) }, {} }, false);
    mus->insertWaveClip ("m", tono ("m.wav", 300.0), { { en (0), en (6) }, {} }, false);
    ref->insertWaveClip ("r", tono ("r.wav", 900.0), { { en (0), en (6) }, {} }, false);

    auto* carpeta = Folders::add (e, "Stems");
    Stems::setFolder (*carpeta, true);
    auto *sv = Routing::addGroupTrack (e, "Stem Voz"), *sm = Routing::addGroupTrack (e, u ("Stem Música"));
    for (auto* s : { sv, sm }) Folders::moveInto (*s, carpeta);
    Routing::setOutput (*voz, { OT::group, sv->itemID.toString(), {} });
    Routing::setOutput (*mus, { OT::group, sm->itemID.toString(), {} });
    auto* llave = Routing::addKeyBus (e, "Llave");
    Routing::addSend (*voz, *llave);
    auto comp = e.getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {});
    TrackHelpers::insertPluginAt (sm->pluginList, comp, 0, true);
    ver (Sidechain::setSource (*comp, llave), "llave: puesta en el compresor de la música");

    // Y por donde sale cada una: Tracktion lo guardaba por su numero, y al deshacer salian por otra
    auto destinos = [&e]
    {
        juce::StringArray s;
        for (auto* t : te::getAudioTracks (e)) if (auto* d = t->getOutput().getDestinationTrack()) s.add (t->getName() + ">" + d->getName());
        s.sort (false);
        return s.joinIntoString (", ");
    };

    // Meter, sacar, mover y deshacer
    auto* nada = Routing::addFxTrack (e, "Nada");
    Routing::setOutput (*nada, { OT::none, {}, {} });
    auto* oido = Routing::addFxTrack (e, "Oido");
    Routing::setOutput (*oido, { OT::listen, {}, {} });
    Reference::set (*ref, 0);
    const juce::Array<te::AudioTrack*> propias { llave, nada, oido, ref };
    juce::Array<OT> antes;
    for (auto* t : propias) antes.add (Routing::currentOutput (*t).type);
    auto iguales = [&] { juce::String s; for (int i = 0; i < propias.size(); ++i) if (Routing::currentOutput (*propias[i]).type != antes[i]) s << propias[i]->getName() << " "; return s; };
    ver (antes[0] == OT::keyOnly && antes[1] == OT::none && antes[2] == OT::listen && antes[3] == OT::reference, "salidas propias: las cuatro, al empezar");
    const auto sale0 = destinos();
    ver (sale0.contains (u ("Música>Stem Música")) && sale0.contains (u ("Stem Música>Stems")) && sale0.contains ("Voz>Stem Voz"), "destinos: al empezar", sale0);
    um.beginNewTransaction();
    for (auto* t : propias) Folders::moveInto (*t, carpeta);
    ver (destinos() == sale0, "destinos: iguales al meter pistas en la carpeta", destinos());
    ver (iguales().isEmpty() && Folders::parentOf (*llave) == carpeta, "meter en la carpeta no cambia ninguna", iguales());
    um.undo();
    ver (iguales().isEmpty() && Folders::parentOf (*llave) == nullptr, "deshacerlo, tampoco", iguales());
    ver (destinos() == sale0, "destinos: iguales al deshacer", destinos());
    um.redo();
    um.beginNewTransaction();
    auto* otra = Folders::add (e, "Otra");
    Folders::moveInto (*carpeta, otra);
    ver (iguales().isEmpty(), "mover la carpeta entera, tampoco", iguales());
    const auto sale1 = destinos();
    ver (sale1.contains (u ("Stem Música>Stems")) && sale1.contains ("Stem Voz>Stems") && sale1.contains (u ("Música>Stem Música")), "destinos: con la carpeta movida", sale1);
    for (auto* t : propias) Folders::moveInto (*t, nullptr);
    ver (iguales().isEmpty(), "sacarlas, tampoco", iguales());
    um.undo();
    ver (iguales().isEmpty() && Folders::parentOf (*llave) == carpeta, "y deshacer lo deja como estaba", iguales());
    ver (destinos() == sale0, "destinos: como al empezar", destinos());
    um.beginNewTransaction();
    Folders::prepareForDeletion (*carpeta);
    ver (iguales().isEmpty(), "quitar la carpeta, tampoco", iguales());
    um.undo();
    ver (destinos() == sale0, "destinos: y al deshacerlo", destinos());

    // Los stems y la mezcla
    auto r = exporta (e, dir.getChildFile ("Bien"), { sv, sm });
    ver (r.ok && ! r.warnings.joinIntoString (" ").contains (u ("no suman")), "exportar: con la llave callada, los stems suman la mezcla", r.warnings.joinIntoString (" | "));
    e.getMasterVolumePlugin()->setVolumeDb (-7.0f);
    r = exporta (e, dir.getChildFile ("Master"), { sv, sm });
    ver (r.ok && ! r.warnings.joinIntoString (" ").contains (u ("no suman")), "exportar: el volumen del master no cuenta como diferencia", r.warnings.joinIntoString (" | "));
    ver (Routing::keysHeard (e).isEmpty(), "llave: en «Solo llave» no hay nada que avisar");
    Routing::setOutput (*llave, { OT::group, carpeta->itemID.toString(), {} });
    r = exporta (e, dir.getChildFile ("Mal"), { sv, sm });
    ver (r.ok && r.warnings.joinIntoString (" ").contains (u ("no suman")) && r.warnings.joinIntoString (" ").contains (u ("«Llave»")), "exportar: si la llave suena, lo dice con su nombre", r.warnings.joinIntoString (" | "));
    r = exporta (e, dir.getChildFile ("Solas"), { voz, mus });
    ver (r.ok && ! r.warnings.joinIntoString (" ").contains (u ("no suman")), "exportar: con pistas sueltas no se comprueba", r.warnings.joinIntoString (" | "));
    ver (Routing::keysHeard (e).size() == 1 && Routing::keysHeard (e)[0] == llave, "llave: se sabe que suena");

    // Al abrir, lo ofrece
    comp = nullptr;             // antes que la sesion
    e.getMasterVolumePlugin()->setVolumeDb (0.0f);
    studio.saveSession();
    const auto archivo = studio.getSessionFile();
    studio.closeSession();
    studio.openSession (archivo);
    auto aviso = [] { return dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()); };
    const bool sale = hasta ([&] { return aviso() != nullptr; }, 6000);
    ver (sale && aviso()->getName() == u ("La llave suena en la mezcla"), "llave: al abrir, avisa");
    if (sale)
    {
        ver (! Routing::isKeyOnly (*pista (*studio.getEdit(), "Llave")), "llave: y no la cambia sola");
        for (auto* h : aviso()->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (h); b != nullptr && b->getButtonText().startsWith ("Poner")) { b->triggerClick(); break; }
        ver (hasta ([&] { return Routing::isKeyOnly (*pista (*studio.getEdit(), "Llave")); }, 3000), "llave: con un clic, a «Solo llave»");
        studio.getEdit()->getUndoManager().undo();
        ver (! Routing::isKeyOnly (*pista (*studio.getEdit(), "Llave")), "llave: y se deshace");
        studio.getEdit()->getUndoManager().redo();
    }
    juce::ignoreUnused (main);

    // Plantilla propia: la carpeta nace con lo suyo dentro y la llave, callada y puesta
    ver (UserTemplates::saveSession (*studio.getEdit(), "General", "Propia").wasOk(), "plantilla: guardada");
    juce::String id;
    for (auto& t : UserTemplates::sessions()) if (t.name == "Propia") id = t.id();
    studio.closeSession();
    ver (id.isNotEmpty() && studio.createSession ("De plantilla", id, "25", 0).wasOk(), "plantilla: sesión nueva con ella");
    if (auto* n = studio.getEdit())
    {
        auto *c = pista (*n, "Stems"), *k = pista (*n, "Llave"), *m = pista (*n, u ("Stem Música"));
        ver (c != nullptr && Folders::contents (*c).contains (m) && Folders::contents (*c).contains (pista (*n, "Stem Voz")) && Folders::contents (*c).contains (k), "plantilla: los stems están dentro de la carpeta", juce::String (c != nullptr ? Folders::contents (*c).size() : -1));
        ver (k != nullptr && Routing::isKeyOnly (*k), "plantilla: la llave, en «Solo llave»");
        auto* p = m != nullptr ? TrackHelpers::getInserts (m->pluginList).getFirst() : nullptr;
        ver (p != nullptr && Sidechain::source (*p) == k, "plantilla: y sigue siendo la llave del compresor");
    }
}

//==============================================================================
struct Dedo
{
    juce::Component& c;
    juce::Time ahora = juce::Time::getCurrentTime();
    void evento (juce::Point<float> p, int m)
    {
        juce::ModifierKeys::currentModifiers = m;
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        c.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p, m, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }
    void arrastrar (juce::Point<float> a, juce::Point<float> b)
    {
        const int boton = juce::ModifierKeys::leftButtonModifier;
        ahora += juce::RelativeTime::seconds (1.0);
        evento (a, 0); esperar (30); evento (a, boton);
        if (a != b) for (int i = 1; i <= 5; ++i) { evento (a + (b - a) * ((float) i / 5.0f), boton); esperar (20); }
        evento (b, 0); esperar (120);
    }
    void clic (juce::Point<float> a) { arrastrar (a, a); }
};

void rodajes (StudioEngine& studio, MainComponent& main, juce::ApplicationCommandManager& commands, Tarjeta& tarjeta)
{
   #if JUCE_WINDOWS
    studio.createSession ("Rodajes", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    auto& tr = e.getTransport();
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
    auto* a = TrackHelpers::addAudioTrack (e, false, "A");
    a->insertWaveClip ("a", escribir (studio.getSessionFile().getSiblingFile ("Audio").getChildFile ("a.wav"), 20.0, [] (double) { return 0.1f; }), { { en (6), en (8) }, {} }, false);
    auto* ciclo = Markers::addCycle (e, 10.0, 12.0, "Pieza");
    esperar (400);
    tarjeta.ctx = tr.getCurrentPlaybackContext();
    Tarjeta::velocidad = 1.0;       // al parar se mira el reloj, para saber si se ha llevado el cursor mientras sonaba
    if (! tarjeta.isThreadRunning()) tarjeta.conectar (tr.getCurrentPlaybackContext());
    auto* vista = dentroDe<EditView> (main);
    vista->rebuildIfNeeded();
    vista->zoomTo (40.0, 0.0, 0.0f);
    esperar (300);
    Dedo r { main };
    auto fila = [&] (double s, int y) { return main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), (float) (vista->getHeight() - EditView::scrollSize - vista->lanesHeight() + vista->rowTop (0) + y))); };
    auto regla = [&] (double s, int y) { return main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), (float) (EditView::infoHeight + EditView::toolbarHeight + y))); };
    auto ventana = [] (juce::Component& c) { return (HWND) c.getPeer()->getNativeHandle(); };
    auto tecla = [&] (HWND h, int k) { PostMessageW (h, WM_KEYDOWN, (WPARAM) k, 1); PostMessageW (h, WM_KEYUP, (WPARAM) k, (LPARAM) 0xC0000001); };
    auto ahora = [&] { return tr.getCurrentPlaybackContext()->getPosition().inSeconds(); };

    // Pulsa la barra y mira donde empieza, donde se para sola (o la para) y donde queda el cursor
    struct Toma { double desde = -1.0, hasta = -1.0, cursor = -1.0; bool sola = false; };
    auto barra = [&] (HWND h, double maximo = 4.0)
    {
        Toma t;
        tecla (h, VK_SPACE);
        for (int i = 0; i < 500 && ! tr.isPlaying(); ++i) esperar (5);
        if (! tr.isPlaying())
        {
            auto *f = juce::Component::getCurrentlyFocusedComponent(), *m = juce::Component::getCurrentlyModalComponent();
            std::printf ("la barra no arranca: ocupada %d, foco %s, modal %s, cursor %.3f, contexto %d\n", (int) PlayKey::isBusy(), f != nullptr ? typeid (*f).name() : "-", m != nullptr ? m->getName().toRawUTF8() : "-",
                         tr.getPosition().inSeconds(), (int) (tr.getCurrentPlaybackContext() != nullptr));
            return t;
        }
        t.desde = ahora();
        const auto fin = juce::Time::getMillisecondCounter() + (juce::uint32) (maximo * 1000.0 / Tarjeta::velocidad) + 500;
        while (tr.isPlaying() && juce::Time::getMillisecondCounter() < fin) { t.hasta = ahora(); esperar (5); }
        t.sola = ! tr.isPlaying();
        if (! t.sola) { tecla (h, VK_SPACE); hasta ([&] { return ! tr.isPlaying(); }, 2000); }
        esperar (60);
        t.cursor = tr.getPosition().inSeconds();
        return t;
    };
    auto di = [] (const Toma& t) { return juce::String (t.desde, 2) + " a " + juce::String (t.hasta, 2) + (t.sola ? " sola" : "") + ", cursor " + juce::String (t.cursor, 2); };
    auto cerca = [] (double x, double y, double m) { return std::abs (x - y) < m; };
    auto va = [&] (const Toma& t, double desde, double fin, double cursor) { return cerca (t.desde, desde, 0.3) && t.sola && cerca (t.hasta, fin, 0.35) && cerca (t.cursor, cursor, 0.01); };

    commands.invokeDirectly (Cmd::togglePreRoll, false);
    commands.invokeDirectly (Cmd::togglePostRoll, false);
    Recorder::setPreRoll (e, 1.0);
    Recorder::setPostRoll (e, 0.5);
    tr.setPosition (en (2.0));
    const auto principal = ventana (main);

    // 1. Un clip elegido con el raton, este donde este el cursor
    r.clic (fila (7.0, 60));
    ver (ClipOps::movable (studio.getSelectionManager()).size() == 1, "rodaje: clic en el clip");
    auto t = barra (principal);
    ver (va (t, 5.0, 8.5, 6.0), "rodaje: con un clip elegido, desde antes hasta después", di (t));
    t = barra (principal);
    ver (va (t, 5.0, 8.5, 6.0), "rodaje: y otra vez, igual", di (t));

    // 2. El cursor llevado a otro sitio con un clic en la regla: manda el
    r.clic (regla (4.0, 60));
    const double puesto = tr.getPosition().inSeconds();
    t = barra (principal, 1.5);
    ver (cerca (puesto, 4.0, 0.1) && cerca (t.desde, puesto - 1.0, 0.3) && ! t.sola && cerca (t.cursor, puesto, 0.01), "rodaje: solo con el cursor, desde antes de él y vuelve", juce::String (puesto, 2) + ": " + di (t));

    // 3. Marcador de ciclo elegido
    r.clic (regla (11.0, 28));
    ver (vista->isCyclePicked (*ciclo), "rodaje: clic en el marcador de ciclo");
    t = barra (principal);
    ver (va (t, 9.0, 12.5, 10.0), "rodaje: con un marcador de ciclo", di (t));

    // 4. Un tramo, arrastrando en la mitad de arriba de la pista
    r.arrastrar (fila (13.0, 12), fila (14.0, 12));
    ver (vista->hasTimeSelection(), "rodaje: tramo marcado con el ratón");
    if (vista->hasTimeSelection())
    {
        const auto b = vista->selectionBounds();
        t = barra (principal);
        ver (va (t, b.start - 1.0, b.end + 0.5, b.start), "rodaje: con un tramo", di (t));

        // 5. Desde otra ventana
        commands.invokeDirectly (Cmd::mixerWindow, false);
        esperar (500);
        juce::Component* mezcla = nullptr;
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* c = juce::Desktop::getInstance().getComponent (i); c != &main && c->isVisible() && dynamic_cast<juce::DocumentWindow*> (c) != nullptr) mezcla = c;
        ver (mezcla != nullptr, "rodaje: la Mezcla en su ventana");
        if (mezcla != nullptr)
        {
            juce::Component::unfocusAllComponents();
            t = barra (ventana (*mezcla));
            ver (va (t, b.start - 1.0, b.end + 0.5, b.start), "rodaje: con la tecla en otra ventana, lo mismo", di (t));
        }

        // 6. Grabar en ese tramo, sin poner el pinchazo: pre-roll, entra, sale y post-roll
        r.arrastrar (fila (13.0, 12), fila (14.5, 12));
        const auto g = vista->selectionBounds();
        for (auto* in : e.getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice) { [[maybe_unused]] auto x = in->setTarget (a->itemID, false, nullptr, 0); in->setRecordingEnabled (a->itemID, true); break; }
        esperar (300);
        tarjeta.ctx = tr.getCurrentPlaybackContext();
        const int clips = a->getClips().size();
        const auto zona = tr.getLoopRange();
        const auto orden = commands.getKeyMappings()->findCommandForKeyPress (juce::KeyPress (juce::KeyPress::numberPadMultiply));
        ver (TrackHelpers::isArmed (*a), "rodaje: pista armada");
        if (orden == Cmd::record && mezcla != nullptr) tecla (ventana (*mezcla), VK_MULTIPLY);
        else commands.invokeDirectly (Cmd::record, false);
        const bool graba = hasta ([&] { return tr.isRecording(); }, 3000);
        const double entra = ahora();
        hasta ([&] { return ! tr.isPlaying(); }, 5000);
        esperar (400);
        te::Clip* nuevo = nullptr;
        for (auto* c : a->getClips()) if (cerca (c->getPosition().getStart().inSeconds(), g.start, 0.02) && cerca (c->getPosition().getEnd().inSeconds(), g.end, 0.06)) nuevo = c;
        ver (graba && cerca (entra, g.start - 1.0, 0.35), "rodaje: grabar en el tramo entra con pre-roll", juce::String (entra, 2) + (orden == Cmd::record ? " (tecla en la Mezcla)" : ""));
        ver (nuevo != nullptr && a->getClips().size() > clips, "rodaje: graba justo el tramo", juce::String (a->getClips().size() - clips));
        ver (! Recorder::isPunchOn (e) && tr.getLoopRange() == zona, "rodaje: y la zona de la regla y el pinchazo quedan como estaban");
        for (auto* in : e.getAllInputDevices()) in->setRecordingEnabled (a->itemID, false);
        if (mezcla != nullptr) commands.invokeDirectly (Cmd::mixerWindow, false);
        esperar (300);
    }

    // 7. Sin nada de lo que hace falta, dice por que
    {
        juce::String dicho;
        auto* rec = studio.getRecorder();
        rec->tell = [&] (const juce::String& s) { dicho = s; };
        r.clic (regla (3.0, 60));
        vista->clearTimeSelection();
        studio.getSelectionManager().deselectAll();
        vista->pickCycle (nullptr);
        Recorder::setPreRollOn (e, false);
        barra (principal, 0.6);
        ver (dicho.contains ("post-roll"), "rodaje: solo con post-roll y nada elegido, dice qué falta", dicho);
        Recorder::setPreRollOn (e, true);
        dicho = {};
        tr.setPosition (en (0.0));
        barra (principal, 0.6);
        ver (dicho.contains (u ("principio de la sesión")), "rodaje: al principio, dice que no hay nada antes", dicho);
        rec->tell = [vista] (const juce::String& s) { vista->showNotice (s); };
    }
    tr.stop (false, false);
   #else
    juce::ignoreUnused (studio, main, commands, tarjeta);
   #endif
}

//==============================================================================
void ventanas (StudioEngine& studio, juce::ApplicationCommandManager& commands, const juce::File& capturas)
{
    auto foto = [&] (juce::Component& c, const juce::String& n, float escala)
    {
        if (capturas == juce::File()) return;
        auto f = capturas.getChildFile (n);
        f.deleteFile();
        juce::FileOutputStream o (f);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, escala), o);
    };

    // Una lista atenuada tapa lo que tiene debajo: sin eso quedaba el texto de antes
    {
        CheckList lista;
        lista.setSize (300, 100);
        std::vector<CheckList::Item> v (4);
        for (int i = 0; i < 4; ++i) v[(size_t) i].name = "Marcador " + juce::String (i);
        lista.setItems (v);
        auto pinta = [&] (juce::Colour fondo) { juce::Image im (juce::Image::ARGB, 300, 100, true); juce::Graphics g (im); g.fillAll (fondo); lista.paintEntireComponent (g, false); return im; };
        for (bool puesta : { true, false })
        {
            lista.setEnabled (puesta);
            const auto x = pinta (juce::Colours::red), y = pinta (juce::Colours::blue);
            int distintos = 0;
            for (int i = 4; i < 296; i += 3) for (int k = 4; k < 96; k += 3) distintos += x.getPixelAt (i, k) != y.getPixelAt (i, k) ? 1 : 0;
            ver (distintos == 0, puesta ? "lista: tapa lo de debajo" : "lista: atenuada, también", juce::String (distintos));
        }
    }

    // Ajustes > Audio: nada encima de nada, a varias escalas y en pequeno
    auto nueva = [&] (int orden)
    {
        juce::Array<juce::Component*> antes;
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i) if (juce::Desktop::getInstance().getComponent (i)->isVisible()) antes.add (juce::Desktop::getInstance().getComponent (i));
        commands.invokeDirectly (orden, false);
        esperar (600);
        juce::ResizableWindow* w = nullptr;
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* c = dynamic_cast<juce::ResizableWindow*> (juce::Desktop::getInstance().getComponent (i)); c != nullptr && c->isVisible() && ! antes.contains (c)) w = c;
        return w;
    };
    auto cierra = [] (juce::ResizableWindow* w)
    {
        if (auto* d = dynamic_cast<juce::DialogWindow*> (w)) { d->closeButtonPressed(); if (d->isCurrentlyModal()) d->exitModalState (0); }
        else if (auto* x = dynamic_cast<juce::DocumentWindow*> (w)) x->closeButtonPressed();
        esperar (300);
    };

    if (auto* w = nueva (Cmd::settings))
    {
        std::function<juce::String (juce::Component&)> pisados = [&] (juce::Component& c)
        {
            juce::String s;
            juce::Array<juce::Component*> v;
            for (auto* h : c.getChildren())
                if (h->isVisible() && h->getWidth() > 0 && (dynamic_cast<juce::Button*> (h) != nullptr || dynamic_cast<juce::ComboBox*> (h) != nullptr || dynamic_cast<juce::Label*> (h) != nullptr || dynamic_cast<juce::Slider*> (h) != nullptr || dynamic_cast<juce::ListBox*> (h) != nullptr || dynamic_cast<juce::AudioDeviceSelectorComponent*> (h) != nullptr)) v.add (h);
            for (int i = 0; i < v.size(); ++i)
                for (int k = i + 1; k < v.size(); ++k)
                    if (const auto x = v[i]->getBounds().getIntersection (v[k]->getBounds()); x.getWidth() > 2 && x.getHeight() > 2) s << v[i]->getName() << "/" << v[k]->getName() << " ";
            for (auto* h : c.getChildren()) if (h->isVisible()) s << pisados (*h);
            return s;
        };
        auto* tabs = dentroDe<juce::TabbedComponent> (*w);
        if (tabs != nullptr) for (int i = 0; i < tabs->getNumTabs(); ++i) if (tabs->getTabNames()[i] == "Audio") tabs->setCurrentTabIndex (i);
        for (auto [ancho, alto] : { std::pair { w->getWidth(), w->getHeight() }, { 620, 420 }, { 900, 700 } })
        {
            w->setSize (ancho, alto);
            esperar (250);
            const auto s = pisados (*w);
            ver (s.isEmpty(), "ajustes de audio: nada pisado", juce::String (w->getWidth()) + " x " + juce::String (w->getHeight()) + " " + s);
            for (float x : { 1.0f, 1.25f, 1.5f }) foto (*w->getContentComponent(), "k1-ajustes-" + juce::String (w->getWidth()) + "-" + juce::String (juce::roundToInt (x * 100)) + ".png", x);
        }
        cierra (w);
    }
    else ver (false, "ajustes: no se abre");

    // El sitio y el tamano se recuerdan, y ninguna se queda delante de los demas programas
    for (int orden : { (int) Cmd::textWindow, (int) Cmd::showMarkers, (int) Cmd::exportMix, (int) Cmd::settings })
    {
        const auto n = commands.getNameOfCommand (orden);
        auto* w = nueva (orden);
        if (w == nullptr) { ver (false, "ventana: se abre", n); continue; }
        ver (! w->isAlwaysOnTop(), "ventana: no se pone delante de todo", n);
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        auto b = w->getBounds();
        b.setPosition (area.getX() + 60, area.getY() + 70);
        if (w->isResizable()) b.setSize (juce::jmin (area.getWidth() - 100, b.getWidth() + 34), juce::jmin (area.getHeight() - 120, b.getHeight() - 10));
        w->setBounds (b);
        esperar (200);
        b = w->getBounds();
        cierra (w);
        w = nueva (orden);
        ver (w != nullptr && w->getBounds() == b, "ventana: recuerda sitio y tamaño", n + " " + b.toString() + (w != nullptr ? " / " + w->getBounds().toString() : juce::String()));
        if (w != nullptr) cierra (w);
    }
    juce::ignoreUnused (studio);
}
} // namespace

int pruebasReal (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Real";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-real-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    zips (dir);
    guiones();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        Tarjeta tarjeta (studio.getEngine());
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        const int sitio = (int) (GetCurrentProcessId() / 4 % 128);
        main.setBounds (-6000 - 1600 * (sitio % 8), 13000 + 1000 * (sitio / 8), 1500, 900);     // cada copia en su sitio: si otra la tapa, el raton no llega
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary);
        main.setVisible (true);
        esperar (300);
        llaves (studio, main, dir);
        rodajes (studio, main, commands, tarjeta);
        ventanas (studio, commands, capturas);
        studio.closeSession();
        esperar (200);
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}

//==============================================================================
/** «TxStudioUiTests salidas»: Master en 1-2 y escucha en 9-10, con muchos cambios seguidos. Por 1-2 sale siempre la mezcla, a la muestra y con cada
    canal en su sitio; por 9-10, lo mismo mas lo de «Solo escucha»; por las demas, nada. */
int pruebasSalidas()
{
    const char* app = "TxSound Studio Pruebas Salidas";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-salidas-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        auto& motor = studio.getEngine();
        Tarjeta tarjeta (motor, 12);
        studio.createSession ("Salidas", "vacia", "25", 0);
        auto& e = *studio.getEdit();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
        const auto audio = studio.getSessionFile().getSiblingFile ("Audio");
        auto fija = [&] (const char* n, float v) { return escribir (audio.getChildFile (n), 300.0, [v] (double) { return v; }); };
        auto *a = TrackHelpers::addAudioTrack (e, true, "A"), *b = TrackHelpers::addAudioTrack (e, true, "B"), *oido = TrackHelpers::addAudioTrack (e, true, "Oido"), *ref = TrackHelpers::addAudioTrack (e, true, "Ref");
        a->insertWaveClip ("a", fija ("a.wav", 0.1f), { { en (0), en (300) }, {} }, false);
        b->insertWaveClip ("b", fija ("b.wav", 0.02f), { { en (0), en (300) }, {} }, false);
        oido->insertWaveClip ("o", fija ("o.wav", 0.3f), { { en (0), en (300) }, {} }, false);
        ref->insertWaveClip ("r", fija ("r.wav", 0.5f), { { en (0), en (300) }, {} }, false);
        Routing::setOutput (*ref, { OT::none, {}, {} });
        b->getVolumePlugin()->setPan (-1.0f);           // solo a la izquierda: asi se ve si los canales se cruzan
        Routing::setOutput (*oido, { OT::listen, {}, {} });
        auto outs = Routing::getHardwareOutputs (motor);
        ver (outs.size() >= 5, "salidas: hay pares de sobra", juce::String (outs.size()));
        if (outs.size() < 5) return 1;
        Routing::setMasterOutput (motor, *outs[0]);
        Monitor::setOutput (motor, Routing::getHardwareOutputs (motor)[4]);
        esperar (300);

        juce::SpinLock cerrojo;
        float mayor[12] {}, menor[12] {};
        tarjeta.alBloque = [&] (const juce::AudioBuffer<float>& x)
        {
            const juce::SpinLock::ScopedLockType l (cerrojo);
            for (int c = 0; c < 12; ++c) { const auto r = x.findMinMax (c, 0, x.getNumSamples()); mayor[c] = juce::jmax (mayor[c], r.getEnd()); menor[c] = juce::jmin (menor[c], r.getStart()); }
        };
        auto& tr = e.getTransport();
        tr.ensureContextAllocated (true);
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.play (false);
        tarjeta.hasta (0.5);
        struct Medida { float m[12] {}; bool fijo[12] {}; };
        auto mide = [&]
        {
            esperar (110);
            { const juce::SpinLock::ScopedLockType l (cerrojo); for (int c = 0; c < 12; ++c) { mayor[c] = -9.0f; menor[c] = 9.0f; } }
            esperar (60);
            Medida r;
            const juce::SpinLock::ScopedLockType l (cerrojo);
            for (int c = 0; c < 12; ++c) { r.m[c] = mayor[c]; r.fijo[c] = mayor[c] - menor[c] < 1.0e-6f; }
            return r;
        };

        bool soloA = false, soloB = false, mudoA = false, mudoOido = false, dim = false;
        int refPuesta = -1, mal = 0;
        float panA = 0.0f;
        juce::String que, peor;
        juce::Random azar (11);
        const auto t0 = juce::Time::getMillisecondCounter();
        int cambios = 0;
        const auto limpio = mide();
        const float unoL = limpio.m[0], unoR = limpio.m[1];
        ver (unoL > unoR && unoR > 0.05f && std::abs (limpio.m[8] - unoL - 0.3f) < 0.01f, "salidas: 1-2 la mezcla; 9-10, la mezcla y lo de «Solo escucha»", juce::String (unoL, 4) + " " + juce::String (unoR, 4) + " / " + juce::String (limpio.m[8], 4));

        for (; cambios < 260 && juce::Time::getMillisecondCounter() - t0 < 90000; ++cambios)
        {
            switch (azar.nextInt (9))
            {
                case 0: soloA = ! soloA; a->setSolo (soloA); que = "solo A"; break;
                case 1: soloB = ! soloB; b->setSolo (soloB); que = "solo B"; break;
                case 2: mudoA = ! mudoA; a->setMute (mudoA); que = "mute A"; break;
                case 3: refPuesta = refPuesta < 0 ? azar.nextInt (3) : -1; Reference::set (*ref, refPuesta); if (refPuesta < 0) Routing::setOutput (*ref, { OT::none, {}, {} }); que = "referencia"; break;
                case 4: Reference::listen (e, refPuesta >= 0 && azar.nextBool() ? refPuesta : -1); que = "oir referencia"; break;
                case 5: dim = ! dim; Monitor::set (motor, { dim ? -9.0f : 0.0f, azar.nextBool(), azar.nextBool(), azar.nextBool() }); que = "monitor"; break;
                case 6: mudoOido = ! mudoOido; Listen::set (*oido, true); oido->setMute (mudoOido); que = "escucha"; break;
                case 7: Monitor::setOutput (motor, Routing::getHardwareOutputs (motor)[azar.nextBool() ? 4 : 3]); que = "salida de la escucha"; break;
                case 8: panA = panA == 0.0f ? 0.5f : 0.0f; tr.setPosition (en (5.0 + azar.nextInt (100))); que = "posicion"; break;
            }
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            if (! tr.isPlaying()) tr.play (false);
            if (refPuesta < 0 && ref->isSolo (false)) ref->setSolo (false);

            // Lo que tiene que salir por el Master. Con solo, solo eso; la referencia y lo de la escucha, nunca
            const bool hay = soloA || soloB;
            const float sa = mudoA || (hay && ! soloA) ? 0.0f : unoR, sb = hay && ! soloB ? 0.0f : unoL - unoR;
            bool bien = false;
            Medida m;
            for (int vez = 0; vez < 12 && ! bien; ++vez)        // el cambio tarda un momento en llegar a la tarjeta
            {
                m = mide();
                bien = std::abs (m.m[0] - sa - sb) < 2.0e-5f && std::abs (m.m[1] - sa) < 2.0e-5f && m.fijo[0] && m.fijo[1];
                for (int c : { 2, 3, 4, 5, 10, 11 }) bien = bien && m.m[c] == 0.0f && m.fijo[c];
            }
            if (! bien)
            {
                ++mal;
                if (peor.isEmpty()) { peor << que << " (" << cambios << "): esperado " << juce::String (sa + sb, 4) << " " << juce::String (sa, 4) << ", sale"; for (float x : m.m) peor << " " << juce::String (x, 4); }
            }
        }
        ver (mal == 0 && cambios > 60, "salidas: tras cada cambio, por 1-2 sale la mezcla exacta y por las demás nada", juce::String (cambios) + " cambios, " + juce::String (mal) + " mal. " + peor);
        // «Comprobar salidas»: con todo bien, lo dice; con una pista que se cuela por el Master, tambien
        soloA = soloB = false;
        a->setSolo (false); b->setSolo (false); a->setMute (false); oido->setMute (true); a->getVolumePlugin()->setPan (0.0f);
        Reference::listen (e, -1);
        Routing::setOutput (*ref, { OT::none, {}, {} });
        Routing::setOutput (*oido, { OT::none, {}, {} });
        Monitor::set (motor, {});
        Monitor::setOutput (motor, Routing::getHardwareOutputs (motor)[4]);
        // Con algo que se mueva: una constante no dice nada del retraso
        auto* tono = TrackHelpers::addAudioTrack (e, true, "Tono");
        tono->insertWaveClip ("t", escribir (audio.getChildFile ("t.wav"), 300.0, [] (double t) { return 0.1f * (float) std::sin (t * (500.0 + 40.0 * std::sin (t))); }), { { en (0), en (300) }, {} }, false);
        esperar (400);
        tr.setPosition (en (5.0));
        if (! tr.isPlaying()) tr.play (false);
        auto comprueba = [&]
        {
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            esperar (300);
            OutputCheck k (e, 2.0);
            hasta ([&] { return k.isDone(); }, 8000);
            return k.finish();
        };
        auto r = comprueba();
        ver (r.compared && r.differenceDb < -90.0f && r.roomCompared && r.roomDifferenceDb < -90.0f, "comprobar salidas: todo bien, y lo dice", r.text);
        ver (r.channels.size() == 12 && r.channels[0].peakDb > -40.0f && r.channels[8].peakDb > -40.0f && r.channels[4].peakDb < -150.0f, "comprobar salidas: lo que sale por cada una");
        ver (r.text.contains ("Diferencia: ") && r.masterDb > -30.0f, "comprobar salidas: con la mezcla de verdad", juce::String (r.masterDb, 1));
        // Si algo se cuela por el par del Master detras de la mezcla, tiene que decirlo
        {
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            OutputCheck::extraForTests = 0.001f;
            const auto x = comprueba();
            OutputCheck::extraForTests = 0.0f;
            ver (x.compared && std::abs (x.differenceDb + 60.0f) < 1.0f && x.verdict.joinIntoString (" ").contains ("NO sale solo la mezcla"), "comprobar salidas: si se cuela algo, lo dice", x.verdict.joinIntoString (" | "));
        }
        Routing::setOutput (*ref, { OT::device, Routing::getHardwareOutputs (motor)[2]->getDeviceID(), {} });
        r = comprueba();
        ver (r.compared && r.differenceDb < -90.0f && r.channels[4].peakDb > -10.0f && r.verdict.joinIntoString (" ").contains (u ("También sale sonido por: 5, 6")), "comprobar salidas: una pista por otro par", r.verdict.joinIntoString (" | "));
        tr.stop (false, false);
        tarjeta.stopThread (2000);
        Monitor::set (motor, {});
        Monitor::setOutput (motor, nullptr);
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
