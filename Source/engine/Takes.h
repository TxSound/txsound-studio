#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Tomas apiladas de una grabacion en ciclo (S2c). Cada clip guarda la lista de sus tomas (archivos) y suena
    la elegida. Al dividir el clip cada parte conserva la lista: se puede montar lo mejor de cada toma.

    No se usan las tomas de Tracktion: sin proyecto de Tracktion (nuestras sesiones son archivos sueltos)
    al cambiar de toma la borraria de la lista.
*/
namespace txs::Takes
{
struct Take
{
    juce::File file;
    juce::String name;
    double length = 0.0;        // s
};

std::vector<Take> list (const te::Clip&);
int count (const te::Clip&);
int current (const te::Clip&);      // -1 si no tiene tomas

/** Pone a sonar esa toma. Se puede deshacer (lo agrupa quien llama). */
bool select (te::Clip&, int index);

/** Olvida las demas tomas (los archivos siguen en la carpeta Audio). */
void flatten (te::Clip&);

/** Guarda la lista de tomas y pone a sonar la ultima que llegue a needed segundos (o la mas larga). */
void set (te::WaveAudioClip&, const juce::Array<juce::File>&, double needed);
} // namespace txs::Takes
