#include "MusicFit.h"
#include "ui/Text.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <numeric>

using tx::T;

namespace txs::MusicFit
{
namespace
{
constexpr double low = 22050.0;             // para analizar
constexpr int hop = 256, order = 11, size = 1 << order, bands = 40;

std::vector<float> monoAt (const Audio& a, double rate)
{
    const int n = a.samples.getNumSamples(), chans = a.samples.getNumChannels();
    std::vector<float> x ((size_t) n);
    for (int c = 0; c < chans; ++c) juce::FloatVectorOperations::addWithMultiply (x.data(), a.samples.getReadPointer (c), 1.0f / (float) chans, n);
    if (std::abs (rate - a.rate) < 1.0) return x;

    // Paso bajo y a la frecuencia baja
    auto f = juce::dsp::FilterDesign<float>::designFIRLowpassWindowMethod ((float) (rate * 0.45), a.rate, 64, juce::dsp::WindowingFunction<float>::hamming);
    const auto* k = f->getRawCoefficients();
    const double step = a.rate / rate;
    std::vector<float> y ((size_t) std::max (0.0, n / step));
    for (size_t i = 0; i < y.size(); ++i)
    {
        const int at = (int) std::llround ((double) i * step);
        float s = 0.0f;
        for (int j = 0; j <= 64; ++j) if (const int p = at + j - 32; p >= 0 && p < n) s += x[(size_t) p] * k[j];
        y[i] = s;
    }
    return y;
}

struct Frames
{
    std::vector<std::array<float, bands>> mel;
    std::vector<std::array<float, 12>> chroma;
    std::vector<float> onset, bass, level;
    double rate = low / hop;
};

Frames framesOf (const std::vector<float>& x, const Stop& stop)
{
    Frames r;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> d ((size_t) size * 2);
    const int bins = size / 2;

    std::vector<int> band ((size_t) bins, -1), pitch ((size_t) bins, -1);
    auto mel = [] (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); };
    for (int b = 1; b < bins; ++b)
    {
        const double f = b * low / size;
        band[(size_t) b] = juce::jlimit (0, bands - 1, (int) ((mel (f) - mel (30.0)) / (mel (10000.0) - mel (30.0)) * bands));
        if (f > 110.0 && f < 2100.0) pitch[(size_t) b] = ((int) std::lround (12.0 * std::log2 (f / 440.0)) + 9 + 1200) % 12;       // 0: do
    }

    const int count = (int) x.size() / hop;
    std::array<float, bands> before {};
    for (int n = 0; n < count; ++n)
    {
        if ((n & 255) == 0 && stop && stop()) return {};
        std::fill (d.begin(), d.end(), 0.0f);
        float rms = 0.0f;
        for (int i = 0; i < size; ++i)
            if (const int p = n * hop + i - size / 2; p >= 0 && p < (int) x.size()) { d[(size_t) i] = x[(size_t) p]; if (std::abs (i - size / 2) < hop) rms += x[(size_t) p] * x[(size_t) p]; }
        window.multiplyWithWindowingTable (d.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (d.data());

        std::array<float, bands> m {};
        std::array<float, 12> c {};
        for (int b = 1; b < bins; ++b)
        {
            const float v = d[(size_t) b];
            m[(size_t) band[(size_t) b]] += v * v;
            // Solo los picos: lo que es nota
            if (pitch[(size_t) b] >= 0 && v > d[(size_t) b - 1] && v >= d[(size_t) b + 1]) c[(size_t) pitch[(size_t) b]] += std::sqrt (v);
        }
        float flux = 0.0f, bass = 0.0f;
        for (int b = 0; b < bands; ++b)
        {
            m[(size_t) b] = std::log (1.0f + 10.0f * m[(size_t) b]);
            const float up = n > 0 ? std::max (0.0f, m[(size_t) b] - before[(size_t) b]) : 0.0f;
            flux += up;
            if (b < 4) bass += up;
        }
        before = m;
        r.mel.push_back (m);
        r.chroma.push_back (c);
        r.onset.push_back (flux);
        r.bass.push_back (bass);
        r.level.push_back (std::sqrt (rms / (2 * hop)));
    }
    return r;
}

/** Lo que sobresale de su alrededor, con desviacion 1. */
void sharpen (std::vector<float>& x, int around)
{
    std::vector<double> sum (x.size() + 1, 0.0);
    for (size_t i = 0; i < x.size(); ++i) sum[i + 1] = sum[i] + x[i];
    std::vector<float> y (x.size());
    double power = 0.0;
    for (int i = 0; i < (int) x.size(); ++i)
    {
        const int a = std::max (0, i - around), b = std::min ((int) x.size(), i + around + 1);
        y[(size_t) i] = std::max (0.0f, x[(size_t) i] - (float) ((sum[(size_t) b] - sum[(size_t) a]) / (b - a)));
        power += y[(size_t) i] * y[(size_t) i];
    }
    const float s = (float) std::sqrt (power / std::max<size_t> (1, x.size())) + 1.0e-9f;
    for (auto& v : y) v /= s;
    x = std::move (y);
}

double tempoOf (const std::vector<float>& onset, double rate, float& clarity)
{
    const int most = (int) (rate * 60.0 / 45.0) * 4;
    std::vector<double> ac ((size_t) most + 2, 0.0);
    const int n = (int) onset.size();
    for (int lag = 0; lag <= most + 1 && lag < n; ++lag)
    {
        double s = 0.0;
        for (int i = lag; i < n; ++i) s += onset[(size_t) i] * onset[(size_t) (i - lag)];
        ac[(size_t) lag] = s / (n - lag);
    }
    const double mean = std::accumulate (ac.begin() + 8, ac.end(), 0.0) / std::max<size_t> (1, ac.size() - 8);
    auto at = [&] (double lag)
    {
        // El mejor de su alrededor inmediato
        const int k = (int) std::lround (lag);
        double v = 0.0;
        for (int j = k - 1; j <= k + 1; ++j) if (j > 0 && j < (int) ac.size()) v = std::max (v, ac[(size_t) j]);
        return v - mean;
    };
    double best = -1.0e9, lagOf = rate * 0.5;
    for (double bpm = 60.0; bpm <= 200.0; bpm *= 1.002)
    {
        const double lag = rate * 60.0 / bpm;
        const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 115.0) / 0.7, 2.0));
        const double s = (at (lag) + 0.5 * at (2.0 * lag) + 0.35 * at (4.0 * lag) + 0.35 * at (3.0 * lag)) * prior;
        if (s > best) { best = s; lagOf = lag; }
    }
    clarity = (float) juce::jlimit (0.0, 1.0, (at (lagOf) + at (2.0 * lagOf)) / (2.0 * (ac[0] - mean) + 1.0e-9) * 2.0);

    // Con 4 pulsos seguidos el periodo sale mas fino
    int k = (int) std::lround (4.0 * lagOf);
    for (int j = k - 3; j <= k + 3; ++j) if (j > 0 && j + 1 < (int) ac.size() && ac[(size_t) j] > ac[(size_t) k]) k = j;
    if (k > 1 && k + 1 < (int) ac.size())
    {
        const double a = ac[(size_t) k - 1], b = ac[(size_t) k], c = ac[(size_t) k + 1], den = a - 2.0 * b + c;
        lagOf = (k + (std::abs (den) > 1.0e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0)) / 4.0;
    }
    return 60.0 * rate / lagOf;
}

/** Pulsos: el camino que mejor junta golpes y separacion constante. */
std::vector<double> beatsOf (const std::vector<float>& onset, double rate, double bpm)
{
    const double period = rate * 60.0 / bpm;
    const int n = (int) onset.size();
    std::vector<float> local ((size_t) n, 0.0f);
    const int w = (int) std::ceil (period / 8.0);
    for (int i = 0; i < n; ++i)
        for (int k = -w; k <= w; ++k)
            if (i + k >= 0 && i + k < n) local[(size_t) i] += onset[(size_t) (i + k)] * (float) std::exp (-0.5 * std::pow (k * 32.0 / period, 2.0));

    std::vector<double> total ((size_t) n);
    std::vector<int> back ((size_t) n, -1);
    for (int i = 0; i < n; ++i)
    {
        double best = 0.0;
        int from = -1;
        for (int j = i - (int) (period * 1.4); j <= i - (int) (period * 0.7); ++j)
        {
            if (j < 0) continue;
            const double l = std::log ((i - j) / period), s = total[(size_t) j] - 220.0 * l * l;
            if (from < 0 || s > best) { best = s; from = j; }
        }
        total[(size_t) i] = local[(size_t) i] + std::max (0.0, best);
        back[(size_t) i] = best > 0.0 ? from : -1;
    }
    int end = n - 1;
    for (int i = std::max (0, n - (int) (period * 1.5)); i < n; ++i) if (total[(size_t) i] > total[(size_t) end]) end = i;
    std::vector<double> r;
    for (int i = end; i >= 0; i = back[(size_t) i]) r.push_back (i / rate);
    std::reverse (r.begin(), r.end());

    // La musica de anuncio va a tempo: cada pulso, a la recta de los de alrededor, que quita el baile de un golpe suelto
    if (r.size() > 8)
    {
        const auto raw = r;
        for (int i = 0; i < (int) raw.size(); ++i)
        {
            const int a = std::max (0, i - 8), b = std::min ((int) raw.size() - 1, i + 8);
            double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, c = b - a + 1;
            for (int k = a; k <= b; ++k) { sx += k; sy += raw[(size_t) k]; sxx += (double) k * k; sxy += k * raw[(size_t) k]; }
            const double slope = (c * sxy - sx * sy) / (c * sxx - sx * sx), fit = (sy - slope * sx) / c + slope * i;
            if (std::abs (fit - raw[(size_t) i]) < 0.06) r[(size_t) i] = std::max (0.0, fit);
        }
    }

    // Hasta el principio: una entrada sin golpes tambien tiene compas
    const double p = 60.0 / bpm;
    while (! r.empty() && r.front() - p > -0.25 * p) r.insert (r.begin(), std::max (0.0, r.front() - p));
    return r;
}

template <size_t N> float cosine (const std::array<float, N>& a, const std::array<float, N>& b)
{
    float ab = 0.0f, aa = 1.0e-9f, bb = 1.0e-9f;
    for (size_t i = 0; i < N; ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    return ab / std::sqrt (aa * bb);
}

float apart (const Map& m, int a, int b)
{
    float t = 0.0f;
    for (size_t i = 0; i < 32; ++i) { const float d = m.timbre[(size_t) a][i] - m.timbre[(size_t) b][i]; t += d * d; }
    return 1.2f * (1.0f - cosine (m.chroma[(size_t) a], m.chroma[(size_t) b])) + 0.5f * std::sqrt (t / 64.0f) + 0.02f * std::min (15.0f, std::abs (m.level[(size_t) a] - m.level[(size_t) b]));
}

int keyOf (const std::array<float, 12>& c)
{
    static const float major[] { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f }, minor[] { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    float mean = 0.0f;
    for (float v : c) mean += v / 12.0f;
    int best = -1;
    float top = 0.35f;
    for (int k = 0; k < 24; ++k)
    {
        const auto* p = k < 12 ? major : minor;
        float s = 0.0f, a = 1.0e-9f, b = 0.0f;
        for (int i = 0; i < 12; ++i)
        {
            const float x = c[(size_t) ((i + k) % 12)] - mean, y = p[i] - (k < 12 ? 3.48f : 3.71f);
            s += x * y; a += x * x; b += y * y;
        }
        s /= std::sqrt (a * b);
        if (s > top) { top = s; best = k; }
    }
    return best;
}

/** Las mismas notas: la misma, o la relativa. */
bool akin (int a, int b)
{
    if (a < 0 || b < 0 || a == b) return true;
    const int major = a < 12 ? a : (a - 12 + 3) % 12, other = b < 12 ? b : (b - 12 + 3) % 12;
    return major == other;
}

/** Cambia para no volver: las notas de una mitad no son las de la otra. */
void findKeys (Map& m)
{
    const int n = (int) m.beats.size(), reach = m.metre * 4;
    std::vector<std::array<float, 12>> sum ((size_t) n + 1);
    for (int i = 0; i < n; ++i) for (size_t k = 0; k < 12; ++k) sum[(size_t) i + 1][k] = sum[(size_t) i][k] + m.chroma[(size_t) i][k];
    auto between = [&] (int a, int b) { std::array<float, 12> c {}; for (size_t k = 0; k < 12; ++k) c[k] = sum[(size_t) b][k] - sum[(size_t) a][k]; return c; };
    m.keys.assign ((size_t) n, -1);
    for (int i = 0; i < n; ++i) m.keys[(size_t) i] = keyOf (between (std::max (0, i - reach), std::min (n, i + reach)));

    float worst = 0.94f;
    for (int i = reach; i + reach <= n; ++i)
    {
        const auto a = between (0, i), b = between (i, n), a2 = between (std::max (0, i - 2 * reach), i), b2 = between (i, std::min (n, i + 2 * reach));
        const float s = std::max (cosine (a, b), cosine (a2, b2));
        if (s < worst && ! akin (keyOf (a), keyOf (b))) { worst = s; m.changesKeyAt = m.beats[(size_t) i]; }
    }
}

void findBars (Map& m, const std::vector<float>& bass)
{
    const int n = (int) m.beats.size();
    std::vector<float> change ((size_t) n, 0.0f), hit ((size_t) n, 0.0f);
    for (int i = 1; i < n; ++i) change[(size_t) i] = 1.0f - cosine (m.chroma[(size_t) i - 1], m.chroma[(size_t) i]);
    for (int i = 0; i < n; ++i) hit[(size_t) i] = bass[(size_t) i];
    auto normal = [] (std::vector<float>& x)
    {
        double a = 0.0, b = 0.0;
        for (float v : x) { a += v; b += v * v; }
        a /= std::max<size_t> (1, x.size());
        const double s = std::sqrt (std::max (1.0e-9, b / std::max<size_t> (1, x.size()) - a * a));
        for (auto& v : x) v = (float) ((v - a) / s);
    };
    normal (change);
    normal (hit);

    // Lo que se repite cada 3 o cada 4 pulsos
    auto alike = [&] (int lag) { double s = 0.0; int c = 0; for (int i = 0; i + lag < n; ++i, ++c) s += apart (m, i, i + lag); return c > 0 ? s / c : 1.0; };
    double best = -1.0e9, second = -1.0e9, by[5] {};
    for (int metre : { 3, 4 })
    {
        const double near = (alike (metre - 1) + alike (metre + 1)) * 0.5, repeats = (near - alike (metre) + 0.5 * (near - alike (2 * metre))) / (near + 1.0e-6);
        double top = -1.0e9;
        for (int p = 0; p < metre; ++p)
        {
            double on = 0.0;
            int c = 0;
            for (int i = p; i < n; i += metre, ++c) on += change[(size_t) i] + 0.7 * hit[(size_t) i];
            const double s = on / std::max (1, c) + 3.0 * repeats;
            top = std::max (top, s);
            if (s > best) { second = best; best = s; m.metre = metre; m.first = p; }
            else second = std::max (second, s);
        }
        by[metre] = top;
    }
    juce::ignoreUnused (by);
    m.bar = (float) juce::jlimit (0.0, 1.0, (best - second) / 1.2);
}

float contextCost (const Map& m, int u, int v)
{
    // Lo de antes de cada punto se parece, o lo de despues: con una de las dos ya suena a continuacion
    const int n = (int) m.beats.size();
    static const float w[] { 0.4f, 0.27f, 0.18f, 0.15f };
    float before = 0.0f, after = 0.0f, wb = 0.0f, wa = 0.0f;
    for (int k = 0; k < 4; ++k)
    {
        if (u - 1 - k >= 0 && v - 1 - k >= 0) { before += w[k] * apart (m, u - 1 - k, v - 1 - k); wb += w[k]; }
        if (u + k < n && v + k < n)           { after += w[k] * apart (m, u + k, v + k); wa += w[k]; }
    }
    before = wb > 0.0f ? before / wb : m.usual;
    after = wa > 0.0f ? after / wa : m.usual;
    float c = 0.6f * std::min (before, after) + 0.4f * std::max (before, after);

    // Lo que se oye a cada lado tiene que estar en la misma tonalidad
    std::array<float, 12> a {}, b {};
    for (int k = 0; k < 2 * m.metre; ++k) for (size_t i = 0; i < 12; ++i) { if (u - 1 - k >= 0) a[i] += m.chroma[(size_t) (u - 1 - k)][i]; if (v + k < n) b[i] += m.chroma[(size_t) (v + k)][i]; }
    c += 0.8f * std::max (0.0f, 0.9f - cosine (a, b));
    return c / m.usual;
}

bool keysMatch (const Map& m, int u, int v)
{
    if (m.changesKeyAt < 0.0) return true;
    // Saltar por encima del cambio, en un sentido o en otro, une dos tonalidades
    return (m.beats[(size_t) u] <= m.changesKeyAt + 0.05) == (m.beats[(size_t) v] < m.changesKeyAt - 0.05)
            || std::abs (m.beats[(size_t) v] - m.changesKeyAt) < 0.05;
}

bool insideWord (const Map& m, double t)
{
    for (auto& s : m.sung) if (t > s.start + 0.03 && t < s.end - 0.03) return true;
    return false;
}

float at (const std::vector<float>& x, int i)       { return i >= 0 && i < (int) x.size() ? x[(size_t) i] : 0.0f; }

std::vector<float> mono (const Audio& a, double from, double to)
{
    const int s = (int) std::llround (from * a.rate), n = std::max (0, (int) std::llround ((to - from) * a.rate)), chans = a.samples.getNumChannels(), all = a.samples.getNumSamples();
    std::vector<float> x ((size_t) n, 0.0f);
    for (int c = 0; c < chans; ++c)
        for (int i = std::max (0, -s); i < n && s + i < all; ++i) x[(size_t) i] += a.samples.getSample (c, s + i) / (float) chans;
    return x;
}

/** Ajusta los dos puntos a la muestra y busca el hueco justo antes del golpe. */
void refine (const Map& m, const Audio& a, Join& j)
{
    const double u = m.beats[(size_t) j.from], v = m.beats[(size_t) j.to];
    constexpr double half = 0.13, slack = 0.03;
    const auto x = mono (a, u - half, u + half), y = mono (a, v - half - slack, v + half + slack);
    const int n = (int) x.size(), most = (int) (slack * a.rate);

    // El desfase con el que las dos ondas se parecen mas. Primero a saltos y despues muestra a muestra
    double xx = 1.0e-12;
    for (float s : x) xx += s * s;
    auto alike = [&] (int lag, int step)
    {
        double xy = 0.0, yy = 1.0e-12, xs = 1.0e-12;
        for (int i = 0; i < n; i += step) { const float p = x[(size_t) i], q = at (y, i + most + lag); xy += p * q; yy += q * q; xs += p * p; }
        return xy / std::sqrt (xs * yy);
    };
    int lag = 0;
    double best = -2.0;
    for (int l = -most; l <= most; l += 3) { const double c = alike (l, 3) - 0.25 * std::abs (l) / most; if (c > best) { best = c; lag = l; } }
    const int near = lag;
    best = -2.0;
    for (int l = near - 4; l <= near + 4; ++l) if (const double c = alike (l, 1); c > best) { best = c; lag = l; }
    j.match = (float) best;
    if (best < 0.55) lag = 0;               // no son la misma onda: manda el pulso
    const double shift = lag / a.rate;

    // El golpe: donde mas sube la energia cerca del pulso
    const int step = std::max (1, (int) (a.rate * 0.002));
    std::vector<double> e;
    for (int i = 0; i + step <= n; i += step) { double s = 0.0; for (int k = 0; k < step; ++k) { const float p = x[(size_t) (i + k)], q = at (y, i + k + most + lag); s += p * p + q * q; } e.push_back (std::log (s + 1.0e-7)); }
    const int mid = (int) e.size() / 2;
    int hit = mid;
    double jump = 0.0;
    for (int i = mid - 20; i <= mid + 20; ++i) if (i > 3 && i + 2 < (int) e.size())
        if (const double d = (e[(size_t) i] + e[(size_t) i + 1]) - (e[(size_t) i - 2] + e[(size_t) i - 3]); d > jump) { jump = d; hit = i; }
    const bool sharp = jump > 1.5;

    // El fundido acaba antes del golpe, donde menos suena
    const double length = j.match > 0.6f ? 0.012 : 0.026;
    const int fade = std::max (1, (int) (length / 0.002));
    int quiet = hit - fade / 2 - 2;
    double least = 1.0e9;
    for (int c = hit - 35; c <= hit - fade / 2 - (sharp ? 2 : 0); ++c)
    {
        if (c - fade / 2 < 0 || c + fade / 2 >= (int) e.size()) continue;
        double s = 0.0;
        for (int k = c - fade / 2; k <= c + fade / 2; ++k) s += e[(size_t) k];
        s = s / fade + 0.01 * (hit - c);
        if (s < least) { least = s; quiet = c; }
    }
    j.fade = length;
    j.out = std::max (length, u - half + quiet * 0.002);
    j.in = std::max (length, j.out + (v - u) + shift);
    j.out = std::round (j.out * a.rate) / a.rate;
    j.in = std::round (j.in * a.rate) / a.rate;
    j.onSung = insideWord (m, j.out) || insideWord (m, j.in);
}

/** Estira lo justo, primero dejando un silencio corto al final o recortando la cola. false si pasa del 2 %. */
bool settleLength (const Map& m, Plan& p, float& extra)
{
    p.end = m.seconds;
    const double whole = p.raw(), crop = std::max (0.0, m.seconds - m.tailStart);
    double best = 1.0e9;
    bool ok = false;
    for (int i = -10; i <= 10; ++i)
    {
        // Negativo: se recorta la cola. Positivo: acaba un poco antes, en silencio
        const double shift = i < 0 ? crop * i / 10.0 : 0.4 * i / 10.0;
        const double raw = whole + std::min (0.0, shift), s = (p.target - std::max (0.0, shift)) / raw;
        if (std::abs (s - 1.0) > mostStretch + 1.0e-9) continue;
        const double c = 0.16 * std::abs (s - 1.0) / mostStretch + 0.14 * std::abs (i) / 10.0;
        if (c < best) { best = c; p.stretch = std::abs (s - 1.0) < 2.0e-5 ? 1.0 : s; p.end = m.seconds + std::min (0.0, shift); ok = true; }
    }
    extra = (float) best;
    return ok;
}
} // namespace

double Plan::raw() const
{
    double t = end;
    for (auto& j : joins) t += j.out - j.in;
    return t;
}

juce::String keyName (int k)
{
    static const char* names[] { "Do", "Do#", "Re", "Mi bemol", "Mi", "Fa", "Fa#", "Sol", "La bemol", "La", "Si bemol", "Si" };
    return k < 0 ? juce::String() : T (names[k % 12]) + (k < 12 ? T (" mayor") : T (" menor"));
}

//==============================================================================
Map analyse (const Audio& a, const std::vector<Sung>& sung, const Stop& stop)
{
    Map m;
    m.sung = sung;
    const auto x = monoAt (a, low);
    const auto f = framesOf (x, stop);
    if (f.onset.size() < 64) return m;

    // Hasta donde suena
    const float top = *std::max_element (f.level.begin(), f.level.end());
    int last = (int) f.level.size() - 1, tail = last;
    while (last > 0 && f.level[(size_t) last] < std::max (1.0e-5f, top * 0.001f)) --last;
    while (tail > 0 && f.level[(size_t) tail] < top * 0.018f) --tail;
    m.seconds = std::min (a.seconds(), (last + 2) / f.rate);
    m.tailStart = std::min (m.seconds, (tail + 2) / f.rate);

    auto onset = f.onset;
    sharpen (onset, (int) (f.rate * 0.5));
    m.bpm = tempoOf (onset, f.rate, m.pulse);
    m.beats = beatsOf (onset, f.rate, m.bpm);
    while (! m.beats.empty() && m.beats.back() > m.seconds - 0.05) m.beats.pop_back();
    if (m.beats.size() < 8) return m;

    // Si los pulsos no caen en golpes, no es una musica con pulso
    {
        double on = 0.0, all = 0.0;
        for (double b : m.beats) { const int k = (int) std::lround (b * f.rate); float v = 0.0f; for (int i = k - 2; i <= k + 2; ++i) v = std::max (v, at (onset, i)); on += v; }
        for (int i = 0; i + 5 <= (int) onset.size(); i += 5) all += *std::max_element (onset.begin() + i, onset.begin() + i + 5);
        on /= (double) m.beats.size();
        all /= (double) std::max<size_t> (1, onset.size() / 5);
        // Si nada se repite a ese paso, no hay pulso aunque haya golpes sueltos
        m.pulse = std::min (1.5f * m.pulse, (float) juce::jlimit (0.0, 1.0, 0.5 * m.pulse + 0.5 * juce::jlimit (0.0, 1.0, (on / (all + 1.0e-6) - 1.0) / 2.0)));
    }

    // Cada pulso: que notas, que timbre (en dos mitades) y a que nivel
    const int n = (int) m.beats.size();
    std::vector<float> bass;
    for (int i = 0; i < n; ++i)
    {
        const double a0 = m.beats[(size_t) i], a1 = i + 1 < n ? m.beats[(size_t) i + 1] : std::min (m.seconds, a0 + 60.0 / m.bpm);
        const int s = juce::jlimit (0, (int) f.mel.size() - 1, (int) std::lround (a0 * f.rate)), e = juce::jlimit (s + 1, (int) f.mel.size(), (int) std::lround (a1 * f.rate));
        std::array<float, 12> c {};
        std::array<float, 32> t {};
        double power = 0.0;
        for (int k = s; k < e; ++k)
        {
            float sum = 1.0e-9f;
            for (float v : f.chroma[(size_t) k]) sum += v;
            for (size_t q = 0; q < 12; ++q) c[q] += f.chroma[(size_t) k][q] / sum;
            const size_t half = (k - s) * 2 < e - s ? 0u : 16u;
            for (int b = 0; b < bands; ++b) t[half + (size_t) (b * 16 / bands)] += f.mel[(size_t) k][(size_t) b];
            power += f.level[(size_t) k] * f.level[(size_t) k];
        }
        for (auto& v : t) v /= 2.5f * 0.5f * (float) (e - s);
        m.chroma.push_back (c);
        m.timbre.push_back (t);
        m.level.push_back (juce::Decibels::gainToDecibels ((float) std::sqrt (power / (e - s)), -80.0f));
        float h = 0.0f;
        for (int k = s - 3; k <= s + 3; ++k) h = std::max (h, at (f.bass, k));
        bass.push_back (h);
    }

    // El timbre, medido en lo que varia en esta musica
    double spread = 0.0;
    for (size_t q = 0; q < 32; ++q)
    {
        double s = 0.0, ss = 0.0;
        for (auto& t : m.timbre) { s += t[q]; ss += t[q] * t[q]; }
        spread += std::sqrt (std::max (0.0, ss / n - (s / n) * (s / n))) / 32.0;
    }
    for (auto& t : m.timbre) for (auto& v : t) v /= (float) (spread + 0.15);

    double usual = 0.0;
    int c = 0;
    for (int i = 0; i < n; ++i) for (int k = i + 1; k < n; k += 3, ++c) usual += apart (m, i, k);
    m.usual = (float) std::max (0.12, usual / std::max (1, c));

    findBars (m, bass);
    findKeys (m);
    return m;
}

//==============================================================================
void judge (const Map& m, Plan& p)
{
    juce::StringArray bad;
    float worst = 0.0f, match = 1.0f;
    bool key = true, sung = false;
    for (auto& j : p.joins) { worst = std::max (worst, j.cost); match = std::min (match, j.match); key = key && j.sameKey; sung = sung || j.onSung; }

    p.trust = worst < 0.42f ? Trust::high : worst < 0.75f ? Trust::medium : Trust::low;
    if (p.trust == Trust::high && match < 0.35f && worst > 0.25f) p.trust = Trust::medium;
    if (p.trust == Trust::high && m.bar < 0.12f) p.trust = Trust::medium;
    if (worst >= 0.75f) bad.add (T ("lo de antes y lo de después no se parecen"));
    if (! key) { p.trust = Trust::low; bad.add (T ("une dos tonalidades distintas")); }
    if (m.pulse < 0.22f) { p.trust = Trust::low; bad.add (T ("no hay un pulso claro")); }
    if (sung) { p.trust = Trust::low; bad.add (T ("corta en mitad de una palabra cantada")); }
    else if (! m.sung.empty() && p.trust == Trust::high) { p.trust = Trust::medium; bad.add (T ("lleva voz: comprueba que la letra tiene sentido")); }
    if (p.joins.empty()) { p.trust = Trust::high; bad.clear(); }
    p.why = bad.joinIntoString ("; ");
}

Advice propose (const Map& m, const Audio& a, double target, const Stop& stop)
{
    Advice r;
    const int n = (int) m.beats.size();
    if (m.pulse < 0.22f) r.warnings.add (T ("No se oye un pulso claro: las uniones son dudosas."));
    if (m.changesKeyAt >= 0.0) r.warnings.add (T ("Cambia de tonalidad hacia ") + juce::String ((int) m.changesKeyAt / 60) + ":" + juce::String ((int) m.changesKeyAt % 60).paddedLeft ('0', 2) + T (". El final tiene que quedar detrás del cambio."));
    if (! m.sung.empty()) r.warnings.add (T ("Lleva voz cantada: escucha la letra en cada unión."));

    // Ya vale casi como esta
    {
        Plan p;
        p.target = target;
        float extra = 0.0f;
        if (settleLength (m, p, extra)) { p.cost = extra; judge (m, p); r.plans.push_back (p); }
    }
    if (n < 3 * m.metre) { r.hopeless = r.plans.empty(); return r; }

    // El principio y el final de verdad: dos compases, o uno si la musica tiene que quedar muy corta
    const int keep = m.metre * (target < 12.0 ? 1 : 2);
    struct Pair { int u, v; float cost; double gain; };
    std::vector<Pair> all;

    auto search = [&] (bool anywhere)
    {
        all.clear();
        for (int u = keep; u < n; ++u)
        {
            if (stop && stop()) return;
            for (int v = keep; v <= n - keep; ++v)
            {
                if (v == u || std::abs (v - u) < m.metre || (! anywhere && (v - u) % m.metre != 0)) continue;
                float c = contextCost (m, u, v);
                // Mejor en el uno: ahi se espera que algo cambie
                if (m.placeInBar (u) != 0) c += 0.05f;
                if (anywhere && (v - u) % m.metre != 0) c += 0.6f;
                if (! keysMatch (m, u, v)) c += 0.5f;
                if (insideWord (m, m.beats[(size_t) u]) || insideWord (m, m.beats[(size_t) v])) c += 0.3f;
                all.push_back ({ u, v, c, m.beats[(size_t) u] - m.beats[(size_t) v] });
            }
        }
        std::sort (all.begin(), all.end(), [] (auto& x, auto& y) { return x.cost < y.cost; });
    };

    std::vector<Plan> found;
    auto consider = [&] (std::initializer_list<const Pair*> list)
    {
        Plan p;
        p.target = target;
        float sum = 0.0f, worst = 0.0f;
        for (auto* x : list)
        {
            Join j;
            j.from = x->u; j.to = x->v;
            j.out = m.beats[(size_t) x->u]; j.in = m.beats[(size_t) x->v];
            j.cost = x->cost;
            j.sameKey = keysMatch (m, x->u, x->v);
            sum += x->cost;
            worst = std::max (worst, x->cost);
            p.joins.push_back (j);
        }
        float extra = 0.0f;
        if (! settleLength (m, p, extra)) return;
        p.cost = 0.7f * worst + 0.3f * sum + 0.25f * (float) (p.joins.size() - 1) + extra;
        found.push_back (std::move (p));
    };

    auto combine = [&]
    {
        found.clear();
        for (auto& x : all) consider ({ &x });

        // Dos cortes, con los mejores saltos; tres, con menos
        const double reach = target * (mostStretch + 0.002) + std::max (0.45, m.seconds - m.tailStart);
        const double need = target - m.seconds;
        const size_t two = std::min<size_t> (all.size(), 900), three = std::min<size_t> (all.size(), 110);
        for (size_t i = 0; i < two; ++i)
        {
            if (stop && stop()) return;
            for (size_t k = 0; k < two; ++k)
                if (all[k].u - all[i].v >= 2 * m.metre && std::abs (all[i].gain + all[k].gain - need) < reach) consider ({ &all[i], &all[k] });
        }
        for (size_t i = 0; i < three; ++i)
            for (size_t k = 0; k < three; ++k)
                if (all[k].u - all[i].v >= 2 * m.metre)
                    for (size_t l = 0; l < three; ++l)
                        if (all[l].u - all[k].v >= 2 * m.metre && std::abs (all[i].gain + all[k].gain + all[l].gain - need) < reach) consider ({ &all[i], &all[k], &all[l] });
        std::sort (found.begin(), found.end(), [] (auto& x, auto& y) { return x.cost < y.cost; });
    };

    search (false);
    combine();
    const bool forced = found.empty() && r.plans.empty();
    if (forced) { search (true); combine(); }       // la menos mala: sin respetar el compas

    // Tres que se distingan: ninguna union a menos de un compas de la de otra propuesta
    auto distinct = [&] (const Plan& p)
    {
        for (auto& q : r.plans)
        {
            if (q.joins.size() != p.joins.size()) continue;
            bool same = true;
            for (size_t i = 0; i < p.joins.size(); ++i) same = same && std::abs (p.joins[i].from - q.joins[i].from) < m.metre && std::abs (p.joins[i].to - q.joins[i].to) < m.metre;
            if (same) return false;
        }
        return true;
    };
    for (size_t i = 0; i < found.size() && r.plans.size() < 3; ++i)
    {
        if (stop && stop()) return r;
        auto p = found[i];
        if (! distinct (p)) continue;
        for (auto& j : p.joins) refine (m, a, j);
        float extra = 0.0f;
        if (! settleLength (m, p, extra)) continue;     // al ajustar los puntos ya no llega
        judge (m, p);
        if (forced) { p.trust = Trust::low; p.why = T ("no cuadra con compases enteros") + (p.why.isNotEmpty() ? "; " + p.why : juce::String()); }
        r.plans.push_back (std::move (p));
    }
    std::stable_sort (r.plans.begin(), r.plans.end(), [] (auto& x, auto& y) { return x.trust != y.trust ? x.trust < y.trust : x.cost < y.cost; });
    r.hopeless = r.plans.empty();
    return r;
}

bool moveJoin (const Map& m, const Audio& a, Plan& p, int index, int bars)
{
    if (! juce::isPositiveAndBelow (index, (int) p.joins.size())) return false;
    auto next = p;
    auto& j = next.joins[(size_t) index];
    j.from += bars * m.metre;
    j.to += bars * m.metre;
    const int n = (int) m.beats.size();
    if (j.from < 1 || j.to < 1 || j.from >= n || j.to >= n) return false;
    if (index > 0 && j.from - next.joins[(size_t) index - 1].to < m.metre) return false;
    if (index + 1 < (int) next.joins.size() && next.joins[(size_t) index + 1].from - j.to < m.metre) return false;
    j.cost = contextCost (m, j.from, j.to);
    j.sameKey = keysMatch (m, j.from, j.to);
    refine (m, a, j);
    const bool stretching = p.stretch != 1.0;
    float extra = 0.0f;
    if (! settleLength (m, next, extra)) return false;
    if (! stretching) withoutStretch (m, next);
    judge (m, next);
    p = std::move (next);
    return true;
}

bool fitStretch (const Map& m, Plan& p)     { float extra = 0.0f; return settleLength (m, p, extra); }

void withoutStretch (const Map& m, Plan& p)
{
    p.stretch = 1.0;
    p.end = m.seconds;
    p.end -= std::max (0.0, p.raw() - p.target);        // lo que pase, se recorta de la cola
}

//==============================================================================
juce::AudioBuffer<float> stretched (const Audio& a, const Plan& p)
{
    const int all = a.samples.getNumSamples(), chans = a.samples.getNumChannels();
    if (p.stretch == 1.0) return a.samples;

    // Los puntos que tienen que caer exactos: las uniones
    std::vector<int> anchors { 0 };
    for (auto& j : p.joins) { anchors.push_back ((int) std::llround (j.out * a.rate)); anchors.push_back ((int) std::llround (j.in * a.rate)); }
    anchors.push_back (all);
    std::sort (anchors.begin(), anchors.end());

    const auto x = mono (a, 0.0, a.seconds());
    const int w = (int) (0.009 * a.rate), still = (int) (0.06 * a.rate);
    std::vector<std::pair<int, int>> jumps;         // en esta muestra se pasa a esta otra
    const auto place = [&] (int s) { return (juce::int64) std::llround (s * p.stretch); };

    for (size_t k = 0; k + 1 < anchors.size(); ++k)
    {
        const int s = anchors[k] + still, e = anchors[k + 1] - still;
        int left = (int) ((place (anchors[k + 1]) - place (anchors[k])) - (anchors[k + 1] - anchors[k]));      // muestras que hay que poner (o quitar)
        if (left == 0 || e - s < 4 * w) continue;
        const int count = std::max (1, (int) std::lround (std::abs (left) / (0.011 * a.rate)));
        int from = s;
        for (int i = 0; i < count; ++i)
        {
            const int to = i + 1 == count ? e : s + (int) ((juce::int64) (e - s) * (i + 1) / count);
            const int want = left / (count - i);
            int bestAt = -1, bestJump = want;
            double top = -10.0;
            const int step = std::max (1, (int) (0.003 * a.rate)), fine = std::max (1, std::abs (want) / 40);
            for (int at0 = from + std::abs (want) * 2 + w; at0 + w + std::abs (want) * 2 < to; at0 += step)
                for (int d = i + 1 == count ? want : want / 2; std::abs (d) <= (i + 1 == count ? std::abs (want) : std::abs (want) * 3 / 2); d += want > 0 ? fine : -fine)
                {
                    double xy = 0.0, xx = 1.0e-9, yy = 1.0e-9;
                    for (int q = -w / 2; q < w + w / 2; q += 5) { const float g = at (x, at0 + q), h = at (x, at0 - d + q); xy += g * h; xx += g * g; yy += h * h; }
                    const double c = xy / std::sqrt (xx * yy) - 0.02 * std::log10 (xx + yy);        // mejor donde suena poco
                    if (c > top) { top = c; bestAt = at0; bestJump = d; }
                    if (d == 0) break;
                }
            if (bestAt >= 0) { jumps.push_back ({ bestAt, bestAt - bestJump }); left -= bestJump; from = std::max (bestAt, bestAt - bestJump) + 2 * w; }
            else from = to;
            from = std::max (from, std::min (to, e));
        }
        // Lo que no haya cabido, junto al final del tramo
        if (left != 0) jumps.push_back ({ e, e - left });
    }

    const int out = (int) place (all);
    juce::AudioBuffer<float> r (chans, out);
    r.clear();
    int pos = 0, to = 0;
    for (size_t k = 0; k <= jumps.size(); ++k)
    {
        const int until = k < jumps.size() ? jumps[k].first : all;
        const int n = std::min (until - pos, out - to);
        for (int c = 0; c < chans && n > 0; ++c)
        {
            auto* d = r.getWritePointer (c, to);
            const auto* s = a.samples.getReadPointer (c);
            for (int i = 0; i < n; ++i) d[i] += pos + i >= 0 && pos + i < all ? s[pos + i] : 0.0f;
        }
        to += std::max (0, n);
        if (k == jumps.size()) break;

        const int next = jumps[k].second;
        for (int c = 0; c < chans; ++c)
        {
            auto* d = r.getWritePointer (c);
            const auto* s = a.samples.getReadPointer (c);
            for (int i = 0; i < w && to + i < out; ++i)
            {
                const float g = (i + 0.5f) / (float) w, one = until + i < all ? s[until + i] : 0.0f, two = next + i >= 0 && next + i < all ? s[next + i] : 0.0f;
                d[to + i] = one * (1.0f - g) + two * g;
            }
        }
        to += w;
        pos = next + w;
    }
    return r;
}

std::vector<Piece> pieces (const Audio& a, const Plan& p)
{
    auto snap = [&] (double t) { return std::llround (t * a.rate) / a.rate; };
    std::vector<Piece> r;
    double from = 0.0, at0 = 0.0, in = 0.0;
    bool smooth = false;
    for (size_t k = 0; k <= p.joins.size(); ++k)
    {
        const bool last = k == p.joins.size();
        const double half = last ? 0.0 : p.joins[k].fade * 0.5, out = snap ((last ? p.end : p.joins[k].out) * p.stretch);
        Piece x;
        x.from = std::max (0.0, from - in);
        x.at = at0 - (from - x.from);
        x.length = out + half - x.from;
        x.fadeIn = 2.0 * in;
        x.fadeOut = 2.0 * half;
        x.smooth = smooth;
        r.push_back (x);
        if (last) break;
        at0 = at0 + (out - from);
        from = snap (p.joins[k].in * p.stretch);
        in = half;
        smooth = p.joins[k].match < 0.6f;
    }

    // Exacta: si se ha recortado la cola, acaba con un fundido; si sobra sitio, el clip sigue hasta el final en silencio
    auto& z = r.back();
    const double end = z.at + z.length;
    z.length += p.target - end;
    if (p.stretch * p.end < a.seconds() * p.stretch - 0.02) z.fadeOut = std::min (0.6, z.length * 0.25);
    return r;
}

juce::AudioBuffer<float> mount (const Audio& a, const Plan& p)
{
    const auto s = stretched (a, p);
    juce::AudioBuffer<float> r (s.getNumChannels(), (int) std::llround (p.target * a.rate));
    r.clear();
    const auto list = pieces (a, p);
    for (size_t k = 0; k < list.size(); ++k)
    {
        auto& x = list[k];
        const bool nextSmooth = k + 1 < list.size() && list[k + 1].smooth;
        const int from = (int) std::llround (x.from * a.rate), at0 = (int) std::llround (x.at * a.rate), n = (int) std::llround (x.length * a.rate), fi = (int) std::llround (x.fadeIn * a.rate), fo = (int) std::llround (x.fadeOut * a.rate);
        for (int c = 0; c < s.getNumChannels(); ++c)
            for (int i = 0; i < n; ++i)
            {
                if (from + i >= s.getNumSamples() || at0 + i < 0 || at0 + i >= r.getNumSamples()) continue;
                float g = 1.0f;
                if (i < fi)      { const float q = (float) i / (float) fi; g *= x.smooth ? std::sin (q * juce::MathConstants<float>::halfPi) : q; }
                if (n - i <= fo) { const float q = (float) (n - i) / (float) fo; g *= nextSmooth ? std::sin (q * juce::MathConstants<float>::halfPi) : q; }
                r.addSample (c, at0 + i, s.getSample (c, from + i) * g);
            }
    }
    return r;
}
} // namespace txs::MusicFit
