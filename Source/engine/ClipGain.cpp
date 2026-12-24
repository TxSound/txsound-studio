#include "ClipGain.h"

namespace txs
{

const char* ClipGainPlugin::xmlTypeName = "txclipgain";
static const juce::Identifier txRanges ("txRanges"), txInverted ("txInverted");

//==============================================================================
namespace ClipGain
{
std::vector<Range> withRange (std::vector<Range> v, Range n)
{
    if (n.end - n.start < 0.001)
        return v;

    n.db = juce::jlimit (minDb, maxDb, n.db);
    std::vector<Range> r;

    for (auto& o : v)
    {
        if (o.start < n.start)  r.push_back ({ o.start, juce::jmin (o.end, n.start), o.db, o.ramp });
        if (o.end > n.end)      r.push_back ({ juce::jmax (o.start, n.end), o.end, o.db, o.ramp });
    }

    if (std::abs (n.db) >= 0.05f)
        r.push_back (n);

    std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    std::vector<Range> joined;

    for (auto& o : r)
    {
        if (o.end - o.start < 0.001)
            continue;

        if (! joined.empty() && o.start - joined.back().end < 0.0005 && std::abs (joined.back().db - o.db) < 0.01f && joined.back().ramp == o.ramp)
            joined.back().end = o.end;
        else
            joined.push_back (o);
    }

    return joined;
}

/** Niveles seguidos, con los huecos a 0 dB. source: de que tramo sale cada uno, o -1. */
static std::vector<Range> toSteps (const std::vector<Range>& ranges, std::vector<int>* source = nullptr)
{
    std::vector<Range> steps;
    double t = -1.0e9;
    auto add = [&] (Range r, int from) { steps.push_back (r); if (source != nullptr) source->push_back (from); };

    for (size_t i = 0; i < ranges.size(); ++i)
    {
        if (ranges[i].start - t > 0.0005)
            add ({ t, ranges[i].start, 0.0f }, -1);

        add (ranges[i], (int) i);
        t = ranges[i].end;
    }

    add ({ t, 1.0e9, 0.0f }, -1);
    return steps;
}

std::vector<Point> toPoints (const std::vector<Range>& ranges)
{
    std::vector<Point> p;

    if (ranges.empty())
        return p;

    const auto steps = toSteps (ranges);

    for (size_t i = 0; i + 1 < steps.size(); ++i)
    {
        const auto& a = steps[i];
        const auto& b = steps[i + 1];
        const double half = juce::jmin (juce::jmax (a.ramp, b.ramp) * 0.5, (a.end - a.start) * 0.5, (b.end - b.start) * 0.5);
        p.push_back ({ b.start - half, a.db });
        p.push_back ({ b.start + half, b.db });
    }

    return p;
}

int rangeOfPoint (const std::vector<Range>& ranges, int point)
{
    std::vector<int> source;
    toSteps (ranges, &source);
    const int step = (point + 1) / 2;       // los puntos van por parejas: el final de un nivel y el principio del siguiente
    return juce::isPositiveAndBelow (point, (int) source.size() * 2 - 2) ? source[(size_t) step] : -1;
}

std::vector<Range> movePoint (const std::vector<Range>& ranges, int point, double time, float db)
{
    auto steps = toSteps (ranges);
    const int boundary = point / 2, step = (point + 1) / 2;

    if (ranges.empty() || ! juce::isPositiveAndBelow (boundary, (int) steps.size() - 1))
        return ranges;

    auto& a = steps[(size_t) boundary];
    auto& b = steps[(size_t) boundary + 1];
    const double was = toPoints (ranges)[(size_t) point].time;
    const double at = juce::jlimit (juce::jmax (0.0, a.start + 0.005), b.end - 0.005, b.start + time - was);
    a.end = b.start = at;

    if (step > 0 && step + 1 < (int) steps.size())      // lo de antes y lo de despues de la linea se queda a 0 dB
        steps[(size_t) step].db = juce::jlimit (minDb, maxDb, db);

    std::vector<Range> r;
    for (size_t i = 1; i + 1 < steps.size(); ++i)
        if (std::abs (steps[i].db) >= 0.05f)
            r.push_back (steps[i]);

    return r;
}

float interpolate (const std::vector<Point>& p, double t)
{
    if (p.empty())
        return 0.0f;

    auto i = std::upper_bound (p.begin(), p.end(), t, [] (double v, const Point& q) { return v < q.time; });

    if (i == p.begin()) return p.front().db;
    if (i == p.end())   return p.back().db;

    const auto& a = *(i - 1);
    const double w = (t - a.time) / juce::jmax (1.0e-9, i->time - a.time);
    return a.db + (i->db - a.db) * (float) w;
}

float at (const std::vector<Range>& v, double t)
{
    for (auto& r : v)
        if (t >= r.start && t < r.end)
            return r.db;

    return 0.0f;
}

double toSource (const te::Clip& c, double t)
{
    const auto p = c.getPosition();
    return (t - p.getStart().inSeconds() + p.getOffset().inSeconds()) * c.getSpeedRatio();
}

double toEdit (const te::Clip& c, double s)
{
    const auto p = c.getPosition();
    return s / c.getSpeedRatio() + p.getStart().inSeconds() - p.getOffset().inSeconds();
}

ClipGainPlugin* find (const te::Clip& c)
{
    if (auto list = const_cast<te::Clip&> (c).getPluginList())
        for (auto p : *list)
            if (auto g = dynamic_cast<ClipGainPlugin*> (p))
                return g;

    return nullptr;
}

std::vector<Range> ranges (const te::Clip& c)
{
    auto p = find (c);
    return p != nullptr ? p->getRanges() : std::vector<Range>();
}

bool hasAny (const te::Clip& c)     { return ! ranges (c).empty(); }

ClipGainPlugin* ensure (te::Clip& c)
{
    if (find (c) == nullptr)
        if (auto list = c.getPluginList())
            list->insertPlugin (c.edit.getPluginCache().createNewPlugin (ClipGainPlugin::create()), 0, nullptr);

    return find (c);
}

bool isInverted (const te::Clip& c)
{
    auto p = find (c);
    return p != nullptr && p->isInverted();
}

void setInverted (te::Clip& c, bool on)
{
    if (auto p = on ? ensure (c) : find (c))
        p->setInverted (on);
}

void setRange (te::Clip& c, double start, double end, float db)
{
    if (auto p = std::abs (db) < 0.05f ? find (c) : ensure (c))
        p->setRanges (withRange (p->getRanges(), { juce::jmax (0.0, start), end, db }));
}

void setRanges (te::Clip& c, const std::vector<Range>& v)
{
    if (auto p = v.empty() ? find (c) : ensure (c))
        p->setRanges (v);
}

void clear (te::Clip& c)
{
    if (auto p = find (c))
        p->setRanges ({});
}

void makeUnique (te::Edit& e)
{
    juce::Array<te::EditItemID> seen;

    for (auto t : te::getAudioTracks (e))
    {
        for (auto c : t->getClips())
        {
            auto p = find (*c);

            if (p == nullptr || seen.addIfNotAlreadyThere (p->itemID))
                continue;

            te::Plugin::Ptr old (p);
            auto fresh = create (p->getRanges(), p->isInverted());
            c->getPluginList()->insertPlugin (e.getPluginCache().createNewPlugin (fresh), 0, nullptr);
            old->removeFromParent();

            if (auto n = find (*c))
                seen.add (n->itemID);
        }
    }
}
} // namespace ClipGain

//==============================================================================
ClipGainPlugin::ClipGainPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    state.addListener (&watcher);
    refresh();
}

ClipGainPlugin::~ClipGainPlugin()
{
    notifyListenersOfDeletion();
    state.removeListener (&watcher);

    if (clipState.isValid())
        clipState.removeListener (&watcher);
}

juce::ValueTree ClipGainPlugin::create()
{
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, xmlTypeName, nullptr);
    return v;
}

std::vector<ClipGainPlugin::Range> ClipGainPlugin::getRanges() const
{
    std::vector<Range> r;

    for (auto& item : juce::StringArray::fromTokens (state[txRanges].toString(), ";", {}))
    {
        auto f = juce::StringArray::fromTokens (item, ":", {});

        if (f.size() >= 3 && f[1].getDoubleValue() > f[0].getDoubleValue())
            r.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue(), f[2].getFloatValue(), f.size() > 3 ? juce::jlimit (0.0, 1.0, f[3].getDoubleValue()) : ClipGain::ramp });
    }

    return r;
}

static juce::String toString (const std::vector<ClipGainPlugin::Range>& v)
{
    juce::StringArray s;

    for (auto& r : v)
        s.add (juce::String (r.start, 6) + ":" + juce::String (r.end, 6) + ":" + juce::String (r.db, 2)
               + (r.ramp == ClipGain::ramp ? juce::String() : ":" + juce::String (r.ramp, 3)));

    return s.joinIntoString (";");
}

void ClipGainPlugin::setRanges (std::vector<Range> v)
{
    state.setProperty (txRanges, toString (v), getUndoManager());
}

void ClipGainPlugin::setInverted (bool on)
{
    if (on) state.setProperty (txInverted, true, getUndoManager());
    else    state.removeProperty (txInverted, getUndoManager());
}

juce::ValueTree ClipGain::create (const std::vector<Range>& v, bool inverted)
{
    auto t = ClipGainPlugin::create();
    t.setProperty (txRanges, toString (v), nullptr);
    if (inverted) t.setProperty (txInverted, true, nullptr);
    return t;
}

void ClipGainPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    state.setProperty (txRanges, v[txRanges], getUndoManager());
    setInverted ((bool) v[txInverted]);
}

void ClipGainPlugin::changed (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state && (id == txRanges || id == txInverted))
        refresh();
    else if (v == clipState && (id == te::IDs::start || id == te::IDs::offset || id == te::IDs::speed))
        refreshOrigin();
}


void ClipGainPlugin::refresh()
{
    auto p = ClipGain::toPoints (getRanges());
    inverted = (bool) state[txInverted];

    {
        const juce::SpinLock::ScopedLockType sl (lock);
        points.swap (p);
    }

    refreshOrigin();
}       // la lista anterior se libera aqui, no en el hilo de audio

void ClipGainPlugin::refreshOrigin()
{
    juce::ValueTree owner;

    for (auto p = state.getParent(); p.isValid(); p = p.getParent())
        if (te::Clip::isClipState (p)) { owner = p; break; }

    if (owner != clipState)
    {
        if (clipState.isValid())
            clipState.removeListener (&watcher);

        clipState = owner;

        if (clipState.isValid())
            clipState.addListener (&watcher);
    }

    origin = (double) clipState[te::IDs::start] - (double) clipState[te::IDs::offset];
    speed = juce::jmax (0.01, (double) clipState.getProperty (te::IDs::speed, 1.0));
}

void ClipGainPlugin::setInsert (std::shared_ptr<Insert> i)
{
    if (i != nullptr && prepared.sampleRate > 0.0)
        i->prepare (prepared);

    const juce::SpinLock::ScopedLockType sl (insertLock);
    insert.swap (i);
}

void ClipGainPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    prepared = info;
    if (auto i = insert) i->prepare (info);
    refreshOrigin();
    hasLastGain = false;
}

void ClipGainPlugin::applyToBuffer (const te::PluginRenderContext& rc)
{
    if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0)
        return;

    auto& b = *rc.destBuffer;
    const int n = rc.bufferNumSamples;
    const double ratio = speed.load();
    const double t0 = (rc.editTime.getStart().inSeconds() - origin.load()) * ratio;
    const double perSample = rc.editTime.getLength().inSeconds() * ratio / n;
    constexpr int step = 32;

    if (const juce::SpinLock::ScopedTryLockType il (insertLock); il.isLocked() && insert != nullptr)
        insert->process (rc, t0, perSample);

    // Nunca espera mucho: la interfaz solo tiene el cerrojo durante un swap
    const juce::SpinLock::ScopedLockType sl (lock);

    const float sign = inverted ? -1.0f : 1.0f;

    if (points.empty() && sign > 0.0f && (! hasLastGain || lastGain == 1.0f))
    {
        lastGain = 1.0f;
        hasLastGain = true;
        return;
    }

    for (int i = 0; i < n; i += step)
    {
        const int len = juce::jmin (step, n - i);
        const float g0 = hasLastGain ? lastGain
                                     : sign * juce::Decibels::decibelsToGain (ClipGain::interpolate (points, t0 + i * perSample), -100.0f);
        const float g1 = sign * juce::Decibels::decibelsToGain (ClipGain::interpolate (points, t0 + (i + len) * perSample), -100.0f);

        for (int c = 0; c < b.getNumChannels(); ++c)
            b.applyGainRamp (c, rc.bufferStartSample + i, len, g0, g1);

        lastGain = g1;
        hasLastGain = true;
    }
}

} // namespace txs
