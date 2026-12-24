#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>

/**
    MP3 con el FFmpeg que ya lleva Studio (libmp3lame, LGPL).
    La lectura es en coma flotante y sin recortar: asi se ve el pico real que tendra al descodificarlo, aunque pase de 0 dBTP.
*/
namespace txs::Mp3
{
/** false si Studio se ha compilado sin FFmpeg. */
bool available();

/** Solo 44,1 y 48 kHz. Si no se puede, nullptr, y el stream sigue siendo de quien llama. */
std::unique_ptr<juce::AudioFormatWriter> createWriter (juce::OutputStream*, double rate, int channels, int kbps);

/** Descodifica el archivo entero por bloques de 4096 muestras como mucho. start (frecuencia, canales) llega antes que el primero. */
bool decode (const juce::File&, const std::function<void (double, int)>& start, const std::function<void (juce::AudioBuffer<float>&, int)>& block);
} // namespace txs::Mp3
