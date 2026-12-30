#include "TrackGain.h"
#include "Exporter.h"
#include "MeterTapPlugin.h"
#include "PanLaw.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "dsp/Loudness.h"
#include "ui/Text.h"
#include <map>

using tx::T;

namespace txs
{

static const juce::Identifier txGain ("txGain");
const char* TrackGainPlugin::xmlTypeName = "txtrackgain";

TrackGainPlugin::TrackGainPlugin (te::PluginCreationInfo info) : te::Plugin (info)     { endTrial(); }
TrackGainPlugin::~TrackGainPlugin()                                                     { notifyListenersOfDeletion(); }

float TrackGainPlugin::getDb() const
{
    return juce::jlimit (-TrackGain::maxDb, TrackGain::maxDb, (float) state.getProperty (txGain, 0.0f));
}

void TrackGainPlugin::setDb (float db)
{
    state.setProperty (txGain, juce::jlimit (-TrackGain::maxDb, TrackGain::maxDb, db), getUndoManager());
}

void TrackGainPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    setDb ((float) v.getProperty (txGain, 0.0f));
}

void TrackGainPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& i)
{
    if (v == state && i == txGain)
        endTrial();

    te::Plugin::valueTreePropertyChanged (v, i);
}

void TrackGainPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    gain.reset (info.sampleRate, 0.02);
    gain.setCurrentAndTargetValue (target);
}

void TrackGainPlugin::applyToBuffer (const te::PluginRenderContext& rc)
{
    if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0)
        return;

    gain.setTargetValue (target);

    if (! gain.isSmoothing() && gain.getTargetValue() == 1.0f)
        return;

    auto& b = *rc.destBuffer;

    if (! gain.isSmoothing())
        return b.applyGain (rc.bufferStartSample, rc.bufferNumSamples, gain.getTargetValue());

    for (int i = 0; i < rc.bufferNumSamples; ++i)
    {
        const float g = gain.getNextValue();
        for (int c = 0; c < b.getNumChannels(); ++c)
            b.getWritePointer (c, rc.bufferStartSample)[i] *= g;
    }
}

//==============================================================================
struct LevelSurvey::Impl
{
    Impl (MeterDetector::Kind k, double sr) : kind (k), rate (sr), step (juce::roundToInt (sr * 0.01))
    {
        detector.setOwnKind (k);
        loudness.prepare (sr, 2);
    }

    MeterDetector::Kind kind;
    double rate;
    int step;
    MeterDetector detector;
    tx::LoudnessMeter loudness;
    float top = -100.0f;
    std::vector<float> energies;                // cada 100 ms
    int tick = 0;
};

LevelSurvey::LevelSurvey (MeterDetector::Kind k, double sr) : impl (std::make_unique<Impl> (k, sr)) {}
LevelSurvey::~LevelSurvey() = default;

void LevelSurvey::add (const float* l, const float* r, int num)
{
    auto& m = *impl;
    if (r == nullptr) r = l;

    if (MeterDetector::isLoudness (m.kind))
    {
        const float* chans[] { l, r };
        return m.loudness.process (chans, 2, num);
    }

    if (m.kind == MeterDetector::Kind::peak)
    {
        for (auto* c : { l, r })
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (c, num);
            m.top = juce::jmax (m.top, juce::Decibels::gainToDecibels (juce::jmax (-range.getStart(), range.getEnd()), -100.0f));
        }
        return;
    }

    for (int i = 0; i < num; i += m.step)
    {
        m.detector.process (l + i, r + i, juce::jmin (m.step, num - i), m.rate);
        const float v = juce::jmax (m.detector.get (0), m.detector.get (1));
        m.top = juce::jmax (m.top, v);

        if (++m.tick % 10 == 0 && v > -60.0f)
            m.energies.push_back (std::pow (10.0f, v / 10.0f));
    }
}

float LevelSurvey::result() const
{
    auto& m = *impl;

    if (MeterDetector::isLoudness (m.kind))
        return m.loudness.getIntegrated() > -69.0f ? m.loudness.getIntegrated() : -100.0f;

    if (m.kind == MeterDetector::Kind::peak || m.kind == MeterDetector::Kind::ppmEbu || m.kind == MeterDetector::Kind::ppmDin)
        return m.top > -80.0f ? m.top : -100.0f;

    // La media, y otra vez sin lo que queda 10 dB por debajo: los silencios no cuentan
    double limit = 0.0, mean = 0.0;

    for (int pass = 0; pass < 2; ++pass)
    {
        double sum = 0.0;
        int n = 0;
        for (auto e : m.energies) if (e >= limit) { sum += e; ++n; }
        if (n == 0) return -100.0f;
        mean = sum / n;
        limit = mean * 0.1;
    }

    return (float) (10.0 * std::log10 (mean));
}

//==============================================================================
namespace TrackGain
{
TrackGainPlugin* find (te::PluginList& list)
{
    for (auto p : list.getPlugins())
        if (auto g = dynamic_cast<TrackGainPlugin*> (p))
            return g;

    return nullptr;
}

float get (te::PluginList& list)
{
    auto g = find (list);
    return g != nullptr ? g->getDb() : 0.0f;
}

/** Antes de los inserts, pero detras de lo que da la senal: el instrumento o el retorno de una pista FX. */
static int position (te::PluginList& list)
{
    int i = 0;

    for (auto p : list.getPlugins())
    {
        if (dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr && ! (bool) p->state["txInstrument"])
            break;
        ++i;
    }

    return i;
}

static te::Plugin::Ptr create (te::Edit& e)
{
    return e.getPluginCache().createNewPlugin (TrackGainPlugin::xmlTypeName, {});
}

void set (te::PluginList& list, float db)
{
    if (find (list) == nullptr && db != 0.0f)
        list.insertPlugin (create (list.getEdit()), position (list), nullptr);

    if (auto g = find (list))
        g->setDb (db);
}

namespace
{
/** La ganancia mientras se prueba. Si el canal no tenia, se le pone una de paso, fuera del historial de deshacer. */
struct Trial
{
    explicit Trial (te::PluginList& l) : list (l)
    {
        if (find (list) == nullptr)
            if ((added = create (list.getEdit())) != nullptr)
            {
                const auto all = list.getPlugins();
                const int at = position (list);
                list.state.addChild (added->state, at < all.size() ? list.state.indexOf (all[at]->state) : -1, nullptr);
            }
    }

    ~Trial()
    {
        if (added != nullptr)       list.state.removeChild (added->state, nullptr);
        else if (auto g = find (list)) g->endTrial();
    }

    void set (float db)             { if (auto g = find (list)) g->setTrial (db); }

    te::PluginList& list;
    te::Plugin::Ptr added;
};

struct Channel
{
    Item item;
    te::PluginList* list = nullptr;
    Outcome out;
    float gain = 0.0f, level = -100.0f, lastGain = 0.0f, lastLevel = -100.0f, firstGain = 0.0f, firstLevel = -100.0f, bestGain = 0.0f, bestLevel = -100.0f;
    int tries = 0;
    bool done = false, direct = false;
    std::unique_ptr<Trial> trial;
};
}

Result fit (te::Edit& e, const std::vector<Item>& items)
{
    Result r;
    std::vector<Channel> all;

    for (auto& i : items)
    {
        Channel c;
        c.item = i;
        c.list = i.track != nullptr ? &i.track->pluginList : &e.getMasterPluginList();
        c.out.name = i.track != nullptr ? i.track->getName() : juce::String ("Master");
        c.gain = c.out.gain = get (*c.list);
        all.push_back (std::move (c));
    }

    const double rate = 48000.0;

    auto measure = [&]
    {
        std::map<te::EditItemID, Exporter::Listener> tracks;
        Exporter::Listener master;
        std::vector<std::unique_ptr<LevelSurvey>> surveys;

        for (auto& c : all)
        {
            surveys.push_back (std::make_unique<LevelSurvey> (c.item.kind, rate));
            Exporter::Listener f = [s = surveys.back().get()] (const float* left, const float* right, int n) { s->add (left, right, n); };

            // Una mono, como su medidor: sin contar el panorama
            if (auto t = c.item.track; t != nullptr && PanLaw::metersMono (*t))
                if (te::VolumeAndPanPlugin::Ptr v = t->getVolumePlugin())
                    f = [s = surveys.back().get(), v, mono = std::vector<float>()] (const float* left, const float* right, int n) mutable
                    {
                        const auto tap = PanLaw::beforePan (*v);
                        mono.resize ((size_t) n);
                        juce::FloatVectorOperations::copyWithMultiply (mono.data(), tap.channel == 0 || right == nullptr ? left : right, tap.gain, n);
                        s->add (mono.data(), nullptr, n);
                    };

            if (c.item.track != nullptr) tracks[c.item.track->itemID] = f;
            else                         master = f;
        }

        if (const auto h = Exporter::listen (e, T ("Midiendo el nivel"), rate, tracks, master); h != Exporter::Heard::all)
        {
            r.cancelled = h == Exporter::Heard::cancelled;
            r.failed = ! r.cancelled;
            return false;
        }

        for (size_t i = 0; i < all.size(); ++i) all[i].level = surveys[i]->result();
        return true;
    };

    if (all.empty() || ! measure())
        return r;

    auto reaches = [] (const Channel& a, const Channel& b)
    {
        return a.item.track != nullptr && (b.item.track == nullptr || (a.item.track != b.item.track && Routing::reaches (*a.item.track, *b.item.track)));
    };
    auto wanted = [] (const Channel& c, float slope) { return juce::jlimit (-maxDb, maxDb, c.gain + (c.item.target - c.level) / slope); };

    for (auto& c : all)
    {
        c.out.before = c.bestLevel = c.level;
        c.bestGain = c.gain;
        c.out.silent = c.done = c.level <= -99.0f;

        // Sin plugins de por medio, lo que sube la entrada sube la salida: no hace falta volver a medir
        const auto inserts = TrackHelpers::getInserts (*c.list);
        c.direct = c.item.track != nullptr && Routing::isSourceTrack (*c.item.track) && std::none_of (inserts.begin(), inserts.end(), [] (auto p) { return p->isEnabled(); });
    }

    if (! std::all_of (all.begin(), all.end(), [] (auto& c) { return c.done || c.direct; }))
        for (auto& c : all) c.trial = std::make_unique<Trial> (*c.list);

    // De la fuente al master: un grupo se ajusta cuando ya estan las pistas que le llegan
    for (int round = 0; round < 24; ++round)
    {
        std::vector<Channel*> now;

        for (auto& c : all)
            if (! c.done && std::none_of (all.begin(), all.end(), [&] (auto& o) { return ! o.done && &o != &c && reaches (o, c); }))
                now.push_back (&c);

        bool moved = false;
        auto move = [&moved] (Channel& c, float db)
        {
            if (std::abs (db - c.gain) < 0.001f) return;
            c.gain = db;
            if (c.trial != nullptr) c.trial->set (db);
            moved = true;
        };
        auto finish = [&] (Channel& c) { c.done = true; move (c, c.bestGain); };

        for (auto p : now)
        {
            auto& c = *p;

            if (c.tries == 0)
            {
                c.bestGain = c.firstGain = c.gain;
                c.bestLevel = c.firstLevel = c.level;
            }
            else if (std::abs (c.item.target - c.level) < std::abs (c.item.target - c.bestLevel) - 0.05f)
            {
                c.bestLevel = c.level;
                c.bestGain = c.gain;
            }

            if (c.direct)
            {
                c.bestGain = wanted (c, 1.0f);
                c.bestLevel = c.level + c.bestGain - c.gain;
                finish (c);
                continue;
            }

            const float step = c.gain - c.lastGain, slope = c.tries == 0 || std::abs (step) < 0.05f ? 1.0f : (c.level - c.lastLevel) / step;

            if (slope < 0.1f && std::abs (c.item.target - c.bestLevel) > 0.5f)
            {
                // Un limitador al tope: subir mas la entrada solo aplasta. Se deja donde empieza a tocarlo
                c.bestGain = juce::jlimit (-maxDb, maxDb, c.firstGain + c.bestLevel - c.firstLevel);
                finish (c);
                continue;
            }

            const float next = wanted (c, juce::jlimit (0.1f, 2.0f, slope));

            if (std::abs (c.item.target - c.level) < 0.1f || c.tries >= 5 || std::abs (next - c.gain) < 0.05f)
            {
                finish (c);
                continue;
            }

            c.lastGain = c.gain;
            c.lastLevel = c.level;
            ++c.tries;
            move (c, next);
        }

        if (std::all_of (all.begin(), all.end(), [] (auto& c) { return c.done; }))
            break;

        if (moved && ! measure())
        {
            all.clear();
            return r;
        }
    }

    for (auto& c : all) c.trial.reset();

    e.getUndoManager().beginNewTransaction (T ("Ajustar al objetivo"));

    for (auto& c : all)
    {
        if (! c.out.silent)
        {
            // Dos decimales: lo que se lee es lo que hay
            c.out.gain = std::round (c.bestGain * 100.0f) / 100.0f;
            c.out.after = c.bestLevel;
            c.out.stuck = std::abs (c.item.target - c.bestLevel) > 0.5f;
            set (*c.list, c.out.gain);
        }

        r.items.push_back (c.out);
    }

    return r;
}
} // namespace TrackGain
} // namespace txs
