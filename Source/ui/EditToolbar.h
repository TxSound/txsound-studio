#pragma once

#include "AppContext.h"

namespace txs
{

/** Como se ve y se edita la linea de ganancia de los clips. */
struct GainTool
{
    bool on = false;            // linea visible: el cuerpo del clip edita la ganancia y la barra del nombre lo mueve
    bool syllables = false;     // al senalar se elige la silaba (false: la palabra)
};

/** Fila encima de la regla (S2c): rejilla, desplazamiento, modo de grabacion, pinchazo y linea de ganancia. */
class EditToolbar : public juce::Component,
                    private juce::Timer
{
public:
    EditToolbar (AppContext&, GainTool&);

    void resized() override;
    void paint (juce::Graphics&) override;
    static int rowsFor (int width)      { return width < 1000 ? 2 : 1; }      // muy estrecha, en dos filas: en una no se leian los botones

    /** Al cambiar la linea de ganancia. */
    std::function<void()> onGainChange, onRectify;

    void refresh()      { timerCallback(); }

private:
    void timerCallback() override;
    void showWaveMenu();

    AppContext& ctx;
    GainTool& gain;
    juce::TextButton grid { "Rejilla" }, punch { "Pinchazo in/out" }, recover { "Recuperar" }, gainLine { "Ganancia de clip" }, wave { T ("Onda ×1") }, soloFollow { T ("Solo al clip") };
    juce::ComboBox gridUnit, nudgeUnit, recordMode, preRoll, postRoll, gainLevel;
    juce::Label nudgeLabel, recordLabel;
    juce::TextButton preRollButton { "Pre-roll" }, postRollButton { "Post-roll" };
    std::vector<juce::Rectangle<int>> separators;
};

} // namespace txs
