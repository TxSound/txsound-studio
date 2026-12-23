#include "InputMonitor.h"
#include "TrackHelpers.h"
#include "ConnectStation.h"
#include <tracktion_graph/tracktion_graph.h>

namespace txs::InputMonitor
{
namespace
{
const juce::Identifier txMonitor ("txInputMonitor");

bool hasInput (te::AudioTrack& t)       { return ! TrackHelpers::isInstrumentTrack (t) && TrackHelpers::getAssignedInput (t) != nullptr; }

/** Deja pasar la entrada en parada y mientras se graba en esa pista; al reproducir, la cierra. Con una rampa corta, sin chasquidos. */
class Gate final : public te::graph::Node
{
public:
    Gate (std::unique_ptr<Node> in, te::InputDeviceInstance& i, te::AudioTrack& t, te::graph::PlayHead& p, bool alwaysClosed)
        : input (std::move (in)), instance (i), track (&t), playHead (p), closed (alwaysClosed) {}

    te::graph::NodeProperties getNodeProperties() override
    {
        auto p = input->getNodeProperties();
        if (p.nodeID != 0) te::hash_combine (p.nodeID, (size_t) 0x74784d6f);
        return p;
    }

    std::vector<Node*> getDirectInputNodes() override                       { return { input.get() }; }
    bool isReadyToProcess() override                                        { return input->hasProcessed(); }
    void prepareToPlay (const te::graph::PlaybackInitialisationInfo& i) override    { step = (float) (1.0 / juce::jmax (1.0, i.sampleRate * 0.005)); }

    void process (ProcessContext& pc) override
    {
        auto from = input->getProcessedOutput();
        pc.buffers.midi.copyFrom (from.midi);
        const float target = ! closed && (! playHead.isPlaying() || instance.txsRecordingNow (*track)) ? 1.0f : 0.0f;

        if (gain < 0.0f)
            gain = target;              // grafo recien hecho: sin fundido de entrada

        auto to = pc.buffers.audio;
        const auto frames = to.getNumFrames();
        const auto channels = juce::jmin (to.getNumChannels(), from.audio.getNumChannels());

        if (gain == target)
        {
            if (gain > 0.0f)
                for (choc::buffer::ChannelCount c = 0; c < channels; ++c)
                    choc::buffer::add (to.getChannel (c), from.audio.getChannel (c));

            return;
        }

        const float move = target > gain ? step : -step;

        for (choc::buffer::FrameCount f = 0; f < frames; ++f)
        {
            gain = juce::jlimit (0.0f, 1.0f, gain + move);

            for (choc::buffer::ChannelCount c = 0; c < channels; ++c)
                to.getSample (c, f) += gain * from.audio.getSample (c, f);
        }
    }

private:
    std::unique_ptr<Node> input;
    te::InputDeviceInstance& instance;
    te::AudioTrack::Ptr track;
    te::graph::PlayHead& playHead;
    const bool closed;
    float gain = -1.0f, step = 0.004f;
};
} // namespace

Mode mode (const te::AudioTrack& t)
{
    const auto v = t.state[txMonitor].toString();
    return v == "input" ? Mode::input : v == "off" ? Mode::off : Mode::automatic;
}

void setMode (te::AudioTrack& t, Mode m)
{
    if (m == mode (t))
        return;

    if (m == Mode::automatic) t.state.removeProperty (txMonitor, nullptr);
    else                      t.state.setProperty (txMonitor, m == Mode::input ? "input" : "off", nullptr);

    t.edit.restartPlayback();
}

bool isHeard (te::AudioTrack& t)
{
    if (! hasInput (t))
        return false;

    switch (mode (t))
    {
        case Mode::input:       return true;
        case Mode::off:         return false;
        case Mode::automatic:   break;
    }

    // La Locucion esta al otro lado de la linea: entre toma y toma se la oye aunque la pista no este armada
    if (! TrackHelpers::isArmed (t) && ! ConnectStation::hasVoice (t))
        return false;

    if (! t.edit.getTransport().isPlaying())
        return true;

    for (auto in : t.edit.getAllInputDevices())
        if (in->txsRecordingNow (t))
            return true;

    return false;
}

void install()
{
    // 0: lo que diga el dispositivo. 1: armada. 2: siempre, sin los clips. 3: nunca
    te::txsInputMonitor = [] (const te::Track& track) -> int
    {
        auto t = dynamic_cast<te::AudioTrack*> (const_cast<te::Track*> (&track));

        if (t == nullptr || TrackHelpers::isInstrumentTrack (*t))
            return 0;

        switch (mode (*t))
        {
            case Mode::input:       return hasInput (*t) ? 2 : 1;
            case Mode::off:         return 3;
            case Mode::automatic:   break;
        }

        return 1;
    };

    te::txsLiveInputTap = [] (te::InputDeviceInstance& in, te::AudioTrack& t, te::graph::PlayHead& p, std::unique_ptr<te::graph::Node> n)
    {
        // La voz de Connect no entra en la mezcla, que es lo que oye ella: ConnectStation la lleva directa a los monitores
        const bool direct = ConnectStation::isVoice (in.getInputDevice());

        if (n != nullptr && (direct || mode (t) == Mode::automatic) && ! TrackHelpers::isInstrumentTrack (t))
            n = std::make_unique<Gate> (std::move (n), in, t, p, direct);

        return n;
    };
}
} // namespace txs::InputMonitor
