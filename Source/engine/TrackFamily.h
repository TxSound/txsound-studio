#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Que pistas de la sesion son lo mismo que un destino del reparto (0.70): «Loc referencia» es «Locución de referencia» y «LOC REF»;
    «Efectos», «Efectos 2» y «FX 2» son la misma familia. Asi el reparto de un AAF y «Que es cada audio» usan las pistas de la
    plantilla, se llamen como se llamen, y las capas nuevas salen por el mismo stem que sus hermanas.
*/
namespace txs::TrackFamily
{
/** El nombre sin su numero, con las palabras de siempre unificadas. */
juce::String key (const juce::String& name);

/** El nombre, sin el numero del final. */
juce::String base (const juce::String& name);

/** Las pistas con clips de esa familia, por su numero. Si no hay ninguna, las que hacen sus veces: «Entrevista» para Totales. */
juce::Array<te::AudioTrack*> of (te::Edit&, const juce::String& destination);
bool isOne (const te::AudioTrack&, const juce::String& destination);

/** Como llamar a la siguiente capa: «FX 3» si las que hay son «FX» y «FX 2». */
juce::String nextName (te::Edit&, const juce::String& destination, const juce::StringArray& taken = {});

/** Una capa recien creada: salida, carpeta, envios y fader como su hermana, y justo debajo. No abre paso de deshacer. */
void settle (te::AudioTrack& fresh, const juce::String& destination);

/** El fader ya baja esta pista (Totales VO a -12 dB): no hay que bajar tambien sus clips. */
bool isLowered (te::AudioTrack&);
} // namespace txs::TrackFamily
