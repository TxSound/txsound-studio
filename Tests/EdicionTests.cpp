// Pruebas de S2c: rejilla, mover y desplazar clips, carpetas, solo, linea de ganancia, deteccion de silabas,
// modos de grabacion y tomas. La grabacion es real, por un dispositivo de audio simulado (sin tarjeta).
#include "Tarjeta.h"
#include "engine/SessionTimecode.h"
#include "engine/Grid.h"
#include "engine/ClipOps.h"
#include "engine/Clipboard.h"
#include "engine/Folders.h"
#include "engine/Solo.h"
#include "engine/ClipGain.h"
#include "engine/SpeechSegments.h"
#include "engine/Recorder.h"
#include "engine/PreRecord.h"
#include "engine/Takes.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
//==============================================================================
void pruebasRejilla (te::Engine& engine, const juce::File& dir)
{
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Rejilla.txstudio"));
    auto& e = *edit;
    SessionTc::setup (e, tc::defaultRate(), 0);
    e.tempoSequence.getTempo (0)->setBpm (120.0);

    ver (Grid::isOn (e) && Grid::unit (e) == Grid::Unit::frames, "rejilla: en timecode, activa y a frames de entrada");
    ver (cerca (Grid::nearest (e, 1.051, Grid::Unit::frames), 1.04) && cerca (Grid::nearest (e, 1.6, Grid::Unit::seconds), 2.0)
         && cerca (Grid::nearest (e, 1.4, Grid::Unit::seconds), 1.0), "rejilla: frames y segundos");
    ver (cerca (Grid::nearest (e, 1.3, Grid::Unit::beats), 1.5) && cerca (Grid::nearest (e, 1.9, Grid::Unit::beats), 2.0)
         && cerca (Grid::nearest (e, 1.3, Grid::Unit::bars), 2.0) && cerca (Grid::nearest (e, 0.9, Grid::Unit::bars), 0.0),
         "rejilla: tiempos y compases (120 BPM, 4/4)");
    Grid::setOn (e, false);
    ver (cerca (Grid::snap (e, 1.051), 1.051), "rejilla quitada: no ajusta");
    Grid::setOn (e, true);
    Grid::setUnit (e, Grid::Unit::beats);
    ver (cerca (Grid::snap (e, 1.3), 1.5), "rejilla: usa la unidad de la sesion");
    ver (cerca (Grid::step (e, 1.013, Grid::Unit::frames, 2), 1.093) && cerca (Grid::step (e, 1.1, Grid::Unit::beats, -1), 0.6)
         && cerca (Grid::step (e, 1.1, Grid::Unit::bars, 1), 3.1), "nudge: frames, tiempos y compases conservan la distancia a la rejilla");

    const auto& df = *tc::findRate ("2997df");
    SessionTc::setup (e, df, *tc::parse ("00:00:58;10", df));
    const double s = Grid::nearest (e, 1.9, Grid::Unit::seconds);
    ver (SessionTc::format (e, s) == "00:01:00;02", "rejilla a segundos en 29,97 DF: el minuto empieza en ;02");
    SessionTc::setup (e, tc::defaultRate(), 0);

    // Clips
    auto wav = escribir (dir.getChildFile ("clip.wav"), 1.0, [] (double) { return 0.25f; });
    auto a = TrackHelpers::addAudioTrack (e, false, "A"), b = TrackHelpers::addAudioTrack (e, false, "B");
    auto c1 = a->insertWaveClip ("uno", wav, { { seg (2.0), seg (3.0) }, {} }, false);
    auto c2 = b->insertWaveClip ("dos", wav, { { seg (2.5), seg (3.5) }, {} }, false);
    auto c3 = b->insertWaveClip ("tres", wav, { { seg (10.0), seg (11.0) }, {} }, false);
    ClipOps::Clips bloque { c1.get(), c2.get() };
    auto en = [&] (double x, double y) { return cerca (inicioDe (c1.get()), x) && cerca (inicioDe (c2.get()), y); };

    ver (ClipOps::moveTo (bloque, 5.0) && en (5.0, 5.5), "mover al cursor: en bloque, conservando la distancia");
    ver (ClipOps::moveTo (bloque, 0.0) && en (0.0, 0.5), "mover al inicio");
    ver (ClipOps::moveTo (bloque, ClipOps::sessionEnd (e, bloque)) && en (11.0, 11.5), "mover al final: detras del ultimo clip");
    ClipOps::nudge (bloque, Grid::Unit::frames, -1);
    ver (en (10.96, 11.46), "nudge de los clips: un frame a la izquierda");
    ClipOps::moveTo (bloque, 0.02);
    ClipOps::nudge (bloque, Grid::Unit::frames, -1);
    ver (en (0.0, 0.5), "nudge: no pasa del inicio de la sesion ni deshace el bloque");
    e.getTransport().setPosition (seg (1.0));
    ClipOps::nudgeCursor (e, Grid::Unit::beats, 1);
    ver (cerca (e.getTransport().getPosition().inSeconds(), 1.5), "nudge del cursor");

    a->setColour (juce::Colours::red);
    ClipOps::setColour (*c1, juce::Colours::lime);
    ver (ClipOps::colour (*c1) == juce::Colours::lime && ClipOps::colour (*c2).isTransparent() && a->getColour() == juce::Colours::red,
         "color propio del clip, sin tocar el de la pista");
    ClipOps::setColour (*c1, {});
    ver (ClipOps::colour (*c1).isTransparent(), "y vuelta al color de la pista");
}

//==============================================================================
void pruebasPortapapeles (te::Engine& engine, const juce::File& dir)
{
    auto carpeta = [&] (const char* n) { auto d = dir.getChildFile (n); d.getChildFile ("Audio").createDirectory(); return d; };
    const auto d1 = carpeta ("Copiar 1"), d2 = carpeta ("Copiar 2");
    const auto s1 = d1.getChildFile ("Uno.txstudio"), s2 = d2.getChildFile ("Dos.txstudio");
    s1.create();
    s2.create();
    auto uno = te::createEmptyEdit (engine, s1);
    auto& e = *uno;
    auto& um = e.getUndoManager();
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    SessionTc::setup (e, tc::defaultRate(), 0);
    auto a = TrackHelpers::addAudioTrack (e, false, "A"), b = TrackHelpers::addAudioTrack (e, false, "B"), c = TrackHelpers::addAudioTrack (e, false, "C");
    const auto wav = escribir (d1.getChildFile ("Audio/rampa.wav"), 10.0, [] (double t) { return (float) t * 0.05f; });
    auto uno1 = a->insertWaveClip ("uno", wav, { { seg (2.0), seg (6.0) }, te::TimeDuration::fromSeconds (1.0) }, false);
    auto dos1 = b->insertWaveClip ("dos", wav, { { seg (5.0), seg (8.0) }, {} }, false);
    uno1->setFadeIn (te::TimeDuration::fromSeconds (0.5));
    uno1->setFadeOut (te::TimeDuration::fromSeconds (0.25));
    uno1->setGainDB (-6.0f);
    ClipGain::setRange (*uno1, 2.0, 3.0, -12.0f);
    auto en = [] (te::Clip* x, double i, double f) { return x != nullptr && std::abs (x->getPosition().getStart().inSeconds() - i) < 1.0e-6 && std::abs (x->getPosition().getEnd().inSeconds() - f) < 1.0e-6; };
    auto hay = [&] (te::AudioTrack* t, double i, double f) { for (auto x : t->getClips()) if (en (x, i, f)) return true; return false; };
    auto paso = [&] { um.beginNewTransaction(); };

    Clipboard::clear();
    Clipboard::Pasted p;
    ver (Clipboard::isEmpty() && Clipboard::paste (e, a, 0.0, p).failed() && ! Clipboard::copy (e, {}, {}), "copiar: sin nada elegido no hay nada que pegar");

    // Dos clips de dos pistas: a las suyas, con la misma distancia
    ver (Clipboard::copy (e, { uno1.get(), dos1.get() }, {}), "copiar dos clips");
    um.clearUndoHistory();
    paso();
    ver (Clipboard::paste (e, a, 20.0, p).wasOk() && p.audio.size() == 2 && en (p.audio[0], 20.0, 24.0) && en (p.audio[1], 23.0, 26.0) && cerca (p.end, 26.0)
         && p.audio[0]->getTrack() == a && p.audio[1]->getTrack() == b, "pegar: cada uno en su pista y con la misma distancia");
    {
        auto w = dynamic_cast<te::WaveAudioClip*> (p.audio[0]);
        ver (w != nullptr && cerca (w->getPosition().getOffset().inSeconds(), 1.0) && cerca (w->getFadeIn().inSeconds(), 0.5) && cerca (w->getFadeOut().inSeconds(), 0.25)
             && w->getGainDB() == -6.0f && ClipGain::ranges (*w).size() == 1, "con sus fundidos, su ganancia y su linea de ganancia");
        ver (ClipGain::find (*w)->itemID != ClipGain::find (*uno1)->itemID && w->itemID != uno1->itemID, "y sin compartir nada con el original");
        const auto m = mezcla (e, dir.getChildFile ("render-copia.wav"), 0.0, 27.0);
        ver (nivel (m, 21.5, 21.6) > 0.001f && std::abs (nivel (m, 21.5, 21.6) - nivel (m, 3.5, 3.6)) < 1.0e-4f, "y suena igual que el original");
    }
    um.undo();
    ver (a->getClips().size() == 1 && b->getClips().size() == 1, "un solo deshacer lo quita todo");

    // Con otra pista elegida: a esa y a las de debajo
    p = {};
    paso();
    ver (Clipboard::paste (e, c, 20.0, p).failed() && p.audio.isEmpty() && c->getClips().isEmpty(), "si no hay pistas bastantes, avisa y no pega nada");
    ver (Clipboard::copy (e, { uno1.get() }, {}) && Clipboard::paste (e, c, 1.0, p).wasOk() && p.audio.size() == 1 && p.audio[0]->getTrack() == c && en (p.audio[0], 1.0, 5.0),
         "pegar en otra pista: la elegida");

    // Encima de otro clip: lo de debajo se va
    p = {};
    paso();
    Clipboard::copy (e, { dos1.get() }, {});
    ver (Clipboard::paste (e, c, 1.5, p).wasOk() && c->getClips().size() == 3 && hay (c, 1.0, 1.5) && hay (c, 1.5, 4.5) && hay (c, 4.5, 5.0), "pegar encima: quita lo que habia debajo");
    um.undo();
    ver (c->getClips().size() == 1 && en (c->getClips()[0], 1.0, 5.0), "y al deshacer vuelve entero");

    // Un tramo: solo lo de dentro, sin tocar los clips, y con sus huecos
    p = {};
    paso();
    ver (Clipboard::copy (e, { uno1.get(), dos1.get() }, {}, Clipboard::Span { 1.0, 5.5 }) && a->getClips().size() == 1 && b->getClips().size() == 1 && en (uno1.get(), 2.0, 6.0),
         "copiar un tramo no divide nada");
    ver (Clipboard::paste (e, b, 30.0, p).wasOk() && p.audio.size() == 2 && en (p.audio[0], 31.0, 34.5) && en (p.audio[1], 34.0, 34.5) && cerca (p.end, 34.5), "pegar un tramo: con el hueco de delante");
    {
        auto w = dynamic_cast<te::WaveAudioClip*> (p.audio[0]);
        ver (w != nullptr && cerca (w->getPosition().getOffset().inSeconds(), 1.0) && cerca (w->getFadeIn().inSeconds(), 0.5) && cerca (w->getFadeOut().inSeconds(), 0.0)
             && cerca (p.audio[1]->getPosition().getOffset().inSeconds(), 0.0), "y por donde se corta no hay fundido");
    }

    // Lo copiado no cambia aunque se borre el original
    p = {};
    paso();
    Clipboard::copy (e, { uno1.get() }, {});
    uno1->removeFromParent();
    ver (Clipboard::paste (e, a, 2.0, p).wasOk() && en (p.audio.getFirst(), 2.0, 6.0), "cortar y pegar en el mismo sitio: queda igual");
    um.undo();

    // La automatizacion viaja con el clip
    p = {};
    paso();
    auto& vol = *a->getVolumePlugin()->volParam;
    vol.getCurve().addPoint (seg (3.0), 0.2f, 0.0f);
    vol.getCurve().addPoint (seg (4.0), 0.6f, 0.0f);
    Automation::setFollowsClips (e, true);
    Clipboard::copy (e, { a->getClips().getFirst() }, {});
    Clipboard::paste (e, c, 40.0, p);
    ver (std::abs (c->getVolumePlugin()->volParam->getCurve().getValueAt (seg (41.0)) - 0.2f) < 1.0e-4f
         && std::abs (c->getVolumePlugin()->volParam->getCurve().getValueAt (seg (42.0)) - 0.6f) < 1.0e-4f, "el volumen automatizado va con el clip, tambien a otra pista");
    Automation::setFollowsClips (e, false);
    p = {};
    Clipboard::copy (e, { a->getClips().getFirst() }, {});
    Clipboard::paste (e, b, 60.0, p);
    ver (b->getVolumePlugin()->volParam->getCurve().getNumPoints() == 0, "salvo que la automatizacion no siga a los clips");

    // A otra sesion: con su archivo
    {
        auto dos = te::createEmptyEdit (engine, s2);
        for (auto t : te::getAudioTracks (*dos)) dos->deleteTrack (t);
        auto z = TrackHelpers::addAudioTrack (*dos, true, "Z");
        p = {};
        ver (Clipboard::paste (*dos, z, 3.0, p).wasOk() && en (p.audio.getFirst(), 3.0, 7.0), "pegar en otra sesion");
        const auto copia = d2.getChildFile ("Audio/rampa.wav");
        auto w = dynamic_cast<te::WaveAudioClip*> (p.audio.getFirst());
        ver (copia.existsAsFile() && w != nullptr && w->getOriginalFile() == copia && ! juce::File::isAbsolutePath (w->state[te::IDs::source].toString()),
             "su audio se copia a la carpeta Audio de esa sesion", w != nullptr ? w->state[te::IDs::source].toString() : juce::String());
    }

    // Video, solo y con audio
    {
        Video::Info i;
        i.frames = 100;
        auto v = Video::add (e, d1.getChildFile ("pieza.mov"), i, 10.0);
        p = {};
        paso();
        ver (Clipboard::copy (e, { dos1.get() }, { v }) && Clipboard::paste (e, b, 70.013, p).wasOk() && p.audio.size() == 1 && p.video.size() == 1
             && en (p.audio[0], 70.013, 73.013) && std::abs (p.video[0].start() - 75.0) < 0.021 && cerca (Video::toFrame (e, p.video[0].start()), p.video[0].start())
             && p.video[0].id() != v.id() && Video::fileOf (e, p.video[0]) == d1.getChildFile ("pieza.mov"), "audio y video a la vez: el video, en un cuadro");
        um.undo();
        ver (Video::clips (e).size() == 1, "y se deshace en el mismo paso");
        ver (Clipboard::copy (e, {}, { v }) && ! Clipboard::hasAudio() && Clipboard::paste (e, nullptr, 0.0, p).wasOk() && Video::clips (e).size() == 2, "solo video: sin pista elegida");
    }

    Clipboard::clear();
}

//==============================================================================
void pruebasCarpetas (te::Engine& engine, const juce::File& dir)
{
    auto archivo = dir.getChildFile ("Carpetas.txstudio");
    auto edit = te::createEmptyEdit (engine, archivo);
    auto& e = *edit;
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    auto nueva = [&] (const char* n) { return TrackHelpers::addAudioTrack (e, false, n); };
    auto a = nueva ("a"), b = nueva ("b"), c = nueva ("c"), d = nueva ("d");
    auto orden = [] (te::Edit& ed) { juce::String s; for (auto t : te::getAudioTracks (ed)) s << t->getName(); return s; };

    ver (Folders::move (*c, a, nullptr) && orden (e) == "acbd", "reordenar: subir una pista");
    ver (Folders::move (*a, d, nullptr) && orden (e) == "cbda", "reordenar: bajar al final");
    ver (Folders::move (*d, nullptr, nullptr) && orden (e) == "dcba", "reordenar: a la primera");
    ver (Folders::move (*b, b, nullptr) && orden (e) == "dcba", "reordenar: soltarla en su sitio no cambia nada");

    Folders::setHidden (*b, true);
    ver (! Folders::isVisible (*b) && Folders::visibleTracks (e).size() == 3 && Folders::numHidden (e) == 1, "ocultar una pista");
    Folders::setHidden (*b, false);
    ver (Folders::isVisible (*b) && Folders::numHidden (e) == 0, "y volver a verla");

    auto F = Folders::add (e, "F");
    ver (Folders::isFolder (*F) && Routing::isGroup (*F), "una carpeta es un grupo que agrupa pistas");
    ver (Folders::moveInto (*c, F) && Folders::moveInto (*b, F) && orden (e) == "daFcb", "meter pistas en la carpeta");
    Folders::setHidden (*F, true);
    ver (! Folders::isVisible (*b) && ! Folders::isHidden (*b) && Folders::numHidden (e) == 3, "ocultar una carpeta oculta lo que lleva dentro");
    Folders::setHidden (*b, false);
    ver (Folders::isVisible (*b) && Folders::isVisible (*F), "ver una pista de dentro muestra tambien su carpeta");
    ver (Folders::parentOf (*b) == F && b->getOutput().getDestinationTrack() == F, "lo que entra en la carpeta sale por ella");
    ver (Folders::move (*F, nullptr, nullptr) && orden (e) == "Fcbda", "la carpeta se mueve con su contenido");
    ver (Folders::move (*d, F, nullptr) && orden (e) == "Fcbda", "soltar fuera justo bajo la cabecera no parte la carpeta");

    auto G = Folders::add (e, "G");
    ver (Folders::moveInto (*F, G) && orden (e) == "daGFcb" && Folders::depth (*c) == 2, "carpeta dentro de carpeta");
    ver (! Folders::moveInto (*G, F) && ! Folders::moveInto (*F, F) && orden (e) == "daGFcb", "una carpeta no entra en si misma");
    Folders::setCollapsed (*G, true);
    ver (Folders::visibleTracks (e).size() == 3 && ! Folders::isVisible (*c), "plegar oculta todo el contenido");
    Folders::setCollapsed (*G, false);

    ver (Folders::moveInto (*c, nullptr) && orden (e) == "daGFbc" && Folders::parentOf (*c) == G
         && c->getOutput().getDestinationTrack() == G, "sacar una pista: sube a la carpeta de fuera y sale por ella");
    Folders::moveInto (*c, nullptr);
    ver (Folders::parentOf (*c) == nullptr && c->getOutput().getDestinationTrack() == nullptr, "y al sacarla del todo, al master");
    Folders::moveInto (*c, F);
    c->getOutput().setOutputToTrack (G);
    Folders::moveInto (*c, nullptr);
    Folders::moveInto (*c, nullptr);
    ver (Folders::parentOf (*c) == nullptr, "sacar una pista con la salida cambiada a mano");

    e.getUndoManager().beginNewTransaction();
    const auto antes = orden (e);
    Folders::moveInto (*a, F);
    e.getUndoManager().undo();
    ver (orden (e) == antes && Folders::parentOf (*a) == nullptr && a->getOutput().getDestinationTrack() == nullptr, "deshacer: orden, carpeta y salida");

    ver (te::EditFileOperations (e).save (true, true, false), "sesion con carpetas guardada");
    {
        auto otra = te::loadEditFromFile (engine, archivo);
        bool dentro = false;
        for (auto t : te::getAudioTracks (*otra))
            if (t->getName() == "b") dentro = Folders::depth (*t) == 2 && Folders::parentOf (*t)->getName() == "F";
        ver (orden (*otra) == orden (e) && dentro, "carpetas y orden se guardan");
    }

    Folders::prepareForDeletion (*F);
    Routing::prepareForDeletion (*F);
    e.deleteTrack (F);
    ver (Folders::parentOf (*b) == G && b->getOutput().getDestinationTrack() == G, "borrar una carpeta: su contenido sube un nivel");

    auto H = Routing::addGroupTrack (e, "H");
    Routing::setOutput (*d, { Routing::Output::Type::group, H->itemID.toString(), {} });
    ver (Folders::makeFolder (*H) && Folders::parentOf (*d) == H, "convertir un grupo en carpeta mete sus pistas dentro");
}

//==============================================================================
void pruebasSolo (te::Engine& engine, const juce::File& dir)
{
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Solo.txstudio"));
    auto& e = *edit;
    Solo::Watcher vigila (e);
    auto wav = escribirSeno (dir.getChildFile ("seno-solo.wav"));
    auto pista = [&] (const char* n)
    {
        auto t = TrackHelpers::addAudioTrack (e, true, n);
        t->insertWaveClip ("s", wav, { { {}, seg (1.0) }, {} }, false);
        return t;
    };

    auto voz = pista ("voz"), otra = pista ("otra"), suelta = pista ("suelta");
    auto g1 = Routing::addGroupTrack (e, "G1"), g2 = Routing::addGroupTrack (e, "G2");
    auto fx = Routing::addFxTrack (e, "FX");
    auto a = [] (te::AudioTrack* g) { return Routing::Output { Routing::Output::Type::group, g->itemID.toString(), {} }; };
    Routing::setOutput (*voz, a (g1));
    Routing::setOutput (*otra, a (g1));
    Routing::setOutput (*g1, a (g2));
    auto envio = Routing::addSend (*voz, *fx);
    auto render = dir.getChildFile ("render-solo.wav");
    auto suena = [] (te::AudioTrack* t) { return t->shouldBePlayed(); };

    Solo::toggle (*voz, false);
    ver (suena (voz) && suena (g1) && suena (g2) && suena (fx) && ! suena (otra) && ! suena (suelta),
         "solo de una pista: suena con sus grupos y su FX, sin las demas");
    ver (Solo::light (*voz) == Solo::Light::solo && Solo::light (*g2) == Solo::Light::linked && Solo::light (*otra) == Solo::Light::off,
         "solo: luces de la pista en solo y de las encadenadas");
    ver (picoDelRender (e, render) > 0.2f, "render: el solo a traves de dos grupos suena");

    Solo::toggle (*suelta, false);
    ver (suena (voz) && suena (suelta) && Solo::count (e) == 2, "los solos se suman");
    Solo::toggle (*otra, true);
    ver (Solo::count (e) == 1 && suena (otra) && suena (g1) && ! suena (voz) && ! suena (suelta), "solo exclusivo: quita los demas");
    Solo::toggle (*otra, true);
    ver (Solo::count (e) == 0 && suena (voz) && suena (suelta), "exclusivo otra vez: sin solos, suena todo");

    Solo::toggle (*g1, false);
    ver (suena (voz) && suena (otra) && suena (g2) && ! suena (suelta), "solo de un grupo: suenan las pistas que entran en el");
    Solo::clearAll (e);

    // Solo de la FX: se oye la reverb sin la voz directa
    Solo::toggle (*fx, false);
    ver (suena (fx) && ! suena (voz) && voz->txsProcessSilently, "solo de una FX: la pista que le envia no suena directa");
    ver (picoDelRender (e, render) > 0.2f, "render: ... pero la FX recibe su envio");
    envio->setMute (true);
    ver (picoDelRender (e, render) < 0.001f, "render: con el envio silenciado, el solo de la FX es silencio (no pasa senal directa)");
    envio->setMute (false);
    Solo::clearAll (e);

    // Solo safe
    Solo::setSafe (*fx, true);
    Solo::toggle (*suelta, false);
    ver (suena (fx) && suena (suelta) && ! suena (voz) && Solo::light (*fx) == Solo::Light::safe, "solo safe: la FX sigue abierta con otra pista en solo");
    Solo::setSafe (*fx, false);
    ver (! suena (fx), "al quitar el safe se calla");
    Solo::setSafe (*g1, true);
    ver (suena (g1) && suena (g2), "grupo en safe: llega al master por los grupos que hay detras");
    Solo::setSafe (*g1, false);
    Solo::clearAll (e);

    // Mute manda, y el enrutamiento cambia el solo en marcha
    voz->setMute (true);
    Solo::toggle (*voz, false);
    ver (! suena (voz), "solo y mute a la vez: manda el mute");
    voz->setMute (false);
    Solo::clearAll (e);
    Solo::toggle (*voz, false);
    Routing::setOutput (*voz, {});
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    ver (! suena (g1) && suena (voz), "cambiar la salida recalcula el solo");
}

//==============================================================================
void pruebasGanancia (te::Engine& engine, const juce::File& dir)
{
    using namespace ClipGain;
    auto v = withRange ({}, { 1.0, 2.0, -6.0f });
    v = withRange (v, { 1.5, 3.0, 3.0f });
    ver (v.size() == 2 && cerca (v[0].end, 1.5) && cerca (v[1].start, 1.5) && at (v, 1.2) == -6.0f && at (v, 2.5) == 3.0f && at (v, 5.0) == 0.0f,
         "ganancia: un tramo nuevo recorta el que habia debajo");
    v = withRange (v, { 1.2, 1.3, 0.0f });
    ver (v.size() == 3 && at (v, 1.25) == 0.0f && at (v, 1.1) == -6.0f, "ganancia: 0 dB quita el tramo");
    ver (withRange (withRange ({}, { 0, 1, 2.0f }), { 1, 2, 2.0f }).size() == 1, "ganancia: tramos seguidos iguales se unen");
    auto p = toPoints (withRange ({}, { 1.0, 2.0, -6.0f }));
    ver (std::abs (interpolate (p, 1.0) + 3.0f) < 0.01f && interpolate (p, 1.5) == -6.0f && interpolate (p, 0.5) == 0.0f
         && interpolate (p, 2.006) == 0.0f, "ganancia: rampa de 10 ms en cada borde");

    auto archivo = dir.getChildFile ("Ganancia.txstudio");
    auto render = dir.getChildFile ("render-ganancia.wav");
    auto edit = te::createEmptyEdit (engine, archivo);
    auto& e = *edit;
    auto wav = escribir (dir.getChildFile ("fijo.wav"), 4.0, [] (double) { return 0.25f; });
    auto t = TrackHelpers::addAudioTrack (e, false, "Voz");
    auto c = t->insertWaveClip ("fijo", wav, { { seg (1.0), seg (5.0) }, {} }, false);
    const float base = nivel (mezcla (e, render, 0.0, 6.0), 1.5, 1.8);
    ver (base > 0.1f, "ganancia: clip de prueba suena");

    e.getUndoManager().beginNewTransaction();
    setRange (*c, 1.0, 2.0, -12.0f);
    auto m = mezcla (e, render, 0.0, 6.0);
    auto rel = [&] (double a, double b) { return juce::Decibels::gainToDecibels (nivel (m, a, b) / base); };
    ver (std::abs (rel (2.1, 2.9) + 12.0f) < 0.1f && std::abs (rel (1.2, 1.9)) < 0.1f && std::abs (rel (3.1, 4.5)) < 0.1f,
         "render: -12 dB solo en el tramo (segundos 1-2 del archivo)");

    c->setStart (seg (2.0), false, true);
    m = mezcla (e, render, 0.0, 7.0);
    ver (std::abs (rel (3.1, 3.9) + 12.0f) < 0.1f && std::abs (rel (2.2, 2.9)) < 0.1f, "render: al mover el clip, la ganancia va con el");
    c->setStart (seg (2.5), true, false);
    m = mezcla (e, render, 0.0, 7.0);
    ver (std::abs (rel (3.1, 3.9) + 12.0f) < 0.1f && std::abs (rel (2.6, 2.9)) < 0.1f, "render: al recortar el principio, no se desplaza");

    auto d = t->splitClip (*c, seg (3.5));
    makeUnique (e);
    ver (d != nullptr && find (*d) != nullptr && find (*c) != nullptr && find (*d) != find (*c) && find (*d)->itemID != find (*c)->itemID,
         "dividir: cada parte tiene su propia linea");
    m = mezcla (e, render, 0.0, 7.0);
    ver (std::abs (rel (3.1, 3.45) + 12.0f) < 0.1f && std::abs (rel (3.55, 3.95) + 12.0f) < 0.1f && std::abs (rel (4.1, 5.5)) < 0.1f,
         "render: dividir no cambia lo que suena");
    if (d != nullptr) clear (*d);
    m = mezcla (e, render, 0.0, 7.0);
    ver (std::abs (rel (3.1, 3.45) + 12.0f) < 0.1f && std::abs (rel (3.55, 3.95)) < 0.1f, "render: quitar la ganancia de una parte no toca la otra");
    ver (std::abs (toSource (*c, 3.2) - 1.2) < 1.0e-6 && std::abs (toEdit (*c, 1.2) - 3.2) < 1.0e-6, "ganancia: tiempo de la sesion <-> archivo");

    ver (te::EditFileOperations (e).save (true, true, false), "sesion con ganancia guardada");
    auto otra = te::loadEditFromFile (engine, archivo);
    m = mezcla (*otra, render, 0.0, 7.0);
    ver (std::abs (rel (3.1, 3.45) + 12.0f) < 0.1f, "la linea de ganancia se guarda en la sesion");
}

//==============================================================================
void pruebasSilabas()
{
    // «Voz» sintetica: 3 palabras; la segunda, con 3 silabas unidas por bajadas suaves; ruido de fondo a -65 dB
    juce::Random azar (1);
    auto golpe = [] (double t, double a, double b) { return t > a && t < b ? std::sin (juce::MathConstants<double>::pi * (t - a) / (b - a)) : 0.0; };
    juce::MemoryBlock mem;
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::MemoryOutputStream (mem, false), 48000.0, 1, 24, {}, 0));
        juce::AudioBuffer<float> b (1, 48000 * 3);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / 48000.0;
            const double env = golpe (t, 0.30, 0.55) + golpe (t, 0.90, 1.12) + golpe (t, 1.10, 1.32) + golpe (t, 1.30, 1.55) + golpe (t, 2.10, 2.40);
            b.setSample (0, i, (float) (0.4 * env * std::sin (t * 1200.0)) + 0.0006f * (azar.nextFloat() - 0.5f));
        }
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (new juce::MemoryInputStream (mem, false), true));
    auto env = Speech::envelope (*r);
    ver (std::abs ((int) env.size() - 600) <= 1, "silabas: envolvente cada 5 ms");
    auto a = Speech::analyse (env);
    ver (a.words.size() >= 3 && a.syllables.size() == 5, "silabas: 5 silabas detectadas");
    auto s = Speech::find (a.syllables, 1.21);
    ver (s != nullptr && std::abs (s->start - 1.11) < 0.03 && std::abs (s->end - 1.31) < 0.03, "silabas: limites de la del medio");
    ver (Speech::find (a.words, 0.75) == nullptr && Speech::find (a.words, 0.42) != nullptr, "silabas: en la pausa no hay palabra");
    ver (Speech::analyse (std::vector<float> (500, -100.0f)).words.empty(), "silabas: en silencio, nada");
}

//==============================================================================

void pruebasGrabacion (te::Engine& engine, const juce::File& dir)
{
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Grabar.txstudio"));
    auto& e = *edit;
    te::EditFileOperations (e).save (true, true, false);        // como en la app: el archivo de sesion ya existe
    Tarjeta tarjeta (engine);
    e.playInStopEnabled = true;
    auto& tr = e.getTransport();
    tr.ensureContextAllocated();
    auto entradas = engine.getDeviceManager().getWaveInputDevices();
    ver (! entradas.empty(), "tarjeta simulada con entrada");
    if (entradas.empty()) return;

    for (auto in : entradas)
        in->setFilenameMask (dir.getFullPathName() + juce::File::getSeparatorString() + "%track%_%take%");

    auto t = TrackHelpers::addAudioTrack (e, false, "Rec");
    TrackHelpers::assignInput (*t, entradas.front());
    TrackHelpers::setArmed (*t, false);
    entradas.front()->setMonitorMode (te::InputDevice::MonitorMode::off);      // solo se quiere oir la reproduccion
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);           // el cambio reinicia el motor de audio
    tarjeta.conectar (tr.getCurrentPlaybackContext());
    Recorder rec (e);
    int avisos = 0;
    rec.onRecorded = [&] { ++avisos; };
    auto casi = [] (double a, double b, double tol) { return std::abs (a - b) < tol; };
    auto ini = [] (te::Clip* c) { return c->getPosition().getStart().inSeconds(); };
    auto fin = [] (te::Clip* c) { return c->getPosition().getEnd().inSeconds(); };
    auto render = dir.getChildFile ("render-grabar.wav");
    auto viejo = escribir (dir.getChildFile ("viejo.wav"), 8.0, [] (double) { return 0.1f; });
    auto limpiar = [&] (double cursor)
    {
        tr.stop (false, false);
        juce::Array<te::Clip*> todos;
        for (auto c : t->getClips()) todos.add (c);
        for (auto c : todos) c->removeFromParent();
        t->insertWaveClip ("viejo", viejo, { { {}, seg (8.0) }, {} }, false);
        Recorder::setPunch (e, false);
        Recorder::setLoop (e, false);
        Recorder::setPreRollOn (e, false);
        Recorder::setPostRollOn (e, false);
        tr.setPosition (seg (cursor));
        e.dispatchPendingUpdatesSynchronously();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        avisos = 0;
    };
    auto grabados = [&]
    {
        juce::Array<te::Clip*> r;
        for (auto c : t->getClips()) if (! c->getName().startsWith ("viejo")) r.add (c);
        std::sort (r.begin(), r.end(), [] (te::Clip* a, te::Clip* b) { return inicioDe (a) < inicioDe (b); });
        return r;
    };
    juce::AudioBuffer<float> m;
    float v = 1.0f;                                                 // lo que mide el clip viejo (0,1) en la mezcla
    auto mezclar = [&] { m = mezcla (e, render, 0.0, 8.0); };
    auto suena = [&] (double a, double b, double esperado)          // maximo y minimo del tramo, en decimas
    {
        const int i = (int) (a * 48000.0), n = (int) ((b - a) * 48000.0);
        if (i + n > m.getNumSamples()) return false;
        auto r = m.findMinMax (0, i, n);
        const bool ok = casi (r.getStart() / v, esperado, 0.1) && casi (r.getEnd() / v, esperado, 0.1);
        if (! ok) std::printf ("       (%.2f-%.2f: %.2f a %.2f, esperado %.2f)\n", a, b, r.getStart() / v, r.getEnd() / v, esperado);
        return ok;
    };
    auto volcar = [&]
    {
        for (auto c : t->getClips())
            std::printf ("       [%s %.3f-%.3f, dentro del archivo %.3f, tomas %d]\n", c->getName().toRawUTF8(), ini (c), fin (c),
                         c->getPosition().getOffset().inSeconds(), Takes::count (*c));
    };

    limpiar (0.0);
    mezclar();
    v = nivel (m, 0.5, 7.5);
    ver (rec.press().isNotEmpty() && ! tr.isRecording(), "grabar sin pista armada: avisa");
    TrackHelpers::setArmed (*t, true);

    // --- Sustituir (la entrada cambia de nivel en 3,0 s: lo grabado tiene que cambiar ahi)
    limpiar (2.0);
    Recorder::setMode (e, Recorder::Mode::replace);
    tarjeta.poner ([] (double u) { return u < 3.0 ? 0.5f : 0.3f; });
    ver (rec.press().isEmpty() && tr.isRecording(), "sustituir: empieza a grabar");
    tarjeta.hasta (2.5);
    tarjeta.pico = 0.0f;
    tarjeta.hasta (3.8);
    ver (tarjeta.pico < 0.01f, "sustituir: mientras se graba no se oye lo que habia");
    // Onda en vivo: el cambio de nivel de 3,0 s tiene que verse en 3,0 s
    auto enVivo = [&] (double u)
    {
        auto l = Recorder::live (*t);
        if (! l) return -1.0f;
        const double cursor = l->at + l->wave->punchInTime.inSeconds(), s = l->at - (cursor - u);
        float a = 0.0f, b = 0.0f;
        l->wave->thumb->getApproximateMinMax (s, s + 0.05, 0, a, b);
        return b;
    };
    ver (casi (enVivo (2.85), 0.5, 0.02) && casi (enVivo (3.1), 0.3, 0.02), "onda en vivo: en su sitio mientras se graba", juce::String (enVivo (2.85)) + " / " + juce::String (enVivo (3.1)));
    tarjeta.hasta (4.0);
    tr.stop (false, false);
    auto g = grabados();
    ver (g.size() == 1 && casi (ini (g[0]), 2.0, 0.005) && casi (fin (g[0]), 4.0, 0.15), "sustituir: un clip donde se ha grabado");
    ver (t->getClips().size() == 3 && avisos == 1, "sustituir: lo que habia queda recortado a los lados");
    mezclar();
    ver (suena (0.5, 1.95, 1.0) && suena (2.05, 2.97, 5.0) && suena (3.03, 3.9, 3.0) && suena (4.3, 7.5, 1.0), "render: lo grabado cae en su sitio");
    volcar();

    // --- Mezclar
    limpiar (2.0);
    Recorder::setMode (e, Recorder::Mode::mix);
    rec.press();
    tarjeta.hasta (2.3);
    tarjeta.pico = 0.0f;
    tarjeta.hasta (4.0);
    ver (tarjeta.pico > 0.05f, "mezclar: se sigue oyendo lo que habia");
    tr.stop (false, false);
    g = grabados();
    ver (g.size() == 1 && Recorder::isLayered (*g[0]) && t->getClips().size() == 2, "mezclar: el clip nuevo se superpone, el viejo sigue entero");
    mezclar();
    ver (suena (2.05, 2.97, 6.0) && suena (3.03, 3.9, 4.0), "render: mezclar suma los dos");
    volcar();

    // --- Pinchazo al vuelo
    limpiar (0.0);
    Recorder::setMode (e, Recorder::Mode::replace);
    tr.play (false);
    tarjeta.hasta (1.0);
    ver (rec.press().isEmpty() && tr.isRecording(), "al vuelo: entra con la reproduccion en marcha");
    tarjeta.hasta (2.0);
    rec.press();
    ver (tr.isPlaying() && ! tr.isRecording(), "al vuelo: sale y la reproduccion sigue");
    tarjeta.hasta (2.6);
    ver (tr.getPosition().inSeconds() > 2.2, "al vuelo: el cursor avanza tras salir");
    rec.press();
    tarjeta.hasta (3.5);
    rec.press();
    tr.stop (false, false);
    g = grabados();
    ver (g.size() == 2 && casi (ini (g[0]), 1.0, 0.15) && casi (fin (g[0]), 2.0, 0.15) && casi (ini (g[1]), 2.6, 0.15),
         "al vuelo: dos pinchazos, dos clips en su sitio");
    mezclar();
    ver (suena (1.2, 1.9, 5.0) && suena (2.2, 2.55, 1.0) && suena (2.8, 2.97, 5.0) && suena (3.03, 3.4, 3.0), "render: los dos pinchazos en sincronia");
    volcar();

    // --- Pinchazo in/out
    limpiar (0.0);
    tarjeta.poner ([] (double u) { return u < 3.0 ? 0.9f : u < 4.0 ? 0.5f : u < 4.5 ? 0.3f : 0.9f; });
    tr.setLoopRange (zona (2.0, 2.2));
    ver (Recorder::setPunch (e, true).isNotEmpty() && ! Recorder::isPunchOn (e), "pinchazo in/out: zona demasiado corta, avisa");
    tr.setLoopRange (zona (3.0, 4.5));
    tr.looping = true;
    ver (Recorder::setPunch (e, true).isEmpty() && ! tr.looping, "pinchazo in/out quita el ciclo");
    Recorder::setPreRoll (e, 1.0);
    tr.setPosition (seg (6.0));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    rec.press();
    ver (casi (tr.getPosition().inSeconds(), 2.0, 0.3), "pinchazo in/out: empieza un pre-roll antes del in");
    tarjeta.hasta (6.3);
    ver (! tr.isRecording() && tr.isPlaying(), "pinchazo in/out: deja de grabar solo y sigue reproduciendo");
    tr.stop (false, false);
    g = grabados();
    ver (g.size() == 1 && casi (ini (g[0]), 3.0, 0.005) && casi (fin (g[0]), 4.5, 0.005), "pinchazo in/out: el clip va justo del in al out");
    mezclar();
    ver (suena (0.5, 2.98, 1.0) && suena (3.02, 3.97, 5.0) && suena (4.03, 4.48, 3.0) && suena (4.52, 7.5, 1.0), "render: solo cambia la zona del pinchazo");
    volcar();

    // Con post-roll: tras el out sigue ese tiempo, se para solo y el cursor vuelve al in
    limpiar (0.0);
    tr.setLoopRange (zona (3.0, 4.5));
    Recorder::setPunch (e, true);
    Recorder::setPreRoll (e, 1.0);
    Recorder::setPostRoll (e, 2.0);
    rec.press();
    tarjeta.hasta (6.0);
    ver (tr.isPlaying(), "post-roll: tras el pinchazo sigue sonando");
    for (int i = 0; i < 300 && tr.isPlaying(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    ver (! tr.isPlaying() && casi (tr.getPosition().inSeconds(), 3.0, 0.02), "post-roll: se para solo y vuelve al in", juce::String (tr.getPosition().inSeconds()));
    g = grabados();
    ver (g.size() == 1 && casi (ini (g[0]), 3.0, 0.005) && casi (fin (g[0]), 4.5, 0.005), "post-roll: la toma va del in al out");
    volcar();

    // --- Pre-roll sin pinchazo: suena desde antes (tambien la propia pista) y graba desde el cursor
    limpiar (3.0);
    tarjeta.poner ([] (double u) { return u < 3.0 ? 0.9f : 0.5f; });
    ver (! Recorder::isPreRollOn (e) && Recorder::preRoll (e) == 1.0, "pre-roll: se quita y se pone sin perder su valor");
    Recorder::setPreRoll (e, 2.0);
    ver (rec.press().isEmpty(), "pre-roll sin pinchazo: graba");
    ver (casi (tr.getPosition().inSeconds(), 1.0, 0.4), "pre-roll sin pinchazo: empieza antes", juce::String (tr.getPosition().inSeconds()));
    tarjeta.hasta (1.5);
    tarjeta.pico = 0.0f;
    tarjeta.hasta (2.7);
    ver (tarjeta.pico > 0.05f, "pre-roll sin pinchazo: mientras tanto se oye lo que habia en la pista", juce::String (tarjeta.pico.load()));
    ver (casi (rec.drawnFrom(), 3.0, 0.001), "pre-roll sin pinchazo: se dibuja desde el cursor");
    tarjeta.hasta (3.2);
    tarjeta.pico = 0.0f;
    tarjeta.hasta (4.5);
    ver (tarjeta.pico < 0.01f, "pre-roll sin pinchazo: y al grabar, no");
    tr.stop (false, false);
    g = grabados();
    ver (g.size() == 1 && casi (ini (g[0]), 3.0, 0.005), "pre-roll sin pinchazo: el clip empieza en el cursor");
    mezclar();
    ver (suena (0.5, 2.97, 1.0) && suena (3.03, 4.3, 5.0), "render: lo de antes no cambia");
    volcar();

    limpiar (3.0);
    Recorder::setPreRollOn (e, true);
    rec.press();
    tarjeta.hasta (2.0);
    tr.stop (false, false);
    ver (grabados().isEmpty() && t->getClips().size() == 1 && ! tr.isRecording(), "pre-roll: parar antes de llegar no cambia nada");

    limpiar (0.5);
    Recorder::setPreRollOn (e, true);
    rec.press();
    ver (tr.getPosition().inSeconds() < 0.4, "pre-roll: cerca del principio, desde cero");
    tarjeta.hasta (1.5);
    tr.stop (false, false);
    g = grabados();
    ver (g.size() == 1 && casi (ini (g[0]), 0.5, 0.005), "pre-roll: y graba desde el cursor");

    limpiar (0.0);
    tarjeta.poner ([] (double u) { return u < 2.0 ? 0.9f : 0.3f; });
    tr.setLoopRange (zona (2.0, 4.0));
    Recorder::setLoop (e, true);
    Recorder::setPreRoll (e, 1.0);
    rec.press();
    ver (casi (tr.getPosition().inSeconds(), 1.0, 0.4), "pre-roll en ciclo: empieza antes de la zona");
    tarjeta.hasta (5.0);
    tr.stop (false, false);
    g = grabados();
    volcar();
    mezclar();
    ver (g.size() == 1 && casi (ini (g[0]), 2.0, 0.005) && suena (0.5, 1.95, 1.0) && suena (2.05, 2.9, 3.0), "pre-roll en ciclo: las tomas van en la zona");

    // --- Reproducir un tramo con pre-roll y post-roll
    limpiar (3.0);
    ver (! rec.playRange (3.0, 4.0) && ! tr.isPlaying(), "tramo: sin pre-roll ni post-roll, como siempre");
    Recorder::setPreRoll (e, 1.0);
    Recorder::setPostRoll (e, 1.0);
    tr.setPosition (seg (7.0));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    ver (! rec.playRange (3.0, 4.0), "tramo: con el cursor en otro sitio, desde el cursor");
    tr.setPosition (seg (3.0));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    ver (rec.playRange (3.0, 4.0) && casi (tr.getPosition().inSeconds(), 2.0, 0.3), "tramo: empieza un pre-roll antes");
    double hasta = 0.0;
    for (int i = 0; i < 400 && tr.isPlaying(); ++i)
    {
        hasta = juce::jmax (hasta, tarjeta.ctx->getPosition().inSeconds());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    ver (! tr.isPlaying() && casi (hasta, 5.0, 0.2) && casi (tr.getPosition().inSeconds(), 3.0, 0.02), "tramo: se para tras el post-roll y el cursor vuelve", juce::String (hasta));

    // --- Tomas en ciclo: cada vuelta con su nivel (0,2 0,3 0,4...)
    limpiar (0.0);
    tarjeta.poner ([] (double u) { return 0.1f * (float) (1 + (int) (u / 2.0)); });
    tr.setLoopRange (zona (2.0, 4.0));
    ver (Recorder::setLoop (e, true).isEmpty() && ! Recorder::isPunchOn (e), "el ciclo quita el pinchazo in/out");
    rec.press();
    tarjeta.hasta (8.7);
    ver (casi (enVivo (5.8), 0.3, 0.02) && casi (enVivo (6.2), 0.4, 0.02), "onda en vivo: en ciclo, cada vuelta la suya", juce::String (enVivo (5.8)) + " / " + juce::String (enVivo (6.2)));
    tr.stop (false, false);
    ver (! Recorder::live (*t), "onda en vivo: al parar, ninguna");
    g = grabados();
    volcar();
    ver (g.size() == 1 && Takes::count (*g[0]) == 4, "ciclo: cuatro tomas apiladas en un clip, sin repetidas");

    if (g.size() == 1 && Takes::count (*g[0]) == 4)
    {
        auto& c = *g[0];
        ver (casi (ini (&c), 2.0, 0.005) && casi (fin (&c), 4.0, 0.005), "ciclo: el clip ocupa la zona");
        ver (Takes::current (c) == 2, "ciclo: suena la ultima toma completa");
        ver (Takes::list (c)[0].file.existsAsFile() && Takes::list (c)[3].file.existsAsFile(), "ciclo: archivos de las tomas");
        mezclar();
        ver (suena (2.05, 3.9, 4.0), "render: toma 3");
        e.getUndoManager().beginNewTransaction();
        const bool uno = Takes::select (c, 0);
        mezclar();
        ver (uno && suena (2.05, 3.9, 2.0) && Takes::count (c) == 4, "render: elegir la toma 1 (y no se pierde ninguna)");
        const bool cuatro = Takes::select (c, 3);
        mezclar();
        ver (cuatro && suena (2.05, 2.5, 5.0) && casi (fin (&c), 4.0, 0.005), "render: la toma incompleta tambien se puede elegir");
        e.getUndoManager().undo();
        ver (Takes::current (c) == 2, "deshacer la eleccion de toma");
        auto parte = t->splitClip (c, seg (3.0));
        ver (parte != nullptr && Takes::count (*parte) == 4 && Takes::select (*parte, 1), "dividir: cada parte conserva las tomas");
        mezclar();
        ver (suena (2.05, 2.95, 4.0) && suena (3.05, 3.9, 3.0), "render: montaje con dos tomas distintas");
        ver (te::EditFileOperations (e).save (true, true, false), "sesion con tomas guardada");
        auto otra = te::loadEditFromFile (engine, dir.getChildFile ("Grabar.txstudio"));
        int n = 0;
        for (auto x : te::getAudioTracks (*otra)) for (auto y : x->getClips()) n = juce::jmax (n, Takes::count (*y));
        ver (n == 4, "las tomas se guardan en la sesion");
    }

    // --- Entrar al vuelo a mitad del ciclo: en la primera vuelta y cuando ya ha dado varias
    for (int vuelta = 0; vuelta < 2; ++vuelta)
    {
        limpiar (2.0);
        Recorder::setLoop (e, true);
        tr.play (false);
        const double u = 3.2 + 2.0 * vuelta;
        tarjeta.hasta (u);
        rec.press();
        tarjeta.hasta (u + 4.5);
        rec.press();
        ver (tr.isPlaying() && ! tr.isRecording(), "ciclo al vuelo: sale y sigue sonando");
        tr.stop (false, false);
        g = grabados();
        volcar();
        ver (g.size() == 2 && Takes::count (*g[0]) >= 2 && Takes::count (*g[1]) >= 2, "ciclo al vuelo: principio y final de la zona, con sus tomas");
        mezclar();
        ver (suena (2.05, 3.1, 4.0 + vuelta) && suena (3.45, 3.9, 3.0 + vuelta), "render: cada parte suena en su sitio");
    }

    // Entrar y salir dentro de la misma vuelta: solo cambia ese tramo
    limpiar (2.0);
    Recorder::setLoop (e, true);
    tr.play (false);
    tarjeta.hasta (4.8);
    rec.press();
    tarjeta.hasta (5.5);
    rec.press();
    tr.stop (false, false);
    g = grabados();
    volcar();
    mezclar();
    ver (g.size() == 1 && Takes::count (*g[0]) == 0 && suena (0.5, 2.75, 1.0) && suena (3.0, 3.4, 3.0) && suena (3.75, 7.0, 1.0),
         "ciclo al vuelo, entrar y salir en la misma vuelta: solo cambia ese tramo");

    // --- Retrospectiva: sin grabar, se recupera lo que ha entrado (la entrada cambia de nivel en 3,0 s)
    for (int caso = 0; caso < 2; ++caso)
    {
        limpiar (0.0);
        tarjeta.poner ([] (double u) { return u < 3.0 ? 0.5f : 0.3f; });
        tr.play (false);
        tarjeta.hasta (4.5);
        if (caso == 1) tr.stop (false, false);
        const auto msg = rec.recoverLast();
        const bool sonando = tr.isPlaying();
        tr.stop (false, false);
        g = grabados();
        volcar();
        ver (msg.isEmpty() && g.size() == 1 && avisos == 1 && sonando == (caso == 0), caso == 0 ? "retrospectiva: reproduciendo, sin parar" : "retrospectiva: recien parado", msg);
        ver (t->getClips().size() == 2, "retrospectiva: lo que habia sigue entero");
        mezclar();
        // En la mezcla suenan los dos: 0,1 del viejo mas lo recuperado
        ver (suena (1.0, 2.95, 6.0) && suena (3.05, 4.2, 4.0), "retrospectiva: render, cae donde sono");
        e.getUndoManager().undo();
        ver (grabados().isEmpty(), "retrospectiva: un solo deshacer");
    }

    // --- Lo que sono antes de grabar (0.39). La entrada es una rampa por muestras: si faltara o sobrara una, se veria
    const auto rampa = [] (juce::int64 n) { return (float) (n % 40000) * 2.0e-5f; };
    tarjeta.ponerMuestra (rampa);           // encendida de un caso a otro: lo de antes tambien es rampa
    for (int caso = 0; caso < 4; ++caso)
    {
        static const char* casos[] { "parado y grabar", "reproduciendo, entrar al vuelo", "pinchazo in/out con pre-roll", "grabar y parar enseguida" };
        limpiar (caso == 0 ? 6.0 : 4.0);
        Recorder::setMode (e, Recorder::Mode::mix);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1200);

        if (caso == 1) { tr.setPosition (seg (1.0)); tr.play (false); tarjeta.hasta (3.0); }

        if (caso == 2)
        {
            tr.setLoopRange ({ seg (4.0), seg (5.5) });
            Recorder::setPunch (e, true);
            Recorder::setPreRollOn (e, true);
        }

        const auto msg = rec.press();
        const double entrar = caso == 0 ? 6.0 : caso == 1 ? 3.0 : 4.0;
        tarjeta.hasta (caso == 3 ? 4.06 : caso == 2 ? 7.0 : entrar + 1.5);
        tr.stop (false, false);
        g = grabados();
        auto w = g.isEmpty() ? nullptr : dynamic_cast<te::WaveAudioClip*> (g[0]);
        ver (w != nullptr && msg.isEmpty(), "antes de grabar: se ha grabado", juce::String (casos[caso]) + " " + msg);
        if (w == nullptr) continue;
        const double s = PreRecord::seconds (*w), a = ini (w), b = fin (w), off = w->getPosition().getOffset().inSeconds();
        ver (s > 2.0 && s <= PreRecord::maxSeconds + 0.05, "antes de grabar: hay algo que recuperar", juce::String (casos[caso]) + ": " + juce::String (s, 2) + " s");
        const auto original = w->getAudioFile().getFile();
        const auto pesaba = original.getSize();

        e.getUndoManager().beginNewTransaction();
        ClipGain::setRange (*w, off + 0.02, off + 0.04, -6.0f);
        e.getUndoManager().beginNewTransaction();
        const double mas = PreRecord::reveal (*w);
        const auto r = ClipGain::ranges (*w);
        ver (std::abs (mas - s) < 1.0e-6 && casi (ini (w), a, 1.0e-6) && casi (fin (w), b, 1.0e-6) && casi (w->getPosition().getOffset().inSeconds(), off + s, 1.0e-6), "antes de grabar: el clip no se mueve", casos[caso]);
        ver (r.size() == 1 && casi (r[0].start, off + 0.02 + s, 1.0e-6), "antes de grabar: su linea de ganancia, tampoco", casos[caso]);
        ver (PreRecord::seconds (*w) == 0.0 && original.existsAsFile() && original.getSize() == pesaba, "antes de grabar: el archivo original sigue intacto", casos[caso]);

        std::unique_ptr<juce::AudioFormatReader> lector (te::AudioFileUtils::createReaderFor (engine, w->getAudioFile().getFile()));
        int saltos = 0, distintos = 0, primera = 0;
        bool cruza = false;
        juce::String donde;
        if (lector != nullptr)
        {
            juce::AudioBuffer<float> x (1, (int) lector->lengthInSamples);
            lector->read (&x, 0, x.getNumSamples(), 0, true, false);
            // Al reves que la costura: hasta 0,2 s despues de lo grabado, y todo lo de antes
            const int hasta = juce::jmin (x.getNumSamples() - 1, (int) ((off + s + 0.2) * 48000.0));
            const auto sigue = [&x] (int i)
            {
                const float d = x.getSample (0, i + 1) - x.getSample (0, i);
                return std::abs (d - 2.0e-5f) <= 2.0e-6f || std::abs (d + 39999 * 2.0e-5f) <= 1.0e-4f;
            };

            // Lo de antes de encender la rampa no cuenta: se empieza en su primer tramo seguido
            for (int seguidas = 0, i = 0; i < hasta && seguidas < 500; ++i)
            {
                seguidas = sigue (i) ? seguidas + 1 : 0;
                if (seguidas == 0) primera = i + 1;
            }
            cruza = primera < (int) ((s - 1.0) * 48000.0) && hasta > (int) (s * 48000.0);
            for (int i = primera; i < hasta; ++i)
                if (! sigue (i))
                {
                    ++saltos;
                    donde << " " << juce::String (i - (int) std::llround (s * 48000.0)) << ":" << juce::roundToInt ((x.getSample (0, i + 1) - x.getSample (0, i)) / 2.0e-5f);
                }
            // Y lo grabado es, muestra a muestra, lo del archivo original (salvo el silencio del primer bloque, que ahora suena)
            std::unique_ptr<juce::AudioFormatReader> viejoLector (te::AudioFileUtils::createReaderFor (engine, original));
            juce::AudioBuffer<float> y (1, (int) viejoLector->lengthInSamples);
            viejoLector->read (&y, 0, y.getNumSamples(), 0, true, false);
            const int desde = (int) std::llround (s * 48000.0);
            for (int i = 0; i < y.getNumSamples() && desde + i < x.getNumSamples(); ++i)
                if (x.getSample (0, desde + i) != y.getSample (0, i) && y.getSample (0, i) != 0.0f) ++distintos;
            ver (lector->lengthInSamples == desde + y.getNumSamples(), "antes de grabar: el archivo nuevo es uno detras de otro", casos[caso]);
        }
        ver (lector != nullptr && cruza && saltos == 0 && distintos == 0, "antes de grabar: sin que falte ni sobre una muestra en la union", juce::String (casos[caso]) + ": desde " + juce::String (primera / 48000.0 - s, 2) + " s de la union, " + juce::String (saltos) + " saltos" + donde + ", " + juce::String (distintos) + " distintas");

        // Alargar por la izquierda, como en Nuendo
        const double nuevo = juce::jmax (0.0, a - 1.0);
        w->setStart (seg (nuevo), true, false);
        ver (casi (ini (w), nuevo, 1.0e-6) && casi (fin (w), b, 1.0e-6), "antes de grabar: el clip se alarga por la izquierda", casos[caso]);
        e.getUndoManager().undo();
        ver (casi (ini (w), a, 1.0e-6) && w->getAudioFile().getFile() == original && casi (PreRecord::seconds (*w), s, 1.0e-6), "antes de grabar: deshacer vuelve al original", casos[caso]);
        const double otraVez = PreRecord::reveal (*w);
        ver (casi (otraVez, s, 1.0e-6), "antes de grabar: y se puede volver a pedir", casos[caso]);
    }
    tarjeta.ponerMuestra ({});

    // --- Mas de un minuto (0.29)
    {
        Recorder::setRetrospectiveMinutes (engine, 3);
        limpiar (0.0);
        tarjeta.poner ([] (double u) { return u < 40.0 ? 0.5f : 0.3f; });
        tr.play (false);
        while (! tarjeta.hasta (90.0)) {}
        tr.stop (false, false);
        const auto msg = rec.recoverLast();
        g = grabados();
        const double largo = g.isEmpty() ? 0.0 : g[0]->getPosition().getLength().inSeconds();
        ver (msg.isEmpty() && largo > 89.0 && Recorder::retrospectiveMinutes (engine) == 3 && Recorder::retrospectiveMegabytes (engine, 3) > 0, "retrospectiva de 3 minutos: recupera minuto y medio entero", juce::String (largo, 2) + " s, " + juce::String (Recorder::retrospectiveMegabytes (engine, 3)) + " MB");
        e.getUndoManager().undo();

        Recorder::setRetrospectiveMinutes (engine, 1);
        limpiar (0.0);
        tr.play (false);
        while (! tarjeta.hasta (70.0)) {}
        tr.stop (false, false);
        rec.recoverLast();
        g = grabados();
        const double corto = g.isEmpty() ? 0.0 : g[0]->getPosition().getLength().inSeconds();
        ver (corto > 58.0 && corto <= 60.1, "retrospectiva de 1 minuto: solo el ultimo", juce::String (corto, 2));
        e.getUndoManager().undo();
        Recorder::setRetrospectiveMinutes (engine, 99);
        ver (Recorder::retrospectiveMinutes (engine) == 10, "retrospectiva: no pasa de 10 minutos");
        Recorder::setRetrospectiveMinutes (engine, 1);
    }

    TrackHelpers::setArmed (*t, false);
    ver (rec.recoverLast().isNotEmpty(), "retrospectiva sin pista armada: avisa");

    tr.stop (false, false);
    tarjeta.stopThread (2000);
}
} // namespace

int pruebasEdicion (bool edicion, bool grabacion)
{
    struct Motor : MotorPruebas { bool muteTrackContentsWhilstRecording() override { return Recorder::shouldMuteWhileRecording(); } };
    te::Engine engine (edicion ? "TxSound Studio Pruebas Edicion" : "TxSound Studio Pruebas Grabacion", std::make_unique<UiPruebas>(), std::make_unique<Motor>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String (edicion ? "txstudio-pruebas-edicion" : "txstudio-pruebas-grabacion") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    if (edicion)
    {
        pruebasSilabas();
        pruebasRejilla (engine, dir);
        pruebasPortapapeles (engine, dir);
        pruebasCarpetas (engine, dir);
        pruebasSolo (engine, dir);
        pruebasGanancia (engine, dir);
    }

    if (grabacion)
        pruebasGrabacion (engine, dir);

    te::txsTrackAudibility = nullptr;
    dir.deleteRecursively();
    return fallos;
}

/** «TxStudioEngineTests demo <carpeta>»: una sesion con un poco de todo lo de S2c, para mirar la interfaz. */
void crearDemo (const juce::File& dir)
{
    te::Engine engine ("TxSound Studio Pruebas Edicion", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    dir.getChildFile ("Audio").createDirectory();
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Demo S2c.txstudio"));
    auto& e = *edit;
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    SessionTc::setup (e, tc::defaultRate(), 0);

    auto voz = [&] (const char* nombre, int semilla)
    {
        juce::Random azar (semilla);
        std::vector<std::array<double, 3>> silabas;
        for (double t = 0.2; t < 9.0;)
        {
            for (int n = 1 + azar.nextInt (4); --n >= 0;) { const double d = 0.16 + 0.12 * azar.nextDouble(); silabas.push_back ({ t, t + d, 0.25 + 0.5 * azar.nextDouble() }); t += d; }
            t += 0.15 + 0.3 * azar.nextDouble();
        }
        return escribir (dir.getChildFile ("Audio").getChildFile (juce::String (nombre) + ".wav"), 10.0, [silabas] (double t)
        {
            double v = 0.0;
            for (auto& s : silabas) if (t > s[0] && t < s[1]) v += s[2] * std::sin (juce::MathConstants<double>::pi * (t - s[0]) / (s[1] - s[0]));
            return (float) (v * std::sin (t * 1300.0) * (0.8 + 0.2 * std::sin (t * 47.0)));
        });
    };

    auto dialogos = Folders::add (e, juce::String::fromUTF8 ("Diálogos"));
    auto loc = TrackHelpers::addAudioTrack (e, false, "Locutor"), inv = TrackHelpers::addAudioTrack (e, false, "Invitada");
    auto mus = TrackHelpers::addAudioTrack (e, true, juce::String::fromUTF8 ("Música"));
    auto fx = Routing::addFxTrack (e, "Reverb");
    Folders::moveInto (*loc, dialogos);
    Folders::moveInto (*inv, dialogos);
    Routing::addSend (*loc, *fx);
    auto c = loc->insertWaveClip ("Locutor_1", voz ("Locutor_1", 1), { { seg (1.0), seg (10.0) }, {} }, false);
    ClipGain::setRange (*c, 1.5, 2.2, 6.0f);
    ClipGain::setRange (*c, 3.0, 3.8, -9.0f);
    auto d = inv->insertWaveClip ("Invitada_1", voz ("Invitada_1", 2), { { seg (2.0), seg (9.0) }, {} }, false);
    Takes::set (*dynamic_cast<te::WaveAudioClip*> (d.get()), { voz ("Invitada_1", 2), voz ("Invitada_2", 3), voz ("Invitada_3", 4) }, 7.0);
    inv->state.setProperty ("txShowTakes", true, nullptr);
    auto m = mus->insertWaveClip ("Cama", voz ("Cama", 5), { { seg (0.0), seg (10.0) }, {} }, false);
    ClipOps::setColour (*m, juce::Colours::mediumseagreen);
    te::EditFileOperations (e).save (true, true, false);
}
