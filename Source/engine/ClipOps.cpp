#include "ClipOps.h"
#include "ClipGain.h"

namespace txs::ClipOps
{

static const juce::Identifier txColour ("txColour");

Clips movable (te::SelectionManager& sm)
{
    Clips r;

    for (auto c : sm.getItemsOfType<te::Clip>())
        if (dynamic_cast<te::AudioTrack*> (c->getTrack()) != nullptr)
            r.addIfNotAlreadyThere (c);

    return r;
}

double startOf (const Clips& clips)
{
    double t = std::numeric_limits<double>::max();
    for (auto c : clips) t = juce::jmin (t, c->getPosition().getStart().inSeconds());
    return clips.isEmpty() ? 0.0 : t;
}

double endOf (const Clips& clips)
{
    double t = 0.0;
    for (auto c : clips) t = juce::jmax (t, c->getPosition().getEnd().inSeconds());
    return t;
}

bool moveTo (const Clips& clips, double t)
{
    const double delta = juce::jmax (0.0, t) - startOf (clips);

    if (clips.isEmpty() || std::abs (delta) < 1.0e-9)
        return false;

    std::vector<std::pair<te::Clip::Ptr, double>> starts;
    for (auto c : clips) starts.push_back ({ c, c->getPosition().getStart().inSeconds() });

    for (auto& [c, s] : starts)
        c->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, s + delta)), false, true);

    return true;
}

double sessionEnd (te::Edit& e, const Clips& except)
{
    double t = 0.0;

    for (auto track : te::getAudioTracks (e))
        for (auto c : track->getClips())
            if (! except.contains (c))
                t = juce::jmax (t, c->getPosition().getEnd().inSeconds());

    return t;
}

bool nudge (const Clips& clips, Grid::Unit u, int n)
{
    if (clips.isEmpty())
        return false;

    return moveTo (clips, Grid::step (clips.getFirst()->edit, startOf (clips), u, n));
}

void nudgeCursor (te::Edit& e, Grid::Unit u, int n)
{
    auto& tr = e.getTransport();
    tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, Grid::step (e, tr.getPosition().inSeconds(), u, n))));
}

Clips within (const juce::Array<te::AudioTrack*>& tracks, double a, double b)
{
    Clips r;

    for (auto t : tracks)
        for (auto c : t->getClips())
            if (c->getPosition().getStart().inSeconds() < b - 1.0e-6 && c->getPosition().getEnd().inSeconds() > a + 1.0e-6)
                r.add (c);

    return r;
}

Clips isolate (te::Edit& e, const juce::Array<te::AudioTrack*>& tracks, double a, double b)
{
    Clips r;
    bool split = false;

    for (auto c : within (tracks, a, b))
    {
        auto track = dynamic_cast<te::ClipTrack*> (c->getTrack());

        if (track == nullptr)
            continue;

        if (c->getPosition().getStart().inSeconds() < a - 1.0e-6)
        {
            c = track->splitClip (*c, te::TimePosition::fromSeconds (a));      // la parte derecha
            split = true;
        }

        if (c != nullptr && c->getPosition().getEnd().inSeconds() > b + 1.0e-6)
        {
            track->splitClip (*c, te::TimePosition::fromSeconds (b));
            split = true;
        }

        if (c != nullptr)
            r.add (c);
    }

    if (split)
        ClipGain::makeUnique (e);

    return r;
}

std::optional<double> nextEdge (const juce::Array<te::AudioTrack*>& tracks, double from, bool forward)
{
    std::optional<double> best;

    for (auto t : tracks)
        for (auto c : t->getClips())
            for (double e : { c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds() })
                if (forward ? e > from + 0.0005 && (! best || e < *best) : e < from - 0.0005 && (! best || e > *best))
                    best = e;

    return best;
}

juce::Colour colour (const te::Clip& c)
{
    const auto s = c.state[txColour].toString();
    return s.isEmpty() ? juce::Colour() : juce::Colour::fromString (s);
}

void setColour (te::Clip& c, juce::Colour col)
{
    auto* um = &c.edit.getUndoManager();

    if (col.isTransparent()) c.state.removeProperty (txColour, um);
    else                     c.state.setProperty (txColour, col.toString(), um);
}

} // namespace txs::ClipOps
