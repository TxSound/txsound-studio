#pragma once

#include "AppContext.h"
#include "engine/MeterDetector.h"

namespace txs
{

/** Ancho, unidades y colores de los medidores. Del equipo, no de la sesion. Cada unidad dice que se mide (pico, RMS,
    sonoridad, VU, PPM), donde esta el cero y que parte de la escala se ve. */
namespace MeterStyle
{
    struct Unit
    {
        const char* id; const char* name; const char* label;
        int offset;                                     // valor mostrado = dBFS + offset
        const char* group = "";
        MeterDetector::Kind kind = MeterDetector::Kind::peak;
        float bottom = -60.0f, knee = -20.0f, top = 6.0f, kneeAt = 0.45f;      // dBFS; por encima de knee, mas resolucion
        float midFrom = 0.0f, highFrom = 0.0f;          // dBFS; iguales: las zonas de color son las de los ajustes

        float toProportion (float db) const;
    };
    const std::vector<Unit>& units();

    struct Palette { const char* id; const char* name; juce::uint32 low, mid, high; };
    const std::vector<Palette>& palettes();

    struct Settings
    {
        int width = 1;                                  // 0 estrecho, 1 ancho, 2 muy ancho
        juce::String unit { "dbfs" };
        juce::Colour low { 0xff4fc987 }, mid { 0xffe8c547 }, high { 0xffff5a4f };
        float midFrom = -18.0f, highFrom = -6.0f;       // dBFS
        bool gradient = true;                           // false: zonas de color solido
        bool operator== (const Settings&) const = default;
    };

    const Settings& get();
    void set (const Settings&, juce::PropertiesFile&);
    void load (juce::PropertiesFile&);

    const Unit& unit();

    /** Zonas de color de la unidad (dBFS). En LUFS, segun el objetivo de la sesion. */
    juce::Range<float> zones();
    void setLoudnessTarget (float lufs);

    juce::PopupMenu unitMenu (std::function<void (juce::String id)> choose);
    int channelWidth();                                 // ancho del medidor de un canal, con su escala
    juce::ChangeBroadcaster& changes();

    /** Menu del clic derecho en un medidor. */
    void showMenu (AppContext&);
}

/** Ajustes > Medidores, con una muestra al lado. */
class MeterSettings : public juce::Component
{
public:
    explicit MeterSettings (AppContext&);
    ~MeterSettings() override;
    void resized() override;

private:
    struct ColourButton;
    void apply();
    void refresh();

    AppContext& ctx;
    juce::Label widthLabel { {}, T ("Ancho") }, unitLabel { {}, T ("Unidades") }, paletteLabel { {}, T ("Colores") },
                midLabel { {}, T ("Aviso desde (dBFS)") }, highLabel { {}, T ("Peligro desde (dBFS)") }, info;
    juce::ComboBox width, unit, palette;
    juce::Slider mid, high;
    juce::ToggleButton gradient { T ("Transición suave entre colores") };
    juce::OwnedArray<ColourButton> colours;
    std::unique_ptr<juce::Component> preview;
};

} // namespace txs
