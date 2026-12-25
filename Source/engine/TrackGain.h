#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <vector>
#include "MeterDetector.h"

namespace te = tracktion;

namespace txs
{

/**
    Ganancia de entrada de una pista, un grupo o el master (0.59): antes de los inserts, aparte del fader. Interno: no se ve
    como insert ni se automatiza. Solo existe en los canales en los que se ha usado, asi que las sesiones de antes suenan igual.
*/
class TrackGainPlugin : public te::Plugin
{
public:
    explicit TrackGainPlugin (te::PluginCreationInfo);
    ~TrackGainPlugin() override;

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "TxSound Ganancia de entrada"; }

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return n; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override                        {}
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    float getDb() const;
    void setDb (float);                                 // se puede deshacer

    /** Un valor de prueba mientras se mide, sin tocar la sesion. */
    void setTrial (float db)                            { target = juce::Decibels::decibelsToGain (db); }
    void endTrial()                                     { setTrial (getDb()); }

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    std::atomic<float> target { 1.0f };
    juce::SmoothedValue<float> gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackGainPlugin)
};

namespace TrackGain
{
    constexpr float maxDb = 24.0f;                      // hacia arriba y hacia abajo

    TrackGainPlugin* find (te::PluginList&);
    float get (te::PluginList&);                        // 0: no tiene
    /** La pone, y crea el plugin si hace falta. El paso de deshacer lo abre quien llama. */
    void set (te::PluginList&, float db);

    //==============================================================================
    /** Un canal que llevar a su objetivo. */
    struct Item
    {
        te::AudioTrack::Ptr track;                      // nullptr: el master
        MeterDetector::Kind kind = MeterDetector::Kind::peak;
        float target = -18.0f;                          // dBFS o LUFS
    };

    struct Outcome
    {
        juce::String name;
        float before = -100.0f, after = -100.0f, gain = 0.0f;
        bool silent = false;                            // no suena nada: no se toca
        bool stuck = false;                             // no llega: tope de ganancia, o un limitador que lo impide
    };

    struct Result
    {
        bool cancelled = false, failed = false;
        std::vector<Outcome> items;
    };

    /**
        Mide los canales como suenan (tras sus plugins y su fader) y mueve su ganancia de entrada hasta el objetivo. Todo es
        un solo paso de deshacer. Pico y PPM: el valor mas alto. RMS, K y VU: la media de lo que suena, sin los silencios.
        LUFS: la integrada. Con plugins de por medio la ganancia no pasa tal cual: se vuelve a medir y se corrige.
    */
    Result fit (te::Edit&, const std::vector<Item>&);
}

/** Un nivel de principio a fin, con la misma lectura que ensenan los medidores. */
class LevelSurvey
{
public:
    LevelSurvey (MeterDetector::Kind, double sampleRate);
    ~LevelSurvey();
    void add (const float* left, const float* right, int num);
    float result() const;                               // dBFS o LUFS; -100: silencio

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace txs
