#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
    «Comprueba todo» (prototipo): lo que conviene mirar antes de entregar. Solo lee: ni cambia ni marca nada en la sesion.
    Cada aviso lleva su sitio y, en una linea, por que importa.
*/
namespace txs::SessionCheck
{
enum class Grade { good, look, wrong };

struct Notice
{
    Grade grade = Grade::look;
    juce::String text, why;
    double start = -1.0, end = -1.0;        // -1: no es de un instante
    te::EditItemID track, clip;
};

struct Report
{
    std::vector<Notice> notices;            // lo grave, delante; lo que esta bien, al final
    bool cancelled = false;
    juce::String error;
    int count (Grade) const;
};

/** Lo que se ve sin escuchar: solo y mute, duraciones, versiones sin locucion y fundidos. Rapido. */
std::vector<Notice> look (te::Edit&);

/** Todo. Escucha la mezcla mas deprisa que el tiempo real, con su barra de progreso. */
Report run (te::Edit&);

//==============================================================================
// Piezas sueltas, para probarlas
struct Span { double start = 0.0, end = 0.0; };

/** Tramos en silencio (por debajo de -60 dBFS) de al menos «least» segundos, con sonido antes y despues. level: pico cada 10 ms. */
std::vector<Span> gaps (const std::vector<float>& level, double least);

/** Donde la musica tapa la voz: medio segundo o mas en que, en la banda de las palabras, queda a menos de 6 dB de ella. Energias cada 50 ms. */
std::vector<Span> masked (const std::vector<float>& voice, const std::vector<float>& music);

/** Tramos seguidos de muestras clavadas en el tope: cuantos y donde esta el primero (segundos del archivo, -1: ninguno). */
struct Clipped { int runs = 0; double first = -1.0; };
Clipped clipped (juce::AudioFormatReader&, double start, double end, const std::function<bool()>& stop = {});
} // namespace txs::SessionCheck
