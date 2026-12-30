#include "Listen.h"
#include "Monitor.h"
#include "Solo.h"
#include "TrackHelpers.h"

namespace txs::Listen
{
const juce::Identifier txListen ("txListen"), txListenConnect ("txListenConnect");

bool is (const te::AudioTrack& t)                       { return (bool) t.state.getProperty (txListen, false); }

void set (te::AudioTrack& t, bool on)
{
    if (on == is (t)) return;
    auto* um = &t.edit.getUndoManager();
    if (on) t.state.setProperty (txListen, true, um);
    else    t.state.removeProperty (txListen, um);

    if (auto* m = Monitor::of (t.edit)) m->updateReferences();
    Solo::refresh (t.edit);
    t.edit.restartPlayback();           // sus envios se deciden al montar el grafo
}

bool isSharedByConnect (const te::AudioTrack& t)        { return (bool) t.state.getProperty (txListenConnect, false); }

void setSharedByConnect (te::AudioTrack& t, bool on)
{
    if (on) t.state.setProperty (txListenConnect, true, &t.edit.getUndoManager());
    else    t.state.removeProperty (txListenConnect, &t.edit.getUndoManager());
    if (auto* m = Monitor::of (t.edit)) m->updateReferences();
}

static ListenPlugin* pluginOf (const te::AudioTrack& t)
{
    if (auto* m = Monitor::of (t.edit))
        for (auto p : m->getPlugins())
            if (auto* l = dynamic_cast<ListenPlugin*> (p); l != nullptr && l->getSidechainSourceID() == t.itemID) return l;
    return nullptr;
}

void setHeard (te::AudioTrack& t, bool heard)           { if (auto* p = pluginOf (t)) p->open = heard; }
bool isHeard (const te::AudioTrack& t)                  { auto* p = pluginOf (t); return p != nullptr && p->open; }
} // namespace txs::Listen

//==============================================================================
namespace txs
{
const char* ListenPlugin::xmlTypeName = "txlisten";

void ListenPlugin::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    te::Plugin::getChannelNames (ins, outs);
    if (ins != nullptr) { ins->add ("Escucha L"); ins->add ("Escucha R"); }
}

void ListenPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    gain.reset (info.sampleRate, 0.01);
    gain.setCurrentAndTargetValue (open ? 1.0f : 0.0f);
}

void ListenPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& b = *fc.destBuffer;
    const int channels = b.getNumChannels(), start = fc.bufferStartSample, n = fc.bufferNumSamples;
    gain.setTargetValue (open ? 1.0f : 0.0f);

    if (channels >= 4)
    {
        if (gain.isSmoothing())
            for (int i = 0; i < n; ++i)
            {
                const float g = gain.getNextValue();
                for (int c = 0; c < 2; ++c) *b.getWritePointer (c, start + i) += g * b.getSample (c + 2, start + i);
            }
        else if (gain.getTargetValue() > 0.0f)
            for (int c = 0; c < 2; ++c) b.addFrom (c, start, b, c + 2, start, n);
    }
    else
        gain.skip (n);

    for (int c = 2; c < channels; ++c)
        b.clear (c, start, n);
}
} // namespace txs
