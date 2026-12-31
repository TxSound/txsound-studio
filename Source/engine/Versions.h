#pragma once

#include "ScriptPlan.h"
#include "VersionName.h"
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Las versiones de una promo (0.72): su pista de cierres («LOC VERSIONES»), que cierre es de cual y el nombre de cada una.
    En esa pista, bajo la primera pieza de cada duracion, van los cierres de las demas; el de la primera ya esta en su locucion.
*/
namespace txs::Versions
{
/** «LOC VERSIONES», «Cierres», «Versiones»... */
bool isTrackName (const juce::String&);
te::AudioTrack* track (te::Edit&);

struct Piece { te::EditItemID marker; double start = 0.0, end = 0.0; int seconds = 0, version = 1; juce::String name; };       // name: solo el de la version
/** Las piezas con su marcador: de mayor a menor duracion y, en cada una, por su version. */
std::vector<Piece> pieces (te::Edit&);

/** Los marcadores de ciclo puestos a mano que empiezan por su duracion («30 Estreno», «30") y la miden: sirven como piezas para entregar. */
std::vector<Piece> piecesByName (te::Edit&);

/** Un cierre: uno o varios clips pegados. */
struct Closing { std::vector<te::EditItemID> clips; double start = 0.0, end = 0.0; };

/** Los de la primera pieza de esa duracion: hasta donde empieza la primera de otra, aunque pasen del final de la suya. */
std::vector<Closing> closings (te::Edit&, int seconds);

/** Los clips de una pista que empiezan en ese tramo, juntando los que van pegados. */
std::vector<Closing> groups (te::AudioTrack&, double from, double to);

//==============================================================================
/** Sus palabras, sin tildes, signos ni mayusculas. */
juce::StringArray wordsOf (const juce::String&);
/** Iguales, o una larga con una sola letra distinta: el transcriptor se come alguna tilde. */
bool sameWord (const juce::String&, const juce::String&);

/** De 0 a 1: cuanto se parece lo que se ha oido a la frase «which», contando sobre todo lo que la distingue de las demas. */
double likeness (const juce::String& heard, const juce::StringArray& phrases, int which);

struct Match
{
    std::vector<int> closing;           // de cada version (la primera es la 0), que cierre; -1: no tiene
    bool byOrder = false;               // sin transcripcion que lo diga
    juce::StringArray notes;
};

/** heard: lo que dice cada cierre, en su orden (vacio: no se ha escuchado). phrases: la frase de cada version, desde la primera. */
Match match (const juce::StringArray& heard, const juce::StringArray& phrases, int numVersions);
} // namespace txs::Versions
