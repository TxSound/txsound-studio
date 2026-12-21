#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace txs
{

/**
    Medidor de picos vertical (1 o 2 canales), escala -60..+6 dBFS con caida y retencion de pico.
    'source' devuelve el pico (dBFS) de cada canal desde la ultima lectura.
*/
class LevelMeter : public juce::Component,
                   private juce::Timer
{
public:
    LevelMeter();

    std::function<float (int channel)> source;
    std::function<int()> numChannels = [] { return 2; };

    void paint (juce::Graphics&) override;
    /** Clic: apaga la luz de tope y olvida el pico maximo. Clic derecho: onMenu (ancho, unidades y colores). */
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onMenu;

    static float dbToProportion (float db);

    /** Valores que se marcan en la escala, ya en la unidad elegida. offset: valor mostrado = dBFS + offset. */
    static std::vector<int> marks (int offset, float height);

private:
    void timerCallback() override;

    float maximum = -100.0f;                            // pico mas alto desde el ultimo clic
    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdTicks[2] { 0, 0 };
    bool clipped[2] { false, false };
};

} // namespace txs
