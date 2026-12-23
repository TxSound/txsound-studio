#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Ventana independiente de TxSound Studio (Mezcla; en S3, Video). Se puede llevar a cualquier
    monitor y recuerda su monitor, posicion, tamano y si estaba maximizada entre sesiones
    (ajuste del equipo, con la clave "txWindow.<id>").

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
    void saveState();

    /** Coloca la ventana donde estaba (si ese monitor ya no esta, en el principal). */
    static void restoreState (juce::DocumentWindow&, juce::PropertiesFile&, const juce::String& id,
                              juce::Rectangle<int> defaultSize);
    static void saveState (juce::DocumentWindow&, juce::PropertiesFile&, const juce::String& id);

    std::function<void()> onClose;

    void closeButtonPressed() override  { saveState(); if (onClose) onClose(); }
    void activeWindowStatusChanged() override;
    void moved() override               { DocumentWindow::moved();   saveState(); }
    void resized() override             { DocumentWindow::resized(); saveState(); }

private:
    juce::String id;
    juce::PropertiesFile& props;
    juce::ApplicationCommandManager& commands;
    bool restoring = true;
};

} // namespace txs
