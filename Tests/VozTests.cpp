// Pruebas de «Nivelar voz» (0.30): respiraciones, linea de ganancia y sonoridad final.
#include "Tarjeta.h"
#include "VozSintetica.h"
#include "engine/VoiceLevel.h"
#include "engine/ClipLevel.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
float lufs (const juce::File& f, double a, double b, float gainDb, const std::vector<ClipGain::Range>& r)
{
    auto m = ClipLevel::measure ({ f, a, b, gainDb, r });
    return m ? m->lufs : -100.0f;
}

const VoiceLevel::Breath* en (const VoiceLevel::Audio& a, double t)
{
    for (auto& b : a.breaths) if (t >= b.start && t < b.end) return &b;
    return nullptr;
}
}

/** Un archivo de verdad: lo que encuentra y como queda. */
static void mirar (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { std::printf ("no se puede leer\n"); return; }
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    auto a = VoiceLevel::analyse (f, 0.0, (double) r->lengthInSamples / r->sampleRate);
    if (! a) return;
    std::printf ("%.1f s analizados en %.0f ms\n", a->end, juce::Time::getMillisecondCounterHiRes() - t0);
    for (auto& w : a->words)   std::printf ("palabra     %7.3f %7.3f\n", w.start, w.end);
    for (auto& b : a->breaths) std::printf ("respiracion %7.3f %7.3f\n", b.start, b.end);
    auto x = VoiceLevel::compute ({ { *a } }, {});
    if (! x) return;
    std::printf ("de %.2f a %.2f LUFS, pico %.2f, ganancia %.2f\n", x->before, x->after, x->peak, x->clips[0].clipGain);
    for (auto& g : x->clips[0].line) std::printf ("tramo %7.3f %7.3f  %+.1f\n", g.start, g.end, g.db);
    std::printf ("medido aparte: %.2f LUFS\n", lufs (f, 0.0, a->end, x->clips[0].clipGain, x->clips[0].line));
}

void pruebasVoz (const juce::String& archivo)
{
    if (archivo.isNotEmpty())
        return mirar (juce::File (archivo));

    te::Engine engine ("TxSound Studio Pruebas Voz", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-voz") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    // --- Puntos de la linea
    {
        using namespace ClipGain;
        const std::vector<Range> v { { 1.0, 2.0, -6.0f, 0.1 }, { 2.0, 3.0, 3.0f } };
        auto p = toPoints (v);
        ver (p.size() == 6 && std::abs (p[1].time - 1.05) < 1e-9 && std::abs (p[2].time - 1.95) < 1e-9 && std::abs (p[5].time - 3.005) < 1e-9, "puntos: cada paso dura lo que pide el tramo de rampa mas larga");
        auto m = movePoint (v, 2, 1.75, -9.0f);
        ver (m.size() == 2 && std::abs (m[0].end - 1.8) < 1e-9 && m[1].start == m[0].end && m[0].db == -9.0f && m[1].db == 3.0f, "puntos: mover uno cambia el nivel de su tramo y el paso al siguiente");
        m = movePoint (v, 0, 0.45, 5.0f);
        ver (m.size() == 2 && std::abs (m[0].start - 0.5) < 1e-9 && m[0].db == -6.0f, "puntos: los de fuera de la linea se quedan a 0 dB");
        m = movePoint (v, 2, 99.0, 0.0f);
        ver (m.size() == 1 && m[0].start < 3.0 && m[0].start > 2.99, "puntos: no saltan por encima del tramo siguiente, y a 0 dB el tramo desaparece");
        ver (rangeOfPoint (v, 0) == -1 && rangeOfPoint (v, 1) == 0 && rangeOfPoint (v, 2) == 0 && rangeOfPoint (v, 3) == 1 && rangeOfPoint (v, 5) == -1, "puntos: de que tramo es cada uno");
        ver (movePoint (v, 42, 0, 0).size() == 2, "puntos: uno que no existe no cambia nada");
    }

    // --- Voz: una frase fuerte, otra floja con una palabra perdida, dos respiraciones y una «s» final larga
    for (double sr : { 48000.0, 44100.0 })
    {
        auto f = escribirVoz (dir.getChildFile ("voz" + juce::String ((int) sr) + ".wav"), sr);
        juce::MemoryBlock huella, ahora;
        f.loadFileAsData (huella);
        auto a = VoiceLevel::analyse (f, 0.0, 8.0);
        ver (a.has_value() && a->words.size() >= 8, "voz: palabras", a ? juce::String ((int) a->words.size()) : "");
        if (! a) continue;
        juce::String donde;
        for (auto& b : a->breaths) donde << juce::String (b.start, 2) << "-" << juce::String (b.end, 2) << " ";
        ver (a->breaths.size() == 2 && en (*a, 3.1) != nullptr && en (*a, 5.8) != nullptr, "voz: encuentra las dos respiraciones, y la «s» larga no lo es", donde);
        ver (Speech::find (a->words, 3.1) == nullptr && Speech::find (a->words, 5.8) == nullptr, "voz: una respiracion no cuenta como palabra");

        VoiceLevel::Settings s;
        s.uniformity = 100.0f;
        s.maxUp = 18.0f;
        s.maxDown = 18.0f;
        s.threshold = -40.0f;
        s.protectPeaks = false;
        VoiceLevel::Item item { *a };
        auto r = VoiceLevel::compute ({ item }, s);
        ver (r.has_value(), "voz: se calcula");
        if (! r) continue;
        auto& linea = r->clips[0].line;
        const float g = r->clips[0].clipGain;
        const float fuerte = lufs (f, 0.62, 1.98, g, linea), floja = lufs (f, 3.42, 4.88, g, linea);
        ver (std::abs (fuerte - floja) < 1.0f, "voz: con uniformidad 100, las dos frases quedan igual", juce::String (fuerte, 2) + " y " + juce::String (floja, 2));
        const float todo = lufs (f, 0.0, 8.0, g, linea);
        ver (std::abs (todo + 23.0f) < 0.15f && std::abs (r->after - todo) < 0.15f, "voz: el conjunto llega a -23 LUFS, medido aparte", juce::String (todo, 2) + ", calculado " + juce::String (r->after, 2));
        ver (ClipGain::at (linea, 3.1) <= -7.9f && ClipGain::at (linea, 5.8) <= -7.9f, "voz: las respiraciones bajan 8 dB", juce::String (ClipGain::at (linea, 3.1), 1));
        ver (ClipGain::at (linea, 2.6) <= 0.0f && ClipGain::at (linea, 0.2) <= 0.0f && ClipGain::at (linea, 7.6) <= 0.0f, "voz: los silencios no se suben");

        s.breaths = VoiceLevel::Breaths::mute;
        r = VoiceLevel::compute ({ item }, s);
        ver (ClipGain::at (r->clips[0].line, 3.1) == ClipGain::minDb, "voz: silenciar la respiracion es otro tramo de la linea");
        s.breaths = VoiceLevel::Breaths::keep;
        r = VoiceLevel::compute ({ item }, s);
        ver (ClipGain::at (r->clips[0].line, 3.1) <= 0.0f && ClipGain::at (r->clips[0].line, 3.1) > -6.0f, "voz: dejarla no la sube", juce::String (ClipGain::at (r->clips[0].line, 3.1), 1));
        s.breaths = VoiceLevel::Breaths::mute;
        auto sin = item;
        sin.audio.breaths[0].on = false;
        r = VoiceLevel::compute ({ sin }, s);
        ver (ClipGain::at (r->clips[0].line, 3.1) > -20.0f && ClipGain::at (r->clips[0].line, 5.8) == ClipGain::minDb && r->breaths == 1, "voz: la desmarcada no se calla");
        auto mano = item;
        mano.audio.breaths = { { 6.62, 6.90, true } };
        r = VoiceLevel::compute ({ mano }, s);
        ver (ClipGain::at (r->clips[0].line, 6.75) == ClipGain::minDb && ClipGain::at (r->clips[0].line, 7.0) > -20.0f, "voz: la marcada a mano manda, tambien sobre una palabra");

        // Automatico (0.46)
        {
            VoiceLevel::Settings base;
            base.automatic = true;
            base.target = -18.0f;
            const auto mala = VoiceLevel::suggest ({ item }, base);
            auto x = VoiceLevel::compute ({ item }, mala);
            auto plana = item;
            plana.line = x->clips[0].line;
            ver (mala.automatic && mala.target == -18.0f && mala.uniformity >= 55.0f && mala.uniformity <= 90.0f && mala.maxUp >= 4.0f && mala.maxUp <= 12.0f, "voz automatica: una voz desigual pide igualar bastante",
                 juce::String (mala.uniformity) + " +" + juce::String (mala.maxUp) + " -" + juce::String (mala.maxDown) + " " + juce::String (mala.threshold) + " " + juce::String (mala.rampMs));

            // La misma, solo con las palabras de la primera frase: mucho mas pareja
            auto pareja = item;
            auto& w = pareja.audio.words;
            size_t n = 1;
            while (n < w.size() && w[n].start - w[n - 1].end < 0.35) ++n;
            w.resize (n);
            const auto poca = VoiceLevel::suggest ({ pareja }, base);
            ver (poca.uniformity < mala.uniformity, "voz automatica: una voz pareja, menos", juce::String (poca.uniformity));

            auto vacia = item;
            vacia.audio.words.clear();
            ver (VoiceLevel::suggest ({ vacia }, base).uniformity == base.uniformity, "voz automatica: sin voz, se queda como estaba");
            for (auto& p : VoiceLevel::presets())
            {
                const auto y = VoiceLevel::fromVar (juce::JSON::fromString (juce::JSON::toString (VoiceLevel::toVar (p.settings))));
                ver (VoiceLevel::sameTreatment (y, p.settings) && y.target == p.settings.target && p.note.isNotEmpty(), "voz: los preajustes se guardan y se leen igual", p.name);
            }
        }

        // Limites y umbral
        s = {};
        s.uniformity = 100.0f;
        s.maxUp = 3.0f;
        s.maxDown = 2.0f;
        r = VoiceLevel::compute ({ item }, s);
        bool dentro = true;
        for (auto& x : r->clips[0].line) if (en (*a, (x.start + x.end) * 0.5) == nullptr) dentro = dentro && x.db <= 3.01f && x.db >= -2.01f;
        ver (dentro, "voz: respeta la subida y la bajada maximas");
        s.maxUp = 12.0f;
        s.threshold = -14.0f;
        r = VoiceLevel::compute ({ item }, s);
        ver (ClipGain::at (r->clips[0].line, 4.1) <= 0.0f && ClipGain::at (r->clips[0].line, 3.6) > 1.0f, "voz: por debajo del umbral no se sube", juce::String (ClipGain::at (r->clips[0].line, 4.1), 1) + " y " + juce::String (ClipGain::at (r->clips[0].line, 3.6), 1));
        s = {};
        s.uniformity = 0.0f;
        s.breaths = VoiceLevel::Breaths::keep;
        r = VoiceLevel::compute ({ item }, s);
        ver (r->clips[0].line.empty(), "voz: con uniformidad 0 solo se normaliza");

        // Pico
        s = {};
        s.target = -9.0f;
        r = VoiceLevel::compute ({ item }, s);
        auto medida = ClipLevel::measure ({ f, 0.0, 8.0, r->clips[0].clipGain, r->clips[0].line });
        ver (r->limited && medida && medida->peakDb < -0.8f && medida->peakDb > -1.6f, "voz: no pasa de -1 dBFS, y lo dice", medida ? juce::String (medida->peakDb, 2) : "");

        // Solo un trozo, con una linea ya hecha: fuera de el no cambia nada
        s = {};
        VoiceLevel::Item trozo { *VoiceLevel::analyse (f, 3.35, 5.2), 2.0f, { { 0.5, 1.2, -4.0f }, { 3.0, 4.0, 6.0f } }, false };
        r = VoiceLevel::compute ({ trozo }, s);
        auto& l2 = r->clips[0].line;
        ver (r->clips[0].clipGain == 2.0f && ClipGain::at (l2, 0.8) == -4.0f && ClipGain::at (l2, 3.2) == 6.0f, "voz: con un tramo seleccionado, lo de fuera sigue igual");
        const float parte = lufs (f, 3.35, 5.2, 2.0f, l2);
        ver (std::abs (parte + 23.0f) < 0.3f, "voz: y el tramo llega a su objetivo", juce::String (parte, 2));
        ver (f.loadFileAsData (ahora) && ahora == huella, "voz: el archivo de audio no se toca");

        // Un mono, como el archivo o como suena en la mezcla: 3 dB de diferencia, y Nivelar voz y el nivel del clip van a una
        s = {};
        r = VoiceLevel::compute ({ item }, s);
        const float archivoDb = r->clips[0].clipGain;
        Normalize::monoAsInMix = true;
        r = VoiceLevel::compute ({ item }, s);
        const float mezclaDb = r->clips[0].clipGain, aparte = lufs (f, 0.0, 8.0, mezclaDb, r->clips[0].line);
        Normalize::monoAsInMix = false;
        ver (std::abs (archivoDb - mezclaDb - 3.01f) < 0.05f && std::abs (aparte + 23.0f) < 0.3f, "voz: medir como en la mezcla deja un mono 3 dB mas bajo", juce::String (archivoDb - mezclaDb, 2) + ", " + juce::String (aparte, 2));
    }

    // --- Con el motor: suena como se ha medido, se guarda y se deshace
    {
        auto f = dir.getChildFile ("voz48000.wav");
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Voz.txstudio"));
        auto& e = *edit;
        auto t = TrackHelpers::addAudioTrack (e, true, "Voz");
        auto c = t->insertWaveClip ("voz", f, { { seg (0), seg (8) }, {} }, false);
        auto a = VoiceLevel::analyse (f, 0.0, 8.0);
        auto r = VoiceLevel::compute ({ { *a } }, {});
        auto nivelDb = [&] (juce::AudioBuffer<float>& b, double x, double y) { return juce::Decibels::gainToDecibels (nivel (b, x, y)); };
        auto antes = mezcla (e, dir.getChildFile ("render-antes.wav"), 0.0, 8.0);
        e.getUndoManager().beginNewTransaction ("Nivelar");
        ClipGain::setRanges (*c, r->clips[0].line);
        c->setGainDB (r->clips[0].clipGain);
        auto guardada = ClipGain::ranges (*c);
        ver (guardada.size() == r->clips[0].line.size() && std::abs (guardada[0].ramp - 0.04) < 1e-6, "voz: la linea se guarda con sus rampas", juce::String (guardada.size()) + " de " + juce::String (r->clips[0].line.size()) + ", " + (guardada.empty() ? juce::String() : juce::String (guardada[0].ramp, 4)));
        auto m = mezcla (e, dir.getChildFile ("render.wav"), 0.0, 8.0);
        // En el centro de una respiracion y de dos palabras, el render cambia justo lo que dice la linea
        double peor = 0.0;
        for (auto [x, y] : { std::pair (3.0, 3.2), { 1.2, 1.4 }, { 3.5, 3.7 } })
            peor = juce::jmax (peor, std::abs ((double) (nivelDb (m, x, y) - nivelDb (antes, x, y)) - ClipGain::at (guardada, (x + y) * 0.5) - c->getGainDB()));
        ver (peor < 0.2, "voz: el render cambia lo que dice la linea", juce::String (peor, 2));
        e.getUndoManager().undo();
        ver (! ClipGain::hasAny (*c) && c->getGainDB() == 0.0f, "voz: un solo deshacer");
    }

    // --- Musica o ruido: no inventa
    {
        auto f = escribir (dir.getChildFile ("nada.wav"), 3.0, [] (double) { return 0.0f; });
        auto a = VoiceLevel::analyse (f, 0.0, 3.0);
        ver (a && a->words.empty() && ! VoiceLevel::compute ({ { *a } }, {}), "voz: en silencio no hay nada que nivelar");
        ver (! VoiceLevel::analyse (dir.getChildFile ("no-existe.wav"), 0.0, 1.0), "voz: un archivo que falta no se toca");
    }

    dir.deleteRecursively();
}
