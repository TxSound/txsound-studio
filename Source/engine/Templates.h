#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs::Templates
{
    enum class Type { mono, stereo, fx, group, folder };

    struct TrackDef
    {
        juce::String name;
        Type type = Type::mono;
        juce::uint32 colour = 0xff3cc8e6;
        juce::String into;          // grupo o carpeta por donde sale (vacio: al master)
        juce::String sendTo;        // pista FX a la que envia, post-fader
        float sendDb = 0.0f;
        const char* insert = nullptr;   // plugin incluido en Studio (las FX, 100 % humedas)
    };

    /** «Llave» (bus solo llave) con envios de las voces, y TxSound Ducker en la musica escuchandola. */
    struct Ducking
    {
        juce::String track;             // donde va el Ducker (vacio: la plantilla no lleva)
        juce::StringArray voices;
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
        Ducking ducking;
    };

    const std::vector<Template>& getAll();
    const Template* find (const juce::String& id);

    /** Configura una sesion recien creada segun la plantilla. Devuelve un aviso para el usuario si algo no se ha podido
        poner (el Ducker no esta instalado o Studio aun no ha buscado los plugins); vacio si todo ha ido bien. */
    juce::String apply (te::Edit&, const juce::String& templateId);

    /** Pistas y enrutamiento de la plantilla, en texto, para la pantalla de inicio. */
    juce::String describe (const Template&);

    /** TxSound Ducker entre los plugins encontrados (nullptr si no esta). */
    std::unique_ptr<juce::PluginDescription> findDucker (te::Engine&);

    //==============================================================================
    // Objetivo de sonoridad guardado en la sesion (lo usa la exportacion)
    /** Los objetivos de entrega de siempre. Los mismos en exportar, normalizar, el procesado offline y los medidores. */
    struct Loudness { int id; const char* name; float lufs; };
    inline const std::vector<Loudness>& loudness()
    {
        static const std::vector<Loudness> v { { 1, "Emisión TV, EBU R128", -23.0f }, { 5, "Cuña de radio", -18.0f }, { 2, "Podcast / locución", -16.0f },
                                               { 3, "Música en plataformas", -14.0f }, { 6, "Música urbana", -8.0f } };
        return v;
    }
    inline juce::String loudnessText (const Loudness& l)     { return juce::String::fromUTF8 (l.name) + " (" + juce::String (juce::roundToInt (l.lufs)) + " LUFS)"; }

    float getLoudnessTarget (te::Edit&);
    float getTruePeakCeiling (te::Edit&);
    juce::String getLoudnessNorm (te::Edit&);
    void setLoudnessTarget (te::Edit&, float lufs, float truePeak, const juce::String& norm);

    /** Sesiones sin objetivo de sonoridad: solo cuenta el pico real. */
    bool hasLoudnessTarget (te::Edit&);
    void setNoLoudnessTarget (te::Edit&, float truePeak);
}
