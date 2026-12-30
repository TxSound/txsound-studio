#include "SessionFormat.h"
#include "ClipFormat.h"
#include "ui/Text.h"
#include <numeric>

using tx::T;

namespace txs::SessionFormat
{

static const juce::Identifier txRate ("txSampleRate"), txBits ("txRecordBits");

bool isStored (const te::Edit& e)       { return e.state.hasProperty (txRate); }

Format of (const te::Edit& e)
{
    Format f { 48000.0, 0 };

    if (isStored (e))
    {
        f.rate = e.state[txRate];
        f.bits = e.state.getProperty (txBits, 24);
    }
    else if (e.engine.getDeviceManager().deviceManager.getCurrentAudioDevice() != nullptr)
    {
        f.rate = e.engine.getDeviceManager().getSampleRate();
    }

    if (f.rate < 8000.0) f.rate = 48000.0;
    return f;
}

void set (te::Edit& e, Format f)
{
    e.state.setProperty (txRate, f.rate, nullptr);
    e.state.setProperty (txBits, f.bits, nullptr);
}

juce::String rateText (double rate)
{
    auto s = juce::String (rate / 1000.0, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return s.replaceCharacter ('.', ',') + " kHz";
}

juce::String describe (Format f)
{
    return rateText (f.rate) + (f.bits <= 0 ? juce::String() : ", " + juce::String (f.bits) + (f.bits == 32 ? " bits flotante" : " bits"));
}

std::optional<Format> of (te::Engine& e, const juce::File& file, double* seconds)
{
    const std::unique_ptr<juce::AudioFormatReader> r (file.existsAsFile() ? te::AudioFileUtils::createReaderFor (e, file) : nullptr);

    if (r == nullptr || r->sampleRate <= 0.0)
        return {};

    if (seconds != nullptr) *seconds = (double) r->lengthInSamples / r->sampleRate;

    const bool plain = file.hasFileExtension ("wav;bwf;w64;rf64;aif;aiff;flac");
    return Format { r->sampleRate, ! plain ? 0 : r->usesFloatingPointData ? 32 : (int) r->bitsPerSample };
}

std::optional<Proposal> propose (te::Engine& e, const juce::Array<juce::File>& files, const std::function<bool()>& stop)
{
    std::map<int, double> plain, packed;            // segundos de cada frecuencia
    std::map<int, int> count;
    Proposal p;
    bool floating = false;

    for (auto& file : files)
    {
        if (stop && stop()) break;              // con lo leido hasta ahora
        double seconds = 0.0;
        const auto f = of (e, file, &seconds);
        if (! f) continue;
        const int rate = juce::roundToInt (f->rate);
        (f->bits > 0 ? plain : packed)[rate] += seconds;
        ++count[rate];
        ++p.read;
        floating = floating || f->bits == 32;
    }

    if (p.read == 0) return {};
    const auto& from = plain.empty() ? packed : plain;
    const auto most = std::max_element (from.begin(), from.end(), [] (auto& a, auto& b) { return a.second < b.second; });
    p.format = { (double) most->first, floating ? 32 : 24 };
    p.different = p.read - count[most->first];
    return p;
}

bool matches (Format file, Format session)
{
    return std::abs (file.rate - session.rate) < 0.5 && (file.bits <= 0 || session.bits <= 0 || file.bits == session.bits);
}

//==============================================================================
namespace
{
/** Cambio de frecuencia con un filtro sinc por fases exactas (L/M). Sin retardo: la muestra 0 sigue siendo la 0. */
struct Resampler
{
    Resampler (int from, int to)
    {
        const int g = std::gcd (from, to);
        up = to / g;
        down = from / g;
        const double ratio = juce::jmin (1.0, (double) to / from);
        half = (int) std::ceil (128.0 / ratio);
        taps = 2 * half;
        const double cutoff = ratio * 0.97, beta = 11.0, i0 = bessel (beta);
        table.resize ((size_t) up * (size_t) taps);

        for (int p = 0; p < up; ++p)
        {
            auto* row = table.data() + (size_t) p * (size_t) taps;
            double sum = 0.0;
            std::vector<double> v ((size_t) taps);

            for (int k = 0; k < taps; ++k)
            {
                const double x = (k - half + 1) - (double) p / up, u = x / half;
                const double a = juce::MathConstants<double>::pi * cutoff * x;
                v[(size_t) k] = (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * (std::abs (u) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - u * u)) / i0);
                sum += v[(size_t) k];
            }

            for (int k = 0; k < taps; ++k)
                row[k] = (float) (v[(size_t) k] / sum);
        }
    }

    static double bessel (double x)
    {
        double s = 1.0, t = 1.0;
        for (int i = 1; i < 60; ++i) { t *= (x / (2.0 * i)) * (x / (2.0 * i)); s += t; if (t < s * 1.0e-16) break; }
        return s;
    }

    float at (const float* in, int phase) const
    {
        const auto* c = table.data() + (size_t) phase * (size_t) taps;
        float s[8] {};
        int k = 0;
        for (; k + 8 <= taps; k += 8)
            for (int j = 0; j < 8; ++j) s[j] += in[k + j] * c[k + j];
        float r = s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + s[7];
        for (; k < taps; ++k) r += in[k] * c[k];
        return r;
    }

    int up = 1, down = 1, half = 0, taps = 0;
    std::vector<float> table;
};
}

juce::Result convert (te::Engine& engine, const juce::File& source, const juce::File& folder, Format wanted, juce::File& result,
                      const std::function<bool (double)>& progress)
{
    std::unique_ptr<juce::AudioFormatReader> r (source.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, source) : nullptr);
    const auto cannotRead = juce::Result::fail (T ("No se puede leer ") + source.getFileName());

    if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate < 1000.0)
        return cannotRead;

    const int from = juce::roundToInt (r->sampleRate), to = juce::roundToInt (wanted.rate), chans = (int) r->numChannels;

    if (from > 0 && to / std::gcd (from, to) > 48000)
        return juce::Result::fail (source.getFileName() + T (": su frecuencia es rara y no se puede convertir. Suena bien sin convertirlo."));

    if (wanted.bits < 32 && r->usesFloatingPointData)
    {
        std::vector<juce::Range<float>> levels ((size_t) chans);
        r->readMaxLevels (0, r->lengthInSamples, levels.data(), chans);
        for (auto& l : levels) if (juce::jmax (l.getEnd(), -l.getStart()) > 1.0f) wanted.bits = 32;
    }

    const auto mark = "TxSound " + juce::String (to) + "/" + juce::String (wanted.bits) + " "
                        + juce::String::toHexString ((source.getFileName() + juce::String (source.getSize()) + juce::String (source.getLastModificationTime().toMilliseconds())).hashCode64());
    const auto name = source.getFileNameWithoutExtension() + "." + juce::String (to / 1000.0, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd (".").replaceCharacter ('.', '_') + "k";
    const auto total = (juce::int64) std::llround ((double) r->lengthInSamples * to / from);

    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, name + "*.wav"))
        if (std::unique_ptr<juce::AudioFormatReader> old (te::AudioFileUtils::createReaderFor (engine, f)); old != nullptr
             && old->lengthInSamples == total && old->metadataValues.getValue (juce::WavAudioFormat::bwavDescription, {}) == mark)
        {
            result = f;
            return juce::Result::ok();
        }

    folder.createDirectory();
    result = folder.getNonexistentChildFile (name, ".wav", false);
    const auto partial = result.getSiblingFile (result.getFileName() + ".parcial");
    partial.deleteFile();
    const auto reference = (juce::int64) std::llround (r->metadataValues.getValue (juce::WavAudioFormat::bwavTimeReference, "0").getDoubleValue() * to / from);
    const auto meta = juce::WavAudioFormat::createBWAVMetadata (mark, "TxSound Studio", {}, juce::Time::getCurrentTime(), reference, {});
    const auto cannotWrite = juce::Result::fail (T ("No se puede escribir en ") + folder.getFullPathName());
    auto stream = partial.createOutputStream();

    if (stream == nullptr)
        return cannotWrite;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), (double) to, (unsigned) chans, wanted.bits, meta, 0));

    if (w == nullptr)
    {
        stream.reset();
        partial.deleteFile();
        return cannotWrite;
    }

    stream.release();
    std::unique_ptr<Resampler> resampler;
    if (from != to) resampler = std::make_unique<Resampler> (from, to);
    constexpr int block = 8192;
    juce::AudioBuffer<float> in, out (chans, block);
    auto problem = juce::Result::ok();

    for (juce::int64 at = 0; at < total && problem.wasOk(); at += block)
    {
        const int num = (int) juce::jmin ((juce::int64) block, total - at);

        if (resampler == nullptr)
        {
            if (! r->read (out.getArrayOfWritePointers(), chans, at, num)) problem = cannotRead;
        }
        else
        {
            const auto first = at * resampler->down / resampler->up - resampler->half + 1;
            const auto last = (at + num - 1) * resampler->down / resampler->up + resampler->half;
            const int need = (int) (last - first + 1);
            in.setSize (chans, need, false, false, true);
            in.clear();

            // Fuera del archivo, silencio
            if (! r->read (in.getArrayOfWritePointers(), chans, first, need)) problem = cannotRead;

            for (int i = 0; i < num; ++i)
            {
                const auto p = (at + i) * resampler->down;
                const auto whole = p / resampler->up;
                const int phase = (int) (p % resampler->up), offset = (int) (whole - resampler->half + 1 - first);
                for (int c = 0; c < chans; ++c) out.setSample (c, i, resampler->at (in.getReadPointer (c, offset), phase));
            }
        }

        if (problem.wasOk() && ! w->writeFromAudioSampleBuffer (out, 0, num))                       problem = cannotWrite;
        if (problem.wasOk() && progress && ! progress ((double) (at + num) / (double) total))       problem = juce::Result::fail ("cancelado");
    }

    if (problem.wasOk() && ! w->flush()) problem = cannotWrite;
    w.reset();
    if (problem.wasOk() && ! partial.moveFileTo (result)) problem = cannotWrite;
    if (problem.failed()) partial.deleteFile();
    return problem;
}

juce::Array<juce::File> different (te::Edit& e, const ClipOps::Clips& clips)
{
    const auto session = of (e);
    juce::Array<juce::File> list;
    std::set<juce::String> seen;

    for (auto c : clips)
        if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
            if (const auto f = ClipFormat::ownFile (*c); seen.insert (f.getFullPathName()).second)
                if (const auto own = of (e.engine, f); own && ! matches (*own, session))
                    list.add (f);

    return list;
}

juce::Result replace (te::Edit& e, const ClipOps::Clips& clips, const std::map<juce::String, juce::File>& copies)
{
    for (auto c : clips)
        if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
        {
            const auto own = ClipFormat::ownFile (*c);

            if (const auto i = copies.find (own.getFullPathName()); i != copies.end())
                if (const auto r = ClipFormat::replaceFile (*c, own, i->second, &e.getUndoManager()); r.failed())
                    return r;
        }

    return juce::Result::ok();
}

} // namespace txs::SessionFormat
