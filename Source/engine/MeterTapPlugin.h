#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "dsp/Loudness.h"
#include "MeterDetector.h"
#include "dsp/AnalyserFifo.h"

namespace te = tracktion;

namespace txs
{

/**
    Toma de medida del master (plugin interno, oculto al alumno).

    Va al final de la cadena de inserts del master. Como el fader del master se aplica
    despues de los inserts, la medida compensa su ganancia: lo que se ve es lo que sale.

    Mide en el hilo de audio y publica valores atomicos:
      - pico por canal (dBFS, retencion hasta que la interfaz lo lee)
      - sonoridad EBU R128: momentanea, corto plazo e integrada (LUFS)
      - correlacion de fase (-1..+1)
      - muestras para el analizador de espectro (cola sin bloqueos)
*/
class MeterTapPlugin : public te::Plugin
{
public:
    MeterTapPlugin (te::PluginCreationInfo);
    ~MeterTapPlugin() override;

    static const char* getPluginName()                  { return "TxSound Medidor"; }
    static const char* xmlTypeName;
    static juce::ValueTree create();

    /** Se asegura de que el master de la sesion lleva la toma de medida (una sola, al final). */
    static void ensureOnMaster (te::Edit&);

    /** Devuelve la toma de medida del master, si existe. */
    static MeterTapPlugin* findOnMaster (te::Edit&);

    juce::String getName() const override              { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Medidor"; }
    juce::String getSelectableDescription() override    { return getPluginName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (n, 2); }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override;
    void applyToBuffer (const te::PluginRenderContext&) override;

    //==============================================================================
    /** Pico (dBFS) desde la ultima lectura. */
    float getAndResetPeak (int channel);
    float getReading (int channel) const    { return detector.get (channel); }     // segun la unidad de los medidores
    void setMeterKind (std::optional<MeterDetector::Kind> k)    { detector.setOwnKind (k); }
    float getMomentary() const          { return loudness.getMomentary(); }
    float getShortTerm() const          { return loudness.getShortTerm(); }
    float getIntegrated() const         { return loudness.getIntegrated(); }
    float getCorrelation() const        { return correlation.load(); }
    void resetIntegrated()              { loudness.resetIntegrated(); }
    double getSampleRate() const        { return sampleRate.load(); }

    tx::AnalyserFifo& getSpectrumFifo() { return spectrumFifo; }

private:
    MeterDetector detector;
    tx::LoudnessMeter loudness;
    tx::AnalyserFifo spectrumFifo { 32768 };
    std::atomic<float> peak[2] { 0.0f, 0.0f };
    std::atomic<float> correlation { 1.0f };
    std::atomic<double> sampleRate { 48000.0 };
    double corrLR = 0.0, corrLL = 0.0, corrRR = 0.0;
    std::vector<float> scratchL, scratchR, mono;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeterTapPlugin)
};

} // namespace txs
