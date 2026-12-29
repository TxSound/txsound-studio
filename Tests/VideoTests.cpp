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
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-video") + "-" + juce::Uuid().toString());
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
        p.openLater ([] (juce::String&) { juce::Thread::sleep (150); return std::make_unique<Sintetico>(); });
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        p.get (42, false);
        ver (juce::Time::getMillisecondCounterHiRes() - t0 < 50.0 && ! p.isOpen(), "abrir un archivo lento no para la interfaz");
        ver (numero (esperar (p, 42).image) == 42, "y al abrirse da el cuadro pedido");
        p.openLater ([] (juce::String& error) -> std::unique_ptr<Video::Source> { error = "no"; return {}; });
        for (int k = 0; k < 100 && p.error().isEmpty(); ++k) juce::Thread::sleep (5);
        ver (p.error() == "no" && p.get (0, false).image.isNull(), "si no se puede abrir, dice por que");
        p.open (std::unique_ptr<Video::Source>());
        ver (! p.isOpen() && p.get (3, false).image.isNull(), "cerrar el video");
    }

    // --- En la sesion
    {
        const auto sesion = dir.getChildFile ("Video.txstudio");
        auto edit = te::createEmptyEdit (engine, sesion);
        auto& e = *edit;
        SessionTc::setup (e, tc::defaultRate(), 25 * 3600 * 10);
        const auto video = dir.getChildFile ("Video").getChildFile ("spot.mov");
        ver (Video::clips (e).isEmpty() && ! Video::isTrackShown (e), "sesion sin video: sin pista");
        const auto origen = Video::originStart (e, Sintetico().info());
        ver (origen && cerca (*origen, 5.0), "TC de origen 10:00:05:00 en una sesion que empieza a las 10 h: segundo 5");
        ver (! Video::originStart (e, {}), "sin TC de origen no se inventa ninguno");

        e.getUndoManager().beginNewTransaction();
        const auto datos = Sintetico().info();      // 500 cuadros a 25: 20 s
        auto c = Video::add (e, video, datos, *origen);
        ver (Video::fileOf (e, c) == video && ! juce::File::isAbsolutePath (c.state["file"].toString()), "dentro de la sesion se guarda con ruta relativa");
        ver (Video::isTrackShown (e) && cerca (c.length(), 20.0) && c.name() == "spot", "el primer clip hace aparecer la pista");
        const auto inicioAntes = SessionTc::startText (e);
        SessionTc::change (e, tc::defaultRate(), 25 * (3600 * 10 - 2), true);
        ver (cerca (c.start(), 7.0), "al cambiar el inicio de la sesion, el video conserva su TC");
        e.getUndoManager().undo();
        ver (cerca (c.start(), 5.0) && SessionTc::startText (e) == inicioAntes, "deshacerlo devuelve el video y el inicio de la sesion", SessionTc::startText (e));
        e.getUndoManager().redo();

        // Recortar: lo de dentro no se mueve de su sitio
        e.getUndoManager().beginNewTransaction();
        ver (c.frameAt (10.0) == 75, "el cuadro que toca", juce::String (c.frameAt (10.0)));
        Video::trimStart (e, c, 9.0);
        ver (cerca (c.start(), 9.0) && cerca (c.offset(), 2.0) && cerca (c.end(), 27.0) && c.frameAt (10.0) == 75, "recortar el principio");
        Video::trimStart (e, c, 1.0);
        ver (cerca (c.start(), 7.0) && c.offset() == 0.0 && cerca (c.length(), 20.0), "no se alarga mas alla del principio del archivo");
        Video::trimEnd (e, c, 100.0);
        ver (cerca (c.end(), 27.0), "ni mas alla del final");
        Video::trimEnd (e, c, 0.0);
        ver (cerca (c.length(), 0.04), "como poco, un cuadro");
        Video::trimEnd (e, c, 27.0);

        // Dividir, y las versiones que se tapan
        auto derecha = Video::split (e, c, 17.0);
        ver (derecha.isValid() && cerca (c.end(), 17.0) && cerca (derecha.start(), 17.0) && derecha.frameAt (17.0) == 250 && derecha.id() != c.id(), "dividir: la derecha sigue donde iba");
        ver (! Video::split (e, c, 17.0).isValid() && ! Video::split (e, c, 7.0).isValid(), "en un borde no se divide");
        auto v2 = Video::add (e, dir.getChildFile ("v2.mov"), datos, 10.0);
        ver (Video::clipAt (e, 12.0) == v2 && Video::clipAt (e, 8.0) == c && ! Video::clipAt (e, 5.0).isValid() && Video::clipsAt (e, 12.0).size() == 2, "se ve la version de arriba");
        ver (! Video::clipAt (e, 30.0).isValid() && Video::clipAt (e, 29.99) == v2, "el final no cuenta como dentro");
        Video::setOn (e, v2, false);
        ver (Video::clipAt (e, 12.0) == c, "oculta, se ve la de debajo");
        Video::setOn (e, v2, true);
        Video::bringToFront (e, c);
        ver (Video::clipAt (e, 12.0) == c && cerca (Video::end (e), 30.0), "traer delante");
        e.getUndoManager().undo();
        ver (Video::clips (e).size() == 1 && cerca (Video::clips (e)[0].length(), 20.0), "un solo deshacer lo quita todo");
        ver (cerca (Video::toFrame (e, 1.031), 1.04), "los clips caen en cuadros de la sesion");

        te::EditFileOperations (e).save (true, true, false);
        auto otra = te::loadEditFromFile (engine, sesion);
        const auto leidos = otra != nullptr ? Video::clips (*otra) : juce::Array<Video::Clip>();
        ver (leidos.size() == 1 && Video::fileOf (*otra, leidos[0]) == video && cerca (leidos[0].start(), 7.0) && leidos[0].info().startTc == "10:00:05:00" && leidos[0].info().frames == 500, "se guarda con la sesion");
        c = Video::clips (e)[0];
        e.getUndoManager().beginNewTransaction();
        Video::remove (e, c);
        ver (Video::clips (e).isEmpty(), "quitar el video");
        e.getUndoManager().undo();
        ver (Video::clips (e).size() == 1 && cerca (Video::clips (e)[0].start(), 7.0), "deshacer lo devuelve a su sitio");

        // Una sesion de la 0.34 o anterior: un solo video, sin clips
        if (otra != nullptr)
        {
            for (auto& k : Video::clips (*otra)) Video::remove (*otra, k);
            otra->state.setProperty ("txVideoFile", "Video/spot.mov", nullptr);
            otra->state.setProperty ("txVideoStart", 3.0, nullptr);
            Video::upgrade (*otra, [&] (const juce::File& f) { return f == video ? std::optional<Video::Info> (datos) : std::nullopt; });
            const auto k = Video::clips (*otra);
            ver (k.size() == 1 && Video::fileOf (*otra, k[0]) == video && cerca (k[0].start(), 3.0) && cerca (k[0].length(), 20.0) && ! otra->state.hasProperty ("txVideoFile"), "el video de una sesion antigua pasa a la pista");
            Video::upgrade (*otra, {});
            ver (Video::clips (*otra).size() == 1, "y solo una vez");
        }

        // Reproductores de la pista: el clip que toca y, antes de llegar, el siguiente
        {
            e.getUndoManager().beginNewTransaction();
            for (auto n : { "Video/a.mov", "Video/b.mov" }) dir.getChildFile (n).create();
            for (auto& k : Video::clips (e)) Video::remove (e, k);
            auto a = Video::add (e, dir.getChildFile ("Video/a.mov"), datos, 0.0), b = Video::add (e, dir.getChildFile ("Video/b.mov"), datos, 20.0);
            Video::trimStart (e, b, 24.0);
            Video::setStart (e, b, 20.0);
            juce::StringArray abiertos;
            juce::CriticalSection cerrojo;
            Video::Deck deck ([&] (const juce::File& f, juce::String&) { const juce::ScopedLock sl (cerrojo); abiertos.add (f.getFileName()); return std::make_unique<Sintetico>(); });
            auto hasta = [&] (double t, bool sonando)
            {
                Video::Deck::Picture p;
                for (int k = 0; k < 300; ++k) { p = deck.at (e, t, sonando); if (p.frame.index == p.index) break; juce::Thread::sleep (5); }
                return p;
            };
            auto p = hasta (10.0, true);
            ver (p.clip == a && p.index == 250 && numero (p.frame.image) == 250 && deck.numOpen() == 1, "pista: el clip que toca");
            hasta (19.0, true);
            juce::Thread::sleep (250);
            ver (deck.numOpen() == 2 && abiertos.contains ("b.mov"), "pista: el siguiente se abre antes de llegar", abiertos.joinIntoString (" "));
            p = deck.at (e, 20.0, true);
            ver (p.clip == b && p.index == 100 && numero (p.frame.image) == 100, "pista: en el corte ya esta su primer cuadro, con lo recortado");
            ver (! deck.at (e, 100.0, false).clip.isValid(), "pista: fuera de los clips, nada");
            deck.close();
            dir.getChildFile ("Video/a.mov").deleteFile();
            for (int k = 0; k < 100 && (p = deck.at (e, 1.0, false)).message.isEmpty(); ++k) juce::Thread::sleep (5);
            ver (p.message.contains ("a.mov"), "pista: si falta el archivo, lo dice", p.message);
        }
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
        // A otros fps: dura lo mismo, y cada cuadro es el que tocaba en ese instante
        for (auto [num, den] : { std::pair<int, int> (50, 1), { 24, 1 } })
        {
            const auto otra = carpeta.getChildFile ("a" + juce::String (num) + ".mov");
            const auto r = VideoFile::convertToIntra (original, otra, {}, num, den);
            auto v = VideoFile::open (otra, error);
            ver (r.wasOk() && v != nullptr && v->info().fpsNum == num * v->info().fpsDen && v->info().frames == 100 * num / 25 && std::abs (v->info().seconds() - 4.0) < 0.001,
                 "convertido a otros fps: dura lo mismo", r.getErrorMessage() + (v != nullptr ? juce::String (v->info().fps()) + " fps, " + juce::String (v->info().frames) + ", TC " + v->info().startTc : juce::String()));
        }

        const auto r3 = VideoFile::convertToIntra (original, carpeta.getChildFile ("no.mov"), [] (double p) { return p < 0.3; });
        ver (r3.failed() && carpeta.findChildFiles (juce::File::findFiles, false, "no*").isEmpty(), "cancelar no deja un video a medias");
        const auto roto = carpeta.getChildFile ("roto.mp4");
        roto.replaceWithText ("esto no es un video");
        ver (VideoFile::open (roto, error) == nullptr && error.isNotEmpty(), "un archivo que no es video: lo dice");

        // Danados: cortados, con un trozo a cero o con bytes cambiados. Se ve lo que se pueda, pero no se cierra ni se queda pensando
        {
            juce::MemoryBlock bueno;
            original.loadFileAsData (bueno);
            juce::Random azar (20261224);
            int abren = 0, no = 0, sinTexto = 0, lento = 0;
            const int n = (int) bueno.getSize();

            for (int k = 0; k < 90; ++k)
            {
                auto m = bueno;
                if (k % 3 == 0)         for (int b = 1 + azar.nextInt (40); --b >= 0;) m[(size_t) azar.nextInt (n)] = (char) azar.nextInt (256);
                else if (k % 3 == 1)    std::memset (static_cast<char*> (m.getData()) + azar.nextInt (n - 700), 0, 700);
                else                    m.setSize ((size_t) (64 + azar.nextInt (n - 64)));
                roto.replaceWithData (m.getData(), m.getSize());

                const auto antes = juce::Time::getMillisecondCounter();
                error.clear();
                if (auto v = VideoFile::open (roto, error))
                {
                    ++abren;
                    for (int f : { 0, 50, 99, 3, -1, 100000 }) v->frame (f);
                }
                else
                {
                    ++no;
                    if (error.isEmpty()) ++sinTexto;
                }
                if (k % 6 == 0)
                {
                    juce::Array<juce::File> sacados;
                    VideoFile::extractAudio (roto, carpeta.getChildFile ("Roto"), sacados, {});
                }
                lento = juce::jmax (lento, (int) (juce::Time::getMillisecondCounter() - antes));
            }

            ver (abren > 10 && no > 5 && sinTexto == 0, "90 videos danados: ninguno cierra Studio, y si no se abre lo dice", juce::String (abren) + " abren, " + juce::String (no) + " no, " + juce::String (sinTexto) + " sin texto");
            ver (lento < 5000, "ni lo dejan parado", juce::String (lento) + " ms el peor");
        }
    }
   #endif

    dir.deleteRecursively();
    return fallos;
}
