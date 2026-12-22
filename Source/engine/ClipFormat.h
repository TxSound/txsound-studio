#pragma once

#include "ClipOps.h"

/**
    Clips mono en pistas estereo y clips estereo en pistas mono (0.20.0).
      - Mono en pista estereo: suena igual por L y R (centrado), al mismo nivel. No hace falta otro archivo.
      - Estereo en pista mono: suma (L+R)/2, solo L o solo R, a elegir en cada clip (0.26). Se escribe un archivo mono
        completo en la carpeta Audio; al llevar el clip a una pista estereo recupera el suyo.
      - Dos clips mono de dos pistas, solapados, a una pista estereo: un solo clip con uno en L y el otro en R.
    Los archivos de origen no se tocan. Las agrupa en un solo paso de deshacer quien las llama.
*/
namespace txs::ClipFormat
{
/** Que se oye de un clip estereo en una pista mono. Se guarda en el clip; de vuelta en una estereo no cuenta. */
enum class Mono { sum, left, right };
Mono monoOf (const te::Clip&);

/** El clip es estereo, pero esta en mono por su pista. */
bool isFolded (const te::Clip&);

/** Cambia lo que se oye de esos clips (los que no esten en mono se saltan). Si algo falla, no cambia nada. */
juce::Result setMono (const ClipOps::Clips&, Mono);

/** «L+R», «L» o «R». */
juce::String monoName (Mono);

/** Canales del archivo del clip (0 si falta). */
int channels (const te::Clip&);

/** Al llevarlo a esa pista hay que sumarlo a mono. */
bool needsMono (const te::Clip&, const te::AudioTrack&);

struct Move { te::Clip::Ptr clip; te::AudioTrack* track = nullptr; };

/** Lleva cada clip a su pista, con la conversion que haga falta. Si algo falla, no cambia nada. */
juce::Result move (const std::vector<Move>&);

/** Cambia el archivo del clip por el que corresponde al formato de esa pista (y el de sus tomas). */
juce::Result fitTo (te::Clip&, const te::AudioTrack&);

/** Son clips mono de dos pistas y hay al menos uno de cada solapados: en una pista estereo van uno a L y otro a R. */
bool canJoin (const ClipOps::Clips&);

/** Va a R: el de la pista de abajo, salvo que los nombres digan lo contrario (acaban en .L y .R, _L y _R...). */
bool goesRight (const te::Clip&, const ClipOps::Clips&);

/** Los une en clips estereo de esa pista y quita los originales. Se conservan ganancia, polaridad, linea de ganancia
    y fundidos: si son iguales en los dos, editables; si no, van ya aplicados en el archivo nuevo. */
juce::Result join (const ClipOps::Clips&, te::AudioTrack& stereoTrack, ClipOps::Clips& made);

/** Lo mismo con dos archivos mono que empiezan a la vez (importar). El que acaba en .R va a R; si no, el segundo. */
juce::Result joinFiles (const juce::File&, const juce::File&, te::AudioTrack& stereoTrack, double time);
} // namespace txs::ClipFormat
