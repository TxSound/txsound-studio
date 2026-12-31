#pragma once

#include "Routing.h"

/**
    Carpetas de enrutamiento (S2c), como las Routing Folders de Pro Tools: una pista de grupo que ademas agrupa
    pistas en la lista. Lo que se mete en la carpeta sale por ella; lo que se saca vuelve a la salida de la carpeta de fuera.
    Las pistas de la carpeta van siempre justo debajo de ella. Se pueden anidar y plegar.
*/
namespace txs::Folders
{
te::AudioTrack* add (te::Edit&, const juce::String& name = {});

bool isFolder (const te::AudioTrack&);

/** Convierte un grupo en carpeta: mete dentro, en su orden, las pistas que ya salen por el. */
bool makeFolder (te::AudioTrack& group);

te::AudioTrack* parentOf (const te::AudioTrack&);

/** Al abrir (0.71.1): una sesion creada con una plantilla propia en una version anterior trae las pistas fuera de su carpeta, aunque
    salgan por ella. Las devuelve a su sitio; no cambia ninguna salida. */
int repair (te::Edit&);
int depth (const te::AudioTrack&);
bool isInside (const te::AudioTrack&, const te::AudioTrack& folder);
juce::Array<te::AudioTrack*> contents (te::AudioTrack& folder);        // a cualquier nivel, en orden

bool isCollapsed (const te::AudioTrack&);
void setCollapsed (te::AudioTrack&, bool);

/** Ocultar una pista: deja de verse en Edicion y en Mezcla, con lo que lleve dentro si es una carpeta. Suena igual. Se guarda
    con la sesion, sin deshacer. Al volver a ver una pista se ven tambien las carpetas en las que esta. */
bool isHidden (const te::AudioTrack&);           // en Edicion y en Mezcla
void setHidden (te::AudioTrack&, bool);          // en las dos

/** Solo en una de las dos (0.63). */
enum class View { edit, mix };
bool isHidden (const te::AudioTrack&, View);
void setHidden (te::AudioTrack&, View, bool);
int numHidden (te::Edit&, View = View::edit);              // las que no se ven por esto (las de una carpeta plegada no cuentan)

/** false si esta oculta o si alguna carpeta que la contiene esta plegada u oculta. */
bool isVisible (const te::AudioTrack&, View = View::edit);
juce::Array<te::AudioTrack*> visibleTracks (te::Edit&, View = View::edit);

/** Coloca una pista (con su contenido si es carpeta) detras de «after» (nullptr = la primera) y dentro de
    «parent» (nullptr = fuera de carpetas). Si cambia de carpeta, cambia su salida. false si no se puede
    (dentro de si misma o bucle). */
bool move (te::AudioTrack&, te::AudioTrack* after, te::AudioTrack* parent);

/** Mete la pista al final de la carpeta (nullptr = la saca y la deja justo detras de la carpeta). */
bool moveInto (te::AudioTrack&, te::AudioTrack* folder);

/** Antes de borrar una carpeta: su contenido sube un nivel. */
void prepareForDeletion (te::AudioTrack&);
} // namespace txs::Folders
