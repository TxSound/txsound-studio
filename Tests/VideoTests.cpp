// Pruebas del video de la sesion (S3) con un video sintetico: cada cuadro lleva su numero en el color.
#include "Tarjeta.h"
#include "engine/SessionTimecode.h"
#include "engine/Video.h"
#include "engine/VideoFile.h"

using namespace txs;

namespace
{
struct Sintetico : Video::Source
{
    explicit Sintetico (int ms = 0) : espera (ms)
    {
        i.width = i.height = 4;
        i.frames = 500;
        i.startTc = "10:00:05:00";
    }

    const Video::Info& info() const override { return i; }

    juce::Image frame (std::int64_t n) override
    {
        juce::Thread::sleep (espera);
        juce::Image m (juce::Image::RGB, 4, 4, true, juce::SoftwareImageType());
        m.clear (m.getBounds(), juce::Colour ((juce::uint8) (n >> 8), (juce::uint8) (n & 255), (juce::uint8) 0));
        return m;
    }

    Video::Info i;
    int espera;
};

std::int64_t numero (const juce::Image& m)
{
    if (m.isNull()) return -1;
    const auto c = m.getPixelAt (1, 1);
    return c.getRed() * 256 + c.getGreen();
}

/** Espera a que el cuadro pedido este listo. */
Video::Player::Frame esperar (Video::Player& p, std::int64_t n, bool sonando = false)
{
    Video::Player::Frame f;
    for (int i = 0; i < 400; ++i)
    {
        f = p.get (n, sonando);
        if (f.index == n) break;
        juce::Thread::sleep (5);
    }
    return f;
}
}

int pruebasVideo()
{
    te::Engine engine ("TxSound Studio Pruebas Video", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txstudio-pruebas-video", {});
    dir.createDirectory();

    // --- Que cuadro toca
    Video::Info i;
    ver (Video::frameAt (0.0, i) == 0 && Video::frameAt (0.0399, i) == 0 && Video::frameAt (0.04, i) == 1 && Video::frameAt (-0.001, i) == -1, "a 25 fps cambia justo cada 40 ms");
    bool exactos = true;
    for (auto [num, den] : { std::pair<std::int64_t, std::int64_t> (25, 1), { 30000, 1001 }, { 24000, 1001 }, { 50, 1 } })
    {
        i.fpsNum = num; i.fpsDen = den;
        for (std::int64_t n : { 1ll, 999ll, 90000ll, 2589407ll }) exactos = exactos && Video::frameAt ((double) n * den / num, i) == n && Video::frameAt ((double) n * den / num - 1.0 / 48000.0, i) == n - 1;
    }
    ver (exactos, "al inicio exacto de un cuadro, ese; una muestra antes, el anterior (23,976 a 50 fps, hasta 24 h)");

    // --- Reproductor
    {
        Video::Player p;
        ver (! p.isOpen() && p.get (0, false).image.isNull(), "sin video no hay imagen");
        p.open (std::make_unique<Sintetico>());
        auto f = esperar (p, 137);
        ver (f.index == 137 && numero (f.image) == 137, "parado en un cuadro, se ve ese");
        ver (p.get (-1, false).image.isNull() && p.get (500, false).image.isNull() && numero (esperar (p, 499).image) == 499, "fuera del video, nada; el ultimo cuadro si");

        esperar (p, 200, true);
        juce::Thread::sleep (200);
        bool listos = true;
        for (std::int64_t n = 201; n <= 200 + Video::Player::ahead; ++n) listos = listos && p.get (n, true).index == n;
        ver (listos, "reproduciendo, los siguientes ya estan listos");

        p.open (std::make_unique<Sintetico> (30));
        const auto antes = juce::Time::getMillisecondCounterHiRes();
        bool adelantado = false;
        for (std::int64_t n = 0; n < 60; ++n)
        {
            const auto c = p.get (n, true);
            adelantado = adelantado || c.index > n || (c.index >= 0 && numero (c.image) != c.index);
            juce::Thread::sleep (2);
        }
        ver (! adelantado, "si no da tiempo, se ve uno anterior, nunca uno posterior");
        ver (juce::Time::getMillisecondCounterHiRes() - antes < 1500.0, "pedir cuadros no espera al decodificador");
        p.open (nullptr);
        ver (! p.isOpen() && p.get (3, false).image.isNull(), "cerrar el video");
    }

    // --- En la sesion
    {
        const auto sesion = dir.getChildFile ("Video.txstudio");
        auto edit = te::createEmptyEdit (engine, sesion);
        auto& e = *edit;
        SessionTc::setup (e, tc::defaultRate(), 25 * 3600 * 10);
        const auto video = dir.getChildFile ("Video").getChildFile ("spot.mov");
        ver (Video::file (e) == juce::File(), "sesion sin video");
        const auto origen = Video::originStart (e, Sintetico().info());
        ver (origen && cerca (*origen, 5.0), "TC de origen 10:00:05:00 en una sesion que empieza a las 10 h: segundo 5");
        ver (! Video::originStart (e, {}), "sin TC de origen no se inventa ninguno");

        e.getUndoManager().beginNewTransaction();
        Video::set (e, video, *origen);
        ver (Video::file (e) == video && ! juce::File::isAbsolutePath (e.state["txVideoFile"].toString()), "dentro de la sesion se guarda con ruta relativa");
        const auto inicioAntes = SessionTc::startText (e);
        SessionTc::change (e, tc::defaultRate(), 25 * (3600 * 10 - 2), true);
        ver (cerca (Video::start (e), 7.0), "al cambiar el inicio de la sesion, el video conserva su TC");
        e.getUndoManager().undo();
        ver (cerca (Video::start (e), 5.0) && SessionTc::startText (e) == inicioAntes, "deshacerlo devuelve el video y el inicio de la sesion", SessionTc::startText (e));
        e.getUndoManager().redo();
        te::EditFileOperations (e).save (true, true, false);
        auto otra = te::loadEditFromFile (engine, sesion);
        ver (otra != nullptr && Video::file (*otra) == video && cerca (Video::start (*otra), 7.0), "se guarda con la sesion");
        e.getUndoManager().beginNewTransaction();
        Video::remove (e);
        ver (Video::file (e) == juce::File(), "quitar el video");
        e.getUndoManager().undo();
        ver (Video::file (e) == video && cerca (Video::start (e), 7.0), "deshacer lo devuelve a su sitio");
        e.getTransport().setPosition (seg (3.2));
        ver (cerca (Video::audibleTime (e), 3.2), "en parada, la imagen es la del cursor");
    }

   #if TXS_FFMPEG
    // --- Archivos reales, con FFmpeg. Cada cuadro lleva su numero en diez franjas; TC 10:00:05:00; tono desde el segundo 2
    {
        auto franjas = [] (const juce::Image& m)
        {
            if (m.isNull()) return -1;
            int n = 0;
            for (int b = 0; b < 10; ++b) if (m.getPixelAt ((int) ((b + 0.5) * m.getWidth() / 10.0), m.getHeight() / 2).getBrightness() > 0.5f) n |= 1 << b;
            return n;
        };
        auto todos = [&] (const juce::File& f)
        {
            juce::String error;
            auto s = VideoFile::open (f, error);
            if (s == nullptr) return error + " (no abre)";
            for (int k : { 0, 1, 2, 3, 40, 41, 99, 98, 50, 7, 0, 49, 51 }) if (franjas (s->frame (k)) != k) return "cuadro " + juce::String (k) + " = " + juce::String (franjas (s->frame (k)));
            return juce::String();
        };

        // Carpeta con acentos: FFmpeg recibe la ruta en UTF-8
        const auto carpeta = dir.getChildFile (juce::String::fromUTF8 ("Sesi\xc3\xb3n \xc3\xb1"));
        carpeta.createDirectory();
        const auto original = carpeta.getChildFile (juce::String::fromUTF8 ("v\xc3\xad" "deo.mov"));
        juce::File (juce::String::fromUTF8 (TXS_TEST_DATA)).getChildFile ("numerado.mov").copyFileTo (original);

        ver (VideoFile::libraryInfo().contains ("LGPL"), "FFmpeg es la version LGPL", VideoFile::libraryInfo());
        ver (VideoFile::isVideo (original) && ! VideoFile::isVideo (dir.getChildFile ("a.wav")), "distingue video de audio");
        juce::String error;
        auto s = VideoFile::open (original, error);
        ver (s != nullptr, "abre el video", error);

        if (s != nullptr)
        {
            const auto i = s->info();
            ver (i.width == 320 && i.height == 180 && i.frames == 100 && i.fpsNum == 25 && i.fpsDen == 1 && ! i.intra && i.audioChannels == 2, "medidas, duracion, velocidad y audio");
            ver (i.startTc == "10:00:05:00", "TC de origen del archivo", i.startTc);
            ver (todos (original).isEmpty(), "cada cuadro es el suyo, seguido y a saltos", todos (original));
        }

        juce::Array<juce::File> audio;
        const auto r1 = VideoFile::extractAudio (original, carpeta.getChildFile ("Audio"), audio, {});
        double tono = -1.0;
        if (audio.size() == 1)
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatReader> l (wav.createReaderFor (audio[0].createInputStream().release(), true));
            juce::AudioBuffer<float> b (2, l != nullptr ? (int) l->lengthInSamples : 0);
            if (l != nullptr) l->read (&b, 0, b.getNumSamples(), 0, true, true);
            for (int k = 0; k < b.getNumSamples() && tono < 0; ++k) if (std::abs (b.getSample (1, k)) > 0.05f) tono = k / 48000.0;
        }
        ver (r1.wasOk() && std::abs (tono - 2.0) < 0.003, "el audio, en un WAV y en sincronia", r1.getErrorMessage() + " " + juce::String (tono, 4));

        const auto copia = carpeta.getChildFile ("copia.mov");
        const auto r2 = VideoFile::convertToIntra (original, copia, {});
        auto c = VideoFile::open (copia, error);
        ver (r2.wasOk() && c != nullptr && c->info().intra && c->info().frames == 100 && c->info().startTc == "10:00:05:00", "convertido: cuadros completos, los mismos y con su TC", r2.getErrorMessage());
        ver (todos (copia).isEmpty(), "convertido: cada cuadro es el suyo", todos (copia));
        c.reset();
        const auto r3 = VideoFile::convertToIntra (original, carpeta.getChildFile ("no.mov"), [] (double p) { return p < 0.3; });
        ver (r3.failed() && carpeta.findChildFiles (juce::File::findFiles, false, "no*").isEmpty(), "cancelar no deja un video a medias");
        const auto roto = carpeta.getChildFile ("roto.mp4");
        roto.replaceWithText ("esto no es un video");
        ver (VideoFile::open (roto, error) == nullptr && error.isNotEmpty(), "un archivo que no es video: lo dice");
    }
   #endif

    dir.deleteRecursively();
    return fallos;
}
