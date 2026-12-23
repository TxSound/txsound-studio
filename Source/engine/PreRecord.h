#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Lo que sono antes de grabar (0.39), como en Nuendo: tras grabar, tirando del borde izquierdo del clip aparece lo
    que entraba por esa pista antes de pulsar Grabar.

    Al terminar de grabar se guarda en un archivo aparte, junto al grabado, y el clip lo apunta. La toma original no
    se toca nunca: solo si se pide lo de antes se crea un archivo con las dos partes seguidas, y el clip pasa a usarlo.
*/
namespace txs::PreRecord
{
/** Cuantos segundos se guardan de antes de pulsar Grabar, de 1 a 5 (Ajustes > Audio), como la pregrabacion de Nuendo. Del equipo. */
static constexpr int maxSeconds = 5;
int seconds (te::Engine&);
void setSeconds (te::Engine&, int);

/** Guarda «audio» como lo que sono antes de este clip recien grabado. «overlap»: las muestras del final que ya son del
    principio del archivo grabado, donde Tracktion ha escrito silencio porque se entro a mitad de un bloque. */
bool keep (te::WaveAudioClip&, const juce::AudioBuffer<float>& audio, int overlap, double sampleRate);

/** Segundos que se pueden recuperar antes del principio del archivo (0: nada). No mira el disco. */
double seconds (const te::Clip&);

/** Une las dos partes y cambia el archivo del clip, que sigue en su sitio y suena igual. Dentro de la transaccion de
    deshacer abierta. Devuelve los segundos nuevos que hay a la izquierda, o 0 si no se ha podido. */
double reveal (te::WaveAudioClip&);
}
