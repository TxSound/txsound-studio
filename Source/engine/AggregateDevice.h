#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "ClockLink.h"
#include <functional>
#include <memory>

namespace txs
{

/**
    Tarjetas agregadas: varias tarjetas a la vez como si fueran una (dos de 2x2 = 4 entradas y 4 salidas).

    La primera es la principal: su reloj manda y en su hilo trabaja el motor. Las demas van con el suyo y un ClockLink
    en cada sentido las sigue. Se abren en modo exclusivo; la que no lo admite, en modo compartido, y se avisa.
    Todas quedan alineadas con el retardo medido por el asistente (DelayWizard) o, si no, con el que declara cada controlador.

    Para el motor es un AudioIODevice mas (un tipo mas en Ajustes > Audio). Sin nada propio de Windows: usa los tipos de JUCE.
*/
struct AggregateCard
{
    juce::String output, input;                 // nombres de los dispositivos del sistema; vacio = no se usa
    double inputDelay = 0, outputDelay = 0;     // medidos: muestras que hay que sumar a lo que declara el controlador
    double measuredRate = 0;                    // con que frecuencia y bufer se midio (0 = sin medir)
    int measuredBuffer = 0;

    juce::String getName() const;               // el de la tarjeta, sin «Altavoces (…)»
    bool isMeasured (double rate, int buffer) const     { return measuredRate == rate && measuredBuffer == buffer && buffer > 0; }
};

struct AggregateConfig
{
    std::vector<AggregateCard> cards;           // la primera, la principal

    juce::String toString() const;
    static AggregateConfig fromString (const juce::String&);
};

class AggregateDevice : public juce::AudioIODevice
{
public:
    /** Crea una tarjeta del sistema (exclusive o compartida); nullptr si no puede. */
    using Factory = std::function<std::unique_ptr<juce::AudioIODevice> (const AggregateCard&, bool exclusive)>;

    static constexpr const char* deviceName = "TxSound: tarjetas agregadas";

    AggregateDevice (const AggregateConfig&, Factory);
    ~AggregateDevice() override;

    enum class State { closed, exclusive, shared, failed };

    struct Status
    {
        juce::String name, problem;
        State state = State::closed;
        int inputs = 0, outputs = 0, dropouts = 0;
        double driftPpm = 0;                    // respecto a la principal
        bool main = false, locked = false, measured = false;
        int firstInput = 0, firstOutput = 0;    // su primer canal en el conjunto
    };

    std::vector<Status> getStatus() const;

    //==========================================================================
    // Medida del retardo: suena un barrido por una salida y se graba una entrada; el motor calla mientras tanto.
    bool startProbe (int outputChannel, int inputChannel);
    bool isProbeRunning() const                         { return probeState.load() == 1; }
    void cancelProbe();
    /** Tras isProbeRunning() == false. */
    DelayProbe::Result getProbeResult();

    const AggregateConfig& getConfig() const            { return config; }

    static double (*now)();                             // segundos; las pruebas ponen el suyo

    //==========================================================================
    juce::StringArray getOutputChannelNames() override  { return outputNames; }
    juce::StringArray getInputChannelNames() override   { return inputNames; }
    juce::Array<double> getAvailableSampleRates() override;
    juce::Array<int> getAvailableBufferSizes() override;
    int getDefaultBufferSize() override;
    juce::String open (const juce::BigInteger& inputs, const juce::BigInteger& outputs, double rate, int buffer) override;
    void close() override;
    bool isOpen() override                              { return opened; }
    void start (juce::AudioIODeviceCallback*) override;
    void stop() override;
    bool isPlaying() override                           { return callback.load() != nullptr; }
    juce::String getLastError() override                { return lastError; }
    int getCurrentBufferSizeSamples() override          { return blockSize; }
    double getCurrentSampleRate() override              { return sampleRate; }
    int getCurrentBitDepth() override;
    juce::BigInteger getActiveOutputChannels() const override   { return activeOutputs; }
    juce::BigInteger getActiveInputChannels() const override    { return activeInputs; }
    int getOutputLatencyInSamples() override            { return reportedOutput; }
    int getInputLatencyInSamples() override             { return reportedInput; }
    int getXRunCount() const noexcept override;

private:
    struct Card;
    friend struct Card;

    void mainCallback (const float* const* in, int numIn, float* const* out, int numOut, int n);
    void runProbe (int n);
    void releaseCards();
    void align();

    AggregateConfig config;
    Factory factory;
    std::vector<std::unique_ptr<Card>> cards;
    juce::StringArray outputNames, inputNames;
    juce::BigInteger activeOutputs, activeInputs;
    juce::String lastError;
    std::atomic<juce::AudioIODeviceCallback*> callback { nullptr };
    double sampleRate = 0;
    int blockSize = 0, reportedInput = 0, reportedOutput = 0;
    bool opened = false;

    juce::AudioBuffer<float> allInputs, allOutputs;
    std::vector<const float*> engineInputs;
    std::vector<float*> engineOutputs;

    std::atomic<int> probeState { 0 };                  // 0 parado, 1 en marcha, 2 terminado
    int probeOut = 0, probeIn = 0;
    size_t probePosition = 0;
    std::vector<float> probeSignal, probeRecording;

    JUCE_DECLARE_NON_COPYABLE (AggregateDevice)
};

/** El tipo que ve Ajustes > Audio. */
class AggregateDeviceType : public juce::AudioIODeviceType,
                            private juce::AudioIODeviceType::Listener
{
public:
    static constexpr const char* typeName = "Tarjetas agregadas";

    /** Sin tipos (pruebas), los del sistema: en Windows, WASAPI exclusivo y compartido. */
    AggregateDeviceType (std::unique_ptr<juce::AudioIODeviceType> exclusive = {}, std::unique_ptr<juce::AudioIODeviceType> shared = {});
    ~AggregateDeviceType() override;

    void setConfig (const AggregateConfig& c)           { config = c; }
    const AggregateConfig& getConfig() const            { return config; }

    /** Dispositivos del sistema que se pueden agregar. */
    juce::StringArray getSystemDevices (bool inputs) const;

    /** Tarjetas detectadas: cada salida con la entrada de la misma tarjeta (por el nombre). */
    std::vector<AggregateCard> getSuggestedCards() const;

    void scanForDevices() override;
    juce::StringArray getDeviceNames (bool) const override;
    int getDefaultDeviceIndex (bool) const override     { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override  { return dynamic_cast<AggregateDevice*> (d) != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override   { return false; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override;

private:
    void audioDeviceListChanged() override;

    std::unique_ptr<juce::AudioIODeviceType> exclusiveType, sharedType;
    AggregateConfig config;
};

/**
    Asistente de medida: que cable poner en cada paso y que se saca de el.
    Paso 1: salida 1 a entrada 1 de la principal (retardo total). Por cada tarjeta mas: salida de la principal a su entrada
    (lo que llega tarde lo que graba) y su salida a la entrada de la principal (lo que suena tarde).
*/
class DelayWizard
{
public:
    struct Step { int card = 0; bool toCard = true; int output = 0, input = 0; };

    explicit DelayWizard (std::vector<AggregateDevice::Status>);

    const std::vector<Step>& getSteps() const           { return steps; }
    void setResult (int step, double samples)           { results[(size_t) step] = samples; }

    /** Suma a cada tarjeta lo que se ha apartado de la principal. current: la configuracion con la que se ha medido. */
    AggregateConfig apply (AggregateConfig current, double rate, int buffer, int reportedRoundTrip) const;

private:
    std::vector<Step> steps;
    std::vector<double> results;
};

} // namespace txs
