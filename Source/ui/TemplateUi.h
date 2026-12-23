#pragma once

#include "AppContext.h"
#include "engine/UserTemplates.h"

/** Guardar plantillas propias en un perfil de trabajo (0.48). */
namespace txs::TemplateUi
{
/** La sesion abierta, como plantilla de proyecto. */
void saveSession (AppContext&, std::function<void()> onDone);

/** Pide nombre y perfil; save devuelve el motivo si no se puede. exists: si ya hay una asi, pregunta antes de cambiarla. */
void askName (AppContext&, const juce::String& title, const juce::String& text, const juce::String& proposed,
              std::function<bool (const juce::String& profile, const juce::String& name)> exists,
              std::function<juce::Result (const juce::String& profile, const juce::String& name)> save, std::function<void()> onDone);
}
