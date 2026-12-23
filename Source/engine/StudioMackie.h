#pragma once

#include "SurfaceAutomation.h"

namespace te = tracktion;

namespace txs
{

/**
    Mackie Control de Studio: el MackieMCU de Tracktion con lo que necesitan las superficies Mackie y
    sus emulaciones:

    - Escala de fader: la de Tracktion no coincide con la impresa en las superficies. Se convierte por
      tramos en dB, con una escala Mackie Control estandar de fabrica o con la calibrada en
      Ajustes > Controladoras (FaderCalibrator).
    - Sesion: se pasa a todas las controladoras activas aunque sus puertos se abran despues de abrir
      la sesion (Tracktion solo se la pasa a las activas en ese momento; sin ella no se envian nombres,
      faders ni panoramicos).
    - Al presentarse la superficie (SysEx 01, tambien por el puerto del extensor) se le envia todo el
      estado: nombres, faders, panoramicos, luces.
    - Pantalla: nombres de pista arriba y panoramico abajo (<C>, L50, R25).
    - Asignacion: el boton Pan estandar (nota 2A, que Tracktion usa para plugins) deja los V-Pots en
      panoramico, y su luz se enciende para que la superficie sepa que los encoders son panoramicos.
    - Automatizacion: toque de los faders (notas 68-70) y botones de modo estandar (4A lectura/apagada,
      4B escritura, 4D toque, 4E enganche; 50 guardar, 51 deshacer). Tracktion usa esas notas para otras cosas.
*/
class StudioMackie : public te::MackieMCU
{
public:
    explicit StudioMackie (te::ExternalControllerManager&);
    ~StudioMackie() override;

    /** Escala por puntos: dB de cada marca de la superficie y su posicion (0-1). La marca de abajo del
        todo lleva db = bottomDb. Vacia = escala de fabrica. */
    struct CurvePoint { float db = 0.0f, q = 0.0f; };
    static constexpr float bottomDb = -1000.0f;
    static void setCurve (std::vector<CurvePoint>);
    static std::vector<CurvePoint> getCurve();       // la calibrada; vacia si esta la de fabrica

    /** Mackie Control estandar (aproximada): 0 dB en el 75 % del recorrido, +10 arriba, -inf abajo. */
    static const std::vector<CurvePoint>& factoryCurve();

    /** Completa las marcas capturadas: por arriba, hasta el maximo real del fader (con la pendiente de las
        dos marcas mas altas, +12 como mucho); por abajo, hasta -inf. Vacia si no hay dos marcas validas. */
    static std::vector<CurvePoint> completeCurve (std::vector<CurvePoint> captured, float maxPosition);

    static bool isValidCurve (const std::vector<CurvePoint>&);   // posiciones crecientes con el nivel
    static juce::String curveToString (const std::vector<CurvePoint>&);
    static std::vector<CurvePoint> curveFromString (const juce::String&);

    /** Durante la calibracion el fader 1 no mueve la pista 1 (solo se lee su posicion). */
    static void setCalibrating (bool);

    /** Ultima posicion recibida del fader 1 (0-1), para calibrar. -1 si aun no se ha movido. */
    static float getLastRawFader1();

    /** Conversion de posicion de fader de Studio (Tracktion) a la superficie y al reves. */
    static float toSurface (float studioPos);
    static float toStudio (float surfacePos);

    static juce::String panText (float pan);

    void initialiseDevice (bool connect) override;
    void acceptMidiMessageInt (int deviceIdx, const juce::MidiMessage&) override;
    void moveFader (int channelNum, float newSliderPos) override;
    void moveMasterLevelFader (float newPos) override;
    void movePanPot (int channelNum, float newPan) override;
    void faderBankChanged (int newStartChannelNumber, const juce::StringArray& trackNames) override;
    void setAssignmentMode (AssignmentMode) override;
    void updateSoloAndMute (int channelNum, te::Track::MuteAndSoloLightState, bool isBright) override;

    // La automatizacion la lleva txs::Automation: las luces y el grabador de Tracktion no se usan
    void automationReadModeChanged (bool) override {}
    void automationWriteModeChanged (bool) override {}
    void undoStatusChanged (bool, bool) override {}

    /** Luces de modo y de mute automatizado: solo envia lo que cambia. */
    void refreshAutomationLights (bool all = false);

    /** Pasa la sesion abierta a las controladoras activas que aun no la tienen. Devuelve si cambio algo. */
    static bool syncEdit (te::Engine&);

private:
    struct EditSync : juce::Timer
    {
        explicit EditSync (te::Engine& e) : engine (e) {}
        void timerCallback() override { syncEdit (engine); }
        te::Engine& engine;
    };

    struct Lights : juce::Timer
    {
        explicit Lights (StudioMackie& m) : owner (m) {}
        void timerCallback() override { owner.refreshAutomationLights(); }
        StudioMackie& owner;
    };

    SurfaceAutomation automation { *this };
    Lights lights { *this };
    int shownMode = -1, shownTalk = -1;
    juce::uint32 autoMuted = 0;     // un bit por canal

    EditSync editSync;
    void showPan (int channelNum);
};

} // namespace txs
