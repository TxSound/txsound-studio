#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Escuchar la entrada, pista a pista (0.45), como el altavoz de Nuendo o el TrackInput de Pro Tools:

    - Auto: con la pista armada, se oye la entrada en parada y mientras se graba; al reproducir, lo que hay grabado.
      Con pinchazo in/out, lo grabado hasta el in, la entrada entre in y out, y otra vez lo grabado.
    - Entrada: siempre la entrada, en vez de los clips, este o no armada.
    - Sin escucha: nunca (cuando ya se oye por la propia tarjeta).

    La voz de TxSound Connect suena directa en los monitores (ver ConnectStation), y en Auto no hace falta armar la pista.

    Solo en las pistas de audio: las de instrumento suenan mientras estan armadas, tambien sobre lo grabado. No cambia la exportacion.
*/
namespace txs::InputMonitor
{
enum class Mode { automatic, input, off };

Mode mode (const te::AudioTrack&);
void setMode (te::AudioTrack&, Mode);

/** Si ahora mismo se esta oyendo la entrada de la pista (la luz del boton). */
bool isHeard (te::AudioTrack&);

/** Engancha el motor. Una vez, al arrancar. */
void install();
}
