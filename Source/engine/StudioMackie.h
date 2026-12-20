#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Mackie Control de Studio: el MackieMCU de Tracktion con lo que necesita una emulacion como
    EuControl (Avid S3/Artist):

    - Escala de fader: la de Tracktion pone 0 dB en el 74 % del recorrido; las superficies Mackie lo
      tienen mas arriba. Se convierte por tramos para que 0 dB de Studio caiga en el 0 dB de la
      superficie (calibrable en Ajustes > Controladoras); los extremos (-inf y +6 dB) no cambian.
    - Sesion: se pasa a todas las controladoras activas aunque sus puertos se abran despues de abrir
      la sesion (Tracktion solo se la pasa a las activas en ese momento; sin ella no se envian nombres,
      faders ni panoramicos).
    - Al presentarse la superficie (SysEx 01, tambien por el puerto del extensor) se le envia todo el
      estado: nombres, faders, panoramicos, luces.
    - Pantalla: nombres de pista arriba y panoramico abajo (<C>, L50, R25).
    - Asignacion: el boton Pan estandar (nota 2A, que Tracktion usa para plugins) deja los V-Pots en
      panoramico, y su luz se enciende para que la superficie sepa que los encoders son panoramicos.
*/
class StudioMackie : public te::MackieMCU
{
public:
    explicit StudioMackie (te::ExternalControllerManager&);
    ~StudioMackie() override;

    /** 0 dB de la superficie, como fraccion del recorrido (0-1). */
    static void setSurfaceZeroDb (float fraction);
    static float getSurfaceZeroDb();
    static constexpr float defaultSurfaceZeroDb = 0.81f;

    /** Escala calibrada por puntos: dB de cada marca de la superficie y su posicion (0-1). La marca de
        abajo del todo lleva db = bottomDb. Vacia = escala de fabrica (un solo punto: 0 dB en defaultSurfaceZeroDb). */
    struct CurvePoint { float db = 0.0f, q = 0.0f; };
    static constexpr float bottomDb = -1000.0f;
    static void setCurve (std::vector<CurvePoint>);
    static std::vector<CurvePoint> getCurve();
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

    /** Pasa la sesion abierta a las controladoras activas que aun no la tienen. Devuelve si cambio algo. */
    static bool syncEdit (te::Engine&);

private:
    struct EditSync : juce::Timer
    {
        explicit EditSync (te::Engine& e) : engine (e) {}
        void timerCallback() override { syncEdit (engine); }
        te::Engine& engine;
    };

    EditSync editSync;
    void showPan (int channelNum);
};

} // namespace txs
