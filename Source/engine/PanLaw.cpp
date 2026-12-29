#include "PanLaw.h"
#include "Routing.h"
#include "TrackHelpers.h"

namespace txs::PanLaw
{
static const juce::Identifier txPanLaw ("txPanLaw");

const std::vector<Choice>& choices()
{
    static const std::vector<Choice> c { { te::PanLawLinear, "0 dB en el centro" }, { te::PanLaw2point5dBCenter, "−2,5 dB" }, { te::PanLaw3dBCenter, "−3 dB" },
                                         { te::PanLaw4point5dBCenter, "−4,5 dB" }, { te::PanLaw6dBCenter, "−6 dB" } };
    return c;
}

bool isStored (const te::Edit& e)       { return e.state.hasProperty (txPanLaw); }

te::PanLaw of (const te::Edit& e)
{
    const int v = e.state.getProperty (txPanLaw, (int) te::PanLawLinear);
    for (auto& c : choices()) if ((int) c.law == v) return c.law;
    return te::PanLawLinear;
}

void applyTo (te::AudioTrack& t, bool monoAudio)
{
    if (! isStored (t.edit)) return;
    if (auto* v = t.getVolumePlugin()) v->setPanLaw (monoAudio ? of (t.edit) : te::PanLawLinear);
}

void set (te::Edit& e, te::PanLaw law)
{
    e.state.setProperty (txPanLaw, (int) law, nullptr);
    for (auto* t : te::getAudioTracks (e)) applyTo (*t, Routing::kind (*t) == Routing::Kind::audio && ! TrackHelpers::isStereo (*t));
}
} // namespace txs::PanLaw
