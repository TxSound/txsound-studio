#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs::Templates
{
    struct TrackDef
    {
        juce::String name;
        bool stereo = false;
        juce::uint32 colour = 0xff3cc8e6;
    };

    struct Template
    {
        juce::String id, name, description;
        std::vector<TrackDef> tracks;
        double bpm = 120.0;
        bool click = false;
        float loudnessTarget = -16.0f;   // LUFS integrados para la exportacion
        float truePeakCeiling = -1.0f;   // dBTP
        juce::String loudnessNorm;       // norma de referencia (texto para el alumno)
        bool barsDisplay = false;        // regla y contador en compases (musica); si no, en timecode
    };

    const std::vector<Template>& getAll();
    const Template* find (const juce::String& id);

    /** Configura una sesion recien creada segun la plantilla. */
    void apply (te::Edit&, const juce::String& templateId);

    //==============================================================================
    // Objetivo de sonoridad guardado en la sesion (lo usa la exportacion)
    float getLoudnessTarget (te::Edit&);
    float getTruePeakCeiling (te::Edit&);
    juce::String getLoudnessNorm (te::Edit&);
    void setLoudnessTarget (te::Edit&, float lufs, float truePeak, const juce::String& norm);
}
