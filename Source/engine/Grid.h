#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Rejilla de la sesion (S2c): ajuste (snap) a cuadros, segundos, compases o tiempos, y desplazamiento
    paso a paso (nudge). Se guarda en la sesion. Los segundos son los del timecode de la sesion.
*/
namespace txs::Grid
{
enum class Unit { frames, seconds, bars, beats };

juce::String unitName (Unit);

/** Sin nada guardado: activa y a cuadros si el contador esta en timecode; si no, desactivada. */
bool isOn (const te::Edit&);
void setOn (te::Edit&, bool);
Unit unit (const te::Edit&);
void setUnit (te::Edit&, Unit);

/** Paso del desplazamiento (por defecto, cuadros). */
Unit nudgeUnit (const te::Edit&);
void setNudgeUnit (te::Edit&, Unit);

/** Linea de rejilla mas cercana a t (segundos de la linea de tiempo), sin mirar si esta activa. Nunca antes de 0. */
double nearest (te::Edit&, double t, Unit);

/** nearest() con la unidad de la sesion si la rejilla esta activa; si no, t tal cual. */
double snap (te::Edit&, double t);

/** t desplazado n pasos conservando su distancia a la rejilla. Puede dar negativo. */
double step (te::Edit&, double t, Unit, int n);
} // namespace txs::Grid
