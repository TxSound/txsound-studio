#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Llave (sidechain) de los plugins de una pista: otra pista de la sesion les manda su senal, despues de su fader,
    sin sonar por ahi. Vale para los plugins con un segundo bus de entrada (Ducker, compresores, puertas...) y para
    los instrumentos que escuchan audio (Trigger MIDI). La pista que hace de llave puede estar en mute.
*/
namespace txs::Sidechain
{
bool canReceive (te::Plugin&);

/** Pista que hace de llave (nullptr si no hay). */
te::AudioTrack* source (te::Plugin&);

/** true si esa pista ya recibe la senal del plugin: formaria un bucle. */
bool createsLoop (te::Plugin&, te::AudioTrack& key);

/** Elige la llave (nullptr = ninguna). Devuelve false, sin cambiar nada, si formaria un bucle. */
bool setSource (te::Plugin&, te::AudioTrack* key);

/** Plugins de la sesion que usan esa pista como llave. */
juce::Array<te::Plugin*> listeners (te::AudioTrack& key);
} // namespace txs::Sidechain

namespace txs::Sidechain
{
/** Bus de llave para el plugin (Routing::addKeyBus): cada pista de sources le manda un envio a 0 dB (pre o post fader)
    y el bus pasa a ser la llave. Se saltan la pista del plugin, las que formarian bucle y las que ya no admiten mas envios
    (quedan en skipped). nullptr si no se ha podido crear (sin buses libres o el plugin no admite llave). */
te::AudioTrack* newKeyBus (te::Plugin&, const juce::String& name, const juce::Array<te::AudioTrack*>& sources, bool preFader,
                           juce::StringArray* skipped = nullptr);

/** Pistas que pueden mandar al bus de llave de ese plugin sin formar bucle. */
juce::Array<te::AudioTrack*> keyBusCandidates (te::Plugin&);
} // namespace txs::Sidechain
