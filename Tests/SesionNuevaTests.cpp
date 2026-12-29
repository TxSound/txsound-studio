// «TxStudioEngineTests sesionnueva» (0.65): formato de la sesion, propuesta segun el material y ley de panorama.
#include "Tarjeta.h"
#include "engine/PanLaw.h"
#include "engine/Routing.h"
#include "engine/SessionFormat.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "engine/TrackTools.h"

using namespace txs;

int pruebasSesionNueva()
{
    te::Engine engine ("TxSound Studio Pruebas Sesion Nueva", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-nueva-" + juce::Uuid().toString());
    dir.createDirectory();
    auto hacer = [&] (const char* n, double rate, int bits, double dur)
    {
        auto f = dir.getChildFile (n);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), rate, 1, bits, {}, 0));
        juce::AudioBuffer<float> b (1, (int) (dur * rate));
        b.clear();
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    };
    const auto a = hacer ("a.wav", 48000, 24, 3), b = hacer ("b.wav", 44100, 16, 1), c = hacer ("c.wav", 44100, 16, 1), f = hacer ("f.wav", 96000, 32, 9);
    auto p = SessionFormat::propose (engine, { a, b, c });
    ver (p && p->format.rate == 48000.0 && p->format.bits == 24 && p->read == 3 && p->different == 2, "propuesta: la frecuencia de mas material, no de mas archivos");
    p = SessionFormat::propose (engine, { a, f });
    ver (p && p->format.rate == 96000.0 && p->format.bits == 32, "propuesta: coma flotante si la hay");
    ver (! SessionFormat::propose (engine, { dir.getChildFile ("nada.wav") }), "propuesta: sin nada que leer, ninguna");

    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
    auto& e = *edit;
    e.getMasterVolumePlugin()->setVolumeDb (0.0f);
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    const auto onda = escribir (dir.getChildFile ("Audio/tono.wav"), 2.0, [] (double t) { return 0.25f * (float) std::sin (t * 2764.6); });
    auto* mono = TrackHelpers::addAudioTrack (e, false, "Mono");
    mono->insertWaveClip ("m", onda, { { seg (0), seg (2) }, {} }, false);
    const auto pico = [&] { return mezcla (e, dir.getChildFile ("m.wav"), 0.5, 1.5).getMagnitude (0, 40000); };
    const float antes = pico();
    ver (! PanLaw::isStored (e) && mono->getVolumePlugin()->getPanLaw() == te::PanLawLinear, "panorama: una sesion antigua, como siempre");
    PanLaw::set (e, te::PanLaw3dBCenter);
    ver (std::abs (juce::Decibels::gainToDecibels (pico() / antes) + 3.0f) < 0.05f, "panorama: -3 dB en el centro", juce::String (juce::Decibels::gainToDecibels (pico() / antes), 2));
    mono->getVolumePlugin()->setPan (-1.0f);
    ver (std::abs (pico() / antes - 1.0f) < 0.01f, "panorama: y entera por un lado", juce::String (pico() / antes, 3));
    mono->getVolumePlugin()->setPan (0.0f);
    auto* otra = TrackHelpers::addAudioTrack (e, false, "Otra");
    auto* estereo = TrackHelpers::addAudioTrack (e, true, "Estereo");
    auto* grupo = Routing::addGroupTrack (e, "Grupo");
    ver (otra->getVolumePlugin()->getPanLaw() == te::PanLaw3dBCenter && estereo->getVolumePlugin()->getPanLaw() == te::PanLawLinear
          && grupo->getVolumePlugin()->getPanLaw() == te::PanLawLinear && e.getMasterVolumePlugin()->getPanLaw() == te::PanLawLinear, "panorama: solo en las mono");
    TrackTools::convert (*otra, true);
    ver (otra->getVolumePlugin()->getPanLaw() == te::PanLawLinear, "panorama: al convertirla en estereo, deja de contar");
    te::EditFileOperations (e).save (true, true, false);
    auto vuelta = te::loadEditFromFile (engine, e.editFileRetriever());
    ver (PanLaw::of (*vuelta) == te::PanLaw3dBCenter && te::getAudioTracks (*vuelta)[0]->getVolumePlugin()->getPanLaw() == te::PanLaw3dBCenter, "panorama: se guarda");
    ver (Templates::find ("documental") != nullptr && Templates::find ("programa") != nullptr, "plantillas: Documental y Programa de TV");
    vuelta.reset();
    edit.reset();
    dir.deleteRecursively();
    return fallos;
}
