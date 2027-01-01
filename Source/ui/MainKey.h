#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/**
    Intro acepta y Esc cancela en todas las ventanas que tienen un boton principal (0.75).

    Cada ventana marca el suyo. Se mira antes de repartir la tecla (PlayKey), porque casi siempre el foco esta en un campo, en una lista o
    en otro boton, y se la quedan. Nunca se marca un boton que borra o sobrescribe: ahi hay que pulsarlo.
*/
namespace txs::MainKey
{
/** El boton de Intro. Con «yes» a false deja de serlo (por ejemplo, mientras este puesto «Sustituir»). */
void accept (juce::Button&, bool yes = true);

/** El de Esc, en las ventanas que no se cierran solas con ella. */
void cancel (juce::Button&);

/** Pulsa el que toque en la ventana de «inside». false: la tecla es para otro (un texto de varias lineas, un campo que aun tiene que
    dar por buena su cifra, un menu) o no hay boton, y sigue su camino. */
bool press (juce::Component& inside, const juce::KeyPress&);
}
