#include "ClipLevel.h"

namespace txs::ClipLevel
{

bool Piece::operator== (const Piece& o) const
{
    return file == o.file && std::abs (start - o.start) < 1.0e-6 && std::abs (end - o.end) < 1.0e-6 && gainDb == o.gainDb && monoAsInMix == o.monoAsInMix
        && std::equal (ranges.begin(), ranges.end(), o.ranges.begin(), o.ranges.end(),
                       [] (auto& a, auto& b) { return a.start == b.start && a.end == b.end && a.db == b.db && a.ramp == b.ramp; });
}

Piece pieceOf (const te::AudioClipBase& c, double a, double b)
{
    const auto p = c.getPosition();
    return { c.getOriginalFile(),
             ClipGain::toSource (c, juce::jmax (a, p.getStart().inSeconds())), ClipGain::toSource (c, juce::jmin (b, p.getEnd().inSeconds())),
             c.getGainDB(), ClipGain::ranges (c) };
}

namespace
{
    /** Lee el archivo con la ganancia del clip aplicada. */
    struct GainReader : juce::AudioFormatReader
    {
        GainReader (juce::AudioFormatReader& r, const Piece& p, std::function<bool()> stop)
            : juce::AudioFormatReader (nullptr, "clip"), source (r), points (ClipGain::toPoints (p.ranges)),
              fixed (juce::Decibels::decibelsToGain (p.gainDb)), shouldStop (std::move (stop))
        {
            sampleRate = r.sampleRate;
            bitsPerSample = 32;
            lengthInSamples = r.lengthInSamples;
            numChannels = r.numChannels;
            usesFloatingPointData = true;
        }

        bool readSamples (int* const* dest, int numDest, int offset, juce::int64 start, int num) override
        {
            if (shouldStop && shouldStop())
                return false;

            buffer.setSize ((int) numChannels, num, false, false, true);
            source.read (&buffer, 0, num, start, true, true);

            for (int c = 0; c < numDest; ++c)
            {
                if (dest[c] == nullptr)
                    continue;

                auto out = reinterpret_cast<float*> (dest[c]) + offset;
                auto in = buffer.getReadPointer (juce::jmin (c, (int) numChannels - 1));

                for (int i = 0; i < num; i += 32)
                {
                    const float g = fixed * (points.empty() ? 1.0f : juce::Decibels::decibelsToGain (ClipGain::interpolate (points, (double) (start + i) / sampleRate)));
                    juce::FloatVectorOperations::copyWithMultiply (out + i, in + i, g, juce::jmin (32, num - i));
                }
            }

            return true;
        }

        juce::AudioFormatReader& source;
        std::vector<ClipGain::Point> points;
        float fixed;
        std::function<bool()> shouldStop;
        juce::AudioBuffer<float> buffer;
    };
}

std::optional<Normalize::Measure> measure (const Piece& p, std::function<bool()> shouldStop)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (p.file));

    if (r == nullptr || p.end <= p.start)
        return {};

    GainReader g (*r, p, shouldStop);
    const auto a = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) std::llround (p.start * r->sampleRate));
    const auto b = juce::jlimit (a, r->lengthInSamples, (juce::int64) std::llround (p.end * r->sampleRate));
    auto m = Normalize::measure (g, a, b - a, p.monoAsInMix);
    return shouldStop && shouldStop() ? std::nullopt : m;
}
} // namespace txs::ClipLevel
