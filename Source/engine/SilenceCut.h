#pragma once

#include "SpeechSegments.h"
#include "ClipOps.h"

/**
    Detectar silencio (0.64), como Strip Silence o Detectar silencios de Nuendo: por nivel, con un minimo de duracion y un margen
    antes y despues de cada sonido. Separa los clips por ahi o quita los silencios. El audio del disco no se toca.
*/
namespace txs::SilenceCut
{
using Segment = Speech::Segment;

struct Settings
{
    float threshold = -45.0f;       // dB (RMS de 5 ms), con la ganancia del clip
    double minimum = 0.3;           // un silencio mas corto se deja
    double before = 0.05, after = 0.15;
};

/** Lo que se queda, entre a y b (segundos del archivo). Sin nada por encima del umbral, vacio. */
std::vector<Segment> sounding (const std::vector<float>& envelope, double a, double b, float gainDb, const Settings&);

/** Los huecos entre esos tramos, de a a b. */
std::vector<Segment> silences (const std::vector<Segment>& sounding, double a, double b);

/** Se puede analizar: ni en bucle ni al reves. */
bool canCut (te::AudioClipBase&);

/** Divide el clip en los bordes de esos silencios (segundos del archivo) y, si se pide, los quita. Devuelve lo que queda.
    El paso de deshacer lo abre quien llama. */
ClipOps::Clips apply (te::AudioClipBase&, const std::vector<Segment>& silences, bool erase);

Settings load (juce::PropertiesFile&);
void save (juce::PropertiesFile&, const Settings&);
} // namespace txs::SilenceCut
