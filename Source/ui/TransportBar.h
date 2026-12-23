#pragma once

#include "MonitorControls.h"
#include "TalkbackPanel.h"
#include "ConnectPanel.h"

namespace txs
{

/** Barra de transporte: inicio, play, stop, grabar, ciclo, metronomo, contador y tempo. */
class TransportBar : public juce::Component,
                     private juce::Timer
{
public:
    explicit TransportBar (AppContext&);

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (bool showMixer)> onViewChange;

    /** Abre la edicion del contador para escribir un TC y llevar el cursor alli. */
    void editCounter();
    void setMixerShown (bool);

private:
    void timerCallback() override;
    void invoke (juce::CommandID);
    void showCounterMenu();

    AppContext& ctx;

    juce::TextButton rtzButton { T ("⏮") }, playButton { T ("▶") }, stopButton { T ("■") },
                     recordButton { T ("●") }, loopButton { T ("Ciclo") }, clickButton { T ("Metrónomo") },
                     editViewButton { T ("Edición") }, mixViewButton { T ("Mezcla") };
    juce::Label counter, counterSub, tempoLabel, tempoValue, sigLabel, monitorLabel;
    juce::Slider monitorLevel;
    MonitorButtons monitorButtons { ctx };
    TalkButton talkButton { ctx };
    ConnectButton connectButton { ctx };
};

} // namespace txs
