// «TxStudioEngineTests sincronizar» (0.68): el desfase entre dos grabaciones del mismo sonido, con senales inventadas.
#include "Senales.h"
#include "Tarjeta.h"
#include "engine/ClipGain.h"
#include "engine/ClipSync.h"
#include "engine/SyncFinder.h"
#include "engine/TrackGroups.h"
#include "engine/TrackHelpers.h"
#include <atomic>
#include <thread>

using namespace txs;


namespace
{
SyncFinder::Audio audio (const Senal& s, double sr)
{
    return { sr, (juce::int64) s.size(), [&s] (juce::int64 a, int n, float* d)
    {
        for (int i = 0; i < n; ++i) d[i] = a + i >= 0 && a + i < (juce::int64) s.size() ? s[(size_t) (a + i)] : 0.0f;
        return true;
    } };
}

juce::String di (const SyncFinder::Result& r)
{
    static const char* c[] { "nada", "baja", "media", "alta" };
    static const char* w[] { "ok", "se repite", "aproximado", "saltos", "no encajan", "silencio", "corta", "ilegible", "cancelado" };
    return juce::String (c[(int) r.trust]) + ", " + w[(int) r.why] + ", " + juce::String (r.offset, 7) + " s, " + juce::String (r.driftPpm, 3) + " ppm +-" + juce::String (r.driftError, 3)
             + ", " + juce::String (r.agreeing) + "/" + juce::String (r.points) + (r.polarity == SyncFinder::Polarity::inverted ? ", invertida" : r.polarity == SyncFinder::Polarity::unclear ? ", polaridad dudosa" : "");
}

SyncFinder::Result busca (const Senal& a, double ra, const Senal& b, double rb, SyncFinder::Options o = {})
{
    return SyncFinder::Master (audio (a, ra)).find (audio (b, rb), o);
}
}

/** Hasta donde llega: no se comprueba, se cuenta. «sincronizar limites» */
static void limites()
{
    using namespace SyncFinder;
    const auto base = habla (120.0, 48000.0, 11);
    const Senal a = toma (base, 48000.0, 0.0, 90.0, 48000.0);
    std::vector<std::function<void()>> todo;
    auto cuenta = [&] (const juce::String& que, std::function<void (Senal&, int)> f, double largo) { todo.push_back ([&base, &a, que, f, largo]
    {
        int bien = 0, mal = 0, dudas = 0, altas = 0;
        double lejos = 0.0;
        Master m (audio (a, 48000.0));
        for (int i = 0; i < 10; ++i)
        {
            const double d = 3.0 + i * 7.123;
            auto b = toma (base, 48000.0, d, largo, 48000.0);
            f (b, i);
            const auto r = m.find (audio (b, 48000.0));
            if (! r.found()) ++dudas; else if (std::abs (r.offset - d) < 0.002) ++bien; else { ++mal; lejos = juce::jmax (lejos, std::abs (r.offset - d)); if (r.trust == Trust::high) ++altas; }
        }
        std::printf ("%s: %d bien, %d dice que no encaja, %d a mas de 2 ms (el peor %.1f ms; con seguridad alta, %d)\n", que.toRawUTF8(), bien, dudas, mal, lejos * 1000.0, altas);
    }); };
    for (double l : { 0.5, 0.8, 1.2, 2.0, 4.0 }) cuenta ("trozo de " + juce::String (l, 1) + " s", [] (Senal&, int) {}, l);
    for (double l : { 0.8, 2.0, 4.0 }) cuenta ("trozo de " + juce::String (l, 1) + " s, otro micro y sala", [] (Senal& s, int i) { otroMicro (s, 48000.0, i, 0.5, 0.1f); ruido (s, -12.0, i); }, l);
    for (double db : { 6.0, 10.0, 14.0, 20.0 }) cuenta ("20 s con ruido a " + juce::String (db, 0) + " dB", [db] (Senal& s, int i) { ruido (s, db, i); }, 20.0);
    for (double sala : { 0.5, 0.9, 1.5, 3.0 }) cuenta ("20 s, otro micro, sala " + juce::String (sala, 1), [sala] (Senal& s, int i) { otroMicro (s, 48000.0, i, sala, 0.1f); ruido (s, -12.0, i); }, 20.0);
    cuenta ("20 s de otra voz", [] (Senal& s, int i) { s = habla (20.0, 48000.0, 900 + i); }, 20.0);
    cuenta ("3 s de otra voz", [] (Senal& s, int i) { s = habla (3.0, 48000.0, 950 + i); }, 3.0);

    std::atomic<size_t> siguiente { 0 };
    std::vector<std::thread> hilos;
    for (int i = 0; i < 4; ++i) hilos.emplace_back ([&] { for (size_t k; (k = siguiente++) < todo.size();) todo[k](); });
    for (auto& h : hilos) h.join();
}

static juce::File guardar (const juce::File& f, const Senal& izq, const Senal* der, double sr, int bits = 24)
{
    juce::WavAudioFormat wav;
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), sr, der != nullptr ? 2u : 1u, bits, {}, 0));
    const float* c[] { izq.data(), der != nullptr ? der->data() : nullptr };
    w->writeFromFloatArrays (c, der != nullptr ? 2 : 1, (int) izq.size());
    return f;
}

/** Con clips de verdad: moverlos, la copia corregida, lo que va con ellos y deshacer. Se comprueba con lo que suena. */
static void sesion()
{
    using namespace SyncFinder;
    te::Engine engine ("TxSound Studio Pruebas Sincronizar", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-sincronizar-" + juce::Uuid().toString());
    dir.createDirectory();
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
    auto& e = *edit;
    auto& um = e.getUndoManager();
    while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

    const auto base = habla (200.0, 48000.0, 21);
    const auto grabadora = guardar (dir.getChildFile ("Grabadora.wav"), toma (base, 48000.0, 0.0, 180.0, 48000.0), nullptr, 48000.0);
    auto cam = toma (base, 48000.0, 30.0 + 0.25 / 48000.0, 120.0, 44100.0, 150.0);
    const auto camara = guardar (dir.getChildFile ("Camara.wav"), cam, &cam, 44100.0, 16);
    auto vuelta = cam;
    for (float& v : vuelta) v = -v;
    const auto anulada = guardar (dir.getChildFile ("Anulada.wav"), cam, &vuelta, 44100.0);

    auto* pA = TrackHelpers::addAudioTrack (e, false, "Grabadora");
    auto* pB = TrackHelpers::addAudioTrack (e, true, "Camara");
    auto* pC = TrackHelpers::addAudioTrack (e, false, "Con la camara");
    // La camara, recortada: su clip empieza 5 s dentro del archivo
    auto a = pA->insertWaveClip ("Grabadora", grabadora, { zona (10, 190), {} }, false).get();
    auto b = pB->insertWaveClip ("Camara", camara, { zona (7, 107), te::TimeDuration::fromSeconds (5.0) }, false).get();
    auto c = pC->insertWaveClip ("Otro", grabadora, { zona (7, 107), {} }, false).get();
    b->setFadeIn (te::TimeDuration::fromSeconds (0.5));
    ClipGain::setRange (*b, 50.0, 60.0, -6.0f);
    Video::Info vi;
    vi.width = 160; vi.height = 90; vi.frames = 3000;
    auto video = Video::add (e, dir.getChildFile ("Camara.mov"), vi, 2.0);         // el principio de los dos archivos, a la vez
    auto ajeno = Video::add (e, dir.getChildFile ("Otra.mov"), vi, 300.0);
    TrackGroups::create (e, { pB, pC }, "Camara", TrackGroups::edit);
    um.clearUndoHistory();

    ver (ClipSync::whyNot (*a).isEmpty() && ClipSync::whyNotFix (*b).isEmpty(), "clips normales: valen");
    const auto sa = ClipSync::sourceOf (*a), sb = ClipSync::sourceOf (*b);
    const auto aa = ClipSync::open (engine, sa), ab = ClipSync::open (engine, sb);
    const auto r = Master (*aa).find (*ab);
    ver (r.trust == Trust::high && std::abs (r.offset - 35.0) < 0.002 && std::abs (r.driftPpm - 150.0) < 0.1, "de archivos: el trozo del clip, no el archivo entero", di (r));
    ver (ClipSync::open (engine, { {}, "x", anulada, 0.0, 100.0 }).has_value() && Master (*aa).find (*ClipSync::open (engine, { {}, "x", anulada, 0.0, 100.0 })).found(), "un estereo que sumado se anula: usa un lado");

    const auto compania = ClipSync::companyOf (*b);
    ver (compania.clips.size() == 1 && compania.clips[0] == c && compania.videos.size() == 1 && compania.videos[0] == video, "lo que va con la toma: el enlazado y su video, no otro");

    // Lo que suena: cada pista por su lado, y el desfase entre las dos
    auto suena = [&] (double seg1, double seg2)
    {
        juce::AudioBuffer<float> x, y;
        pC->setMute (true);
        pB->setMute (true); x = mezcla (e, dir.getChildFile ("x.wav"), seg1, seg2); pB->setMute (false);
        pA->setMute (true); y = mezcla (e, dir.getChildFile ("y.wav"), seg1, seg2); pA->setMute (false);
        pC->setMute (false);
        const Senal sx (x.getReadPointer (0), x.getReadPointer (0) + x.getNumSamples()), sy (y.getReadPointer (0), y.getReadPointer (0) + y.getNumSamples());
        return busca (sx, 48000.0, sy, 48000.0);
    };

    um.beginNewTransaction ("sincronizar");
    juce::StringArray notas;
    const double donde = ClipSync::startFor (*a, sa, *b, sb, r, false);
    ver (ClipSync::apply (e, a->itemID, { { b->itemID, donde, 0.0, {}, false, true } }, notas).wasOk(), "mover");
    ver (std::abs (inicioDe (b) - 45.0) < 0.002 && std::abs (inicioDe (a) - 10.0) < 1e-9 && std::abs (inicioDe (c) - inicioDe (b)) < 1e-9 && std::abs (video.start() - 40.0) < 0.021 && std::abs (ajeno.start() - 300.0) < 1e-9,
         "se mueve con lo suyo; la que manda y lo demas, no", juce::String (inicioDe (b), 6) + ", video en " + juce::String (video.start(), 3));
    {
        const auto s = suena (45.0, 50.0), f = suena (138.0, 144.0);
        ver (std::abs (s.offset) < 0.0006 && std::abs (f.offset - 0.0144) < 0.0012, "suena en sincronia al principio, y al final separada lo que se avisa", "principio " + juce::String (s.offset * 1000.0, 3) + " ms, final " + juce::String (f.offset * 1000.0, 3) + " ms");
    }
    um.undo();
    ver (std::abs (inicioDe (b) - 7.0) < 1e-9 && std::abs (inicioDe (c) - 7.0) < 1e-9 && std::abs (video.start() - 2.0) < 1e-9, "un solo deshacer lo devuelve todo");

    // Corregir la deriva en una copia
    juce::File copia, otra;
    const auto antes = camara.getLastModificationTime();
    const auto huella = juce::String (camara.getSize());
    ver (ClipSync::writeFixed (engine, camara, dir.getChildFile ("Audio"), r.driftPpm, copia, {}).wasOk() && copia.existsAsFile(), "copia corregida");
    ver (ClipSync::writeFixed (engine, camara, dir.getChildFile ("Audio"), r.driftPpm, otra, {}).wasOk() && otra == copia, "la segunda vez aprovecha la que hay");
    ver (camara.getLastModificationTime() == antes && juce::String (camara.getSize()) == huella, "el original no se toca");
    juce::File nada;
    ver (ClipSync::writeFixed (engine, camara, dir.getChildFile ("Cancelada"), 77.0, nada, [] (double p) { return p < 0.3; }).failed() && dir.getChildFile ("Cancelada").getNumberOfChildFiles (juce::File::findFiles) == 0, "cancelada: no deja nada a medias");
    um.beginNewTransaction ("corregir");
    ver (ClipSync::apply (e, a->itemID, { { b->itemID, ClipSync::startFor (*a, sa, *b, sb, r, true), r.driftPpm, copia, true, false } }, notas).wasOk() && b->getOriginalFile() == copia, "con la copia corregida");
    {
        const auto s = suena (45.0, 50.0), f = suena (138.0, 144.0), todo = suena (44.0, 146.0);
        ver (std::abs (s.offset) * 48000.0 < 1.0 && std::abs (f.offset) * 48000.0 < 1.0 && std::abs (todo.driftPpm) < 0.1, "suena en sincronia de principio a fin",
             "principio " + juce::String (s.offset * 48000.0, 3) + " muestras, final " + juce::String (f.offset * 48000.0, 3) + ", deriva " + juce::String (todo.driftPpm, 4) + " ppm");
        ver (todo.polarity == Polarity::inverted && ClipGain::isInverted (*b), "y con la polaridad cambiada, como se pidio");
        const auto g = ClipGain::ranges (*b);
        ver (g.size() == 1 && std::abs (g[0].start - 50.0 * 1.00015) < 1e-4 && std::abs (b->getPosition().getLength().inSeconds() - 100.015) < 1e-3, "la linea de ganancia y los bordes siguen en su sitio");
    }
    um.undo();
    ver (b->getOriginalFile() == camara && std::abs (inicioDe (b) - 7.0) < 1e-9 && ! ClipGain::isInverted (*b) && std::abs (b->getPosition().getOffset().inSeconds() - 5.0) < 1e-9, "un solo deshacer: vuelve el original");

    // Antes del principio de la sesion
    um.beginNewTransaction ("antes");
    notas.clear();
    ver (ClipSync::apply (e, a->itemID, { { b->itemID, -3.0, 0.0, {}, false, false } }, notas).wasOk() && inicioDe (b) == 0.0 && std::abs (b->getPosition().getOffset().inSeconds() - 8.0) < 1e-9 && notas.size() == 1, "si empezaria antes de la sesion, se recorta y lo dice");
    um.undo();
    um.beginNewTransaction ("fuera");
    ver (ClipSync::apply (e, a->itemID, { { b->itemID, -200.0, 0.0, {}, false, false } }, notas).failed() && std::abs (inicioDe (b) - 7.0) < 1e-9, "si no cabe, no toca nada");

    // Escucha previa
    const auto oir = dir.getChildFile ("oir.wav");
    ver (ClipSync::writePreview (engine, sa, sb, r, 50.0, true, true, false, oir).wasOk(), "escucha: una en cada lado");
    {
        std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, oir));
        juce::AudioBuffer<float> t (2, (int) l->lengthInSamples);
        l->read (&t, 0, t.getNumSamples(), 0, true, true);
        const Senal x (t.getReadPointer (0), t.getReadPointer (0) + t.getNumSamples()), y (t.getReadPointer (1), t.getReadPointer (1) + t.getNumSamples());
        const auto k = busca (x, 48000.0, y, 48000.0);
        ver (t.getNumSamples() == 48000 * 12 && std::abs (k.offset) * 48000.0 < 0.1, "  los dos lados, a la vez", di (k));
    }
    edit.reset();
    dir.deleteRecursively();
}

/** Cuanto tarda con archivos de una hora, estereo, a 48 kHz y 24 bits. «sincronizar medir» */
static void medir()
{
    te::Engine engine ("TxSound Studio Pruebas Medir", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-medir-" + juce::Uuid().toString());
    dir.createDirectory();
    const int n = 48000 * 3600, corre = 123457;
    const auto voz = habla (97.0, 48000.0, 3);
    Senal s ((size_t) (n + corre));
    juce::Random r (5);
    float g = 1.0f;
    for (size_t i = 0; i < s.size(); ++i) { if (i % 9000 == 0) g = r.nextFloat(); s[i] = voz[i % voz.size()] * 0.3f * g + (r.nextFloat() - 0.5f) * 0.1f * g; }
    const auto a = guardar (dir.getChildFile ("a.wav"), s, &s, 48000.0);
    s.erase (s.begin(), s.begin() + corre);
    const auto b = guardar (dir.getChildFile ("b.wav"), s, &s, 48000.0);
    auto ahora = [] { return juce::Time::getMillisecondCounterHiRes() / 1000.0; };
    double t = ahora();
    const auto x = SyncFinder::Master (*ClipSync::open (engine, { {}, "a", a, 0.0, 3602.0 })).find (*ClipSync::open (engine, { {}, "b", b, 0.0, 3600.0 }));
    std::printf ("dos archivos de una hora: %.1f s; error %.3f muestras; %s\n", ahora() - t, x.offset * 48000.0 - corre, di (x).toRawUTF8());
    t = ahora();
    juce::File c;
    const bool bien = ClipSync::writeFixed (engine, b, dir, 50.0, c, {}).wasOk();
    std::printf ("copia corregida de una hora: %.1f s (%s)\n", ahora() - t, bien ? "bien" : "mal");
    dir.deleteRecursively();
}

int pruebasSincronizar (const juce::String& parte)
{
    if (parte == "medir") { medir(); return 0; }
    if (parte == "limites") { limites(); return 0; }
    auto toca = [&] (const char* p) { return parte.isEmpty() || parte == p; };
    using namespace SyncFinder;
    double peor = 0.0;
    auto caso = [&] (const char* que, const Result& r, double bueno, double margen, double sr, Trust minimo = Trust::high)
    {
        const double e = (r.offset - bueno) * sr;
        if (r.found()) peor = juce::jmax (peor, std::abs (e));
        ver (r.trust >= minimo && std::abs (e) <= margen, que, "error " + juce::String (e, 3) + " muestras; " + di (r));
    };

    if (toca ("cortas"))
    {
    const auto base = habla (400.0, 48000.0, 11);

    // Desfases conocidos, de menos de una muestra a varios minutos
    {
        const Senal guia = toma (base, 48000.0, 0.0, 60.0, 48000.0);
        Master m (audio (guia, 48000.0));
        for (double d : { 0.3 / 48000.0, 0.0, 17.0 / 48000.0, 0.5, 1.2345678, 20.00001 })
        {
            const auto b = toma (base, 48000.0, d, 30.0, 48000.0);
            caso (("desfase de " + juce::String (d, 7) + " s").toRawUTF8(), m.find (audio (b, 48000.0)), d, 0.05, 48000.0);
        }
        const auto antes = toma (base, 48000.0, 30.0, 60.0, 48000.0);
        caso ("la otra empieza antes", Master (audio (antes, 48000.0)).find (audio (guia, 48000.0)), -30.0, 0.05, 48000.0);
        caso ("un trozo de 5 s, en mitad", m.find (audio (toma (base, 48000.0, 41.7, 5.0, 48000.0), 48000.0)), 41.7, 0.05, 48000.0);
        const auto corto = toma (base, 48000.0, 33.3, 1.5, 48000.0);
        caso ("un trozo de 1,5 s", m.find (audio (corto, 48000.0)), 33.3, 0.05, 48000.0, Trust::medium);
    }
    caso ("a mas de cinco minutos", busca (base, 48000.0, toma (base, 48000.0, 333.33333, 20.0, 48000.0), 48000.0), 333.33333, 0.05, 48000.0);

    // Otro micro, sala, ruido, nivel y polaridad
    const Senal a = toma (base, 48000.0, 0.0, 90.0, 48000.0);
    for (double db : { -20.0, -6.0, 0.0, 6.0 })
    {
        auto b = toma (base, 48000.0, 12.3456, 40.0, 48000.0);
        ruido (b, db, 5);
        caso (("ruido a " + juce::String (db, 0) + " dB de la voz").toRawUTF8(), busca (a, 48000.0, b, 48000.0), 12.3456, 1.0, 48000.0, Trust::medium);
    }
    for (double sala : { 0.0, 0.35, 0.8 })
    {
        auto b = toma (base, 48000.0, 12.3456, 40.0, 48000.0);
        otroMicro (b, 48000.0, 3, sala, 0.03f);
        ruido (b, -12.0, 9);
        const auto r = busca (a, 48000.0, b, 48000.0);
        caso (("otro micro, con sala " + juce::String (sala, 2) + ", 30 dB mas bajo y con ruido").toRawUTF8(), r, 12.3456, 4.0, 48000.0, Trust::medium);
        for (float& v : b) v = -v;
        const auto n = busca (a, 48000.0, b, 48000.0);
        ver (n.polarity != r.polarity || r.polarity == Polarity::unclear, "  y del reves, lo dice", di (n));
    }
    {
        auto b = toma (base, 48000.0, 7.1, 40.0, 48000.0);
        ver (busca (a, 48000.0, b, 48000.0).polarity == Polarity::same, "polaridad igual");
        for (float& v : b) v *= -0.2f;
        const auto r = busca (a, 48000.0, b, 48000.0);
        caso ("polaridad invertida", r, 7.1, 0.05, 48000.0);
        ver (r.polarity == Polarity::inverted, "polaridad invertida: lo dice");
    }

    // 44,1 y 48 kHz
    caso ("a 44,1 contra 48 kHz", busca (a, 48000.0, toma (base, 48000.0, 12.3456, 40.0, 44100.0), 44100.0), 12.3456, 0.1, 48000.0);
    caso ("a 48 contra 44,1 kHz", busca (toma (base, 48000.0, 0.0, 90.0, 44100.0), 44100.0, toma (base, 48000.0, 12.3456, 40.0, 48000.0), 48000.0), 12.3456, 0.1, 48000.0);

    // Buscar solo cerca
    {
        const auto b = toma (base, 48000.0, 20.0, 20.0, 48000.0);
        Options cerca; cerca.from = 18.0; cerca.to = 22.0;
        caso ("cerca de donde esta", busca (a, 48000.0, b, 48000.0, cerca), 20.0, 0.05, 48000.0);
        cerca.from = 40.0; cerca.to = 44.0;
        ver (! busca (a, 48000.0, b, 48000.0, cerca).found(), "cerca, pero no es ahi: no se lo inventa", di (busca (a, 48000.0, b, 48000.0, cerca)));
    }

    }

    if (toca ("musica"))
    {
    // No encajan
    {
        int falsos = 0;
        juce::String cuales;
        for (int i = 0; i < 12; ++i)
        {
            const auto r = busca (habla (40.0 + i * 5, 16000.0, 100 + i), 16000.0, habla (8.0 + i * 4, 16000.0, 200 + i), 16000.0);
            if (r.found()) { ++falsos; cuales << di (r) << " | "; }
        }
        ver (falsos == 0, "doce parejas sin relacion: ninguna encaja", cuales);
        auto r1 = habla (60.0, 16000.0, 301), r2 = habla (60.0, 16000.0, 302);
        for (size_t i = 0; i < r1.size(); ++i) { const auto h = (float) (0.05 * std::sin (dosPi * 50.0 * (double) i / 16000.0) + 0.02 * std::sin (dosPi * 150.0 * (double) i / 16000.0)); r1[i] += h; r2[i] += h; }
        ver (! busca (r1, 16000.0, r2, 16000.0).found(), "dos voces distintas con el mismo zumbido: no encajan", di (busca (r1, 16000.0, r2, 16000.0)));
        const auto m = busca (musica (60.0, 16000.0, 1, true), 16000.0, musica (60.0, 16000.0, 90001, true), 16000.0);
        ver (m.trust <= Trust::low, "dos interpretaciones de lo mismo, al mismo tempo: no se dan por buenas", di (m));
        const Senal nada (16000 * 20, 0.0f);
        ver (busca (r1, 16000.0, nada, 16000.0).why == Why::silent && busca (nada, 16000.0, r1, 16000.0).why == Why::silent, "silencio: lo dice");
        Senal soplo (16000 * 20, 0.001f), otro (soplo);
        ruido (soplo, 0.0, 1); ruido (otro, 0.0, 2);
        ver (! busca (soplo, 16000.0, otro, 16000.0).found(), "dos ruidos de fondo: no encajan", di (busca (soplo, 16000.0, otro, 16000.0)));
        ver (busca (r1, 16000.0, Senal (3000, 0.1f), 16000.0).why == Why::tooShort, "demasiado corta: lo dice");
    }

    // Musica que se repite
    {
        const auto base = habla (60.0, 48000.0, 11);
        const auto programada = musica (60.0, 48000.0, 5, false);
        const auto r = busca (programada, 48000.0, toma (programada, 48000.0, 20.0, 8.0, 48000.0), 48000.0);
        ver (r.why == Why::repeats && r.trust == Trust::low && r.others.size() >= 2, "musica programada, identica cada compas: avisa de que encaja en varios", di (r) + ", otros: " + juce::String ((int) r.others.size()));
        Options o; o.expected = 30.1;
        const auto e = busca (programada, 48000.0, toma (programada, 48000.0, 20.0, 8.0, 48000.0), 48000.0, o);
        ver (e.why == Why::repeats && std::abs (e.offset - 30.0) < 0.001, "  y se queda con el mas cercano a donde estaba", di (e));
        const auto tocada = musica (120.0, 48000.0, 5, true);
        auto b = toma (tocada, 48000.0, 46.123, 24.0, 48000.0);
        otroMicro (b, 48000.0, 8, 0.4, 0.2f);
        caso ("musica tocada, al compas que es", busca (tocada, 48000.0, b, 48000.0), 46.123, 4.0, 48000.0);
        // Un bucle con una voz encima: ya no es ambiguo
        auto mezcla = programada;
        for (size_t i = 0; i < mezcla.size(); ++i) mezcla[i] = mezcla[i] * 0.3f + base[i];
        const auto v = busca (mezcla, 48000.0, toma (mezcla, 48000.0, 20.0, 12.0, 48000.0), 48000.0);
        ver (std::abs (v.offset - 20.0) < 0.0001 && v.found(), "bucle con voz encima: acierta", di (v));
    }

    }

    // Una hora con el reloj a otro paso
    if (toca ("hora"))
    {
        const auto hora = habla (3605.0, 16000.0, 77);
        Master m (audio (hora, 16000.0));
        for (double ppm : { 0.0, 10.0, -50.0, 200.0 })
        {
            auto b = toma (hora, 16000.0, 2.5, 3600.0, 16000.0, ppm);
            ruido (b, -15.0, 4);
            const auto antes = juce::Time::getMillisecondCounterHiRes();
            const auto r = m.find (audio (b, 16000.0));
            const double final = (r.at (3590.0) - (2.5 + 3590.0 * (1.0 + ppm * 1e-6))) * 48000.0;
            ver (r.trust == Trust::high && std::abs (r.driftPpm - ppm) < 0.02 && std::abs (final) < 2.0 && std::abs (r.offset - 2.5) * 48000.0 < 2.0, ("una hora, reloj a " + juce::String (ppm, 0) + " ppm").toRawUTF8(),
                 di (r) + "; al final, error de " + juce::String (final, 3) + " muestras de 48 kHz; " + juce::String ((juce::Time::getMillisecondCounterHiRes() - antes) / 1000.0, 1) + " s");
        }

    }

    // Cortes y cuadros perdidos: el desfase salta
    if (toca ("saltos"))
    {
        const auto hora = habla (1000.0, 16000.0, 77);
        Master m (audio (hora, 16000.0));
        for (double salto : { 0.04, 0.0025, 8.0, -0.04 })
        {
            auto b = toma (hora, 16000.0, 2.5, 600.0, 16000.0);
            const auto resto = toma (hora, 16000.0, 2.5 + 400.0 + salto, 500.0, 16000.0);
            b.resize (400 * 16000);
            b.insert (b.end(), resto.begin(), resto.end());
            const auto r = m.find (audio (b, 16000.0));
            ver (r.why == Why::jumps && r.jumps.size() == 1 && std::abs (r.jumps[0].seconds - salto) < 0.0005 && std::abs (r.jumps[0].at - 400.0) < 30.0, ("salto de " + juce::String (salto * 1000.0, 1) + " ms a mitad: lo dice").toRawUTF8(),
                 di (r) + (r.jumps.empty() ? juce::String() : "; en " + juce::String (r.jumps[0].at, 1) + " s, de " + juce::String (r.jumps[0].seconds * 1000.0, 2) + " ms"));
        }
        {
            auto b = toma (hora, 16000.0, 2.5, 600.0, 16000.0, 100.0);
            const auto r = m.find (audio (b, 16000.0));
            ver (r.why == Why::ok && r.jumps.empty() && std::abs (r.driftPpm - 100.0) < 0.1, "deriva sin saltos: no se confunden", di (r));
        }
        int vueltas = 0;
        ver (m.find (audio (hora, 16000.0), {}, [&] (double) { return ++vueltas < 3; }).why == Why::cancelled, "se puede cancelar");
        ver (m.find (audio (toma (hora, 16000.0, 100.0, 20.0, 16000.0), 16000.0)).trust == Trust::high, "  y despues sigue sirviendo");
    }

    if (toca ("sesion")) sesion();

    std::printf ("       el peor error de los casos con desfase conocido: %.3f muestras\n", peor);
    return fallos;
}
