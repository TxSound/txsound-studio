#include "SyncFinder.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace txs::SyncFinder
{
namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;
    constexpr double hop = 0.01;                // de la forma: 10 ms
    constexpr int bands = 7;
    constexpr double bandEdges[bands + 1] { 150, 250, 400, 650, 1000, 1550, 2300, 3500 };

    struct Cancelled {};
    struct Unreadable {};

    double median (std::vector<double> v)
    {
        if (v.empty()) return 0.0;
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end());
        return v[v.size() / 2];
    }

    int orderFor (size_t n)     { int o = 1; while (((size_t) 1 << o) < n) ++o; return o; }
}

//==============================================================================
Interpolator::Interpolator (double cutoff, int h) : half ((int) std::ceil (h / juce::jlimit (0.05, 1.0, cutoff))), taps (2 * half)
{
    cutoff = juce::jlimit (0.05, 1.0, cutoff) * (1.0 - 3.6 / h);          // la caida del filtro, entera por debajo del limite
    auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int i = 1; i < 60; ++i) { t *= (x / (2.0 * i)) * (x / (2.0 * i)); s += t; if (t < s * 1.0e-16) break; } return s; };
    const double beta = 11.0, i0 = bessel (beta);
    table.resize ((size_t) (phases + 1) * (size_t) taps);
    std::vector<double> v ((size_t) taps);

    for (int p = 0; p <= phases; ++p)
    {
        double sum = 0.0;
        for (int k = 0; k < taps; ++k)
        {
            const double x = (k - half + 1) - (double) p / phases, u = x / half, a = pi * cutoff * x;
            v[(size_t) k] = (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * (std::abs (u) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - u * u)) / i0);
            sum += v[(size_t) k];
        }
        for (int k = 0; k < taps; ++k) table[(size_t) p * (size_t) taps + (size_t) k] = (float) (v[(size_t) k] / sum);
    }
}

float Interpolator::at (const float* in, juce::int64 first, double pos) const
{
    const double whole = std::floor (pos), f = (pos - whole) * phases;
    const int p = juce::jmin ((int) f, phases - 1);
    const float w = (float) (f - p);
    const float* x = in + ((juce::int64) whole - half + 1 - first);
    const float* a = table.data() + (size_t) p * (size_t) taps;
    const float* b = a + taps;
    float s[8] {}, d[8] {};
    int k = 0;

    for (; k + 8 <= taps; k += 8)
        for (int j = 0; j < 8; ++j) { s[j] += x[k + j] * a[k + j]; d[j] += x[k + j] * b[k + j]; }

    float sa = 0.0f, sb = 0.0f;
    for (int j = 0; j < 8; ++j) { sa += s[j]; sb += d[j]; }
    for (; k < taps; ++k) { sa += x[k] * a[k]; sb += x[k] * b[k]; }
    return sa + (sb - sa) * w;
}

//==============================================================================
/** Como sube y baja cada banda cada 10 ms, sin lo que dura mas de un segundo (niveles, tonos fijos, ruido de fondo). */
struct Master::Shape
{
    int frames = 0;
    std::vector<float> x[bands];
    std::vector<double> energy;         // acumulada, de todas las bandas

    Shape (const Audio& a, const std::function<void (double)>& tick)
    {
        frames = (int) (a.seconds() / hop);
        for (auto& b : x) b.assign ((size_t) frames, 0.0f);

        const int win = juce::jmax (16, juce::roundToInt (a.rate * 0.025)), order = orderFor ((size_t) win), size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> window ((size_t) win), block;
        for (int i = 0; i < win; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / win));
        std::vector<std::complex<float>> in ((size_t) size), out ((size_t) size);
        int edge[bands + 1];
        for (int b = 0; b <= bands; ++b) edge[b] = juce::jlimit (1, size / 2, (int) std::ceil (bandEdges[b] / a.rate * size));
        const float scale = 4.0f / ((float) win * (float) win);

        constexpr int batch = 500;
        for (int f = 0; f < frames; f += batch)
        {
            const int n = juce::jmin (batch, frames - f);
            auto startOf = [&] (int i) { return (juce::int64) std::llround (i * hop * a.rate) - win / 2; };
            const auto first = startOf (f);
            block.resize ((size_t) (startOf (f + n - 1) + win - first));
            if (! a.read (first, (int) block.size(), block.data())) throw Unreadable();

            // Dos ventanas en cada transformada: una en la parte real y otra en la imaginaria
            for (int i = 0; i < n; i += 2)
            {
                const float* p = block.data() + (startOf (f + i) - first);
                const float* q = i + 1 < n ? block.data() + (startOf (f + i + 1) - first) : nullptr;
                std::fill (in.begin(), in.end(), std::complex<float>());
                for (int k = 0; k < win; ++k) in[(size_t) k] = { p[k] * window[(size_t) k], q != nullptr ? q[k] * window[(size_t) k] : 0.0f };
                fft.perform (in.data(), out.data(), false);

                for (int b = 0; b < bands; ++b)
                {
                    float ep = 0.0f, eq = 0.0f;
                    for (int k = edge[b]; k < edge[b + 1]; ++k)
                    {
                        const auto u = out[(size_t) k], v = std::conj (out[(size_t) (size - k)]);
                        ep += std::norm (u + v);
                        eq += std::norm (u - v);
                    }
                    x[b][(size_t) (f + i)] = ep * scale * 0.25f;
                    if (q != nullptr) x[b][(size_t) (f + i + 1)] = eq * scale * 0.25f;
                }
            }
            tick ((double) (f + n) / frames);
        }

        energy.assign ((size_t) frames + 1, 0.0);
        for (auto& b : x)
        {
            if (frames == 0) break;
            // Suelo: el ruido de fondo de esa banda, para que lo que solo es ruido no cuente
            auto sorted = b;
            const auto low = sorted.begin() + (std::ptrdiff_t) (sorted.size() / 5);
            std::nth_element (sorted.begin(), low, sorted.end());
            const float floor = 2.0f * *low + 1.0e-10f;
            for (auto& v : b) v = std::log10 (v + floor);

            std::vector<double> sum ((size_t) frames + 1, 0.0);
            for (int i = 0; i < frames; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + b[(size_t) i];
            for (int i = 0; i < frames; ++i)
            {
                const int l = juce::jmax (0, i - 50), r = juce::jmin (frames, i + 51);
                b[(size_t) i] -= (float) ((sum[(size_t) r] - sum[(size_t) l]) / (r - l));
            }
            for (int i = 0; i < frames; ++i) energy[(size_t) i + 1] += (double) b[(size_t) i] * b[(size_t) i];
        }
        for (int i = 0; i < frames; ++i) energy[(size_t) i + 1] += energy[(size_t) i];
    }
};

//==============================================================================
namespace
{
    struct Candidate { double offset = 0.0, z = 0.0; };

    /** Un punto medido: en t de la segunda toma, el desfase es lag. */
    struct Point { double t = 0.0, lag = 0.0, clarity = 0.0; bool negative = false, silent = false; };

    struct Line
    {
        double offset = 0.0, slope = 0.0;       // lag = offset + slope * t
        std::vector<int> in;
        double at (double t) const { return offset + slope * t; }
    };

    /** Lee n muestras a 'rate' desde el instante t, avanzando 'speed' segundos del audio por cada segundo leido. */
    struct Reader
    {
        Reader (const Audio& a, double r) : audio (a), rate (r), sinc (juce::jmin (1.0, r / a.rate), 24) {}

        void read (double t, double speed, int n, std::vector<float>& out)
        {
            out.resize ((size_t) n);
            const double pos = t * audio.rate, step = speed * audio.rate / rate;
            if (std::abs (step - 1.0) < 1.0e-12 && std::abs (pos - std::round (pos)) < 1.0e-6)
            {
                if (! audio.read ((juce::int64) std::llround (pos), n, out.data())) throw Unreadable();
                return;
            }
            const auto first = (juce::int64) std::floor (pos) - sinc.margin();
            const auto last = (juce::int64) std::ceil (pos + step * n) + sinc.margin();
            raw.resize ((size_t) (last - first + 1));
            if (! audio.read (first, (int) raw.size(), raw.data())) throw Unreadable();
            for (int i = 0; i < n; ++i) out[(size_t) i] = sinc.at (raw.data(), first, pos + step * i);
        }

        const Audio& audio;
        double rate;
        Interpolator sinc;
        std::vector<float> raw;
    };

    /** Correlacion con el espectro igualado de dos ventanas del mismo largo. */
    struct Phat
    {
        Phat (int o, double r) : order (o), size (1 << o), rate (r), fft (o), window ((size_t) size), cross ((size_t) size / 2)
        {
            for (int i = 0; i < size; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / size));
            low = juce::jmax (1, (int) (100.0 / rate * size));
            high = juce::jmin (size / 2 - 1, (int) (juce::jmin (8000.0, rate * 0.45) / rate * size));
        }

        /** Suma a cross el espectro cruzado igualado. false: alguna de las dos esta en silencio. */
        bool add (const std::vector<float>& a, const std::vector<float>& b, std::vector<std::complex<float>>& sum, float weight = 1.0f)
        {
            double ea = 0.0, eb = 0.0;
            for (int i = 0; i < size; ++i) { ea += (double) a[(size_t) i] * a[(size_t) i]; eb += (double) b[(size_t) i] * b[(size_t) i]; }
            if (ea / size < 1.0e-9 || eb / size < 1.0e-9) return false;            // -90 dBFS

            std::vector<std::complex<float>> in ((size_t) size), out ((size_t) size);
            const float ga = (float) (1.0 / std::sqrt (ea)), gb = (float) (1.0 / std::sqrt (eb));
            for (int i = 0; i < size; ++i) in[(size_t) i] = { a[(size_t) i] * window[(size_t) i] * ga, b[(size_t) i] * window[(size_t) i] * gb };
            fft.perform (in.data(), out.data(), false);

            for (int k = low; k <= high; ++k)
            {
                const auto u = out[(size_t) k], v = std::conj (out[(size_t) (size - k)]);
                const auto z = (u + v) * std::conj ((u - v) * std::complex<float> (0.0f, -1.0f));
                const float m = std::abs (z);
                if (m > 1.0e-20f) sum[(size_t) k] += z * (weight / m);
            }
            return true;
        }

        /** Cuanto hay que retrasar b para que caiga sobre a, en segundos, buscando hasta reach. */
        Point peak (const std::vector<std::complex<float>>& c, double reach)
        {
            std::vector<std::complex<float>> in ((size_t) size), out ((size_t) size);
            for (int k = low; k <= high; ++k) { in[(size_t) k] = c[(size_t) k]; in[(size_t) (size - k)] = std::conj (c[(size_t) k]); }
            fft.perform (in.data(), out.data(), true);

            const int far = juce::jlimit (8, size / 2 - 1, (int) (reach * rate));
            double sum = 0.0, best = 0.0;
            int lag = 0;
            for (int i = -far; i <= far; ++i)
            {
                const double v = out[(size_t) ((i + size) & (size - 1))].real();
                sum += v * v;
                if (std::abs (v) > std::abs (best)) { best = v; lag = i; }
            }
            Point p;
            p.negative = best < 0.0;
            const double sign = p.negative ? -1.0 : 1.0;
            sum -= best * best;
            p.clarity = std::abs (best) / std::sqrt (sum / (2 * far) + 1.0e-30);

            // El maximo entre muestras, con el propio espectro
            auto value = [&] (double tau)
            {
                double s = 0.0;
                std::complex<double> w = std::polar (1.0, 2.0 * pi * low * tau / size);
                const auto turn = std::polar (1.0, 2.0 * pi * tau / size);
                for (int k = low; k <= high; ++k) { s += c[(size_t) k].real() * w.real() - c[(size_t) k].imag() * w.imag(); w *= turn; }
                return s * sign;
            };
            double a = lag - 1.0, b = lag + 1.0;
            constexpr double g = 0.6180339887498949;
            double m = b - g * (b - a), n = a + g * (b - a), fm = value (m), fn = value (n);
            for (int i = 0; i < 16; ++i)
                if (fm > fn) { b = n; n = m; fn = fm; m = b - g * (b - a); fm = value (m); }
                else         { a = m; m = n; fm = fn; n = a + g * (b - a); fn = value (n); }
            p.lag = 0.5 * (a + b) / rate;
            return p;
        }

        /** El otro pico mas alto, a mas de 1 ms de ese, respecto a el. */
        double second (const std::vector<std::complex<float>>& c, double lag, double reach)
        {
            std::vector<std::complex<float>> in ((size_t) size), out ((size_t) size);
            for (int k = low; k <= high; ++k) { in[(size_t) k] = c[(size_t) k]; in[(size_t) (size - k)] = std::conj (c[(size_t) k]); }
            fft.perform (in.data(), out.data(), true);
            const int centre = (int) std::lround (lag * rate), far = juce::jmin (size / 4, (int) (reach * rate)), near = (int) (0.001 * rate);
            double top = 1.0e-30, other = 0.0;
            for (int i = -far; i <= far; ++i)
            {
                const double v = std::abs (out[(size_t) ((i + centre + size) & (size - 1))].real());
                if (std::abs (i) <= near) top = juce::jmax (top, v); else other = juce::jmax (other, v);
            }
            return other / top;
        }

        int order, size;
        double rate;
        juce::dsp::FFT fft;
        std::vector<float> window;
        std::vector<std::complex<float>> cross;
        int low, high;
    };

    constexpr double clear = 6.0;           // claridad desde la que un pico no es casualidad
    constexpr double same = 0.0015;         // dos puntos dicen lo mismo

    /** La recta en la que caen mas puntos claros. */
    Line fit (const std::vector<Point>& p, double maxSlope)
    {
        std::vector<int> good;
        for (int i = 0; i < (int) p.size(); ++i) if (! p[(size_t) i].silent && p[(size_t) i].clarity >= clear) good.push_back (i);
        Line best;
        if (good.empty()) return best;
        double most = 0.0;

        auto attempt = [&] (double slope, double offset)
        {
            Line l { offset, slope, {} };
            double w = slope != 0.0 ? -1.0 : 0.0;           // por dos puntos cualesquiera siempre pasa una recta
            for (int i : good) if (const double d = std::abs (p[(size_t) i].lag - l.at (p[(size_t) i].t)); d < same) { l.in.push_back (i); w += 1.0 - 0.3 * d / same; }
            if (w > most + 1.0e-9) { most = w; best = std::move (l); }
        };

        for (int i : good) attempt (0.0, p[(size_t) i].lag);
        for (size_t i = 0; i < good.size(); ++i)
            for (size_t j = i + 1; j < good.size(); ++j)
            {
                const auto &a = p[(size_t) good[i]], &b = p[(size_t) good[j]];
                if (b.t - a.t < 10.0) continue;
                if (const double s = (b.lag - a.lag) / (b.t - a.t); std::abs (s) <= maxSlope) attempt (s, a.lag - s * a.t);
            }
        return best;
    }

    /** Minimos cuadrados con los puntos de la recta. error: desviacion tipica de los puntos. */
    void refine (Line& l, const std::vector<Point>& p, bool withSlope, double& error, double& slopeError)
    {
        double sw = 0.0, st = 0.0, sl = 0.0;
        auto weight = [&] (int i) { return juce::jmin (30.0, p[(size_t) i].clarity); };
        for (int i : l.in) { const double w = weight (i); sw += w; st += w * p[(size_t) i].t; sl += w * p[(size_t) i].lag; }
        if (sw <= 0.0) return;
        const double mt = st / sw, ml = sl / sw;
        double tt = 0.0, tl = 0.0, rr = 0.0;
        for (int i : l.in) { const double w = weight (i), t = p[(size_t) i].t - mt; tt += w * t * t; tl += w * t * (p[(size_t) i].lag - ml); }
        l.slope = withSlope && tt > 0.0 ? tl / tt : 0.0;
        l.offset = ml - l.slope * mt;
        for (int i : l.in) { const double d = p[(size_t) i].lag - l.at (p[(size_t) i].t); rr += weight (i) * d * d; }
        const double n = (double) l.in.size();
        error = std::sqrt (rr / sw * (n > 2.0 ? n / (n - 2.0) : 1.0));
        slopeError = tt > 0.0 ? error / std::sqrt (tt / sw * n) : 0.0;
    }

    /** Escalones: el desfase cambia de golpe y se queda ahi. Con la misma deriva a los dos lados. Devuelve los saltos y deja en
        line la recta del tramo mas largo. */
    std::vector<Jump> steps (const std::vector<Point>& all, double maxSlope, Line& line)
    {
        std::vector<int> g;
        for (int i = 0; i < (int) all.size(); ++i) if (! all[(size_t) i].silent && all[(size_t) i].clarity >= clear) g.push_back (i);
        if (g.size() < 5) return {};
        auto P = [&] (size_t i) -> const Point& { return all[(size_t) g[i]]; };

        // La deriva comun: la que explica mas pasos de un punto al siguiente
        std::vector<double> slopes { 0.0, line.slope };
        for (size_t i = 0; i + 1 < g.size(); ++i)
            if (const double s = (P (i + 1).lag - P (i).lag) / (P (i + 1).t - P (i).t); std::abs (s) <= maxSlope) slopes.push_back (s);
        double slope = 0.0, least = 1.0e30;
        for (double s : slopes)
        {
            double cost = 0.0;
            for (size_t i = 0; i + 1 < g.size(); ++i) cost += juce::jmin (0.0003, std::abs (P (i + 1).lag - P (i).lag - s * (P (i + 1).t - P (i).t)));
            if (cost < least - 1.0e-12) { least = cost; slope = s; }
        }

        std::vector<double> rest, change;
        for (size_t i = 0; i < g.size(); ++i) rest.push_back (P (i).lag - slope * P (i).t);
        for (size_t i = 0; i + 1 < g.size(); ++i) change.push_back (std::abs (rest[i + 1] - rest[i]));
        const double tolerance = juce::jmax (0.0004, 6.0 * median (change));

        struct Run { std::vector<size_t> in; double level = 0.0; };
        std::vector<Run> runs;
        for (size_t i = 0; i < g.size(); ++i)
        {
            if (runs.empty() || std::abs (rest[i] - runs.back().level) > tolerance) runs.push_back ({});
            auto& r = runs.back();
            r.in.push_back (i);
            std::vector<double> v;
            for (size_t k = r.in.size() > 5 ? r.in.size() - 5 : 0; k < r.in.size(); ++k) v.push_back (rest[r.in[k]]);
            r.level = median (v);
        }
        std::erase_if (runs, [] (auto& r) { return r.in.size() < 2; });          // un punto suelto es un error de medida
        for (size_t i = 0; i + 1 < runs.size();)
            if (std::abs (runs[i + 1].level - runs[i].level) <= tolerance) { auto& a = runs[i].in; a.insert (a.end(), runs[i + 1].in.begin(), runs[i + 1].in.end()); runs.erase (runs.begin() + (std::ptrdiff_t) i + 1); }
            else ++i;
        if (runs.size() < 2) return {};

        std::vector<Jump> jumps;
        for (size_t i = 0; i + 1 < runs.size(); ++i)
            jumps.push_back ({ 0.5 * (P (runs[i].in.back()).t + P (runs[i + 1].in.front()).t), rest[runs[i + 1].in.front()] - rest[runs[i].in.back()] });

        const auto& longest = *std::max_element (runs.begin(), runs.end(), [&] (auto& a, auto& b) { return P (a.in.back()).t - P (a.in.front()).t < P (b.in.back()).t - P (b.in.front()).t; });
        line.in.clear();
        for (size_t i : longest.in) line.in.push_back (g[i]);
        line.slope = slope;
        line.offset = longest.level;
        return jumps;
    }
}

bool readAt (const Audio& a, double t, double speed, double rate, int n, std::vector<float>& out)
{
    try { Reader (a, rate).read (t, speed, n, out); return true; }
    catch (const Unreadable&) { return false; }
}

//==============================================================================
Master::Master (Audio a) : audio (std::move (a)) {}
Master::~Master() = default;

Result Master::find (const Audio& other, const Options& o, const std::function<bool (double)>& progress)
{
    Result r;
    auto fail = [&r] (Why w) { r = {}; r.why = w; return r; };
    auto tick = [&progress] (double p) { if (progress && ! progress (juce::jlimit (0.0, 1.0, p))) throw Cancelled(); };

    try
    {
        if (audio.length <= 0 || other.length <= 0 || ! audio.read || ! other.read || audio.rate < 8000.0 || other.rate < 8000.0) return fail (Why::unreadable);
        const double LA = audio.seconds(), LB = other.seconds(), shorter = juce::jmin (LA, LB);
        if (shorter < 0.4) return fail (Why::tooShort);

        // 1. Aproximado -------------------------------------------------------------------------------------------------------
        const bool fresh = shape == nullptr;
        const double whole = LB + (fresh ? LA : 0.0);
        if (fresh) shape = std::make_unique<Shape> (audio, [&] (double p) { tick (0.8 * p * LA / whole); });
        const Shape& A = *shape;
        const Shape B (other, [&] (double p) { tick (0.8 * ((fresh ? LA : 0.0) + p * LB) / whole); });
        const int na = A.frames, nb = B.frames;
        if (A.energy.back() < 1.0e-6 || B.energy.back() < 1.0e-6) return fail (Why::silent);

        const int order = orderFor ((size_t) (na + nb + 1));
        const size_t size = (size_t) 1 << order;
        std::vector<float> c;
        {
            juce::dsp::FFT fft (order);
            std::vector<std::complex<float>> in (size), out (size), sum (size);
            for (int b = 0; b < bands; ++b)
            {
                std::fill (in.begin(), in.end(), std::complex<float>());
                for (int i = 0; i < na; ++i) in[(size_t) i].real (A.x[b][(size_t) i]);
                for (int i = 0; i < nb; ++i) in[(size_t) i].imag (B.x[b][(size_t) i]);
                fft.perform (in.data(), out.data(), false);
                for (size_t k = 0; k < size; ++k)
                {
                    const auto u = out[k], v = std::conj (out[(size - k) & (size - 1)]);
                    sum[k] += (u + v) * std::conj ((u - v) * std::complex<float> (0.0f, -1.0f)) * 0.25f;
                }
                tick (0.8 + 0.05 * (b + 1) / bands);
            }
            fft.perform (sum.data(), out.data(), true);
            c.resize (size);
            for (size_t k = 0; k < size; ++k) c[k] = out[k].real();
        }

        // Cada desfase, comparado con lo que saldria por casualidad con lo que se solapan
        const int least = juce::jmax (30, juce::jmin (300, juce::jmin (na, nb) / 2));
        const int firstLag = least - nb, lags = na + nb - 2 * least + 1;
        if (lags < 1) return fail (Why::tooShort);
        std::vector<float> z ((size_t) lags);
        for (int i = 0; i < lags; ++i)
        {
            const int lag = firstLag + i, a0 = juce::jmax (0, lag), a1 = juce::jmin (na, nb + lag);
            const double ea = A.energy[(size_t) a1] - A.energy[(size_t) a0], eb = B.energy[(size_t) (a1 - lag)] - B.energy[(size_t) (a0 - lag)];
            z[(size_t) i] = ea < 1.0e-6 || eb < 1.0e-6 ? 0.0f : (float) (c[(size_t) ((lag + (int) size) % (int) size)] / std::sqrt (ea * eb) * std::sqrt ((double) (a1 - a0)));
        }
        std::vector<double> sizes;
        for (int i = 0; i < lags; i += juce::jmax (1, lags / 200000)) sizes.push_back (std::abs (z[(size_t) i]));
        const double spread = juce::jmax (0.15, median (sizes) / 0.6745);         // siete bandas: al azar, de 0,4 a 1

        std::vector<Candidate> found;
        {
            std::vector<float> left (z);
            const int lo = juce::jlimit (0, lags - 1, (int) std::floor (juce::jlimit (-1.0e6, 1.0e6, o.from) / hop) - firstLag);
            const int hi = juce::jlimit (0, lags - 1, (int) std::ceil (juce::jlimit (-1.0e6, 1.0e6, o.to) / hop) - firstLag);
            // Siempre los mejores, sin exigir nada: en la musica casi todo se parece a si misma. Decide la parte exacta
            for (int n = 0; n < (shorter < 10.0 ? 40 : 14) && lo <= hi; ++n)
            {
                const auto it = std::max_element (left.begin() + lo, left.begin() + hi + 1);
                const int i = (int) (it - left.begin());
                if (*it <= 0.0f) break;
                found.push_back ({ (firstLag + i) * hop, *it / spread });
                for (int k = juce::jmax (lo, i - 20); k <= juce::jmin (hi, i + 20); ++k) left[(size_t) k] = -1.0e9f;
            }
        }
        if (found.empty()) return fail (Why::unrelated);

        // 2. Exacto, en varios puntos -----------------------------------------------------------------------------------------
        const double rate = juce::jmin (48000.0, juce::jmin (audio.rate, other.rate));
        // Ventanas de hasta 1,4 s; en las cortas, mas pequenas para que haya varias: una sola puede enganar, varias de acuerdo no
        const int fineOrder = juce::jlimit (11, 16, (int) std::floor (std::log2 (juce::jmin (shorter / 3.0, 1.4) * rate)));
        Phat phat (fineOrder, rate);
        const double win = phat.size / rate;
        Reader ra (audio, rate), rb (other, rate);
        std::vector<float> wa, wb;

        /** Alrededor de t (segunda toma), el desfase aproximado que mas se parece, con unos segundos de la forma. */
        auto local = [&] (double t, double guess, double reach)
        {
            const int span = 400, mid = (int) (t / hop), g = juce::roundToInt (guess / hop), far = (int) (reach / hop);
            const int b0 = juce::jmax (0, mid - span), b1 = juce::jmin (nb, mid + span);
            double best = -1.0e9;
            int lag = g;
            for (int l = g - far; l <= g + far; ++l)
            {
                const int s = juce::jmax (b0, -l), e = juce::jmin (b1, na - l);
                if (e - s < 150) continue;
                double v = 0.0;
                for (int b = 0; b < bands; ++b)
                {
                    const float *p = A.x[b].data() + s + l, *q = B.x[b].data() + s;
                    float d = 0.0f;
                    for (int i = 0; i < e - s; ++i) d += p[i] * q[i];
                    v += d;
                }
                const double ea = A.energy[(size_t) (e + l)] - A.energy[(size_t) (s + l)];
                v /= std::sqrt (ea + 1.0e-3);
                v *= 1.0 - 0.05 * std::abs (l - g) / (double) (far + 1);        // a igualdad, donde ya se esperaba
                if (v > best) { best = v; lag = l; }
            }
            return lag * hop;
        };

        auto measure = [&] (double t, double lag, double slope, double reach)
        {
            // t: centro de la ventana. La segunda toma se lee a la velocidad de la primera
            ra.read (std::round ((t + lag - win * 0.5) * audio.rate) / audio.rate, 1.0, phat.size, wa);
            const double start = std::round ((t + lag - win * 0.5) * audio.rate) / audio.rate;
            const double speed = 1.0 / (1.0 + slope);
            rb.read (t + (start - (t + lag)) * speed, speed, phat.size, wb);
            std::vector<std::complex<float>> sum ((size_t) phat.size / 2);
            Point p;
            if (phat.add (wa, wb, sum)) p = phat.peak (sum, reach); else p.silent = true;
            p.t = t;
            p.lag += lag;
            return p;
        };

        const bool longEnough = shorter > 4.0;
        const double reach = juce::jmin (0.06, win * 0.25);

        auto measureAll = [&] (double offset, double slope, int most, double around)
        {
            std::vector<Point> points;
            const double a = juce::jmax (0.0, -offset) + win * 0.5, b = juce::jmin (LB, LA - offset) - win * 0.5;
            const int n = b <= a ? 1 : juce::jlimit (1, most, (int) ((b - a) / (win * 0.75)) + 1);
            for (int i = 0; i < n; ++i)
            {
                tick (0.86);
                const double t = b <= a ? 0.5 * (a + b) : n == 1 ? 0.5 * (a + b) : a + (b - a) * i / (n - 1);
                double guess = offset + slope * t;
                if (longEnough && around > 0.0) guess = local (t, guess, around);
                points.push_back (measure (t, guess, slope, reach));
            }
            return points;
        };

        const double maxSlope = o.maxDriftPpm * 1.0e-6;
        struct Tried { Candidate c; std::vector<Point> points; Line line; double score = 0.0, share = 0.0; int heard = 0; };
        std::vector<Tried> tried;

        for (auto& cand : found)
        {
            Tried t { cand, measureAll (cand.offset, 0.0, 13, 0.15 + maxSlope * shorter), {}, 0.0, 0.0, 0 };
            t.line = fit (t.points, maxSlope);
            for (auto& p : t.points) if (! p.silent) ++t.heard;
            t.share = t.heard > 0 ? (double) t.line.in.size() / t.heard : 0.0;
            t.score = (double) t.line.in.size() * t.share;

            // El mismo sitio que otro ya probado (la deriva reparte el parecido entre varios desfases)
            const double mid = 0.5 * (juce::jmax (0.0, -cand.offset) + juce::jmin (LB, LA - cand.offset));
            bool repeated = false;
            for (auto& k : tried)
                if (! k.line.in.empty() && ! t.line.in.empty() && std::abs (k.line.at (mid) - t.line.at (mid)) < 0.03) { repeated = true; if (t.score > k.score) std::swap (k, t); break; }
            if (! repeated) tried.push_back (std::move (t));
        }

        // Una ventana suelta puede dar un pico claro por casualidad (una vocal se parece a otra): hacen falta varias de acuerdo
        auto exact = [&] (const Tried& t)
        {
            if (t.line.in.empty()) return false;
            double top = 0.0;
            for (int i : t.line.in) top = juce::jmax (top, t.points[(size_t) i].clarity);
            const auto n = t.line.in.size();
            return n >= 5 || (n >= 3 && t.share >= 0.5) || (n >= 2 && t.c.z > 7.0 && t.share >= 0.5 && top > 9.0);
        };

        auto best = std::max_element (tried.begin(), tried.end(), [&] (auto& a, auto& b)
        {
            const bool ea = exact (a), eb = exact (b);
            return ea != eb ? eb : ea ? a.score < b.score : a.c.z < b.c.z;
        });

        if (! exact (*best))
        {
            double second = 0.0;
            for (auto& t : tried) if (&t != &*best) second = juce::jmax (second, t.c.z);
            if (best->c.z < 12.0 || best->heard == 0) return fail (Why::unrelated);
            r.trust = Trust::low;
            r.why = Why::rough;
            r.offset = best->c.offset;
            r.error = hop;
            r.from = juce::jmax (0.0, -r.offset);
            r.to = juce::jmin (LB, LA - r.offset);
            r.points = best->heard;
            for (auto& t : tried) if (&t != &*best && t.c.z > 0.8 * best->c.z) r.others.push_back (t.c.offset);
            return r;
        }

        // Encaja tambien en otro sitio? Si el otro cubre justo lo que a este le falta, no es una repeticion: es un salto grande
        std::vector<Jump> far;
        for (auto& t : tried)
        {
            if (&t == &*best || ! exact (t) || t.score < 0.35 * best->score) continue;
            if (std::abs (t.c.offset - best->c.offset) < 0.05) continue;
            double b0 = 1e9, b1 = -1e9, t0 = 1e9, t1 = -1e9;
            for (int i : best->line.in) { b0 = juce::jmin (b0, best->points[(size_t) i].t); b1 = juce::jmax (b1, best->points[(size_t) i].t); }
            for (int i : t.line.in)     { t0 = juce::jmin (t0, t.points[(size_t) i].t);     t1 = juce::jmax (t1, t.points[(size_t) i].t); }
            const double shared = juce::jmin (b1, t1) - juce::jmax (b0, t0);
            const bool complete = best->share < 0.85 && t.share < 0.85 && best->line.in.size() >= 2 && t.line.in.size() >= 2 && shared < 0.0;
            if (complete) far.push_back ({ t0 > b1 ? 0.5 * (b1 + t0) : 0.5 * (t1 + b0), t0 > b1 ? t.line.at (t0) - best->line.at (b1) : best->line.at (b0) - t.line.at (t1) });
            else r.others.push_back (t.line.at (0.5 * (b0 + b1)));
        }

        if (o.expected && ! r.others.empty())           // igual de bien en varios: el que menos lo mueve
            for (auto& t : tried)
                if (exact (t) && t.score >= 0.9 * best->score && std::abs (t.line.offset - *o.expected) < std::abs (best->line.offset - *o.expected))
                {
                    const double was = best->line.offset;
                    best = tried.begin() + (&t - tried.data());
                    r.others.push_back (was);
                    std::erase_if (r.others, [&] (double x) { return std::abs (x - best->line.offset) < 0.03; });
                }

        // 3. Toda la toma, con mas puntos ---------------------------------------------------------------------------------------
        tick (0.9);
        auto points = measureAll (best->line.offset, best->line.slope, 48, 1.5);
        auto line = fit (points, maxSlope);
        if (line.in.empty()) { points = best->points; line = best->line; }
        double error = 0.0, slopeError = 0.0;
        auto spanOf = [&] (const Line& l) { double a = 1e9, b = -1e9; for (int i : l.in) { a = juce::jmin (a, points[(size_t) i].t); b = juce::jmax (b, points[(size_t) i].t); } return b - a; };
        auto jumps = steps (points, maxSlope, line);
        jumps.insert (jumps.end(), far.begin(), far.end());
        std::sort (jumps.begin(), jumps.end(), [] (auto& a, auto& b) { return a.at < b.at; });
        bool sloped = line.in.size() >= 4 && spanOf (line) > 20.0;
        refine (line, points, sloped, error, slopeError);
        int heard = 0;
        for (auto& p : points) if (! p.silent) ++heard;
        const double share = heard > 0 ? (double) line.in.size() / heard : 0.0;

        // 4. Otra vez en los puntos buenos, ya con la velocidad corregida: el pico se afila --------------------------------------
        for (int pass = 0; pass < 2; ++pass)
        {
            std::vector<Point> again;
            for (int i : line.in)
            {
                tick (0.94 + 0.03 * pass);
                const double t = points[(size_t) i].t;
                auto p = measure (t, line.at (t), line.slope, pass == 0 ? 0.004 : 0.002);
                if (! p.silent) again.push_back (p);
            }
            if (again.empty()) break;
            std::vector<double> off;
            for (auto& p : again) off.push_back (p.lag - line.at (p.t));
            const double centre = median (off);
            for (auto& v : off) v = std::abs (v - centre);
            const double limit = juce::jmax (0.00005, 5.0 * median (off));
            Line next = line;
            next.in.clear();
            for (int i = 0; i < (int) again.size(); ++i) if (off[(size_t) i] <= limit) next.in.push_back (i);
            points = std::move (again);
            line = std::move (next);
            sloped = line.in.size() >= 4 && spanOf (line) > 20.0;
            refine (line, points, sloped, error, slopeError);
        }

        // 5. Todos los puntos sumados: el desfase y la polaridad
        std::vector<std::complex<float>> sum ((size_t) phat.size / 2);
        for (int i : line.in)
        {
            tick (0.98);
            const double t = points[(size_t) i].t, lag = line.at (t), start = std::round ((t + lag - win * 0.5) * audio.rate) / audio.rate, speed = 1.0 / (1.0 + line.slope);
            ra.read (start, 1.0, phat.size, wa);
            rb.read (t + (start - (t + lag)) * speed, speed, phat.size, wb);
            phat.add (wa, wb, sum);
        }
        const auto total = phat.peak (sum, 0.002);
        const bool echo = phat.second (sum, total.lag, 0.05) > 0.6;        // un reflejo casi tan fuerte como el sonido directo
        if (std::abs (total.lag) < 0.0005) line.offset += total.lag;
        {
            // El pico del signo contrario mas alto, al lado: si casi empata, la polaridad no se sabe
            auto turned = [&] (double tau) { double s = 0.0; for (int k = phat.low; k <= phat.high; ++k) s += (sum[(size_t) k] * std::polar (1.0f, (float) (2.0 * pi * k * tau / phat.size))).real(); return s; };
            double high = 0.0, low = 0.0;
            for (double tau = -24.0; tau <= 24.0; tau += 0.5) { const double v = turned (total.lag * rate + tau); high = juce::jmax (high, v); low = juce::jmin (low, v); }
            r.polarity = high > -1.3 * low ? Polarity::same : -low > 1.3 * high ? Polarity::inverted : Polarity::unclear;
        }

        r.offset = line.offset;
        r.driftKnown = sloped;
        r.driftPpm = line.slope * 1.0e6;
        r.driftError = slopeError * 1.0e6;
        r.error = juce::jmax (error, 0.02 / rate, echo ? 0.001 : 0.0);
        r.jumps = std::move (jumps);
        r.from = juce::jmax (0.0, -r.offset);
        r.to = juce::jmin (LB, LA - r.offset);
        r.points = heard;
        r.agreeing = juce::roundToInt (share * heard);

        r.trust = share >= 0.6 && r.agreeing >= 3 && ! echo ? Trust::high : Trust::medium;
        r.why = Why::ok;
        if (! r.jumps.empty())       { r.why = Why::jumps; r.trust = Trust::medium; }
        else if (! r.others.empty()) { r.why = Why::repeats; r.trust = Trust::low; }
        tick (1.0);
        return r;
    }
    catch (const Cancelled&)    { return fail (Why::cancelled); }
    catch (const Unreadable&)   { return fail (Why::unreadable); }
}
} // namespace txs::SyncFinder
