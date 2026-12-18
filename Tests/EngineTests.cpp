// Pruebas de integracion del timecode con el motor real (Tracktion Engine), sin interfaz ni audio.
//   TxStudioEngineTests            (trabaja en una carpeta temporal que borra al acabar)
// No toca los ajustes ni las sesiones de TxSound Studio: usa su propio nombre de motor.
#include <tracktion_engine/tracktion_engine.h>
#include "engine/SessionTimecode.h"
#include "engine/Markers.h"
#include "engine/Normalize.h"
#include <cstdio>

namespace te = tracktion;
using namespace txs;

static int fallos = 0;
static void ver (bool ok, const char* que)
{
    std::printf ("%s  %s\n", ok ? "bien " : "FALLO", que);
    if (! ok) ++fallos;
}

static bool cerca (double a, double b) { return std::abs (a - b) < 1.0e-6; }

/** WAV de 2 s a 48 kHz con marca de tiempo BWF (muestras desde medianoche). */
static juce::File escribirBwf (const juce::File& f, juce::int64 timeReference)
{
    juce::WavAudioFormat wav;
    juce::StringPairArray meta;
    meta.set (juce::WavAudioFormat::bwavTimeReference, juce::String (timeReference));
    meta.set (juce::WavAudioFormat::bwavDescription, "prueba");
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 1, 24, meta, 0));
    juce::AudioBuffer<float> b (1, 96000);
    b.clear();
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

static double inicioDe (te::Clip* c) { return c->getPosition().getStart().inSeconds(); }

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI juce;
    te::Engine engine ("TxSound Studio Pruebas");

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txstudio-pruebas", {});
    dir.createDirectory();
    auto sesion = dir.getChildFile ("Prueba.txstudio");

    {
        auto edit = te::createEmptyEdit (engine, sesion);
        auto& e = *edit;
        SessionTc::AbsoluteClips absolutos (e);

        // --- Sesion por defecto: 25 fps, 00:00:00:00
        SessionTc::setup (e, tc::defaultRate(), 0);
        juce::String err;
        ver (SessionTc::format (e, 0.0) == "00:00:00:00", "sesion nueva empieza en 00:00:00:00");
        ver (std::string (SessionTc::rate (e).id) == "25", "25 fps por defecto");
        ver (cerca (*SessionTc::parse (e, "00:00:10:00", err), 10.0), "TC 00:00:10:00 = 10 s de la linea de tiempo");
        ver (SessionTc::format (e, 10.0) == "00:00:10:00" && SessionTc::format (e, 10.039) == "00:00:10:00"
             && SessionTc::format (e, 10.04) == "00:00:10:01", "contador: cuadro que contiene el instante");
        ver (! SessionTc::parse (e, "00:00:10:25", err) && err.isNotEmpty(), "TC no valido: error explicado");

        // --- Clip colocado en un TC
        auto track = te::getAudioTracks (e).getFirst();
        if (track == nullptr) { e.ensureNumberOfAudioTracks (1); track = te::getAudioTracks (e).getFirst(); }
        auto wavA = escribirBwf (dir.getChildFile ("a.wav"), (juce::int64) 48000 * (10 * 3600 + 2));   // TC origen 10:00:02:00
        auto clip = track->insertWaveClip ("a", wavA, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);
        ver (clip != nullptr, "clip insertado");

        auto t = SessionTc::parse (e, "00:00:05:12", err);
        clip->setStart (te::TimePosition::fromSeconds (*t), false, true);
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:00:05:12", "clip colocado en 00:00:05:12 queda en ese TC");
        ver (cerca (clip->getPosition().getLength().inSeconds(), 2.0), "colocar no cambia la duracion");

        // --- Inicio 10:00:00:00 manteniendo el TC de los clips
        auto r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("10:00:00:00", tc::defaultRate()), true);
        ver (r.failed() && SessionTc::startText (e) == "00:00:00:00", "inicio posterior a un clip: se rechaza sin tocar nada");
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:00:05:12", "... y el clip sigue en su TC");

        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("00:00:00:00", tc::defaultRate()), true);   // sin cambio
        clip->setStart (te::TimePosition::fromSeconds (*SessionTc::parse (e, "00:01:00:00", err)), false, true);
        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("00:00:30:00", tc::defaultRate()), true);
        ver (r.wasOk() && SessionTc::startText (e) == "00:00:30:00", "inicio cambiado a 00:00:30:00");
        ver (SessionTc::format (e, inicioDe (clip.get())) == "00:01:00:00" && cerca (inicioDe (clip.get()), 30.0),
             "mantener TC: el clip sigue en 00:01:00:00 (30 s desde el inicio)");
        ver (! SessionTc::parse (e, "00:00:29:24", err), "TC anterior al inicio: se rechaza");

        // --- Mantener en su sitio: cambia el TC del clip
        r = SessionTc::change (e, tc::defaultRate(), *tc::parse ("10:00:00:00", tc::defaultRate()), false);
        ver (r.wasOk() && cerca (inicioDe (clip.get()), 30.0) && SessionTc::format (e, 30.0) == "10:00:30:00",
             "mantener en su sitio: el clip pasa a 10:00:30:00");

        // --- TC de origen BWF
        const auto origen = SessionTc::fileOriginSeconds (wavA);
        ver (origen && cerca (*origen, 10 * 3600 + 2.0), "lee el TC de origen del BWF (10:00:02:00)");
        ver (! SessionTc::fileOriginSeconds (dir.getChildFile ("no-existe.wav")), "archivo sin TC: nada");
        const auto f = tc::nearestFrame (*origen + clip->getPosition().getOffset().inSeconds(), SessionTc::rate (e));
        clip->setStart (te::TimePosition::fromSeconds (SessionTc::timelineOf (e, f)), false, true);
        ver (SessionTc::format (e, inicioDe (clip.get())) == "10:00:02:00", "clip en su TC de origen: 10:00:02:00");

        // --- Otra frecuencia: el clip no se mueve en el tiempo
        r = SessionTc::change (e, *tc::findRate ("2997df"), *tc::parse ("00:00:00;00", *tc::findRate ("2997df")), false);
        ver (r.wasOk() && cerca (inicioDe (clip.get()), 2.0), "cambio a 29,97 DF sin mover el clip");
        ver (SessionTc::format (e, 0.0) == "00:00:00;00", "29,97 DF se muestra con ';'");

        // --- Marcadores
        auto m2 = Markers::add (e, 20.0, "Logo");
        auto m1 = Markers::add (e, 5.0);
        ver (m1 != nullptr && m2 != nullptr && Markers::getAll (e).size() == 2, "dos marcadores creados");
        ver (Markers::getAll (e)[0] == m1 && m1->getName().startsWith ("Marcador"), "ordenados por tiempo, con nombre automatico");
        ver (Markers::next (e, 5.0) == m2 && Markers::previous (e, 20.0) == m1 && Markers::next (e, 20.0) == nullptr,
             "siguiente y anterior");
        Markers::move (*m2, *SessionTc::parse (e, "00:00:30;00", err));
        ver (SessionTc::format (e, Markers::timeOf (*m2)) == "00:00:30;00", "marcador movido a un TC");
        auto& tempo = *e.tempoSequence.getTempo (0);
        tempo.setBpm (90.0);
        ver (SessionTc::format (e, Markers::timeOf (*m2)) == "00:00:30;00", "el marcador no se mueve si cambia el tempo");
        ver (cerca (inicioDe (clip.get()), 2.0) && clip->getSyncType() == te::Clip::syncAbsolute, "el clip de audio tampoco (anclado al tiempo)");
        Markers::rename (*m1, "  Entra locucion ");
        ver (m1->getName() == "Entra locucion", "renombrar");

        // --- Guardar y volver a abrir
        SessionTc::setDisplay (e, SessionTc::Display::bars);
        ver (te::EditFileOperations (e).save (true, true, false), "sesion guardada");
    }

    {
        auto edit = te::loadEditFromFile (engine, sesion);
        ver (edit != nullptr, "sesion abierta de nuevo");
        if (edit != nullptr)
        {
            ver (std::string (SessionTc::rate (*edit).id) == "2997df" && SessionTc::startText (*edit) == "00:00:00;00",
                 "fps e inicio se guardan en la sesion");
            ver (SessionTc::display (*edit) == SessionTc::Display::bars, "formato del contador se guarda");
            auto c = te::getAudioTracks (*edit).getFirst()->getClips().getFirst();
            ver (c != nullptr && cerca (inicioDe (c), 2.0), "el clip sigue en su sitio");
            auto ms = Markers::getAll (*edit);
            ver (ms.size() == 2 && ms[0]->getName() == "Entra locucion" && ms[1]->getName() == "Logo"
                 && SessionTc::format (*edit, Markers::timeOf (*ms[1])) == "00:00:30;00", "los marcadores se guardan");
        }
    }

    // --- Normalizar: medidas de un seno de 1 kHz a -6 dBFS (estereo, 3 s)
    {
        auto f = dir.getChildFile ("seno-norm.wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000.0, 2, 24, {}, 0));
            juce::AudioBuffer<float> b (2, 3 * 48000);
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / 48000.0));
            b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        auto m = Normalize::measure (*r, 0, r->lengthInSamples);
        ver (m && std::abs (m->peakDb + 6.02f) < 0.05f, "normalizar: pico del seno -6,0 dBFS");
        ver (m && std::abs (m->rmsDb + 9.03f) < 0.05f, "normalizar: RMS del seno -9,0 dBFS");
        ver (m && m->lufs > -7.5f && m->lufs < -5.5f, "normalizar: sonoridad integrada del seno (unos -6,7 LUFS)");
        Normalize::Settings s { Normalize::Mode::peak, -1.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) - 5.02f) < 0.05f, "pico a -1 dBFS: +5,0 dB");
        s = { Normalize::Mode::rms, -20.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) + 10.97f) < 0.05f, "RMS a -20 dBFS: -11,0 dB");
        s = { Normalize::Mode::lufs, -23.0f };
        ver (m && std::abs (*Normalize::gainFor (*m, s) - (-23.0f - m->lufs)) < 0.001f, "LUFS a -23: objetivo menos la medida");
        std::unique_ptr<juce::AudioFormatReader> r2 (fm.createReaderFor (f));
        auto corto = Normalize::measure (*r2, 0, 4800);   // 0,1 s: demasiado corto para la integrada
        ver (corto && ! Normalize::gainFor (*corto, s) && Normalize::gainFor (*corto, { Normalize::Mode::peak, -1.0f }),
             "clip de 0,1 s: sin LUFS (no se toca) pero si pico");
        juce::PropertiesFile::Options o;
        o.applicationName = "txstudio-pruebas-normalizar";
        o.folderName = dir.getFullPathName();
        juce::PropertiesFile p (dir.getChildFile ("ajustes.xml"), o);
        Normalize::save (p, { Normalize::Mode::lufs, -24.0f });
        auto l = Normalize::load (p);
        ver (l.mode == Normalize::Mode::lufs && std::abs (l.target + 24.0f) < 0.001f, "se recuerda el ultimo ajuste");
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos ? 1 : 0;
}
