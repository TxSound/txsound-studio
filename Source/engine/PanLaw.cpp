#include "PanLaw.h"
#include "Routing.h"
#include "TrackHelpers.h"

namespace txs::PanLaw
{
static const juce::Identifier txPanLaw ("txPanLaw");

const std::vector<Choice>& choices()
{
    static const std::vector<Choice> c {
        { te::PanLawLinear,          "0 dB en el centro", "Como las sesiones antiguas de Studio: entera en el centro y 6 dB más fuerte a un lado." },
        { te::PanLaw2point5dBCenter, "−2,5 dB",           "Casi como −3 dB, con el centro un poco más presente." },
        { te::PanLaw3dBCenter,       "−3 dB",             "La habitual: al mover una voz de lado a lado suena igual de fuerte." },
        { te::PanLaw4point5dBCenter, "−4,5 dB",           "Término medio entre −3 y −6 dB, como algunas mesas." },
        { te::PanLaw6dBCenter,       "−6 dB",             "Para mezclas que se van a oír en mono: el nivel no cambia al mover la pista." } };
    return c;
}

int indexOf (te::PanLaw law)
{
    for (int i = 0; i < (int) choices().size(); ++i) if (choices()[(size_t) i].law == law) return i;
    return 0;
}

bool isStored (const te::Edit& e)       { return e.state.hasProperty (txPanLaw); }

te::PanLaw of (const te::Edit& e)
{
    const int v = e.state.getProperty (txPanLaw, (int) te::PanLawLinear);
    for (auto& c : choices()) if ((int) c.law == v) return c.law;
    return te::PanLawLinear;
}

bool metersMono (const te::AudioTrack& t)     { return Routing::kind (t) == Routing::Kind::audio && ! TrackHelpers::isStereo (t); }

Tap beforePan (const te::VolumeAndPanPlugin& v)
{
    static const float unity = te::decibelsToVolumeFaderPosition (0.0f);
    float l = 1.0f, r = 1.0f;
    te::getGainsFromVolumeFaderPositionAndPan (unity, v.panParam->getCurrentValue(), v.getPanLaw(), l, r);
    return l >= r ? Tap { 0, 1.0f / juce::jmax (0.1f, l) } : Tap { 1, 1.0f / juce::jmax (0.1f, r) };
}

void install()
{
    te::txsTrackLevels = [] (te::Track& t, float& left, float& right)
    {
        auto* at = dynamic_cast<te::AudioTrack*> (&t);
        if (at == nullptr || ! metersMono (*at)) return;

        if (auto* v = at->getVolumePlugin())
        {
            const auto tap = beforePan (*v);
            left = right = (tap.channel == 0 ? left : right) + juce::Decibels::gainToDecibels (tap.gain);
        }
    };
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
