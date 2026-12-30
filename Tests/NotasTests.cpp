// «TxStudioUiTests notas [carpeta]»: las notas de Chema tras probar la 0.65.0 (0.66 y 0.67).
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/AafImport.h"
#include "engine/AafSort.h"
#include "engine/Exporter.h"
#include "engine/Monitor.h"
#include "engine/PanLaw.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackGain.h"
#include "engine/TrackHelpers.h"
#include "engine/WorkProfile.h"
#include "ui/LevelMeter.h"
#include "ui/MainComponent.h"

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
    ver (ref != nullptr && loc != nullptr && Routing::isNoOutput (*ref) && ! Routing::isNoOutput (*loc), "guia: al importar, «Loc referencia» nace en Sin salida");
    if (ref == nullptr) return;
    ver (nivel (mezcla (e, dir.getChildFile ("m.wav"), 0.0, 3.0), 0.5, 2.5) > 0.2f, "guia: la locucion si suena");
    Routing::setOutput (*ref, {});
    entra (10.0);
    ver (ref->getClips().size() == 2 && ! Routing::isNoOutput (*ref), "guia: si el usuario le da salida, otra importacion la respeta", juce::String (ref->getClips().size()));
    e.getUndoManager().undo();
}
}

int pruebasNotas (const juce::File& capturas)
{
    juce::ignoreUnused (capturas);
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
        main.setBounds (-6000, 6000, 1400, 860);
        medidores (studio, main, commands, dir);
        contador (studio, main);
        referencias (studio, main, dir);
        guia (studio, dir);
        studio.closeSession();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos;
}
