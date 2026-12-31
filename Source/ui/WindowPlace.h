#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** El sitio y el tamano de cada ventana de herramientas (0.71.1), y su orden: delante de la ventana principal de Studio,
    pero no de los demas programas. */
namespace txs::WindowPlace
{
/** Al empezar: donde se guarda. Los dialogos y avisos que se abran pasan a depender de la ventana principal, asi no se quedan detras. */
void install (juce::PropertiesFile*);

/** Con la ventana ya puesta y visible: la lleva a donde estaba la ultima vez, si sigue habiendo pantalla ahi, y desde ahora guarda cada cambio.
    Las que no se pueden redimensionar guardan solo el sitio. */
void keep (juce::ResizableWindow&, const juce::String& id);
} // namespace txs::WindowPlace
