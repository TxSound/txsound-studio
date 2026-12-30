// Revision de la base (0.67.2):
//  - «azar»: cadenas largas de operaciones de edicion al azar; al deshacerlas y rehacerlas una a una, la sesion pasa por los mismos
//    estados, suena igual y se abre igual. Con otro numero detras, otra tirada.
//  - «exacto»: lo exportado es lo que se oye, con su duracion exacta, su pico real y su TC a todas las velocidades.
#include "Tarjeta.h"
#include "engine/ClipFormat.h"
#include "engine/ClipGain.h"
#include "engine/ClipOps.h"
#include "engine/Clipboard.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Markers.h"
#include "engine/NewTracks.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Solo.h"
#include "engine/TrackHelpers.h"
#include "engine/TrackTools.h"
#include "engine/Video.h"

using namespace txs;

namespace
{
/** La sesion, sin lo que no se deshace: el cursor y la hora del ultimo cambio. */
juce::String retrato (te::Edit& e)
{
    e.dispatchPendingUpdatesSynchronously();
    auto s = e.state.createCopy();
    s.removeChild (s.getChildWithName (te::IDs::TRANSPORT), nullptr);
    s.removeProperty (te::IDs::lastSignificantChange, nullptr);
    s.removeProperty (te::IDs::projectID, nullptr);

    // El orden de las propiedades no dice nada: al deshacer, una que se quito vuelve al final
    std::function<void (juce::ValueTree, juce::String&, int)> pasar = [&] (juce::ValueTree v, juce::String& t, int nivel)
    {
        juce::StringArray p;
        if (v.hasType (te::IDs::DEVICE)) return;        // «track 7»: el numero de la pista, que el motor reescribe solo
        for (int i = 0; i < v.getNumProperties(); ++i) p.add (v.getPropertyName (i).toString() + "=" + v[v.getPropertyName (i)].toString());
        p.sort (false);
        t << juce::String::repeatedString (" ", nivel) << v.getType().toString() << " " << p.joinIntoString (" ") << "\n";
        for (auto c : v) pasar (c, t, nivel + 1);
    };
    juce::String t;
    t.preallocateBytes (1 << 18);
    pasar (s, t, 0);
    return t;
}

juce::String diferencia (const juce::String& a, const juce::String& b)
{
    const auto x = juce::StringArray::fromLines (a), y = juce::StringArray::fromLines (b);
    for (int i = 0; i < juce::jmax (x.size(), y.size()); ++i)
        if (x[i] != y[i])
        {
            int k = 0;
            while (k < x[i].length() && x[i][k] == y[i][k]) ++k;
            k = juce::jmax (0, k - 60);
            return "linea " + juce::String (i) + ": antes «" + x[i].substring (k, k + 220).trim() + "» ahora «" + y[i].substring (k, k + 220).trim() + "»";
        }
    return {};
}

float distinto (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumSamples() != b.getNumSamples()) return 99.0f;
    float peor = 0.0f;
    for (int i = 0; i < a.getNumSamples(); ++i) peor = juce::jmax (peor, std::abs (a.getSample (0, i) - b.getSample (0, i)));
    return peor;
}
}

int pruebasAzar (int semilla, bool paso)
{
    te::Engine engine ("TxSound Studio Pruebas Azar " + juce::String (semilla), std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-azar") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    {
        const auto archivo = dir.getChildFile ("Azar.txstudio");
        auto edit = te::createEmptyEdit (engine, archivo);
        auto& e = *edit;
        for (auto x : te::getAudioTracks (e)) e.deleteTrack (x);
        SessionTc::setup (e, tc::defaultRate(), 0);
        te::EditFileOperations (e).save (true, true, false);
        SessionTc::AbsoluteClips absolutos (e);
        auto audio = dir.getChildFile ("Audio");
        juce::Array<juce::File> mono;
        for (int i = 0; i < 3; ++i) mono.add (escribir (audio.getChildFile ("m" + juce::String (i) + ".wav"), 6.0, [i] (double t) { return 0.15f * (float) std::sin (t * (900.0 + 700.0 * i)); }));
        const auto estereo = audio.getChildFile ("est.wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (estereo.createOutputStream().release(), 48000.0, 2, 24, {}, 0));
            juce::AudioBuffer<float> b (2, 240000);
            for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, 0.1f * (float) std::sin (i * 0.05)); b.setSample (1, i, 0.07f * (float) std::sin (i * 0.031)); }
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        for (int i = 0; i < 4; ++i)
        {
            auto t = TrackHelpers::addAudioTrack (e, i == 3, "P" + juce::String (i));
            for (int k = 0; k < 3; ++k)
                if (auto c = t->insertWaveClip ("c" + juce::String (i) + juce::String (k), i == 3 ? estereo : mono[i], { { seg (k * 5.0), seg (k * 5.0 + 4.0) }, te::TimeDuration::fromSeconds (0.5) }, false))
                    c->setAutoCrossfade (true);
        }
        Routing::addFxTrack (e, "FX");
        Routing::addGroupTrack (e, "Grupo");
        esperar (200);
        auto& um = e.getUndoManager();
        um.clearUndoHistory();
        um.setMaxNumberOfStoredUnits (100000000, 100000);       // el motor guarda unos 30 pasos: aqui, todos

        juce::Random r (semilla);
        auto pistas = [&] { juce::Array<te::AudioTrack*> p; for (auto t : te::getAudioTracks (e)) if (Routing::isSourceTrack (*t)) p.add (t); return p; };
        auto todos = [&] { ClipOps::Clips c; for (auto t : pistas()) for (auto x : t->getClips()) c.add (x); return c; };
        juce::StringArray hechas;
        juce::String cual;

        auto operar = [&]
        {
            const auto clips = todos();
            const auto lista = pistas();
            auto* c = clips.isEmpty() ? nullptr : clips[r.nextInt (clips.size())];
            auto* a = dynamic_cast<te::AudioClipBase*> (c);
            auto* t = lista.isEmpty() ? nullptr : lista[r.nextInt (lista.size())];
            const double ini = c != nullptr ? inicioDe (c) : 0.0, dura = c != nullptr ? c->getPosition().getLength().inSeconds() : 0.0, x = r.nextDouble();
            int op = r.nextInt (24);
            if (clips.size() > 60 && op > 20) op = 3;
            if (a == nullptr) op = 20;
            if (t == nullptr) op = 14;

            switch (op)
            {
                case 0:  cual = "mover"; ClipOps::moveTo ({ c }, x * 18.0); break;
                case 1:  cual = "a otra pista"; ClipFormat::move ({ { te::Clip::Ptr (c), t } }); break;
                case 2:  case 21: cual = "dividir"; if (dura > 0.1) { c->getClipTrack()->splitClip (*c, seg (ini + dura * (0.1 + 0.8 * x))); ClipGain::makeUnique (e); } break;
                case 3:  cual = "borrar clip"; if (clips.size() > 6) c->removeFromParent(); break;
                case 4:  cual = "fundido de entrada"; a->setFadeIn (te::TimeDuration::fromSeconds (x * dura * 0.5)); break;
                case 5:  cual = "fundido de salida"; a->setFadeOut (te::TimeDuration::fromSeconds (x * dura * 0.5)); a->setFadeOutType (x > 0.5 ? te::AudioFadeCurve::convex : te::AudioFadeCurve::sCurve); break;
                case 6:  cual = "ganancia"; a->setGainDB ((float) (x * 12.0 - 9.0)); break;
                case 7:  cual = "linea de ganancia"; ClipGain::setRange (*c, 0.5 + x, 0.8 + x * 1.5, (float) (x * 12.0 - 8.0)); break;
                case 8:  cual = "polaridad"; ClipGain::setInverted (*c, ! ClipGain::isInverted (*c)); break;
                case 9:  cual = "mute de clip"; c->setMuted (! c->isMuted()); break;
                case 10: cual = "recortar principio"; c->setStart (seg (ini + dura * 0.4 * x), true, false); break;
                case 11: cual = "recortar final"; c->setEnd (seg (ini + dura * (0.5 + 0.5 * x)), true); break;
                case 12: { cual = "copiar y pegar"; const Clipboard::Keeper k; Clipboard::Pasted p; if (Clipboard::copy (e, { c }, {})) Clipboard::paste (e, t, x * 18.0, p); break; }
                case 13: cual = "separar un tramo"; ClipOps::isolate (e, lista, x * 10.0, x * 10.0 + 1.7); ClipGain::makeUnique (e); break;
                case 14: cual = "pista nueva"; if (te::getAudioTracks (e).size() < 12) NewTracks::create (e, { { (NewTracks::Type) (x < 0.5 ? 0 : x < 0.8 ? 1 : 5), 1, {} } }); break;
                case 15: cual = "borrar pista"; if (lista.size() > 4) { TrackHelpers::keepSettings (*t); Routing::prepareForDeletion (*t); e.deleteTrack (t); } break;
                case 16: { cual = "a una carpeta o fuera"; te::AudioTrack* f = nullptr; for (auto g : te::getAudioTracks (e)) if (Folders::isFolder (*g)) f = g; Folders::moveInto (*t, x < 0.6 ? f : nullptr); break; }
                case 17: { cual = "salida"; auto g = Routing::getGroupTracks (e); if (! g.isEmpty() && x < 0.6) Routing::setOutput (*t, { Routing::Output::Type::group, g[0]->itemID.toString(), {} }); else Routing::setOutput (*t, {}); break; }
                case 18: { cual = "envio"; auto f = Routing::getFxTracks (e); if (! f.isEmpty() && Routing::getSends (*t).size() < 3) Routing::addSend (*t, *f[0]); break; }
                case 19: { cual = "marcador"; if (auto m = Markers::getAll (e); m.size() > 3) Markers::remove (*m[0]); else Markers::add (e, x * 15.0); break; }
                case 20: cual = "duplicar pista"; if (te::getAudioTracks (e).size() < 12 && TrackTools::canDuplicate (*t)) TrackTools::duplicate (*t, true); break;
                case 22: cual = "mono o estereo"; if (TrackTools::canConvert (*t)) TrackTools::convert (*t, ! TrackHelpers::isStereo (*t)); break;
                default: cual = "mover todos"; ClipOps::moveTo (clips, x * 2.0); break;        // el mute de pista, a proposito, no se deshace
            }
        };

        std::vector<juce::String> estados { retrato (e) };
        const auto antes = mezcla (e, dir.getChildFile ("a.wav"), 0.0, 20.0);
        juce::StringArray sueltos;

        for (int i = 0; i < 150; ++i)
        {
            um.beginNewTransaction ("op " + juce::String (i));
            operar();
            esperar (i % 3 == 0 ? 15 : 2);                  // lo que el motor hace despues, por su cuenta
            const auto ahora = retrato (e);
            const bool suyo = um.getUndoDescription() == "op " + juce::String (i);
            if (ahora == estados.back() && ! suyo) continue;          // no ha tenido efecto
            if (! suyo) sueltos.add (cual + " -> «" + um.getUndoDescription() + "»");
            estados.push_back (ahora);
            hechas.add (cual);

            if (paso)       // para buscar un fallo: abrirla despues de cada operacion
            {
                te::EditFileOperations (e).save (true, true, false);
                auto otra = te::loadEditFromFile (engine, archivo);
                esperar (120);
                const auto x = mezcla (e, dir.getChildFile ("x.wav"), 0.0, 20.0), y = mezcla (*otra, dir.getChildFile ("y.wav"), 0.0, 20.0);
                if (distinto (x, y) > 1.0e-6f)
                {
                    int m = 0;
                    while (std::abs (x.getSample (0, m) - y.getSample (0, m)) < 1.0e-6f) ++m;
                    juce::String t;
                    for (int k = m; k < m + 4000; k += 800) t << "\n  " << x.getSample (0, k) << " / " << y.getSample (0, k);
                    for (auto pa : te::getAudioTracks (e))
                        for (auto c : pa->getClips())
                            if (auto a = dynamic_cast<te::AudioClipBase*> (c))
                                if (auto b = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*otra, a->itemID)))
                                    if (std::abs ((a->getFadeIn() - b->getFadeIn()).inSeconds()) > 1.0e-6 || std::abs ((a->getFadeOut() - b->getFadeOut()).inSeconds()) > 1.0e-6 || a->getClipTrack()->getClips().indexOf (a) != b->getClipTrack()->getClips().indexOf (b))
                                        t << "\n  " << pa->getName() << " " << a->itemID.toString() << " " << inicioDe (a) << "+" << a->getPosition().getLength().inSeconds() << " en " << a->getClipTrack()->getClips().indexOf (a) << "/" << b->getClipTrack()->getClips().indexOf (b)
                                          << " fundidos " << a->getFadeIn().inSeconds() << "," << a->getFadeOut().inSeconds() << " / " << b->getFadeIn().inSeconds() << "," << b->getFadeOut().inSeconds() << " guardados " << a->state[te::IDs::fadeIn].toString() << "," << a->state[te::IDs::fadeOut].toString();
                    const auto viva = retrato (e), abierta = retrato (*otra);
                    for (auto& linea : juce::StringArray::fromLines (viva)) if (! abierta.contains (linea.trim())) t << "\n  viva    " << linea;
                    for (auto& linea : juce::StringArray::fromLines (abierta)) if (! viva.contains (linea.trim())) t << "\n  abierta " << linea;
                    ver (false, "azar: abierta tras la operacion", cual + " (" + juce::String (hechas.size()) + ") segundo " + juce::String (m / 48000.0, 3) + " dif " + juce::String (distinto (x, y)) + t);
                    std::cout << "ANTES\n" << estados[estados.size() - 2] << "\nDESPUES\n" << ahora << std::endl;
                    std::_Exit (1);
                }
            }
        }
        ver (hechas.size() > 90, "azar: operaciones con efecto", juce::String (hechas.size()));
        ver (sueltos.isEmpty(), "azar: cada operacion es un paso", sueltos.joinIntoString ("; ").substring (0, 400));
        ver (te::EditFileOperations (e).save (true, true, false), "azar: se guarda");
        const auto despues = mezcla (e, dir.getChildFile ("b.wav"), 0.0, 20.0);
        ver (despues.getMagnitude (0, 0, despues.getNumSamples()) > 0.01f, "azar: suena", juce::String (distinto (antes, despues)));

        {
            auto otra = te::loadEditFromFile (engine, archivo);
            esperar (200);
            const auto abierta = mezcla (*otra, dir.getChildFile ("c.wav"), 0.0, 20.0);
            ver (distinto (abierta, despues) < 1.0e-6f, "azar: abierta otra vez, suena igual", juce::String (distinto (abierta, despues), 8));
        }

        for (int vuelta = 0; vuelta < 2; ++vuelta)
        {
            juce::StringArray mal;
            for (int i = hechas.size(); --i >= 0;)
            {
                if (! um.undo()) { mal.add ("no hay nada que deshacer en " + hechas[i]); break; }
                esperar (i % 4 == 0 ? 15 : 1);
                if (const auto ahora = retrato (e); ahora != estados[(size_t) i]) mal.add ("deshacer " + juce::String (i) + " «" + hechas[i] + "»: " + diferencia (estados[(size_t) i], ahora));
                if (! mal.isEmpty()) break;
            }
            ver (mal.isEmpty(), "azar: deshacer pasa por los mismos estados", mal.joinIntoString ("\n         "));
            if (! mal.isEmpty()) break;
            const auto vuelto = mezcla (e, dir.getChildFile ("d.wav"), 0.0, 20.0);
            ver (distinto (vuelto, antes) < 1.0e-6f, "azar: todo deshecho, suena como al principio", juce::String (distinto (vuelto, antes), 8));

            mal.clear();
            for (int i = 0; i < hechas.size(); ++i)
            {
                if (! um.redo()) { mal.add ("no hay nada que rehacer en " + juce::String (i) + " " + hechas[i]); break; }
                esperar (i % 4 == 0 ? 15 : 1);
                if (const auto ahora = retrato (e); ahora != estados[(size_t) i + 1]) mal.add ("rehacer «" + hechas[i] + "»: " + diferencia (estados[(size_t) i + 1], ahora));
                if (! mal.isEmpty()) break;
            }
            if (vuelta == 0 && ! mal.isEmpty()) { ver (false, "azar: rehacer", mal[0]); break; }
            ver (mal.isEmpty(), "azar: rehacer, tambien", mal.joinIntoString ("\n         "));
            const auto rehecho = mezcla (e, dir.getChildFile ("e.wav"), 0.0, 20.0);
            ver (distinto (rehecho, despues) < 1.0e-6f, "azar: todo rehecho, suena como al final", juce::String (distinto (rehecho, despues), 8));
        }
        engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    }

    dir.deleteRecursively();
    return fallos;
}

//==============================================================================
int pruebasExacto()
{
    te::Engine engine ("TxSound Studio Pruebas Exacto", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-exacto") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    // --- Pico real: senales de las que se sabe el pico entre muestras
    {
        juce::Random r (7);
        double peor = 0.0;
        juce::String cual;
        for (int i = 0; i < 24; ++i)
        {
            const double f = i == 0 ? 12000.0 : 200.0 + r.nextDouble() * 15000.0, fase = i == 0 ? juce::MathConstants<double>::pi / 4.0 : r.nextDouble() * 6.28;
            auto a = escribir (dir.getChildFile ("tp.wav"), 1.0, [&] (double t) { return (float) (0.5 * juce::jmin (1.0, t * 20.0, (1.0 - t) * 20.0) * std::sin (juce::MathConstants<double>::twoPi * f * t + fase)); });
            float lufs = 0.0f, tp = 0.0f;
            double s = 0.0;
            Exporter::measureFile (a, lufs, tp, s);
            const double e = tp + 6.0206;
            if (std::abs (e) > std::abs (peor)) { peor = e; cual = juce::String (f, 0) + " Hz"; }
        }
        ver (std::abs (peor) < 0.7, "exacto: pico real de un tono", juce::String (peor, 3) + " dB en " + cual);

        // Un programa con muchos transitorios, frente a una reconstruccion por seno cardinal (la definicion)
        std::vector<float> x (24000);
        for (auto& v : x) v = juce::jlimit (-0.7f, 0.7f, (r.nextFloat() - 0.5f) * 1.8f);
        for (size_t i = x.size() - 1; i > 0; --i) x[i] = 0.6f * x[i] + 0.4f * x[i - 1];
        auto a = escribir (dir.getChildFile ("tp2.wav"), 0.5, [&] (double t) { return x[(size_t) juce::jmin (23999, (int) std::llround (t * 48000.0))]; });
        double pico = 0.0;
        for (int i = 64; i < 24000 - 64; ++i)
            for (int k = 0; k < 8; ++k)
            {
                double s = 0.0;
                for (int j = -48; j <= 48; ++j)
                {
                    const double d = k / 8.0 - j, w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * d / 50.0);
                    s += x[(size_t) (i + j)] * w * (std::abs (d) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * d) / (juce::MathConstants<double>::pi * d));
                }
                pico = juce::jmax (pico, std::abs (s));
            }
        float lufs = 0.0f, tp = 0.0f;
        double s = 0.0;
        Exporter::measureFile (a, lufs, tp, s);
        ver (std::abs (tp - juce::Decibels::gainToDecibels (pico)) < 1.0, "exacto: pico real de un programa", juce::String (tp, 2) + " medido, " + juce::String (juce::Decibels::gainToDecibels (pico), 2) + " de verdad");
    }

    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Exacto.txstudio"));
        auto& e = *edit;
        for (auto x : te::getAudioTracks (e)) e.deleteTrack (x);
        SessionTc::setup (e, tc::defaultRate(), 0);
        e.playInStopEnabled = true;
        e.getMasterVolumePlugin()->setVolumeDb (-3.0f);
        te::EditFileOperations (e).save (true, true, false);
        auto a = TrackHelpers::addAudioTrack (e, false, "A"), b = TrackHelpers::addAudioTrack (e, true, "B"), fx = Routing::addFxTrack (e, "FX");
        auto fuente = escribir (dir.getChildFile ("f.wav"), 8.0, [] (double t) { return 0.3f * (float) std::sin (t * 2000.0) + 0.1f * (float) std::sin (t * 23000.0); });
        auto c1 = a->insertWaveClip ("1", fuente, { { seg (0.0), seg (3.0) }, {} }, false), c2 = a->insertWaveClip ("2", fuente, { { seg (2.5), seg (6.0) }, te::TimeDuration::fromSeconds (1.0) }, false);
        auto c3 = b->insertWaveClip ("3", fuente, { { seg (0.7013), seg (5.0) }, {} }, false);
        c1->setAutoCrossfade (true); c2->setAutoCrossfade (true);
        c1->setFadeIn (te::TimeDuration::fromSeconds (0.8));
        c3->setFadeOut (te::TimeDuration::fromSeconds (1.3));
        c3->setGainDB (-4.0f);
        ClipGain::setRange (*c3, 1.0, 2.0, -9.0f);
        a->getVolumePlugin()->setPan (-0.4f);
        b->getVolumePlugin()->setVolumeDb (-2.5f);
        Routing::addSend (*a, *fx);
        esperar (200);

        // --- Lo exportado, frente a lo que sale por la tarjeta
        Tarjeta tarjeta (engine);
        auto& tr = e.getTransport();
        tr.ensureContextAllocated();
        std::vector<float> oido;
        std::atomic<bool> apuntar { false };
        oido.reserve (48000 * 20);
        tarjeta.alBloque = [&] (const juce::AudioBuffer<float>& x) { if (apuntar && oido.size() + 960 < oido.capacity()) for (int i = 0; i < x.getNumSamples(); ++i) { oido.push_back (x.getSample (0, i)); oido.push_back (x.getSample (1, i)); } };
        esperar (200);
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.setPosition (seg (0.0));
        esperar (200);
        apuntar = true;
        tr.play (false);
        tarjeta.ctx = tr.getCurrentPlaybackContext();
        tarjeta.hasta (6.3);
        tr.stop (false, false);
        apuntar = false;
        tarjeta.stopThread (2000);

        Exporter::Job j;
        j.what = Exporter::What::range;
        j.start = 0.0; j.end = 6.0;
        j.format.bits = 32;
        j.folder = dir.getChildFile ("Exp");
        j.replace = true;
        auto leer = [&] (const juce::File& f)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> l (fm.createReaderFor (f));
            juce::AudioBuffer<float> x (2, l != nullptr ? (int) l->lengthInSamples : 0);
            if (l != nullptr) l->read (&x, 0, x.getNumSamples(), 0, true, true);
            return x;
        };
        const auto res = Exporter::run (e, j);
        ver (res.ok && res.files.size() == 1, "exacto: exporta", res.error);
        const auto x = res.ok ? leer (res.files[0].file) : juce::AudioBuffer<float> (2, 0);
        // Donde empieza lo oido: por parecido en un trozo del medio
        int desde = -1;
        double mejor = 1.0e9;
        if (x.getNumSamples() == 288000)
            for (int d = 0; d < (int) oido.size() / 2 - 288000; ++d)
            {
                double s = 0.0;
                for (int i = 0; i < 400; ++i) s += std::abs (oido[(size_t) (2 * (d + 170000 + i * 7))] - x.getSample (0, 170000 + i * 7));
                if (s < mejor) { mejor = s; desde = d; }
            }
        float peor = 0.0f;
        int donde = 0;
        if (desde >= 0)
            for (int i = 2400; i < 288000; ++i)             // los primeros 50 ms, la entrada suave del motor al arrancar
                for (int c = 0; c < 2; ++c)
                    if (const float d = std::abs (oido[(size_t) (2 * (desde + i) + c)] - x.getSample (c, i)); d > peor) { peor = d; donde = i; }
        ver (desde >= 0 && peor < 2.0e-4f, "exacto: lo exportado es lo que se oye (fundidos, cruce, ganancias, panorama y envio)", juce::String (juce::Decibels::gainToDecibels (peor, -200.0f), 1) + " dB en la muestra " + juce::String (donde));

        // --- Duracion exacta y TC, con tramos cualquiera y a todas las frecuencias
        juce::Random r (11);
        juce::StringArray mal;
        const auto antesTc = SessionTc::startText (e);
        for (int i = 0; i < 12; ++i)
        {
            const double hz[] { 44100.0, 48000.0, 88200.0, 96000.0 };
            j.format.rate = hz[i % 4];
            j.format.bits = i % 3 == 0 ? 16 : 24;
            j.start = r.nextDouble() * 2.0;
            j.end = j.start + 0.05 + r.nextDouble();
            j.tracks.clear();
            j.tracks.add (a->itemID); j.tracks.add (b->itemID);
            const auto q = Exporter::run (e, j);
            const auto bien = (juce::int64) std::llround ((j.end - j.start) * j.format.rate);
            for (auto& f : q.files)
            {
                juce::WavAudioFormat w;
                std::unique_ptr<juce::AudioFormatReader> l (w.createReaderFor (f.file.createInputStream().release(), true));
                if (l == nullptr || std::abs (l->lengthInSamples - bien) > 1 || l->sampleRate != j.format.rate)
                    mal.add (juce::String (j.format.rate) + ": " + juce::String (l != nullptr ? l->lengthInSamples : -1) + " en vez de " + juce::String (bien));
            }
            if (! q.ok || q.files.size() != 3) mal.add ("no exporta " + q.error);
        }
        ver (mal.isEmpty(), "exacto: la duracion pedida, a la muestra", mal.joinIntoString ("; "));
    }

    // --- TC, cuadros y video a todas las velocidades, hasta 24 h
    {
        juce::StringArray mal;
        int miradas = 0;
        juce::Random r (13);
        for (auto& rate : tc::rates())
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile (juce::String ("tc") + rate.id + ".txstudio"));
            auto& e = *edit;
            const auto inicio = tc::fromFields (10, 0, 0, 0, rate);
            SessionTc::setup (e, rate, inicio);
            Video::Info i;
            i.width = 320; i.height = 180;
            i.fpsNum = rate.num; i.fpsDen = rate.den;
            i.frames = rate.nominal * 3600;
            const auto primero = inicio + 12345;
            auto v = Video::add (e, dir.getChildFile ("v.mov"), i, SessionTc::timelineOf (e, primero));
            for (int k = 0; k < 4000; ++k, ++miradas)
            {
                const auto f = inicio + r.nextInt ((int) juce::jmin ((juce::int64) 0x7ffffff0, tc::framesPerDay (rate) - inicio));
                const double t = SessionTc::timelineOf (e, f);
                juce::String error;
                if (SessionTc::frameAt (e, t) != f) mal.add (juce::String (rate.id) + ": cuadro " + juce::String (f));
                if (SessionTc::frameAt (e, t + 0.999 * (double) rate.den / (double) rate.num) != f) mal.add (juce::String (rate.id) + ": final del cuadro " + juce::String (f));
                const auto vuelta = SessionTc::parse (e, SessionTc::format (e, t), error);
                if (! vuelta || std::abs (*vuelta - t) > 1.0e-7) mal.add (juce::String (rate.id) + ": texto " + SessionTc::format (e, t) + " " + error);
                // La muestra en que cae un clip puesto en ese cuadro sigue siendo de ese cuadro
                const double muestra = std::ceil (t * 48000.0 - 1.0e-6) / 48000.0;
                if (SessionTc::frameAt (e, muestra) != f) mal.add (juce::String (rate.id) + ": muestra del cuadro " + juce::String (f));
                const auto g = r.nextInt ((int) i.frames);
                if (v.frameAt (SessionTc::timelineOf (e, primero + g)) != g) mal.add (juce::String (rate.id) + ": video, cuadro " + juce::String (g) + " sale " + juce::String (v.frameAt (SessionTc::timelineOf (e, primero + g))));
                if (mal.size() > 6) break;
            }
            // Recortado y dividido, el cuadro no cambia
            for (int k = 0; k < 60; ++k)
            {
                const auto g = 1 + r.nextInt ((int) i.frames - 2);
                const double t = SessionTc::timelineOf (e, primero + g);
                if (auto c = Video::clipAt (e, t); c.isValid() && c.start() < t - 0.1 && c.end() > t + 0.1) Video::split (e, c, t);
                const auto h = r.nextInt ((int) i.frames);
                const double u = SessionTc::timelineOf (e, primero + h);
                if (auto c = Video::clipAt (e, u); c.frameAt (u) != h) mal.add (juce::String (rate.id) + ": dividido, cuadro " + juce::String (h) + " sale " + juce::String (c.frameAt (u)));
            }
        }
        ver (mal.isEmpty(), "exacto: TC, texto, muestra y video, cuadro a cuadro", juce::String (miradas) + " miradas en " + juce::String ((int) tc::rates().size()) + " velocidades. " + mal.joinIntoString ("; ").substring (0, 600));
    }

    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    dir.deleteRecursively();
    return fallos;
}
