// Pruebas de los clips mono en pistas estereo y estereo en pistas mono (0.20.0). Lo que suena se compara muestra a muestra.
#include "Tarjeta.h"
#include "engine/ClipFormat.h"
#include "engine/ClipGain.h"
#include "engine/SessionFormat.h"
#include "engine/SessionTimecode.h"
#include "engine/Takes.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
using Onda = std::function<float (double)>;

juce::File wavDe (const juce::File& f, double rate, double dur, std::vector<Onda> canales, juce::int64 tc = -1)
{
    juce::WavAudioFormat wav;
    juce::StringPairArray meta;
    if (tc >= 0) meta = juce::WavAudioFormat::createBWAVMetadata ("x", "x", {}, juce::Time(), tc, {});
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), rate, (unsigned int) canales.size(), 24, meta, 0));
    juce::AudioBuffer<float> b ((int) canales.size(), (int) (dur * rate));
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, canales[(size_t) c] (i / rate));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

Onda seno (double hz, float nivel = 0.4f)   { return [=] (double t) { return nivel * (float) std::sin (juce::MathConstants<double>::twoPi * hz * t); }; }

/** Los dos canales de la mezcla (o de una pista sola: calla las demas), a 48 kHz. */
juce::AudioBuffer<float> suena (te::Edit& e, const juce::File& destino, double a, double b, te::AudioTrack* sola = nullptr)
{
    for (auto t : te::getAudioTracks (e)) t->setMute (sola != nullptr && t != sola);
    destino.deleteFile();
    te::Renderer::Parameters p (e);
    p.destFile = destino;
    p.audioFormat = e.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = 48000.0;
    p.blockSizeForAudio = 512;
    p.time = zona (a, b);
    p.tracksToDo = te::toBitSet (te::getAllTracks (e));
    p.usePlugins = p.useMasterPlugins = true;
    p.canRenderInMono = p.checkNodesForAudio = false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (te::Renderer::renderToFile ("Prueba", p)));
    juce::AudioBuffer<float> out (2, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r != nullptr) r->read (&out, 0, out.getNumSamples(), 0, true, true);
    for (auto t : te::getAudioTracks (e)) t->setMute (false);
    return out;
}

/** Mayor diferencia entre dos canales (y que haya algo que comparar). */
float distancia (const juce::AudioBuffer<float>& a, int ca, const juce::AudioBuffer<float>& b, int cb, float porB = 1.0f)
{
    const int n = juce::jmin (a.getNumSamples(), b.getNumSamples());
    if (n < 1000 || a.getMagnitude (ca, 0, n) < 0.01f) return 99.0f;
    float d = 0.0f;
    for (int i = 0; i < n; ++i) d = juce::jmax (d, std::abs (a.getSample (ca, i) - porB * b.getSample (cb, i)));
    return d;
}
}

int pruebasFormato()
{
    te::Engine engine ("TxSound Studio Pruebas Formato", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-formato") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    const auto render = dir.getChildFile ("render.wav"), audio = dir.getChildFile ("Audio");
    int n = 0;

    struct Sesion { std::unique_ptr<te::Edit> edit; te::AudioTrack *a, *b, *est, *mono; };
    auto nueva = [&]
    {
        Sesion s;
        s.edit = te::createEmptyEdit (engine, dir.getChildFile ("Formato" + juce::String (++n) + ".txstudio"));
        for (auto t : te::getAudioTracks (*s.edit)) s.edit->deleteTrack (t);
        SessionTc::setup (*s.edit, tc::defaultRate(), 0);
        s.a = TrackHelpers::addAudioTrack (*s.edit, false, "A");
        s.b = TrackHelpers::addAudioTrack (*s.edit, false, "B");
        s.est = TrackHelpers::addAudioTrack (*s.edit, true, "Est");
        s.mono = TrackHelpers::addAudioTrack (*s.edit, false, "Mono");
        return s;
    };
    auto poner = [] (te::AudioTrack& t, const char* nombre, const juce::File& f, double ini, double fin, double desde = 0.0)
    {
        auto c = t.insertWaveClip (nombre, f, { { seg (ini), seg (fin) }, te::TimeDuration::fromSeconds (desde) }, false);
        c->setAutoCrossfade (true);
        return c;
    };

    const auto izq = wavDe (audio.getChildFile ("voz izq.wav"), 48000.0, 6.0, { seno (440.0) }, 48000 * 3600);
    const auto der = wavDe (audio.getChildFile ("voz der.wav"), 48000.0, 6.0, { seno (700.0, 0.3f) });

    // --- Otra frecuencia (0.61): sin convertir conserva duracion y tono, y convertido tambien
    for (double rate : { 44100.0, 96000.0, 32000.0 })
    {
        auto s = nueva();
        auto& e = *s.edit;
        const auto f = wavDe (audio.getChildFile ("a " + juce::String (rate / 1000.0, 1) + ".wav"), rate, 3.0, { seno (1000.0), seno (3000.0, 0.2f) }, (juce::int64) (rate * 10.0));
        auto c = s.est->insertWaveClip ("raro", f, { { seg (1.0), seg (4.0) }, {} }, false);
        const auto pasosPorCero = [] (const juce::AudioBuffer<float>& b, int canal, double a, double z)
        {
            int n = 0;
            for (int i = (int) (a * 48000.0) + 1; i < (int) (z * 48000.0); ++i) if ((b.getSample (canal, i - 1) < 0.0f) != (b.getSample (canal, i) < 0.0f)) ++n;
            return n / 2.0 / (z - a);
        };
        const auto texto = juce::String (rate / 1000.0, 1) + " kHz: ";
        auto m = suena (e, render, 0.0, 5.0);
        ver (std::abs (pasosPorCero (m, 0, 1.5, 3.5) - 1000.0) < 1.0 && std::abs (pasosPorCero (m, 1, 1.5, 3.5) - 3000.0) < 1.0, "otra frecuencia: sin convertir, mismo tono", texto + juce::String (pasosPorCero (m, 0, 1.5, 3.5)));
        ver (nivel (m, 0.0, 0.99) < 1.0e-4f && nivel (m, 3.9, 3.99) > 0.25f && nivel (m, 4.01, 4.9) < 1.0e-4f, "otra frecuencia: sin convertir, misma duracion", texto + juce::String (nivel (m, 0.0, 0.99), 5) + " " + juce::String (nivel (m, 3.9, 3.99), 3) + " " + juce::String (nivel (m, 4.01, 4.9), 5));

        juce::File copia;
        const auto huella = f.loadFileAsString().hashCode64();
        const auto r = SessionFormat::convert (engine, f, audio, { 48000.0, 24 }, copia, {});
        const auto formato = SessionFormat::of (engine, copia);
        ver (r.wasOk() && formato && formato->rate == 48000.0 && formato->bits == 24 && f.loadFileAsString().hashCode64() == huella, "otra frecuencia: copia convertida, y el original intacto", texto + r.getErrorMessage());

        std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, copia));
        juce::AudioBuffer<float> x (2, l != nullptr ? (int) l->lengthInSamples : 0);
        if (l != nullptr) l->read (&x, 0, x.getNumSamples(), 0, true, true);
        double peor = 0.0;
        for (int i = 4800; i < x.getNumSamples() - 4800; ++i)
            peor = juce::jmax (peor, std::abs (x.getSample (0, i) - (double) seno (1000.0) (i / 48000.0)), std::abs (x.getSample (1, i) - (double) seno (3000.0, 0.2f) (i / 48000.0)));
        ver (x.getNumSamples() == 144000 && peor < 2.0e-5, "otra frecuencia: la copia es la misma onda, sin desplazar", texto + juce::String (juce::Decibels::gainToDecibels (peor, -200.0), 1) + " dB");
        const auto tcCopia = SessionTc::fileOriginSeconds (copia);
        ver (tcCopia && std::abs (*tcCopia - 10.0) < 0.001, "otra frecuencia: conserva el TC de origen", tcCopia ? juce::String (*tcCopia) : "sin TC");

        SessionFormat::set (e, { 48000.0, 24 });
        ClipOps::Clips uno { c.get() };
        const auto distintos = SessionFormat::different (e, uno);
        e.getUndoManager().beginNewTransaction();
        ver (distintos.size() == 1 && SessionFormat::replace (e, uno, { { f.getFullPathName(), copia } }).wasOk() && SessionFormat::different (e, uno).isEmpty(), "otra frecuencia: el clip pasa a la copia", texto);
        m = suena (e, render, 0.0, 5.0);
        ver (std::abs (pasosPorCero (m, 0, 1.5, 3.5) - 1000.0) < 1.0 && nivel (m, 3.9, 3.99) > 0.25f && nivel (m, 4.01, 4.9) < 1.0e-4f, "otra frecuencia: y suena en el mismo sitio", texto + juce::String (nivel (m, 0.0, 0.99), 5) + " " + juce::String (nivel (m, 3.9, 3.99), 3) + " " + juce::String (nivel (m, 4.01, 4.9), 5));
        e.getUndoManager().undo();
        ver (SessionFormat::different (e, uno).size() == 1, "otra frecuencia: un deshacer", texto);
    }
    {
        // Por encima de la mitad de la frecuencia nueva no puede quedar nada
        const auto f = wavDe (audio.getChildFile ("agudo.wav"), 96000.0, 1.0, { seno (30000.0) });
        juce::File copia;
        SessionFormat::convert (engine, f, audio, { 48000.0, 24 }, copia, {});
        std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, copia));
        juce::AudioBuffer<float> x (1, l != nullptr ? (int) l->lengthInSamples : 1);
        if (l != nullptr) l->read (&x, 0, x.getNumSamples(), 0, true, false);
        const float resto = x.getMagnitude (4800, juce::jmax (1, x.getNumSamples() - 9600));
        ver (l != nullptr && resto < 1.0e-4f, "otra frecuencia: lo que no cabe no se cuela", juce::String (juce::Decibels::gainToDecibels (resto, -200.0f), 1) + " dB");
    }

    // --- Dos mono iguales de borde: L y R, exactos, con margen para alargar
    {
        auto s = nueva();
        auto& e = *s.edit;
        auto c1 = poner (*s.a, "voz izq", izq, 1.0, 3.0, 1.0), c2 = poner (*s.b, "voz der", der, 1.0, 3.0, 1.5);
        for (auto c : { c1, c2 }) { c->setGainDB (-3.0f); c->setFadeIn (te::TimeDuration::fromSeconds (0.5)); }
        ClipGain::setRange (*c1, 1.5, 2.0, 4.0f);
        ClipGain::setRange (*c2, 2.0, 2.5, 4.0f);       // el mismo tramo en la linea de tiempo
        const auto antesA = suena (e, render, 0.5, 3.5, s.a), antesB = suena (e, render, 0.5, 3.5, s.b);
        ver (distancia (antesA, 0, antesA, 1) < 1.0e-6f, "una pista mono suena igual por los dos lados");

        ClipOps::Clips dos { c1.get(), c2.get() }, hechos;
        ver (ClipFormat::canJoin (dos) && ! ClipFormat::goesRight (*c1, dos) && ClipFormat::goesRight (*c2, dos), "dos clips mono de dos pistas: el de arriba a L, el de abajo a R");
        e.getUndoManager().beginNewTransaction ("Unir");
        const auto r = ClipFormat::join (dos, *s.est, hechos);
        ver (r.wasOk() && hechos.size() == 1 && s.a->getClips().isEmpty() && s.b->getClips().isEmpty() && s.est->getClips().size() == 1, "se unen en un solo clip de la pista estereo", r.getErrorMessage());

        auto c = dynamic_cast<te::AudioClipBase*> (s.est->getClips().getFirst());
        const auto luego = suena (e, render, 0.5, 3.5);
        ver (distancia (luego, 0, antesA, 0) < 1.0e-4f && distancia (luego, 1, antesB, 0) < 1.0e-4f, "suena lo mismo: uno en L y otro en R",
             juce::String (distancia (luego, 0, antesA, 0), 6) + " " + juce::String (distancia (luego, 1, antesB, 0), 6));
        ver (ClipFormat::channels (*c) == 2 && c->getOriginalFile().getParentDirectory() == audio && c->getName() == "voz izq.LR", "archivo estereo nuevo en Audio", c->getOriginalFile().getFileName());
        ver (std::abs (c->getGainDB() + 3.0f) < 0.01f && ClipGain::ranges (*c).size() == 1 && std::abs (c->getFadeIn().inSeconds() - 0.5) < 1.0e-6, "ganancia, tramos y fundido iguales: siguen editables");
        ver (std::abs (c->getPosition().getOffset().inSeconds() - 1.5) < 0.001 && c->getSourceLength().inSeconds() > 6.0, "y con audio a los lados para alargarlo", juce::String (c->getSourceLength().inSeconds()));
        const auto tcOrigen = SessionTc::fileOriginSeconds (c->getOriginalFile());
        ver (tcOrigen && std::abs (*tcOrigen - 3599.5) < 0.001, "conserva el TC de origen", tcOrigen ? juce::String (*tcOrigen) : "sin TC");

        e.getUndoManager().undo();
        ver (s.est->getClips().isEmpty() && s.a->getClips().size() == 1 && s.b->getClips().size() == 1, "un solo deshacer los devuelve a sus pistas");
        e.getUndoManager().redo();      // antes de medir: callar pistas borraria lo que se puede rehacer
        ver (s.est->getClips().size() == 1 && s.a->getClips().isEmpty(), "y rehacer los vuelve a unir");
        e.getUndoManager().undo();
        ver (distancia (suena (e, render, 0.5, 3.5, s.a), 0, antesA, 0) < 1.0e-6f && distancia (suena (e, render, 0.5, 3.5, s.b), 1, antesB, 0) < 1.0e-6f, "deshecho, cada pista suena como antes");
    }

    // --- Todo distinto: bordes, ganancia, polaridad, fundidos y dos clips en un lado
    {
        auto s = nueva();
        auto& e = *s.edit;
        auto c1 = poner (*s.a, "uno", izq, 1.0, 4.0), c2 = poner (*s.b, "dos", der, 1.71, 3.33, 0.4), c3 = poner (*s.b, "tres", der, 3.1, 5.0, 2.0);
        c1->setGainDB (6.0f);
        c1->setFadeOut (te::TimeDuration::fromSeconds (0.7));
        c1->setFadeOutType (te::AudioFadeCurve::sCurve);
        c2->setFadeIn (te::TimeDuration::fromSeconds (0.3));
        c2->setFadeInType (te::AudioFadeCurve::concave);
        ClipGain::setInverted (*c2, true);
        ClipGain::setRange (*c1, 0.5, 1.2, -9.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        const auto antesA = suena (e, render, 0.5, 5.5, s.a), antesB = suena (e, render, 0.5, 5.5, s.b);
        ClipOps::Clips hechos;
        ver (ClipFormat::join ({ c1.get(), c2.get(), c3.get() }, *s.est, hechos).wasOk() && hechos.size() == 1, "clips que se tocan en cadena: un solo clip estereo");
        // En la rampa de 10 ms de la linea de ganancia el reproductor va por tramos de 32 muestras: ahi no se compara
        auto luego = suena (e, render, 0.5, 5.5);
        for (double borde : { 1.5, 2.2 }) luego.copyFrom (0, (int) ((borde - 0.5 - 0.006) * 48000.0), antesA, 0, (int) ((borde - 0.5 - 0.006) * 48000.0), 576);
        ver (distancia (luego, 0, antesA, 0) < 1.0e-4f && distancia (luego, 1, antesB, 0) < 1.0e-4f, "distintos: ganancia, polaridad y fundidos van aplicados",
             juce::String (distancia (luego, 0, antesA, 0), 6) + " " + juce::String (distancia (luego, 1, antesB, 0), 6));
    }

    // --- Nombres .L y .R al reves, y lo que no se une
    {
        auto s = nueva();
        auto c1 = poner (*s.a, "Ambiente.R", der, 1.0, 3.0), c2 = poner (*s.b, "Ambiente.L", izq, 1.0, 3.0);
        ClipOps::Clips dos { c1.get(), c2.get() }, hechos;
        ver (ClipFormat::goesRight (*c1, dos) && ! ClipFormat::goesRight (*c2, dos), "si los nombres acaban en .L y .R, mandan ellos");
        const auto antesL = suena (*s.edit, render, 0.5, 3.5, s.b);
        ver (ClipFormat::join (dos, *s.est, hechos).wasOk() && hechos.getFirst()->getName() == "Ambiente.LR" && distancia (suena (*s.edit, render, 0.5, 3.5), 0, antesL, 0) < 1.0e-4f, "y suena cada uno en su lado");

        auto d1 = poner (*s.a, "x", izq, 5.0, 6.0), d2 = poner (*s.a, "y", der, 5.5, 7.0), d3 = poner (*s.b, "z", der, 8.0, 9.0);
        ver (! ClipFormat::canJoin ({ d1.get(), d2.get() }), "dos de la misma pista no se unen");
        ver (! ClipFormat::canJoin ({ d1.get(), d3.get() }), "ni dos que no coinciden en el tiempo");
        ver (! ClipFormat::canJoin ({ d1.get(), hechos.getFirst() }) && ! ClipFormat::canJoin ({ d1.get() }), "ni un mono con un estereo, ni uno solo");
        ver (ClipFormat::join ({ d1.get(), d2.get() }, *s.mono, hechos).failed() && s.a->getClips().size() == 2, "y si no se puede, no se toca nada");
    }

    // --- Distinta frecuencia de muestreo: en fase
    {
        auto s = nueva();
        const auto f44 = wavDe (audio.getChildFile ("a44.wav"), 44100.0, 4.0, { seno (440.0) }), f48 = wavDe (audio.getChildFile ("a48.wav"), 48000.0, 4.0, { seno (440.0) });
        ver (ClipFormat::joinFiles (f44, f48, *s.est, 1.0).wasOk() && s.est->getClips().size() == 1, "dos archivos mono a una pista estereo");
        const auto b = suena (*s.edit, render, 1.5, 4.5);
        ver (distancia (b, 0, b, 1) < 3.0e-4f, "44,1 y 48 kHz: los dos canales, en fase", juce::String (distancia (b, 0, b, 1), 6));
    }

    // --- Mono en pista estereo y estereo en pista mono
    {
        auto s = nueva();
        auto& e = *s.edit;
        auto c = poner (*s.a, "voz izq", izq, 1.0, 3.0);
        const auto antes = suena (e, render, 0.5, 3.5);
        ver (ClipFormat::move ({ { c, s.est } }).wasOk() && c->getTrack() == s.est && c->getOriginalFile() == izq, "mono a pista estereo: el mismo archivo");
        const auto luego = suena (e, render, 0.5, 3.5);
        ver (distancia (luego, 0, antes, 0) < 1.0e-6f && distancia (luego, 1, antes, 0) < 1.0e-6f, "suena centrado y al mismo nivel");
        c->removeFromParent();

        const auto est = wavDe (audio.getChildFile ("musica.wav"), 48000.0, 6.0, { seno (440.0), seno (700.0, 0.3f) }, 48000 * 7200);
        auto m = poner (*s.est, "musica", est, 1.0, 3.0, 0.5);
        m->setGainDB (-2.0f);
        const auto estereo = suena (e, render, 0.5, 3.5);
        juce::AudioBuffer<float> suma (1, estereo.getNumSamples());
        suma.copyFrom (0, 0, estereo.getReadPointer (0), suma.getNumSamples(), 0.5f);
        suma.addFrom (0, 0, estereo, 1, 0, suma.getNumSamples(), 0.5f);
        e.getUndoManager().beginNewTransaction ("Mover");
        ver (ClipFormat::needsMono (*m, *s.mono) && ClipFormat::move ({ { m, s.mono } }).wasOk() && m->getTrack() == s.mono && ClipFormat::channels (*m) == 1, "estereo a pista mono: pasa a mono");
        const auto enMono = suena (e, render, 0.5, 3.5);
        ver (distancia (enMono, 0, suma, 0) < 1.0e-4f && distancia (enMono, 1, suma, 0) < 1.0e-4f, "suena (L+R)/2 por los dos lados", juce::String (distancia (enMono, 0, suma, 0), 6));
        const auto archivoMono = m->getOriginalFile();
        ver (archivoMono.getFileName() == "musica.mono.wav" && std::abs (SessionTc::fileOriginSeconds (archivoMono).value_or (0.0) - 7200.0) < 0.001, "archivo mono en Audio, con su TC", archivoMono.getFileName());

        // Se guarda y se abre igual
        te::EditFileOperations (e).save (true, true, false);
        {
            auto otra = te::loadEditFromFile (engine, e.editFileRetriever());
            ver (distancia (suena (*otra, render, 0.5, 3.5), 0, suma, 0) < 1.0e-4f, "guardar y abrir: suena igual");
        }

        ver (ClipFormat::move ({ { m, s.est } }).wasOk() && m->getOriginalFile() == est && distancia (suena (e, render, 0.5, 3.5), 1, estereo, 1) < 1.0e-6f, "de vuelta a una pista estereo recupera el suyo");
        ClipFormat::move ({ { m, s.a } });
        ver (m->getOriginalFile() == archivoMono && audio.findChildFiles (juce::File::findFiles, false, "musica.mono*").size() == 1, "repetirlo no escribe otro archivo");
        e.getUndoManager().undo();
        ver (m->getOriginalFile() == est && m->getTrack() == s.est, "un solo deshacer: archivo y pista");
        // Solo un canal (0.26)
        {
            e.getUndoManager().beginNewTransaction ("Mono");
            ClipFormat::move ({ { m, s.mono } });
            ver (ClipFormat::isFolded (*m) && ClipFormat::monoOf (*m) == ClipFormat::Mono::sum, "al llegar, la suma");
            juce::AudioBuffer<float> uno (estereo);
            for (auto [cual, canal, nombre] : { std::tuple (ClipFormat::Mono::left, 0, "musica.L.wav"), { ClipFormat::Mono::right, 1, "musica.R.wav" } })
            {
                e.getUndoManager().beginNewTransaction ("Canal");
                ver (ClipFormat::setMono ({ m.get() }, cual).wasOk() && m->getOriginalFile().getFileName() == nombre && ClipFormat::monoOf (*m) == cual, "solo un canal: su archivo", m->getOriginalFile().getFileName());
                const auto b = suena (e, render, 0.5, 3.5);
                ver (distancia (b, 0, uno, canal) < 1.0e-4f && distancia (b, 1, uno, canal) < 1.0e-4f, "suena solo ese, al mismo nivel que en estereo", juce::String (distancia (b, 0, uno, canal), 6));
            }
            te::EditFileOperations (e).save (true, true, false);
            {
                auto otra = te::loadEditFromFile (engine, e.editFileRetriever());
                ver (distancia (suena (*otra, render, 0.5, 3.5), 0, uno, 1) < 1.0e-4f, "guardar y abrir: sigue solo R");
            }
            ClipFormat::move ({ { m, s.est } });
            ver (m->getOriginalFile() == est && ! ClipFormat::isFolded (*m), "en una estereo suena entero");
            ClipFormat::move ({ { m, s.mono } });
            ver (m->getOriginalFile().getFileName() == "musica.R.wav", "y al volver a mono, el canal elegido");
            ver (ClipFormat::setMono ({ m.get() }, ClipFormat::Mono::sum).wasOk() && m->getOriginalFile() == archivoMono && ! m->state.hasProperty ("txMono"), "y se puede volver a la suma");
            e.getUndoManager().beginNewTransaction ("Otro");
            ClipFormat::setMono ({ m.get() }, ClipFormat::Mono::left);
            e.getUndoManager().undo();
            ver (m->getOriginalFile() == archivoMono && ClipFormat::monoOf (*m) == ClipFormat::Mono::sum, "un solo deshacer");
        }
    }

    // --- Tomas estereo: todas a mono, y elegir otra antes de volver
    {
        auto s = nueva();
        const auto t1 = wavDe (audio.getChildFile ("t1.wav"), 48000.0, 3.0, { seno (300.0), seno (310.0) }), t2 = wavDe (audio.getChildFile ("t2.wav"), 48000.0, 3.0, { seno (500.0), seno (510.0) });
        auto c = poner (*s.est, "toma", t1, 0.0, 3.0);
        Takes::set (*c, { t1, t2 }, 3.0);
        const int elegida = Takes::current (*c);
        ClipFormat::move ({ { c, s.mono } });
        const auto lista = Takes::list (*c);
        ver (lista.size() == 2 && lista[0].file.getFileName() == "t1.mono.wav" && lista[1].file.getFileName() == "t2.mono.wav" && Takes::current (*c) == elegida, "las tomas tambien pasan a mono");
        Takes::select (*c, 1 - elegida);
        ClipFormat::move ({ { c, s.est } });
        ver (c->getOriginalFile() == (elegida == 0 ? t2 : t1) && Takes::current (*c) == 1 - elegida, "y al volver, la toma elegida en estereo", c->getOriginalFile().getFileName());
    }

    ver (audio.findChildFiles (juce::File::findFiles, false, "*.parcial").isEmpty(), "no quedan archivos a medias");
    dir.deleteRecursively();
    return fallos;
}
