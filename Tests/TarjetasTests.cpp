// Tarjetas agregadas: relojes distintos, deriva y retardos, con tarjetas simuladas (no abre ninguna real).
#include "engine/AggregateDevice.h"
#include <functional>
#include <iostream>

using namespace txs;

namespace
{
    int malas = 0;

    void ver (bool ok, const juce::String& t)
    {
        std::cout << (ok ? "bien   " : "FALLO  ") << t << std::endl;
        if (! ok) ++malas;
    }

    /** Dos tarjetas con su reloj; «escribe» capta una senal del mundo real y «lee» la recibe con el suyo. */
    struct Simulacion
    {
        double rate = 48000, ppmW = 0, ppmR = 0, jitter = 0.0005;
        int blockW = 256, blockR = 256;
        double stallAt = -1, stallFor = 0;                 // la que escribe se para un rato

        CardClock cw, cr;
        ClockLink link;
        std::vector<float> out;                            // lo leido
        std::vector<double> when;                          // instante real de cada muestra leida

        void run (double seconds, const std::function<double (double)>& world)
        {
            cw.prepare (rate); cr.prepare (rate);
            link.prepare (1, rate, blockW, blockR, 0);
            juce::Random rnd (5);
            const double sw = 1.0 / (rate * (1 + ppmW * 1e-6)), sr = 1.0 / (rate * (1 + ppmR * 1e-6));
            double tw = 0.0013, tr = 0.0007;               // instante real en que toca cada llamada
            std::vector<float> a ((size_t) blockW), b ((size_t) blockR);
            out.clear(); when.clear();

            // Cada llamada llega hasta «jitter» segundos tarde; se procesan en el orden en que llegan
            double aw = tw + rnd.nextDouble() * jitter, ar = tr + rnd.nextDouble() * jitter;

            while (tr < seconds)
            {
                if (aw <= ar)
                {
                    for (int i = 0; i < blockW; ++i) a[(size_t) i] = (float) world (tw - (blockW - i) * sw);
                    const float* p[] { a.data() };
                    cw.tick (aw, blockW);
                    link.write (p, 1, blockW);
                    tw += blockW * sw;
                    if (stallAt > 0 && tw > stallAt) { tw += stallFor; stallAt = -1; }
                    aw = tw + rnd.nextDouble() * jitter;
                }
                else
                {
                    float* p[] { b.data() };
                    cr.tick (ar, blockR);
                    link.read (p, 1, blockR, cw, cr);
                    for (int i = 0; i < blockR; ++i) { out.push_back (b[(size_t) i]); when.push_back (tr + i * sr); }
                    tr += blockR * sr;
                    ar = tr + rnd.nextDouble() * jitter;
                }
            }
        }

        /** Retardo (muestras) y residuo (dB) de un tono entre dos instantes, por minimos cuadrados. */
        std::pair<double, double> tono (double f, double from, double to) const
        {
            const double w = juce::MathConstants<double>::twoPi * f;
            double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0, yy = 0;
            for (size_t i = 0; i < out.size(); ++i)
                if (when[i] >= from && when[i] < to)
                {
                    const double s = std::sin (w * when[i]), c = std::cos (w * when[i]), y = out[i];
                    ss += s * s; cc += c * c; sc += s * c; ys += y * s; yc += y * c; yy += y * y;
                }
            const double det = ss * cc - sc * sc, a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
            const double res = yy - a * ys - b * yc;
            const double phase = std::atan2 (-b, a);                         // sin (w (t - d))
            return { phase / w * rate, 10 * std::log10 (juce::jmax (1e-20, res / yy)) };
        }
    };

    double tono (double t, double f)    { return 0.5 * std::sin (juce::MathConstants<double>::twoPi * f * t); }
}

int pruebasTarjetas()
{
    // Deriva: el retardo no cambia aunque un reloj corra mas que el otro
    for (const auto& [ppmW, ppmR] : { std::pair<double, double> { 0, 0 }, { 100, -100 }, { -150, 50 } })
    {
        Simulacion s;
        s.ppmW = ppmW; s.ppmR = ppmR;
        s.run (60.0, [] (double t) { return tono (t, 100.0); });
        const auto a = s.tono (100.0, 20, 21), b = s.tono (100.0, 40, 41), c = s.tono (100.0, 58, 59);
        const juce::String n = juce::String (ppmW - ppmR) + " ppm de diferencia";
        ver (s.link.getDropouts() == 0 && s.link.isLocked(), n + ": sin cortes en un minuto");
        ver (std::abs (a.first - b.first) < 1.0 && std::abs (b.first - c.first) < 0.5,
             n + ": retardo fijo [" + juce::String (a.first, 2) + " " + juce::String (b.first, 2) + " " + juce::String (c.first, 2) + " muestras]");
        ver (std::abs ((s.link.getRatio() - 1) * 1e6 - (ppmW - ppmR)) < 5, n + ": la mide [" + juce::String ((s.link.getRatio() - 1) * 1e6, 1) + "]");
    }

    // Calidad: un tono sale limpio, tambien en agudos
    for (double f : { 1000.0, 10000.0, 17000.0 })
    {
        // Sin temblor: lo que ensucia el remuestreo. Con temblor en las llamadas: lo que se mueve la afinacion (eso mismo es el residuo)
        double peor[2] { -200, -200 }, afinacion = 0;
        for (int k = 0; k < 2; ++k)
        {
            Simulacion s;
            s.ppmW = 60; s.ppmR = -40; s.jitter = k * 0.0005;
            s.run (60.0, [f] (double t) { return tono (t, f); });
            for (double t = 50; t < 59; t += 0.5)
            {
                peor[k] = juce::jmax (peor[k], s.tono (f, t, t + 0.01).second);
                if (k == 1)
                {
                    double d = (s.tono (f, t + 0.1, t + 0.11).first - s.tono (f, t, t + 0.01).first) * f / s.rate;
                    d -= std::round (d);
                    afinacion = juce::jmax (afinacion, std::abs (d) / f / 0.1 * 1e6);
                }
            }
        }
        ver (peor[0] < -100, juce::String (f, 0) + " Hz: residuo [" + juce::String (peor[0], 1) + " dB]");
        ver (afinacion < 10, juce::String (f, 0) + " Hz: la afinacion se mueve [" + juce::String (afinacion, 1) + " ppm] (1 cent = 578 ppm)");
    }

    // Bloques distintos y 96 kHz
    {
        Simulacion s;
        s.rate = 96000; s.blockW = 480; s.blockR = 128; s.ppmW = 40; s.jitter = 0.001;
        s.run (30.0, [] (double t) { return tono (t, 100.0); });
        ver (s.link.getDropouts() == 0 && std::abs (s.tono (100, 20, 21).first - s.tono (100, 28, 29).first) < 1.0, "bloques de 480 y 128 a 96 kHz, con mas temblor");
    }

    // Una tarjeta se para 0,3 s: se corta, vuelve sola y queda alineada como antes
    {
        Simulacion s;
        s.ppmW = 50; s.stallAt = 25.0; s.stallFor = 0.3;
        s.run (60.0, [] (double t) { return tono (t, 100.0); });
        const auto a = s.tono (100, 23, 24), b = s.tono (100, 50, 51);
        ver (s.link.getDropouts() > 0 && s.link.isLocked(), "si una tarjeta se para, se nota y vuelve sola [" + juce::String (s.link.getDropouts()) + "]");
        ver (std::abs (a.first - b.first) < 1.0, "y vuelve a su sitio [" + juce::String (a.first, 2) + " " + juce::String (b.first, 2) + "]");
    }

    // Medida del retardo con el cable
    {
        const auto x = DelayProbe::signal (48000);
        juce::Random rnd (3);
        auto grabar = [&] (double d, float g, float ruido)
        {
            std::vector<float> r (48000 / 2);
            for (size_t i = 0; i < r.size(); ++i)
            {
                const double p = (double) i - d;
                const int k = (int) std::floor (p);
                const float f = (float) (p - k);
                const float v = k >= 0 && k + 1 < (int) x.size() ? x[(size_t) k] * (1 - f) + x[(size_t) k + 1] * f : 0.0f;
                r[i] = g * v + ruido * (rnd.nextFloat() * 2 - 1);
            }
            return r;
        };
        const auto a = DelayProbe::find (x, grabar (1234.0, 0.5f, 0.001f)), b = DelayProbe::find (x, grabar (777.4, -0.1f, 0.01f)),
                   c = DelayProbe::find (x, grabar (0, 0.0f, 0.05f));
        ver (a.found && std::abs (a.samples - 1234.0) < 0.1, "retardo con cable [" + juce::String (a.samples, 2) + "]");
        ver (b.found && std::abs (b.samples - 777.4) < 0.2, "con poco nivel, ruido y la fase al reves [" + juce::String (b.samples, 2) + "]");
        ver (! c.found, "sin cable, lo dice [" + juce::String (c.quality, 2) + "]");
    }

    return malas;
}

//==============================================================================
namespace
{
    double simulado = 0;

    /** Tarjeta falsa de 2 x 2: su reloj, sus retardos de verdad y los que dice tener. Un cable une salidas y entradas. */
    struct Falsa : public juce::AudioIODevice
    {
        Falsa (const juce::String& n) : juce::AudioIODevice (n, "Falsa") {}

        double ppm = 0, hwIn = 0, hwOut = 0;            // retardos reales, en muestras, ademas del bufer
        int saysIn = 0, saysOut = 0, block = 256;
        juce::String errorAlAbrir;
        bool abierta = false;
        juce::AudioIODeviceCallback* cb = nullptr;
        double siguiente = 0, inicio = 0;
        std::vector<float> salidas[2];

        struct Cable { Falsa* de = nullptr; int canal = 0; } cable[2];

        double segundos() const         { return 1.0 / (48000.0 * (1 + ppm * 1e-6)); }

        float suena (int canal, double t) const         // lo que hay en el conector de salida en el instante t
        {
            const double p = (t - inicio) / segundos() - hwOut - block;
            const int k = (int) std::floor (p);
            const auto& s = salidas[canal];
            if (k < 0 || k + 1 >= (int) s.size()) return 0;
            const float f = (float) (p - k);
            return s[(size_t) k] * (1 - f) + s[(size_t) k + 1] * f;
        }

        void llamada()                                  // en «siguiente» (instante real)
        {
            float in[2][1024] {}, out[2][1024] {};
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i)
                    if (cable[c].de != nullptr)
                        in[c][i] = cable[c].de->suena (cable[c].canal, siguiente - (block - i + hwIn) * segundos());
            const float* pi[] { in[0], in[1] };
            float* po[] { out[0], out[1] };
            cb->audioDeviceIOCallbackWithContext (pi, 2, po, 2, block, {});
            for (int c = 0; c < 2; ++c) salidas[c].insert (salidas[c].end(), out[c], out[c] + block);
            siguiente += block * segundos();
        }

        juce::StringArray getOutputChannelNames() override      { return { "1", "2" }; }
        juce::StringArray getInputChannelNames() override       { return { "1", "2" }; }
        juce::Array<double> getAvailableSampleRates() override  { return { 44100.0, 48000.0 }; }
        juce::Array<int> getAvailableBufferSizes() override     { return { 128, 256, 512 }; }
        int getDefaultBufferSize() override                     { return 256; }
        juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int b) override
        {
            if (errorAlAbrir.isNotEmpty()) return errorAlAbrir;
            block = b; abierta = true; return {};
        }
        void close() override                                   { stop(); abierta = false; }
        bool isOpen() override                                  { return abierta; }
        void start (juce::AudioIODeviceCallback* c) override
        {
            c->audioDeviceAboutToStart (this);
            cb = c; inicio = siguiente = simulado + 0.001 + block * segundos() * 0.37;
            for (auto& s : salidas) s.clear();
        }
        void stop() override                                    { if (auto* c = std::exchange (cb, nullptr)) c->audioDeviceStopped(); }
        bool isPlaying() override                               { return cb != nullptr; }
        juce::String getLastError() override                    { return {}; }
        int getCurrentBufferSizeSamples() override              { return block; }
        double getCurrentSampleRate() override                  { return 48000; }
        int getCurrentBitDepth() override                       { return 24; }
        juce::BigInteger getActiveOutputChannels() const override   { return 3; }
        juce::BigInteger getActiveInputChannels() const override    { return 3; }
        int getOutputLatencyInSamples() override                { return saysOut + block; }
        int getInputLatencyInSamples() override                 { return saysIn + block; }
    };

    /** Hace de motor: una entrada a cada salida, para saber que canales llegan. */
    struct Motor : public juce::AudioIODeviceCallback
    {
        int entradas = -1, salidas = -1;
        bool arrancado = false;
        void audioDeviceIOCallbackWithContext (const float* const*, int i, float* const*, int o, int, const juce::AudioIODeviceCallbackContext&) override { entradas = i; salidas = o; }
        void audioDeviceAboutToStart (juce::AudioIODevice*) override    { arrancado = true; }
        void audioDeviceStopped() override                              { arrancado = false; }
    };

    void correr (std::vector<Falsa*> t, double segundos)
    {
        static juce::Random rnd (11);
        const double hasta = simulado + segundos;

        for (;;)
        {
            Falsa* f = nullptr;
            for (auto* x : t) if (x != nullptr && x->isPlaying() && (f == nullptr || x->siguiente < f->siguiente)) f = x;
            if (f == nullptr || f->siguiente > hasta) break;
            simulado = juce::jmax (simulado, f->siguiente + rnd.nextDouble() * 0.0003);
            f->llamada();
        }

        simulado = juce::jmax (simulado, hasta);
    }
}

int pruebasTarjetaAgregada()
{
    malas = 0;
    const auto relojReal = AggregateDevice::now;
    AggregateDevice::now = [] { return simulado; };

    AggregateCard a, b;
    a.output = "Altavoces (Focusrite USB Audio)";       a.input = "Analogue 1 + 2 (Focusrite USB Audio)";
    b.output = "Altavoces (2- Focusrite USB Audio)";    b.input = "Analogue 1 + 2 (2- Focusrite USB Audio)";
    ver (a.getName() == "Focusrite USB Audio" && b.getName() == "2- Focusrite USB Audio", "nombre de cada tarjeta");

    AggregateConfig config { { a, b } };
    config.cards[1].inputDelay = 12.5;
    config.cards[1].measuredRate = 48000; config.cards[1].measuredBuffer = 256;
    const auto leida = AggregateConfig::fromString (config.toString());
    ver (leida.cards.size() == 2 && leida.cards[1].input == b.input && leida.cards[1].inputDelay == 12.5 && leida.cards[1].isMeasured (48000, 256)
          && ! leida.cards[1].isMeasured (48000, 512), "la configuracion se guarda y se lee");
    config.cards[1] = b;

    Falsa* fa = nullptr; Falsa* fb = nullptr;
    juce::String errorExclusiva, errorCompartida;
    auto fabrica = [&] (const AggregateCard& c, bool exclusiva) -> std::unique_ptr<juce::AudioIODevice>
    {
        auto f = std::make_unique<Falsa> (c.getName());
        const bool primera = c.output == a.output;
        (primera ? fa : fb) = f.get();
        f->ppm = primera ? 30 : -45;
        f->hwIn = primera ? 40 : 95;    f->saysIn = primera ? 30 : 20;
        f->hwOut = primera ? 50 : 23;   f->saysOut = primera ? 60 : 70;
        if (! primera) f->errorAlAbrir = exclusiva ? errorExclusiva : errorCompartida;
        return f;
    };

    juce::BigInteger todos;
    todos.setRange (0, 32, true);

    /** Un paso del asistente: pone el cable y mide. */
    auto medir = [&] (AggregateDevice& d, const DelayWizard::Step& s)
    {
        for (auto* f : { fa, fb }) for (auto& c : f->cable) c = {};
        auto* entrada = s.input < 2 ? fa : fb;
        entrada->cable[s.input % 2] = { s.output < 2 ? fa : fb, s.output % 2 };
        d.startProbe (s.output, s.input);
        for (int i = 0; i < 40 && d.isProbeRunning(); ++i) correr ({ fa, fb }, 0.05);
        return d.getProbeResult();
    };

    AggregateConfig medida;
    {
        AggregateDevice d (config, fabrica);
        ver (d.getInputChannelNames().size() == 4 && d.getOutputChannelNames().size() == 4 && d.getInputChannelNames()[2] == "2- Focusrite USB Audio 1",
             "dos tarjetas de 2 x 2: 4 entradas y 4 salidas");
        Motor m;
        ver (d.open (todos, todos, 48000, 256).isEmpty() && d.isOpen(), "se abren");
        d.start (&m);
        correr ({ fa, fb }, 20.0);
        const auto st = d.getStatus();
        ver (m.entradas == 4 && m.salidas == 4 && m.arrancado, "el motor recibe los 8 canales");
        ver (st[1].state == AggregateDevice::State::exclusive && st[1].locked && st[1].dropouts == 0 && std::abs (st[1].driftPpm + 75) < 8,
             "la segunda sigue a la primera [deriva " + juce::String (st[1].driftPpm, 1) + " ppm]");
        ver (! st[1].measured && ! st[0].measured, "sin medir, lo dice");

        DelayWizard w (st);
        ver (w.getSteps().size() == 3, "el asistente: tres pasos con dos tarjetas");
        juce::String txt;
        for (size_t i = 0; i < w.getSteps().size(); ++i)
        {
            const auto r = medir (d, w.getSteps()[i]);
            txt << (i > 0 ? ", " : "") << juce::String (r.samples, 1);
            if (r.found) w.setResult ((int) i, r.samples);
        }
        std::cout << "       medidas: " << txt << std::endl;
        medida = w.apply (d.getConfig(), 48000, 256, d.getInputLatencyInSamples() + d.getOutputLatencyInSamples());

        // Sin cable
        for (auto* f : { fa, fb }) for (auto& c : f->cable) c = {};
        d.startProbe (0, 0);
        for (int i = 0; i < 40 && d.isProbeRunning(); ++i) correr ({ fa, fb }, 0.05);
        ver (! d.getProbeResult().found, "sin cable no da por buena la medida");
        d.stop();
        ver (! m.arrancado, "se para");
    }
    {
        AggregateDevice d (medida, fabrica);
        Motor m;
        d.open (todos, todos, 48000, 256);
        d.start (&m);
        correr ({ fa, fb }, 20.0);
        const auto st = d.getStatus();
        ver (st[0].measured && st[1].measured, "despues, consta como medida");
        DelayWizard w (st);
        const double total = medir (d, w.getSteps()[0]).samples, entrada = medir (d, w.getSteps()[1]).samples, salida = medir (d, w.getSteps()[2]).samples;
        const int dice = d.getInputLatencyInSamples() + d.getOutputLatencyInSamples();
        ver (std::abs (entrada - total) < 1.5 && std::abs (salida - total) < 1.5,
             "alineadas: graban y suenan a la vez [" + juce::String (entrada - total, 2) + " y " + juce::String (salida - total, 2) + " muestras]");
        ver (std::abs (total - dice) < 1.0, "y lo grabado cae en su sitio [" + juce::String (total, 1) + " medido, " + juce::String (dice) + " declarado]");
        d.stop();
    }

    // Sin modo exclusivo: compartido y con aviso; y si tampoco, sigue sin ella
    {
        errorExclusiva = "en uso por otro programa";
        AggregateDevice d (config, fabrica);
        Motor m;
        ver (d.open (todos, todos, 48000, 256).isEmpty(), "una no admite el exclusivo: se abre igual");
        ver (d.getStatus()[1].state == AggregateDevice::State::shared && d.getStatus()[1].problem == errorExclusiva, "en compartido, y dice por que");
        d.start (&m);
        correr ({ fa, fb }, 2.0);
        ver (d.getStatus()[1].locked, "y funciona");
        d.close();
        errorCompartida = "no responde";
        ver (d.open (todos, todos, 48000, 256).isEmpty() && d.getStatus()[1].state == AggregateDevice::State::failed, "tampoco compartido: sigue con las demas");
        d.start (&m);
        correr ({ fa }, 0.5);
        ver (m.entradas == 4, "y sus canales, callados");
    }

    AggregateDevice::now = relojReal;
    return malas;
}
