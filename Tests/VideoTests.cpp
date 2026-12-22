// Pruebas del video de la sesion (S3) con un video sintetico: cada cuadro lleva su numero en el color.
#include "Tarjeta.h"
#include "engine/SessionTimecode.h"
#include "engine/Video.h"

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
        SessionTc::change (e, tc::defaultRate(), 25 * (3600 * 10 - 2), true);
        ver (cerca (Video::start (e), 7.0), "al cambiar el inicio de la sesion, el video conserva su TC");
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

    dir.deleteRecursively();
    return fallos;
}
