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
      Todas las pistas llevan envios (tambien FX y grupos). Las conexiones que formarian un bucle
      (A -> B -> A, por salida o por envio) no se permiten.
    - Salidas: cada pista (audio, instrumento, FX o grupo) va al master, a un grupo o directamente a
      cualquier par de salidas de la interfaz. Un grupo puede ir a otro grupo y una FX a un grupo. El master va al par que se elija (salida por defecto).
    - Solo llave (0.17): una FX o un grupo que no suena en ningun sitio y solo sirve de llave (sidechain), p. ej.
      Locucion y Totales enviados a un bus "Llave" que hace bajar la Musica con el Ducker. Se procesa siempre
      sin sonar (Solo.cpp); puesto en solo, se oye, para escuchar la llave.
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

/** Pista FX con la salida en "solo llave": recibe envios y hace de llave sin sonar. */
te::AudioTrack* addKeyBus (te::Edit&, const juce::String& name = {});

/** FX o grupo con la salida en "solo llave". */
bool isKeyOnly (const te::AudioTrack&);

/** Pista, grupo o FX «Sin salida» (0.63; grupos y FX, 0.69): no suena en ningun sitio, ni en solo, ni por sus envios (salvo a un bus de solo llave).
    Se sigue procesando: se puede exportar sola y puede hacer de llave. */
bool isNoOutput (const te::AudioTrack&);

/** «Solo llave», «Sin salida», «Solo escucha» o Referencia: lo ha elegido el usuario (o la plantilla) y meter, sacar, mover, copiar o
    borrar carpetas no lo cambia nunca (0.71.1). */
bool hasOwnOutput (const te::AudioTrack&);

/** La salida de otra pista, para una nueva como ella. Una referencia no se repite: la copia sale «Sin salida». */
void copyOutput (te::AudioTrack& to, te::AudioTrack& like);

/** Buses de llave que ademas suenan en la mezcla (0.71.1): reciben por envio lo que ya suena por su sitio, y lo suman otra vez. */
juce::Array<te::AudioTrack*> keysHeard (te::Edit&);

/** Traduce tambien las referencias a pistas que son de Studio cuando Tracktion renumera una sesion (una plantilla propia, 0.71.1). */
void installIdRemapping();

/** Para EngineBehaviour::shouldProcessAuxSendWhenTrackIsMuted. */
bool sendsWhileSilent (te::AuxSendPlugin&);

/** Primer bus aux libre para una pista FX (-1 si no queda). */
int freeBus (te::Edit&);

/** Bus aux interno de una pista FX (-1 si no lo es). */
int fxBus (te::AudioTrack&);
te::AudioTrack* findFxTrack (te::Edit&, int bus);
juce::Array<te::AudioTrack*> getFxTracks (te::Edit&);
juce::Array<te::AudioTrack*> getGroupTracks (te::Edit&);

//==============================================================================
// Envios

constexpr int maxSends = 4;

/** true si conectar from -> to (salida o envio) formaria un bucle: to ya llega a from, o son la misma. */
bool createsLoop (te::AudioTrack& from, te::AudioTrack& to);

/** true si la senal de from llega a to (por salidas y envios, en cualquier numero de pasos). */
bool reaches (te::AudioTrack& from, te::AudioTrack& to);

/** Envios de la pista, en el orden en que se ven en el mezclador. */
juce::Array<te::AuxSendPlugin*> getSends (te::AudioTrack&);

/** Anade un envio a una pista FX (post-fader, a 0 dB). nullptr si no se puede (maximo de envios o bucle). */
te::AuxSendPlugin* addSend (te::AudioTrack& source, te::AudioTrack& fxTrack);

/** Cambia el destino de un envio a otra pista FX. false (sin cambiar nada) si crearia un bucle. */
bool setSendDestination (te::AuxSendPlugin&, te::AudioTrack& fxTrack);

bool isPreFader (te::AuxSendPlugin&);
void setPreFader (te::AuxSendPlugin&, bool pre);

/** Pista FX a la que va el envio (nullptr si ya no existe). */
te::AudioTrack* sendDestination (te::AuxSendPlugin&);

//==============================================================================
// Salidas

struct Output
{
    enum class Type { master, group, device, keyOnly, reference, none, listen };     // keyOnly: no suena, solo hace de llave (FX y grupos). listen: «Solo escucha» (Listen.h)
    Type type = Type::master;
    juce::String id;        // grupo: itemID; salida: ID del dispositivo
    juce::String label;
    bool loop = false;      // grupo que formaria un bucle: se muestra, pero no se puede elegir
};

/** Destinos de la salida: master, grupos (los que formarian bucle, marcados con loop) y salidas de la interfaz. */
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
