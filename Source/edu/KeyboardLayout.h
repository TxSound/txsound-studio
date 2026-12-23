#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    La distribucion del teclado de Windows. Los perfiles de fabrica usan teclas del teclado americano ([ ] ; / = `), y en
    uno espanol unas van con Mayus, otras con AltGr y otras son acentos que esperan a la letra siguiente: aqui se busca
    la tecla que de verdad las escribe o, si no la hay, la que esta en el mismo sitio. En otro sistema no cambia nada.
*/
namespace txs::KeyboardLayout
{
    struct Key { int code = 0; int mods = 0; bool dead = false; };      // code 0: no se puede

    /** Tecla que escribe el caracter: la suya, sin nada, si la hay. */
    Key find (juce::juce_wchar);

    /** Tecla que esta donde el teclado americano tiene ese caracter. */
    Key samePlace (juce::juce_wchar);

    /** El atajo, como se pulsa en este teclado. No valido: aqui no se puede pulsar. */
    juce::KeyPress adapt (const juce::KeyPress&);

    /** Nombre de la tecla en espanol: «Ctrl + Mayús + Ñ». */
    juce::String text (const juce::KeyPress&);

    bool isSpanish();
}
