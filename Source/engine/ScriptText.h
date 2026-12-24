#pragma once

#include <juce_core/juce_core.h>
#include <optional>
#include <vector>

/**
    El guion (0.55): saca el texto de un PDF, un Word (.docx) o un archivo de texto, y lo empareja con lo que se ha transcrito.
    Sin librerias de fuera. Un PDF escaneado no lleva texto: se dice, y se puede pegar a mano.
*/
namespace txs::ScriptText
{
/** Cada linea o parrafo, en el orden en que se escribio (en una tabla, celda a celda). */
juce::Result read (const juce::File&, juce::StringArray& lines);
juce::Result readPdf (const void* data, size_t size, juce::StringArray& lines);

inline const char* const wildcard = "*.pdf;*.docx;*.txt";

struct Word { juce::String text; double start = 0.0, end = 0.0; };
struct Phrase { juce::String text; double start = 0.0, end = 0.0; bool fromScript = false; };

/** Junta las palabras en frases: corta en los puntos, en las pausas y si se hacen largas. */
std::vector<Phrase> phrases (const std::vector<Word>&, double pause = 0.45, int maxLetters = 90);

/** El texto lo pone el guion y los tiempos, la transcripcion. Lo que no se parece a nada del guion se queda como se oyo. */
std::vector<Phrase> align (const std::vector<Word>&, const juce::StringArray& script);

/** Las lineas del guion que se dicen, para colocarlas sin audio: con su TC si la linea empieza por uno (segundos; si no, nada). */
struct Line { juce::String text; juce::String timecode; };
std::vector<Line> spoken (const juce::StringArray& script);

juce::String simple (const juce::String&);          // sin tildes, signos ni mayusculas: para comparar
} // namespace txs::ScriptText
