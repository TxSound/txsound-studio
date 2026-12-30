#pragma once

#include <juce_dsp/juce_dsp.h>
#include <functional>
#include <optional>
#include <vector>

/**
    Desfase entre dos grabaciones del mismo sonido (0.68): camara y grabadora, dos micros, guia y audio bueno. Sin sesion ni
    interfaz, para usarlo tambien desde otros sitios (el alineador de fase).

    Primero, aproximado (10 ms): como sube y baja la energia de siete bandas, que se parece aunque los micros, la sala y el nivel
    sean muy distintos. Despues, exacto: correlacion con el espectro igualado (GCC-PHAT) en varios puntos de la toma. Los puntos
    dicen tambien si los relojes van distintos (deriva), si hay saltos y si encaja en mas de un sitio.

    No sirve para dos interpretaciones distintas: lo que busca es el mismo sonido.
*/
namespace txs::SyncFinder
{
/** Audio en mono. read: lo que caiga fuera, a cero; false si no se puede leer. Se llama desde un solo hilo. */
struct Audio
{
    double rate = 48000.0;
    juce::int64 length = 0;
    std::function<bool (juce::int64 start, int num, float* dest)> read;

    double seconds() const      { return rate > 0.0 ? (double) length / rate : 0.0; }
};

struct Options
{
    double from = -1.0e9, to = 1.0e9;       // desfases que valen, en segundos
    std::optional<double> expected;         // donde esta ahora: si encaja igual en varios sitios, el mas cercano
    double maxDriftPpm = 400.0;
};

enum class Trust { none, low, medium, high };
enum class Polarity { same, inverted, unclear };

enum class Why
{
    ok,
    repeats,            // encaja en mas de un sitio (musica que se repite)
    rough,              // se parecen, pero no a la muestra: puede que no sean el mismo sonido
    jumps,              // el desfase cambia de golpe a mitad
    unrelated, silent, tooShort, unreadable, cancelled
};

struct Jump { double at = 0.0, seconds = 0.0; };        // segundos de la segunda toma; cuanto cambia el desfase

struct Result
{
    Trust trust = Trust::none;
    Why why = Why::unrelated;

    /** El instante t de la segunda toma suena en  offset + t * (1 + driftPpm / 1e6)  de la primera. */
    double offset = 0.0, driftPpm = 0.0;
    bool driftKnown = false;                // hay toma de sobra para medirla. Si no, driftPpm es 0
    double driftError = 0.0;                // ppm
    double error = 0.0;                     // segundos: lo que se separan los puntos de esa recta
    double from = 0.0, to = 0.0;            // el trozo de la segunda toma que coincide con la primera
    Polarity polarity = Polarity::unclear;
    std::vector<Jump> jumps;
    std::vector<double> others;             // los otros desfases en los que tambien encaja
    int points = 0, agreeing = 0;

    bool found() const                      { return trust != Trust::none; }
    double at (double t) const              { return offset + t * (1.0 + driftPpm * 1.0e-6); }
    double driftAtEnd() const               { return (to - from) * driftPpm * 1.0e-6; }      // segundos ganados de punta a punta
};

/** La toma que manda. Se analiza una vez y se comparan con ella las demas. */
class Master
{
public:
    explicit Master (Audio);
    ~Master();

    /** Cualquier hilo, de una en una. progress: de 0 a 1; false para cancelar. */
    Result find (const Audio& other, const Options& = {}, const std::function<bool (double)>& progress = {});

private:
    struct Shape;
    Audio audio;
    std::unique_ptr<Shape> shape;
};

/** Lee n muestras a 'rate' desde el instante t, avanzando 'speed' segundos del audio por segundo. false: no se puede leer. */
bool readAt (const Audio&, double t, double speed, double rate, int n, std::vector<float>& out);

/** Lee en instantes que no caen en una muestra: filtro sinc largo, sin retardo. Vale para cambiar la velocidad unas ppm. */
class Interpolator
{
public:
    explicit Interpolator (double cutoff = 1.0, int halfLength = 64);
    int margin() const                      { return half; }

    /** in[0] es la muestra 'first'. Hacen falta margin() muestras de mas a cada lado de pos. */
    float at (const float* in, juce::int64 first, double pos) const;

private:
    static constexpr int phases = 1024;
    int half, taps;
    std::vector<float> table;
};
} // namespace txs::SyncFinder
