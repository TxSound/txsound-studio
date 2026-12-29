#pragma once

#include "AppContext.h"
#include "engine/SessionFormat.h"

/** Tras importar audio: si algo no va a la frecuencia o a los bits de la sesion, avisa y ofrece cambiarlo por una copia
    convertida. Que hacer se puede dejar fijo en Ajustes > Audio. El original no se toca. */
namespace txs::FormatCheck
{
enum class Policy { ask, convert, keep };
Policy policy (te::Engine&);
void setPolicy (te::Engine&, Policy);

/** Lo que hay ahora en la sesion, para distinguir despues lo que se acaba de traer. */
using Ids = std::set<juce::uint64>;
Ids clipsNow (te::Edit&);

/** Mira los clips que no estaban en «before». Convertir queda en el mismo paso de deshacer que importar. */
void afterImport (AppContext&, const Ids& before);

/** El texto del aviso. */
juce::String describe (te::Edit&, const juce::Array<juce::File>&);
} // namespace txs::FormatCheck
