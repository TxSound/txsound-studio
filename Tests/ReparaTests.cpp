// Pruebas de De-click y De-mouth click (0.31): que encuentra, que rehace y que no toca.
#include "Tarjeta.h"
#include "VozSintetica.h"
#include "engine/ClipGain.h"
#include "engine/ClipRepair.h"
#include "engine/SessionTimecode.h"
#include "engine/Takes.h"
#include "engine/TrackHelpers.h"
#include "engine/UserPresets.h"

using namespace txs;
using ClipRepair::Kind;

namespace
{
juce::AudioBuffer<float> leer (te::Engine& e, const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (te::AudioFileUtils::createReaderFor (e, f));
    juce::AudioBuffer<float> b (r != nullptr ? (int) r->numChannels : 1, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r != nullptr) r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples());
    return b;
}

juce::File escribir (const juce::File& f, const juce::AudioBuffer<float>& b, double sr, int bits = 24, juce::int64 tc = -1)
{
    juce::WavAudioFormat wav;
    juce::StringPairArray meta;
    if (tc >= 0) meta = juce::WavAudioFormat::createBWAVMetadata ("x", "x", {}, juce::Time(), tc, {});
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), sr, (unsigned int) b.getNumChannels(), bits, meta, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

double energia (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int c, int desde, int hasta)
{
    double s = 0.0;
    for (int i = desde; i < hasta; ++i) s += std::pow ((double) a.getSample (c, i) - b.getSample (c, i), 2.0);
    return 10.0 * std::log10 (s / juce::jmax (1, hasta - desde) + 1.0e-14);
}

bool cubre (const std::vector<ClipRepair::Mark>& v, double t)
{
    for (auto& m : v) if (t >= m.start - 0.0005 && t <= m.end + 0.0005) return true;
    return false;
}
}

void pruebasRepara()
{
    te::Engine engine ("TxSound Studio Pruebas Repara", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-repara") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const auto khz = juce::String (sr / 1000.0, 1) + " kHz";
        const auto limpio = leer (engine, escribirVoz (dir.getChildFile ("limpio.wav"), sr));
        juce::Random azar (5);

        // --- Clics: de una muestra a 0,6 ms, dentro de palabras y en pausas
        auto b = limpio;
        const std::vector<double> donde { 0.40, 0.80, 1.31, 2.50, 3.60, 4.65, 5.20, 6.30, 6.85, 7.50 };
        for (size_t k = 0; k < donde.size(); ++k)
            for (int i = 0, n = k % 2 == 0 ? 1 : (int) (0.0006 * sr); i < n; ++i)
                b.addSample (0, (int) (donde[k] * sr) + i, (i % 2 == 0 ? 0.12f : -0.09f) * std::exp (-3.0f * (float) i / (float) n));
        const auto sucio = escribir (dir.getChildFile ("sucio.wav"), b, sr, 24, 12345);
        juce::MemoryBlock huella, ahora;
        sucio.loadFileAsData (huella);
        const auto antes = leer (engine, sucio);

        const auto s = ClickRepair::Settings::defaults (Kind::click);
        auto m = ClipRepair::scan (engine, sucio, 0.0, 8.0, s);
        int hallados = 0;
        for (double t : donde) hallados += m && cubre (*m, t) ? 1 : 0;
        ver (hallados == (int) donde.size(), ("de-click: encuentra todos a " + khz).toRawUTF8(), juce::String (hallados));
        ver (m && m->size() <= donde.size() + 2, ("de-click: y casi nada mas a " + khz).toRawUTF8(), m ? juce::String (m->size()) : juce::String());

        juce::File hecho, quitado;
        auto r1 = ClipRepair::write (engine, sucio, dir, *m, Kind::click, false, hecho);
        auto r2 = ClipRepair::write (engine, sucio, dir, *m, Kind::click, true, quitado);
        ver (r1.wasOk() && r2.wasOk() && sucio.loadFileAsData (ahora) && ahora == huella, ("de-click: escribe otro archivo y el original no cambia, a " + khz).toRawUTF8(), r1.getErrorMessage());
        const auto despues = leer (engine, hecho), solo = leer (engine, quitado);
        ver (despues.getNumSamples() == antes.getNumSamples() && SessionTc::fileOriginSeconds (hecho) && std::abs (*SessionTc::fileOriginSeconds (hecho) - 12345.0 / sr) < 1.0e-6,
             ("de-click: mismo largo y mismo TC de origen, a " + khz).toRawUTF8());

        int fuera = 0;
        float suma = 0.0f, enPausa = -200.0f, enPalabra = -200.0f;
        std::vector<bool> marcado ((size_t) antes.getNumSamples(), false);
        for (auto& x : *m) for (int i = (int) (x.start * sr) - 1; i <= (int) (x.end * sr) + 1; ++i) if (juce::isPositiveAndBelow (i, (int) marcado.size())) marcado[(size_t) i] = true;
        for (int i = 0; i < antes.getNumSamples(); ++i)
        {
            fuera += ! marcado[(size_t) i] && antes.getSample (0, i) != despues.getSample (0, i) ? 1 : 0;
            suma = juce::jmax (suma, std::abs (antes.getSample (0, i) - despues.getSample (0, i) - solo.getSample (0, i)));
        }
        juce::AudioBuffer<float> cero (1, limpio.getNumSamples());
        cero.clear();
        for (double t : donde)
        {
            const int a = (int) ((t - 0.001) * sr), z = (int) ((t + 0.002) * sr);
            const double queda = energia (despues, limpio, 0, a, z), voz = energia (limpio, cero, 0, a - (int) (0.02 * sr), z + (int) (0.02 * sr));
            if (voz > -60.0) enPalabra = juce::jmax (enPalabra, (float) (queda - voz));                          // contra la voz que lo tapa
            else             enPausa = juce::jmax (enPausa, (float) (queda - energia (antes, limpio, 0, a, z)));    // contra lo que habia
        }
        ver (fuera == 0, ("de-click: fuera de los clics no cambia ni una muestra, a " + khz).toRawUTF8(), juce::String (fuera));
        ver (suma < 2.0e-6f, ("de-click: reparado + quitado = original, a " + khz).toRawUTF8(), juce::String (suma, 8));
        ver (enPausa < -40.0f, ("de-click: en las pausas baja mas de 40 dB, a " + khz).toRawUTF8(), juce::String (enPausa, 1));
        ver (enPalabra < -10.0f, ("de-click: en las palabras, lo que queda esta muy por debajo de la voz, a " + khz).toRawUTF8(), juce::String (enPalabra, 1));

        // --- Ruidos de boca: rafagas agudas de 3 ms en las pausas
        b = limpio;
        const std::vector<double> boca { 0.30, 1.55, 2.60, 5.30, 7.40 };
        for (double t : boca)
            for (int i = 0, n = (int) (0.003 * sr); i < n; ++i)
                b.addSample (0, (int) (t * sr) + i, 0.03f * std::sin (juce::MathConstants<float>::pi * (float) i / (float) n) * (std::sin (juce::MathConstants<float>::twoPi * 4500.0f * (float) i / (float) sr) + 0.4f * (azar.nextFloat() - 0.5f)));
        const auto conBoca = escribir (dir.getChildFile ("boca.wav"), b, sr);
        const auto antesB = leer (engine, conBoca);
        m = ClipRepair::scan (engine, conBoca, 0.0, 8.0, ClickRepair::Settings::defaults (Kind::mouth));
        hallados = 0;
        for (double t : boca) hallados += m && cubre (*m, t + 0.0015) ? 1 : 0;
        ver (hallados == (int) boca.size(), ("de-mouth click: encuentra los ruidos de boca a " + khz).toRawUTF8(), juce::String (hallados));
        ver (m && m->size() <= boca.size() + 1, ("de-mouth click: y no marca palabras, eses ni respiraciones, a " + khz).toRawUTF8(), m ? juce::String (m->size()) : juce::String());
        ClipRepair::write (engine, conBoca, dir, *m, Kind::mouth, false, hecho);
        const auto despuesB = leer (engine, hecho);
        float peor = -200.0f;
        for (double t : boca) peor = juce::jmax (peor, (float) (energia (despuesB, limpio, 0, (int) (t * sr), (int) ((t + 0.003) * sr)) - energia (antesB, limpio, 0, (int) (t * sr), (int) ((t + 0.003) * sr))));
        ver (peor < -10.0f, ("de-mouth click: cada uno baja al menos 10 dB, a " + khz).toRawUTF8(), juce::String (peor, 1));
    }

    // --- Automatico (0.46): elige la sensibilidad en cada grabacion
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const auto khz = juce::String (sr / 1000.0, 1) + " kHz";
        const auto limpio = leer (engine, escribirVoz (dir.getChildFile ("auto-limpio.wav"), sr));
        const auto fLimpio = escribir (dir.getChildFile ("auto-limpio2.wav"), limpio, sr);
        const std::vector<double> donde { 0.40, 0.80, 1.31, 2.50, 3.60, 4.65, 5.20, 6.30, 6.85, 7.50 }, boca { 0.30, 1.55, 2.60, 5.30, 7.40 };
        const std::vector<std::pair<double, double>> todo { { 0.0, 8.0 } };

        for (auto kind : { Kind::click, Kind::mouth })
        {
            const auto que = ClipRepair::nameOf (kind) + juce::String::fromUTF8 (" automatico, ") + khz + ": ";
            auto s = ClickRepair::Settings::defaults (kind);
            auto con = [&] (const juce::File& f, float fuerza)
            {
                auto v = ClipRepair::suggest (engine, f, todo, kind, fuerza);
                s.sensitivity = v.value_or (-1.0f);
                return ClipRepair::scan (engine, f, 0.0, 8.0, s).value_or (std::vector<ClipRepair::Mark>());
            };
            const auto nada = con (fLimpio, 0.0f);
            ver (nada.size() <= 2, (que + "en una voz limpia, casi nada").toRawUTF8(), juce::String (nada.size()) + " al " + juce::String (s.sensitivity, 0));
            juce::Random azar (9);

            for (float nivel : { 0.12f, 0.03f })
            {
                auto b = limpio;
                const auto& sitios = kind == Kind::click ? donde : boca;
                for (size_t k = 0; k < sitios.size(); ++k)
                {
                    if (kind == Kind::click)
                        for (int i = 0, n = k % 2 == 0 ? 1 : (int) (0.0006 * sr); i < n; ++i)
                            b.addSample (0, (int) (sitios[k] * sr) + i, nivel * (i % 2 == 0 ? 1.0f : -0.75f) * std::exp (-3.0f * (float) i / (float) n));
                    else
                        for (int i = 0, n = (int) (0.003 * sr); i < n; ++i)
                            b.addSample (0, (int) (sitios[k] * sr) + i, 0.25f * nivel * std::sin (juce::MathConstants<float>::pi * (float) i / (float) n) * (std::sin (juce::MathConstants<float>::twoPi * 4500.0f * (float) i / (float) sr) + 0.4f * (azar.nextFloat() - 0.5f)));
                }
                const auto f = escribir (dir.getChildFile ("auto.wav"), b, sr);
                int hallados = 0;
                const auto m = con (f, 0.0f);
                const float normal = s.sensitivity;
                for (double t : sitios) hallados += cubre (m, t + (kind == Kind::click ? 0.0 : 0.0015)) ? 1 : 0;
                const int hay = (int) sitios.size(), hacen = nivel > 0.1f ? hay : hay * 7 / 10;
                ver (hallados >= hacen && (int) m.size() <= hallados + 2, (que + "a nivel " + juce::String (nivel, 2) + ", los encuentra sin marcar la voz").toRawUTF8(),
                     juce::String (hallados) + " de " + juce::String (hay) + ", " + juce::String (m.size()) + " marcas, al " + juce::String (normal, 0));
                const auto poco = con (f, -1.0f).size();
                const float suave = s.sensitivity;
                const auto mucho = con (f, 1.0f).size();
                ver (suave < normal && normal < s.sensitivity && poco <= m.size() && mucho >= m.size(), (que + "suave quita menos y a fondo, mas").toRawUTF8(), juce::String (poco) + " " + juce::String (m.size()) + " " + juce::String (mucho));
            }
        }
    }

    // --- Preajustes
    {
        auto& p = engine.getPropertyStorage().getPropertiesFile();
        for (auto kind : { Kind::click, Kind::mouth })
        {
            const auto fabrica = ClipRepair::presets (kind);
            ver (fabrica.size() >= 6 && fabrica[0].settings.automatic && ClipRepair::load (p, kind).automatic, "preajustes: de fabrica, y el primero automatico");
            for (auto& x : fabrica)
            {
                const auto y = ClipRepair::fromVar (juce::JSON::parse (juce::JSON::toString (ClipRepair::toVar (x.settings))), kind);
                ver (y.kind == kind && y.automatic == x.settings.automatic && std::abs (y.sensitivity - x.settings.sensitivity) < 0.01f && std::abs (y.maxMs - x.settings.maxMs) < 0.01f && y.strength == x.settings.strength && x.note.isNotEmpty(), "preajustes: se guardan y se leen igual", x.name);
            }
        }
        for (auto* n : { "Uno", "uno", "Dos" }) UserPresets::remove (p, "x", n);      // los de la vez anterior
        ver (! UserPresets::save (p, "x", "  ", 1) && UserPresets::save (p, "x", "Uno", 1) && UserPresets::save (p, "x", "Dos", 2) && UserPresets::save (p, "x", "uno", 3), "preajustes propios: con nombre");
        auto v = UserPresets::load (p, "x");
        ver (v.size() == 2 && (int) v[0].values == 3 && UserPresets::load (p, "y").empty(), "preajustes propios: el mismo nombre sustituye, y cada familia va aparte");
        UserPresets::remove (p, "x", "uno");
        ver (UserPresets::load (p, "x").size() == 1, "preajustes propios: se borran");
    }

    // --- Un tramo largo (se lee a trozos) da lo mismo que seguido, y se puede parar
    {
        const auto una = leer (engine, escribirVoz (dir.getChildFile ("una.wav"), 48000.0));
        juce::AudioBuffer<float> larga (2, una.getNumSamples() * 8);
        for (int k = 0; k < 8; ++k) for (int c = 0; c < 2; ++c) larga.copyFrom (c, k * una.getNumSamples(), una, 0, 0, una.getNumSamples());
        larga.addSample (0, 48000 * 20, 0.2f);          // justo en la costura de los trozos, solo en L
        larga.addSample (1, 48000 * 45 + 24000, 0.2f);  // solo en R
        const auto f = escribir (dir.getChildFile ("larga.wav"), larga, 48000.0);
        auto m = ClipRepair::scan (engine, f, 0.0, 64.0, ClickRepair::Settings::defaults (Kind::click));
        int l = 0, r = 0;
        if (m) for (auto& x : *m) { if (cubre ({ x }, 20.0)) { ++l; ver (x.channel == 0, "estereo: el clic de L es solo de L"); } if (cubre ({ x }, 45.5)) { ++r; ver (x.channel == 1, "estereo: el de R, solo de R"); } }
        ver (l == 1 && r == 1, "en trozos: uno en la costura sale una vez", juce::String (l) + " " + juce::String (r));
        juce::File hecho;
        ClipRepair::write (engine, f, dir, *m, Kind::click, false, hecho);
        const auto x = leer (engine, hecho);
        ver (x.getNumChannels() == 2 && x.getSample (1, 48000 * 20) == leer (engine, f).getSample (1, 48000 * 20), "estereo: el otro canal no se toca");
        ver (! ClipRepair::scan (engine, f, 0.0, 64.0, ClickRepair::Settings::defaults (Kind::click), [] { return true; }), "se puede parar");
        juce::File nada;
        ver (ClipRepair::write (engine, f, dir, *m, Kind::click, false, nada, [] { return true; }).failed() && ! nada.existsAsFile(), "y no deja un archivo a medias");
    }

    // --- En un clip: tomas, mono en estereo, dos veces y vuelta al original
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("sesion.txstudio"));
        edit->editFileRetriever = [f = dir.getChildFile ("sesion.txstudio")] { return f; };
        dir.getChildFile ("sesion.txstudio").replaceWithText ("x");
        edit->ensureNumberOfAudioTracks (2);
        auto t0 = te::getAudioTracks (*edit)[0], t1 = te::getAudioTracks (*edit)[1];
        TrackHelpers::setStereo (*t0, false);
        TrackHelpers::setStereo (*t1, true);
        auto& um = edit->getUndoManager();
        const auto una = leer (engine, dir.getChildFile ("una.wav"));
        juce::AudioBuffer<float> dos (2, una.getNumSamples());
        dos.copyFrom (0, 0, una, 0, 0, una.getNumSamples());
        dos.copyFrom (1, 0, una, 0, 0, una.getNumSamples());
        dos.applyGain (1, 0, dos.getNumSamples(), 0.5f);
        dos.addSample (0, 48000 * 2 + 24000, 0.2f);
        const auto estereo = escribir (dir.getChildFile ("estereo.wav"), dos, 48000.0);
        auto clip = t1->insertWaveClip ("e", estereo, { { te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, {} }, false);
        um.beginNewTransaction();
        ver (ClipFormat::move ({ { clip.get(), t0 } }).wasOk() && ClipFormat::isFolded (*clip) && ClipFormat::ownFile (*clip) == estereo, "en pista mono: se repara el estereo, no su suma");
        const auto suma = clip->getOriginalFile();
        auto m = ClipRepair::scan (engine, estereo, 0.0, 8.0, ClickRepair::Settings::defaults (Kind::click));
        juce::File hecho;
        ClipRepair::write (engine, estereo, ClipFormat::audioFolderOf (*edit), *m, Kind::click, false, hecho);

        // Escucha: sin deshacer, y vuelve exacto
        const auto estado = clip->state.createXml()->toString();
        ClipFormat::Swaps cambios;
        juce::Array<juce::File> hechos;
        ver (ClipFormat::replaceFile (*clip, estereo, hecho, nullptr, &cambios, &hechos).wasOk() && clip->getOriginalFile() != suma && ClipFormat::ownFile (*clip) == hecho && hechos.size() == 1, "escucha: suena la suma del reparado");
        ClipFormat::swapBack (*edit, cambios);
        ver (clip->state.createXml()->toString() == estado && clip->getOriginalFile() == suma, "escucha: al volver queda exactamente igual");

        um.beginNewTransaction ("De-click");
        ver (ClipRepair::apply (*clip, estereo, hecho).wasOk() && ClipRepair::originalOf (*clip) == estereo, "aplicar: recuerda el original");
        const auto reparada = leer (engine, clip->getOriginalFile());
        ver (reparada.getNumChannels() == 1 && std::abs (reparada.getSample (0, 48000 * 2 + 24000)) < 0.01f, "aplicar: la suma sale del reparado", juce::String (reparada.getSample (0, 48000 * 2 + 24000), 4));
        um.beginNewTransaction();
        ver (ClipFormat::move ({ { clip.get(), t1 } }).wasOk() && clip->getOriginalFile() == hecho, "a la pista estereo: sigue reparado, en estereo", clip->getOriginalFile().getFileName());

        juce::File otra;
        ClipRepair::write (engine, hecho, ClipFormat::audioFolderOf (*edit), { { 3.0, 3.004 } }, Kind::mouth, false, otra);
        um.beginNewTransaction();
        ver (ClipRepair::apply (*clip, hecho, otra).wasOk() && ClipRepair::originalOf (*clip) == estereo, "dos reparaciones: el original es el primero");
        um.beginNewTransaction();
        ver (ClipRepair::revert (*clip).wasOk() && clip->getOriginalFile() == estereo && ClipRepair::originalOf (*clip) == juce::File(), "volver al audio sin reparar");
        um.undo();
        ver (clip->getOriginalFile() == otra, "y se puede deshacer");

        // Con tomas: cambia solo la que suena
        const auto a = escribir (dir.getChildFile ("t1.wav"), una, 48000.0), b = escribir (dir.getChildFile ("t2.wav"), una, 48000.0);
        auto c2 = t1->insertWaveClip ("tomas", a, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (18.0) }, {} }, false);
        Takes::set (*c2, { a, b }, 8.0);
        Takes::select (*c2, 1);
        juce::File rb;
        ClipRepair::write (engine, b, ClipFormat::audioFolderOf (*edit), { { 3.0, 3.001 } }, Kind::click, false, rb);
        um.beginNewTransaction();
        ver (ClipRepair::apply (*c2, b, rb).wasOk() && Takes::current (*c2) == 1 && Takes::list (*c2)[0].file == a && Takes::list (*c2)[1].file == rb, "con tomas: cambia solo la elegida");
        Takes::select (*c2, 0);
        ver (ClipRepair::originalOf (*c2) == juce::File(), "con tomas: la otra no consta como reparada");
        Takes::select (*c2, 1);
        ver (ClipRepair::originalOf (*c2) == b, "con tomas: y al volver a ella, si");
        clip = nullptr;
        c2 = nullptr;
    }

    dir.deleteRecursively();
}
