#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/** Ventana flotante con la interfaz de un plugin (basada en el ejemplo de Tracktion Engine). */
class PluginWindow : public juce::DocumentWindow
{
public:
    explicit PluginWindow (te::Plugin&);
    ~PluginWindow() override;

    static std::unique_ptr<juce::Component> create (te::Plugin&);

    void show();

    /** Las ventanas de plugins abiertas, delante de las de Studio: al hacer clic en el mezclador no se quedan detras.
        Lo llaman las ventanas de Studio al pasar a ser la activa. */
    static void bringAllToFront();

    /** La ventana principal de Studio: las de los plugins dependen de ella y no se quedan nunca detras (en Windows). */
    static void setMainWindow (juce::Component*);
    static juce::Component* getMainWindow();
    static int numOpen();
    static void closeAll();

    /** Un sitio libre en la pantalla para una ventana de ese tamano, sin tapar las que ya hay; si no cabe, en cascada. */
    static juce::Point<int> freeSpot (juce::Rectangle<int> screen, juce::Point<int> preferred, int w, int h, const juce::Array<juce::Rectangle<int>>& others);
    void setEditor (std::unique_ptr<te::Plugin::EditorComponent>);
    te::Plugin::EditorComponent* getEditor() const      { return editor.get(); }
    void recreateEditor();
    void recreateEditorAsync();

private:
    void moved() override;
    void userTriedToCloseWindow() override              { plugin.windowState->closeWindowExplicitly(); }
    void closeButtonPressed() override                  { userTriedToCloseWindow(); }
    float getDesktopScaleFactor() const override        { return 1.0f; }

    static juce::Array<PluginWindow*>& windows();
    struct KeyFrame;                            // barra con la llave (sidechain) encima del editor

    std::unique_ptr<te::Plugin::EditorComponent> editor;
    std::unique_ptr<KeyFrame> frame;
    te::Plugin& plugin;
    bool updateStoredBounds = false;
};

} // namespace txs
