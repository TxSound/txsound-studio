#include "PreRecord.h"
#include "ClipGain.h"
#include "SessionTimecode.h"
#include "ui/Text.h"

using tx::T;

namespace txs::PreRecord
{
namespace
{
const juce::Identifier fileId ("txBefore"), sourceId ("txBeforeOf"), overlapId ("txBeforeOverlap"), secondsId ("txBeforeSeconds");
using Reader = std::unique_ptr<juce::AudioFormatReader>;

Reader open (te::Engine& e, const juce::File& f)
{
    return Reader (f.existsAsFile() ? te::AudioFileUtils::createReaderFor (e, f) : nullptr);
}

juce::String pathOf (te::Edit& e, const juce::File& f)
{
    juce::ValueTree v ("REF");
    te::SourceFileReference (e, v, te::IDs::source).setToDirectFileReference (f, e.editFileRetriever().existsAsFile());
    return v[te::IDs::source].toString();
}

/** Escribe un WAV con otro nombre hasta que esta entero. */
bool write (const juce::File& dest, double rate, int channels, int bits, std::optional<double> origin,
            const std::function<bool (juce::AudioFormatWriter&)>& fill)
{
    const auto partial = dest.getSiblingFile (dest.getFileName() + ".parcial");
    partial.deleteFile();
    bool ok = false;

    if (auto out = partial.createOutputStream())
    {
        juce::WavAudioFormat wav;
        const auto meta = juce::WavAudioFormat::createBWAVMetadata ({}, "TxSound Studio", {}, juce::Time::getCurrentTime(),
                                                                    juce::jmax ((juce::int64) 0, (juce::int64) std::llround (origin.value_or (0.0) * rate)), {});

        if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (out.get(), rate, (unsigned int) channels, bits, meta, 0) })
        {
            out.release();
            ok = fill (*w) && w->flush();
        }
    }

    if (ok && partial.moveFileTo (dest))
        return true;

    partial.deleteFile();
    return false;
}

void forget (te::Clip& c)
{
    for (auto& id : { fileId, sourceId, overlapId, secondsId })
        c.state.removeProperty (id, &c.edit.getUndoManager());
}

const char* const settingKey = "txSecondsBefore";
}

int seconds (te::Engine& e)
{
    return juce::jlimit (1, maxSeconds, e.getPropertyStorage().getPropertiesFile().getIntValue (settingKey, maxSeconds));
}

void setSeconds (te::Engine& e, int s)
{
    e.getPropertyStorage().getPropertiesFile().setValue (settingKey, juce::jlimit (1, maxSeconds, s));
    te::txsBeforeMaxSeconds = seconds (e);
}

bool keep (te::WaveAudioClip& c, const juce::AudioBuffer<float>& audio, int overlap, double rate)
{
    const auto source = c.state[te::IDs::source].toString();
    const auto recorded = te::SourceFileReference::findFileFromString (c.edit, source);
    const double length = (audio.getNumSamples() - overlap) / juce::jmax (1.0, rate);
    const auto take = open (c.edit.engine, recorded);

    if (take == nullptr || length < 0.05 || take->sampleRate != rate || (int) take->numChannels != audio.getNumChannels())
        return false;

    const auto dest = recorded.getSiblingFile (recorded.getFileNameWithoutExtension() + T (" (antes).wav")).getNonexistentSibling (false);
    const auto origin = SessionTc::fileOriginSeconds (recorded);

    if (! write (dest, rate, audio.getNumChannels(), take->usesFloatingPointData || take->bitsPerSample > 24 ? 32 : 24,
                 origin ? std::optional<double> (*origin - length) : std::nullopt,
                 [&] (juce::AudioFormatWriter& w) { return w.writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()); }))
        return false;

    auto* um = &c.edit.getUndoManager();
    c.state.setProperty (fileId, pathOf (c.edit, dest), um);
    c.state.setProperty (sourceId, source, um);
    c.state.setProperty (overlapId, overlap, um);
    c.state.setProperty (secondsId, length, um);
    return true;
}

double seconds (const te::Clip& c)
{
    const auto& s = c.state;

    // Con otro archivo (reparado, otra toma, pasado a mono...) o a otra velocidad, lo de antes ya no encaja
    if (! s.hasProperty (fileId) || s[sourceId].toString() != s[te::IDs::source].toString())
        return 0.0;

    if (auto a = dynamic_cast<const te::AudioClipBase*> (&c); a == nullptr || a->getSpeedRatio() != 1.0 || a->isLooping() || a->getIsReversed())
        return 0.0;

    return s[secondsId];
}

double reveal (te::WaveAudioClip& c)
{
    const double length = seconds (c);

    if (length <= 0.0)
        return 0.0;

    auto& engine = c.edit.engine;
    const auto recorded = te::SourceFileReference::findFileFromString (c.edit, c.state[sourceId].toString());
    const auto before = te::SourceFileReference::findFileFromString (c.edit, c.state[fileId].toString());
    const int overlap = c.state[overlapId];
    auto a = open (engine, before), b = open (engine, recorded);

    if (a == nullptr || b == nullptr || a->numChannels != b->numChannels || a->sampleRate != b->sampleRate || overlap > b->lengthInSamples)
        return 0.0;

    // Otro clip de la misma grabacion puede haberlo hecho ya
    const auto total = a->lengthInSamples + b->lengthInSamples - overlap;
    auto dest = recorded.getSiblingFile (recorded.getFileNameWithoutExtension() + T (" (con lo de antes).wav"));

    if (auto old = open (engine, dest); old == nullptr || old->lengthInSamples != total)
    {
        dest = dest.getNonexistentSibling (false);
        const auto origin = SessionTc::fileOriginSeconds (recorded);

        if (! write (dest, b->sampleRate, (int) b->numChannels, b->usesFloatingPointData || b->bitsPerSample > 24 ? 32 : 24,
                     origin ? std::optional<double> (*origin - length) : std::nullopt,
                     [&] (juce::AudioFormatWriter& w)
                     {
                         return w.writeFromAudioReader (*a, 0, a->lengthInSamples) && w.writeFromAudioReader (*b, overlap, b->lengthInSamples - overlap);
                     }))
            return 0.0;
    }

    // La linea de ganancia va con el tiempo del archivo: se desplaza lo mismo que el audio
    auto ranges = ClipGain::ranges (c);
    const auto pos = c.getPosition();

    for (auto& r : ranges)
    {
        r.start += length;
        r.end += length;
    }

    c.state.setProperty (te::IDs::source, pathOf (c.edit, dest), &c.edit.getUndoManager());
    c.setPosition ({ pos.time, pos.offset + te::TimeDuration::fromSeconds (length) });

    if (! ranges.empty())
        ClipGain::setRanges (c, ranges);

    forget (c);
    return length;
}

} // namespace txs::PreRecord
