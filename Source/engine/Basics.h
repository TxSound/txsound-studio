#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "BasicDsp.h"

namespace te = tracktion;

/**
    Plugins basicos de Studio (0.40): ecualizador, compresor, reverb, delay, chorus y phaser propios, con el aspecto de
    los plugins TxSound (ui/BasicEditor). Los de Tracktion que usaban las sesiones anteriores siguen funcionando igual.

    Cada plugin es una tabla de controles y su proceso (BasicDsp). Todos los controles se automatizan.
*/
namespace txs
{

class BasicPlugin : public te::Plugin
{
public:
    struct Param
    {
        const char* id;
        const char* name;
        float min, max, def;
        float centre;                   // valor en mitad del recorrido (0: lineal)
        const char* unit;
        int decimals;
        const char* choices;            // «A|B|C»: se elige de una lista, y el valor es su indice
        const char* help;
    };

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };    // lo que no sale, por defecto

    struct Info
    {
        const char* type;
        const char* name;
        const char* help;
        const char* category;           // como la de un VST3: PluginTypes la traduce
        std::vector<Param> params;
        std::vector<Preset> presets;
    };

    BasicPlugin (te::PluginCreationInfo, const Info&);
    ~BasicPlugin() override;

    const Info& info() const                            { return details; }
    int indexOf (const char* id) const;
    te::AutomatableParameter& param (int i) const       { return *params[(size_t) i]; }
    float get (int i) const                             { return params[(size_t) i]->getCurrentValue(); }
    float get (const char* id) const                    { return get (indexOf (id)); }
    void set (const char* id, float v)                  { param (indexOf (id)).setParameter (v, juce::sendNotification); }
    void apply (const Preset&);                         // en una transaccion de deshacer
    static juce::String text (const Param&, float value);
    static juce::NormalisableRange<float> range (const Param&);

    juce::String getName() const override               { return juce::String::fromUTF8 (details.name); }
    juce::String getPluginType() override               { return details.type; }
    juce::String getVendor() override                   { return "TxSound"; }
    juce::String getSelectableDescription() override    { return getName(); }
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jlimit (1, 2, n); }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override                               { clear(); }
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    // Para la ventana: lo que sale (y lo que entra), en mono, y lo que esta haciendo. Solo mientras alguien mira
    struct Scope
    {
        static constexpr int size = 16384;
        std::array<std::atomic<float>, size> data {};
        std::atomic<int> position { 0 };
        void push (const juce::AudioBuffer<float>&, int start, int num, int channels, int first = 0);
        void read (float* dest, int num) const;         // lo ultimo que ha entrado
    };

    Scope before, after, keyed;                         // keyed: lo que llega por la llave
    std::atomic<bool> hasKey { false };
    std::array<std::atomic<float>, 3> bandGain {}, bandLevel {};       // ecualizador dinamico, dB
    std::atomic<int> viewers { 0 };
    std::atomic<float> activity { 0.0f };               // reduccion en dB (compresor), fase (chorus y phaser), ms (delay)
    std::atomic<float> inputLevel { 0.0f };
    double rate() const                                 { return currentRate; }

protected:
    virtual void prepare (double sampleRate) = 0;
    virtual void clear() = 0;
    virtual void process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, te::TimePosition) = 0;

private:
    const Info& details;
    std::vector<te::AutomatableParameter::Ptr> params;
    std::vector<std::unique_ptr<juce::CachedValue<float>>> values;
    std::atomic<double> currentRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BasicPlugin)
};

#define TXS_BASIC(Class, Dsp)                                                                            \
class Class : public BasicPlugin                                                                          \
{                                                                                                        \
public:                                                                                                  \
    explicit Class (te::PluginCreationInfo i) : BasicPlugin (i, description()) {}                         \
    ~Class() override                                   { notifyListenersOfDeletion(); }                  \
    static const Info& description();                                                                    \
    static const char* xmlTypeName;                                                                      \
    static const char* getPluginName()                  { return description().name; }                    \
    Dsp::Settings settings() const;                                                                      \
protected:                                                                                               \
    void prepare (double r) override                    { dsp.prepare (r); }                              \
    void clear() override                               { dsp.reset(); }                                  \
    void process (float* const*, int, int, const float* const*, int, te::TimePosition) override;          \
    Dsp dsp;                                                                                             \
};

TXS_BASIC (BasicEq, basics::Eq)
TXS_BASIC (BasicChorus, basics::Chorus)
TXS_BASIC (BasicPhaser, basics::Phaser)
TXS_BASIC (BasicReverb, basics::Reverb)

/** Los que escuchan a otra pista: con llave (sidechain), por los canales 3 y 4, que reparte Sidechain::setSource. */
#define TXS_BASIC_KEYED(Class, Dsp)                                                                      \
class Class : public BasicPlugin                                                                          \
{                                                                                                        \
public:                                                                                                  \
    explicit Class (te::PluginCreationInfo i) : BasicPlugin (i, description()) {}                         \
    ~Class() override                                   { notifyListenersOfDeletion(); }                  \
    static const Info& description();                                                                    \
    static const char* xmlTypeName;                                                                      \
    static const char* getPluginName()                  { return description().name; }                    \
    Dsp::Settings settings() const;                                                                      \
    void getChannelNames (juce::StringArray*, juce::StringArray*) override;                               \
protected:                                                                                               \
    void prepare (double r) override                    { dsp.prepare (r); }                              \
    void clear() override                               { dsp.reset(); }                                  \
    void process (float* const*, int, int, const float* const*, int, te::TimePosition) override;          \
    Dsp dsp;                                                                                             \
};

TXS_BASIC_KEYED (BasicCompressor, basics::Compressor)
TXS_BASIC_KEYED (BasicDynamicEq, basics::DynamicEq)
TXS_BASIC_KEYED (BasicDucker, basics::Ducker)

/** Puede ir al tempo de la sesion. */
class BasicDelay : public BasicPlugin
{
public:
    explicit BasicDelay (te::PluginCreationInfo i) : BasicPlugin (i, description()) {}
    ~BasicDelay() override                              { notifyListenersOfDeletion(); }
    static const Info& description();
    static const char* xmlTypeName;
    static const char* getPluginName()                  { return description().name; }
    basics::Delay::Settings settings (double bpm) const;

protected:
    void prepare (double r) override                    { dsp.prepare (r); }
    void clear() override                               { dsp.reset(); }
    void process (float* const*, int, int, const float* const*, int, te::TimePosition) override;
    basics::Delay dsp;
    te::tempo::Sequence::Position tempo { te::createPosition (edit.tempoSequence) };
};

namespace Basics
{
    void install (te::PluginManager&);
    std::vector<const BasicPlugin::Info*> all();        // en el orden del menu
    te::Plugin::Ptr create (te::Edit&, const char* type);
}

} // namespace txs
