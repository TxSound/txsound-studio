#include "Reference.h"
#include "Exporter.h"
#include "Monitor.h"
#include "Routing.h"
#include "Solo.h"
#include "TrackGain.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Reference
{
namespace
{
    const juce::Identifier txReference ("txReference"), txMatch ("txRefMatch"),
                           txLufs ("txRefLufs"), txPeak ("txRefPeak"), txWhat ("txRefWhat"), txMix ("txRefMixLufs"), txSlot ("txRefSlot");

    // Los lee el hilo de audio
    std::atomic<int> chosen { -1 };
    std::atomic<float> gains[slots] { 1.0f, 1.0f, 1.0f };
    bool measuring = false;         // hilo de la ventana

    /** De que depende la medida: otro archivo, otro recorte u otro nivel la dejan sin valor. */
    juce::String contents (te::AudioTrack& t)
    {
        juce::String s;

        for (auto c : t.getClips())
        {
            s << c->getCurrentSourceFile().getFullPathName() << c->getPosition().getOffset().inSeconds() << "/" << c->getPosition().getLength().inSeconds();
            if (auto a = dynamic_cast<te::AudioClipBase*> (c)) s << "/" << a->getGainDB();
            s << ";";
        }

        if (auto v = t.getVolumePlugin()) s << v->getVolumeDb() << "/" << v->getPan() << ";";
        for (auto p : t.pluginList.getPlugins()) s << p->getPluginType() << (int) p->isEnabled();
        return juce::String::toHexString (s.hashCode64());
    }

    void updateGains (te::Edit& e)
    {
        for (int i = 0; i < slots; ++i)
            gains[i] = isMatched (e) ? juce::Decibels::decibelsToGain (match (e, i).gain) : 1.0f;
    }
}

juce::String letter (int slot)              { return juce::String::charToString ((juce::juce_wchar) ('A' + slot)); }

int slotOf (const te::AudioTrack& t)
{
    const auto s = t.state[txReference].toString();
    const int i = s.length() == 1 ? (int) s[0] - (int) 'A' : -1;
    return i < slots ? juce::jmax (-1, i) : -1;
}

te::AudioTrack* find (te::Edit& e, int slot)
{
    for (auto t : te::getAudioTracks (e))
        if (slot >= 0 && slotOf (*t) == slot)
            return t;

    return nullptr;
}

int firstFree (te::Edit& e)
{
    for (int i = 0; i < slots; ++i)
        if (find (e, i) == nullptr)
            return i;

    return -1;
}

bool set (te::AudioTrack& t, int slot)
{
    if (slot == slotOf (t))
        return true;

    auto& e = t.edit;
    auto* um = &e.getUndoManager();

    if (slot < 0)
        t.state.removeProperty (txReference, um);
    else
    {
        if (slot >= slots || find (e, slot) != nullptr || ! Routing::isSourceTrack (t) || TrackHelpers::isInstrumentTrack (t))
            return false;

        // Nada de ella puede llegar al master por otro lado
        for (auto s : Routing::getSends (t))
            s->removeFromParent();

        TrackHelpers::setArmed (t, false);
        t.setSolo (false);
        t.setMute (false);
        t.getOutput().setOutputToDefaultDevice (false);
        t.state.setProperty (txReference, letter (slot), um);
    }

    Solo::refresh (e);
    refresh (e);
    return true;
}

te::AudioTrack* add (te::Edit& e, int slot)
{
    if (slot < 0) slot = firstFree (e);
    if (slot < 0 || find (e, slot) != nullptr) return nullptr;

    auto t = TrackHelpers::addAudioTrack (e, true, "Referencia " + letter (slot), juce::Colour (0xffd6a13f));

    if (t != nullptr)
    {
        TrackHelpers::assignInput (*t, nullptr);
        set (*t, slot);
    }

    return t;
}

//==============================================================================
void listen (te::Edit& e, int slot)
{
    updateGains (e);
    chosen = find (e, slot) != nullptr ? slot : -1;
}

int listening()                             { return chosen; }
bool isMeasuring()                          { return measuring; }
bool isMatched (te::Edit& e)                { return (bool) e.state.getProperty (txMatch, true); }

void setMatched (te::Edit& e, bool on)
{
    e.state.setProperty (txMatch, on, nullptr);
    updateGains (e);
}

bool needsMeasure (te::Edit& e, int slot)
{
    auto t = find (e, slot);
    return t != nullptr && ! t->getClips().isEmpty() && (! e.state.hasProperty (txMix) || t->state[txWhat].toString() != contents (*t));
}

bool measure (te::Edit& e, int slot, bool mixToo)
{
    auto t = find (e, slot);
    if (t == nullptr) return false;

    const double rate = 48000.0;

    if (mixToo || ! e.state.hasProperty (txMix))
    {
        LevelSurvey mix (MeterDetector::Kind::momentary, rate);

        if (Exporter::listen (e, T ("Midiendo la mezcla"), rate, {}, [&] (const float* l, const float* r, int n) { mix.add (l, r, n); }) != Exporter::Heard::all)
            return false;

        e.state.setProperty (txMix, mix.result(), nullptr);
    }

    LevelSurvey loudness (MeterDetector::Kind::momentary, rate), peak (MeterDetector::Kind::peak, rate);
    measuring = true;
    Solo::refresh (e);
    const auto heard = Exporter::listen (e, T ("Midiendo la referencia"), rate, { { t->itemID, [&] (const float* l, const float* r, int n) { loudness.add (l, r, n); peak.add (l, r, n); } } }, {});
    measuring = false;
    Solo::refresh (e);

    if (heard != Exporter::Heard::all)
        return false;

    t->state.setProperty (txLufs, loudness.result(), nullptr);
    t->state.setProperty (txPeak, peak.result(), nullptr);
    t->state.setProperty (txWhat, contents (*t), nullptr);
    updateGains (e);
    return true;
}

Match match (te::Edit& e, int slot)
{
    Match m;
    auto t = find (e, slot);

    if (t == nullptr || ! e.state.hasProperty (txMix) || ! t->state.hasProperty (txLufs))
        return m;

    m.measured = true;
    m.mix = e.state[txMix];
    m.reference = t->state[txLufs];
    m.silent = m.mix <= -99.0f || m.reference <= -99.0f;

    if (! m.silent)
    {
        const float wanted = m.mix - m.reference, room = juce::jmax (0.0f, -(float) t->state[txPeak]);
        m.gain = juce::jmin (wanted, room);
        m.limited = wanted > room + 0.05f;
    }

    return m;
}

void refresh (te::Edit& e)
{
    if (auto m = Monitor::of (e))
        m->updateReferences();

    if (find (e, chosen) == nullptr)
        chosen = -1;

    updateGains (e);
}

} // namespace txs::Reference

//==============================================================================
namespace txs
{
const char* ReferencePlugin::xmlTypeName = "txreference";

int ReferencePlugin::slot() const           { return juce::jlimit (0, Reference::slots - 1, (int) state.getProperty (Reference::txSlot, 0)); }

void ReferencePlugin::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    te::Plugin::getChannelNames (ins, outs);
    if (ins != nullptr) { ins->add ("Ref L"); ins->add ("Ref R"); }
}

void ReferencePlugin::initialise (const te::PluginInitialisationInfo& info)
{
    which = slot();
    on.reset (info.sampleRate, 0.03);
    gain.reset (info.sampleRate, 0.05);
    on.setCurrentAndTargetValue (Reference::chosen == which ? 1.0f : 0.0f);
    gain.setCurrentAndTargetValue (Reference::gains[which]);
}

void ReferencePlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& b = *fc.destBuffer;
    const int channels = b.getNumChannels(), start = fc.bufferStartSample, n = fc.bufferNumSamples;
    on.setTargetValue (Reference::chosen == which ? 1.0f : 0.0f);
    gain.setTargetValue (Reference::gains[which]);

    if (! on.isSmoothing() && on.getTargetValue() == 0.0f)          // la mezcla pasa intacta
        gain.skip (n);
    else if (channels >= 2)
        for (int i = 0; i < n; ++i)
        {
            const float o = on.getNextValue(), g = gain.getNextValue();

            for (int c = 0; c < 2; ++c)
            {
                auto s = b.getWritePointer (c, start + i);
                *s = *s * (1.0f - o) + (c + 2 < channels ? b.getSample (c + 2, start + i) * g * o : 0.0f);
            }
        }

    for (int c = 2; c < channels; ++c)
        b.clear (c, start, n);
}

} // namespace txs
