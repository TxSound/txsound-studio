#include "SameTake.h"

namespace txs::SameTake
{
Result find (const SyncFinder::Audio& master, const SyncFinder::Audio& other, double expected, double reach, const std::function<bool (double)>& progress)
{
    using namespace SyncFinder;
    constexpr double rate = 48000.0;
    constexpr int order = 15, size = 1 << order, maxWindows = 48;
    Result out;
    auto& r = out.found;
    r.offset = expected;

    // El trozo de la segunda que tiene algo enfrente
    const double a = juce::jmax (0.0, -expected), b = juce::jmin (other.seconds(), master.seconds() - expected);
    r.from = a;
    r.to = b;
    if (b - a < 0.05) { r.why = Why::tooShort; return out; }

    const int n = (int) juce::jmin ((double) size - 2.0 * (reach + 0.001) * rate, (b - a) * rate);
    const double step = n / rate;

    // Donde mas suenan las dos: en una bateria, entre golpe y golpe solo hay lo que se cuela de lo demas
    const int spots = juce::jlimit (1, 400, (int) std::floor ((b - a) / step));
    struct Spot { double t, energy; };
    std::vector<Spot> list;
    std::vector<float> x, y;
    double loudest = 0.0;
    for (int i = 0; i < spots; ++i)
    {
        if (progress && ! progress (0.5 * i / spots)) { r.why = Why::cancelled; return out; }
        const double t = spots == 1 ? a : a + (b - a - step) * i / (spots - 1);
        if (! readAt (master, expected + t, 1.0, rate, n, x) || ! readAt (other, t, 1.0, rate, n, y)) { r.why = Why::unreadable; return out; }
        double ex = 0.0, ey = 0.0;
        for (int k = 0; k < n; ++k) { ex += (double) x[(size_t) k] * x[(size_t) k]; ey += (double) y[(size_t) k] * y[(size_t) k]; }
        list.push_back ({ t, std::sqrt (ex * ey) / n });
        loudest = juce::jmax (loudest, list.back().energy);
    }
    if (loudest < 1.0e-10) { r.why = Why::silent; return out; }
    std::sort (list.begin(), list.end(), [] (auto& p, auto& q) { return p.energy > q.energy; });
    if ((int) list.size() > maxWindows) list.resize ((size_t) maxWindows);
    list.erase (std::remove_if (list.begin(), list.end(), [loudest] (auto& s) { return s.energy < loudest * 1.0e-3; }), list.end());

    juce::dsp::FFT fft (order);
    using C = std::complex<float>;
    std::vector<C> in ((size_t) size), X ((size_t) size), Y ((size_t) size), total ((size_t) size), one ((size_t) size);
    std::vector<std::vector<float>> each;
    const int most = juce::jlimit (1, size / 2 - 2, (int) std::ceil (reach * rate));
    const int low = (int) (60.0 * size / rate), high = (int) (12000.0 * size / rate);

    auto lags = [&] (const std::vector<C>& spectrum)
    {
        fft.perform (spectrum.data(), one.data(), true);
        std::vector<float> c ((size_t) (2 * most + 1));
        for (int k = -most; k <= most; ++k) c[(size_t) (k + most)] = one[(size_t) ((k + size) % size)].real();
        return c;
    };
    auto peak = [] (const std::vector<float>& c)
    {
        size_t p = 0;
        for (size_t k = 1; k < c.size(); ++k) if (std::abs (c[k]) > std::abs (c[p])) p = k;
        return p;
    };

    for (size_t i = 0; i < list.size(); ++i)
    {
        if (progress && ! progress (0.5 + 0.5 * (double) i / (double) list.size())) { r.why = Why::cancelled; return out; }
        readAt (master, expected + list[i].t, 1.0, rate, n, x);
        readAt (other, list[i].t, 1.0, rate, n, y);
        auto forward = [&] (const std::vector<float>& v, std::vector<C>& to)
        {
            std::fill (in.begin(), in.end(), C());
            for (int k = 0; k < n; ++k) in[(size_t) k] = v[(size_t) k] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / (float) n));
            fft.perform (in.data(), to.data(), false);
        };
        forward (x, X);
        forward (y, Y);

        // Espectro a medio igualar: del todo, el ruido pesa igual que el golpe; sin igualar, el pico de un bombo es una joroba
        std::vector<C> cross ((size_t) size);
        double sum = 0.0;
        for (int k = low; k < high; ++k)
        {
            const auto c = X[(size_t) k] * std::conj (Y[(size_t) k]);
            const float m = std::abs (c);
            if (m <= 1.0e-20f) continue;
            const auto v = c / std::pow (m, 0.7f);
            cross[(size_t) k] = v;
            cross[(size_t) (size - k)] = std::conj (v);
            sum += std::abs (v);
        }
        if (sum <= 0.0) continue;
        for (int k = low; k < high; ++k) { cross[(size_t) k] /= (float) sum; cross[(size_t) (size - k)] /= (float) sum; total[(size_t) k] += cross[(size_t) k]; total[(size_t) (size - k)] += cross[(size_t) (size - k)]; }
        each.push_back (lags (cross));
    }
    if (each.empty()) { r.why = Why::silent; return out; }

    const auto c = lags (total);
    const auto best = peak (c);
    double lag = (double) best - most;
    if (best > 0 && best + 1 < c.size())
    {
        const double p = std::abs (c[best - 1]), q = std::abs (c[best]), s = std::abs (c[best + 1]), d = p - 2.0 * q + s;
        if (d < 0.0) lag += juce::jlimit (-0.5, 0.5, 0.5 * (p - s) / d);
    }

    r.points = (int) each.size();
    for (auto& w : each) if (const auto p = peak (w); std::abs ((double) p - (double) best) <= 5.0) ++r.agreeing;        // 0,1 ms
    r.offset = expected + lag / rate;
    r.error = 0.5 / rate;
    r.polarity = c[best] > 0.0f ? Polarity::same : Polarity::inverted;
    const double share = (double) r.agreeing / r.points;
    r.trust = share >= 0.7 && r.points >= 3 ? Trust::high : share >= 0.4 ? Trust::medium : Trust::low;
    r.why = r.trust == Trust::low ? Why::rough : Why::ok;
    if (best == 0 || best + 1 == c.size()) { r.trust = Trust::low; r.why = Why::rough; }      // en el borde: esta mas lejos

    // Lo que pasa al sumarlas, las dos al mismo nivel
    double xx = 0.0, yy = 0.0, xy = 0.0;
    for (auto& s : list)
    {
        readAt (master, r.offset + s.t, 1.0, rate, n, x);
        readAt (other, s.t, 1.0, rate, n, y);
        for (int k = 0; k < n; ++k) { const double p = x[(size_t) k], q = y[(size_t) k]; xx += p * p; yy += q * q; xy += p * q; }
    }
    if (xx > 0.0 && yy > 0.0)
    {
        const double k = xy / std::sqrt (xx * yy);
        out.plainDb = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1.0e-6, 1.0 + k)));
        out.turnedDb = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1.0e-6, 1.0 - k)));
    }
    return out;
}
}
