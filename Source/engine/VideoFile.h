#pragma once

#include "Video.h"

/**
    Archivos de video con FFmpeg (enlazado de forma dinamica, LGPL): abrir para verlo, sacar su audio y convertirlo
    a un formato en el que todos los cuadros son completos. Solo este archivo y su .cpp saben de FFmpeg.
*/
namespace txs::VideoFile
{
/** Extensiones que se ofrecen al importar (con punto y comodin, separadas por ;). */
juce::String wildcard();
bool isVideo (const juce::File&);

/** Lo abre para verlo. La imagen se reduce si pasa de maxWidth x maxHeight. nullptr y error si no se puede. */
std::unique_ptr<Video::Source> open (const juce::File&, juce::String& error, int maxWidth = 1920, int maxHeight = 1080);

/** Avance de 0 a 1; devuelve false para cancelar. */
using Progress = std::function<bool (double)>;

/** El audio del video, en WAV de 24 bits y a su frecuencia: un archivo por pista de audio. Las pistas mono seguidas van de
    dos en dos (1 a L, 2 a R), como en los MXF de television; con mas de dos canales, mezclado a estereo. Cada archivo
    empieza en el primer cuadro del video. Sin audio, lista vacia. */
juce::Result extractAudio (const juce::File& video, const juce::File& folder, juce::Array<juce::File>& created, const Progress&);

/** Copia solo imagen en DNxHR SQ (MOV): cuadros completos, a velocidad constante y con el TC de origen. Con fpsNum y fpsDen,
    a esos cuadros por segundo: dura lo mismo, repitiendo o saltando cuadros. */
juce::Result convertToIntra (const juce::File& video, const juce::File& destination, const Progress&, int fpsNum = 0, int fpsDen = 1);

/** Version y licencia de la biblioteca, para Acerca de. */
juce::String libraryInfo();
} // namespace txs::VideoFile
