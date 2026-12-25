#include "MeterDetector.h"

namespace txs
{

static float toDb (double level)        { return level > 1.0e-5 ? (float) (20.0 * std::log10 (level)) : -100.0f; }

void MeterDetector::start (Kind k, double sr)
{
    current = k;
    rate = sr;
    for (auto& s : slots) s.fill (0.0);
    inSlot = slot = 0;

    for (int c = 0; c < 2; ++c)
    {
        sum[c] = env[c] = speed[c] = 0.0;
        reading[c] = -100.0f;
    }

    const double pi = juce::MathConstants<double>::pi;

    if (k == Kind::rms || k == Kind::kSystem)
    {
        slotLength = juce::roundToInt (sr * 0.01);
        used = k == Kind::rms ? 30 : 60;
    }
    else if (isLoudness (k))
    {
        slotLength = juce::roundToInt (sr * 0.1);
        used = k == Kind::momentary ? 4 : 30;

        for (auto& w : weighting) w.prepare (sr);
    }
    else if (k == Kind::vu)
    {
        w = 13.5;
        damping = 0.81;
    }
    else
    {
        // El tiempo de carga esta ajustado para que las rafagas de la norma lean lo que deben (MezclaTests)
        const bool ebu = k == Kind::ppmEbu;
        attack = 1.0 - std::exp (-1.0 / ((ebu ? 0.0024 : 0.0014) * sr));
        release = std::pow (10.0, -(ebu ? 24.0 / 2.8 : 20.0 / 1.7) / (20.0 * sr));
    }
}

void MeterDetector::finishSlot()
{
    const bool loud = isLoudness (current);
    double both = 0.0;

    for (int c = 0; c < 2; ++c)
    {
        slots[(size_t) c][(size_t) slot] = sum[c] / slotLength;
        sum[c] = 0.0;
        double mean = 0.0;
        for (int i = 0; i < used; ++i) mean += slots[(size_t) c][(size_t) i];
        mean /= used;
        both += mean;

        if (! loud)
            reading[c] = toDb (std::sqrt (mean * (current == Kind::kSystem ? 2.0 : 1.0)));
    }

    if (loud)
        reading[0] = reading[1] = both > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (both)) : -100.0f;

    slot = (slot + 1) % used;
    inSlot = 0;
}

void MeterDetector::process (const float* l, const float* r, int num, double sampleRate, float gain)
{
    const int mine = own;
    const auto k = mine >= 0 ? (Kind) mine : kind();

    if (l == nullptr || num <= 0 || sampleRate <= 0.0)
        return;

    if (k != current || sampleRate != rate)
        start (k, sampleRate);

    if (k == Kind::peak)
        return;

    lastTime = juce::Time::getApproximateMillisecondCounter();
    const float* in[2] { l, r != nullptr ? r : l };

    if (k == Kind::rms || k == Kind::kSystem || isLoudness (k))
    {
        const bool loud = isLoudness (k);

        for (int i = 0; i < num; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                double v = (double) in[c][i] * gain;
                if (loud) v = weighting[c].run (v);
                sum[c] += v * v;
            }

            if (++inSlot >= slotLength)
                finishSlot();
        }

        return;
    }

    for (int c = 0; c < 2; ++c)
    {
        double e = env[c], s = speed[c], top = 0.0;

        if (k == Kind::vu)
        {
            const double dt = 1.0 / rate;

            for (int i = 0; i < num; ++i)
            {
                const double x = std::abs ((double) in[c][i] * gain) * juce::MathConstants<double>::halfPi;     // un seno lee su pico
                s += dt * (w * w * (x - e) - 2.0 * damping * w * s);
                e += dt * s;
            }

            top = juce::jmax (0.0, e);
        }
        else
        {
            for (int i = 0; i < num; ++i)
            {
                const double x = std::abs ((double) in[c][i] * gain);
                e = x > e ? e + attack * (x - e) : e * release;
                top = juce::jmax (top, e);
            }
        }

        env[c] = e < 1.0e-9 ? 0.0 : e;
        speed[c] = std::abs (s) < 1.0e-12 ? 0.0 : s;
        reading[c] = toDb (top);
    }
}

} // namespace txs
