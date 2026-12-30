#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <functional>
#include <vector>

/**
    Ajustar una musica a una duracion (0.71). Busca donde se puede saltar de un punto a otro sin que se note: los dos en la misma
    posicion del compas y con lo de antes y lo de despues parecido en armonia, timbre y nivel. El principio y el final, con su cola,
    son los de verdad. Lo que falte o sobre se ajusta con un estiramiento de hasta un 2 %, sin cambiar el tono.

    Aqui solo hay calculo, sin sesion: vale para cualquier hilo.
*/
namespace txs::MusicFit
{
struct Audio
{
    juce::AudioBuffer<float> samples;       // uno o dos canales
    double rate = 48000.0;
    double seconds() const                  { return samples.getNumSamples() / rate; }
};

/** Una palabra cantada: mejor no cortar encima. */
struct Sung { double start = 0.0, end = 0.0; };

struct Map
{
    double seconds = 0.0;                   // hasta donde suena, con la cola
    double tailStart = 0.0;                 // desde aqui la cola ya esta 35 dB por debajo: se puede recortar con un fundido
    double bpm = 0.0;
    int metre = 4;                          // pulsos por compas: 3 o 4
    int first = 0;                          // primer pulso que cae en el uno
    float pulse = 0.0f, bar = 0.0f;         // 0 a 1: lo claros que estan el pulso y el compas
    std::vector<double> beats;
    std::vector<int> keys;                  // por pulso: 0 a 11 mayor, 12 a 23 menor, -1 sin saberlo
    double changesKeyAt = -1.0;             // donde cambia de tonalidad para no volver
    std::vector<Sung> sung;

    // Para comparar pulsos
    std::vector<std::array<float, 12>> chroma;
    std::vector<std::array<float, 32>> timbre;
    std::vector<float> level;
    float usual = 1.0f;                     // lo que se diferencian dos pulsos cualesquiera de esta musica

    double barSeconds() const               { return bpm > 0.0 ? metre * 60.0 / bpm : 0.0; }
    int barOf (int beat) const              { return beat >= first ? (beat - first) / metre : -1; }
    int placeInBar (int beat) const         { return ((beat - first) % metre + metre) % metre; }
};

using Stop = std::function<bool()>;
Map analyse (const Audio&, const std::vector<Sung>& = {}, const Stop& = {});

/** Se deja de oir en «out» y se sigue desde «in». */
struct Join
{
    int from = 0, to = 0;                   // pulsos
    double out = 0.0, in = 0.0;             // segundos en el original, centro del fundido
    double fade = 0.02;
    float cost = 0.0f;                      // 0: no se nota; 1: como saltar a cualquier sitio
    float match = 0.0f;                     // -1 a 1: parecido de las dos ondas en la union
    bool sameKey = true, onSung = false;
};

enum class Trust { high, medium, low };

struct Plan
{
    std::vector<Join> joins;
    double target = 0.0;
    double stretch = 1.0;                   // 1.01: un 1 % mas larga
    double end = 0.0;                       // donde acaba el original que se usa (recorta la cola si es menor que Map::seconds)
    float cost = 0.0f;
    Trust trust = Trust::low;
    juce::String why;

    double raw() const;                     // sin estirar
    /** Lo que dura con el estiramiento o sin el. El clip dura justo target; si esto es menos, acaba en silencio. */
    double sounding() const                 { return raw() * stretch; }
};

struct Advice
{
    std::vector<Plan> plans;                // hasta tres, la mejor delante
    juce::StringArray warnings;             // sin pulso claro, cambia de tonalidad, voz cantada
    bool hopeless = false;                  // no hay forma: ni la menos mala
};

constexpr double mostStretch = 0.02;

Advice propose (const Map&, const Audio&, double target, const Stop& = {});

/** La union, un compas antes o despues, sin cambiar la duracion. false si no cabe. */
bool moveJoin (const Map&, const Audio&, Plan&, int index, int bars);
void withoutStretch (const Map&, Plan&);
bool fitStretch (const Map&, Plan&);         // otra vez con el estiramiento justo
void judge (const Map&, Plan&);             // confianza y por que

/** Un trozo del resultado. from y length, en el audio que se usa (el original o el estirado); at, desde el principio. */
struct Piece { double from = 0.0, length = 0.0, at = 0.0, fadeIn = 0.0, fadeOut = 0.0; bool smooth = false; };      // smooth: ondas distintas, fundido de igual potencia

/** La musica entera estirada, exacta a la muestra en cada union. Solo mueve trozos de unos milisegundos: el tono no cambia. */
juce::AudioBuffer<float> stretched (const Audio&, const Plan&);
std::vector<Piece> pieces (const Audio&, const Plan&);

/** Todo montado, para oirlo antes de ponerlo. */
juce::AudioBuffer<float> mount (const Audio&, const Plan&);
juce::String keyName (int);
} // namespace txs::MusicFit
