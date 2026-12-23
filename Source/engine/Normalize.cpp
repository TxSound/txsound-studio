#include "Normalize.h"
#include "dsp/Loudness.h"
#include "ui/Text.h"

namespace txs::Normalize
{
using tx::T;

float defaultTarget (Mode m)
{
    switch (m)
    {
        case Mode::peak:  return -1.0f;
        case Mode::rms:   return -20.0f;
        case Mode::lufs:  return -23.0f;
    }

    return -1.0f;
}

juce::String unitOf (Mode m)   { return m == Mode::lufs ? "LUFS" : "dBFS"; }

juce::String nameOf (Mode m)
{
    switch (m)
    {
        case Mode::peak:  return T ("Pico");
        case Mode::rms:   return "RMS";
        case Mode::lufs:  return T ("Sonoridad integrada (LUFS)");
    }

    return {};
}

std::optional<Measure> measure (juce::AudioFormatReader& reader, juce::int64 start, juce::int64 num, bool mix)
{
    const int channels = (int) reader.numChannels;

    if (channels <= 0 || num <= 0)
        return std::nullopt;

    tx::LoudnessMeter meter;
    // Como en la mezcla: un mono suena por los dos lados y mide como dos canales iguales (3 dB mas que el archivo)
    const bool twice = mix && channels == 1;
    const int sides = twice ? 2 : channels;
    meter.prepare (reader.sampleRate, sides);

    constexpr int block = 8192;
    juce::AudioBuffer<float> buf (channels, block);
    float peak = 0.0f;
    double sumSquares = 0.0;
    juce::int64 counted = 0;

    for (juce::int64 p = start; p < start + num; p += block)
    {
        const int n = (int) juce::jmin ((juce::int64) block, start + num - p);
        reader.read (&buf, 0, n, p, true, true);

        for (int ch = 0; ch < channels; ++ch)
        {
            peak = juce::jmax (peak, buf.getMagnitude (ch, 0, n));
            auto* d = buf.getReadPointer (ch);

            for (int i = 0; i < n; ++i)
                sumSquares += (double) d[i] * d[i];
        }

        counted += n;
        const float* const both[] = { buf.getReadPointer (0), buf.getReadPointer (0) };
        meter.process (twice ? both : buf.getArrayOfReadPointers(), sides, n);
    }

    Measure m;
    m.peakDb = peak > 0.0f ? juce::Decibels::gainToDecibels (peak) : -100.0f;
    const double meanSquare = sumSquares / (double) (counted * channels);
    m.rmsDb = meanSquare > 1.0e-12 ? (float) (10.0 * std::log10 (meanSquare)) : -100.0f;
    m.lufs = meter.getIntegrated();
    return m;
}

float valueFor (const Measure& m, Mode mode)
{
    switch (mode)
    {
        case Mode::peak:  return m.peakDb;
        case Mode::rms:   return m.rmsDb;
        case Mode::lufs:  return m.lufs;
    }

    return -100.0f;
}

std::optional<float> gainFor (const Measure& m, const Settings& s)
{
    const float v = valueFor (m, s.mode);

    if (v <= -69.0f)   // silencio (o demasiado corto para medir la sonoridad)
        return std::nullopt;

    return s.target - v;
}

Settings load (juce::PropertiesFile& p)
{
    Settings s;
    const auto m = p.getValue ("txNormalizeMode", "peak");
    s.mode = m == "rms" ? Mode::rms : m == "lufs" ? Mode::lufs : Mode::peak;
    s.target = (float) p.getDoubleValue ("txNormalizeTarget", defaultTarget (s.mode));
    return s;
}

void save (juce::PropertiesFile& p, const Settings& s)
{
    p.setValue ("txNormalizeMode", s.mode == Mode::rms ? "rms" : s.mode == Mode::lufs ? "lufs" : "peak");
    p.setValue ("txNormalizeTarget", s.target);
}

void loadMono (juce::PropertiesFile& p)                  { monoAsInMix = p.getValue ("txMonoLoudness", "file") == "mix"; }
void saveMono (juce::PropertiesFile& p, bool asInMix)
{
    monoAsInMix = asInMix;
    p.setValue ("txMonoLoudness", asInMix ? "mix" : "file");
}
} // namespace txs::Normalize
