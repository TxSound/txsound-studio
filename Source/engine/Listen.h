#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    «Solo escucha» (0.69): una pista que se oye en los monitores con las demas, con su fader, su mute y su solo, y que no pasa por el
    master: ni sus medidores, ni los stems, ni ninguna exportacion la llevan. Para la locucion de referencia, una claqueta o la reverb
    del cantante. No es una referencia A/B/C: aquellas sustituyen a la mezcla; esta se suma.

    Llega a la escucha por el mismo camino que las referencias. Por Connect no va, salvo que se pida en cada pista.
*/
namespace txs::Listen
{
/** Vale para pistas de audio, instrumentos, FX y grupos. */
bool is (const te::AudioTrack&);

/** No abre paso de deshacer. La llama Routing::setOutput. */
void set (te::AudioTrack&, bool);

/** Que tambien la oigan por Connect. Apagado de entrada. */
bool isSharedByConnect (const te::AudioTrack&);
void setSharedByConnect (te::AudioTrack&, bool);

/** Si debe oirse ahora: su mute y los solos de la sesion. Lo pone Solo.cpp al calcular lo que suena. */
void setHeard (te::AudioTrack&, bool);
bool isHeard (const te::AudioTrack&);

extern const juce::Identifier txListen, txListenConnect;
} // namespace txs::Listen

namespace txs
{
/** Suma una pista a la escucha. Uno por pista, en la ruta de escucha. Interno: no se ve como insert. */
class ListenPlugin : public te::Plugin
{
public:
    explicit ListenPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
    ~ListenPlugin() override                            { notifyListenersOfDeletion(); }

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "TxSound Solo escucha"; }

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (n, 2); }
    void getChannelNames (juce::StringArray* ins, juce::StringArray* outs) override;
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override;

    std::atomic<bool> open { true };

private:
    juce::SmoothedValue<float> gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ListenPlugin)
};
} // namespace txs
