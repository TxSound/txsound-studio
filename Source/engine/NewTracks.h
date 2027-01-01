#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/** Crear varias pistas de una vez, de cualquier tipo, en un solo paso de deshacer (lo abre quien llama). */
namespace txs::NewTracks
{
enum class Type { mono, stereo, instrument, fx, group, folder };
constexpr int numTypes = 6;

juce::String typeName (Type);

struct Request
{
    Type type = Type::mono;
    int count = 0;
    juce::String name;          // con varias, se numeran: «Voz 1», «Voz 2»...; vacio: el de siempre
};

juce::Array<te::AudioTrack*> create (te::Edit&, const std::vector<Request>&);

/** Las pone, en su orden, justo debajo de la pista elegida y dentro de su carpeta, si esta en una. Sin elegida se quedan al final. */
void placeBelow (const juce::Array<te::AudioTrack*>&, te::AudioTrack* chosen);
} // namespace txs::NewTracks
