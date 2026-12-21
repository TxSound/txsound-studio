#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Marcadores de la sesion (como las Memory Locations de Pro Tools o los marcadores de Nuendo).
    Son MarkerClip de Tracktion en la pista de marcadores, con sincronia absoluta: se quedan en su TC
    aunque cambie el tempo. Se guardan en la sesion. Los de ciclo tienen inicio y final (como los de Nuendo) y
    sirven tambien para exportar cada tramo con su nombre. Todos pueden llevar una anotacion.
*/
namespace txs::Markers
{
/** Referencia con recuento a un marcador (MarkerClip::Ptr de Tracktion apunta a Clip). */
using Ptr = juce::ReferenceCountedObjectPtr<te::MarkerClip>;
}

namespace txs::Markers
{
/** Ordenados por tiempo; los de ciclo tambien. */
juce::Array<te::MarkerClip*> getAll (te::Edit&);
juce::Array<te::MarkerClip*> getCycles (te::Edit&);

/** Marcador de ciclo entre dos instantes, con nombre libre («Ciclo 2») si no se da otro. */
te::MarkerClip* addCycle (te::Edit&, double start, double end, const juce::String& name = {});

bool isCycle (const te::MarkerClip&);
double endOf (te::MarkerClip&);                             // el de un marcador simple es su inicio
void setRange (te::MarkerClip&, double start, double end);  // solo los de ciclo

/** Color propio; transparente si lleva el de siempre. */
juce::Colour colour (const te::MarkerClip&);
void setColour (te::MarkerClip&, juce::Colour);             // transparente: vuelve al de siempre

juce::String note (const te::MarkerClip&);
void setNote (te::MarkerClip&, const juce::String&);

/** Lleva el cursor al marcador; si es de ciclo, tambien pone ahi la zona de ciclo (sin encenderla). */
void goTo (te::MarkerClip&);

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
