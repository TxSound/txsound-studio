#pragma once

#include "SurfaceAutomation.h"

namespace te = tracktion;

namespace txs
{

/**
    Controladora en protocolo HUI (Mackie HUI y emulaciones).
    Tracktion no trae HUI; esta clase lo implementa sobre su ControlSurface, igual que su MackieMCU.

    Alcance: 8 faders (14 bits, con toque), V-Pots como panoramicos (pulsar V-Sel: centro),
    select, mute, solo y rec de cada canal, bancos (8 canales) y canal a canal, transporte
    (rebobinar, avanzar, stop, play, grabar, ciclo, al inicio y al final), nombres de 4 letras y medidores.

    Protocolo: ping 90 00 00 cada segundo (respuesta 90 00 7f). Botones: b0 0f zona + b0 2f 4p/0p
    (entrada) y b0 0c zona + b0 2c 4p/0p (luces). Fader z: b0 0z alto + b0 2z bajo.
    V-Pot p: b0 4p delta (>40: +, <40: -). Anillo: b0 1y valor. Medidor: a0 0y sv.
*/
class HuiSurface : public te::ControlSurface,
                   private juce::Timer
{
public:
    static constexpr const char* name = "HUI";

    explicit HuiSurface (te::ExternalControllerManager&);
    ~HuiSurface() override;

    void initialiseDevice (bool connect) override;
    void shutDownDevice() override;
    void acceptMidiMessage (int idx, const juce::MidiMessage&) override;

    void moveFader (int channelNum, float newSliderPos) override;
    void movePanPot (int channelNum, float newPan) override;
    void updateSoloAndMute (int channelNum, te::Track::MuteAndSoloLightState, bool isBright) override;
    void playStateChanged (bool isPlaying) override;
    void recordStateChanged (bool isRecording) override;
    void loopOnOffChanged (bool isLoopOn) override;
    void faderBankChanged (int newStartChannelNumber, const juce::StringArray& trackNames) override;
    void channelLevelChanged (int channel, float l, float r) override;
    void trackSelectionChanged (int channel, bool isSelected) override;
    void trackRecordEnabled (int channel, bool isEnabled) override;

    /** Luces de modo y de mute automatizado: solo envia lo que cambia. */
    void refreshAutomationLights (bool all = false);

    /** Solo para pruebas: recibe todo lo que se enviaria a la controladora. */
    std::function<void (const juce::MidiMessage&)> onSend;

    // Zonas y puertos de HUI usados (tabla del protocolo)
    enum Zone { zoneChannelNav = 0x0a, zoneTransport = 0x0e, zoneTransport2 = 0x0f, zoneAutoMode = 0x18 };
    enum AutoPort { autoTrim = 0, autoLatch = 1, autoRead = 2, autoOff = 3, autoWrite = 4, autoTouch = 5 };
    enum StripPort { portFader = 0, portSelect = 1, portMute = 2, portSolo = 3, portVSel = 5, portRec = 7 };

private:
    void timerCallback() override;
    void send (const juce::MidiMessage&);
    void led (int zone, int port, bool on);
    void button (int zone, int port, bool down);

    SurfaceAutomation automation { *this };
    juce::uint32 lastPing = 0;
    int shownMode = -1, shownTalk = -1, autoMuted = 0;
    int currentZone = -1;
    int faderHi[8] {};
    bool online = false;
};

} // namespace txs
