#include "Markers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Markers
{
static const juce::Identifier cycleID ("txCycle"), noteID ("txNote"), colourID ("txColour");
static constexpr double minCycle = 0.001;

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

static te::MarkerClip* create (te::Edit& e, double t, double length)
{
    e.ensureMarkerTrack();
    auto& mm = e.getMarkerManager();
    const int id = mm.getNextUniqueID();


    auto clip = mm.createMarker (id, te::TimePosition::fromSeconds (juce::jmax (0.0, t)),
                                 te::TimeDuration::fromSeconds (length), te::Clip::syncAbsolute, nullptr);
    return dynamic_cast<te::MarkerClip*> (clip.get());
}

static juce::String freeName (te::Edit& e, const juce::String& prefix)
{
    juce::StringArray used;
    for (auto m : getAll (e)) used.add (m->getName());

    for (int i = 1;; ++i)
        if (const auto s = prefix + juce::String (i); ! used.contains (s))
            return s;
}

te::MarkerClip* add (te::Edit& e, double t, const juce::String& name)
{
    // Duracion minima: un marcador es un punto; la de Tracktion por defecto seria un compas
    const auto n = name.isNotEmpty() ? name : freeName (e, "Marcador ");
    auto m = create (e, t, 0.01);
    if (m != nullptr) m->setName (n);
    return m;
}

te::MarkerClip* addCycle (te::Edit& e, double start, double end, const juce::String& name)
{
    start = juce::jmax (0.0, start);
    const auto n = name.isNotEmpty() ? name : freeName (e, "Ciclo ");
    auto m = create (e, start, juce::jmax (minCycle, end - start));

    if (m != nullptr)
    {
        m->setName (n);
        m->state.setProperty (cycleID, true, &e.getUndoManager());
    }

    return m;
}

juce::Colour colour (const te::MarkerClip& m)
{
    return juce::Colour::fromString (m.state.getProperty (colourID, "0").toString());
}

void setColour (te::MarkerClip& m, juce::Colour c)
{
    if (c.isTransparent())  m.state.removeProperty (colourID, &m.edit.getUndoManager());
    else                    m.state.setProperty (colourID, c.withAlpha (1.0f).toString(), &m.edit.getUndoManager());
}

juce::Array<te::MarkerClip*> getCycles (te::Edit& e)
{
    juce::Array<te::MarkerClip*> r;
    for (auto m : getAll (e)) if (isCycle (*m)) r.add (m);
    return r;
}

bool isCycle (const te::MarkerClip& m)      { return m.state[cycleID]; }

double endOf (te::MarkerClip& m)
{
    return isCycle (m) ? m.getPosition().getEnd().inSeconds() : timeOf (m);
}

void setRange (te::MarkerClip& m, double start, double end)
{
    start = juce::jmax (0.0, start);
    m.setPosition ({ { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (juce::jmax (start + minCycle, end)) }, {} });
}

juce::String note (const te::MarkerClip& m)     { return m.state[noteID].toString(); }

void setNote (te::MarkerClip& m, const juce::String& text)
{
    const auto t = text.trim();

    if (t == note (m))      return;
    if (t.isEmpty())        m.state.removeProperty (noteID, &m.edit.getUndoManager());
    else                    m.state.setProperty (noteID, t, &m.edit.getUndoManager());
}

void goTo (te::MarkerClip& m)
{
    auto& tr = m.edit.getTransport();
    tr.setPosition (m.getPosition().getStart());

    if (isCycle (m))
        tr.setLoopRange (m.getPosition().time);
}

void move (te::MarkerClip& m, double t)
{
    m.setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, t)), false, true);
}

void rename (te::MarkerClip& m, const juce::String& name)
{
    if (name.trim().isNotEmpty() && name.trim() != m.getName())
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
