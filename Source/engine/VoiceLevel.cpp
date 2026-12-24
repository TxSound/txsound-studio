#include "VoiceLevel.h"
#include "ui/Text.h"
#include "Normalize.h"
#include "KWeighting.h"

namespace txs::VoiceLevel
{
using tx::T;
namespace
{
    constexpr double hop = Speech::hopSeconds;
    constexpr double phraseGap = 0.35;              // una pausa mas larga separa frases

    /** El mismo criterio que Normalizar: un mono, como el archivo o como suena en la mezcla. */
    double weight (const Audio& a)                  { return a.mono && Normalize::monoAsInMix ? 2.0 : 1.0; }

    float loudness (double energy)                  { return energy > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (energy)) : -100.0f; }
    float gain (float db)                           { return juce::Decibels::decibelsToGain (db, -100.0f); }

    /** Pasa banda de dos polos por lado. */
    struct Band
    {
        Band (double sr, double low, double high) : a (coef (sr, low)), b (coef (sr, high)) {}
        static double coef (double sr, double f)    { return 1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (f, sr * 0.45) / sr); }
        double run (double x)
        {
            l1 += a * (x - l1);  const double h1 = x - l1;
            l2 += a * (h1 - l2); const double h2 = h1 - l2;
            u1 += b * (h2 - u1);
            u2 += b * (u1 - u2);
            return u2;
        }
        double a, b, l1 = 0, l2 = 0, u1 = 0, u2 = 0;
    };

    /** Por hops: nivel, cuanto hay de tono y reparto del espectro. */
    struct Features { std::vector<float> level, periodic, high, middle; };

    /** Mayor correlacion de la senal consigo misma con un periodo de voz (70 a 400 Hz). Ruido: baja. Vocal: casi 1. */
    float periodicity (const std::vector<float>& x, int centre, double sr)
    {
        const int window = (int) (sr * 0.040), minLag = (int) (sr / 400.0), maxLag = (int) (sr / 70.0);
        const int from = centre - (window + maxLag) / 2;

        if (from < 0 || from + window + maxLag >= (int) x.size())
            return 0.0f;

        auto* p = x.data() + from;
        double e0 = 0.0, e1 = 0.0;
        for (int i = 0; i < window; ++i) { e0 += p[i] * p[i]; e1 += p[i + minLag] * p[i + minLag]; }

        if (e0 < 1.0e-12)
            return 0.0f;

        double best = 0.0;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double s = 0.0;
            for (int i = 0; i < window; ++i) s += p[i] * p[i + lag];
            best = juce::jmax (best, s / std::sqrt (e0 * juce::jmax (1.0e-12, e1)));
            e1 += p[lag + window] * p[lag + window] - p[lag] * p[lag];
        }

        return (float) best;
    }

    float percentile (std::vector<float> v, double p)
    {
        if (v.empty()) return -100.0f;
        auto n = v.begin() + (std::ptrdiff_t) juce::jlimit (0.0, (double) v.size() - 1.0, p * (double) (v.size() - 1));
        std::nth_element (v.begin(), n, v.end());
        return *n;
    }

    /** Respiraciones: ruido sin tono, de 0,15 a 0,8 s, por debajo de la voz, con un hueco antes y pegado a una frase. */
    std::vector<Speech::Segment> findBreaths (const Features& f, const std::vector<Speech::Segment>& words)
    {
        std::vector<Speech::Segment> found;
        const int n = (int) f.level.size();
        std::vector<float> loud, voiced;

        for (auto& w : words)
            for (int i = (int) (w.start / hop); i < juce::jmin (n, (int) (w.end / hop)); ++i)
                if (f.periodic[(size_t) i] > 0.6f)
                    loud.push_back (f.level[(size_t) i]);

        if (loud.size() < 20)
            return found;

        const float voice = percentile (loud, 0.5), floorDb = juce::jmax (-85.0f, percentile (f.level, 0.05));
        auto isVoice = [&] (int i) { return f.periodic[(size_t) i] > 0.55f && f.level[(size_t) i] > voice - 25.0f; };
        auto isNoise = [&] (int i)
        {
            const auto k = (size_t) i;
            return f.level[k] > floorDb + 5.0f && f.level[k] < voice - 6.0f && f.periodic[k] < 0.5f && f.high[k] < 0.7f && f.middle[k] > 0.12f;
        };

        for (int i = 0; i < n;)
        {
            if (! isNoise (i)) { ++i; continue; }

            int end = i + 1, holes = 0;
            for (int k = end; k < n && holes <= 6; ++k)     // hasta 30 ms sueltos en medio
            {
                if (isNoise (k)) { end = k + 1; holes = 0; }
                else if (isVoice (k)) break;
                else ++holes;
            }

            const int a = i, b = end;
            i = end;
            std::vector<float> inside (f.level.begin() + a, f.level.begin() + b);
            const float level = percentile (inside, 0.6);

            // Las colas, por debajo de lo que se oye de ella, no cuentan para su duracion
            int from = a, to = b;
            while (from < to && f.level[(size_t) from] < level - 12.0f) ++from;
            while (to > from && f.level[(size_t) to - 1] < level - 12.0f) --to;
            const double seconds = (to - from) * hop;

            if (seconds < 0.15 || seconds > 0.8 || level > voice - 10.0f)
                continue;

            // Antes: silencio, no el final de una palabra (una «s» larga)
            bool gapBefore = from < 8;
            for (int k = juce::jmax (0, from - 30), quiet = 0; k < from && ! gapBefore; ++k)
            {
                quiet = f.level[(size_t) k] < level - 5.0f ? quiet + 1 : 0;
                gapBefore = quiet >= 5;
            }

            // Despues: una bajada antes de la voz, salvo que sea larga (una «j» o una «f» van pegadas y son cortas)
            bool gapAfter = seconds >= 0.25;
            for (int k = to; k < juce::jmin (n, to + 16) && ! gapAfter; ++k)
                gapAfter = f.level[(size_t) k] < level - 4.0f;

            bool near = false;
            for (int k = juce::jmax (0, from - 200); k < juce::jmin (n, to + 240) && ! near; ++k)
                near = isVoice (k);

            if (gapBefore && gapAfter && near)
                found.push_back ({ from * hop, to * hop });
        }

        return found;
    }

    /** Energia de un tramo (segundos desde el principio del trozo). */
    double meanEnergy (const std::vector<float>& e, double a, double b)
    {
        const int from = juce::jlimit (0, (int) e.size(), (int) std::floor (a / hop)), to = juce::jlimit (from, (int) e.size(), (int) std::ceil (b / hop));
        double s = 0.0;
        for (int i = from; i < to; ++i) s += e[(size_t) i];
        return to > from ? s / (to - from) : 0.0;
    }

    /** Sonoridad integrada de BS.1770, con sus puertas. Cada elemento, con la ganancia de su linea y la suya. */
    float integrated (const std::vector<std::vector<double>>& items)
    {
        std::vector<double> all;
        for (auto& i : items) all.insert (all.end(), i.begin(), i.end());

        constexpr int block = 80, step = 20;        // 400 ms cada 100 ms
        std::vector<double> blocks;

        for (int i = 0; i + block <= (int) all.size(); i += step)
            blocks.push_back (std::accumulate (all.begin() + i, all.begin() + i + block, 0.0) / block);

        if (blocks.empty() && ! all.empty())        // mas corto que un bloque
            blocks.push_back (std::accumulate (all.begin(), all.end(), 0.0) / (double) all.size());

        auto gated = [&] (double limit)
        {
            double s = 0.0;
            int n = 0;
            for (double b : blocks) if (loudness (b) > limit) { s += b; ++n; }
            return n > 0 ? loudness (s / n) : -100.0f;
        };
        const float first = gated (-70.0);
        return first > -99.0f ? gated (juce::jmax (-70.0, (double) first - 10.0)) : -100.0f;
    }

    std::vector<double> applied (const Item& item, const std::vector<ClipGain::Range>& line, float extra, float& peak)
    {
        const auto points = ClipGain::toPoints (line);
        std::vector<double> e (item.audio.energy.size());

        for (size_t i = 0; i < e.size(); ++i)
        {
            const double g = gain (extra + ClipGain::interpolate (points, item.audio.start + ((double) i + 0.5) * hop));
            e[i] = item.audio.energy[i] * weight (item.audio) * g * g;
            peak = juce::jmax (peak, item.audio.peak[i] * (float) g);
        }

        return e;
    }
}

std::optional<Audio> analyse (const juce::File& file, double start, double end, const std::function<bool()>& shouldStop)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    return r != nullptr ? analyse (*r, start, end, shouldStop) : std::nullopt;
}

std::optional<Audio> analyse (juce::AudioFormatReader& reader, double start, double end, const std::function<bool()>& shouldStop)
{
    auto* const r = &reader;

    if (r->sampleRate <= 0.0)
        return {};

    const double sr = r->sampleRate;
    const auto first = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) std::llround (start * sr));
    const auto last = juce::jlimit (first, r->lengthInSamples, (juce::int64) std::llround (end * sr));
    const int hops = (int) std::floor ((double) (last - first) / (sr * hop)), chans = juce::jlimit (1, 2, (int) r->numChannels);

    if (hops < 10)
        return {};

    Audio a;
    a.start = start;
    a.end = end;
    a.mono = chans == 1;
    a.energy.reserve ((size_t) hops);
    a.peak.reserve ((size_t) hops);

    Features f;
    std::vector<float> envelope;
    KWeighting weighting[2];
    for (auto& w : weighting) w.prepare (sr);
    Band low (sr, 150.0, 800.0), middle (sr, 800.0, 4000.0), high (sr, 5000.0, 16000.0), tone (sr, 150.0, 1200.0);

    // El tono se busca a unos 8 kHz: sobra para una voz y es mucho menos calculo
    const int skip = juce::jmax (1, (int) std::floor (sr / 8000.0));
    std::vector<float> slow;
    slow.reserve ((size_t) ((last - first) / skip) + 1);
    std::vector<int> centres;
    juce::AudioBuffer<float> b (chans, (int) std::ceil (sr * hop) + 1);
    auto edge = [&] (int h) { return first + (juce::int64) std::llround (h * sr * hop); };
    juce::int64 counted = 0;

    for (int h = 0; h < hops; ++h)
    {
        if ((h & 255) == 0 && shouldStop && shouldStop())
            return {};

        const auto from = edge (h);
        const int n = (int) (edge (h + 1) - from);
        b.clear();
        r->read (&b, 0, n, from, true, chans > 1);

        double k = 0.0, flat = 0.0, lo = 0.0, mi = 0.0, hi = 0.0;
        float top = 0.0f;

        for (int c = 0; c < chans; ++c)
        {
            auto* d = b.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                const double v = weighting[c].run (d[i]);
                k += v * v;
                flat += (double) d[i] * d[i];
                top = juce::jmax (top, std::abs (d[i]));
            }
        }

        a.energy.push_back ((float) (k / n));
        a.peak.push_back (top);
        const float level = juce::Decibels::gainToDecibels ((float) std::sqrt (flat / (n * chans)), -100.0f);
        envelope.push_back (level);
        centres.push_back ((int) ((counted + n / 2) / skip));

        for (int i = 0; i < n; ++i, ++counted)
        {
            const double x = chans > 1 ? 0.5 * (b.getSample (0, i) + b.getSample (1, i)) : b.getSample (0, i);
            const double l = low.run (x), m = middle.run (x), u = high.run (x), t = tone.run (x);
            lo += l * l; mi += m * m; hi += u * u;
            if (counted % skip == 0) slow.push_back ((float) t);
        }

        const double sum = juce::jmax (1.0e-14, lo + mi + hi);
        f.middle.push_back ((float) (mi / sum));
        f.high.push_back ((float) (hi / sum));
    }

    // Todo se mira suavizado: 25 ms
    auto smooth = [] (const std::vector<float>& v)
    {
        std::vector<float> s (v.size());
        for (int i = 0; i < (int) v.size(); ++i)
        {
            float t = 0.0f; int c = 0;
            for (int j = juce::jmax (0, i - 2); j <= juce::jmin ((int) v.size() - 1, i + 2); ++j) { t += v[(size_t) j]; ++c; }
            s[(size_t) i] = t / (float) c;
        }
        return s;
    };
    f.level = smooth (envelope);
    f.middle = smooth (f.middle);
    f.high = smooth (f.high);

    for (int h = 0; h < hops; ++h)
    {
        if ((h & 255) == 0 && shouldStop && shouldStop())
            return {};

        f.periodic.push_back (f.level[(size_t) h] > -75.0f ? periodicity (slow, centres[(size_t) h], sr / skip) : 0.0f);
    }

    auto words = Speech::analyse (envelope).words;
    const auto breaths = findBreaths (f, words);

    // Una respiracion puede haber contado como palabra, o como el principio o el final de una
    for (auto& w : words)
        for (auto& x : breaths)
        {
            const double a0 = juce::jmax (w.start, x.start), b0 = juce::jmin (w.end, x.end);
            if (b0 <= a0) continue;
            if (b0 - a0 > (w.end - w.start) * 0.7)      w.end = w.start;
            else if (a0 - w.start < w.end - b0)         w.start = b0;
            else                                        w.end = a0;
        }

    for (auto& w : words)
        if (w.end - w.start >= 0.04)
            a.words.push_back ({ start + w.start, start + w.end });

    for (auto& x : breaths)
        a.breaths.push_back ({ start + x.start, start + x.end, true });

    return a;
}

std::optional<Result> compute (const std::vector<Item>& items, const Settings& s)
{
    struct Word { size_t item; double start, end; float lufs, phrase = 0.0f, db = 0.0f; };
    std::vector<Word> words;

    for (size_t i = 0; i < items.size(); ++i)
        for (auto& w : items[i].audio.words)
            words.push_back ({ i, w.start, w.end, items[i].clipGain + loudness (weight (items[i].audio) * meanEnergy (items[i].audio.energy, w.start - items[i].audio.start, w.end - items[i].audio.start)) });

    Result r;
    float ignored = 0.0f;
    std::vector<std::vector<double>> now;
    for (auto& i : items) now.push_back (applied (i, i.line, i.clipGain, ignored));
    r.before = integrated (now);

    if (words.empty() || r.before < -69.0f)
        return {};

    // Nivel de cada frase, y el de la voz: el de sus palabras, sin las que estan muy por debajo
    auto average = [&] (size_t a, size_t b, float limit)
    {
        double e = 0.0, t = 0.0;
        for (size_t k = a; k < b; ++k)
            if (words[k].lufs > limit) { const double d = words[k].end - words[k].start; e += d * std::pow (10.0, words[k].lufs / 10.0); t += d; }
        return t > 0.0 ? (float) (10.0 * std::log10 (e / t)) : -100.0f;
    };
    const float voice = average (0, words.size(), average (0, words.size(), -100.0f) - 15.0f);

    for (size_t a = 0; a < words.size();)
    {
        size_t b = a + 1;
        while (b < words.size() && words[b].item == words[a].item && words[b].start - words[b - 1].end < phraseGap) ++b;
        const float phrase = average (a, b, -100.0f), u = juce::jlimit (0.0f, 1.0f, s.uniformity * 0.01f);

        for (; a < b; ++a)
        {
            auto& w = words[a];
            const float inPhrase = w.end - w.start < 0.10 ? 0.0f : phrase - w.lufs;     // una particula corta va con su frase
            w.db = juce::jlimit (-s.maxDown, s.maxUp, u * (voice - phrase) + u * u * inPhrase);
            if (w.lufs < voice + s.threshold) w.db = juce::jmin (0.0f, w.db);
        }
    }

    // La linea de cada clip: palabras, respiraciones y pausas, seguidas
    const double ramp = juce::jlimit (0.002, 0.5, s.rampMs * 0.001);
    std::vector<std::vector<double>> after;
    float peak = 0.0f;

    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& audio = items[i].audio;
        struct Piece { double start, end; float db; bool breath; };
        std::vector<Piece> pieces;

        for (auto& w : words)
            if (w.item == i) pieces.push_back ({ w.start, w.end, w.db, false });

        for (auto& b : audio.breaths)
            if (b.on)
            {
                // Marcada a mano encima de una palabra: manda la marca
                std::vector<Piece> cut;
                for (auto& p : pieces)
                {
                    if (p.breath || p.end <= b.start || p.start >= b.end) { cut.push_back (p); continue; }
                    if (b.start - p.start > 0.02) cut.push_back ({ p.start, b.start, p.db, false });
                    if (p.end - b.end > 0.02)     cut.push_back ({ b.end, p.end, p.db, false });
                }
                cut.push_back ({ b.start, b.end, 0.0f, true });
                pieces = std::move (cut);
                ++r.breaths;
            }

        std::sort (pieces.begin(), pieces.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        auto wordDb = [&] (int k, int dir)
        {
            for (; juce::isPositiveAndBelow (k, (int) pieces.size()); k += dir)
                if (! pieces[(size_t) k].breath) return pieces[(size_t) k].db;
            return 0.0f;
        };
        auto quiet = [&] (int before, int next) { return juce::jmin (0.0f, 0.5f * (wordDb (before, -1) + wordDb (next, 1))); };     // ni silencios ni respiraciones se suben

        for (int k = 0; k < (int) pieces.size(); ++k)
            if (auto& p = pieces[(size_t) k]; p.breath)
                p.db = s.breaths == Breaths::mute ? ClipGain::minDb : juce::jmax (ClipGain::minDb, quiet (k - 1, k + 1) - (s.breaths == Breaths::lower ? s.breathDb : 0.0f));

        std::vector<ClipGain::Range> line;
        auto add = [&] (double a, double b, float db)
        {
            db = std::round (db * 10.0f) * 0.1f;
            if (b - a < 0.002) return;
            if (! line.empty() && std::abs (line.back().db - db) < 0.05f && a - line.back().end < 0.0005) line.back().end = b;
            else line.push_back ({ a, b, db, ramp });
        };

        double at = audio.start;
        for (int k = 0; k <= (int) pieces.size(); ++k)
        {
            const bool lastOne = k == (int) pieces.size();
            const double from = k == 0 ? audio.start : pieces[(size_t) k - 1].end, to = lastOne ? audio.end : pieces[(size_t) k].start, gap = juce::jmax (0.0, to - from);

            // La rampa cae en el hueco, no en la palabra. Un hueco corto se reparte; uno largo es una pausa
            const double tail = k == 0 ? 0.0 : juce::jmin (gap * 0.5, 0.02 + ramp * 0.5), head = lastOne ? 0.0 : juce::jmin (gap * 0.5, 0.01 + ramp * 0.5);
            if (k > 0) add (at, from + tail, pieces[(size_t) k - 1].db);
            const double pauseEnd = to - head;

            if (gap > 0.12)
            {
                add (from + tail, pauseEnd, quiet (k - 1, k));
                at = pauseEnd;
            }
            else
            {
                at = juce::jmax (at, from + tail);
            }
        }

        after.push_back (applied (items[i], line, items[i].clipGain, peak));
        r.clips.push_back ({ line, items[i].clipGain });
    }

    // Normalizar
    const float level = integrated (after), top = juce::Decibels::gainToDecibels (peak, -100.0f);
    float extra = level > -69.0f ? s.target - level : 0.0f;

    if (s.protectPeaks && top + extra > -1.0f)
    {
        extra = -1.0f - top;
        r.limited = true;
    }

    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& c = r.clips[i];

        if (items[i].whole)
        {
            c.clipGain += extra;
        }
        else
        {
            // Solo un trozo: la normalizacion va tambien en la linea, silencios incluidos
            double at = items[i].audio.start;
            std::vector<ClipGain::Range> full;
            for (auto& x : c.line)
            {
                if (x.start - at > 0.0005) full.push_back ({ at, x.start, extra, ramp });
                full.push_back ({ x.start, x.end, juce::jlimit (ClipGain::minDb, ClipGain::maxDb, x.db + extra), ramp });
                at = x.end;
            }
            if (items[i].audio.end - at > 0.0005) full.push_back ({ at, items[i].audio.end, extra, ramp });
            c.line = std::move (full);
        }

        // Lo de fuera del trozo se queda como estaba
        for (auto& o : items[i].line)
        {
            if (o.start < items[i].audio.start) c.line.push_back ({ o.start, juce::jmin (o.end, items[i].audio.start), o.db, o.ramp });
            if (o.end > items[i].audio.end)     c.line.push_back ({ juce::jmax (o.start, items[i].audio.end), o.end, o.db, o.ramp });
        }

        c.line.erase (std::remove_if (c.line.begin(), c.line.end(), [] (auto& x) { return std::abs (x.db) < 0.05f || x.end - x.start < 0.001; }), c.line.end());
        std::sort (c.line.begin(), c.line.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    }

    float finalPeak = 0.0f;
    std::vector<std::vector<double>> done;
    for (size_t i = 0; i < items.size(); ++i) done.push_back (applied (items[i], r.clips[i].line, r.clips[i].clipGain, finalPeak));
    r.after = integrated (done);
    r.peak = juce::Decibels::gainToDecibels (finalPeak, -100.0f);
    r.words = (int) words.size();
    return r;
}

Settings suggest (const std::vector<Item>& items, Settings s)
{
    struct Word { double length; float lufs; };
    std::vector<std::vector<Word>> phrases;
    std::vector<double> gaps;

    for (auto& i : items)
        for (size_t k = 0; k < i.audio.words.size(); ++k)
        {
            auto& w = i.audio.words[k];
            const double gap = k > 0 ? w.start - i.audio.words[k - 1].end : phraseGap;
            if (gap >= phraseGap) phrases.push_back ({});
            else if (gap > 0.0)   gaps.push_back (gap);
            phrases.back().push_back ({ w.end - w.start, i.clipGain + loudness (weight (i.audio) * meanEnergy (i.audio.energy, w.start - i.audio.start, w.end - i.audio.start)) });
        }

    auto level = [] (const std::vector<Word>& v, float limit)
    {
        double e = 0.0, t = 0.0;
        for (auto& w : v) if (w.lufs > limit) { e += w.length * std::pow (10.0, w.lufs / 10.0); t += w.length; }
        return t > 0.0 ? (float) (10.0 * std::log10 (e / t)) : -100.0f;
    };
    std::vector<Word> all;
    for (auto& f : phrases) all.insert (all.end(), f.begin(), f.end());

    if (all.empty())
        return s;

    const float voice = level (all, level (all, -100.0f) - 15.0f);
    double between = 0.0, inside = 0.0, tb = 0.0, ti = 0.0;
    std::vector<float> ups, downs, lows;

    for (auto& f : phrases)
    {
        const float mine = level (f, -100.0f);
        double length = 0.0;

        for (auto& w : f)
        {
            length += w.length;
            lows.push_back (w.lufs - voice);
            if (w.length < 0.10 || w.lufs < voice - 20.0f) continue;
            inside += w.length * (w.lufs - mine) * (w.lufs - mine);
            ti += w.length;
        }

        if (mine < voice - 20.0f) continue;
        between += length * (mine - voice) * (mine - voice);
        tb += length;
        (mine < voice ? ups : downs).push_back (std::abs (mine - voice));
    }

    auto at = [] (auto v, double q, double otherwise)
    {
        if (v.empty()) return otherwise;
        std::sort (v.begin(), v.end());
        return (double) v[(size_t) juce::jmin ((double) v.size() - 1.0, q * (double) v.size())];
    };
    const double b = tb > 0.0 ? std::sqrt (between / tb) : 0.0, w = ti > 0.0 ? std::sqrt (inside / ti) : 0.0;
    auto step = [] (double v, double by) { return (float) (std::round (v / by) * by); };

    // Una voz ya pareja casi no se toca; una muy desigual se iguala mucho, pero nunca del todo: seguiria sonando a persona
    s.uniformity = step (juce::jlimit (35.0, 90.0, 100.0 * (1.0 - 1.1 / juce::jmax (1.2, b + 0.5 * w))), 1.0);
    s.maxUp      = step (juce::jlimit (4.0, 12.0, at (ups, 0.95, 3.0) + 0.5 * w + 1.0), 0.5);
    s.maxDown    = step (juce::jlimit (4.0, 15.0, at (downs, 0.95, 3.0) + 0.5 * w + 1.0), 0.5);
    s.threshold  = step (juce::jlimit (-28.0, -14.0, at (lows, 0.05, -20.0) - 2.0), 1.0);
    s.rampMs     = step (juce::jlimit (20.0, 80.0, 400.0 * at (gaps, 0.5, 0.1)), 5.0);
    return s;
}

std::vector<Preset> presets()
{
    auto make = [] (float uniformity, float up, float down, float threshold, float ramp, Breaths b, float breathDb)
    {
        Settings s;
        s.uniformity = uniformity; s.maxUp = up; s.maxDown = down; s.threshold = threshold; s.rampMs = ramp; s.breaths = b; s.breathDb = breathDb;
        return s;
    };
    Settings automatic;
    automatic.automatic = true;

    return { { T ("Automático"),            T ("Mide la voz y elige cuánto igualarla."), automatic },
             { T ("Locución de cuña"),      T ("Muy pareja y presente, con las respiraciones bajas."), make (88.0f, 10.0f, 12.0f, -20.0f, 30.0f, Breaths::lower, 12.0f) },
             { T ("Narración natural"),     T ("Iguala las frases y respeta la intención de cada palabra."), make (50.0f, 6.0f, 6.0f, -18.0f, 60.0f, Breaths::lower, 5.0f) },
             { T ("Totales y entrevistas"), T ("Personas lejos y cerca del micro: mucho margen, sin subir el fondo."), make (80.0f, 14.0f, 14.0f, -16.0f, 60.0f, Breaths::keep, 6.0f) },
             { T ("Pódcast"),               T ("Conversación pareja y cómoda de oír."), make (70.0f, 9.0f, 9.0f, -20.0f, 40.0f, Breaths::lower, 8.0f) },
             { T ("Sin respiraciones"),     T ("Como la cuña, con las respiraciones en silencio."), make (88.0f, 10.0f, 12.0f, -20.0f, 25.0f, Breaths::mute, 12.0f) } };
}

bool sameTreatment (const Settings& a, const Settings& b)
{
    auto near1 = [] (float x, float y) { return std::abs (x - y) < 0.05f; };

    if (a.automatic != b.automatic || a.breaths != b.breaths || a.protectPeaks != b.protectPeaks || (a.breaths == Breaths::lower && ! near1 (a.breathDb, b.breathDb)))
        return false;

    return a.automatic || (near1 (a.uniformity, b.uniformity) && near1 (a.maxUp, b.maxUp) && near1 (a.maxDown, b.maxDown) && near1 (a.threshold, b.threshold) && near1 (a.rampMs, b.rampMs));
}

static juce::String toText (const Settings&);
static Settings fromText (const juce::String&);

juce::var toVar (const Settings& s)             { return toText (s); }
Settings fromVar (const juce::var& v)           { return fromText (v.toString()); }

static Settings fromText (const juce::String& text)
{
    Settings s;
    const auto v = juce::StringArray::fromTokens (text, ";", {});

    if (v.size() != 9 && v.size() != 10)
    {
        s.automatic = true;         // la primera vez
        return s;
    }

    s.target = juce::jlimit (-40.0f, -6.0f, v[0].getFloatValue());
    s.uniformity = juce::jlimit (0.0f, 100.0f, v[1].getFloatValue());
    s.maxUp = juce::jlimit (0.0f, 18.0f, v[2].getFloatValue());
    s.maxDown = juce::jlimit (0.0f, 30.0f, v[3].getFloatValue());
    s.threshold = juce::jlimit (-40.0f, -3.0f, v[4].getFloatValue());
    s.rampMs = juce::jlimit (2.0f, 300.0f, v[5].getFloatValue());
    s.breaths = (Breaths) juce::jlimit (0, 2, v[6].getIntValue());
    s.breathDb = juce::jlimit (1.0f, 40.0f, v[7].getFloatValue());
    s.protectPeaks = v[8] == "1";
    s.automatic = v[9] == "1";      // sin el, de antes de la 0.46: a mano
    return s;
}

Settings load (juce::PropertiesFile& p)                     { return fromText (p.getValue ("txVoiceLevel")); }
void save (juce::PropertiesFile& p, const Settings& s)      { p.setValue ("txVoiceLevel", toText (s)); }

static juce::String toText (const Settings& s)
{
    return juce::StringArray { juce::String (s.target, 1), juce::String (s.uniformity, 0), juce::String (s.maxUp, 1), juce::String (s.maxDown, 1), juce::String (s.threshold, 1),
                                                    juce::String (s.rampMs, 0), juce::String ((int) s.breaths), juce::String (s.breathDb, 1), s.protectPeaks ? "1" : "0", s.automatic ? "1" : "0" }.joinIntoString (";");
}
} // namespace txs::VoiceLevel
