#pragma once

#include <juce_core/juce_core.h>

namespace txs
{

/** Ponderacion K de BS.1770 (un canal), para cualquier frecuencia de muestreo. */
struct KWeighting
{
    void prepare (double sampleRate)
    {
        const double pi = juce::MathConstants<double>::pi;
        {
            const double g = 3.999843853973347, q = 0.7071752369554196, t = std::tan (pi * 1681.974450955533 / sampleRate);
            const double vh = std::pow (10.0, g / 20.0), vb = std::pow (vh, 0.4996667741545416), a0 = 1.0 + t / q + t * t;
            shelf = { (vh + vb * t / q + t * t) / a0, 2.0 * (t * t - vh) / a0, (vh - vb * t / q + t * t) / a0,
                      2.0 * (t * t - 1.0) / a0, (1.0 - t / q + t * t) / a0 };
        }
        {
            const double q = 0.5003270373238773, t = std::tan (pi * 38.13547087602444 / sampleRate), a0 = 1.0 + t / q + t * t;
            highPass = { 1.0, -2.0, 1.0, 2.0 * (t * t - 1.0) / a0, (1.0 - t / q + t * t) / a0 };
        }
    }

    double run (double x)       { return highPass.run (shelf.run (x)); }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        double run (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    Biquad shelf, highPass;
};

} // namespace txs
