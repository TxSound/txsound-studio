#pragma once

#include "AppContext.h"
#include "WindowMemory.h"

namespace txs
{

/**
    Ventana independiente de TxSound Studio (Mezcla; en S3, Video). Se puede llevar a cualquier
    monitor y recuerda su monitor, posicion, tamano y si estaba maximizada entre sesiones
    (ajuste del equipo: ver WindowMemory).

    Los atajos de teclado funcionan igual que en la ventana principal. El contenido no es propiedad
    de la ventana: la vista sigue perteneciendo a la ventana principal y puede volver a ella.
*/
class FloatingWindow : public juce::DocumentWindow
{
public:
    FloatingWindow (const juce::String& title, const juce::String& id, juce::PropertiesFile&,
                    juce::ApplicationCommandManager&, juce::Rectangle<int> defaultSize);
    ~FloatingWindow() override;

    /** Muestra la vista (no la posee). */
    void setView (juce::Component*);

    /** Guarda monitor, posicion y tamano. */
    void saveState()                    { if (keeper != nullptr) keeper->saveNow(); }

    /** Coloca la ventana donde estaba, o centrada con defaultSize si es la primera vez, y desde ahi cuida de ella. */
    static std::unique_ptr<WindowKeeper> keep (juce::DocumentWindow&, juce::PropertiesFile&, const juce::String& id, juce::Rectangle<int> defaultSize);

    std::function<void()> onClose;

    void closeButtonPressed() override  { saveState(); if (onClose) onClose(); }
    void activeWindowStatusChanged() override;

private:
    juce::ApplicationCommandManager& commands;
    std::unique_ptr<WindowKeeper> keeper;
};

} // namespace txs
