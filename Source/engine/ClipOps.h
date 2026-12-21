#pragma once

#include "Grid.h"

/** Operaciones sobre los clips seleccionados (S2c). Los clips se mueven siempre en bloque: conservan la
    distancia entre ellos y su pista. Las agrupa en un solo paso de deshacer quien las llama. */
namespace txs::ClipOps
{
using Clips = juce::Array<te::Clip*>;

/** Clips que se pueden mover (en pistas de audio). */
Clips movable (te::SelectionManager&);

double startOf (const Clips&);      // inicio del primero
double endOf (const Clips&);        // final del ultimo

/** Mueve el bloque para que empiece en t (nunca antes del inicio de la sesion). Devuelve si se ha movido. */
bool moveTo (const Clips&, double t);

/** Final de la sesion para el bloque: el final del ultimo clip que no este en el. */
double sessionEnd (te::Edit&, const Clips& except);

/** n pasos de rejilla. Si no cabe por la izquierda, se queda en el inicio de la sesion. */
bool nudge (const Clips&, Grid::Unit, int n);
void nudgeCursor (te::Edit&, Grid::Unit, int n);

/** Deja sueltos los trozos de clip que hay entre a y b en esas pistas (divide por los bordes) y los devuelve. */
Clips isolate (te::Edit&, const juce::Array<te::AudioTrack*>&, double a, double b);

/** Lo mismo sin dividir: los clips que tocan ese tramo. */
Clips within (const juce::Array<te::AudioTrack*>&, double a, double b);

/** Siguiente (o anterior) inicio o final de clip desde un instante, en esas pistas. */
std::optional<double> nextEdge (const juce::Array<te::AudioTrack*>&, double from, bool forward);

// Color propio del clip; transparente = el de la pista
juce::Colour colour (const te::Clip&);
void setColour (te::Clip&, juce::Colour);
} // namespace txs::ClipOps
