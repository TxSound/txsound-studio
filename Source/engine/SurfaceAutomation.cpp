#include "SurfaceAutomation.h"
#include "TrackGroups.h"

namespace txs
{

te::AudioTrack* SurfaceAutomation::track (int channel) const
{
    return dynamic_cast<te::AudioTrack*> (surface.externalControllerManager.getChannelTrack (bank + channel));
}

te::AudioTrack* SurfaceAutomation::selected() const
{
    auto edit = surface.getEdit();

    if (edit == nullptr)
        return nullptr;

    if (auto sm = surface.getSelectionManager())
        if (auto t = sm->getFirstItemOfType<te::AudioTrack>(); t != nullptr && &t->edit == edit)
            return t;

    if (auto a = Automation::of (*edit))
        return te::findAudioTrackForID (*edit, a->screenTrack);

    return nullptr;
}

void SurfaceAutomation::pressMute (int channel)
{
    if (auto t = track (channel))
        TrackGroups::pressMute (*t);       // con las de su grupo
}

bool SurfaceAutomation::isAutoMuted (int channel) const
{
    auto t = track (channel);
    return t != nullptr && Automation::isAutoMuted (*t);
}

void SurfaceAutomation::pressMode (Automation::Mode m)
{
    if (auto t = selected())
    {
        if (Automation::mode (t->edit, t) == m)
            m = m == Automation::Mode::read ? Automation::Mode::off : Automation::Mode::read;

        Automation::setMode (t->edit, t, m);
    }
}

std::optional<Automation::Mode> SurfaceAutomation::mode() const
{
    if (auto t = selected())
        return Automation::mode (t->edit, t);

    return {};
}

} // namespace txs
