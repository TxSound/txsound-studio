// «TxStudioUiTests notas [carpeta]»: las notas de Chema tras probar la 0.65.0 (0.66 y 0.67).
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/AafImport.h"
#include "engine/AafSort.h"
#include "engine/Exporter.h"
#include "engine/Monitor.h"
#include "engine/PanLaw.h"
#include "engine/Reference.h"
#include "engine/Listen.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Markers.h"
#include "engine/Solo.h"
#include "engine/TrackGain.h"
#include "engine/TrackGroups.h"
#include "engine/TrackMatch.h"
#include "engine/TrackTools.h"
#include "engine/TrackHelpers.h"
#include "engine/WorkProfile.h"
#include "ui/CommentBox.h"
#include "ui/Dialogs.h"
#include "ui/EditView.h"
#include "ui/LevelMeter.h"
#include "ui/MarkerWindow.h"
#include "ui/MixerView.h"
#include "ui/TrackMatchPanel.h"
#include "ui/MainComponent.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
bool casi (double a, double b, double m) { return std::abs (a - b) <= m; }

template <typename T> void todos (juce::Component& c, std::vector<T*>& r)
{
    for (auto* h : c.getChildren())
        if (h->isVisible())
        {
            if (auto* t = dynamic_cast<T*> (h)) r.push_back (t);
            todos<T> (*h, r);
        }
}

float seno1k (double t, float a)    { return a * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * t); }

/** El medidor de una pista mono, con el panorama en cualquier sitio. */
void medidores (StudioEngine& studio, MainComponent& main, juce::ApplicationCommandManager& commands, const juce::File& dir)
{
    studio.createSession ("Medidor", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
    auto* t = TrackHelpers::addAudioTrack (e, false, "Mono");
    const auto onda = escribir (dir.getChildFile ("tono.wav"), 60.0, [] (double x) { return seno1k (x, 0.25f); });     // -12 dBFS
    t->insertWaveClip ("tono", onda, { zona (0, 60), {} }, false);
    commands.invokeDirectly (Cmd::toggleMixer, false);
    esperar (300);
    Tarjeta tarjeta (studio.getEngine());
    auto& tr = e.getTransport();
    tr.setLoopRange (zona (0.0, 59.0));
    tr.looping = true;
    tr.ensureContextAllocated (true);
    esperar (300);
    tarjeta.conectar (tr.getCurrentPlaybackContext());
    tr.play (false);
    tarjeta.hasta (0.5);
    std::vector<LevelMeter*> m;
    todos (main, m);
    ver (! m.empty(), "medidor: el de la pista");
    if (m.empty()) return;
    auto& medidor = *m[0];
    auto* v = t->getVolumePlugin();
    int avisos = 0;
    const auto gancho = te::txsTrackLevels;
    te::txsTrackLevels = [&] (te::Track& x, float& l, float& r) { gancho (x, l, r); if (&x == t) ++avisos; };
    auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
    const auto unidades = MeterStyle::get();

    for (auto ley : { te::PanLawLinear, te::PanLaw3dBCenter, te::PanLaw6dBCenter })
    {
        PanLaw::set (e, ley);
        for (const char* unidad : { "dbfs", "rms", "lufsm" })
        {
            const auto& todas = MeterStyle::units();
            if (std::none_of (todas.begin(), todas.end(), [&] (auto& x) { return juce::String (x.id) == unidad; })) { ver (false, "medidor: unidad", unidad); continue; }
            auto s = unidades;
            s.unit = unidad;
            MeterStyle::set (s, ajustes);
            juce::StringArray visto;
            float menor = 100.0f, mayor = -200.0f;
            for (float p : { 0.0f, 1.0f, -1.0f, 0.5f })
            {
                v->setPan (p);
                esperar (juce::String (unidad) == "dbfs" ? 500 : 700);
                const float x = medidor.shown (0);
                visto.add (juce::String (x, 1));
                menor = juce::jmin (menor, x);
                mayor = juce::jmax (mayor, x);
            }
            ver (menor > -40.0f && mayor - menor < 0.3f, ("medidor mono: igual en el centro y en los lados, ley " + juce::String ((int) ley) + ", " + unidad).toRawUTF8(), visto.joinIntoString (" "));
        }
    }

    MeterStyle::set (unidades, ajustes);
    v->setPan (1.0f);
    float l = -100.0f, r = -12.0f;
    te::txsTrackLevels (*t, l, r);
    ver (l == r && l > -20.0f && avisos > 0, "medidor mono: a las controladoras, lo mismo por los dos lados", juce::String (l, 1) + ", " + juce::String (avisos));
    te::txsTrackLevels = gancho;

    TrackHelpers::setStereo (*t, true);
    ver (! PanLaw::metersMono (*t), "medidor: una estereo se mide como siempre");
    TrackHelpers::setStereo (*t, false);
    tr.stop (false, false);
    tr.looping = false;
    tarjeta.stopThread (2000);

    // «Ajustar al objetivo»: la misma ganancia con el panorama donde este
    PanLaw::set (e, te::PanLawLinear);
    for (auto clase : { MeterDetector::Kind::peak, MeterDetector::Kind::momentary })
    {
        juce::StringArray dichos;
        float menor = 100.0f, mayor = -200.0f;
        for (float p : { 0.0f, 1.0f, -1.0f })
        {
            v->setPan (p);
            const auto res = TrackGain::fit (e, { { t, clase, -18.0f } });
            const float g = res.items.empty() ? 99.0f : res.items[0].gain;
            dichos.add (juce::String (g, 2));
            menor = juce::jmin (menor, g);
            mayor = juce::jmax (mayor, g);
            e.getUndoManager().undo();
        }
        ver (mayor - menor < 0.1f && mayor < 0.0f && (clase != MeterDetector::Kind::peak || casi (mayor, -6.0, 0.1)), "ajustar al objetivo: igual con el panorama a un lado", dichos.joinIntoString (" "));
    }
    v->setPan (0.0f);
    commands.invokeDirectly (Cmd::toggleMixer, false);
}

void contador (StudioEngine& studio, MainComponent& main)
{
    using D = SessionTc::Display;
    studio.createSession ("Contador", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    e.tempoSequence.getTempo (0)->setBpm (120.0);
    juce::String error;
    auto en = [&] (const char* s) { error.clear(); const auto t = SessionTc::parseBars (e, s, error); return t ? *t : -1.0; };
    ver (casi (en ("17"), 32.0, 1e-6) && casi (en ("17.3"), 33.0, 1e-6) && casi (en ("17.3.480"), 33.25, 1e-6) && en ("1") == 0.0, "compases: 17, 17.3 y 17.3.480");
    ver (casi (en ("17 | 3 | 480"), 33.25, 1e-6) && casi (en ("17,3"), 33.0, 1e-6), "compases: tambien como los ensena");
    const bool mal = en ("0") < 0 && en ("17.5") < 0 && error.contains ("4") && en ("hola") < 0 && en ("") < 0 && en ("3.2.960") < 0 && en ("1.2.3.4") < 0;
    ver (mal && error.isNotEmpty(), "compases: lo que no vale se rechaza y se explica", error);
    e.tempoSequence.insertTimeSig (te::BeatPosition::fromBeats (8.0))->numerator = 3;
    ver (en ("2.4") > 0 && en ("4.4") < 0 && casi (en ("4"), 5.5, 1e-6), "compases: con cambio a 3/4", juce::String (en ("4"), 4));
    bool ida = true;
    for (double t : { 0.0, 1.0, 3.75, 5.5, 7.123, 12.0 })
        for (auto d : { D::timecode, D::bars, D::minSec })
        {
            const auto s = SessionTc::formatAs (e, t, d);
            const auto x = SessionTc::parseAs (e, s, error, d);
            const bool va = x && casi (*x, t, d == D::timecode ? 0.0401 : 0.0011) && SessionTc::formatAs (e, *x, d) == s;
            if (! va) error << " " << t << " -> " << s << " -> " << (x ? *x : -1.0) << " " << (x ? SessionTc::formatAs (e, *x, d) : juce::String());
            ida = ida && va;
        }
    // En la ventana: el editor se abre en el formato que se ve y entiende lo mismo
    esperar (300);          // la barra de transporte sale al avisar de que hay sesion
    std::vector<juce::Label*> letras;
    todos (main, letras);
    juce::Label* visor = nullptr;
    for (auto* l : letras) if (HelpCatalog::isTagged (*l, "transport.counter")) visor = l;
    ver (visor != nullptr, "contador: esta");
    if (visor != nullptr)
    {
        SessionTc::setDisplay (e, D::bars);
        e.getTransport().setPosition (seg (0.0));
        esperar (200);
        visor->showEditor();
        auto* ed = visor->getCurrentTextEditor();
        ver (ed != nullptr && ed->getText() == "1 | 1 | 000", "contador en compases: al hacer clic sigue en compases", ed != nullptr ? ed->getText() : juce::String());
        if (ed != nullptr) ed->setText ("2.3", false);
        visor->hideEditor (false);
        esperar (100);
        ver (casi (e.getTransport().getPosition().inSeconds(), 3.0, 1e-3), "contador en compases: se escribe 2.3 y va", juce::String (e.getTransport().getPosition().inSeconds(), 3));
        SessionTc::setDisplay (e, D::timecode);
    }
    ver (ida, "contador: lo que ensena se puede escribir, en los tres formatos", error);
}

/** Con «Mezcla» puesta, las referencias no se oyen nunca. */
void referencias (StudioEngine& studio, MainComponent& main, const juce::File& dir)
{
    studio.createSession ("Referencias", "vacia", "25", 0);
    auto* e = studio.getEdit();
    while (te::getAudioTracks (*e).size() > 0) e->deleteTrack (te::getAudioTracks (*e).getFirst());
    const auto fuerte = escribir (dir.getChildFile ("ref.wav"), 30.0, [] (double t) { return seno1k (t, 0.5f); });
    TrackHelpers::addAudioTrack (*e, false, "Voz");
    for (int i = 0; i < 3; ++i) main.addReference (i, fuerte);
    ver (Reference::find (*e, 2) != nullptr, "referencias: A, B y C");

    auto prueba = [&] (const juce::String& que, std::function<void (Tarjeta&)> haz, bool graba = false, int salidas = 2)
    {
        e = studio.getEdit();
        auto& tr = e->getTransport();
        Tarjeta tarjeta (studio.getEngine(), salidas);
        auto outs = Routing::getHardwareOutputs (studio.getEngine());
        if (salidas > 2)            // el master por un par y el Control Room por otro
        {
            ver (outs.size() >= 2, "referencias: tarjeta con dos pares");
            if (outs.size() >= 2) { Routing::setMasterOutput (studio.getEngine(), *outs[0]); Monitor::setOutput (studio.getEngine(), outs[1]); }
        }
        tr.ensureContextAllocated (true);
        esperar (200);
        std::atomic<bool> mide { false };
        std::atomic<float> pico { 0.0f };
        std::atomic<int> bloques { 0 };
        tarjeta.alBloque = [&] (auto& b) { if (mide) { pico = juce::jmax (pico.load(), b.getMagnitude (0, b.getNumSamples())); ++bloques; } };
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.setPosition (seg (1.0));
        mide = true;
        if (graba) tr.record (false); else tr.play (false);
        const bool anda = tarjeta.hasta (1.3);
        haz (tarjeta);
        esperar (400);
        ver (anda && bloques > 50 && Reference::listening() == -1 && pico < 1.0e-4f, ("referencias calladas: " + que).toRawUTF8(), juce::String (pico.load(), 5));
        // Y de verdad estaban sonando por dentro: con A elegida se oye
        Reference::listen (*e, 0);
        pico = 0.0f;
        esperar (300);
        const float con = pico;
        Reference::listen (*e, -1);
        esperar (150);
        pico = 0.0f;
        esperar (150);
        ver (con > 0.05f && pico < 1.0e-4f, ("referencias: se oye A al elegirla y calla al volver a Mezcla: " + que).toRawUTF8(), juce::String (con, 4) + " " + juce::String (pico.load(), 5));
        tr.stop (false, false);
        tarjeta.stopThread (2000);
        e->getUndoManager().clearUndoHistory();
        if (salidas > 2) Monitor::setOutput (studio.getEngine(), nullptr);
    };

    prueba ("al reproducir", [] (Tarjeta&) {});
    auto voz = [&] { for (auto* t : te::getAudioTracks (*e)) if (t->getName() == "Voz") return t; return te::getAudioTracks (*e).getFirst(); };
    prueba ("con otra pista en solo", [&] (Tarjeta&) { voz()->setSolo (true); });
    voz()->setSolo (false);
    prueba ("con ellas en solo", [&] (Tarjeta&) { for (int i = 0; i < 3; ++i) Reference::find (*e, i)->setSolo (true); });
    for (int i = 0; i < 3; ++i) Reference::find (*e, i)->setSolo (false);
    e->getTransport().setLoopRange (zona (1.0, 1.6));
    e->getTransport().looping = true;
    prueba ("con ciclo", [&] (Tarjeta& t) { t.hasta (3.0); });
    e->getTransport().looping = false;
    TrackHelpers::setArmed (*voz(), true);
    prueba ("al grabar", [] (Tarjeta&) {}, true);
    TrackHelpers::setArmed (*voz(), false);
    Reference::listen (*e, 1);
    {
        Exporter::Job j;
        j.folder = dir.getChildFile ("Mezcla");
        const auto r = Exporter::run (*e, j);
        ver (r.ok, "referencias: se exporta", r.error);
    }
    Reference::listen (*e, -1);
    prueba ("tras exportar", [] (Tarjeta&) {});
    Reference::measure (*e, 0, true);
    prueba ("tras medirlas", [] (Tarjeta&) {});
    prueba ("con el Control Room por su propia salida", [] (Tarjeta&) {}, false, 4);
    e->getUndoManager().beginNewTransaction();
    Reference::set (*Reference::find (*e, 1), -1);
    e->getUndoManager().undo();
    esperar (200);
    prueba ("tras deshacer que B deje de serlo", [] (Tarjeta&) {});
    Reference::listen (*e, 2);
    studio.saveSession();
    const auto f = studio.getSessionFile();
    studio.closeSession();
    ver (studio.openSession (f).wasOk(), "referencias: se abre");
    prueba ("al abrir la sesion, aunque se guardara con C elegida", [] (Tarjeta&) {});
}

/** La pista «Loc referencia» que crea Studio al repartir un AAF. */
void guia (StudioEngine& studio, const juce::File& dir)
{
    ver (WorkProfile::isGuide ("Loc referencia") && WorkProfile::isGuide (u ("Voz guía")) && WorkProfile::isGuide ("Loc ref 2") && ! WorkProfile::isGuide (u ("Música ref"))
             && ! WorkProfile::isGuide (u ("Locución")) && ! WorkProfile::isGuide ("Refuerzos") && ! WorkProfile::isGuide ("Efectos"), "guia: que pistas lo son");
    studio.createSession ("Guia", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
    const auto onda = escribir (dir.getChildFile ("loc.wav"), 4.0, [] (double t) { return seno1k (t, 0.3f); });

    auto entra = [&] (double at)
    {
        Aaf::Document d;
        d.tracks.resize (2);
        const char* nombres[] { "LOC_promo.wav", "Loc ref v2.wav" };
        for (int i = 0; i < 2; ++i)
        {
            d.tracks[(size_t) i].number = i + 1;
            d.tracks[(size_t) i].name = "A" + juce::String (i + 1);
            Aaf::Clip c;
            c.name = nombres[i];
            c.start = 0.0;
            c.length = 3.0;
            d.tracks[(size_t) i].clips.push_back (c);
        }
        Aaf::Prepared p;
        for (auto& t : d.tracks)
        {
            Aaf::Prepared::Lane l { t.name, false, &t, {} };
            Aaf::Prepared::Item it;
            it.clip = &t.clips[0];
            it.file = onda;
            l.items.push_back (it);
            p.lanes.push_back (l);
        }
        Aaf::Placement w;
        w.start = at;
        w.sessionAtStart = false;
        w.markers = w.video = false;
        const auto r = AafSort::sort (e, d, p, {}, WorkProfile::load (WorkProfile::general()), w);
        Aaf::apply (e, r->document, r->prepared, r->where);
    };
    auto pista = [&] (const char* n) -> te::AudioTrack* { for (auto* t : te::getAudioTracks (e)) if (t->getName() == u (n)) return t; return nullptr; };
    entra (0.0);
    auto *ref = pista ("Loc referencia"), *loc = pista ("Locución");
    ver (ref != nullptr && loc != nullptr && Listen::is (*ref) && ! Listen::is (*loc), "guia: al importar, «Loc referencia» nace en Solo escucha");
    if (ref == nullptr) return;
    ver (nivel (mezcla (e, dir.getChildFile ("m.wav"), 0.0, 3.0), 0.5, 2.5) > 0.2f, "guia: la locucion si suena");
    Routing::setOutput (*ref, {});
    entra (10.0);
    ver (ref->getClips().size() == 2 && ! Routing::isNoOutput (*ref), "guia: si el usuario le da salida, otra importacion la respeta", juce::String (ref->getClips().size()));
    e.getUndoManager().undo();
}

//==============================================================================
//  0.67
//==============================================================================
template <typename T> T* dentro (juce::Component& c, std::function<bool (T&)> f = {})
{
    std::vector<T*> r;
    todos (c, r);
    for (auto* x : r) if (! f || f (*x)) return x;
    return nullptr;
}

struct Dedo
{
    juce::Component& c;
    juce::Time ahora = juce::Time::getCurrentTime();

    void evento (float x, float y, int m)
    {
        juce::ModifierKeys::currentModifiers = m;
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        c.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, { x, y }, m, juce::MouseInputSource::defaultPressure,
                                       juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }

    void bajar (float x, float y, int m = 0)    { ahora += juce::RelativeTime::seconds (1.0); evento (x, y, m); esperar (30); evento (x, y, m | juce::ModifierKeys::leftButtonModifier); }
    void llevar (float x, float y, int m = 0)   { evento (x, y, m | juce::ModifierKeys::leftButtonModifier); esperar (30); }
    void soltar (float x, float y, int m = 0)   { evento (x, y, m); esperar (100); }

    void arrastrar (float x1, float y1, float x2, float y2, int m = 0)
    {
        bajar (x1, y1, m);
        for (int i = 1; i <= 5; ++i) llevar (x1 + (x2 - x1) * (float) i / 5.0f, y1 + (y2 - y1) * (float) i / 5.0f, m);
        soltar (x2, y2, m);
    }
};

te::Clip* clipEn (te::AudioTrack& t, int i = 0)         { return i < t.getClips().size() ? t.getClips()[i] : nullptr; }
double ini (te::Clip* c)                                { return c != nullptr ? c->getPosition().getStart().inSeconds() : -1.0; }
double fin (te::Clip* c)                                { return c != nullptr ? c->getPosition().getEnd().inSeconds() : -1.0; }

void panoramaNuevas (MainComponent& main)
{
    StartScreen* inicio = dentro<StartScreen> (main);
    ver (inicio != nullptr && inicio->getSound().pan == te::PanLaw3dBCenter, "ley de panorama: la pantalla de inicio viene en -3 dB");
    bool todas = true;
    for (auto& c : PanLaw::choices()) todas = todas && juce::String (c.help).length() > 20;
    ver (todas, "ley de panorama: cada opcion se explica");
}

void nombres (te::Edit& e, const juce::File& dir)
{
    using namespace TrackMatch;
    auto par = [] (const char* a, const char* b) { return score (read (u (a)), read (u (b))); };
    ver (par ("01_Kick In", "Bombo") > 1 && par ("BD-01", "Kick") > 1 && par ("Snare_top_03", "Caja") > 1 && par ("OH L", "Overheads") > 1
          && par ("vox lead 2", u ("Voz principal").toRawUTF8()) > 1 && par ("Bajo DI", "Bass") > 1 && par ("GTR 1", "Guitarra") > 1, "por el nombre: los que son lo mismo se parecen");
    ver (par ("Kick", "Caja") <= 0 && par ("Audio 1", "Bajo") <= 0 && par ("Snare", "Overhead") <= 0 && par ("03", "Pista 03") <= 0, "por el nombre: los que no, no");
    ver (par ("Lead", "Lead") > 1 && par ("Loop 2", "Loop") > 1 && par (u ("Acústica").toRawUTF8(), "Acustica") > 1 && par ("Base", "Base") > 1
          && par ("Lead", "Lead Guitar") <= 0 && par ("Loop 1", "Loop 2") <= 0, "por el nombre: el mismo nombre vale, aunque sea un adjetivo");
    ver (par ("Tom 2", "Tom 2") > par ("Tom 2", "Tom 1"), "por el nombre: el numero desempata");
    ver (read ("OHL").side == 'L' && read ("Room_R").side == 'R' && read ("Vocal").side == 0 && read ("Tom L").words == read ("tom_r").words, "por el nombre: el lado, tambien pegado");

    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());
    auto pista = [&] (const char* n, bool st = false) { return TrackHelpers::addAudioTrack (e, st, u (n)); };
    auto *bombo = pista ("Bombo"), *caja = pista ("Caja"), *oh = pista ("OH", true), *bajo = pista ("Bajo"), *voz = pista ("Voz");
    auto onda = [&] (const char* n, float v) { return escribir (dir.getChildFile (u (n)), 1.0, [v] (double) { return v; }); };
    std::vector<Source> s;
    for (auto [n, v] : { std::pair ("07 OH_R.wav", 0.3f), { "01 Kick.wav", 0.1f }, { "02 Snare.wav", 0.2f }, { "06 OH_L.wav", 0.25f }, { "Bass DI.wav", 0.15f }, { "Lead Vox.wav", 0.12f }, { "Theremin.wav", 0.11f } })
        s.push_back ({ onda (n, v), 1, 1.0 });
    auto rows = propose (e, s);
    ver (rows.size() == 6 && rows[0].files.size() == 2 && rows[0].files[0].file.getFileName() == "06 OH_L.wav", "por el nombre: 06 OH_L y 07 OH_R van juntos aunque el numero cambie", juce::String ((int) rows.size()));

    s[0].file = onda ("OH_R.wav", 0.3f);
    s[3].file = onda ("OH_L.wav", 0.25f);
    rows = propose (e, s);
    auto de = [&] (const char* n) -> const Row* { for (auto& r : rows) for (auto& f : r.files) if (f.file.getFileName() == n) return &r; return nullptr; };
    ver (rows.size() == 6 && de ("OH_L.wav") == de ("OH_R.wav") && de ("OH_L.wav")->files[0].file.getFileName() == "OH_L.wav" && de ("OH_L.wav")->track == oh->itemID, "por el nombre: OH_L y OH_R, juntos a la estereo");
    ver (de ("01 Kick.wav")->track == bombo->itemID && de ("02 Snare.wav")->track == caja->itemID && de ("Bass DI.wav")->track == bajo->itemID && de ("Lead Vox.wav")->track == voz->itemID, "por el nombre: cada uno a la suya");
    ver (! de ("Theremin.wav")->track.isValid() && de ("Theremin.wav")->name() == "Theremin" && de ("OH_L.wav")->name() == "OH", "por el nombre: lo que no encaja, a una nueva");

    auto& um = e.getUndoManager();
    um.beginNewTransaction ("Importar");
    const int antes = te::getAudioTracks (e).size();
    const auto mal = apply (e, rows, 4.0);
    bool sitio = true;
    for (auto* t : te::getAudioTracks (e)) sitio = sitio && t->getClips().size() == 1 && casi (ini (clipEn (*t)), 4.0, 1e-6);
    ver (mal.isEmpty() && te::getAudioTracks (e).size() == antes + 1 && sitio, "por el nombre: todos empiezan en el mismo punto", mal.joinIntoString (", "));
    um.undo();
    bool vacias = te::getAudioTracks (e).size() == antes;
    for (auto* t : te::getAudioTracks (e)) vacias = vacias && t->getClips().isEmpty();
    ver (vacias, "por el nombre: un solo deshacer lo quita todo");
}

void mejoras (StudioEngine& studio, MainComponent& main, juce::ApplicationCommandManager& commands, const juce::File& dir, const juce::File& capturas)
{
    auto foto = [&] (juce::Component& c, const char* n)
    {
        if (capturas == juce::File()) return;
        auto f = capturas.getChildFile (n);
        f.deleteFile();
        juce::FileOutputStream o (f);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
    };

    panoramaNuevas (main);
    if (auto* inicio = dentro<StartScreen> (main)) foto (*inicio, "67-inicio.png");
    studio.createSession ("Mejoras", "vacia", "25", 0);
    auto& e = *studio.getEdit();
    auto& um = e.getUndoManager();
    nombres (e, dir.getChildFile ("Fuera"));
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

    std::vector<te::AudioTrack*> p;
    const auto onda = escribir (dir.getChildFile ("uno.wav"), 10.0, [] (double x) { return seno1k (x, 0.25f); });
    for (auto* n : { "Bombo", "Caja", "OH L", "OH R", "Voz con un nombre largo de verdad para la cabecera" })
    {
        p.push_back (TrackHelpers::addAudioTrack (e, false, u (n)));
        p.back()->insertWaveClip ("uno", onda, { zona (2, 8), {} }, false);
    }
    esperar (300);
    Dedo r { main };
    auto lleva = [&] (juce::Point<float> a, juce::Point<float> b) { r.arrastrar (a.x, a.y, b.x, b.y); esperar (50); };
    auto clic = [&] (juce::Point<float> a, int teclas = 0) { r.bajar (a.x, a.y, teclas); r.soltar (a.x, a.y, teclas); r.soltar (a.x, a.y); };
    auto centro = [&] (juce::Component& c) { return main.getLocalPoint (&c, c.getLocalBounds().getCentre()).toFloat(); };
    auto* vista = dentro<EditView> (main);
    ver (vista != nullptr, "edicion a la vista");
    if (vista == nullptr) return;
    vista->rebuildIfNeeded();
    esperar (300);
    auto en = [&] (int fila, double s) { return main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s),
                                              (float) (vista->getHeight() - EditView::scrollSize - vista->lanesHeight() + vista->rowTop (fila) + 50))); };
    auto elegidos = [&] { return ClipOps::movable (studio.getSelectionManager()); };

    // 6. Mute de clip
    clic (en (0, 5));
    ver (elegidos().size() == 1 && elegidos()[0] == clipEn (*p[0]), "clic: elige el clip");
    clic (en (1, 5), juce::ModifierKeys::shiftModifier);
    commands.invokeDirectly (Cmd::muteClips, false);
    ver (clipEn (*p[0])->isMuted() && clipEn (*p[1])->isMuted() && ! clipEn (*p[2])->isMuted(), "mute de clip: los dos elegidos");
    e.getTransport().ensureContextAllocated();
    for (int i = 1; i < 5; ++i) p[(size_t) i]->setMute (true);
    ver (nivel (mezcla (e, dir.getChildFile ("m1.wav"), 0.0, 6.0), 3.0, 5.0) < 1e-4f, "mute de clip: no suena ni se exporta");
    foto (main, "67-mute.png");
    um.undo();
    ver (! clipEn (*p[0])->isMuted() && ! clipEn (*p[1])->isMuted(), "mute de clip: se deshace en un paso");
    ver (nivel (mezcla (e, dir.getChildFile ("m2.wav"), 0.0, 6.0), 3.0, 5.0) > 0.1f, "mute de clip: y vuelve a sonar");
    for (auto* t : p) t->setMute (false);
    um.redo();
    clic (en (0, 5));
    commands.invokeDirectly (Cmd::muteClips, false);
    ver (! clipEn (*p[0])->isMuted() && clipEn (*p[1])->isMuted(), "mute de clip: otra vez, lo quita");
    clipEn (*p[1])->setMuted (false);
    vista->setTimeSelection (3.0, 4.0);
    commands.invokeDirectly (Cmd::muteClips, false);
    ver (p[0]->getClips().size() == 3 && clipEn (*p[0], 1)->isMuted() && ! clipEn (*p[0])->isMuted(), "mute de clip: de un tramo, solo ese trozo", juce::String (p[0]->getClips().size()));
    um.undo();
    for (auto [perfil, tecla] : { std::pair ("protools", juce::KeyPress ('m', juce::ModifierKeys::commandModifier, 0)), { "cubase", juce::KeyPress ('m', juce::ModifierKeys::altModifier, 0) } })
    {
        juce::ApplicationCommandManager aparte;
        aparte.registerAllCommandsForTarget (&main);
        Shortcuts::applyProfile (aparte, perfil);
        ver (aparte.getKeyMappings()->findCommandForKeyPress (tecla) == Cmd::muteClips, "mute de clip: su tecla en el perfil", perfil);
    }

    // 12. El solo sigue al clip
    clic (en (2, 5));
    ver (Solo::count (e) == 0 && ! vista->isSoloFollowing(), "solo al clip: apagado de entrada");
    commands.invokeDirectly (Cmd::soloFollowsClip, false);
    clic (en (1, 5));
    ver (Solo::count (e) == 0, "solo al clip: sin ninguna en solo, el clic no pone ninguna");
    Solo::toggle (*p[0], false);
    Solo::toggle (*p[3], false);
    um.beginNewTransaction();
    const auto pasos = um.getUndoDescriptions().size();
    clic (en (1, 5));
    ver (Solo::count (e) == 1 && p[1]->isSolo (false), "solo al clip: pasa a la del clip, y con varias queda esa");
    Solo::setSafe (*p[2], true);
    clic (en (2, 5));
    ver (Solo::count (e) == 1 && p[1]->isSolo (false) && Solo::isSafe (*p[2]), "solo al clip: una protegida no cambia nada");
    Solo::setSafe (*p[2], false);
    clic (en (0, 5), juce::ModifierKeys::shiftModifier);
    ver (p[1]->isSolo (false), "solo al clip: Mayus + clic (sumar a la seleccion) no lo mueve");
    juce::ignoreUnused (pasos);
    um.beginNewTransaction();
    um.clearUndoHistory();
    Solo::follow (*p[3]);
    ver (p[3]->isSolo (false) && ! um.canUndo(), "solo al clip: no deja nada que deshacer");

    {
        Tarjeta tarjeta (studio.getEngine());
        auto& tr = e.getTransport();
        tr.setLoopRange (zona (2.5, 7.5));
        tr.looping = true;
        tr.setPosition (seg (2.5));
        tr.ensureContextAllocated (true);
        esperar (200);
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.play (false);
        tarjeta.hasta (3.0);
        auto* ctx = tr.getCurrentPlaybackContext();
        clic (en (0, 5));
        ver (tr.isPlaying() && tr.getCurrentPlaybackContext() == ctx && p[0]->isSolo (false) && Solo::count (e) == 1, "solo al clip: tambien reproduciendo, sin parar");

        // 4. El medidor de la cabecera marca lo mismo que el de Mezcla
        esperar (400);
        std::vector<LevelMeter*> m;
        todos (*vista, m);
        ver (m.size() == 5 && casi (m[0]->shown (0), -12.04, 0.3), "medidor en Edicion: uno por pista, con su nivel", m.empty() ? juce::String ("nada") : juce::String (m[0]->shown (0), 2));
        foto (main, "67-edicion.png");
        tr.stop (false, false);
        tr.looping = false;
        tr.freePlaybackContext();
    }
    Solo::clearAll (e);
    commands.invokeDirectly (Cmd::soloFollowsClip, false);

    // 9. Grupos enlazados
    using namespace TrackGroups;
    um.beginNewTransaction();
    const int g = create (e, { p[2], p[3] }, "OH", volume | mute | solo | arm | TrackGroups::select | edit);
    ver (g == 1 && members (e, g).size() == 2 && linked (*p[2], volume).size() == 2 && linked (*p[0], volume).size() == 1, "grupo: los dos OH");
    um.beginNewTransaction();
    auto* vL = p[2]->getVolumePlugin();
    auto* vR = p[3]->getVolumePlugin();
    vL->setVolumeDb (0.0f);
    um.beginNewTransaction();
    vR->setVolumeDb (vR->getVolumeDb());
    setOn (e, g, false);
    vR->setVolumeDb (-6.0f);
    setOn (e, g, true);
    um.beginNewTransaction();
    vL->volParam->parameterChangeGestureBegin();
    vL->setVolumeDb (-90.0f);
    vL->setVolumeDb (-10.0f);
    vL->volParam->parameterChangeGestureEnd();
    ver (casi (vL->getVolumeDb(), -10.0, 0.05) && casi (vR->getVolumeDb(), -16.0, 0.05), "grupo: el volumen es relativo, aunque se pase por el fondo", juce::String (vR->getVolumeDb(), 2));
    um.undo();
    ver (casi (vL->getVolumeDb(), 0.0, 0.05) && casi (vR->getVolumeDb(), -6.0, 0.05), "grupo: un deshacer los devuelve a los dos", juce::String (vR->getVolumeDb(), 2));
    juce::ModifierKeys::currentModifiers = juce::ModifierKeys (juce::ModifierKeys::altModifier);
    vL->setVolumeDb (-3.0f);
    juce::ModifierKeys::currentModifiers = {};
    ver (casi (vL->getVolumeDb(), -3.0, 0.05) && casi (vR->getVolumeDb(), -6.0, 0.05), "grupo: con Alt, solo esa", juce::String (vR->getVolumeDb(), 2));

    esperar (300);
    clic (en (2, 5));
    ver (elegidos().size() == 2 && vista->isTrackSelected (*p[3]) && ! vista->isTrackSelected (*p[1]), "grupo: elegir un clip elige el del otro", juce::String (elegidos().size()));
    um.beginNewTransaction();
    lleva (en (2, 5), en (2, 7));
    ver (casi (ini (clipEn (*p[2])), 4.0, 0.06) && casi (ini (clipEn (*p[2])), ini (clipEn (*p[3])), 1e-6) && casi (ini (clipEn (*p[0])), 2.0, 1e-6), "grupo: se mueven juntos", juce::String (ini (clipEn (*p[3]))));
    um.undo();
    lleva (en (2, fin (clipEn (*p[2]))) + juce::Point<float> (-2.0f, 0.0f), en (2, 6));
    ver (casi (fin (clipEn (*p[2])), 6.0, 0.1) && casi (fin (clipEn (*p[2])), fin (clipEn (*p[3])), 1e-6), "grupo: recortar uno recorta el otro", juce::String (fin (clipEn (*p[3]))));
    um.undo();
    ver (casi (fin (clipEn (*p[2])), 8.0, 1e-6) && casi (fin (clipEn (*p[3])), 8.0, 1e-6), "grupo: y se deshace a la vez");
    studio.getSelectionManager().deselectAll();
    vista->selectTrack (p[2]);
    e.getTransport().setPosition (seg (5.0));
    commands.invokeDirectly (Cmd::split, false);
    ver (p[2]->getClips().size() == 2 && p[3]->getClips().size() == 2 && p[1]->getClips().size() == 1, "grupo: cortar en el cursor corta en las dos");
    um.undo();

    auto cabecera = [&] (te::AudioTrack& t) -> juce::Component*
    {
        return dentro<juce::Component> (*vista, [&] (juce::Component& c) { return c.getProperties()["txTrack"].toString() == t.itemID.toString(); });
    };
    auto boton = [&] (te::AudioTrack& t, const char* n) { return dentro<juce::TextButton> (*cabecera (t), [n] (juce::TextButton& b) { return b.getButtonText() == n; }); };
    clic (centro (*boton (*p[2], "M")));
    ver (p[2]->isMuted (false) && p[3]->isMuted (false) && ! p[1]->isMuted (false), "grupo: el mute va a las dos");
    clic (centro (*boton (*p[2], "M")), juce::ModifierKeys::altModifier);
    ver (! p[2]->isMuted (false) && p[3]->isMuted (false), "grupo: Alt + mute, solo a esa");
    p[3]->setMute (false);
    clic (centro (*boton (*p[3], "S")));
    ver (p[2]->isSolo (false) && p[3]->isSolo (false) && Solo::count (e) == 2, "grupo: el solo va a las dos");
    Solo::clearAll (e);

    // Solo lo que enlaza: sin mute, la M es de una aunque la seleccion las elija a las dos
    um.beginNewTransaction();
    auto x = list (e)[0];
    x.links = volume | TrackGroups::select;
    TrackGroups::update (e, x);
    vista->selectTrack (p[2]);
    ver (vista->getSelectedTracks().size() == 2 && vista->peersFor (*p[2], mute).size() == 1 && vista->peersFor (*p[2], volume).size() == 2, "grupo: solo se enlaza lo elegido");
    commands.invokeDirectly (Cmd::toggleGroups, false);
    vista->selectTrack (p[2]);
    ver (! anyOn (e) && vista->getSelectedTracks().size() == 1, "grupo: la tecla los desactiva todos");
    commands.invokeDirectly (Cmd::toggleGroups, false);

    // 10. Comentario
    um.beginNewTransaction();
    TrackComment::set (*p[0], "SM57 dentro, D112 fuera");
    auto copia = TrackTools::duplicate (*p[0], false);
    ver (copia != nullptr && TrackComment::get (*copia) == "SM57 dentro, D112 fuera", "comentario: va con la pista duplicada");
    if (copia != nullptr) e.deleteTrack (copia);
    EditView::setTrackH (*p[0], 140);
    esperar (400);
    auto* caja = dentro<CommentBox> (*cabecera (*p[0]));
    ver (caja != nullptr && caja->getText().startsWith ("SM57") && dentro<CommentBox> (*cabecera (*p[1])) == nullptr, "comentario: en la cabecera, si hay altura");

    // 5. Ancho de las cabeceras
    const int normal = EditView::headerWidth;
    auto borde = [&] { return main.getLocalPoint (vista, juce::Point<int> (EditView::headerWidth - 3, 400)).toFloat(); };
    lleva (borde(), borde() + juce::Point<float> (80.0f, 0.0f));
    ver (casi (EditView::headerWidth, normal + 80, 3), "cabecera: se ensancha arrastrando el borde", juce::String (EditView::headerWidth));
    vista->fitHeaderWidth();
    esperar (200);
    auto* largo = dentro<juce::Label> (*cabecera (*p[4]), [&] (juce::Label& l) { return l.getText() == p[4]->getName(); });
    ver (largo != nullptr && juce::GlyphArrangement::getStringWidth (largo->getFont(), largo->getText()) + 10 <= largo->getWidth(), "cabecera: doble clic, al nombre mas largo", juce::String (EditView::headerWidth));
    ver (studio.getEngine().getPropertyStorage().getPropertiesFile().getIntValue ("txHeaderWidth") == EditView::headerWidth, "cabecera: se guarda");
    auto* pista = dynamic_cast<juce::TooltipClient*> (cabecera (*p[4]));
    ver (pista != nullptr && pista->getTooltip() == p[4]->getName(), "cabecera: el nombre entero al pasar el raton");
    foto (main, "67-ancha.png");
    vista->setHeaderWidth (normal);

    // Mezcla
    commands.invokeDirectly (Cmd::toggleMixer, false);
    esperar (500);
    foto (main, "67-mezcla.png");
    auto* mezclador = dentro<MixerView> (main);
    ver (mezclador != nullptr && dentro<CommentBox> (*mezclador) != nullptr, "comentario: en Mezcla");
    commands.invokeDirectly (Cmd::toggleComments, false);
    ver (mezclador != nullptr && dentro<CommentBox> (*mezclador) == nullptr, "comentario: se oculta");
    commands.invokeDirectly (Cmd::toggleComments, false);
    commands.invokeDirectly (Cmd::toggleMixer, false);
    esperar (200);

    // 7. Marcadores en el formato que se ve
    e.tempoSequence.getTempo (0)->setBpm (120.0);
    SessionTc::setDisplay (e, SessionTc::Display::bars);
    auto mk = Markers::add (e, 2.0);
    ver (mk != nullptr, "marcador");
    HelpCatalog ayuda;
    AppContext aqui { studio, commands, ayuda, main.getLookAndFeel() };
    editMarker (aqui, *mk, {});
    esperar (200);
    if (auto* w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()))
    {
        ver (w->getTextEditorContents ("start") == "2 | 1 | 000", "marcador: se edita en compases", w->getTextEditorContents ("start"));
        foto (*w, "67-marcador.png");
        w->getTextEditor ("start")->setText ("3.2");
        w->triggerButtonClick (T ("Aceptar"));
        esperar (200);
        ver (casi (Markers::timeOf (*mk), 4.5, 1e-3), "marcador: y se escribe en compases", juce::String (Markers::timeOf (*mk), 3));
    }
    else ver (false, "marcador: la ventana");

    // 8. La pregunta y la tabla
    vista->selectTrack (p[0]);
    vista->importFrom ({ dir.getChildFile ("Fuera/01 Kick.wav").getFullPathName(), dir.getChildFile ("Fuera/OH_L.wav").getFullPathName(), dir.getChildFile ("Fuera/OH_R.wav").getFullPathName(), dir.getChildFile ("Fuera/Theremin.wav").getFullPathName() }, false);
    esperar (300);
    auto* pregunta = juce::Component::getCurrentlyModalComponent();
    ver (pregunta != nullptr, "importar varios: pregunta");
    if (pregunta != nullptr)
    {
        foto (*pregunta, "67-pregunta.png");
        auto* b = dentro<juce::TextButton> (*pregunta, [] (juce::TextButton& t) { return t.getButtonText().contains ("por el nombre"); });
        ver (b != nullptr, "importar varios: la tercera opcion");
        if (b != nullptr) b->triggerClick();
        esperar (500);
        auto* tabla = juce::Component::getCurrentlyModalComponent();
        auto* panel = tabla != nullptr ? dentro<TrackMatchPanel> (*tabla) : nullptr;
        ver (panel != nullptr && panel->getRows().size() == 4, "importar por el nombre: con OH L y OH R en la sesion, cada uno a la suya", panel != nullptr ? juce::String ((int) panel->getRows().size()) : juce::String ("sin tabla"));
        if (panel != nullptr)
        {
            foto (*panel, "67-tabla.png");
            ver (panel->getRows()[1].track == p[2]->itemID && panel->getRows()[2].track == p[3]->itemID, "importar por el nombre: el L al L y el R al R");
            panel->choose (3, 10 + 4);              // el que no encaja, a mano a la quinta
            ver (panel->getRows()[3].track == p[4]->itemID && panel->accept.isEnabled(), "importar por el nombre: se corrige a mano");
            panel->choose (3, 10);
            ver (! panel->accept.isEnabled(), "importar por el nombre: dos en la misma pista, avisa");
            panel->choose (3, 1);
            const int antes = te::getAudioTracks (e).size();
            e.getTransport().setPosition ({});
            panel->accept.triggerClick();
            esperar (700);
            ver (te::getAudioTracks (e).size() == antes + 1 && p[0]->getClips().size() == 2 && p[2]->getClips().size() == 2, "importar por el nombre: hecho", juce::String (te::getAudioTracks (e).size()));
            um.undo();
            ver (te::getAudioTracks (e).size() == antes && p[0]->getClips().size() == 1 && p[2]->getClips().size() == 1, "importar por el nombre: un deshacer");
        }
    }

    // Lo que se guarda con la sesion
    studio.saveSession();
    const auto archivo = studio.getSessionFile();
    p.clear();
    studio.closeSession();
    esperar (200);
    studio.openSession (archivo);
    auto* o = studio.getEdit();
    ver (o != nullptr && list (*o).size() == 1 && members (*o, 1).size() == 2 && TrackComment::get (*te::getAudioTracks (*o)[0]).startsWith ("SM57"), "guardar y abrir: el grupo y el comentario siguen");
}
}

int pruebasNotas (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Notas";
    ajustesSinTarjeta (app);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-notas-" + juce::Uuid().toString());
    dir.createDirectory();
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-9000 - 1500 * (int) (GetCurrentProcessId() / 4 % 12), 11000, 1400, 860);     // cada copia en su sitio: si otra la tapa, el raton no llega
        medidores (studio, main, commands, dir);
        contador (studio, main);
        referencias (studio, main, dir);
        guia (studio, dir);
        studio.closeSession();
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        esperar (300);
        mejoras (studio, main, commands, dir, capturas);
        studio.closeSession();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
