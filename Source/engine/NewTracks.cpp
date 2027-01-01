#include "NewTracks.h"
#include "Folders.h"
#include "Routing.h"
#include "TrackHelpers.h"

namespace txs::NewTracks
{

juce::String typeName (Type t)
{
    switch (t)
    {
        case Type::mono:        return "Audio mono";
        case Type::stereo:      return juce::String::fromUTF8 ("Audio estéreo");
        case Type::instrument:  return "Instrumento";
        case Type::fx:          return "Efectos (FX)";
        case Type::group:       return "Grupo";
        case Type::folder:      return "Carpeta";
    }

    return {};
}

juce::Array<te::AudioTrack*> create (te::Edit& e, const std::vector<Request>& list)
{
    juce::Array<te::AudioTrack*> made;

    for (auto& r : list)
        for (int i = 0; i < r.count; ++i)
        {
            const auto base = r.name.trim();
            const auto name = base.isEmpty() || r.count == 1 ? base : base + " " + juce::String (i + 1);
            te::AudioTrack* t = nullptr;

            switch (r.type)
            {
                case Type::mono:        t = TrackHelpers::addAudioTrack (e, false, name); break;
                case Type::stereo:      t = TrackHelpers::addAudioTrack (e, true, name); break;
                case Type::instrument:  t = TrackHelpers::addInstrumentTrack (e, name); break;
                case Type::fx:          t = Routing::addFxTrack (e, name); break;
                case Type::group:       t = Routing::addGroupTrack (e, name); break;
                case Type::folder:      t = Folders::add (e, name); break;
            }

            if (t != nullptr)           // las FX tienen un maximo
                made.add (t);
        }

    return made;
}

void placeBelow (const juce::Array<te::AudioTrack*>& made, te::AudioTrack* chosen)
{
    if (chosen == nullptr) return;
    auto* parent = Folders::parentOf (*chosen);

    // Debajo de una carpeta es debajo de todo lo que lleva dentro
    auto* after = chosen;
    if (Folders::isFolder (*chosen)) if (const auto in = Folders::contents (*chosen); ! in.isEmpty()) after = in.getLast();

    for (auto* t : made)
        if (t != nullptr && t != chosen && Folders::move (*t, after, parent)) after = t;
}
} // namespace txs::NewTracks
