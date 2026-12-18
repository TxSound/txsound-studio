#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Mezcla para post (S2b): pistas de efectos (FX), pistas de grupo (buses de submezcla para stems),
    envios y salidas.

    - Pista FX: recibe envios de las pistas (como un FX Channel de Nuendo o un Aux de Pro Tools con
      entrada de bus). Por dentro es una pista de audio sin entrada con un AuxReturn de Tracktion.
    - Pista de grupo: suma las pistas que le envian su salida (un Grupo de Nuendo; el stem de dialogo,
      musica, efectos...). Por dentro es una pista de audio sin entrada a la que otras pistas apuntan.
    - Envios: AuxSend en la pista, post-fader por defecto (como Pro Tools); se pueden pasar a pre-fader.
      Solo las pistas de audio e instrumento llevan envios: asi la mezcla nunca forma bucles.
    - Salidas: cada pista (audio, instrumento, FX o grupo) va al master, a un grupo o directamente a
      cualquier par de salidas de la interfaz. El master va al par que se elija (salida por defecto).
*/
namespace txs::Routing
{
enum class Kind { audio, instrument, fx, group };

Kind kind (const te::AudioTrack&);
bool isFx (const te::AudioTrack&);
bool isGroup (const te::AudioTrack&);

/** Lleva clips y entrada (audio o instrumento). */
bool isSourceTrack (const te::AudioTrack&);

te::AudioTrack* addFxTrack (te::Edit&, const juce::String& name = {});
te::AudioTrack* addGroupTrack (te::Edit&, const juce::String& name = {});

/** Bus aux interno de una pista FX (-1 si no lo es). */
int fxBus (te::AudioTrack&);
te::AudioTrack* findFxTrack (te::Edit&, int bus);
juce::Array<te::AudioTrack*> getFxTracks (te::Edit&);
juce::Array<te::AudioTrack*> getGroupTracks (te::Edit&);

//==============================================================================
// Envios

constexpr int maxSends = 4;

/** Envios de la pista, en el orden en que se ven en el mezclador. */
juce::Array<te::AuxSendPlugin*> getSends (te::AudioTrack&);

/** Anade un envio a una pista FX (post-fader, a 0 dB). nullptr si no se puede. */
te::AuxSendPlugin* addSend (te::AudioTrack& source, te::AudioTrack& fxTrack);

/** Cambia el destino de un envio a otra pista FX. */
void setSendDestination (te::AuxSendPlugin&, te::AudioTrack& fxTrack);

bool isPreFader (te::AuxSendPlugin&);
void setPreFader (te::AuxSendPlugin&, bool pre);

/** Pista FX a la que va el envio (nullptr si ya no existe). */
te::AudioTrack* sendDestination (te::AuxSendPlugin&);

//==============================================================================
// Salidas

struct Output
{
    enum class Type { master, group, device };
    Type type = Type::master;
    juce::String id;        // grupo: itemID; salida: ID del dispositivo
    juce::String label;
};

/** Destinos posibles para la salida de la pista: master, grupos (sin bucles) y salidas de la interfaz. */
juce::Array<Output> outputsFor (te::AudioTrack&);

/** Salida actual de la pista. */
Output currentOutput (te::AudioTrack&);

/** Fija la salida. Devuelve false (sin cambiar nada) si crearia un bucle. */
bool setOutput (te::AudioTrack&, const Output&);

/** Pares (o canales sueltos) de salida de la interfaz. */
juce::Array<te::WaveOutputDevice*> getHardwareOutputs (te::Engine&);

/** Salida del master: la salida por defecto de Tracktion (ajuste del equipo, no de la sesion). */
te::WaveOutputDevice* masterOutput (te::Engine&);
void setMasterOutput (te::Engine&, te::WaveOutputDevice&);

/** Nombre corto de una salida de la interfaz ("Salida 3-4"). */
juce::String outputName (te::WaveOutputDevice&);

//==============================================================================
/** Antes de borrar una pista: quita los envios que iban a ella (FX) y manda al master
    lo que salia por ella (grupo). */
void prepareForDeletion (te::AudioTrack&);

/** Tras abrir una sesion: las salidas a interfaces que ya no existen pasan al master. */
void restoreOutputs (te::Edit&);
} // namespace txs::Routing
