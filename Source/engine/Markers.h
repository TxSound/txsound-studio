#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Marcadores de la sesion (como las Memory Locations de Pro Tools o los marcadores de Nuendo).
    Son MarkerClip de Tracktion en la pista de marcadores, con sincronia absoluta: se quedan en su TC
    aunque cambie el tempo. Se guardan en la sesion.
*/
namespace txs::Markers
{
/** Referencia con recuento a un marcador (MarkerClip::Ptr de Tracktion apunta a Clip). */
using Ptr = juce::ReferenceCountedObjectPtr<te::MarkerClip>;
}

namespace txs::Markers
{
/** Ordenados por tiempo. */
juce::Array<te::MarkerClip*> getAll (te::Edit&);

/** Crea uno en ese instante con un nombre libre («Marcador 3») si no se da otro. */
te::MarkerClip* add (te::Edit&, double timeSeconds, const juce::String& name = {});

void move (te::MarkerClip&, double timeSeconds);
void rename (te::MarkerClip&, const juce::String&);
void remove (te::MarkerClip&);

double timeOf (te::MarkerClip&);

/** El siguiente o el anterior a ese instante (con 1 ms de margen para no quedarse en el mismo). */
te::MarkerClip* next (te::Edit&, double timeSeconds);
te::MarkerClip* previous (te::Edit&, double timeSeconds);
} // namespace txs::Markers
