#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs::LoudnessExport
{
    /** Exportacion de la mezcla (bounce), como "Bounce Mix" en Pro Tools o
        "Exportar mezcla de audio" en Nuendo, con normalizacion a sonoridad. */
    struct Settings
    {
        juce::File destination;
        int bitDepth = 24;                  // 16 (con dither) o 24
        double sampleRate = 48000.0;
        bool normaliseLoudness = true;
        float targetLufs = -16.0f;
        float truePeakCeiling = -1.0f;      // dBTP: la ganancia nunca supera este techo
    };

    struct Result
    {
        bool ok = false;
        juce::String error;
        float sourceLufs = -100.0f, sourceTruePeak = -100.0f;
        float appliedGainDb = 0.0f;
        float finalLufs = -100.0f, finalTruePeak = -100.0f;
        bool limitedByTruePeak = false;
        double lengthSeconds = 0.0;
    };

    /** Mide sonoridad integrada (LUFS) y pico real (dBTP) de un archivo. */
    void measureFile (const juce::File&, float& lufs, float& truePeakDb, double& lengthSeconds);

    /** Renderiza la sesion entera (con los inserts del master) y escribe el archivo final. */
    Result exportMix (te::Edit&, const Settings&);
}
