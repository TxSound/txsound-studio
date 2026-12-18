#include "Markers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Markers
{
juce::Array<te::MarkerClip*> getAll (te::Edit& e)
{
    juce::Array<te::MarkerClip*> result;

    if (auto mt = e.getMarkerTrack())
        for (auto c : mt->getClips())
            if (auto m = dynamic_cast<te::MarkerClip*> (c))
                result.add (m);

    std::sort (result.begin(), result.end(), [] (te::MarkerClip* a, te::MarkerClip* b)
               { return a->getPosition().getStart() < b->getPosition().getStart(); });
    return result;
}

te::MarkerClip* add (te::Edit& e, double t, const juce::String& name)
{
    e.ensureMarkerTrack();
    auto& mm = e.getMarkerManager();
    const int id = mm.getNextUniqueID();

    // Duracion minima: un marcador es un punto; la de Tracktion por defecto seria un compas
    auto clip = mm.createMarker (id, te::TimePosition::fromSeconds (juce::jmax (0.0, t)),
                                 te::TimeDuration::fromSeconds (0.01), te::Clip::syncAbsolute, nullptr);
    if (clip == nullptr)
        return nullptr;

    clip->setName (name.isNotEmpty() ? name : T ("Marcador ") + juce::String (id));
    return dynamic_cast<te::MarkerClip*> (clip.get());
}

void move (te::MarkerClip& m, double t)
{
    m.setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, t)), false, true);
}

void rename (te::MarkerClip& m, const juce::String& name)
{
    if (name.trim().isNotEmpty())
        m.setName (name.trim());
}

void remove (te::MarkerClip& m)
{
    m.removeFromParent();
}

double timeOf (te::MarkerClip& m)
{
    return m.getPosition().getStart().inSeconds();
}

te::MarkerClip* next (te::Edit& e, double t)
{
    for (auto m : getAll (e))
        if (timeOf (*m) > t + 0.001)
            return m;
    return nullptr;
}

te::MarkerClip* previous (te::Edit& e, double t)
{
    te::MarkerClip* found = nullptr;
    for (auto m : getAll (e))
        if (timeOf (*m) < t - 0.001)
            found = m;
    return found;
}
} // namespace txs::Markers
