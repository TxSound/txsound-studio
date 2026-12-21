#include "ClipOps.h"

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
