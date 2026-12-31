#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    «Comprobar salidas» (Ajustes > Audio, 0.71.1): escucha unos segundos lo que Studio manda a cada salida de la tarjeta, justo antes de
    entregarlo, y lo compara con la mezcla. Sirve para saber si un sonido raro sale de Studio (y de que parte) o viene de despues: el
    controlador, el mezclador de la tarjeta o los altavoces.

    Mientras no se comprueba no hay nada enganchado. En el hilo de audio solo copia.
*/
class OutputCheck
{
public:
    enum Source { preview, connect, numSources };

    /** Pone la toma de la mezcla en el grafo. Una vez, al arrancar. */
    static void install();

    explicit OutputCheck (te::Edit&, double seconds = 10.0);
    ~OutputCheck();

    bool isDone() const                 { return captured >= wanted; }
    double progress() const             { return wanted > 0 ? juce::jmin (1.0, (double) captured / wanted) : 1.0; }

    struct Channel { juce::String name; float peakDb = -200.0f, rmsDb = -200.0f; bool broken = false; };

    struct Report
    {
        std::vector<Channel> channels;                  // lo que manda la sesion a cada salida
        float extraDb[numSources] { -200.0f, -200.0f }; // lo que suman la escucha previa de Medios y Connect
        float masterDb = -200.0f;                       // pico de la mezcla
        bool compared = false, roomCompared = false;
        float differenceDb = -200.0f, roomDifferenceDb = -200.0f;       // pico de la diferencia con la mezcla
        int delay = 0;                                  // muestras entre la mezcla y la salida
        juce::StringArray verdict;
        juce::String text;
    };

    /** Cuando ha acabado (o antes, con lo que haya). Se desengancha. */
    Report finish();

    static juce::File folder();
    /** Lo guarda en folder(). */
    static juce::File save (const Report&);

    /** Hilo de audio: lo que suena aparte de la sesion. Sin comprobacion en marcha no hace nada. */
    static void heard (Source, const float* const* out, int numOut, int num) noexcept;

    /** Pruebas: algo que se suma por el par del Master detras de la mezcla. */
    static inline float extraForTests = 0.0f;

private:
    struct Tap;
    void detach();

    te::Edit& edit;
    te::Engine& engine;
    double rate = 48000.0;
    int wanted = 0;
    std::atomic<int> captured { 0 };
    int mainLeft = 0, mainRight = 1, roomLeft = -1, roomRight = -1;
    juce::AudioBuffer<float> master, main, room, block;
    int blockUsed = 0;
    std::vector<float> peaks;
    std::vector<double> powers;
    std::vector<char> broken;
    std::atomic<float> extras[numSources] {};
    juce::SpinLock lock;
    te::LevelMeasurer::Client client;
    static inline std::atomic<OutputCheck*> running { nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutputCheck)
};

} // namespace txs
