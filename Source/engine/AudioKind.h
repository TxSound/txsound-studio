#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

/**
    Que es un audio: voz, musica o efectos (0.47). Sin internet y sin modelos: por como cambia el nivel (el habla sube y baja unas
    cuatro veces por segundo y tiene pausas), por el tono (la voz tiene uno, que se mueve; la musica, varios que se sostienen) y por
    los graves. Acierta con lo claro; una voz con musica debajo es musica.
*/
namespace txs
{
enum class AudioKind { unknown, voice, music, effect };

struct AudioFeatures
{
    double seconds = 0.0;           // lo que se ha mirado
    float level = -100.0f;          // dBFS RMS de lo que suena
    float pauses = 0.0f;            // parte de los tramos de 20 ms muy por debajo de su segundo
    float syllables = 0.0f;         // parte del movimiento del nivel que va de 2 a 8 veces por segundo
    float voiced = 0.0f;            // parte de lo que suena con un tono de voz
    float glide = 0.0f;             // cuanto se mueve ese tono, en semitonos
    float bass = 0.0f;              // energia por debajo de 90 Hz
    float steady = 0.0f;            // 0 a 1: cuanto se parece el espectro al de un cuarto de segundo antes
    float flat = 0.0f;              // 0 a 1: de tono puro a ruido
    float active = 0.0f;            // parte del tiempo en que suena algo
};

/** Mira como mucho 24 s, repartidos por el tramo. */
AudioFeatures listenTo (juce::AudioFormatReader&, double startSeconds, double lengthSeconds, const std::function<bool()>& shouldStop = {});
AudioKind kindOf (const AudioFeatures&);
} // namespace txs
