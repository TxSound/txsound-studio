#pragma once

#include "StudioMackie.h"

namespace txs
{

/**
    Pasos del asistente de calibracion de la escala de fader (Mackie), sin interfaz.

    Paso 0: fader arriba del todo (el maximo real que envia la controladora). Despues, cada marca de su
    escala de arriba abajo; las que no tenga o a las que el fader no llegue se saltan. Con dos marcas basta:
    lo que falta por arriba (hasta el maximo real) y por abajo lo completa StudioMackie::completeCurve.
*/
class FaderCalibrator
{
public:
    static const std::vector<float>& marks();      // dB, de arriba abajo; la ultima es bottomDb
    static constexpr int minMarks = 2;             // sin contar la de abajo del todo

    enum class Result { ok, noPosition, notLower, finished, tooFew };

    int stepIndex() const                { return step; }                       // 0 = arriba del todo
    int numSteps() const                 { return (int) marks().size() + 1; }
    bool isTopStep() const               { return step == 0; }
    bool isLastStep() const              { return step == numSteps() - 1; }
    float currentMark() const            { return marks()[(size_t) juce::jmax (0, step - 1)]; }

    /** Guarda la posicion (0-1, -1 si aun no ha llegado ninguna) para el paso actual. */
    Result capture (float q);

    /** Pasa a la marca siguiente sin guardar nada (el paso 0 no se salta). */
    Result skip();
    void back();

    /** Escala completa, valida solo cuando capture o skip devuelven finished. */
    std::vector<StudioMackie::CurvePoint> curve() const;

private:
    Result advance();
    int capturedMarks() const;

    int step = 0;
    float top = -1.0f;
    std::vector<std::pair<int, float>> taken;      // paso y posicion
};

} // namespace txs
