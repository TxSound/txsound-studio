#pragma once

#include "AppContext.h"

namespace txs
{

/** Tamano de la interfaz (100 a 200 %) y del texto de la barra de ayuda. Del equipo, no de la sesion.
    Se multiplica por la escala de pantalla de Windows, que JUCE ya aplica en cada monitor. */
namespace UiScale
{
    const std::vector<int>& steps();                    // 100, 110, 125...
    int percent();
    void set (int percent, juce::PropertiesFile&);      // al momento; la ventana principal conserva su sitio y su tamano real
    void load (juce::PropertiesFile&);                  // al arrancar, antes de crear ventanas

    const std::vector<int>& helpSizes();
    int helpSize();
    void setHelpSize (int points, juce::PropertiesFile&);

    juce::ChangeBroadcaster& changes();

    /** Lo que cabe en la pantalla donde esta la ventana, en unidades de interfaz. */
    juce::Rectangle<int> screenFor (const juce::Component*);

    void addSizeMenu (juce::PopupMenu&, AppContext&);
    void addHelpMenu (juce::PopupMenu&, AppContext&);

    /** Si el contenido no cabe en la pantalla, lo devuelve dentro de un marco con barras de desplazamiento. */
    std::unique_ptr<juce::Component> fitted (std::unique_ptr<juce::Component>, juce::Rectangle<int> screen);
}

/** Ajustes > Interfaz. */
class InterfaceSettings : public juce::Component, private juce::ChangeListener
{
public:
    explicit InterfaceSettings (AppContext&);
    ~InterfaceSettings() override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    AppContext& ctx;
    juce::Label scaleLabel { {}, T ("Tamaño de la interfaz") }, helpLabel { {}, T ("Texto de la barra de ayuda") }, info;
    juce::ComboBox scale, help;
    juce::ToggleButton promo { T ("Mostrar el menú Promo (carpeta o zip, guion, piezas y versiones, Totales y entrega)") };
};

} // namespace txs
