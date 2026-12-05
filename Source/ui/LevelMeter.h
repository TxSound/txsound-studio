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
    void mouseDown (const juce::MouseEvent&) override   { clipped[0] = clipped[1] = false; repaint(); }

    static float dbToProportion (float db);

private:
    void timerCallback() override;

    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdTicks[2] { 0, 0 };
    bool clipped[2] { false, false };
};

} // namespace txs
