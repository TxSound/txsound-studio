// Plugins basicos de Studio (0.40): que hacen lo que dicen sus numeros, sin ruidos ni descontrol, y que se guardan.
#include "Comun.h"
#include "engine/Basics.h"
#include "engine/Routing.h"
#include "engine/Sidechain.h"
#include "engine/TrackHelpers.h"
#include "ui/Text.h"

using namespace txs;

namespace
{
constexpr double sr = 48000.0;
using Buffer = std::vector<std::vector<float>>;

Buffer nada (int n, int canales = 2)    { return Buffer ((size_t) canales, std::vector<float> ((size_t) n, 0.0f)); }

Buffer tono (double f, float amp, double segundos, int canales = 2)
{
    auto b = nada ((int) (segundos * sr), canales);
    for (auto& c : b) for (size_t i = 0; i < c.size(); ++i) c[i] = amp * (float) std::sin (2.0 * basics::pi * f * (double) i / sr);
    return b;
}

template <typename Dsp, typename S> void pasar (Dsp& d, Buffer& b, const S& s, int bloque = 512)
{
    for (int at = 0; at < (int) b[0].size(); at += bloque)
    {
        float* ch[2] { b[0].data() + at, b.back().data() + at };
        d.process (ch, (int) b.size(), std::min (bloque, (int) b[0].size() - at), s);
    }
}

float rms (const std::vector<float>& v, double a, double b)
{
    double s = 0;
    const int i = (int) (a * sr), j = std::min ((int) (b * sr), (int) v.size());
    for (int k = i; k < j; ++k) s += v[(size_t) k] * v[(size_t) k];
    return (float) std::sqrt (s / std::max (1, j - i));
}

float pico (const std::vector<float>& v)
{
    float p = 0;
    for (auto x : v) p = std::isfinite (x) ? std::max (p, std::abs (x)) : 1.0e9f;
    return p;
}

juce::String db (double v)      { return juce::String (v, 2) + " dB"; }

void ecualizador()
{
    basics::Eq::Settings s;
    ver (std::abs (basics::Eq::response (s, 1000, sr) - 1.0) < 1.0e-9, "eq plano: no hace nada", {});
    {
        basics::Eq e;
        e.prepare (sr);
        auto b = tono (997, 0.5f, 0.3);
        const auto antes = b;
        pasar (e, b, s);
        ver (b == antes, "eq plano: sale identico, muestra a muestra", {});
    }

    // Una campana: en su centro, lo que dice; lejos, nada; y cerca de Nyquist sigue a la analogica
    for (auto [f, g] : { std::pair (1000.0f, 6.0f), { 200.0f, -9.0f }, { 15000.0f, 12.0f }, { 60.0f, 3.0f } })
    {
        auto t = s;
        t.freq[1] = f; t.gain[1] = g; t.q[1] = 1.4f;
        const double m = basics::toDb ((float) basics::Eq::response (t, f, sr));
        const auto analogica = [&] (double x)
        {
            const double r = x / f, G = std::pow (10.0, g / 20.0), q = 1.4 * std::sqrt (G), a = 1.0 - r * r;
            return 10.0 * std::log10 ((a * a + G * G * r * r / (q * q)) / (a * a + r * r / (q * q)));
        };
        double peor = 0;
        for (double x = 25; x < 20000; x *= 1.1) peor = std::max (peor, std::abs (20.0 * std::log10 (basics::Eq::response (t, x, sr)) - analogica (x)));
        ver (std::abs (m - g) < 0.05 && peor < 0.6, "campana: la ganancia pedida en su centro, y la curva analogica hasta 20 kHz", juce::String (f) + " Hz: " + db (m) + ", desvio " + db (peor));
    }

    auto t = s;
    t.lowCut = 100;
    const double doce = basics::toDb ((float) basics::Eq::response (t, 25, sr)), corte = basics::toDb ((float) basics::Eq::response (t, 100, sr));
    t.lowCutSlope = 1;
    const double veinticuatro = basics::toDb ((float) basics::Eq::response (t, 25, sr));
    ver (std::abs (corte + 3.0) < 0.3 && std::abs (doce + 24.0) < 1.0 && std::abs (veinticuatro + 48.0) < 1.5, "corte de graves: -3 dB en su frecuencia, y 12 o 24 dB por octava", db (corte) + ", " + db (doce) + ", " + db (veinticuatro));
    t = s;
    t.highCut = 5000;
    ver (std::abs (basics::toDb ((float) basics::Eq::response (t, 5000, sr)) + 3.0) < 0.3 && basics::Eq::response (t, 15000, sr) < 0.15, "corte de agudos", {});
    t = s;
    t.lowGain = 6; t.highGain = -4;
    ver (std::abs (basics::toDb ((float) basics::Eq::response (t, 20, sr)) - 6) < 0.3 && std::abs (basics::toDb ((float) basics::Eq::response (t, 20000, sr)) + 4) < 0.5, "estantes de graves y agudos", {});

    // Lo que suena es lo que dibuja
    t = s;
    t.freq[0] = 400; t.gain[0] = -7; t.highGain = 5; t.lowCut = 60; t.output = -2;
    basics::Eq e;
    e.prepare (sr);
    double peor = 0;
    for (double f : { 80.0, 400.0, 3000.0, 12000.0 })
    {
        auto b = tono (f, 0.25f, 0.5);
        e.reset();
        pasar (e, b, t);
        peor = std::max (peor, std::abs (20.0 * std::log10 (rms (b[0], 0.3, 0.5) / (0.25 / std::sqrt (2.0))) - (20.0 * std::log10 (basics::Eq::response (t, f, sr)) - 2.0)));
    }
    ver (peor < 0.1, "lo que suena es la curva dibujada", "desvio " + db (peor));

    // Mover controles a lo bruto mientras suena
    auto b = tono (300, 0.5f, 2.0);
    e.reset();
    float salto = 0;
    for (int at = 0, k = 0; at + 256 <= (int) b[0].size(); at += 256, ++k)
    {
        auto v = s;
        v.freq[1] = k % 2 ? 200.0f : 6000.0f; v.gain[1] = k % 3 ? 12.0f : -12.0f; v.q[1] = k % 5 ? 0.5f : 8.0f; v.lowCut = k % 7 ? 20.0f : 300.0f;
        float* ch[] { b[0].data() + at, b[1].data() + at };
        e.process (ch, 2, 256, v);
    }
    for (size_t i = 1; i < b[0].size(); ++i) salto = std::max (salto, std::abs (b[0][i] - b[0][i - 1]));
    ver (pico (b[0]) < 4.0f && salto < 0.5f, "mover los controles a lo bruto: ni se dispara ni hace clic", "pico " + juce::String (pico (b[0]), 2) + ", salto " + juce::String (salto, 3));
}

void compresor()
{
    basics::Compressor::Settings s;
    s.knee = 0; s.threshold = -20; s.ratio = 4; s.attack = 5; s.release = 100;
    ver (std::abs (basics::Compressor::curve (-8, s) + 17.0f) < 1.0e-4f && basics::Compressor::curve (-30, s) == -30.0f, "curva: 12 dB por encima a 4:1 quedan en 3", {});
    s.knee = 12;
    ver (basics::Compressor::curve (-20, s) < -20.0f && std::abs (basics::Compressor::curve (-13.9f, s) - basics::Compressor::curve (-14.1f, s)) < 0.1f, "la rodilla empalma sin escalon", {});
    s.knee = 0;

    basics::Compressor c;
    c.prepare (sr);
    auto b = tono (1000, basics::toGain (-8), 1.0);
    float gr = 0;
    for (int at = 0; at + 480 <= (int) b[0].size(); at += 480)
    {
        float* ch[] { b[0].data() + at, b[1].data() + at };
        gr = c.process (ch, 2, 480, nullptr, 0, s);
    }
    const double sale = basics::toDb (rms (b[0], 0.7, 1.0) * std::sqrt (2.0f));
    ver (std::abs (sale + 17.0) < 0.4 && std::abs (gr - 9.0f) < 0.4f, "un tono de -8 dB sale a -17", db (sale) + ", baja " + db (gr));

    // Con llave: baja segun la otra senal
    c.reset();
    auto musica = tono (500, 0.1f, 1.0), voz = tono (300, 0.5f, 1.0);
    for (int at = 0; at + 480 <= (int) musica[0].size(); at += 480)
    {
        float* ch[] { musica[0].data() + at, musica[1].data() + at };
        const float* k[] { voz[0].data() + at, voz[1].data() + at };
        c.process (ch, 2, 480, k, 2, s);
    }
    ver (rms (musica[0], 0.7, 1.0) < 0.1f / std::sqrt (2.0f) * basics::toGain (-9), "con llave baja aunque su senal no llegue al umbral", {});

    c.reset();
    s.mix = 0;
    b = tono (1000, 0.5f, 0.6);
    for (int at = 0; at + 480 <= (int) b[0].size(); at += 480) { float* ch[] { b[0].data() + at, b[1].data() + at }; c.process (ch, 2, 480, nullptr, 0, s); }
    ver (std::abs (rms (b[0], 0.4, 0.6) - 0.35355f) < 0.001f, "mezcla al 0 %: la senal original", {});
}

void reverb()
{
    for (int tipo = 0; tipo < 3; ++tipo)
        for (float pedida : { 0.6f, 2.5f })
        {
            basics::Reverb r;
            r.prepare (sr);
            basics::Reverb::Settings s;
            s.type = tipo; s.decay = pedida; s.mix = 100; s.damping = 16000; s.preDelay = 20;
            auto b = nada ((int) ((pedida * 1.6 + 0.3) * sr));
            juce::Random azar (1);
            for (int i = 0; i < 2400; ++i) b[0][(size_t) i] = b[1][(size_t) i] = 0.5f * (azar.nextFloat() * 2 - 1);
            pasar (r, b, s);
            ver (rms (b[0], 0.0, 0.0195) < 1.0e-5f, "reverb: respeta el predelay", {});
            // Pendiente entre dos ventanas de la cola
            const double a = 0.12 + pedida * 0.15, z = 0.12 + pedida * 0.65, w = 0.1;
            const double caida = basics::toDb (rms (b[0], a, a + w)) - basics::toDb (rms (b[0], z, z + w)), rt = 60.0 * (z - a) / caida;
            ver (rt > pedida * 0.72 && rt < pedida * 1.15, "reverb: la cola dura lo que se pide", juce::String (tipo) + ": pedido " + juce::String (pedida, 1) + " s, medido " + juce::String (rt, 2) + " s");
        }

    basics::Reverb r;
    r.prepare (sr);
    basics::Reverb::Settings s;
    s.decay = 10; s.size = 100; s.mix = 100; s.type = basics::Reverb::hall;
    auto b = nada ((int) (12 * sr));
    juce::Random azar (2);
    for (auto& c : b) for (auto& x : c) x = 0.25f * (azar.nextFloat() * 2 - 1);
    pasar (r, b, s);
    const double nivel = basics::toDb (rms (b[0], 9, 12) / (0.25f / std::sqrt (3.0f)));
    ver (pico (b[0]) < 2.0f && std::abs (nivel) < 6.0, "reverb de 10 s con ruido seguido: estable, y a un nivel parecido al de entrada", db (nivel));
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = (size_t) (6 * sr); i < b[0].size(); ++i) { lr += b[0][i] * b[1][i]; ll += b[0][i] * b[0][i]; rr += b[1][i] * b[1][i]; }
    ver (std::abs (lr / std::sqrt (ll * rr)) < 0.3, "y abierta: izquierda y derecha distintas", juce::String (lr / std::sqrt (ll * rr), 2));
}

void delay()
{
    basics::Delay::Settings s;
    s.timeMs = 250; s.feedback = 50; s.mix = 100; s.lowCut = 20; s.highCut = 20000;
    basics::Delay d;
    d.prepare (sr);
    auto b = nada ((int) sr);
    b[0][0] = b[1][0] = 1.0f;
    pasar (d, b, s);
    const auto mayor = [] (const std::vector<float>& v, int a, int z) { int m = a; for (int i = a; i < z; ++i) if (std::abs (v[(size_t) i]) > std::abs (v[(size_t) m])) m = i; return m; };
    const int uno = mayor (b[0], 0, 18000), dos = mayor (b[0], 18000, 30000);
    ver (uno == 12000 && dos == 24000 && b[0][(size_t) dos] < b[0][(size_t) uno] * 0.6f, "delay: ecos a los 250 y 500 ms justos, el segundo mas flojo", juce::String (uno) + ", " + juce::String (dos));

    s.pingPong = true;
    d.reset();
    b = nada ((int) sr);
    b[0][0] = b[1][0] = 1.0f;
    pasar (d, b, s);
    ver (std::abs (b[0][12000]) > 0.5f && std::abs (b[1][12000]) < 0.01f && std::abs (b[1][24000]) > 0.3f && std::abs (b[0][24000]) < 0.01f, "ping-pong: primero a la izquierda y luego a la derecha", {});

    s = {};
    s.feedback = 95; s.mix = 100; s.timeMs = 60;
    d.reset();
    b = tono (400, 0.5f, 8.0);
    pasar (d, b, s);
    ver (pico (b[0]) < 12.0f, "delay al 95 % de repeticiones: no se dispara", juce::String (pico (b[0]), 2));
}

void modulacion()
{
    basics::Chorus c;
    c.prepare (sr);
    basics::Chorus::Settings s;
    auto b = tono (440, 0.4f, 3.0);
    pasar (c, b, s);
    ver (pico (b[0]) < 1.3f && rms (b[0], 1, 3) > 0.1f && b[0] != b[1], "chorus: suena, no satura y abre el estereo", juce::String (pico (b[0]), 2));

    basics::Phaser p;
    p.prepare (sr);
    basics::Phaser::Settings f;
    f.feedback = 95; f.rate = 6; f.depth = 100; f.stages = 8;
    juce::Random azar (3);
    b = nada ((int) (4 * sr));
    for (auto& x : b) for (auto& v : x) v = 0.25f * (azar.nextFloat() * 2 - 1);
    pasar (p, b, f);
    ver (pico (b[0]) < 6.0f, "phaser al maximo: no se dispara", juce::String (pico (b[0]), 2));

    // Quieto, lo que suena es la curva dibujada
    f = {};
    f.depth = 0; f.feedback = 30; f.spread = 0;
    double peor = 0;
    for (double x : { 200.0, 600.0, 1500.0, 5000.0 })
    {
        b = tono (x, 0.25f, 0.6);
        p.reset();
        pasar (p, b, f);
        const double medido = rms (b[0], 0.4, 0.6) / (0.25 / std::sqrt (2.0)), dibujado = basics::Phaser::response (x, 0, f, sr);
        peor = std::max (peor, std::abs (medido - dibujado));
    }
    ver (peor < 0.03, "phaser quieto: suena lo que dibuja", juce::String (peor, 4));

    // Todos: con silencio, silencio (sin zumbidos ni continua)
    basics::Reverb r; r.prepare (sr);
    basics::Delay d; d.prepare (sr);
    float queda = 0;
    b = nada (48000); pasar (r, b, basics::Reverb::Settings()); queda += pico (b[0]);
    b = nada (48000); pasar (d, b, basics::Delay::Settings());  queda += pico (b[0]);
    c.reset(); b = nada (48000); pasar (c, b, s); queda += pico (b[0]);
    p.reset(); b = nada (48000); pasar (p, b, f); queda += pico (b[0]);
    ver (queda == 0.0f, "con silencio sale silencio", juce::String (queda));

    // En mono tambien
    for (int i = 0; i < 4; ++i)
    {
        b = tono (500, 0.3f, 1.0, 1);
        if (i == 0) { r.reset(); pasar (r, b, basics::Reverb::Settings()); }
        if (i == 1) { d.reset(); pasar (d, b, basics::Delay::Settings()); }
        if (i == 2) { c.reset(); pasar (c, b, s); }
        if (i == 3) { p.reset(); pasar (p, b, f); }
        ver (pico (b[0]) > 0.1f && pico (b[0]) < 1.5f, "en una pista mono funciona", juce::String (i) + ": " + juce::String (pico (b[0]), 2));
    }
}

/** Pasa un proceso con llave (o sin ella, si es nula) y devuelve lo que sale. */
template <typename Dsp, typename S> Buffer conLlave (Dsp& d, Buffer b, const Buffer* k, const S& s, int bloque = 480)
{
    for (int at = 0; at + bloque <= (int) b[0].size(); at += bloque)
    {
        float* ch[] { b[0].data() + at, b.back().data() + at };
        const float* key[] { k != nullptr ? (*k)[0].data() + at : nullptr, k != nullptr ? k->back().data() + at : nullptr };
        d.process (ch, (int) b.size(), bloque, k != nullptr ? key : nullptr, k != nullptr ? (int) k->size() : 0, s);
    }
    return b;
}

void dinamico()
{
    using D = basics::DynamicEq;
    D::Settings s;
    D d;
    d.prepare (sr);
    const auto musica = tono (1800, 0.1f, 1.0), grave = tono (100, 0.1f, 1.0), voz = tono (1800, 0.5f, 1.0), otra = tono (150, 0.5f, 1.0);
    auto sale = conLlave (d, musica, &voz, s);
    ver (sale == musica, "eq dinamica con todo a 0: no toca nada", {});

    s.amount[1] = -8; s.threshold[1] = -30; s.attack = 10; s.release = 100;
    d.reset();
    sale = conLlave (d, musica, &voz, s);
    const double baja = basics::toDb (rms (sale[0], 0.7, 1.0) / rms (musica[0], 0.7, 1.0));
    ver (std::abs (baja + 8.0) < 0.4, "con llave: baja 8 dB su zona cuando suena la otra", db (baja));
    d.reset();
    sale = conLlave (d, grave, &voz, s);
    ver (std::abs (basics::toDb (rms (sale[0], 0.7, 1.0) / rms (grave[0], 0.7, 1.0))) < 0.3, "y los graves de la musica se quedan como estaban", {});
    d.reset();
    sale = conLlave (d, musica, &otra, s);
    ver (std::abs (basics::toDb (rms (sale[0], 0.7, 1.0) / rms (musica[0], 0.7, 1.0))) < 0.5, "una llave que suena en otra zona no la mueve", {});

    d.reset();
    auto flojo = tono (1800, basics::toGain (-45), 1.0), fuerte = tono (1800, basics::toGain (-10), 1.0);
    const auto a = conLlave (d, flojo, nullptr, s);
    d.reset();
    const auto b = conLlave (d, fuerte, nullptr, s);
    ver (std::abs (rms (a[0], 0.7, 1.0) / rms (flojo[0], 0.7, 1.0) - 1.0f) < 0.01f && basics::toDb (rms (b[0], 0.7, 1.0) / rms (fuerte[0], 0.7, 1.0)) < -7.5f, "sin llave se fija en su propia senal: lo flojo no, lo fuerte si", {});
    ver (D::gainFor (-31, -30, -8) == 0.0f && D::gainFor (-10, -30, -8) == -8.0f && D::gainFor (-24, -30, 6) > 3.0f, "entra poco a poco y no pasa de lo pedido", {});

    // Movido a lo bruto
    d.reset();
    juce::Random az (5);
    auto m = tono (900, 0.5f, 3.0);
    for (int at = 0; at + 256 <= (int) m[0].size(); at += 256)
    {
        for (size_t i = 0; i < 3; ++i) { s.freq[i] = 40.0f + 15000.0f * az.nextFloat(); s.q[i] = 0.3f + 11.0f * az.nextFloat(); s.amount[i] = 24.0f * az.nextFloat() - 18.0f; s.threshold[i] = -70.0f * az.nextFloat(); }
        s.attack = 1;
        float* ch[] { m[0].data() + at, m[1].data() + at };
        d.process (ch, 2, 256, nullptr, 0, s);
    }
    ver (pico (m[0]) < 4.5f, "eq dinamica movida a lo bruto: no se dispara", juce::String (pico (m[0]), 2));

    s = {};
    s.amount[1] = -6; s.listen = true;
    d.reset();
    sale = conLlave (d, grave, &voz, s);
    ver (rms (sale[0], 0.7, 1.0) > 0.3f, "«Lo que mide»: se oye la llave, no la musica", {});
}

void agachador()
{
    basics::Ducker::Settings s;
    s.threshold = -30; s.amount = 10; s.attack = 50; s.hold = 200; s.release = 300; s.keyLowCut = 20;
    basics::Ducker d;
    d.prepare (sr);
    auto musica = tono (500, 0.2f, 4.0), voz = tono (300, 0.5f, 4.0);
    ver (conLlave (d, musica, nullptr, s) == musica, "ducker sin llave: no hace nada", {});

    // La voz suena de 1 a 2 s
    for (auto& c : voz) for (size_t i = 0; i < c.size(); ++i) if (i < 48000 || i > 96000) c[i] = 0.0f;
    d.reset();
    const auto sale = conLlave (d, musica, &voz, s);
    const auto en = [&] (double t) { return basics::toDb (rms (sale[0], t, t + 0.02) / rms (musica[0], t, t + 0.02)); };
    ver (std::abs (en (0.9)) < 0.05 && std::abs (en (1.5) + 10.0) < 0.2, "ducker: baja 10 dB mientras suena la llave", db (en (1.5)));
    ver (en (1.06) < -8.5 && en (1.01) > -8.0, "en el tiempo de bajada llega casi abajo", db (en (1.01)) + ", " + db (en (1.06)));
    ver (en (2.15) < -9.5 && en (2.75) > -1.0 && en (3.6) > -0.1, "aguanta la espera y luego sube", db (en (2.15)) + ", " + db (en (2.75)) + ", " + db (en (3.6)));
    float salto = 0.0f;
    for (size_t i = 1; i < sale[0].size(); ++i) salto = std::max (salto, std::abs (sale[0][i] - sale[0][i - 1]));
    ver (salto < 0.0145f, "sin clics", juce::String (salto, 4));

    auto golpe = tono (40, 0.05f, 1.0);
    s.keyLowCut = 150;
    d.reset();
    const auto casi = conLlave (d, tono (500, 0.2f, 1.0), &golpe, s);
    ver (rms (casi[0], 0.5, 1.0) > 0.1413f, "un golpe grave en la llave no la baja", juce::String (rms (casi[0], 0.5, 1.0), 4));
}

void enLaSesion (te::Engine& engine, const juce::File& dir)
{
    auto sesion = dir.getChildFile ("Basicos.txstudio");
    auto edit = te::createEmptyEdit (engine, sesion);
    auto t = TrackHelpers::addAudioTrack (*edit, true, "Voz");
    auto llave = TrackHelpers::addAudioTrack (*edit, true, "Llave");
    int i = 0;

    for (auto info : Basics::all())
    {
        auto p = dynamic_cast<BasicPlugin*> (Basics::create (*edit, info->type).get());
        ver (p != nullptr && p->getName() == juce::String::fromUTF8 (info->name), "se crea", info->type);
        if (p == nullptr) return;
        TrackHelpers::insertPluginAt (t->pluginList, p, i++, false);

        for (auto& d : info->params)
        {
            ver (p->get (d.id) == d.def && d.min <= d.def && d.def <= d.max && juce::String::fromUTF8 (d.help).endsWithChar ('.') && ! juce::String::fromUTF8 (d.help).contains ("  "), "control con su valor de fabrica y su ayuda", juce::String (info->type) + "." + d.id);
            // Lo que se lee se puede volver a escribir
            auto& a = p->param (p->indexOf (d.id));
            const float mitad = BasicPlugin::range (d).snapToLegalValue (d.min + (d.max - d.min) * 0.4f), vuelve = a.stringToValue (a.valueToString (mitad));
            ver (std::abs (vuelve - mitad) <= juce::jmax (0.02f, std::abs (mitad) * 0.02f), "su texto se entiende al escribirlo", juce::String (info->type) + "." + d.id + ": " + a.valueToString (mitad));
        }

        for (auto& preset : info->presets)
            for (auto& [id, v] : preset.values)
            {
                bool esta = false;
                for (auto& d : info->params) esta = esta || (juce::String (d.id) == id && v >= d.min && v <= d.max);
                ver (esta, "los ajustes de fabrica usan controles que existen y valores posibles", juce::String (info->type) + ": " + preset.name + "." + id);
            }

        p->apply (info->presets[1]);
    }

    auto eq = t->pluginList.getPluginsOfType<BasicEq>().getFirst();
    ver (eq->get ("lowCut") == 80.0f && eq->get ("gain1") == -2.5f && eq->get ("output") == 0.0f, "aplicar un ajuste de fabrica", {});
    edit->getUndoManager().undo();      // el ultimo aplicado es el del phaser
    auto ph = t->pluginList.getPluginsOfType<BasicPhaser>().getFirst();
    ver (ph->get ("rate") == 0.3f, "un ajuste se deshace de una vez", juce::String (ph->get ("rate")));

    // Con el tempo
    auto d = t->pluginList.getPluginsOfType<BasicDelay>().getFirst();
    d->set ("sync", 5);
    ver (d->settings (120.0).timeMs == 250.0f && d->settings (90.0).timeMs > 333.0f, "delay al tempo: una corchea a 120 son 250 ms", {});

    // Llave
    auto c = t->pluginList.getPluginsOfType<BasicCompressor>().getFirst();
    ver (Sidechain::canReceive (*c) && Sidechain::setSource (*c, llave) && Sidechain::source (*c) == llave, "el compresor acepta llave", {});

    // Los otros dos que escuchan a otra pista, y que la llave les llega de verdad
    const auto seno = escribirSeno (dir.getChildFile ("seno.wav"));
    for (auto tipo : { BasicDynamicEq::xmlTypeName, BasicDucker::xmlTypeName })
    {
        auto e2 = te::createEmptyEdit (engine, dir.getChildFile (juce::String (tipo) + ".txstudio"));
        auto mus = TrackHelpers::addAudioTrack (*e2, true, "Musica"), loc = TrackHelpers::addAudioTrack (*e2, true, "Locucion");
        for (auto p : { mus, loc })
            p->insertWaveClip ("seno", seno, { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, te::TimeDuration() }, false);
        auto p = dynamic_cast<BasicPlugin*> (Basics::create (*e2, tipo).get());
        TrackHelpers::insertPluginAt (mus->pluginList, p, 0, false);
        const bool eq = tipo == BasicDynamicEq::xmlTypeName;
        if (eq) { p->set ("freq2", 1000); p->set ("amount2", -12); p->set ("threshold2", -40); p->set ("attack", 1); }
        else    { p->set ("amount", 12); p->set ("attack", 5); }
        loc->setMute (true);        // asi en la mezcla solo queda la musica, y la llave le llega igual
        auto nivel = [&]
        {
            const auto f = dir.getChildFile ("llave.wav");
            picoDelRender (*e2, f);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            juce::Range<float> x[2];
            if (r != nullptr) r->readMaxLevels (24000, 20000, x, 2);
            return basics::toDb (x[0].getEnd());
        };
        if (eq) p->set ("threshold2", 0);
        const float sin = nivel();
        if (eq) p->set ("threshold2", -40);
        ver (Sidechain::canReceive (*p) && Sidechain::setSource (*p, loc), "acepta llave", tipo);
        const float con = nivel();
        ver (std::abs (con - sin + 12.0f) < 0.5f, "en la mezcla, la musica baja por la llave de otra pista", juce::String (tipo) + ": " + db (sin) + " > " + db (con));
    }

    // Uno de los antiguos: las sesiones anteriores siguen abriendolo
    TrackHelpers::insertPluginAt (llave->pluginList, edit->getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}), 0, false);
    te::EditFileOperations (*edit).save (true, true, false);
    auto otra = te::loadEditFromFile (engine, sesion);
    auto o = te::getAudioTracks (*otra)[te::getAudioTracks (*otra).size() - 2];
    auto eq2 = o->pluginList.getPluginsOfType<BasicEq>().getFirst();
    auto d2 = o->pluginList.getPluginsOfType<BasicDelay>().getFirst();
    ver (eq2 != nullptr && eq2->get ("gain1") == -2.5f && d2 != nullptr && d2->get ("sync") == 5.0f, "se guardan en la sesion con sus ajustes", {});
    ver (te::getAudioTracks (*otra).getLast()->pluginList.getPluginsOfType<te::ReverbPlugin>().size() == 1, "la reverb de una sesion anterior se abre igual", {});
}
}

void pruebasBasicos()
{
    te::Engine engine ("TxSound Studio Pruebas Basicos", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    Basics::install (engine.getPluginManager());
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txstudio-pruebas-basicos", {});
    dir.createDirectory();
    ecualizador();
    compresor();
    dinamico();
    agachador();
    reverb();
    delay();
    modulacion();
    enLaSesion (engine, dir);
    dir.deleteRecursively();
}
