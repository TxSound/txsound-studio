#include "SpeechSegments.h"

namespace txs::Speech
{

std::vector<float> envelope (juce::AudioFormatReader& r, const std::function<bool()>& shouldStop)
{
    std::vector<float> env;
    if (r.sampleRate <= 0.0)
        return env;

    // El paso no siempre es un numero entero de muestras (220,5 a 44,1 kHz): redondearlo desplazaba las palabras 0,14 s por minuto
    const double hop = r.sampleRate * hopSeconds;
    const int hopsPerBlock = 512, chans = juce::jlimit (1, 2, (int) r.numChannels);
    auto edge = [hop] (juce::int64 h) { return (juce::int64) std::llround ((double) h * hop); };
    juce::AudioBuffer<float> b (chans, (int) std::ceil (hop * hopsPerBlock) + 2);

    for (juce::int64 first = 0; edge (first) < r.lengthInSamples; first += hopsPerBlock)
    {
        if (shouldStop && shouldStop())
            return {};

        const auto pos = edge (first);
        b.clear();
        r.read (&b, 0, (int) juce::jmin ((juce::int64) b.getNumSamples(), r.lengthInSamples - pos), pos, true, chans > 1);

        for (juce::int64 h = first; h < first + hopsPerBlock && edge (h) < r.lengthInSamples; ++h)
        {
            float sum = 0.0f;

            for (int c = 0; c < chans; ++c)
            {
                const float v = b.getRMSLevel (c, (int) (edge (h) - pos), (int) (edge (h + 1) - edge (h)));
                sum += v * v;
            }

            env.push_back (juce::Decibels::gainToDecibels (std::sqrt (sum / (float) chans), -100.0f));
        }
    }

    return env;
}

static std::vector<float> smooth (const std::vector<float>& v, int radius)
{
    std::vector<float> r (v.size());

    for (int i = 0; i < (int) v.size(); ++i)
    {
        float s = 0.0f;
        int n = 0;

        for (int k = juce::jmax (0, i - radius); k <= juce::jmin ((int) v.size() - 1, i + radius); ++k) { s += v[(size_t) k]; ++n; }

        r[(size_t) i] = s / (float) n;
    }

    return r;
}

/** Parte [a, b) por los valles que bajan al menos dip dB de los dos picos que los rodean. */
static void splitAtDips (const std::vector<float>& e, int a, int b, float dip, int minLength, std::vector<std::pair<int, int>>& out)
{
    int start = a, valley = a;
    float peak = e[(size_t) a], low = peak;
    bool falling = false;

    for (int i = a; i < b; ++i)
    {
        const float v = e[(size_t) i];

        if (! falling)
        {
            if (v > peak) peak = v;

            if (peak - v >= dip) { falling = true; low = v; valley = i; }
        }
        else if (v < low)
        {
            low = v;
            valley = i;
        }
        else if (v - low >= dip)
        {
            if (valley - start >= minLength && b - valley >= minLength)
            {
                out.push_back ({ start, valley });
                start = valley;
            }

            peak = v;
            falling = false;
        }
    }

    out.push_back ({ start, b });
}

Analysis analyse (const std::vector<float>& raw)
{
    Analysis r;

    if (raw.size() < 10)
        return r;

    const auto e = smooth (raw, 2);         // 25 ms
    auto sorted = e;
    std::sort (sorted.begin(), sorted.end());
    const float floorDb = juce::jmax (-80.0f, sorted[sorted.size() / 10]), loud = sorted[sorted.size() * 95 / 100];

    if (loud < -65.0f)
        return r;                           // silencio

    // Umbral de voz: por encima del ruido de fondo y como mucho 35 dB por debajo de lo alto
    const float on = juce::jlimit (loud - 35.0f, loud - 12.0f, floorDb + 10.0f), off = on - 4.0f;
    const int minGap = 10, minWord = 8;     // 50 ms de pausa, 40 ms de voz

    std::vector<std::pair<int, int>> runs;
    int start = -1;

    for (int i = 0; i < (int) e.size(); ++i)
    {
        if (start < 0 && e[(size_t) i] >= on)            start = i;
        else if (start >= 0 && e[(size_t) i] < off)      { runs.push_back ({ start, i }); start = -1; }
    }

    if (start >= 0)
        runs.push_back ({ start, (int) e.size() });

    std::vector<std::pair<int, int>> joined;

    for (auto& run : runs)
    {
        if (! joined.empty() && run.first - joined.back().second < minGap)  joined.back().second = run.second;
        else                                                                 joined.push_back (run);
    }

    auto add = [] (std::vector<Segment>& v, int a, int b) { v.push_back ({ a * hopSeconds, b * hopSeconds }); };

    for (auto& run : joined)
    {
        if (run.second - run.first < minWord)
            continue;

        std::vector<std::pair<int, int>> words;
        splitAtDips (e, run.first, run.second, 12.0f, 16, words);

        for (auto& w : words)
        {
            add (r.words, w.first, w.second);
            std::vector<std::pair<int, int>> syl;
            splitAtDips (e, w.first, w.second, 3.5f, 14, syl);

            for (auto& s : syl)
                add (r.syllables, s.first, s.second);
        }
    }

    return r;
}

const Segment* find (const std::vector<Segment>& v, double t)
{
    auto i = std::upper_bound (v.begin(), v.end(), t, [] (double x, const Segment& s) { return x < s.start; });

    if (i == v.begin())
        return nullptr;

    --i;
    return t < i->end ? &*i : nullptr;
}

} // namespace txs::Speech
