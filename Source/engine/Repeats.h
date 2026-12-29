#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/** Donde cae cada copia de «Duplicar varias veces» (0.64). */
namespace txs::Repeats
{
enum class Unit { seconds, frames, bars };
enum class From { end, start };             // del final de una al principio de la siguiente, o de principio a principio

struct Spacing { double amount = 0.0; Unit unit = Unit::seconds; From from = From::end; };

/** Los inicios de las copias. Vacio si no avanzan (separacion cero de principio a principio). Los compases siguen el tempo. */
std::vector<double> starts (te::Edit&, double start, double length, int times, const Spacing&);
} // namespace txs::Repeats
