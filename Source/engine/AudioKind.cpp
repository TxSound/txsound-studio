#include "AudioKind.h"
#include <juce_dsp/juce_dsp.h>

namespace txs
{

namespace
{
constexpr double workRate = 16000.0;        // basta para todo esto, y es rapido
constexpr int hop = 320, order = 10, size = 1 << order;     // 20 ms y 64 ms

/** Un tramo, en mono y a 16 kHz (media de las muestras que caen en cada una: sin aliasing apreciable para medir). */
std::vector<float> load (juce::AudioFormatReader& r, double start, double length)
{
    const auto from = (juce::int64) (start * r.sampleRate);
    const int n = (int) juce::jmin ((juce::int64) (length * r.sampleRate), r.lengthInSamples - from);

    if (n <= 0)
        return {};

    juce::AudioBuffer<float> b ((int) r.numChannels, n);
    r.read (b.getArrayOfWritePointers(), b.getNumChannels(), from, n);

    // Los dos canales por separado no se suman: en contrafase se anularian. Manda el que mas suena
    int best = 0;
    for (int c = 1; c < b.getNumChannels(); ++c)
        if (b.getRMSLevel (c, 0, n) > b.getRMSLevel (best, 0, n) * 1.05f) best = c;

    const double step = r.sampleRate / workRate;
    std::vector<float> out ((size_t) (n / step));
    auto* s = b.getReadPointer (best);

    for (size_t i = 0; i < out.size(); ++i)
    {
        const int a = (int) (i * step), z = juce::jmin (n, juce::jmax (a + 1, (int) ((i + 1) * step)));
        float sum = 0.0f;
        for (int k = a; k < z; ++k) sum += s[k];
        out[i] = sum / (float) (z - a);
    }

    return out;
}

/** Tono de voz en ese punto (60 a 420 Hz), en Hz; 0 si no hay uno claro. */
float pitchAt (const float* s, int n)
{
    constexpr int shortest = (int) (workRate / 420.0), longest = (int) (workRate / 60.0);
    const int window = n - longest;
    if (window < 200) return 0.0f;

    double own = 1.0e-9;
    for (int i = 0; i < window; i += 2) own += s[i] * s[i];

    std::vector<double> value ((size_t) longest + 1, 0.0);
    double top = 0.0;

    for (int lag = shortest; lag <= longest; ++lag)
    {
        double cross = 0.0, other = 1.0e-9;
        for (int i = 0; i < window; i += 2) { cross += s[i] * s[i + lag]; other += s[i + lag] * s[i + lag]; }
        value[(size_t) lag] = cross / std::sqrt (own * other);
        top = juce::jmax (top, value[(size_t) lag]);
    }

    if (top < 0.6) return 0.0f;

    // El primero casi tan bueno como el mejor: si no, sale una octava por debajo
    for (int lag = shortest + 1; lag < longest; ++lag)
        if (value[(size_t) lag] > top * 0.92 && value[(size_t) lag] >= value[(size_t) lag - 1] && value[(size_t) lag] >= value[(size_t) lag + 1])
            return (float) (workRate / lag);

    return 0.0f;
}
} // namespace

AudioFeatures listenTo (juce::AudioFormatReader& reader, double start, double length, const std::function<bool()>& shouldStop)
{
    AudioFeatures f;
    if (reader.sampleRate <= 0.0 || length <= 0.0) return f;
    start = juce::jmax (0.0, start);
    length = juce::jmin (length, reader.lengthInSamples / reader.sampleRate - start);
    if (length <= 0.02) return f;

    // Hasta 24 s, en tres trozos de 8: un clip largo puede empezar en silencio
    std::vector<std::vector<float>> parts;
    if (length <= 24.0) parts.push_back (load (reader, start, length));
    else for (int i = 0; i < 3; ++i) parts.push_back (load (reader, start + (length - 8.0) * i / 2.0, 8.0));

    juce::dsp::FFT fft (order);
    std::vector<float> window ((size_t) size), work ((size_t) size * 2);
    juce::dsp::WindowingFunction<float>::fillWindowingTables (window.data(), (size_t) size, juce::dsp::WindowingFunction<float>::hann, false);

    float loudest = 0.0f;
    for (auto& p : parts)
        for (size_t i = 0; i + hop <= p.size(); i += hop)
        {
            double e = 0.0;
            for (int k = 0; k < hop; ++k) e += p[i + (size_t) k] * p[i + (size_t) k];
            loudest = juce::jmax (loudest, (float) std::sqrt (e / hop));
        }

    f.seconds = juce::jmin (length, 24.0);
    if (loudest < 1.0e-5f) return f;            // silencio

    const float floor = loudest * 0.01f;        // 40 dB por debajo de lo mas fuerte ya no cuenta como sonando
    int frames = 0, active = 0, low = 0, judged = 0, voiced = 0, pitched = 0, compared = 0, spectra = 0;
    double energy = 0.0, bass = 0.0, total = 0.0, flat = 0.0, steady = 0.0, slow = 0.0, all = 0.0;
    std::vector<float> notes;

    for (auto& p : parts)
    {
        if (shouldStop && shouldStop()) return {};

        std::vector<float> level;
        for (size_t i = 0; i + hop <= p.size(); i += hop)
        {
            double e = 0.0;
            for (int k = 0; k < hop; ++k) e += p[i + (size_t) k] * p[i + (size_t) k];
            level.push_back ((float) std::sqrt (e / hop));
        }

        frames += (int) level.size();
        std::vector<std::vector<float>> past;

        for (size_t n = 0; n < level.size(); ++n)
        {
            // Pausas: frente a la media del segundo que lo rodea
            const size_t a = n > 25 ? n - 25 : 0, z = juce::jmin (level.size(), n + 25);
            float mean = 0.0f;
            for (size_t k = a; k < z; ++k) mean += level[k];
            mean /= (float) (z - a);
            if (mean > floor) { ++judged; low += level[n] < 0.4f * mean ? 1 : 0; }

            std::vector<float> bands;

            if (level[n] > floor)
            {
                ++active;
                energy += level[n] * level[n];
                const size_t at = n * hop;

                if (n % 2 == 0 && at + size <= p.size())
                {
                    std::fill (work.begin(), work.end(), 0.0f);
                    for (size_t k = 0; k < (size_t) size; ++k) work[k] = p[at + k] * window[k];
                    fft.performFrequencyOnlyForwardTransform (work.data(), true);

                    // Tercios de octava, desde 60 Hz
                    double logs = 0.0, sum = 1.0e-12;
                    int used = 0;
                    bands.assign (28, 0.0f);

                    for (int k = 2; k < size / 2; ++k)
                    {
                        const double hz = k * workRate / size, e = work[(size_t) k] * work[(size_t) k] + 1.0e-12;
                        if (hz < 90.0) bass += e;
                        total += e;
                        if (hz > 150.0 && hz < 7000.0) { logs += std::log (e); sum += e; ++used; }
                        const int band = (int) (3.0 * std::log2 (hz / 30.0));
                        if (juce::isPositiveAndBelow (band, 28)) bands[(size_t) band] += (float) e;
                    }

                    flat += std::exp (logs / used) / (sum / used);
                    ++spectra;

                    float norm = 1.0e-9f;
                    for (auto& b : bands) { b = std::sqrt (b); norm += b * b; }
                    for (auto& b : bands) b /= std::sqrt (norm);

                    ++pitched;
                    if (const float hz = pitchAt (p.data() + at, size); hz > 0.0f)
                    {
                        ++voiced;
                        notes.push_back (12.0f * std::log2 (hz / 100.0f));
                    }
                }
            }

            if (n % 2 == 0)
            {
                if (! bands.empty() && past.size() >= 6 && ! past[past.size() - 6].empty())
                {
                    float same = 0.0f;
                    for (size_t b = 0; b < bands.size(); ++b) same += bands[b] * past[past.size() - 6][b];
                    steady += same;
                    ++compared;
                }
                past.push_back (std::move (bands));
            }
        }

        // Cuanto se mueve el nivel y a que ritmo: bandas de 0,5 a 2, de 2 a 8 y de 8 a 20 veces por segundo
        if (level.size() >= 50)
        {
            float mean = 0.0f;
            for (float v : level) mean += v;
            mean /= (float) level.size();

            for (double hz = 0.5; hz <= 20.0; hz += 0.5)
            {
                double re = 0.0, im = 0.0;
                for (size_t n = 0; n < level.size(); ++n)
                {
                    const double x = juce::MathConstants<double>::twoPi * hz * (double) n * hop / workRate;
                    re += (level[n] - mean) * std::cos (x);
                    im += (level[n] - mean) * std::sin (x);
                }
                const double e = re * re + im * im;
                all += e;
                if (hz >= 2.0 && hz <= 8.0) slow += e;
            }
        }
    }

    f.active = (float) active / (float) juce::jmax (1, frames);
    f.level = juce::Decibels::gainToDecibels ((float) std::sqrt (energy / juce::jmax (1, active)), -100.0f);
    f.pauses = (float) low / (float) juce::jmax (1, judged);
    f.syllables = all > 0.0 ? (float) (slow / all) : 0.0f;
    f.voiced = (float) voiced / (float) juce::jmax (1, pitched);
    f.bass = total > 0.0 ? (float) (bass / total) : 0.0f;
    f.flat = (float) (flat / juce::jmax (1, spectra));
    f.steady = (float) (steady / juce::jmax (1, compared));

    if (notes.size() > 4)
    {
        // Entre el 10 y el 90 %: los saltos de octava sueltos no cuentan
        std::sort (notes.begin(), notes.end());
        f.glide = notes[notes.size() * 9 / 10] - notes[notes.size() / 10];
    }

    return f;
}

AudioKind kindOf (const AudioFeatures& f)
{
    if (f.seconds < 0.05 || f.level < -90.0f)
        return AudioKind::unknown;

    // La voz: tono que se mueve, pausas y silabas, sin graves
    float voice = 0.0f;
    voice += juce::jlimit (0.0f, 1.0f, (f.voiced - 0.15f) / 0.3f) * 1.2f;
    voice += juce::jlimit (0.0f, 1.0f, (f.glide - 1.0f) / 2.5f) * (f.glide < 16.0f ? 0.8f : 0.3f);
    voice += juce::jlimit (0.0f, 1.0f, (f.pauses - 0.08f) / 0.17f) * 1.0f;
    voice += juce::jlimit (0.0f, 1.0f, (f.syllables - 0.25f) / 0.3f) * 0.8f;
    voice -= juce::jlimit (0.0f, 1.0f, (f.bass - 0.06f) / 0.2f) * 1.5f;
    voice -= juce::jlimit (0.0f, 1.0f, (f.steady - 0.68f) / 0.14f) * 1.3f;     // el timbre de una voz cambia con cada silaba
    voice -= juce::jlimit (0.0f, 1.0f, (0.014f - f.flat) / 0.01f) * 1.5f;       // y siempre lleva aire: una campana o un pitido, no
    voice -= juce::jlimit (0.0f, 1.0f, (f.flat - 0.35f) / 0.2f) * 1.5f;

    if (voice >= 2.0f && f.seconds >= 0.35)
        return AudioKind::voice;

    // La musica: suena casi siempre, con notas que se sostienen. Un golpe o una rafaga corta es un efecto
    float music = 0.0f;
    music += juce::jlimit (0.0f, 1.0f, (f.active - 0.6f) / 0.3f);
    music += juce::jlimit (0.0f, 1.0f, (f.steady - 0.7f) / 0.2f);
    music += juce::jlimit (0.0f, 1.0f, (0.25f - f.flat) / 0.2f);
    music += juce::jlimit (0.0f, 1.0f, ((float) f.seconds - 3.0f) / 5.0f);
    music -= juce::jlimit (0.0f, 1.0f, (f.flat - 0.15f) / 0.15f);               // un ambiente tambien suena siempre, pero es ruido
    return music >= 2.6f && f.seconds >= 4.0 ? AudioKind::music : AudioKind::effect;
}

} // namespace txs
