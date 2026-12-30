#include "Automation.h"
#include "Routing.h"
#include "TrackGroups.h"
#include "TrackHelpers.h"

namespace txs
{

static const juce::Identifier txAutoLanes ("txAutoLanes"), txAutoLanesHidden ("txAutoLanesHidden");
static const juce::Identifier txAutoMode ("txAutoMode"), txMute ("txMute"), txAutoStaysPut ("txAutoStaysPut");
static juce::String u8 (const char* s)      { return juce::String::fromUTF8 (s); }
static te::TimePosition at (double s)       { return te::TimePosition::fromSeconds (juce::jmax (0.0, s)); }

//==============================================================================
//  Mute automatizable
//==============================================================================
const char* AutoMutePlugin::xmlTypeName = "txautomute";

namespace
{
    struct MuteParameter : te::AutomatableParameter
    {
        explicit MuteParameter (AutoMutePlugin& p) : te::AutomatableParameter ("mute", "Mute", p, { 0.0f, 1.0f }) {}
        ~MuteParameter() override                               { notifyListenersOfDeletion(); }
        bool isDiscrete() const override                        { return true; }
        int getNumberOfStates() const override                  { return 2; }
        float getValueForState (int i) const override           { return i > 0 ? 1.0f : 0.0f; }
        int getStateForValue (float v) const override           { return v > 0.5f ? 1 : 0; }
        float snapToState (float v) const override              { return v > 0.5f ? 1.0f : 0.0f; }
    };
}

AutoMutePlugin::AutoMutePlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    value.referTo (state, txMute, nullptr, 0.0f);
    param = new MuteParameter (*this);
    addAutomatableParameter (param);
    param->attachToCurrentValue (value);
}

AutoMutePlugin::~AutoMutePlugin()
{
    notifyListenersOfDeletion();
    param->detachFromCurrentValue();
}

void AutoMutePlugin::initialise (const te::PluginInitialisationInfo& info)
{
    gain = -1.0f;
    step = (float) (1.0 / juce::jmax (1.0, info.sampleRate * 0.005));    // 5 ms: sin clic
}

void AutoMutePlugin::applyToBuffer (const te::PluginRenderContext& rc)
{
    if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0)
        return;

    const float target = isOn() ? 0.0f : 1.0f;

    if (gain < 0.0f)
        gain = target;

    if (gain == target)
    {
        if (target == 0.0f)
            rc.destBuffer->clear (rc.bufferStartSample, rc.bufferNumSamples);

        return;
    }

    for (int i = 0; i < rc.bufferNumSamples; ++i)
    {
        gain = target > gain ? juce::jmin (target, gain + step) : juce::jmax (target, gain - step);

        for (int c = 0; c < rc.destBuffer->getNumChannels(); ++c)
            rc.destBuffer->getWritePointer (c, rc.bufferStartSample)[i] *= gain;
    }
}

void AutoMutePlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    te::copyPropertiesToCachedValues (v, value);
    param->updateFromAttachedValue();
}

AutoMutePlugin* Automation::findMute (te::AudioTrack& t)
{
    for (auto p : t.pluginList.getPlugins())
        if (auto m = dynamic_cast<AutoMutePlugin*> (p))
            return m;

    return nullptr;
}

AutoMutePlugin* Automation::ensureMute (te::AudioTrack& t)
{
    if (auto m = findMute (t))
        return m;

    int index = 0;

    for (auto p : t.pluginList.getPlugins())
    {
        if (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr || dynamic_cast<te::AuxSendPlugin*> (p) != nullptr)
            break;

        ++index;
    }

    if (auto p = t.edit.getPluginCache().createNewPlugin (AutoMutePlugin::xmlTypeName, {}))
        t.pluginList.insertPlugin (p, index, nullptr);

    return findMute (t);
}

bool Automation::isAutoMuted (te::AudioTrack& t)
{
    auto m = findMute (t);
    return m != nullptr && m->isOn();
}

void Automation::pressMute (te::AudioTrack& t)
{
    auto a = of (t.edit);

    if (a != nullptr && a->isPlaying() && ! isSuspended (t.edit) && mode (t.edit, &t) >= Mode::touch && ! t.isMuted (false))
        if (auto m = ensureMute (t))
        {
            m->param->parameterChangeGestureBegin();
            m->param->setParameter (m->isOn() ? 0.0f : 1.0f, juce::sendNotification);
            m->param->parameterChangeGestureEnd();
            return;
        }

    t.setMute (! t.isMuted (false));
}

//==============================================================================
//  Que se puede automatizar
//==============================================================================
namespace
{
    te::AudioTrack* trackOf (te::AutomatableParameter& p)
    {
        return dynamic_cast<te::AudioTrack*> (p.getTrack());
    }

    /** Donde se queda un control al perder su curva: donde esta. El mute, quitado: si no, la pista quedaria
        callada sin que nada lo diga (el boton M es el mute normal). */
    float restingValue (te::AutomatableParameter& p)
    {
        return dynamic_cast<AutoMutePlugin*> (p.getPlugin()) != nullptr ? 0.0f : p.getCurrentBaseValue();
    }

    juce::ValueTree stateFor (const te::Edit& e, const te::AudioTrack* t)
    {
        return t != nullptr ? t->state : e.state;
    }
}

std::vector<Automation::Item> Automation::items (te::Edit& e, te::AudioTrack* t)
{
    std::vector<Item> r;
    auto vp = t != nullptr ? t->getVolumePlugin() : e.getMasterVolumePlugin().get();

    if (vp != nullptr)
    {
        r.push_back ({ vp->volParam, Kind::volume, "Volumen", {} });
        r.push_back ({ vp->panParam, Kind::pan, "Panorama", {} });
    }

    if (t != nullptr)
    {
        if (auto m = findMute (*t))
            r.push_back ({ m->param, Kind::mute, "Mute", {} });

        for (auto s : Routing::getSends (*t))
        {
            auto dest = Routing::sendDestination (*s);
            r.push_back ({ s->gain, Kind::send, u8 ("Envío") + (dest != nullptr ? " a " + dest->getName() : juce::String()), {} });
        }
    }

    auto& list = t != nullptr ? t->pluginList : e.getMasterPluginList();
    auto instrument = t != nullptr ? TrackHelpers::getInstrument (*t) : nullptr;

    for (auto p : list.getPlugins())
        if (TrackHelpers::isUserInsert (*p) || p == instrument)
            for (auto param : p->getAutomatableParameters())
                r.push_back ({ param, Kind::plugin, param->getParameterName(), p->getName() });

    return r;
}

juce::String Automation::key (const te::AutomatableParameter& p)
{
    return p.getOwnerID().toString() + ":" + p.paramID;
}

static juce::StringArray storedLanes (const te::AudioTrack& t)
{
    auto l = juce::StringArray::fromTokens (t.state[txAutoLanes].toString(), "|", {});
    l.removeEmptyStrings();
    return l;
}

juce::StringArray Automation::lanes (const te::AudioTrack& t)
{
    return (bool) t.state.getProperty (txAutoLanesHidden, false) ? juce::StringArray() : storedLanes (t);
}

void Automation::setLanes (te::AudioTrack& t, const juce::StringArray& l)
{
    t.state.setProperty (txAutoLanes, l.joinIntoString ("|"), nullptr);
    t.state.setProperty (txAutoLanesHidden, false, nullptr);
}

void Automation::toggleLanes (te::AudioTrack& t)
{
    if (! lanes (t).isEmpty())
    {
        t.state.setProperty (txAutoLanesHidden, true, nullptr);
        return;
    }

    auto l = storedLanes (t);

    if (l.isEmpty())
    {
        const auto all = items (t.edit, &t);

        for (auto& i : all)
            if (i.param->hasAutomationPoints() && l.size() < 4)
                l.add (key (*i.param));

        if (l.isEmpty() && ! all.empty())
            l.add (key (*all.front().param));
    }

    setLanes (t, l);
}

bool Automation::isDiscrete (const te::AutomatableParameter& p)
{
    return p.isDiscrete();
}

juce::String Automation::valueText (const Item& i, float v)
{
    switch (i.kind)
    {
        case Kind::volume:
        case Kind::send:
        {
            const float db = te::volumeFaderPositionToDB (v);
            return db <= -99.0f ? u8 ("-∞ dB") : (db > 0.04f ? "+" : "") + juce::String (db, 1) + " dB";
        }

        case Kind::pan:
        {
            const int n = juce::roundToInt (std::abs (v) * 100.0f);
            return n == 0 ? juce::String ("Centro") : (v < 0.0f ? "I " : "D ") + juce::String (n);
        }

        case Kind::mute:    return v > 0.5f ? "Mute" : "Suena";
        case Kind::plugin:  break;
    }

    auto s = i.param->valueToString (v);
    const auto label = i.param->getLabel();
    return label.isEmpty() || s.endsWith (label) ? s : s + " " + label;
}

bool Automation::hasAny (te::Edit& e, te::AudioTrack* t)
{
    for (auto& i : items (e, t))
        if (i.param->hasAutomationPoints())
            return true;

    return false;
}

void Automation::clear (te::Edit& e, te::AudioTrack* t)
{
    for (auto& i : items (e, t))
        if (i.param->hasAutomationPoints())
            deleteRegion (*i.param, 0.0, 1.0e9);
}

//==============================================================================
//  Modos
//==============================================================================
Automation::Mode Automation::mode (const te::Edit& e, const te::AudioTrack* t)
{
    return (Mode) juce::jlimit (0, 4, (int) stateFor (e, t).getProperty (txAutoMode, (int) Mode::read));
}

juce::String Automation::modeName (Mode m)
{
    switch (m)
    {
        case Mode::off:     return "Apagada";
        case Mode::read:    return "Lectura";
        case Mode::touch:   return "Toque";
        case Mode::latch:   return "Enganche";
        case Mode::write:   return "Escritura";
    }

    return {};
}

void Automation::setMode (te::Edit& e, te::AudioTrack* t, Mode m)
{
    if (mode (e, t) == m)
        return;

    auto a = of (e);

    if (a != nullptr)
        a->finishIf ([t] (const Pass& p) { return trackOf (*p.param) == t; }, a->lastTime, glideSeconds);

    if (t != nullptr && m >= Mode::touch)
        ensureMute (*t);        // ya, y no al pulsar M: ponerlo a media reproduccion rehace el motor de audio

    stateFor (e, t).setProperty (txAutoMode, (int) m, nullptr);
    refreshBypass (e, t);

    if (a != nullptr && m == Mode::write && a->isPlaying())
        a->startWriteTracks (a->now());
}

void Automation::refreshBypass (te::Edit& e, te::AudioTrack* t)
{
    const bool off = mode (e, t) == Mode::off;

    for (auto& i : items (e, t))
        if (auto& c = i.param->getCurve(); c.getNumPoints() > 0 && (bool) c.bypass.get() != off)
        {
            if (off)
                i.param->txsSetExplicitValue (restingValue (*i.param));

            c.bypass = off;
        }
}

bool Automation::isSuspended (const te::Edit& e)
{
    return ! const_cast<te::Edit&> (e).getAutomationRecordManager().isReadingAutomation();
}

void Automation::setSuspended (te::Edit& e, bool b)
{
    if (auto a = of (e))
        a->finishAll();

    e.getAutomationRecordManager().setReadingAutomation (! b);
}

//==============================================================================
//  Curvas
//==============================================================================
std::vector<Automation::Point> Automation::simplify (const std::vector<Point>& p, float tolerance)
{
    if (p.size() < 3)
        return p;

    std::vector<bool> keep (p.size(), false);
    keep.front() = keep.back() = true;
    std::vector<std::pair<size_t, size_t>> todo { { 0, p.size() - 1 } };

    while (! todo.empty())
    {
        const auto [a, b] = todo.back();
        todo.pop_back();
        float worst = tolerance;
        size_t where = 0;

        for (size_t i = a + 1; i < b; ++i)
        {
            const double span = p[b].time - p[a].time;
            const float line = span <= 0.0 ? p[a].value
                                           : p[a].value + (p[b].value - p[a].value) * (float) ((p[i].time - p[a].time) / span);

            if (const float d = std::abs (p[i].value - line); d > worst)
            {
                worst = d;
                where = i;
            }
        }

        if (where != 0)
        {
            keep[where] = true;
            todo.push_back ({ a, where });
            todo.push_back ({ where, b });
        }
    }

    std::vector<Point> r;

    for (size_t i = 0; i < p.size(); ++i)
        if (keep[i])
            r.push_back (p[i]);

    return r;
}

void Automation::replaceRegion (te::AutomatableParameter& param, double start, double end, std::vector<Point> pts, double glide, float fallback)
{
    if (pts.empty())
        return;

    auto& c = param.getCurve();
    const bool had = c.getNumPoints() > 0;
    start = juce::jmax (0.0, start);
    end = juce::jmax (start, end);

    // Dos puntos en el mismo instante son un salto: se entra con el valor del primero y se sale con el del ultimo
    const double back = end + (isDiscrete (param) ? 0.0 : glide);
    const float before = had ? c.getValueAt (at (start)) : fallback;
    float after = had ? c.getValueAt (at (back)) : fallback;

    for (int i = c.getNumPoints(); --i >= 0 && c.getPointTime (i).inSeconds() >= back - 1.0e-6;)
        if (std::abs (c.getPointTime (i).inSeconds() - back) < 1.0e-6)
        {
            after = c.getPointValue (i);
            break;
        }

    c.removePointsInRegion ({ at (start - 1.0e-6), at (back + 1.0e-6) });

    if (std::abs (before - pts.front().value) > 1.0e-6f || pts.front().time > start + 1.0e-6)
        c.addPoint (at (start), before, 0.0f);

    for (auto& p : pts)
        c.addPoint (at (juce::jlimit (start, end, p.time)), p.value, 0.0f);

    if (back > end + 1.0e-6 || std::abs (after - pts.back().value) > 1.0e-6f)
        c.addPoint (at (back), after, 0.0f);

    param.updateStream();
}

void Automation::deleteRegion (te::AutomatableParameter& param, double start, double end)
{
    auto& c = param.getCurve();

    if (c.getNumPoints() == 0)
        return;

    // Quedan los dos bordes si hay algo fuera que conservar
    const bool left = c.getPointTime (0).inSeconds() < start - 1.0e-6,
               right = c.getPointTime (c.getNumPoints() - 1).inSeconds() > end + 1.0e-6;
    const float a = c.getValueAt (at (start)), b = c.getValueAt (at (end));

    if (! left && ! right)
        param.txsSetExplicitValue (restingValue (param));

    c.removePointsInRegion ({ at (start - 1.0e-6), at (end + 1.0e-6) });

    if (left)
        c.addPoint (at (start), a, 0.0f);

    if (left && right && a != b && isDiscrete (param))
        c.addPoint (at (end), a, 0.0f);

    if (right)
        c.addPoint (at (end), b, 0.0f);

    param.updateStream();
}

//==============================================================================
//  Escribir
//==============================================================================
namespace
{
    std::vector<Automation*>& instances()
    {
        static std::vector<Automation*> v;
        return v;
    }
}

Automation* Automation::of (const te::Edit& e)
{
    for (auto a : instances())
        if (&a->edit == &e)
            return a;

    return nullptr;
}

Automation::Automation (te::Edit& e) : edit (e)
{
    instances().push_back (this);

    te::txsParameterEvent = [] (te::AutomatableParameter& p, te::TxsParameterEvent ev, float old)
    {
        if (juce::MessageManager::existsAndIsCurrentThread())
            if (auto a = of (p.getEdit()))
            {
                a->event (p, ev, old);
                TrackGroups::parameterEvent (p, ev, old);
            }
    };

    refreshBypass (edit, nullptr);

    for (auto t : te::getAudioTracks (edit))
        refreshBypass (edit, t);

    startTimer (20);
}

Automation::~Automation()
{
    stopTimer();
    finishAll();
    TrackGroups::forget (edit);
    auto& v = instances();
    v.erase (std::remove (v.begin(), v.end(), this), v.end());

    if (v.empty())
        te::txsParameterEvent = nullptr;
}

bool Automation::isPlaying() const
{
    auto c = edit.getTransport().getCurrentPlaybackContext();
    return c != nullptr && c->isPlaying();
}

double Automation::now() const
{
    auto c = edit.getTransport().getCurrentPlaybackContext();
    return juce::jmax (0.0, c != nullptr ? c->getPosition().inSeconds() : edit.getTransport().getPosition().inSeconds());
}

Automation::Pass* Automation::find (const te::AutomatableParameter& p)
{
    for (auto& x : passes)
        if (x->param.get() == &p)
            return x.get();

    return nullptr;
}

const Automation::Pass* Automation::writingPass (const te::AutomatableParameter& p) const
{
    auto x = const_cast<Automation*> (this)->find (p);
    return x != nullptr && x->writing ? x : nullptr;
}

bool Automation::isWriting() const
{
    for (auto& x : passes)
        if (x->writing)
            return true;

    return false;
}

Automation::Pass& Automation::begin (te::AutomatableParameter& p, bool writing, double time, float original)
{
    auto x = std::make_unique<Pass>();
    x->param = &p;
    x->plugin = p.getPlugin();
    x->writing = writing;
    x->discrete = isDiscrete (p);
    x->untilStop = mode (edit, trackOf (p)) >= Mode::latch || x->discrete;
    x->start = time;
    x->original = x->fader = original;
    x->lastEvent = juce::Time::getMillisecondCounter();
    x->points.push_back ({ time, original });
    p.txsSetWriting (true);
    passes.push_back (std::move (x));
    return *passes.back();
}

void Automation::event (te::AutomatableParameter& p, te::TxsParameterEvent ev, float old)
{
    using Ev = te::TxsParameterEvent;

    if (busy || edit.isLoading() || edit.getUndoManager().isPerformingUndoRedo() || p.getPlugin() == nullptr)
        return;

    const bool playing = isPlaying();
    const double t = now();

    if (playing)
        checkJump (t);

    auto x = find (p);

    if (x == nullptr)
    {
        // Un plugin repite a veces el valor que le acaba de dar la curva: solo cuenta lo que se mueve con toque
        if (ev == Ev::gestureEnd || (ev == Ev::changed && dynamic_cast<te::ExternalPlugin*> (p.getPlugin()) != nullptr))
            return;

        const auto m = mode (edit, trackOf (p));
        const bool writing = playing && m >= Mode::touch && ! isSuspended (edit);
        const bool followed = p.hasAutomationPoints() && m != Mode::off && ! isSuspended (edit);

        if (! writing && ! followed)
            return;

        const float before = ev == Ev::changed ? old : p.getCurrentBaseValue();
        const float fader = ev == Ev::changed ? p.txsPreviousExplicitValue : p.getCurrentExplicitValue();

        if (ev == Ev::gestureBegin)
            p.txsSetExplicitValue (before);     // al dejar de seguir la curva no debe saltar

        x = &begin (p, writing, t, before);
        x->fader = fader;
    }

    x->lastEvent = juce::Time::getMillisecondCounter();

    switch (ev)
    {
        case Ev::gestureBegin:
            ++x->touching;
            x->hadGesture = true;
            break;

        case Ev::gestureEnd:
            x->touching = juce::jmax (0, x->touching - 1);
            x->releasedAt = t;
            break;

        case Ev::changed:
        {
            const auto last = x->points.back();

            // Estuvo quieto: aguanta el valor hasta ahora (y un interruptor salta en vez de subir en rampa)
            if (x->discrete || t - last.time > 0.06)
                x->points.push_back ({ x->discrete ? t : t - 0.02, last.value });

            x->points.push_back ({ t, p.getCurrentBaseValue() });
            break;
        }
    }
}

void Automation::startWriteTracks (double time)
{
    if (isSuspended (edit))
        return;

    auto start = [&] (te::AudioTrack* t)
    {
        if (mode (edit, t) != Mode::write)
            return;

        for (auto& i : items (edit, t))
            if ((i.kind != Kind::plugin || i.param->hasAutomationPoints()) && find (*i.param) == nullptr)
            {
                const float v = i.param->getCurrentBaseValue(), fader = i.param->getCurrentExplicitValue();
                i.param->txsSetExplicitValue (v);
                begin (*i.param, true, time, v).fader = fader;
            }
    };

    start (nullptr);

    for (auto t : te::getAudioTracks (edit))
        start (t);
}

void Automation::finishIf (const std::function<bool (const Pass&)>& which, double end, double glide)
{
    std::vector<std::unique_ptr<Pass>> done;

    for (auto& x : passes)
        if (which (*x))
            done.push_back (std::move (x));

    passes.erase (std::remove (passes.begin(), passes.end(), nullptr), passes.end());

    if (! done.empty())
        finish (std::move (done), end, glide);
}

void Automation::finishAll()
{
    finishIf ([] (const Pass&) { return true; }, lastTime, glideSeconds);
}

void Automation::finish (std::vector<std::unique_ptr<Pass>> done, double end, double glide)
{
    const juce::ScopedValueSetter<bool> svs (busy, true);
    auto& um = edit.getUndoManager();
    juce::Array<te::AudioTrack*> tracks;
    bool begun = false;

    for (auto& x : done)
    {
        auto& p = *x->param;
        const bool alive = x->plugin != nullptr && x->plugin->state.getParent().isValid();

        if (x->writing && alive)
        {
            const auto last = x->points.back();
            const double e = juce::jmax (end, last.time);
            x->points.push_back ({ e, last.value });

            if (! std::exchange (begun, true))
                um.beginNewTransaction (u8 ("Escribir automatización"));

            replaceRegion (p, x->start, e, simplify (x->points, x->discrete ? 0.0f : p.getValueRange().getLength() * 0.002f), glide, x->original);
            tracks.addIfNotAlreadyThere (trackOf (p));
        }

        if (p.hasAutomationPoints())
            p.txsSetExplicitValue (x->fader);

        p.txsSetWriting (false);

        if (alive && ! isPlaying())
            p.updateToFollowCurve (at (edit.getTransport().getPosition().inSeconds()));
    }

    for (auto t : tracks)
        refreshBypass (edit, t);

    if (begun)
        um.beginNewTransaction();
}

/** Vuelta del ciclo o salto del cursor: lo escrito se cierra donde se dejo y se sigue desde el sitio nuevo. */
void Automation::checkJump (double t)
{
    if (! wasPlaying)
        return;

    const double elapsed = (juce::Time::getMillisecondCounter() - lastTick) * 0.001;
    const bool back = t < lastTime - 0.002, ahead = t > lastTime + elapsed * 6.0 + 1.0;

    if (! back && ! ahead)
    {
        lastTime = juce::jmax (lastTime, t);
        return;
    }

    auto& tr = edit.getTransport();
    const auto loop = tr.getLoopRange();
    const double a = loop.getStart().inSeconds(), b = loop.getEnd().inSeconds();
    const bool wrapped = back && tr.looping && lastTime <= b + 0.05 && lastTime >= a && t >= a - 0.05;
    const double end = wrapped ? b : lastTime, start = wrapped ? a : t;

    // Que sigue tras el salto: lo que se este tocando y las pistas en escritura; y en el ciclo, tambien el enganche
    struct Next { te::AutomatableParameter::Ptr param; float value, fader; int touching; bool gesture; };
    std::vector<Next> next;

    for (auto& x : passes)
        if (x->writing && (x->touching > 0 || (x->untilStop && (wrapped || mode (edit, trackOf (*x->param)) == Mode::write))))
            next.push_back ({ x->param, x->points.back().value, x->fader, x->touching, x->hadGesture });

    finishIf ([] (const Pass& p) { return p.writing; }, end, wrapped ? 0.0 : glideSeconds);
    lastTime = t;

    const juce::ScopedValueSetter<bool> svs (busy, true);

    for (auto& n : next)
    {
        const float original = n.param->hasAutomationPoints() ? n.param->getCurve().getValueAt (at (start)) : n.param->getCurrentBaseValue();
        auto& x = begin (*n.param, true, start, original);
        x.points = { { start, n.value } };
        x.fader = n.fader;
        x.touching = n.touching;
        x.hadGesture = n.gesture;
        n.param->setParameter (n.value, juce::sendNotification);
    }
}

void Automation::timerCallback()
{
    const bool playing = isPlaying();
    const double t = now();
    const auto ms = juce::Time::getMillisecondCounter();

    if (playing)
    {
        if (! wasPlaying)
        {
            // Desde el instante en que arranco, no desde que se ha visto
            const double from = edit.getTransport().getTimeWhenStarted().inSeconds();
            lastTime = t;
            startWriteTracks (from <= t && t - from < 1.0 ? from : t);
        }
        else
        {
            checkJump (t);
        }
    }
    else if (wasPlaying)
    {
        finishIf ([] (const Pass& p) { return p.writing; }, lastTime, glideSeconds);

        if (mode (edit, nullptr) == Mode::write)
            setMode (edit, nullptr, Mode::touch);

        for (auto track : te::getAudioTracks (edit))
            if (mode (edit, track) == Mode::write)
                setMode (edit, track, Mode::touch);
    }

    wasPlaying = playing;
    lastTick = ms;

    // Tracktion quita la marca al rehacer el motor de audio
    for (auto& x : passes)
        if (! x->param->isCurrentlyRecording())
            x->param->txsSetWriting (true);

    // Los que ya se han soltado. Sin aviso de toque (una controladora sin faders tactiles) se da por soltado al rato
    auto released = [ms] (const Pass& p)
    {
        return ! (p.writing && p.untilStop) && p.touching == 0 && ms - p.lastEvent > (p.hadGesture ? 100u : 500u);
    };

    for (;;)
    {
        auto it = std::find_if (passes.begin(), passes.end(), [&] (auto& p) { return released (*p); });

        if (it == passes.end())
            break;

        const auto* p = it->get();
        finishIf ([p] (const Pass& o) { return &o == p; }, p->hadGesture ? p->releasedAt : t, glideSeconds);
    }
}

//==============================================================================
//  La automatizacion sigue a los clips
//==============================================================================
bool Automation::followsClips (const te::Edit& e)           { return ! (bool) e.state.getProperty (txAutoStaysPut, false); }
void Automation::setFollowsClips (te::Edit& e, bool b)      { e.state.setProperty (txAutoStaysPut, ! b, nullptr); }

std::vector<Automation::Copied> Automation::copy (te::AudioTrack& t, double start, double end)
{
    std::vector<Copied> r;

    for (auto& i : items (t.edit, &t))
    {
        auto& c = i.param->getCurve();

        if (c.getNumPoints() == 0)
            continue;

        Copied k { i.kind, key (*i.param), {} };
        k.points.push_back ({ 0.0, c.getValueAt (at (start)) });

        for (int n = 0; n < c.getNumPoints(); ++n)
            if (const double p = c.getPointTime (n).inSeconds(); p > start - 1.0e-6 && p < end + 1.0e-6)
                k.points.push_back ({ p - start, c.getPointValue (n) });

        k.points.push_back ({ end - start, c.getValueAt (at (end)) });
        r.push_back (std::move (k));
    }

    return r;
}

void Automation::paste (te::AudioTrack& t, const std::vector<Copied>& curves, double start, double length, bool same)
{
    if (curves.empty())
        return;

    for (auto& i : items (t.edit, &t))
        for (auto& k : curves)
        {
            if (k.kind != i.kind || (same ? k.key != key (*i.param) : k.kind > Kind::mute))
                continue;

            // Todo al mismo nivel que ya hay: nada que escribir
            const auto& d = i.param->getCurve();
            const float level = k.points.front().value;
            auto equal = [level] (float v) { return std::abs (v - level) < 1.0e-6f; };
            auto there = [&] (double x) { return d.getNumPoints() > 0 ? d.getValueAt (at (x)) : i.param->getCurrentBaseValue(); };

            if (std::all_of (k.points.begin(), k.points.end(), [&] (auto& p) { return equal (p.value); })
                 && d.countPointsInRegion ({ at (start), at (start + length) }) == 0 && equal (there (start)) && equal (there (start + length)))
                break;

            auto points = k.points;
            for (auto& p : points) p.time += start;
            replaceRegion (*i.param, start, start + length, points, 0.0, i.param->getCurrentBaseValue());
            break;
        }

    refreshBypass (t.edit, &t);
}

Automation::ClipMove::ClipMove (const ClipOps::Clips& clips)
{
    for (auto c : clips)
        if (auto t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
            if (followsClips (c->edit))
                entries.push_back ({ c, t, c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds() });
}

void Automation::ClipMove::apply()
{
    struct Piece { te::AutomatableParameter::Ptr from, to; double start, end, dest; std::vector<Point> points; };
    std::vector<Piece> pieces;

    for (auto& e : entries)
    {
        auto now = dynamic_cast<te::AudioTrack*> (e.clip->getTrack());
        const double dest = e.clip->getPosition().getStart().inSeconds();

        if (now == nullptr || (now == e.track.get() && std::abs (dest - e.start) < 1.0e-6))
            continue;

        const auto target = items (now->edit, now);

        for (auto& i : items (e.track->edit, e.track.get()))
        {
            auto& c = i.param->getCurve();

            if (c.getNumPoints() == 0)
                continue;

            te::AutomatableParameter::Ptr to;

            if (now == e.track.get())
                to = i.param;
            else if (i.kind <= Kind::mute)          // a otra pista: volumen, panorama y mute (los plugins son otros)
                for (auto& o : target)
                    if (o.kind == i.kind)
                        to = o.param;

            if (to == nullptr)
                continue;

            Piece p { i.param, to, e.start, e.end, dest, {} };
            p.points.push_back ({ e.start, c.getValueAt (at (e.start)) });

            for (int n = 0; n < c.getNumPoints(); ++n)
                if (const double t = c.getPointTime (n).inSeconds(); t > e.start - 1.0e-6 && t < e.end + 1.0e-6)
                    p.points.push_back ({ t, c.getPointValue (n) });

            p.points.push_back ({ e.end, c.getValueAt (at (e.end)) });

            // Si todo esta al mismo nivel no hay nada que llevar
            const auto& d = to->getCurve();
            const float level = p.points.front().value;
            const double len = e.end - e.start;
            auto same = [level] (float v) { return std::abs (v - level) < 1.0e-6f; };
            auto there = [&] (double t) { return d.getNumPoints() > 0 ? d.getValueAt (at (t)) : to->getCurrentBaseValue(); };

            if (! (std::all_of (p.points.begin(), p.points.end(), [&] (auto& q) { return same (q.value); })
                    && d.countPointsInRegion ({ at (dest), at (dest + len) }) == 0
                    && same (there (dest)) && same (there (dest + len))))
                pieces.push_back (std::move (p));
        }
    }

    for (auto& p : pieces)
        deleteRegion (*p.from, p.start, p.end);

    for (auto& p : pieces)
    {
        for (auto& q : p.points)
            q.time += p.dest - p.start;

        replaceRegion (*p.to, p.dest, p.dest + p.end - p.start, p.points, 0.0, p.to->getCurrentBaseValue());
    }

    for (auto& e : entries)
        if (auto now = dynamic_cast<te::AudioTrack*> (e.clip->getTrack()))
            refreshBypass (now->edit, now);

    entries.clear();
}

} // namespace txs
