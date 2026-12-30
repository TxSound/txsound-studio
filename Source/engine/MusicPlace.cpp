#include "MusicPlace.h"
#include "ClipGain.h"
#include "Routing.h"
#include "TrackFamily.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::MusicPlace
{
std::optional<MusicFit::Audio> open (te::Engine& e, const ClipSync::Source& s, const MusicFit::Stop& stop)
{
    std::unique_ptr<juce::AudioFormatReader> r (s.file.existsAsFile() ? te::AudioFileUtils::createReaderFor (e, s.file) : nullptr);
    if (r == nullptr || r->sampleRate <= 0.0 || r->numChannels < 1) return {};
    const auto first = (juce::int64) std::llround (juce::jmax (0.0, s.a) * r->sampleRate), last = juce::jmin ((juce::int64) std::llround (s.b * r->sampleRate), r->lengthInSamples);
    if (last <= first || (double) (last - first) / r->sampleRate > mostMinutes * 60.0) return {};

    MusicFit::Audio a;
    a.rate = r->sampleRate;
    const int chans = juce::jmin (2, (int) r->numChannels), n = (int) (last - first);
    a.samples.setSize (chans, n);
    for (int i = 0; i < n; i += 1 << 18)
    {
        if (stop && stop()) return {};
        r->read (&a.samples, i, juce::jmin (1 << 18, n - i), first + i, true, chans > 1);
    }
    return a;
}

juce::Result put (te::Edit& e, te::AudioClipBase* instead, double at, const juce::String& name, const MusicFit::Audio& audio, const MusicFit::Plan& plan, Placed& placed)
{
    // La musica entera a un archivo de la sesion, con sitio de sobra al final: asi cada clip se puede alargar por los dos lados
    const auto folder = e.editFileRetriever().getParentDirectory().getChildFile ("Audio");
    if (! folder.createDirectory()) return juce::Result::fail (T ("No se puede escribir en la carpeta de la sesión."));
    const auto percent = juce::String (std::abs (plan.stretch - 1.0) * 100.0, 1).replaceCharacter ('.', ',');
    const auto extra = plan.stretch == 1.0 ? juce::String() : (plan.stretch > 1.0 ? " +" : juce::String::fromUTF8 (" −")) + percent + " %";
    const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (name + " a medida"), ".wav", true);
    {
        const auto s = MusicFit::stretched (audio, plan);
        std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (out != nullptr ? juce::WavAudioFormat().createWriterFor (out.get(), audio.rate, (unsigned int) s.getNumChannels(), 32, {}, 0) : nullptr);
        if (w == nullptr) return juce::Result::fail (T ("No se puede escribir en la carpeta de la sesión."));
        out.release();
        juce::AudioBuffer<float> silence (s.getNumChannels(), (int) (2.0 * audio.rate));
        silence.clear();
        const bool ok = w->writeFromAudioSampleBuffer (s, 0, s.getNumSamples()) && w->writeFromAudioSampleBuffer (silence, 0, silence.getNumSamples());
        w.reset();
        if (! ok) { file.deleteFile(); return juce::Result::fail (T ("No hay sitio en el disco.")); }
    }

    auto& um = e.getUndoManager();
    um.beginNewTransaction (T ("Ajustar música a una duración"));
    te::Clip::Ptr old (instead);
    auto* track = instead != nullptr ? dynamic_cast<te::AudioTrack*> (instead->getTrack()) : nullptr;
    const double start = instead != nullptr ? instead->getPosition().getStart().inSeconds() : at;
    const float gain = instead != nullptr ? instead->getGainDB() : 0.0f;
    const auto family = track != nullptr ? track->getName() : T ("Música");

    auto free = [&] (te::AudioTrack& t)
    {
        for (auto* c : t.getClips())
            if (c != instead && c->getPosition().getStart().inSeconds() < start + plan.target - 0.0005 && c->getPosition().getEnd().inSeconds() > start + 0.0005) return false;
        return TrackHelpers::isStereo (t) || audio.samples.getNumChannels() == 1;
    };
    if (track == nullptr || ! free (*track))
    {
        track = nullptr;
        for (auto* t : TrackFamily::of (e, family)) if (track == nullptr && free (*t)) track = t;
        if (track == nullptr)
        {
            track = TrackHelpers::addAudioTrack (e, audio.samples.getNumChannels() > 1, TrackFamily::nextName (e, family));
            if (track == nullptr) { file.deleteFile(); return juce::Result::fail (T ("No se puede crear la pista.")); }
            TrackFamily::settle (*track, family);
        }
        placed.notes.add (T ("No cabía en su sitio: está en la pista «") + track->getName() + T ("»."));
    }
    if (instead != nullptr && ClipGain::hasAny (*instead)) placed.notes.add (T ("La curva de volumen del clip no se ha pasado."));

    const auto list = MusicFit::pieces (audio, plan);
    for (size_t i = 0; i < list.size(); ++i)
    {
        auto& x = list[i];
        const auto s = te::TimePosition::fromSeconds (start + x.at);
        auto c = track->insertWaveClip (name + extra + (list.size() > 1 ? " (" + juce::String ((int) i + 1) + ")" : juce::String()), file,
                                        { { s, s + te::TimeDuration::fromSeconds (x.length) }, te::TimeDuration::fromSeconds (x.from) }, false);
        if (c == nullptr) { um.undoCurrentTransactionOnly(); file.deleteFile(); return juce::Result::fail (T ("No se ha podido crear el clip.")); }
        c->setAutoCrossfade (false);
        c->setGainDB (gain);
        c->setFadeIn (te::TimeDuration::fromSeconds (x.fadeIn));
        c->setFadeOut (te::TimeDuration::fromSeconds (x.fadeOut));
        c->setFadeInType (x.smooth ? te::AudioFadeCurve::convex : te::AudioFadeCurve::linear);
        c->setFadeOutType (i + 1 < list.size() && list[i + 1].smooth ? te::AudioFadeCurve::convex : te::AudioFadeCurve::linear);
        placed.clips.add (c.get());
    }
    if (old != nullptr) old->removeFromParent();
    placed.track = track;
    return juce::Result::ok();
}
} // namespace txs::MusicPlace
