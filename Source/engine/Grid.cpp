#include "Grid.h"
#include "SessionTimecode.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Grid
{

static const juce::Identifier txSnapOn ("txSnapOn"), txSnapUnit ("txSnapUnit"), txNudgeUnit ("txNudgeUnit");

static const char* toId (Unit u)
{
    switch (u)
    {
        case Unit::seconds: return "sec";
        case Unit::bars:    return "bar";
        case Unit::beats:   return "beat";
        case Unit::frames:  break;
    }

    return "frame";
}

static Unit fromId (const juce::String& s)
{
    return s == "sec" ? Unit::seconds : s == "bar" ? Unit::bars : s == "beat" ? Unit::beats : Unit::frames;
}

juce::String unitName (Unit u)
{
    switch (u)
    {
        case Unit::seconds: return T ("Segundos");
        case Unit::bars:    return T ("Compases");
        case Unit::beats:   return T ("Tiempos");
        case Unit::frames:  break;
    }

    return T ("Frames");
}

bool isOn (const te::Edit& e)
{
    return (bool) e.state.getProperty (txSnapOn, SessionTc::display (e) == SessionTc::Display::timecode);
}

void setOn (te::Edit& e, bool on)       { e.state.setProperty (txSnapOn, on, nullptr); }

Unit unit (const te::Edit& e)
{
    if (e.state.hasProperty (txSnapUnit))
        return fromId (e.state[txSnapUnit].toString());

    return SessionTc::display (e) == SessionTc::Display::bars ? Unit::beats : Unit::frames;
}

void setUnit (te::Edit& e, Unit u)      { e.state.setProperty (txSnapUnit, toId (u), nullptr); }
Unit nudgeUnit (const te::Edit& e)      { return fromId (e.state[txNudgeUnit].toString()); }
void setNudgeUnit (te::Edit& e, Unit u) { e.state.setProperty (txNudgeUnit, toId (u), nullptr); }

/** Cuadro en el que empieza el segundo de timecode que contiene f. */
static std::int64_t startOfSecond (std::int64_t f, const tc::Rate& r)
{
    // ultimos digitos de la etiqueta = cuadros dentro del segundo (en drop-frame, :00 y :01 pueden no existir)
    const auto label = juce::String (tc::toString (f, r));
    const int ff = label.getTrailingIntValue();
    const auto start = f - ff;
    const bool same = label.substring (0, 8) == juce::String (tc::toString (start, r)).substring (0, 8);
    return same ? start : start + 2;
}

static double nearestSecond (te::Edit& e, double t)
{
    const auto& r = SessionTc::rate (e);
    const auto here = startOfSecond (SessionTc::frameAt (e, juce::jmax (0.0, t)), r);
    const auto next = startOfSecond (here + r.nominal, r);
    const double a = SessionTc::timelineOf (e, here), b = SessionTc::timelineOf (e, next);
    return a < 0.0 || std::abs (t - b) < std::abs (t - a) ? b : a;
}

double nearest (te::Edit& e, double t, Unit u)
{
    t = juce::jmax (0.0, t);
    auto& ts = e.tempoSequence;

    switch (u)
    {
        case Unit::frames:
        {
            const auto& r = SessionTc::rate (e);
            return juce::jmax (0.0, SessionTc::timelineOf (e, tc::nearestFrame (SessionTc::startSeconds (e) + t, r)));
        }

        case Unit::seconds:
            return juce::jmax (0.0, nearestSecond (e, t));

        case Unit::beats:
        case Unit::bars:
        {
            auto bb = ts.toBarsAndBeats (te::TimePosition::fromSeconds (t));
            const auto at = [&] (int bars, int beats)
            {
                return ts.toTime (tracktion::tempo::BarsAndBeats { bars, te::BeatDuration::fromBeats (beats) }).inSeconds();
            };

            const int beat = u == Unit::bars ? 0 : bb.getWholeBeats();
            double best = at (bb.bars, beat);

            for (double c : { u == Unit::bars ? at (bb.bars + 1, 0) : at (bb.bars, beat + 1), at (bb.bars + 1, 0) })
                if (std::abs (c - t) < std::abs (best - t))
                    best = c;

            return juce::jmax (0.0, best);
        }
    }

    return t;
}

double snap (te::Edit& e, double t)     { return isOn (e) ? nearest (e, t, unit (e)) : t; }

double step (te::Edit& e, double t, Unit u, int n)
{
    auto& ts = e.tempoSequence;

    switch (u)
    {
        case Unit::frames:
        {
            const auto& r = SessionTc::rate (e);
            return t + tc::frameToSeconds (n, r);
        }

        case Unit::seconds:
        {
            const auto& r = SessionTc::rate (e);
            return t + tc::frameToSeconds ((std::int64_t) n * r.nominal, r);
        }

        case Unit::beats:
            return ts.toTime (ts.toBeats (te::TimePosition::fromSeconds (t)) + te::BeatDuration::fromBeats (n)).inSeconds();

        case Unit::bars:
        {
            auto bb = ts.toBarsAndBeats (te::TimePosition::fromSeconds (t));
            bb.bars += n;
            return ts.toTime (bb).inSeconds();
        }
    }

    return t;
}

} // namespace txs::Grid
