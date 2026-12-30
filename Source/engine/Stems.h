#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    La carpeta «Stems» de las plantillas (0.70). Dentro, un bus por familia. Los que van al master suman lo mismo que el master. Los
    que no («Sin salida») se exportan solos: la música sin ducking y el M+E.

    El Ducker va en el bus de la música. La música sin ducking recibe lo mismo por un envío puesto delante de todos los inserts de ese
    bus. El M+E lleva música, efectos y ambientes, sin voces, y un mando para elegir si la voz lo baja.
*/
namespace txs::Stems
{
bool isFolder (const te::AudioTrack&);
void setFolder (te::AudioTrack&, bool);

/** Los buses de la carpeta. all: tambien los que no van al master. */
juce::Array<te::AudioTrack*> inside (te::AudioTrack& folder, bool all = true);

/** El envio sale antes que los inserts de su pista: lo que llega es lo que entra, sin tratar. */
void setBeforeInserts (te::AuxSendPlugin&);
bool isBeforeInserts (const te::Plugin&);

enum class Dip { none, music, everything };     // M+E: sin ducking; solo la musica; tambien los efectos y los ambientes

/** Marca el M+E y el bus de donde le llega la musica. */
void setMe (te::AudioTrack& me, te::AudioTrack& music);
bool isMe (const te::AudioTrack&);
Dip dipOf (te::AudioTrack& me);
/** Devuelve un aviso si no se puede (no hay Ducker en la musica). No abre paso de deshacer. */
juce::Result setDip (te::AudioTrack& me, Dip);
juce::String nameOf (Dip);
} // namespace txs::Stems
