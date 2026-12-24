#include "ClickRepair.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace txs::ClickRepair
{
namespace
{
constexpr double pi = 3.14159265358979323846;

/** Prediccion lineal por autocorrelacion (Levinson-Durbin). a[0] = 1. */
std::vector<double> predictor (const double* x, int n, int order)
{
    std::vector<double> r ((size_t) order + 1, 0.0), a ((size_t) order + 1, 0.0), t;

    for (int k = 0; k <= order; ++k)
        for (int i = k; i < n; ++i)
            r[(size_t) k] += x[i] * x[i - k];

    a[0] = 1.0;
    double e = r[0] * (1.0 + 1.0e-7) + 1.0e-18;

    for (int k = 1; k <= order; ++k)
    {
        double s = r[(size_t) k];
        for (int j = 1; j < k; ++j) s += a[(size_t) j] * r[(size_t) (k - j)];
        const double g = -s / e;
        t = a;
        for (int j = 1; j < k; ++j) a[(size_t) j] = t[(size_t) j] + g * t[(size_t) (k - j)];
        a[(size_t) k] = g;
        e *= 1.0 - g * g;
        if (e <= 0.0) break;
    }

    return a;
}

/** Lo que no se puede predecir de la senal: los clics destacan ahi mucho mas que en la onda. */
std::vector<float> residual (const float* x, int n, double sr, const Stop& stop)
{
    std::vector<float> r ((size_t) n, 0.0f);
    const int order = sr > 60000.0 ? 32 : 24, hop = (int) (0.02 * sr), win = 2 * hop;
    std::vector<double> w ((size_t) win);

    for (int at = 0; at < n; at += hop)
    {
        if (stop && stop()) return {};

        for (int i = 0; i < win; ++i)
        {
            const int k = at - hop / 2 + i;
            w[(size_t) i] = (k >= 0 && k < n ? (double) x[k] : 0.0) * (0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / win));
        }

        const auto a = predictor (w.data(), win, order);

        for (int i = at; i < std::min (n, at + hop); ++i)
        {
            double s = 0.0;
            for (int k = 0; k <= order && k <= i; ++k) s += a[(size_t) k] * x[i - k];
            r[(size_t) i] = (float) s;
        }
    }

    return r;
}

/** Graves por debajo de f, sin retardo (FIR simetrico). */
std::vector<float> lowBand (const float* x, int n, double sr, double f)
{
    const int half = (int) (0.0014 * sr);
    std::vector<double> h ((size_t) half + 1);
    double sum = 0.0;

    for (int i = 0; i <= half; ++i)
    {
        const double u = 2.0 * f / sr, v = i == 0 ? u : std::sin (pi * u * i) / (pi * i);
        h[(size_t) i] = v * (0.54 + 0.46 * std::cos (pi * i / half));
        sum += (i == 0 ? 1.0 : 2.0) * h[(size_t) i];
    }

    for (auto& v : h) v /= sum;
    std::vector<float> y ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        double s = h[0] * x[i];
        for (int k = 1; k <= half; ++k)
            s += h[(size_t) k] * ((i - k >= 0 ? x[i - k] : 0.0f) + (i + k < n ? x[i + k] : 0.0f));
        y[(size_t) i] = (float) s;
    }

    return y;
}

std::vector<float> highBand (const float* x, int n, double sr)
{
    auto y = lowBand (x, n, sr, 2000.0);
    for (int i = 0; i < n; ++i) y[(size_t) i] = x[i] - y[(size_t) i];
    return y;
}

/** El cuarto valor mas alto alrededor, sin contar lo que esta al lado. Los pulsos de la voz se repiten cada pocos
    milisegundos: un clic tiene que sobresalir de ellos, no de la media. */
float around (const std::vector<float>& cells, int at, int reach, int skip)
{
    std::array<float, 4> top {};

    for (int k = std::max (0, at - reach); k <= std::min ((int) cells.size() - 1, at + reach); ++k)
    {
        if (std::abs (k - at) <= skip) continue;
        const float v = cells[(size_t) k];
        if (v <= top[3]) continue;
        top[3] = v;
        for (int j = 3; j > 0 && top[(size_t) j] > top[(size_t) j - 1]; --j) std::swap (top[(size_t) j], top[(size_t) j - 1]);
    }

    return top[3];
}

float db (double ratio)     { return (float) (20.0 * std::log10 (std::max (ratio, 1.0e-9))); }

/** Rehace x[a, b) para que sea lo mas predecible posible desde los dos lados (minimos cuadrados, Janssen). */
void interpolate (std::vector<double>& x, int a, int b, int order)
{
    const int n = (int) x.size(), m = b - a;
    const double x0 = a > 0 ? x[(size_t) a - 1] : 0.0, x1 = b < n ? x[(size_t) b] : 0.0;
    for (int i = 0; i < m; ++i) x[(size_t) (a + i)] = x0 + (x1 - x0) * (i + 1) / (m + 1);

    std::vector<double> c ((size_t) order + 1), L ((size_t) m * (size_t) (order + 1)), rhs ((size_t) m);

    for (int pass = 0; pass < 4; ++pass)
    {
        const auto p = predictor (x.data(), n, order);
        for (int k = 0; k <= order; ++k)
        {
            c[(size_t) k] = 0.0;
            for (int j = 0; j + k <= order; ++j) c[(size_t) k] += p[(size_t) j] * p[(size_t) (j + k)];
        }
        c[0] *= 1.0 + 1.0e-9;

        for (int i = 0; i < m; ++i)
        {
            double s = 0.0;
            for (int k = -order; k <= order; ++k)
            {
                const int j = a + i + k;
                if ((j >= a && j < b) || j < 0 || j >= n) continue;
                s -= c[(size_t) std::abs (k)] * x[(size_t) j];
            }
            rhs[(size_t) i] = s;
        }

        // Cholesky en banda: L(i, j) guardada en L[i][i - j]
        auto at = [&] (int i, int j) -> double& { return L[(size_t) i * (size_t) (order + 1) + (size_t) (i - j)]; };
        bool good = true;
        for (int i = 0; i < m && good; ++i)
            for (int j = std::max (0, i - order); j <= i; ++j)
            {
                double s = c[(size_t) (i - j)];
                for (int k = std::max ({ 0, i - order, j - order }); k < j; ++k) s -= at (i, k) * at (j, k);
                if (i == j) { if (s <= 0.0) { good = false; break; } at (i, i) = std::sqrt (s); }
                else        at (i, j) = s / at (j, j);
            }
        if (! good) return;

        for (int i = 0; i < m; ++i)
        {
            for (int k = std::max (0, i - order); k < i; ++k) rhs[(size_t) i] -= at (i, k) * rhs[(size_t) k];
            rhs[(size_t) i] /= at (i, i);
        }
        for (int i = m; --i >= 0;)
        {
            for (int k = i + 1; k <= std::min (m - 1, i + order); ++k) rhs[(size_t) i] -= at (k, i) * rhs[(size_t) k];
            rhs[(size_t) i] /= at (i, i);
        }
        for (int i = 0; i < m; ++i) x[(size_t) (a + i)] = rhs[(size_t) i];
    }
}
/** Hasta donde llega de verdad un clic. Al buscarlo, el modelo se calcula con el clic dentro y puede darlo por normal antes
    de que acabe; aqui se calcula sin el, con lo de alrededor, y se alarga mientras no encaje. */
void refine (const float* x, int n, double sr, int maxLen, int& a, int& b)
{
    const int order = 32, reach = (int) (0.02 * sr), cell = std::max (8, (int) (0.001 * sr)), gap = std::max (4, (int) (0.00015 * sr));
    const int from = std::max (0, a - reach - 2 * maxLen), to = std::min (n, b + reach + 2 * maxLen);

    for (int pass = 0; pass < 3; ++pass)
    {
        std::vector<double> w (x + from, x + to);
        interpolate (w, a - from, b - from, order);
        const auto p = predictor (w.data(), (int) w.size(), order);
        auto misfit = [&] (int i, bool forward)         // hacia delante o hacia atras: cada borde, mirando desde fuera
        {
            double s = x[i];
            for (int k = 1; k <= order; ++k)
            {
                const int j = forward ? i - k : i + k;
                if (j < from || j >= to) return 0.0f;
                s += p[(size_t) k] * (j >= a && j < b ? w[(size_t) (j - from)] : (double) x[j]);
            }
            return (float) std::abs (s);
        };

        std::vector<float> cells;
        for (int k = from + order; k + cell < to - order; k += cell)
        {
            if (k + cell > a && k < b) continue;
            float top = 0.0f;
            for (int i = k; i < k + cell; ++i) top = std::max (top, misfit (i, i < a));
            cells.push_back (top);
        }
        if (cells.size() < 8) return;
        const float limit = std::max (1.2f * around (cells, (int) cells.size() / 2, (int) cells.size(), -1), 3.0e-5f);

        int na = a, nb = b;
        for (int i = a - 1, quiet = 0; i >= from && quiet <= gap && a - i <= maxLen; --i) { if (misfit (i, false) > limit) { na = i; quiet = 0; } else ++quiet; }
        for (int i = b, quiet = 0; i < to && quiet <= gap && i - b <= maxLen; ++i)        { if (misfit (i, true) > limit) { nb = i + 1; quiet = 0; } else ++quiet; }
        if (na == a && nb == b) return;
        a = na; b = nb;
    }
}

/** Limites de la sensibilidad: cuantas veces tiene que sobresalir al 0 y al 100 %. */
constexpr double clickOver[] { 16.0, 2.2 }, mouthOver[] { 10.0, 1.7 };

double overOf (Kind k, float sensitivity)
{
    const auto& o = k == Kind::click ? clickOver : mouthOver;
    return o[0] * std::pow (o[1] / o[0], sensitivity / 100.0);
}

/** all: en vez de clics, lo que sobresale cada golpe. */
std::vector<Click> detectClicks (const float* x, int n, double sr, const Settings& s, const Stop& stop, std::vector<float>* all = nullptr)
{
    const auto r = residual (x, n, sr, stop);
    if (r.empty()) return {};

    const int cell = std::max (8, (int) (0.001 * sr)), cells = n / cell;
    std::vector<float> peak ((size_t) cells, 0.0f);
    for (int k = 0; k < cells; ++k)
        for (int i = 0; i < cell; ++i) peak[(size_t) k] = std::max (peak[(size_t) k], std::abs (r[(size_t) (k * cell + i)]));

    const double over = overOf (Kind::click, s.sensitivity);
    const int maxLen = std::max (4, (int) (s.maxMs * 0.001 * sr)), reach = 25;
    std::vector<Click> found;

    for (int k = 0; k < cells; ++k)
    {
        if (stop && (k & 1023) == 0 && stop()) return {};
        const float top = peak[(size_t) k];
        if (top < 1.0e-4f) continue;                                    // -80 dBFS: no se oye
        if ((k > 0 && peak[(size_t) k - 1] > top) || (k + 1 < cells && peak[(size_t) k + 1] >= top)) continue;

        const float ref = std::max (around (peak, k, reach, 2), 1.0e-5f);
        if (all != nullptr) { all->push_back (db (top / ref)); continue; }
        if (top < over * ref) continue;

        int c = k * cell;
        for (int i = c; i < (k + 1) * cell; ++i) if (std::abs (r[(size_t) i]) > std::abs (r[(size_t) c])) c = i;

        // Hasta donde llega: mientras siga sobresaliendo (con huecos de hasta 0,15 ms)
        const float edge = std::max (1.3f * ref, 0.04f * top);
        const int gap = std::max (4, (int) (0.00015 * sr));
        int a = c, b = c;
        for (int i = c, quiet = 0; i >= 0 && quiet <= gap && c - i <= maxLen; --i) { if (std::abs (r[(size_t) i]) > edge) { a = i; quiet = 0; } else ++quiet; }
        for (int i = c, quiet = 0; i < n && quiet <= gap && i - c <= maxLen; ++i) { if (std::abs (r[(size_t) i]) > edge) { b = i; quiet = 0; } else ++quiet; }
        if (b - a + 1 > maxLen) continue;

        // La cola del clic, hasta que se pierde en lo que lo rodea: si no, en un silencio se seguiria oyendo
        const float tail = 1.5f * ref;
        for (int i = a, quiet = 0; i >= 0 && quiet <= gap && c - i <= 2 * maxLen; --i) { if (std::abs (r[(size_t) i]) > tail) { a = i; quiet = 0; } else ++quiet; }
        for (int i = b, quiet = 0; i < n && quiet <= gap && i - c <= 2 * maxLen; ++i) { if (std::abs (r[(size_t) i]) > tail) { b = i; quiet = 0; } else ++quiet; }

        const int pad = std::max (2, (int) (0.00008 * sr));
        a = std::max (0, a - pad);
        b = std::min (n, b + 1 + pad);
        refine (x, n, sr, maxLen, a, b);
        found.push_back ({ a, b, 0, db (top / ref), true });
    }

    return found;
}

std::vector<Click> detectMouth (const float* x, int n, double sr, const Settings& s, const Stop& stop, std::vector<float>* all = nullptr)
{
    const auto h = highBand (x, n, sr);
    if (stop && stop()) return {};

    const int cell = std::max (8, (int) (0.0005 * sr)), cells = n / cell;
    std::vector<float> level ((size_t) cells, 0.0f), full ((size_t) cells, 0.0f);
    for (int k = 0; k < cells; ++k)
    {
        double e = 0.0, f = 0.0;
        for (int i = k * cell; i < (k + 1) * cell; ++i) { e += (double) h[(size_t) i] * h[(size_t) i]; f += (double) x[i] * x[i]; }
        level[(size_t) k] = (float) std::sqrt (e / cell);
        full[(size_t) k] = (float) std::sqrt (f / cell);
    }

    auto mean = [&] (const std::vector<float>& v, int a, int b)
    {
        double t = 0.0; int c = 0;
        for (int k = std::max (0, a); k < std::min (cells, b); ++k) { t += (double) v[(size_t) k] * v[(size_t) k]; ++c; }
        return c > 0 ? std::sqrt (t / c) : 0.0;
    };

    const double over = all != nullptr ? 0.0 : overOf (Kind::mouth, s.sensitivity);
    const int maxCells = std::max (2, (int) std::lround (s.maxMs * 0.001 * sr / cell)), reach = 70;     // 35 ms
    std::vector<Click> found;
    int next = 0;

    for (int k = 1; k + 1 < cells; ++k)
    {
        if (stop && (k & 2047) == 0 && stop()) return {};
        const float top = level[(size_t) k];
        if (k < next || top < 1.0e-4f || level[(size_t) k - 1] > top || level[(size_t) k + 1] >= top) continue;

        const float ref = std::max (around (level, k, reach, maxCells), 1.0e-5f);
        if (all != nullptr && top < 1.3f * ref) { all->push_back (db (top / ref)); continue; }     // ni de lejos: no hace falta mirar mas
        if (top < over * ref) continue;

        const float edge = std::max (1.2f * ref, 0.1f * top);
        int a = k, b = k;
        while (a > 0 && k - a <= maxCells && level[(size_t) a - 1] > edge) --a;
        while (b + 1 < cells && b - k <= maxCells && level[(size_t) b + 1] > edge) ++b;
        if (b - a + 1 > maxCells) continue;
        while (a > 0 && k - a <= 2 * maxCells && level[(size_t) a - 1] > 1.3f * ref) --a;       // la cola
        while (b + 1 < cells && b - k <= 2 * maxCells && level[(size_t) b + 1] > 1.3f * ref) ++b;

        // Una p, una t o una k tambien son un golpe corto, pero detras arranca la vocal: eso es habla y no se toca
        const double before = mean (full, a - 80, a - 4), after = mean (full, b + 6, b + 90);
        if (after > 3.0 * before && after > 0.0015 && after > 0.6 * mean (full, a, b + 1)) continue;
        if (all != nullptr) { all->push_back (db (top / ref)); next = b + 2; continue; }

        found.push_back ({ std::max (0, (a - 1) * cell), std::min (n, (b + 2) * cell), 0, db (top / ref), true });
        next = b + 2;
    }

    return found;
}

} // namespace

std::vector<Click> detect (const float* x, int n, double sr, const Settings& s, const Stop& stop)
{
    if (n < (int) (0.05 * sr)) return {};
    auto v = s.kind == Kind::click ? detectClicks (x, n, sr, s, stop) : detectMouth (x, n, sr, s, stop);

    // Los que se tocan, juntos
    std::vector<Click> r;
    for (auto& c : v)
    {
        if (! r.empty() && c.start <= r.back().end)
        {
            r.back().end = std::max (r.back().end, c.end);
            r.back().excessDb = std::max (r.back().excessDb, c.excessDb);
        }
        else
            r.push_back (c);
    }
    return r;
}

void collect (const float* x, int n, double sr, Kind kind, std::vector<float>& excess, const Stop& stop)
{
    if (n < (int) (0.05 * sr)) return;
    const auto s = Settings::defaults (kind);
    if (kind == Kind::click) detectClicks (x, n, sr, s, stop, &excess);
    else                     detectMouth (x, n, sr, s, stop, &excess);
}

float suggest (std::vector<float> v, Kind kind, float strength)
{
    const auto base = Settings::defaults (kind).sensitivity;
    if (v.size() < 60) return std::min (100.0f, std::max (0.0f, base + 12.0f * strength));

    // Lo normal de esta grabacion: la mitad central de los golpes dice cuanto suelen sobresalir y cuanto varian. Los clics
    // son pocos y no la mueven. Un clic tiene que quedar claramente fuera.
    std::sort (v.begin(), v.end());
    auto at = [&v] (double q) { return (double) v[(size_t) std::min ((double) v.size() - 1.0, q * (double) v.size())]; };
    const double middle = at (0.5), spread = std::max (0.6, (at (0.84) - at (0.16)) * 0.5);
    double limit = middle + (kind == Kind::click ? 4.6 : 4.2) * spread;

    // Y mejor donde haya un hueco: entre lo ultimo normal y el primer clic
    double best = 0.0, chosen = limit;
    for (size_t i = 1; i < v.size(); ++i)
    {
        const double a = v[i - 1], b = v[i];
        if (b < limit - 1.0 || a > limit + 5.0) continue;
        if (b - a > best) { best = b - a; chosen = std::min (0.5 * (a + b), a + 3.0); }
    }
    if (best > 0.8) limit = std::max (chosen, limit - 1.0);

    limit -= 2.0 * strength;
    const auto& o = kind == Kind::click ? clickOver : mouthOver;
    const double s = 100.0 * std::log (std::pow (10.0, limit / 20.0) / o[0]) / std::log (o[1] / o[0]);
    return (float) std::min (92.0, std::max (15.0, s));
}

void repair (float* x, int n, double sr, const std::vector<Click>& clicks, Kind kind, const Stop& stop)
{
    const int around = (int) (0.025 * sr), order = kind == Kind::click ? 40 : 32, fade = std::max (4, (int) (0.0004 * sr));

    for (auto& c : clicks)
    {
        if (stop && stop()) return;
        const int a = std::max (0, c.start), b = std::min (n, c.end);
        if (! c.on || b - a < 1) continue;

        const int margin = kind == Kind::mouth ? (int) (0.0015 * sr) : 0;       // para el filtro
        const int from = std::max (0, a - around - margin), to = std::min (n, b + around + margin);
        std::vector<double> w ((size_t) (to - from));

        if (kind == Kind::click)
        {
            for (int i = from; i < to; ++i) w[(size_t) (i - from)] = x[i];
            interpolate (w, a - from, b - from, order);
            for (int i = a; i < b; ++i) x[i] = (float) w[(size_t) (i - from)];
            continue;
        }

        auto h = highBand (x + from, to - from, sr);

        // En un silencio, los graves del clic tambien sobresalen: entonces se rehace a toda banda
        {
            const int cell = std::max (8, (int) (0.001 * sr));
            double inside = 0.0, outside = 0.0;
            for (int k = from + margin; k + cell <= to - margin; k += cell)
            {
                double e = 0.0;
                for (int i = k; i < k + cell; ++i) e += std::pow (x[i] - h[(size_t) (i - from)], 2.0);
                (k + cell > a && k < b ? inside : outside) = std::max (k + cell > a && k < b ? inside : outside, e);
            }
            if (inside > 4.0 * outside)
                h.assign (x + from, x + to);
        }

        for (size_t i = 0; i < w.size(); ++i) w[i] = h[i];
        interpolate (w, a - from, b - from, order);
        for (int i = a; i < b; ++i)
        {
            const float g = std::min (1.0f, (float) std::min (i - a + 1, b - i) / (float) fade);
            x[i] += g * (float) (w[(size_t) (i - from)] - h[(size_t) (i - from)]);
        }
    }
}
} // namespace txs::ClickRepair
