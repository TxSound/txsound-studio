#pragma once

#include "Clipboard.h"
#include "Markers.h"

/**
    Una pieza completa (0.62): el tramo de un marcador de ciclo con todas sus pistas, su automatizacion, sus textos y su video.
    Al copiarla mas adelante lleva su propio marcador de ciclo.
*/
namespace txs::PieceCopy
{
/** La copia en ese instante. Lo que hubiera debajo se quita. El portapapeles se queda como estaba y el paso de deshacer lo abre
    quien llama. cycle: false si el marcador ya esta puesto. */
juce::Result copyTo (te::Edit&, double start, double end, double to, const juce::String& name, bool cycle = true);

/** Hay algo (audio, video o textos) en ese tramo. */
bool isUsed (te::Edit&, double start, double end);
} // namespace txs::PieceCopy

namespace txs::PieceCopy
{
/** Marcador de ciclo de una pieza: «30" V2», con su duracion exacta. */
te::MarkerClip* addPiece (te::Edit&, double start, int seconds, int version, const juce::String& note = {});

/** Copia la primera version de cada duracion a los sitios reservados para las demas. Donde ya hay algo, no se toca.
    Un solo paso de deshacer. Devuelve lo que ha hecho, para ensenarlo. */
struct Mounted { int copied = 0; juce::StringArray skipped, problems; bool any = false; };
Mounted mountVersions (te::Edit&);
juce::String mountWithReport (te::Edit&);
} // namespace txs::PieceCopy
