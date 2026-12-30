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

    //==============================================================================
    // Un canal con lo suyo (0.59). Se guarda en la pista o, el del master, en la sesion; sin nada, vale lo general.

    /** Un canal: una pista, un grupo... o el master de la sesion (track, nullptr). */
    struct Channel { te::Edit* edit = nullptr; te::AudioTrack* track = nullptr; };

    struct Look
    {
        const Unit* unit = nullptr;
        bool own = false;                               // ha elegido su unidad
        std::optional<float> target;                    // dBFS o LUFS: el suyo o, en LUFS, el de la sesion
        juce::Range<float> zone;                        // donde cambia de color
    };
    Look look();                                        // lo general
    Look look (const Channel&);

    /** unit vacia: vuelve a lo general. Sin target: en LUFS, el objetivo de la sesion; en las demas, ninguno. */
    void setLook (const Channel&, const juce::String& unit, std::optional<float> target);

    struct Preset { const char* name; const char* unit; std::optional<float> target; };
    const std::vector<Preset>& presets();

    juce::String targetText (const Look&);              // «-10 dBFS», en la escala de su unidad
    juce::PopupMenu unitMenu (std::function<void (juce::String id)> choose, const Unit* current = nullptr);
    int channelWidth();                                 // ancho del medidor de un canal, con su escala
    juce::ChangeBroadcaster& changes();

    /** Menu del clic derecho en un medidor. */
    void showMenu (AppContext&);

    /** El mismo, con lo de ese canal delante. Con varias pistas elegidas, si es una de ellas, vale para todas. */
    void showMenu (AppContext&, Channel, juce::Component& target);
    std::vector<Channel> channelsFor (AppContext&, Channel);

    /** Clic en la etiqueta de la unidad: solo la lista de unidades, para ese canal; sin canal, la general. */
    void showUnits (AppContext&, Channel, juce::Component& target);

    /** Mide esos canales y mueve su ganancia de entrada, nunca el fader. Avisa solo si alguno no llega. */
    void fit (AppContext&, const std::vector<Channel>&);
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
