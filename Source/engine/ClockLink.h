#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace txs
{

/**
    Reloj de una tarjeta visto desde el ordenador: cuantas muestras lleva en cada instante.
    Las llamadas de la tarjeta llegan con unas decimas de milisegundo de mas o de menos; un lazo de segundo orden
    (F. Adriaensen, "Using a DLL to filter time") quita ese temblor y mide la velocidad real del reloj.

    Escribe un solo hilo (el de la tarjeta) y lee cualquiera, sin bloqueos.
*/
class CardClock
{
public:
    void prepare (double rate);

    /** En cada llamada de la tarjeta, antes de tocar el audio. now: segundos, el mismo origen para todas las tarjetas. */
    void tick (double now, int numSamples);

    struct Reading
    {
        double time = 0, position = 0, rate = 0;        // en «time» la tarjeta llevaba «position» muestras, a «rate» por segundo
        std::uint32_t epoch = 0;                        // cambia cuando la tarjeta se para o salta
        double seconds = 0;                             // desde el ultimo arranque del lazo

        double positionAt (double t) const              { return position + (t - time) * rate; }
    };

    Reading read() const;

private:
    void publish();

    double nominal = 48000;
    double time = 0, perSample = 1.0 / 48000, position = 0, elapsed = 0;
    std::uint32_t epoch = 0;
    bool started = false;

    std::atomic<std::uint32_t> seq { 0 }, aEpoch { 0 };
    std::atomic<double> aTime { 0 }, aPosition { 0 }, aRate { 0 }, aSeconds { 0 };
};

/**
    Lleva audio de una tarjeta (la que escribe) a otra (la que lee), cada una con su reloj, con un retardo fijo.
    El lector persigue la posicion del reloj del escritor menos el retardo, y remuestrea para seguirlo: la deriva
    no se acumula y el retardo es siempre el mismo.
*/
class ClockLink
{
public:
    static constexpr int taps = 48, phases = 512;

    /** delay: en muestras, entre lo escrito y lo leido (como minimo, minimumDelay). */
    void prepare (int numChannels, double rate, int writerBlock, int readerBlock, double delay);

    static double minimumDelay (double rate, int writerBlock, int readerBlock);

    void write (const float* const* data, int numChannels, int numSamples);

    /** Rellena data (lo sustituye). Con el reloj del lector ya al dia (tick) en esta misma llamada. */
    void read (float* const* data, int numChannels, int numSamples, const CardClock& writer, const CardClock& reader);

    int getDropouts() const                             { return dropouts.load (std::memory_order_relaxed); }
    double getRatio() const                             { return shownRatio.load (std::memory_order_relaxed); }
    bool isLocked() const                               { return locked.load (std::memory_order_relaxed); }

private:
    static const std::vector<float>& table();

    std::vector<std::vector<float>> ring;
    int mask = 0, readerBlockSize = 0;
    double sampleRate = 48000, delay = 0, readPosition = 0;
    std::uint32_t writerEpoch = 0, readerEpoch = 0;
    bool running = false;
    float gain = 0, gainStep = 0.01f;
    std::atomic<std::int64_t> written { 0 };
    std::atomic<int> dropouts { 0 };
    std::atomic<double> shownRatio { 1.0 };
    std::atomic<bool> locked { false };
};

/**
    Medida del retardo con un cable: barrido corto por una salida, y se busca en lo que llega por una entrada.
*/
namespace DelayProbe
{
    /** Barrido de 0,1 s entre 300 Hz y 8 kHz, a -12 dB. */
    std::vector<float> signal (double rate);

    struct Result { bool found = false; double samples = 0; float quality = 0, level = 0; };

    /** recorded: desde el instante en que empezo a salir la senal. */
    Result find (const std::vector<float>& sent, const std::vector<float>& recorded);
}

} // namespace txs
