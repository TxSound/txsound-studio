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
    void setEditor (std::unique_ptr<te::Plugin::EditorComponent>);
    te::Plugin::EditorComponent* getEditor() const      { return editor.get(); }
    void recreateEditor();
    void recreateEditorAsync();

private:
    void moved() override;
    void userTriedToCloseWindow() override              { plugin.windowState->closeWindowExplicitly(); }
    void closeButtonPressed() override                  { userTriedToCloseWindow(); }
    float getDesktopScaleFactor() const override        { return 1.0f; }

    struct KeyFrame;                            // barra con la llave (sidechain) encima del editor

    std::unique_ptr<te::Plugin::EditorComponent> editor;
    std::unique_ptr<KeyFrame> frame;
    te::Plugin& plugin;
    bool updateStoredBounds = false;
};

} // namespace txs
