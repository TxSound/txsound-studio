#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace txs
{
/** Un aviso con OK que no detiene a quien lo pide. showMessageBoxAsync sin callback, a pesar del nombre, se queda en un
    bucle hasta que se pulsa OK: con una sesion a medio abrir o en un panel que se cierra mientras, es un riesgo. */
inline void notice (juce::MessageBoxIconType icon, const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (icon, title, message), [] (int) {});
}
}
