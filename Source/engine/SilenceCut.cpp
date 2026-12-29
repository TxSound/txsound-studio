#include "SilenceCut.h"
#include "ClipGain.h"

namespace txs::SilenceCut
{
std::vector<Segment> sounding (const std::vector<float>& env, double a, double b, float gainDb, const Settings& s)
{
    std::vector<Segment> r;
    const double hop = Speech::hopSeconds;
    const int from = juce::jlimit (0, (int) env.size(), (int) std::floor (a / hop + 1.0e-6)), to = juce::jlimit (from, (int) env.size(), (int) std::ceil (b / hop - 1.0e-6));

    for (int i = from; i < to; ++i)
    {
        if (env[(size_t) i] + gainDb < s.threshold) continue;
        const double t = i * hop;
        if (r.empty() || t - r.back().end >= s.minimum - 1.0e-9) r.push_back ({ t, t + hop });
        else                                                     r.back().end = t + hop;
    }
    if (r.empty()) return r;

    // Un silencio corto al principio o al final tampoco se quita
    if (r.front().start - a < s.minimum) r.front().start = a;
    if (b - r.back().end < s.minimum)    r.back().end = b;

    std::vector<Segment> out;
    for (auto x : r)
    {
        x = { juce::jmax (a, x.start - s.before), juce::jmin (b, x.end + s.after) };
        if (! out.empty() && x.start <= out.back().end + 0.001) out.back().end = juce::jmax (out.back().end, x.end);
        else out.push_back (x);
    }
    return out;
}

std::vector<Segment> silences (const std::vector<Segment>& on, double a, double b)
{
    std::vector<Segment> r;
    double t = a;
    for (auto& x : on)
    {
        if (x.start > t + 0.001) r.push_back ({ t, x.start });
        t = juce::jmax (t, x.end);
    }
    if (b > t + 0.001) r.push_back ({ t, b });
    return r;
}

bool canCut (te::AudioClipBase& c)      { return ! c.isLooping() && ! c.getIsReversed(); }

ClipOps::Clips apply (te::AudioClipBase& clip, const std::vector<Segment>& gaps, bool erase)
{
    ClipOps::Clips kept;
    auto* track = dynamic_cast<te::ClipTrack*> (clip.getTrack());
    if (track == nullptr) return kept;

    // Todo en la linea de tiempo antes de empezar a dividir
    std::vector<Segment> at;
    for (auto& g : gaps) at.push_back ({ ClipGain::toEdit (clip, g.start), ClipGain::toEdit (clip, g.end) });

    te::Clip::Ptr rest (&clip);
    juce::Array<te::Clip::Ptr> gone;
    bool split = false;
    auto cut = [&] (double t) -> te::Clip::Ptr          // devuelve la parte izquierda y deja en rest la derecha
    {
        if (rest == nullptr) return {};
        const auto p = rest->getPosition();
        if (t <= p.getStart().inSeconds() + 0.0005) return {};
        te::Clip::Ptr left (rest);
        if (t >= p.getEnd().inSeconds() - 0.0005) { rest = nullptr; return left; }
        rest = track->splitClip (*left, te::TimePosition::fromSeconds (t));
        split = true;
        return left;
    };

    for (auto& g : at)
    {
        if (auto left = cut (g.start)) kept.add (left.get());
        if (auto quiet = cut (g.end)) { if (erase) gone.add (quiet); else kept.add (quiet.get()); }
    }
    if (rest != nullptr) kept.add (rest.get());
    for (auto& c : gone) c->removeFromParent();
    if (split) ClipGain::makeUnique (clip.edit);
    return kept;
}

Settings load (juce::PropertiesFile& f)
{
    Settings s;
    s.threshold = (float) f.getDoubleValue ("txSilenceThreshold", s.threshold);
    s.minimum = f.getDoubleValue ("txSilenceMinimum", s.minimum);
    s.before = f.getDoubleValue ("txSilenceBefore", s.before);
    s.after = f.getDoubleValue ("txSilenceAfter", s.after);
    return s;
}

void save (juce::PropertiesFile& f, const Settings& s)
{
    f.setValue ("txSilenceThreshold", s.threshold);
    f.setValue ("txSilenceMinimum", s.minimum);
    f.setValue ("txSilenceBefore", s.before);
    f.setValue ("txSilenceAfter", s.after);
}
} // namespace txs::SilenceCut
