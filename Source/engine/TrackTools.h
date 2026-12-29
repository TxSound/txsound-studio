#pragma once

#include "TrackHelpers.h"

/**
    Mover y copiar plugins entre ranuras y pistas, duplicar pistas enteras y cambiarlas de mono a estereo (0.63).
    Ninguna abre el paso de deshacer: lo hace quien llama.
*/
namespace txs::TrackTools
{
/** Lleva un insert a esa ranura de esa cadena, o pone una copia, con sus ajustes, su automatizacion y su llave. En la misma cadena,
    si la ranura esta ocupada, se cambian el sitio; en otra, empuja a los de abajo. problem: por que no se ha podido, o lo que
    hay que saber (la llave que habria formado un bucle se quita). */
struct Moved { te::Plugin::Ptr plugin; juce::String problem; };
Moved moveInsert (te::Plugin&, te::PluginList& to, int slot, bool isMaster, bool copy);

/** Copia una pista justo detras de ella: plugins, automatizacion, envios, salida, color y, si se pide, clips. Sin entrada, sin armar y
    sin solo. nullptr si no se puede (una carpeta, o una FX sin buses libres). */
te::AudioTrack* duplicate (te::AudioTrack&, bool withClips);
bool canDuplicate (const te::AudioTrack&);

/** De mono a estereo o al reves: los clips estereo se suman a mono sin perder su estereo, que vuelve al convertirla otra vez. */
bool canConvert (const te::AudioTrack&);
juce::Result convert (te::AudioTrack&, bool stereo);

/** Los plugins de la pista que no admiten ese formato. */
juce::StringArray notFor (te::AudioTrack&, bool stereo);
} // namespace txs::TrackTools
