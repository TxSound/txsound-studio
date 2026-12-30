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

/** El archivo del clip antes de sumarlo a mono: el estereo, si esta en mono por su pista; si no, el que suena. */
juce::File ownFile (const te::Clip&);

/** Lo que tenia cada archivo antes de cambiarlo por otro: su ruta y la del estereo. */
using Swaps = std::map<juce::String, std::pair<juce::var, juce::var>>;

/** Pone otro archivo igual de largo en lugar de ese, en el clip y en la toma que lo use. Si esta sumado a mono, escribe
    tambien la suma del nuevo. Sin UndoManager es solo para escuchar: 'before' guarda lo que habia y 'made' lo que escribe. */
juce::Result replaceFile (te::Clip&, const juce::File& from, const juce::File& to, juce::UndoManager*, Swaps* before = nullptr, juce::Array<juce::File>* made = nullptr);

/** Deshace los cambios de escucha en toda la sesion (tambien en los clips que hayan salido de dividir uno). */
void swapBack (te::Edit&, const Swaps&);

/** Copia completa de un archivo con cambios, en esa carpeta. 'change' recibe cada bloque ya leido. Cualquier hilo. */
juce::Result rewrite (te::Engine&, const juce::File& source, const juce::File& folder, const juce::String& ending, juce::File& result,
                      const std::function<bool (juce::AudioBuffer<float>&, juce::int64 at, int num)>& change, juce::int64 extra = 0);      // extra: muestras de mas al final

/** Carpeta Audio de la sesion. */
juce::File audioFolderOf (const te::Edit&);

/** Deja hecho el archivo mono de ese estereo, para que cambiarlo despues en un clip sea inmediato. Cualquier hilo. */
juce::Result prepareMono (te::Engine&, const juce::File& folder, const juce::File& stereo, Mono);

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
