// Pruebas de marcadores de ciclo, anotaciones y exportacion (0.9.0): piezas, stems, nombres, formatos y cola.
#include "Tarjeta.h"
#include "engine/Exporter.h"
#include "engine/Markers.h"
#include "engine/Mp3.h"
#include "engine/Routing.h"
#include "engine/SessionTimecode.h"
#include "engine/Solo.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
/** Retrasa la senal 700 muestras y lo declara, como un limitador con anticipacion. */
struct RetrasoPlugin : te::Plugin
{
    explicit RetrasoPlugin (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~RetrasoPlugin() override                           { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebaretraso";
    static constexpr int muestras = 700;
    juce::String getName() const override               { return "Retraso"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Retraso"; }
    double getLatencySeconds() override                 { return muestras / sampleRate; }
    void initialise (const te::PluginInitialisationInfo&) override { for (auto& m : memoria) m.assign ((size_t) muestras, 0.0f); pos = 0; }
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext& rc) override
    {
        for (int i = 0; i < rc.bufferNumSamples; ++i)
        {
            for (int c = 0; c < juce::jmin (2, rc.destBuffer->getNumChannels()); ++c)
            {
                auto* d = rc.destBuffer->getWritePointer (c, rc.bufferStartSample);
                std::swap (d[i], memoria[(size_t) c][(size_t) pos]);
            }
            pos = (pos + 1) % muestras;
        }
    }
    std::array<std::vector<float>, 2> memoria;
    int pos = 0;
};

/** Ventana de progreso que se cancela en la tarea numero n. */
struct UiCancelable : UiPruebas
{
    int cancelarEn = -1, tareas = 0;
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
    {
        if (tareas++ != cancelarEn)
            UiPruebas::runTaskWithProgressBar (job);
    }
};

struct Leido
{
    juce::AudioBuffer<float> audio;
    double frecuencia = 0.0;
    int canales = 0, bits = 0;
    juce::StringPairArray datos;
    int muestras() const        { return audio.getNumSamples(); }
    float en (double t) const   { const int i = (int) (t * frecuencia); return i < muestras() ? audio.getSample (0, i) : -9.0f; }
};

Leido leer (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    Leido l;
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return l;
    l.audio.setSize (2, (int) r->lengthInSamples);
    r->read (&l.audio, 0, l.muestras(), 0, true, true);
    l.frecuencia = r->sampleRate;
    l.canales = (int) r->numChannels;
    l.bits = (int) r->bitsPerSample;
    l.datos = r->metadataValues;
    return l;
}

bool casi (double a, double b, double e)    { return std::abs (a - b) <= e; }
}

int pruebasExportar()
{
    auto uiPropia = std::make_unique<UiCancelable>();
    auto& ui = *uiPropia;
    te::Engine engine ("TxSound Studio Pruebas Exportar", std::move (uiPropia), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<RetrasoPlugin>();
    Solo::install();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-exportar") + "-" + juce::Uuid().toString());
    dir.createDirectory();
    const auto archivo = dir.getChildFile ("Cuñas de radio.txstudio");
    const auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };

    {
        auto edit = te::createEmptyEdit (engine, archivo);
        auto& e = *edit;
        for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
        e.getMasterVolumePlugin()->setVolumeDb (0.0f);
        SessionTc::setup (e, *tc::findRate ("25"), 25 * 3600 * 10);          // empieza en 10:00:00:00
        auto voz = TrackHelpers::addAudioTrack (e, false, "Voz"), mus = TrackHelpers::addAudioTrack (e, true, "Musica");
        auto vacia = TrackHelpers::addAudioTrack (e, false, "Sin nada");
        auto dialogo = Routing::addGroupTrack (e, u8 ("Diálogo"));
        auto eco = Routing::addFxTrack (e, "Eco");
        Routing::Output alGrupo { Routing::Output::Type::group, dialogo->itemID.toString(), dialogo->getName() };
        Routing::setOutput (*voz, alGrupo);
        Routing::addSend (*voz, *eco);
        // La voz, un pulso en cada segundo entero (2 muestras de ancho no: 100, para el muestreo a 44,1); la musica, continua
        voz->insertWaveClip ("voz", escribir (dir.getChildFile ("voz.wav"), 12.0, [] (double t) { return t - std::floor (t) < 0.02 ? 0.3f : 0.0f; }), { { seg (0), seg (12) }, {} }, false);
        mus->insertWaveClip ("mus", escribir (dir.getChildFile ("mus.wav"), 12.0, [] (double t) { return 0.1f * (float) std::sin (t * 2764.6); }), { { seg (0), seg (12) }, {} }, false);
        TrackHelpers::insertPluginAt (voz->pluginList, e.getPluginCache().createNewPlugin (RetrasoPlugin::xmlTypeName, {}), 0, false);

        // --- Marcadores
        auto m = Markers::add (e, 11.0);
        auto c2 = Markers::addCycle (e, 5.0, 7.5, u8 ("Cuña/larga"));
        auto c1 = Markers::addCycle (e, 1.0, 3.0);
        ver (Markers::getAll (e).size() == 3 && Markers::getCycles (e).size() == 2 && Markers::getCycles (e)[0] == c1, "marcadores de ciclo: en la lista general y en la suya, por orden");
        ver (c1->getName() == "Ciclo 1" && ! Markers::isCycle (*m) && Markers::isCycle (*c1) && cerca (Markers::endOf (*c1), 3.0), "de ciclo: nombre libre y final");
        Markers::rename (*c1, u8 ("Cuña corta"));
        Markers::setNote (*c1, u8 ("Falta el logotipo\nRevisar con el cliente  "));
        Markers::setNote (*m, "nota");
        ver (Markers::note (*c1) == u8 ("Falta el logotipo\nRevisar con el cliente"), "anotacion de varias lineas");
        e.getUndoManager().beginNewTransaction();
        Markers::setRange (*c1, 2.0, 3.5);
        ver (cerca (Markers::timeOf (*c1), 2.0) && cerca (Markers::endOf (*c1), 3.5), "de ciclo: se ajustan inicio y final");
        e.getUndoManager().undo();
        ver (cerca (Markers::timeOf (*c1), 1.0) && cerca (Markers::endOf (*c1), 3.0), "y se deshace de una vez");
        e.tempoSequence.getTempos()[0]->setBpm (71.0);
        ver (cerca (Markers::timeOf (*c2), 5.0) && cerca (Markers::endOf (*c2), 7.5), "de ciclo: no se mueve al cambiar el tempo", juce::String (Markers::endOf (*c2), 6));
        ver (Markers::colour (*c1).isTransparent(), "marcadores: sin color propio de entrada");
        e.getUndoManager().beginNewTransaction();
        Markers::setColour (*c1, juce::Colour (0xff4caf6a));
        ver (Markers::colour (*c1) == juce::Colour (0xff4caf6a) && Markers::colour (*c2).isTransparent(), "color propio de un marcador");
        e.getUndoManager().undo();
        ver (Markers::colour (*c1).isTransparent(), "y se deshace");
        Markers::setColour (*c2, juce::Colour (0xffd86fc0));
        Markers::setColour (*c2, {});
        ver (Markers::colour (*c2).isTransparent(), "volver al de siempre");
        Markers::goTo (*c2);
        ver (cerca (e.getTransport().getPosition().inSeconds(), 5.0) && cerca (e.getTransport().getLoopRange().getEnd().inSeconds(), 7.5), "ir a uno de ciclo pone ahi la zona de ciclo");

        // --- Nombres
        const juce::String modelo = "{sesion} - {pieza} - {canal}";
        ver (Exporter::fileName (modelo, "S", {}, {}, 1) == "S" && Exporter::fileName (modelo, "S", "P", {}, 1) == "S - P"
                 && Exporter::fileName (modelo, "S", {}, "C", 1) == "S - C", "nombres: lo vacio no deja guiones");
        ver (Exporter::fileName ("{n} {pieza}", "S", "a/b: c?", {}, 3) == "03 a-b- c", "nombres: numero y caracteres no validos", Exporter::fileName ("{n} {pieza}", "S", "a/b: c?", {}, 3));
        ver (Exporter::fileName ("{pieza}", "S", {}, {}, 1).isNotEmpty(), "nombres: nunca vacio");

        // --- Stems
        const auto st = Exporter::stems (e);
        ver (st.size() == 4 && st.contains (dialogo) && st.contains (mus) && st.contains (eco) && ! st.contains (voz), "stems: lo que va directo al master");

        // --- Dos piezas de golpe: mezcla, voz y stems
        Exporter::Job j;
        j.what = Exporter::What::cycles;
        j.cycles = { c1->itemID, c2->itemID };
        j.tracks = { voz->itemID, mus->itemID, vacia->itemID, dialogo->itemID, eco->itemID };
        j.folder = dir.getChildFile ("Entrega");
        j.format.bits = 32;
        const auto antes = Exporter::preview (e, j);
        auto r = Exporter::run (e, j);
        ver (r.ok && r.files.size() == 10, "dos piezas, cinco archivos de cada una", juce::String (r.files.size()) + " " + r.error);
        ver (r.warnings.size() == 1 && r.warnings[0].contains ("Sin nada"), "avisa de la pista vacia", r.warnings.joinIntoString (" / "));
        ver (antes.contains (r.files[0].file.getFileName()) && r.files[0].file.getFileName() == u8 ("Cuñas de radio - Cuña corta - Mezcla.wav"), "nombres por marcador", r.files[0].file.getFileName());
        ver (j.folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 10, "no queda nada temporal en la carpeta");

        auto de = [&] (int pieza, const juce::String& canal)
        {
            for (size_t i = 0; i < r.files.size(); ++i)
                if ((int) i / 5 == pieza && r.files[i].channel == canal) return leer (r.files[i].file);
            return Leido();
        };

        for (int p = 0; p < 2; ++p)
        {
            const auto mez = de (p, {}), v = de (p, "Voz"), mu = de (p, "Musica"), d = de (p, u8 ("Diálogo")), ec = de (p, "Eco");
            const int n = p == 0 ? 96000 : 120000;
            ver (mez.muestras() == n && v.muestras() == n && mu.muestras() == n && d.muestras() == n && ec.muestras() == n,
                 p == 0 ? "pieza 1: todos duran lo mismo, a la muestra" : "pieza 2: todos duran lo mismo, a la muestra", juce::String (mez.muestras()));
            double peor = 0.0;
            for (int i = 0; i < juce::jmin (n, mez.muestras(), ec.muestras()); ++i)
                peor = juce::jmax (peor, (double) std::abs (mez.audio.getSample (0, i) - mu.audio.getSample (0, i) - d.audio.getSample (0, i) - ec.audio.getSample (0, i)));
            ver (n == mez.muestras() && peor < 1.0e-5, "los stems sumados son la mezcla", juce::String (peor, 7));
            auto salto = [] (const Leido& l) { for (int i = 40000; i < 60000; ++i) if (std::abs (l.audio.getSample (0, i) - l.audio.getSample (0, i - 1)) > 0.1f) return i; return -1; };

            ver (salto (mez) == 48000 && salto (v) == 48000 && salto (d) == 48000 && salto (ec) == 48000, "un plugin con retraso: todo sigue en su muestra", juce::String (salto (mez)) + " " + juce::String (salto (v)));
            const float nivel = v.en (p == 0 ? 0.01 : 1.01);
            ver (nivel > 0.05f && v.en (p == 0 ? 0.03 : 1.03) == 0.0f && v.en (0.7) == 0.0f, "la voz sale sola", juce::String (nivel));
        }

        {
            // La musica, sin inserts y a 0 dB: identica al archivo original
            const auto mu = de (0, "Musica"), v = de (0, "Voz"), original = leer (dir.getChildFile ("mus.wav"));
            double peor = 0.0;
            for (int i = 0; i < 96000; ++i) peor = juce::jmax (peor, (double) std::abs (mu.audio.getSample (0, i) - original.audio.getSample (0, 48000 + i)));
            ver (peor < 1.0e-6, "una pista sin tocar sale identica al original", juce::String (peor, 8));
            const auto ref = v.datos.getValue (juce::WavAudioFormat::bwavTimeReference, "0").getLargeIntValue();
            ver (ref == (juce::int64) 36001 * 48000, "el WAV lleva su timecode (10:00:01:00)", juce::String (ref));
            auto origen = SessionTc::fileOriginSeconds (r.files[0].file);
            ver (origen && cerca (*origen, 36001.0), "y Studio lo lee al importarlo");
        }

        {
            // Dividir por un punto que no cae en una muestra entera no cambia ni una muestra
            auto clip = dynamic_cast<te::WaveAudioClip*> (mus->getClips().getFirst());
            mus->splitClip (*clip, seg (1.2345678));
            Exporter::Job d;
            d.what = Exporter::What::range;
            d.end = 3.0;
            d.mix = false;
            d.tracks = { mus->itemID };
            d.format.bits = 32;
            d.folder = dir.getChildFile ("Dividido");
            const auto rd = Exporter::run (e, d);
            const auto dividido = rd.ok ? leer (rd.files[0].file) : Leido(), original = leer (dir.getChildFile ("mus.wav"));
            double peor = dividido.muestras() == 144000 && mus->getClips().size() == 2 ? 0.0 : 9.0;
            for (int i = 0; i < dividido.muestras(); ++i) peor = juce::jmax (peor, (double) std::abs (dividido.audio.getSample (0, i) - original.audio.getSample (0, i)));
            ver (peor < 1.0e-6, "un clip dividido suena igual que entero", juce::String (peor, 8));
        }

        // --- Fader y mute: se exporta lo que suena
        voz->getVolumePlugin()->setVolumeDb (-6.0f);
        j.cycles = { c1->itemID };
        j.tracks = { voz->itemID };
        j.mix = false;
        auto r2 = Exporter::run (e, j);
        const auto bajada = r2.files.size() == 1 ? leer (r2.files[0].file).en (0.01) : -1.0f;
        ver (r2.ok && casi (bajada / de (0, "Voz").en (0.01), 0.501, 0.005), "solo una pista, con su fader", juce::String (bajada));
        ver (r2.files.size() == 1 && r2.files[0].file.getFileName().endsWith ("Voz (2).wav"), "no se sustituye lo que ya existe", r2.files.empty() ? juce::String() : r2.files[0].file.getFileName());
        voz->getVolumePlugin()->setVolumeDb (0.0f);
        j.replace = true;
        r2 = Exporter::run (e, j);
        ver (r2.ok && r2.files[0].file.getFileName().endsWith ("Voz.wav") && casi (leer (r2.files[0].file).en (0.01), de (0, "Voz").en (0.01), 0.001), "salvo que se pida sustituir");

        // --- Formatos
        struct Caso { Exporter::Format f; const char* ext; int bits; };
        for (const auto& c : { Caso { { Exporter::Type::wav, 16, 44100.0, true }, ".wav", 16 }, { { Exporter::Type::wav, 24, 96000.0, false }, ".wav", 24 }, { { Exporter::Type::aiff, 24, 48000.0, false }, ".aif", 24 },
                               { { Exporter::Type::flac, 24, 48000.0, true }, ".flac", 24 }, { { Exporter::Type::flac, 16, 44100.0, false }, ".flac", 16 }, { { Exporter::Type::ogg, 32, 48000.0, false }, ".ogg", 32 } })
        {
            Exporter::Job f;
            f.what = Exporter::What::range;
            f.start = 1.0;
            f.end = 3.0;
            f.folder = dir.getChildFile ("Formatos");
            f.format = c.f;
            const auto rf = Exporter::run (e, f);
            const auto l = rf.ok ? leer (rf.files[0].file) : Leido();
            const auto pico = l.muestras() > 0 ? l.audio.getMagnitude (0, l.muestras()) : 0.0f;
            ver (rf.ok && rf.files[0].file.getFileExtension() == c.ext && l.frecuencia == c.f.rate && l.canales == (c.f.mono ? 1 : 2) && (l.bits == c.bits || c.f.type == Exporter::Type::ogg)
                     && std::abs (l.muestras() - 2 * (int) c.f.rate) <= (c.f.type == Exporter::Type::ogg ? 2048 : 0) && casi (pico, rf.files[0].truePeak > -99.0f ? leer (r.files[0].file).audio.getMagnitude (0, 96000) : -1.0, 0.03),
                 ("formato " + Exporter::describe (c.f)).toRawUTF8(), rf.error + juce::String (l.muestras()) + " " + juce::String (l.canales) + "c " + juce::String (l.bits) + "b pico " + juce::String (pico, 3));
        }

        // --- Sonoridad: solo la mezcla
        Exporter::Job s;
        s.folder = dir.getChildFile ("Sonoridad");
        s.tracks = { mus->itemID };
        s.level = Exporter::Level::loudness;
        s.lufs = -23.0f;
        r2 = Exporter::run (e, s);
        ver (r2.ok && r2.files.size() == 2 && casi (r2.files[0].lufs, -23.0, 0.2), "toda la sesion, mezcla a -23 LUFS", r2.files.empty() ? r2.error : juce::String (r2.files[0].lufs, 2));
        ver (r2.ok && casi (r2.files[0].seconds, 12.0, 1.0e-6), "la sesion acaba en el ultimo clip, no en un marcador", r2.files.empty() ? r2.error : juce::String (r2.files[0].seconds));
        ver (r2.ok && casi (leer (r2.files[1].file).audio.getMagnitude (24000, 48000), de (0, "Musica").audio.getMagnitude (24000, 48000), 0.0005), "y las pistas, con su nivel");
        s.lufs = -3.0f;
        r2 = Exporter::run (e, s);
        ver (r2.ok && r2.files[0].limitedByPeak && r2.files[0].truePeak <= -0.9f, "el techo de pico real manda", r2.files.empty() ? r2.error : juce::String (r2.files[0].truePeak, 2));
        if (r2.ok)
        {
            // Avisa y no limita: es la misma forma de onda, con ganancia
            const auto& f0 = r2.files[0];
            const auto n = Exporter::notes (s, f0);
            ver (n.size() == 1 && n[0].contains ("No llega a -3.0 LUFS") && casi (f0.lufs + f0.missingDb, -3.0, 0.1), "nivel: si no llega sin pasar del techo, avisa y dice cuanto falta", n.joinIntoString (" | ") + " " + juce::String (f0.missingDb, 2));
            Exporter::Job plano = s;
            plano.level = Exporter::Level::none;
            plano.tracks.clear();
            plano.format.bits = 32;
            plano.pattern = "plano";
            const auto r0 = Exporter::run (e, plano);
            Exporter::Job alto = plano;
            alto.level = Exporter::Level::loudness;
            alto.pattern = "alto";
            const auto r1 = Exporter::run (e, alto);
            double peor = 9.0;
            if (r0.ok && r1.ok)
            {
                const auto a = leer (r0.files[0].file), b = leer (r1.files[0].file);
                const float g = juce::Decibels::decibelsToGain (r1.files[0].gainDb);
                peor = a.muestras() == b.muestras() ? 0.0 : 9.0;
                for (int i = 0; peor < 1.0 && i < a.muestras(); ++i) peor = juce::jmax (peor, (double) std::abs (a.audio.getSample (0, i) * g - b.audio.getSample (0, i)));
                ver (r0.files[0].gainDb == 0.0f && Exporter::notes (plano, r0.files[0]).isEmpty() && r0.files[0].measured, "nivel: sin normalizar, sale como suena y sin avisos");
            }
            ver (peor < 1.0e-5, "nivel: no se limita nada, solo ganancia", juce::String (peor, 7));

            // Solo pico: al techo, hacia arriba o hacia abajo, y sin una palabra de sonoridad
            for (float techo : { -1.0f, -9.0f })
            {
                Exporter::Job p = plano;
                p.level = Exporter::Level::peak;
                p.truePeak = techo;
                p.lufs = -23.0f;
                p.format.bits = 24;
                p.pattern = "pico";
                const auto rp = Exporter::run (e, p);
                ver (rp.ok && casi (rp.files[0].truePeak, techo, 0.05) && Exporter::notes (p, rp.files[0]).isEmpty() && ! rp.files[0].limitedByPeak, "nivel: solo pico, justo al techo y sin avisos de sonoridad",
                     rp.files.empty() ? rp.error : juce::String (rp.files[0].truePeak, 3) + Exporter::notes (p, rp.files[0]).joinIntoString (" | "));
                ver (Exporter::describe (e, p).contains ("dBTP") && ! Exporter::describe (e, p).contains ("LUFS"), "nivel: y asi se ve en la cola", Exporter::describe (e, p));
            }

            // MP3: se mide ya descodificado; avisa solo por encima de 0 dBTP y no toca el nivel
            ver (Mp3::available(), "MP3: se puede crear");
            Exporter::Job m = plano;
            m.level = Exporter::Level::peak;
            m.format.type = Exporter::Type::mp3;
            m.format.rate = 96000.0;
            m.pattern = "comprimido";
            const auto rm = Exporter::run (e, m);
            const auto textoM = rm.files.empty() ? rm.error : juce::String (rm.files[0].truePeak, 2) + " dBTP " + juce::String (rm.files[0].lufs, 2) + " LUFS " + Exporter::notes (m, rm.files[0]).joinIntoString (" | ");
            std::printf ("mp3 a -1: %s\n", textoM.toRawUTF8());
            ver (rm.ok && rm.files[0].file.hasFileExtension ("mp3") && rm.files[0].measured && casi (rm.files[0].truePeak, -1.0, 0.95) && Exporter::notes (m, rm.files[0]).isEmpty(), "MP3: con techo de -1, mide el pico descodificado y no avisa", textoM);
            if (rm.ok)
            {
                double hz = 0.0; juce::int64 total = 0; int canales = 0;
                ver (Mp3::decode (rm.files[0].file, [&] (double f, int c) { hz = f; canales = c; }, [&] (juce::AudioBuffer<float>&, int n) { total += n; }) && hz == 48000.0 && canales == 2
                         && std::abs (total - (juce::int64) std::llround (rm.files[0].seconds * 48000.0)) <= 1152, "MP3: a 48 kHz como mucho y con su duracion", juce::String (hz) + " " + juce::String (total));
                ver (casi (rm.files[0].gainDb, -1.0 - r0.files[0].truePeak, 0.1), "MP3: con la misma ganancia que tendria el WAV", juce::String (rm.files[0].gainDb, 2));
            }
            m.level = Exporter::Level::none;
            m.pattern = "pasado";
            m.format.kbps = 192;
            if (auto mv = e.getMasterVolumePlugin())
            {
                const float antes = mv->getVolumeDb();
                mv->setVolumeDb (antes + 1.5f - r0.files[0].truePeak);
                const auto rx = Exporter::run (e, m);
                mv->setVolumeDb (antes);
                const auto avisos = rx.files.empty() ? juce::StringArray (rx.error) : Exporter::notes (m, rx.files[0]);
                ver (rx.ok && rx.files[0].truePeak > 0.5f && rx.files[0].gainDb == 0.0f && avisos.size() == 1 && avisos[0].contains ("pasa de 0 dBTP"), "MP3: por encima de 0 dBTP avisa, y no cambia el nivel",
                     (rx.files.empty() ? juce::String() : juce::String (rx.files[0].truePeak, 2) + " ") + avisos.joinIntoString (" | "));
            }
            {
                // El limite exacto, sin depender del codificador
                Exporter::FileResult f;
                f.measured = true;
                for (auto [pico, avisa] : { std::pair (-1.0f, false), { -0.4f, false }, { -0.01f, false }, { 0.0f, false }, { 0.1f, true } })
                {
                    f.truePeak = pico;
                    ver (Exporter::notes (m, f).isEmpty() == ! avisa, "MP3: entre -1 y 0 es correcto; por encima, avisa", juce::String (pico, 2));
                }
            }
            for (auto& l : Templates::loudness())
                if (juce::String::fromUTF8 (l.name).contains ("R128")) ver (l.lufs == -23.0f, "EBU R128 sigue en -23 LUFS");
        }

        // --- Cancelar
        for (int cuando : { 0, 1 })
        {
            Exporter::Job c;
            c.folder = dir.getChildFile ("Cancelado");
            c.tracks = { voz->itemID };
            ui.tareas = 0;
            ui.cancelarEn = cuando;
            const auto rc = Exporter::run (e, c);
            ui.cancelarEn = -1;
            ver (rc.cancelled && ! rc.ok && rc.files.empty() && c.folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0,
                 cuando == 0 ? "cancelar durante el render: no queda nada" : "cancelar al guardar: no queda nada", rc.error);
        }

        // --- El disco se llena justo al final: se dice, y no queda un archivo cortado que parezca bueno
        for (auto tipo : { Exporter::Type::wav, Exporter::Type::aiff, Exporter::Type::flac, Exporter::Type::ogg, Exporter::Type::mp3 })
        {
            if (tipo == Exporter::Type::mp3 && ! Mp3::available()) continue;
            Exporter::Job c;
            c.folder = dir.getChildFile ("Lleno");
            c.format.type = tipo;
            const auto entero = Exporter::run (e, c);
            const auto cuanto = entero.files.empty() ? 0 : entero.files[0].file.getSize();
            c.folder.deleteRecursively();
            Exporter::diskFullAtForTests = cuanto - 20;
            const auto r = Exporter::run (e, c);
            Exporter::diskFullAtForTests = -1;
            ver (entero.ok && cuanto > 1000 && ! r.ok && ! r.cancelled && r.error.contains ("sitio en el disco") && r.files.empty() && c.folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0,
                 ("disco lleno al final, " + Exporter::extension (c.format) + ": lo dice y no deja nada").toRawUTF8(), juce::String (cuanto) + " " + r.error);
        }

        // --- La cola
        j.cycles = { c1->itemID, c2->itemID };
        j.replace = false;
        j.format = { Exporter::Type::flac, 24, 44100.0, true };
        j.level = Exporter::Level::loudness;
        j.lufs = -19.5f;
        Exporter::addToQueue (e, j);
        s.folder = dir.getChildFile ("Fuera");
        Exporter::addToQueue (e, s);
        Exporter::setLast (e, s);
        auto q = Exporter::queue (e);
        ver (q.size() == 2 && q[0].id.isNotEmpty() && q[0].id != q[1].id && Exporter::describe (e, q[0]).contains (u8 ("Cuña corta")), "cola: dos trabajos", q.empty() ? juce::String() : Exporter::describe (e, q[0]));
        Markers::rename (*c1, "Otra");
        ver (Exporter::pieces (e, q[0])[0].name == "Otra", "un trabajo en cola sigue a su marcador");
        Markers::remove (*c2);
        ver (Exporter::pieces (e, q[0]).size() == 1, "y si se borra, esa pieza no sale");
        te::EditFileOperations (e).save (false, true, false);
    }

    {
        auto edit = te::loadEditFromFile (engine, archivo);
        auto& e = *edit;
        auto ciclos = Markers::getCycles (e);
        ver (ciclos.size() == 1 && Markers::note (*ciclos[0]).startsWith ("Falta") && cerca (Markers::endOf (*ciclos[0]), 3.0), "los marcadores de ciclo y sus anotaciones se guardan");
        auto q = Exporter::queue (e);
        ver (q.size() == 2 && q[0].folder == dir.getChildFile ("Entrega") && q[0].format.type == Exporter::Type::flac && q[0].format.mono && casi (q[0].lufs, -19.5, 0.001) && q[0].level == Exporter::Level::loudness
                 && q[0].cycles.size() == 2 && q[0].tracks.size() == 1 && ! q[0].mix, "la cola se guarda con la sesion");
        ver (Exporter::last (e) && Exporter::last (e)->folder.getFileName() == "Fuera", "y lo ultimo elegido");
        const auto r = Exporter::run (e, q[0]);
        ver (r.ok && r.files.size() == 1 && r.files[0].file.getFileName().contains ("Otra - Voz"), "un trabajo guardado se exporta al volver a abrir", r.error);
        Exporter::removeFromQueue (e, q[0].id);
        ver (Exporter::queue (e).size() == 1, "quitar de la cola");
        ver (SessionTc::change (e, *tc::findRate ("25"), 25 * 3600 * 9, true).wasOk() && cerca (Markers::endOf (*ciclos[0]) - Markers::timeOf (*ciclos[0]), 2.0) && cerca (Markers::timeOf (*ciclos[0]), 3601.0),
             "cambiar el inicio de TC mueve el marcador de ciclo entero");
    }

    te::txsTrackAudibility = nullptr;
    dir.deleteRecursively();
    return fallos;
}
