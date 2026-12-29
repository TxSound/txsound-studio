// «TxStudioEngineTests silencio» (0.64): detectar silencio, duplicar con separacion y copiar una pieza.
#include "Tarjeta.h"
#include "engine/ClipGain.h"
#include "engine/Grid.h"
#include "engine/Repeats.h"
#include "engine/SilenceCut.h"
#include "engine/PieceCopy.h"
#include "engine/TrackHelpers.h"

using namespace txs;

int pruebasSilencio()
{
    te::Engine engine ("TxSound Studio Pruebas Silencio", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-silencio-" + juce::Uuid().toString());
    dir.createDirectory();
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
    auto& e = *edit;
    auto& um = e.getUndoManager();
    e.getMasterVolumePlugin()->setVolumeDb (0.0f);
    auto casi = [] (double a, double b, double d) { return std::abs (a - b) <= d; };
    auto dice = [] (const std::vector<SilenceCut::Segment>& v) { juce::String s; for (auto& x : v) s << juce::String (x.start, 2) << "-" << juce::String (x.end, 2) << " "; return s.trim(); };

    // Suena de 1 a 2, de 2,1 a 3 (hueco corto) y de 5 a 6; dura 8
    auto suena = [] (double t) { return (t >= 1 && t < 2) || (t >= 2.1 && t < 3) || (t >= 5 && t < 6); };
    const auto f = escribir (dir.getChildFile ("Audio/voz.wav"), 8.0, [&] (double t) { return (suena (t) ? 0.3f : 0.0005f) * (float) std::sin (t * 2764.6); });
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    const auto env = Speech::envelope (*r);
    r.reset();
    SilenceCut::Settings s;
    s.before = s.after = 0.0;
    auto on = SilenceCut::sounding (env, 0.0, 8.0, 0.0f, s);
    ver (on.size() == 2 && casi (on[0].start, 1, 0.01) && casi (on[0].end, 3, 0.01) && casi (on[1].start, 5, 0.01) && casi (on[1].end, 6, 0.01), "silencio: los sonidos, sin partir por un hueco corto", dice (on));
    s.minimum = 0.05;
    ver (SilenceCut::sounding (env, 0.0, 8.0, 0.0f, s).size() == 3, "silencio: con un minimo menor, si");
    s.minimum = 0.3;
    s.before = 0.1;
    s.after = 0.2;
    on = SilenceCut::sounding (env, 0.0, 8.0, 0.0f, s);
    ver (casi (on[0].start, 0.9, 0.01) && casi (on[1].end, 6.2, 0.01), "silencio: margen antes y despues", dice (on));
    ver (SilenceCut::silences (on, 0.0, 8.0).size() == 3, "silencio: los huecos", dice (SilenceCut::silences (on, 0.0, 8.0)));
    ver (SilenceCut::sounding (env, 0.0, 8.0, 40.0f, s).size() == 1, "silencio: cuenta la ganancia del clip");
    s.threshold = 0.0f;
    ver (SilenceCut::sounding (env, 0.0, 8.0, 0.0f, s).empty(), "silencio: todo por debajo del umbral");
    s.threshold = -45.0f;
    s.before = s.after = 5.0;
    on = SilenceCut::sounding (env, 0.0, 8.0, 0.0f, s);
    ver (on.size() == 1 && on[0].start == 0.0 && on[0].end == 8.0, "silencio: el margen no se sale del clip");
    s.before = 0.1;
    s.after = 0.2;

    auto* a = TrackHelpers::addAudioTrack (e, false, "Voz");
    // El clip empieza en 10 con el archivo desde 0,5
    auto clip = a->insertWaveClip ("voz", f, { { seg (10.0), seg (17.0) }, te::TimeDuration::fromSeconds (0.5) }, false);
    const auto gaps = SilenceCut::silences (SilenceCut::sounding (env, 0.5, 7.5, 0.0f, s), 0.5, 7.5);
    um.beginNewTransaction();
    auto queda = SilenceCut::apply (*clip, gaps, false);
    ver (queda.size() == 5 && a->getClips().size() == 5, "separar: cinco trozos", juce::String (queda.size()));
    um.undo();
    ver (a->getClips().size() == 1 && casi (a->getClips()[0]->getPosition().getEnd().inSeconds(), 17.0, 1e-6), "separar: un deshacer");
    um.beginNewTransaction();
    queda = SilenceCut::apply (*dynamic_cast<te::AudioClipBase*> (a->getClips()[0]), gaps, true);
    ver (queda.size() == 2 && a->getClips().size() == 2 && casi (inicioDe (queda[0]), 10.4, 0.01) && casi (queda[1]->getPosition().getEnd().inSeconds(), 15.7, 0.01)
          && casi (ClipGain::toSource (*queda[1], inicioDe (queda[1])), 4.9, 0.01), "borrar: quedan los sonidos, en su sitio", juce::String (inicioDe (queda[0]), 3));
    um.undo();
    ver (a->getClips().size() == 1, "borrar: un deshacer");

    // --- Separacion entre copias
    using namespace Repeats;
    auto lista = [&] (Spacing p, int n = 3) { juce::StringArray t; for (auto x : starts (e, 2.0, 1.5, n, p)) t.add (juce::String (x, 3)); return t.joinIntoString (" "); };
    ver (lista ({}) == "3.500 5.000 6.500", "copias: seguidas, como siempre", lista ({}));
    ver (lista ({ 0.5, Unit::seconds, From::end }) == "4.000 6.000 8.000", "copias: segundos, de final a principio");
    ver (lista ({ 4.0, Unit::seconds, From::start }) == "6.000 10.000 14.000", "copias: segundos, de principio a principio");
    ver (lista ({ 5.0, Unit::frames, From::end }) == "3.700 5.400 7.100", "copias: cuadros a 25", lista ({ 5.0, Unit::frames, From::end }));
    e.tempoSequence.getTempos()[0]->setBpm (120.0);       // compas de 2 s
    ver (lista ({ 1.0, Unit::bars, From::start }) == "4.000 6.000 8.000", "copias: compases", lista ({ 1.0, Unit::bars, From::start }));
    ver (lista ({ 0.0, Unit::seconds, From::start }).isEmpty() && lista ({ -1.0, Unit::seconds, From::end }).isEmpty(), "copias: sin avanzar, ninguna");

    // La sesion se destruye despues que las referencias a sus clips
    dir.deleteRecursively();
    return fallos;
}
