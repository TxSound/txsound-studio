#pragma once

#include "Clipboard.h"
#include "Markers.h"

/**
    Una pieza completa (0.62): el tramo de un marcador de ciclo con todas sus pistas, su automatizacion, sus textos y su video.
    Al copiarla mas adelante lleva su propio marcador de ciclo.
*/
namespace txs::PieceCopy
{
/** La copia en ese instante. Lo que hubiera debajo se quita. El portapapeles se queda como estaba y el paso de deshacer lo abre
    quien llama. cycle: false si el marcador ya esta puesto. */
juce::Result copyTo (te::Edit&, double start, double end, double to, const juce::String& name, bool cycle = true, const te::AudioTrack* except = nullptr);

/** Hay algo (audio, video o textos) en ese tramo. except: una pista que no cuenta. */
bool isUsed (te::Edit&, double start, double end, const te::AudioTrack* except = nullptr);
} // namespace txs::PieceCopy

namespace txs::PieceCopy
{
/** «30 EST SAB 9 ENE 0000» (0.72). Sin nombre: «30» la primera y «30 V2» las demas. */
juce::String nameOf (int seconds, int version, const juce::String& name);

/** Marcador de ciclo de una pieza, con ese nombre y su duracion exacta. */
te::MarkerClip* addPiece (te::Edit&, double start, int seconds, int version, const juce::String& note = {}, const juce::String& name = {});

/** Pone nombre a las piezas que aun no lo tienen: las que el usuario ha cambiado no se tocan. Cuantas ha cambiado. */
int nameVersions (te::Edit&, const std::map<int, juce::String>& names);

/** Lo que se sabe para emparejar los cierres (0.72): lo que dice cada clip, y la frase del guion de cada version, desde la primera. */
struct Heard { std::map<juce::uint64, juce::String> said; juce::StringArray phrases; };

/** Los clips que hay que escuchar: los cierres y el final de la locucion de cada primera pieza. Vacio si no hay cierres. */
std::vector<te::EditItemID> toHear (te::Edit&);

/** Copia la primera version de cada duracion a los sitios reservados para las demas. Donde ya hay algo, no se toca.
    Si hay pista de cierres («LOC VERSIONES»), en cada copia cambia el de la locucion por el suyo, donde empezaba el de la primera;
    esa pista no se copia. Un solo paso de deshacer. Devuelve lo que ha hecho, para ensenarlo. */
struct Mounted { int copied = 0, swapped = 0; juce::StringArray skipped, problems, notes; bool any = false, byOrder = false; };
Mounted mountVersions (te::Edit&, const Heard& = {});
juce::String mountWithReport (te::Edit&, const Heard& = {});
} // namespace txs::PieceCopy
