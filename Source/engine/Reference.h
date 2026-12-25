#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Pistas de referencia (0.60): hasta tres, A, B y C. Son pistas de audio normales, con sus clips y su fader, cuya salida es
    la escucha: llegan al Control Room sin pasar por el master.

    El selector del Control Room elige que se oye: la mezcla o una de ellas, siempre en el mismo punto de la sesion, con un
    fundido corto. Va detras de lo que se envia por Connect y delante de la correccion de sala, y solo existe al reproducir:
    ni las exportaciones ni Connect las llevan nunca.

    «Igualar» sube o baja cada una para que suene con los mismos LUFS que la mezcla, medidos las dos enteras.
*/
namespace txs::Reference
{
constexpr int slots = 3;

juce::String letter (int slot);                             // "A", "B", "C"
int slotOf (const te::AudioTrack&);                         // -1: no lo es
inline bool is (const te::AudioTrack& t)                    { return slotOf (t) >= 0; }
te::AudioTrack* find (te::Edit&, int slot);
int firstFree (te::Edit&);                                  // -1: estan las tres

/** Hace de una pista de audio la referencia A, B o C; -1: vuelve a ser una pista normal, al master. No abre paso de deshacer. */
bool set (te::AudioTrack&, int slot);

/** Pista estereo nueva, ya de referencia. nullptr si estan las tres. */
te::AudioTrack* add (te::Edit&, int slot = -1);

//==============================================================================
/** Lo que se oye: -1, la mezcla. Al abrir una sesion, siempre la mezcla. */
void listen (te::Edit&, int slot);
int listening();

bool isMatched (te::Edit&);                                 // «Igualar» puesto: lo normal
void setMatched (te::Edit&, bool);

/** La medida que falta o que ya no vale para igualar esa referencia. */
bool needsMeasure (te::Edit&, int slot);

/** Mide la referencia y, si falta o se pide, tambien la mezcla. false: cancelado o sin poder medir. */
bool measure (te::Edit&, int slot, bool mixToo);

struct Match
{
    bool measured = false, silent = false, limited = false;     // limited: subirla mas la pasaria de 0 dBFS
    float mix = -100.0f, reference = -100.0f, gain = 0.0f;      // LUFS, LUFS y dB
};
Match match (te::Edit&, int slot);

/** Pone en la escucha lo que hace falta para las que haya. La llaman Monitor y Solo al cambiar la sesion. */
void refresh (te::Edit&);

/** Mientras se mide una referencia: suena, aunque solo para la medida. */
bool isMeasuring();
} // namespace txs::Reference

namespace txs
{
/** Pasa de la mezcla a una referencia. Uno por referencia, en la escucha. Interno: no se ve como insert. */
class ReferencePlugin : public te::Plugin
{
public:
    explicit ReferencePlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
    ~ReferencePlugin() override                         { notifyListenersOfDeletion(); }

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "TxSound Referencia"; }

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

private:
    int slot() const;

    int which = 0;
    juce::SmoothedValue<float> on, gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReferencePlugin)
};
} // namespace txs
