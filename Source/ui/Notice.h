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

/** Confirmar algo que borra o sobrescribe: hay que pulsar el boton. Intro y Esc cancelan. */
inline void danger (const juce::String& title, const juce::String& message, const juce::String& yes, juce::Component* parent, std::function<void()> onYes)
{
    auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::QuestionIcon, parent);
    w->addButton (yes, 1);
    w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
    w->setWantsKeyboardFocus (true);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([onYes] (int r) { if (r == 1) onYes(); }), true);
}
}
