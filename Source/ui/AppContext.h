#pragma once

#include "engine/StudioEngine.h"
#include "engine/SessionTimecode.h"
#include "edu/HelpCatalog.h"
#include "edu/Shortcuts.h"
#include "ui/Text.h"
#include "ui/TXLookAndFeel.h"

namespace txs
{

using tx::T;

/** Lo que comparten todas las vistas: motor, comandos, ayuda y aspecto. */
struct AppContext
{
    StudioEngine& studio;
    juce::ApplicationCommandManager& commands;
    HelpCatalog& help;
    juce::LookAndFeel& lnf;

    /** Las pistas elegidas en Edicion, y elegir una (con Ctrl o Mayus, varias). Las pone la ventana principal. */
    std::function<juce::Array<te::AudioTrack*>()> selectedTracks = {};
    std::function<void (te::AudioTrack&, juce::ModifierKeys)> pickTrack = {};

    /** Elige un archivo y lo pone en una pista de referencia nueva (0, 1 o 2). La pone la ventana principal. */
    std::function<void (int)> chooseReference = {};

    te::Edit* edit() const                  { return studio.getEdit(); }
    te::SelectionManager& selection() const { return studio.getSelectionManager(); }
};

namespace Fmt
{
    inline juce::String db (float v, int decimals = 1)
    {
        if (v <= -99.0f) return T ("-∞");
        return (v > 0.0f ? "+" : "") + juce::String (v, decimals);
    }

    inline juce::String minSec (double seconds)
    {
        const auto ms = juce::roundToInt (std::abs (seconds) * 1000.0);       // igual que SessionTc::formatAs
        return (seconds < 0 ? "-" : "") + juce::String::formatted ("%d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    }

    inline juce::String barsBeats (te::Edit& edit, te::TimePosition t)
    {
        auto bb = edit.tempoSequence.toBarsAndBeats (t);
        const int ticks = juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0) % 960;
        return juce::String::formatted ("%d | %d | %03d", bb.bars + SessionTc::firstBar (edit), bb.getWholeBeats() + 1, ticks);
    }
}

} // namespace txs
