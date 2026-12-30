#pragma once

#include "AafSort.h"
#include "ClipOps.h"

/**
    Parejas L y R (0.69): dos clips mono del AAF que son los dos lados de lo mismo, aunque vengan en archivos distintos.

    Se unen si empiezan y duran lo mismo y son la misma senal en estereo: se mira como se llaman, en que pistas estan, su panorama y,
    siempre, cuanto se parece lo que suena. Si los dos son iguales, queda uno mono. Si son dos cosas distintas, no se tocan.
*/
namespace txs::PairUp
{
/** De un archivo o un clip: que lado dice su nombre (0, izquierdo; 1, derecho; -1, ninguno) y el nombre sin eso. */
int sideOf (const juce::String& name, juce::String& rest);

struct Likeness
{
    double envelope = 0.0;      // -1 a 1: suben y bajan a la vez
    double wave = 0.0;          // -1 a 1: la misma onda, en su sitio
    bool identical = false;     // la misma, salvo el nivel
};
Likeness compare (const std::vector<float>& left, const std::vector<float>& right, double sampleRate);

struct Joined { juce::String left, right; bool mono = false; };      // nombres de los clips

/** Despues de prepare y de escuchar. Quita de lanes el lado derecho; el izquierdo pasa a ser el estereo. Cualquier hilo. */
std::vector<Joined> join (te::Engine&, const Aaf::Document&, Aaf::Prepared&, AafSort::Kinds&, const std::function<bool (double)>& progress);

/** A mano, en la sesion. Dos clips mono, en uno estereo; o uno estereo, en dos mono (el derecho, a otra pista del mismo tipo).
    El paso de deshacer lo abre quien llama. */
juce::Result joinClips (te::Edit&, const ClipOps::Clips&, ClipOps::Clips& made);
juce::Result separate (te::Edit&, te::Clip&, ClipOps::Clips& made);
} // namespace txs::PairUp
