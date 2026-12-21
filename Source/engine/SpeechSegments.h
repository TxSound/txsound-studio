#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

/**
    Tramos de voz de un archivo para la linea de ganancia (S2c): palabras y silabas aproximadas.

    Se detectan por el nivel (envolvente), no reconociendo el habla: una palabra es un tramo entre pausas o
    bajadas fuertes, y una silaba, un tramo entre dos bajadas del nivel. En habla muy ligada dos palabras pueden
    salir juntas; para eso se puede marcar el tramo a mano.
*/
namespace txs::Speech
{
struct Segment { double start = 0.0, end = 0.0; };

struct Analysis
{
    std::vector<Segment> words, syllables;      // en orden, sin solaparse (segundos del archivo)
};

/** Envolvente: nivel RMS en dB cada hopSeconds, de la mezcla de los canales. */
constexpr double hopSeconds = 0.005;
std::vector<float> envelope (juce::AudioFormatReader&, const std::function<bool()>& shouldStop = {});

Analysis analyse (const std::vector<float>& envelopeDb);

/** Tramo que contiene t (nullptr si ninguno). */
const Segment* find (const std::vector<Segment>&, double t);
} // namespace txs::Speech
