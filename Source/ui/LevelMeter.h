#pragma once

#include "MeterStyle.h"

namespace txs
{

/**
    Medidor vertical (1 o 2 canales) en la unidad elegida (MeterStyle).
    'source' devuelve el pico (dBFS) de cada canal desde la ultima lectura: es lo que se ve en las unidades de pico, con
    caida y retencion, y lo que enciende la luz de tope en todas.
    'reading' devuelve la lectura de las demas (RMS, K, LUFS, VU, PPM), que ya trae su propio movimiento.
*/
class LevelMeter : public juce::Component,
                   private juce::Timer
{
public:
    LevelMeter();

    std::function<float (int channel)> source, reading;
    std::function<MeterStyle::Look()> look;             // sin ella, lo general
    std::function<int()> numChannels = [] { return 2; };

    void paint (juce::Graphics&) override;
    /** Clic: apaga la luz de tope y olvida el pico maximo. Clic derecho: onMenu (ancho, unidades y colores). */
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onMenu;

    /** Pastilla con la unidad, para ponerla al lado. Clic: cambiarla. */
    static void paintUnit (juce::Graphics&, juce::Rectangle<float>, const MeterStyle::Unit&, bool lit);
    std::function<void()> onUnit;                       // clic en la unidad, abajo del todo; sin ella, onMenu
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { if (std::exchange (overUnit, false)) repaint(); }
    static constexpr int unitHeight = 15;

    float shown (int channel) const                     { return level[juce::jlimit (0, 1, channel)]; }     // dBFS o LUFS

    /** Valores que se marcan en la escala, ya en esa unidad. */
    static std::vector<int> marks (const MeterStyle::Unit&, float height);

private:
    void timerCallback() override;
    int bars() const;                                   // la sonoridad es una sola, de los dos canales

    MeterStyle::Look current() const    { return look ? look() : MeterStyle::look(); }

    bool showsUnit() const              { return getWidth() >= 30 && getHeight() >= 90; }
    bool overUnit = false;
    int idle = 0;                                       // sin cambios no se vuelve a pintar

    const void* lastUnit = nullptr;
    float maximum = -100.0f;                            // pico mas alto desde el ultimo clic
    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdTicks[2] { 0, 0 };
    bool clipped[2] { false, false };
};

} // namespace txs
