#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/**
    Proceso de los plugins basicos de Studio (0.40). C++ puro, sin JUCE ni Tracktion: se prueba aparte.
    Todo trabaja con uno o dos canales, no reserva memoria al procesar y suaviza los cambios de los controles.
*/
namespace txs::basics
{
constexpr double pi = 3.14159265358979323846;

inline float toGain (float db)      { return std::pow (10.0f, db * 0.05f); }
inline float toDb (float gain)      { return 20.0f * std::log10 (std::max (gain, 1.0e-6f)); }

/** Sigue a su objetivo sin escalones. */
struct Smooth
{
    float value = 0.0f, target = 0.0f, k = 1.0f;

    void prepare (double rate, double ms = 20.0)    { k = 1.0f - (float) std::exp (-1.0 / (0.001 * ms * rate)); }
    void set (float v, bool now = false)            { target = v; if (now) value = v; }
    float next()                                    { return value += (target - value) * k; }
    void skip (int n)                               { value = target + (value - target) * std::pow (1.0f - k, (float) n); }
};

//==============================================================================
/** Filtro de segundo orden. Campanas y pasos «ajustados» (Vicanek, 2016): clavan la curva analogica tambien arriba del todo. */
struct Coeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static Coeffs bell (double f, double db, double q, double rate);
    static Coeffs lowPass (double f, double q, double rate);
    static Coeffs highPass (double f, double q, double rate);
    static Coeffs lowShelf (double f, double db, double rate);
    static Coeffs highShelf (double f, double db, double rate);
    double magnitude (double f, double rate) const;
};

struct Biquad
{
    double z1 = 0, z2 = 0;

    void reset()        { z1 = z2 = 0; }

    float process (float x, const Coeffs& c)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }
};

struct OnePole      // paso bajo de 6 dB
{
    float z = 0.0f, k = 1.0f;

    void set (double f, double rate)    { k = 1.0f - (float) std::exp (-2.0 * pi * std::min (f, 0.49 * rate) / rate); }
    float low (float x)                 { return z += (x - z) * k; }
    float high (float x)                { return x - low (x); }
};

/** Linea de retardo con lectura fraccionaria. */
struct Line
{
    std::vector<float> data;
    int mask = 0, pos = 0;

    void prepare (int longest)
    {
        int size = 16;
        while (size < longest + 4) size *= 2;
        data.assign ((size_t) size, 0.0f);
        mask = size - 1;
        pos = 0;
    }

    void clear()                        { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x)                 { pos = (pos + 1) & mask; data[(size_t) pos] = x; }
    float at (int delay) const          { return data[(size_t) ((pos - delay) & mask)]; }       // 0: la ultima que ha entrado

    float at (float delay) const        // Hermite de 4 puntos
    {
        const int i = (int) delay;
        const float f = delay - (float) i, y0 = at (std::max (0, i - 1)), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

/** Seco y efecto: hasta el 50 % sube el efecto con el seco entero; de ahi en adelante baja el seco. */
inline void mixGains (float percent, float& dry, float& wet)
{
    const float m = percent * 0.01f;
    dry = std::min (1.0f, 2.0f - 2.0f * m);
    wet = std::min (1.0f, 2.0f * m);
}

//==============================================================================
class Eq
{
public:
    struct Settings
    {
        float lowCut = 20, lowCutSlope = 0, lowFreq = 100, lowGain = 0;             // corte en 20 Hz: apagado. Pendiente: 0 = 12, 1 = 24 dB/oct
        std::array<float, 3> freq { 250, 1000, 4000 }, gain { 0, 0, 0 }, q { 1, 1, 1 };
        float highFreq = 10000, highGain = 0, highCut = 20000, highCutSlope = 0;    // corte en 20 kHz: apagado
        float output = 0;
    };

    static constexpr int numFilters = 9;        // dos por corte, tres campanas y dos estantes
    using Filters = std::array<Coeffs, numFilters>;
    static int design (const Settings&, double rate, Filters&);        // cuantos hacen algo (van los primeros)
    static double response (const Settings&, double f, double rate);    // ganancia lineal, sin la salida

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const Settings&);

private:
    static Filters all (const Settings&, double rate, std::array<bool, numFilters>& used);
    double sampleRate = 48000;
    bool first = true;
    std::array<Smooth, 16> smooth;
    std::array<bool, numFilters> wasUsed {};
    std::array<std::array<Biquad, numFilters>, 2> state;
    Smooth out;
};

//==============================================================================
class Compressor
{
public:
    struct Settings { float threshold = -18, ratio = 3, attack = 10, release = 120, knee = 6, makeup = 0, mix = 100, keyLowCut = 20; bool automatic = false; };

    void prepare (double rate);
    void reset();
    /** «key»: lo que mide el nivel (la propia senal, si es nulo). Devuelve la reduccion maxima del bloque, en dB (>= 0). */
    float process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings&);

    static float curve (float inputDb, const Settings&);                // nivel de salida, sin la ganancia
    static float automaticMakeup (const Settings&);
    float inputPeak = 0.0f;                                             // nivel que ha medido en el ultimo bloque (lineal)

private:
    double sampleRate = 48000;
    float gr = 0.0f, hold = 0.0f;
    std::array<Biquad, 2> keyFilter;
    Smooth makeup, mix;
};

//==============================================================================
/** Filtro de variables de estado (Simper): aguanta que le cambien la frecuencia y la ganancia en marcha. */
struct StateFilter
{
    struct Shape { float a1 = 1, a2 = 0, a3 = 0, m1 = 0; };

    static Shape bell (double f, double db, double q, double rate);     // la misma campana que Coeffs::bell
    static Shape bandPass (double f, double q, double rate);            // 0 dB en el centro

    void reset()        { s1 = s2 = 0; }
    float middle (float x, const Shape& c)                              // la parte de banda, con su ganancia m1
    {
        const float v3 = x - s2, v1 = c.a1 * s1 + c.a2 * v3, v2 = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        return c.m1 * v1;
    }

    float s1 = 0, s2 = 0;
};

/** Ecualizador dinamico: tres campanas que solo actuan cuando su zona pasa del umbral. Con llave, manda la otra pista. */
class DynamicEq
{
public:
    static constexpr int bands = 3, step = 32;          // la ganancia de cada campana se recalcula cada 32 muestras

    struct Settings
    {
        std::array<float, bands> freq { 250, 1800, 6000 }, q { 1, 1, 1 }, threshold { -30, -30, -30 }, amount { 0, 0, 0 };
        float attack = 15, release = 180, output = 0;
        bool listen = false;                            // oir lo que mide (la llave, o la propia senal), solo en sus bandas
    };

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings&);

    static float gainFor (float levelDb, float threshold, float amount);
    std::array<float, bands> gain {}, level {};         // dB de ahora: lo que hace cada campana y lo que mide

private:
    double sampleRate = 48000;
    std::array<float, bands> hold {}, octave {}, width {};             // frecuencia (log2) y Q, suavizadas
    std::array<std::array<StateFilter, bands>, 2> detector, second, bell;
    bool first = true;
    Smooth out;
    int left = 0;
    std::array<StateFilter::Shape, bands> pass, shape;
    std::array<bool, bands> active {};
};

//==============================================================================
/** Baja esta pista mientras suena la llave. Sin llave no hace nada. */
class Ducker
{
public:
    struct Settings { float threshold = -36, amount = 9, attack = 60, hold = 250, release = 500, keyLowCut = 80; };

    void prepare (double rate);
    void reset();
    float process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings&);     // dB que baja
    static float target (float levelDb, const Settings&);
    float keyLevel = -100.0f;

private:
    double sampleRate = 48000;
    float gr = 0.0f, follow = 0.0f, held = 0.0f;
    int waiting = 0;
    std::array<Biquad, 2> filter;
};

//==============================================================================
/** Reverberacion: difusores y ocho lineas cruzadas (FDN), con las primeras reflexiones aparte. */
class Reverb
{
public:
    enum Type { room, hall, plate };
    struct Settings { int type = room; float preDelay = 15, decay = 1.8f, size = 60, damping = 6000, lowCut = 120, width = 100, mix = 25; };

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const Settings&);

private:
    static constexpr int lines = 8, diffusers = 4;
    double sampleRate = 48000;
    std::array<Line, lines> line;
    std::array<OnePole, lines> damp;
    std::array<std::array<Line, diffusers>, 2> diffuser;
    std::array<Line, 2> pre;
    std::array<OnePole, 2> low;
    std::array<Smooth, lines> length;
    Smooth preLength, dry, wet, width;
    double phase = 0;
    bool first = true;
};

//==============================================================================
class Delay
{
public:
    struct Settings { float timeMs = 350, feedback = 35, lowCut = 150, highCut = 6000, mix = 25; bool pingPong = false; };
    static constexpr float longest = 4000.0f;       // ms

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const Settings&);

private:
    double sampleRate = 48000;
    std::array<Line, 2> line;
    std::array<OnePole, 2> low, high;
    float current = -1, next = -1, fade = 0;        // al cambiar el tiempo se pasa de una lectura a otra, sin cambiar el tono
    Smooth feedback, dry, wet;
};

//==============================================================================
class Chorus
{
public:
    struct Settings { float rate = 0.6f, depth = 40, delay = 12, width = 100, lowCut = 120, mix = 50; int voices = 3; };
    static constexpr int maxVoices = 4;

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const Settings&);
    static float delayOf (int voice, double phase, const Settings&);    // ms
    double phase = 0;

private:
    double sampleRate = 48000;
    std::array<Line, 2> line;
    std::array<OnePole, 2> low;
    Smooth depth, delay, width, dry, wet;
    std::array<Smooth, maxVoices> level;
};

//==============================================================================
class Phaser
{
public:
    struct Settings { float rate = 0.3f, depth = 70, centre = 700, feedback = 40, spread = 90, mix = 50; int stages = 6; };
    static constexpr int maxStages = 8;

    void prepare (double rate);
    void reset();
    void process (float* const* ch, int channels, int n, const Settings&);
    static double frequency (double phase, const Settings&);            // donde esta el barrido
    static double response (double f, double phase, const Settings&, double rate);
    double phase = 0;

private:
    double sampleRate = 48000;
    std::array<std::array<float, maxStages>, 2> state {};
    std::array<float, 2> last {};
    Smooth depth, centre, feedback, dry, wet;
};
}
