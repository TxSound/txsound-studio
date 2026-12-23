#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>   // PropertiesFile
#include <atomic>
#include <optional>

/**
    Normalizar clips: medida del fragmento de audio que usa el clip (pico, RMS o sonoridad integrada
    EBU R128) y la ganancia de clip que lo lleva al valor objetivo. No modifica el archivo de audio.
*/
namespace txs::Normalize
{
enum class Mode { peak, rms, lufs };

struct Settings
{
    Mode mode = Mode::peak;
    float target = -1.0f;   // dBFS (pico, RMS) o LUFS
};

/** Objetivo por defecto de cada tipo: pico -1 dBFS, RMS -20 dBFS, -23 LUFS (EBU R128). */
float defaultTarget (Mode);
juce::String unitOf (Mode);
juce::String nameOf (Mode);

struct Measure
{
    float peakDb = -100.0f;   // pico de muestra, dBFS
    float rmsDb = -100.0f;    // RMS de todos los canales, dBFS
    float lufs = -100.0f;     // sonoridad integrada (BS.1770, con puertas)
};

/** Como cuenta un archivo mono en LUFS. Por defecto, el archivo tal cual (BS.1770: un canal), como Nuendo. Con la opcion,
    como suena en la mezcla: por los dos lados, 3 dB mas. Es un ajuste del programa y vale igual para Normalizar, el nivel
    del clip y Nivelar voz: el mismo objetivo tiene que dar el mismo resultado en los tres. */
inline std::atomic<bool> monoAsInMix { false };
void loadMono (juce::PropertiesFile&);
void saveMono (juce::PropertiesFile&, bool asInMix);

/** Mide [start, start + num) muestras del lector. nullopt si no hay audio. */
std::optional<Measure> measure (juce::AudioFormatReader&, juce::int64 start, juce::int64 num, bool mix = monoAsInMix);

/** Valor de la medida para un tipo. */
float valueFor (const Measure&, Mode);

/** Ganancia (dB) que lleva la medida al objetivo; nullopt si el clip es silencio. */
std::optional<float> gainFor (const Measure&, const Settings&);

/** Ultimo ajuste usado (preferencias del programa). */
Settings load (juce::PropertiesFile&);
void save (juce::PropertiesFile&, const Settings&);
} // namespace txs::Normalize
