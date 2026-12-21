#pragma once

#include "AppContext.h"
#include "engine/ClipLevel.h"

namespace txs
{

class EditView;

/** Fila de informacion de la ventana de edicion: TC de inicio, final y duracion de lo seleccionado (un tramo o
    clips), su nivel, su ganancia y su polaridad. El inicio y el final se escriben para seleccionar un tramo. */
class InfoBar : public juce::Component,
                private juce::Timer
{
public:
    InfoBar (AppContext&, EditView&);
    ~InfoBar() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh()              { timerCallback(); }

    /** Empieza a escribir el TC de inicio. */
    void editStart()            { start.showEditor(); }

private:
    void timerCallback() override;
    void typed (bool isStart);
    void typedGain();
    void updateLevel (const juce::Array<te::AudioClipBase*>&, double a, double b);

    struct Result
    {
        std::atomic<bool> ready { false }, cancel { false };
        float peakDb = -100.0f, lufs = -100.0f;
        bool single = false, ok = false;
    };

    AppContext& ctx;
    EditView& view;
    juce::Label startName, start, endName, end, lengthName, length, levelName, level, gainName, gain;
    juce::TextButton polarity { T ("Ø") };
    std::vector<ClipLevel::Piece> pieces;       // lo que se esta midiendo o se ha medido
    std::shared_ptr<Result> result;
    juce::uint32 changedAt = 0;
    juce::ThreadPool pool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InfoBar)
};

} // namespace txs
