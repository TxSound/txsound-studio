#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Timecode.h"

namespace te = tracktion;

/**
    Timecode de la sesion: frecuencia (fps) e inicio, guardados en la propia sesion.

    El instante 0 de la linea de tiempo es el TC de inicio (00:00:00:00 por defecto). Todo lo que se
    coloca "en un TC" se convierte a segundos de la linea de tiempo restando ese inicio, en cuadros
    enteros, asi que un clip colocado en un TC empieza exactamente en ese cuadro.
*/
namespace txs::SessionTc
{
enum class Display { timecode, bars, minSec };

const tc::Rate& rate (const te::Edit&);
std::int64_t startFrame (const te::Edit&);
double startSeconds (const te::Edit&);            // segundos reales desde 00:00:00:00 hasta el inicio
juce::String startText (const te::Edit&);

/** Para una sesion nueva (sin clips). */
void setup (te::Edit&, const tc::Rate&, std::int64_t startFrame);

/** TC de un instante de la linea de tiempo. */
juce::String format (const te::Edit&, double timelineSeconds);

/** Cuadro (absoluto, desde 00:00:00:00) de un instante de la linea de tiempo. */
std::int64_t frameAt (const te::Edit&, double timelineSeconds);

/** Instante de la linea de tiempo de un cuadro absoluto (puede ser negativo: antes del inicio). */
double timelineOf (const te::Edit&, std::int64_t absoluteFrame);

/** Lo que escribe el usuario -> instante de la linea de tiempo. Falla si no es un TC valido para la
    frecuencia de la sesion o si cae antes del inicio de la sesion; el error se explica en "error".
    Sin escribir la hora, es la de la sesion: si empieza en 10:00:00:00, "1:30" es 10:01:30:00. */
std::optional<double> parse (const te::Edit&, const juce::String& text, juce::String& error);

/** Lo mismo con el contador en minutos y segundos: "90", "1:30" o "1:30,5", desde el principio de la sesion. */
std::optional<double> parseMinSec (const juce::String& text, juce::String& error);

/** Lo mismo con el contador en compases: "17", "17.3" (compas y tiempo) o "17.3.480" (y fraccion, de 0 a 959). */
std::optional<double> parseBars (const te::Edit&, const juce::String& text, juce::String& error);

/** Un instante como lo ensena el contador (TC, compases o min:seg), y lo que se escribe, en ese mismo formato. */
juce::String formatAs (const te::Edit&, double timelineSeconds, Display);
std::optional<double> parseAs (const te::Edit&, const juce::String& text, juce::String& error, Display);

/**
    Cambia fps e inicio. Con keepClipsAtTimecode los clips, el cursor y el ciclo se desplazan para
    seguir en el mismo TC (como «Mantener el timecode» en Pro Tools); falla, sin tocar nada, si
    alguno quedaria antes del nuevo inicio.
*/
juce::Result change (te::Edit&, const tc::Rate&, std::int64_t newStartFrame, bool keepClipsAtTimecode);

Display display (const te::Edit&);
void setDisplay (te::Edit&, Display);

/** El numero del primer compas (0.73): lo normal es 1. Solo cambia como se cuentan, en la regla, el contador y lo que se escribe. */
int firstBar (const te::Edit&);
void setFirstBar (te::Edit&, int);

/** TC de origen de un WAV/BWF (bext TimeReference), en segundos desde medianoche. */
std::optional<double> fileOriginSeconds (const juce::File&);
} // namespace txs::SessionTc

namespace txs::SessionTc
{
/**
    Ancla los clips de audio al tiempo absoluto (como Pro Tools y Nuendo con pistas de audio): si cambia
    el tempo, una locucion colocada en un TC no se mueve. Tracktion los ancla a compases por defecto.
    Al crearse corrige los clips que ya hay (sesiones anteriores) y, mientras vive, los nuevos
    (importar, grabar, dividir, pegar). No crea pasos de deshacer.
*/
class AbsoluteClips : private juce::ValueTree::Listener
{
public:
    explicit AbsoluteClips (te::Edit&);
    ~AbsoluteClips() override;

    static void apply (juce::ValueTree);   // ese arbol y todo lo que contiene

private:
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override  { apply (child); }
    juce::ValueTree state;
};
} // namespace txs::SessionTc
