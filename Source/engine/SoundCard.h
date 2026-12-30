#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    La tarjeta de sonido al abrir Studio (0.61).
      - Si la elegida no se puede abrir (apagada, desconectada o cogida por otro programa), no se pone otra: Studio se queda
        sin sonido y lo dice. La eleccion no se pierde.
      - Si nunca se ha elegido, la del fabricante por ASIO; si no hay ninguna, la de Windows; y los ASIO genericos
        (ASIO4ALL y parecidos), lo ultimo. Eso no cuenta como eleccion: la proxima vez se vuelve a mirar.
*/
namespace txs::SoundCard
{
/** Tras inicializar el motor: sin eleccion previa, busca la mejor. */
void afterStart (te::Engine&);

/** Nombre de la tarjeta elegida que no se ha podido abrir; vacio si suena o si no se ha elegido ninguna. */
juce::String missing (te::Engine&);

/** Vuelve a intentar abrir la elegida. */
bool retry (te::Engine&);

/** Pone la tarjeta a esa frecuencia, si la admite. false: sigue a la que estaba. Sin tarjeta, no hace nada. */
bool useRate (te::Engine&, double rate);

/** La frecuencia que tenia la tarjeta antes de que una sesion se la cambiara (0.65.1). Para las sesiones que no guardan la suya:
    si no, sonarian y grabarian a la de la ultima que se abrio. No toca nada si el usuario la ha cambiado despues. */
void restoreRate (te::Engine&);

/** Con cuantos bits se graba (24 o 32 en coma flotante), en todas las entradas. */
void recordWith (te::Engine&, int bits);

/** Un controlador ASIO que no es de ningun fabricante de tarjetas. */
bool isGenericAsio (const juce::String& name);

/** Los del fabricante primero y los genericos al final. */
juce::StringArray byPreference (const juce::StringArray& asioNames);
} // namespace txs::SoundCard
