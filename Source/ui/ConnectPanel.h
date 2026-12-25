#pragma once

#include "AppContext.h"
#include "engine/ConnectStation.h"

namespace txs
{

/** «Connect» en el transporte y en la pantalla de inicio: en verde, la conexion esta abierta, con cuantos hay. Abre el panel. */
class ConnectButton : public juce::TextButton,
                      private juce::Timer
{
public:
    explicit ConnectButton (AppContext&);

    static constexpr int width = 104;

    /** Devuelve si debe verse: con TxSound Connect instalado. */
    bool refresh();

private:
    void timerCallback() override                       { refresh(); }

    AppContext& ctx;
    juce::uint32 lastLook = 0;
    bool available = false;
};

/** La conexion con Locucion y Direccion: abrirla, quien esta, en que pista entra su voz y a que volumen se oye a cada uno. */
class ConnectPanel : public juce::Component,
                     private juce::Timer
{
public:
    explicit ConnectPanel (AppContext&);

    void paint (juce::Graphics&) override;
    void resized() override;

    static void show (AppContext&);                     // en una ventana que no bloquea Studio
    static void advise (AppContext&);                   // se ha puesto a mano un plugin de Connect: avisa sin bloquear
    static void closeWindows();                         // esa y las de los plugins

    /** Con la cuenta de quien hay. Hilo de la interfaz. */
    juce::String statusText() const;

private:
    void timerCallback() override;
    void load();
    void fillTracks();
    void toggle();
    void storeLevels();

    struct Row { juce::Label name; juce::Slider level; juce::TextButton mute; juce::Rectangle<int> meter; float db = -100.0f; };

    AppContext& ctx;
    juce::TextButton connect, links, voice, removeOld;
    juce::Label status, trackLabel, levelLabel, warning;
    juce::ComboBox track;
    juce::ToggleButton chooseTrack, atStart;
    juce::Label hearsLabel, hearsNow;                   // la Locucion oye a las Direcciones
    juce::ComboBox hears;
    juce::Slider hearsLevel;
    Row rows[ConnectStation::numWho];
    std::vector<te::EditItemID> trackIds;
    juce::String shownTracks, problem;
    bool loading = false;
    int ticks = 0;
};

} // namespace txs
