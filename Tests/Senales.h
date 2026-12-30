#pragma once
// Senales inventadas para las pruebas de sincronizar: voz, musica, otro micro, ruido y relojes distintos.
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

using Senal = std::vector<float>;

namespace
{
constexpr double dosPi = juce::MathConstants<double>::twoPi;

/** «Voz»: silabas de duracion, tono y color al azar, con pausas. */
Senal habla (double segundos, double sr, int semilla)
{
    Senal s ((size_t) (segundos * sr), 0.0f);
    juce::Random r (semilla);
    double t = 0.1;
    while (t < segundos - 0.4)
    {
        const double largo = 0.06 + 0.22 * r.nextDouble(), f0 = 100.0 + 140.0 * r.nextDouble(), nivel = 0.05 + 0.3 * r.nextDouble(), centro = 300.0 + 2200.0 * r.nextDouble();
        const bool ruido = r.nextInt (4) == 0;
        const int a = (int) (t * sr), n = (int) (largo * sr);
        double p1 = 0.0, p2 = 0.0;
        const double w = 2.0 * std::sin (juce::MathConstants<double>::pi * juce::jmin (centro, sr * 0.15) / sr);
        double fase = r.nextDouble();
        for (int i = 0; i < n && a + i < (int) s.size(); ++i)
        {
            const double env = std::pow (std::sin (juce::MathConstants<double>::pi * i / n), 0.6);
            fase += f0 * (1.0 + 0.1 * i / n) / sr;
            const double fuente = ruido ? r.nextDouble() * 2.0 - 1.0 : (fase - std::floor (fase)) * 2.0 - 1.0 + 0.1 * (r.nextDouble() * 2.0 - 1.0);
            p1 += w * (fuente - p1 * 0.5 - p2); p2 += w * p1;
            s[(size_t) (a + i)] += (float) (nivel * env * (0.3 * fuente + 0.5 * p2));
        }
        t += largo + (r.nextInt (6) == 0 ? 0.3 + 0.9 * r.nextDouble() : 0.01 + 0.08 * r.nextDouble());
    }
    return s;
}

/** Bateria y bajo en compases de 2 s. Programada: cada compas es identico; tocada: cada golpe es distinto. */
Senal musica (double segundos, double sr, int semilla, bool tocada)
{
    Senal s ((size_t) (segundos * sr), 0.0f);
    for (int n = 0; n * 0.25 < segundos; ++n)
    {
        juce::Random r (tocada ? semilla + n * 7919 : semilla + (n % 8) * 7919);
        const double t = n * 0.25 + (tocada ? 0.012 * (r.nextDouble() - 0.5) : 0.0), nota = 55.0 * std::pow (2.0, (n % 8) / 12.0);
        const double f = (n % 4 == 0 ? 0.6 : n % 4 == 2 ? 0.4 : 0.15) * (tocada ? 0.7 + 0.6 * r.nextDouble() : 1.0);
        for (int i = 0; i < (int) (0.24 * sr); ++i)
        {
            const auto k = (juce::int64) (t * sr) + i;
            if (k < 0 || k >= (juce::int64) s.size()) continue;
            const double x = i / sr;
            s[(size_t) k] += (float) (f * std::exp (-x * 30.0) * (r.nextDouble() * 2.0 - 1.0) + 0.15 * std::exp (-x * 6.0) * std::sin (dosPi * nota * x));
        }
    }
    return s;
}

/** La misma toma leida en t = desfase + i / sr * (1 + ppm): sinc directo, sin usar nada del modulo que se prueba. */
Senal toma (const Senal& s, double srS, double desfase, double segundos, double sr, double ppm = 0.0)
{
    Senal d ((size_t) (segundos * sr), 0.0f);
    const double paso = srS / sr * (1.0 + ppm * 1.0e-6);
    const bool justo = std::abs (paso - 1.0) < 1e-12 && std::abs (desfase * srS - std::round (desfase * srS)) < 1e-6;
    for (size_t i = 0; i < d.size(); ++i)
    {
        const double pos = desfase * srS + (double) i * paso;
        const auto c = (juce::int64) std::floor (pos);
        const double x = pos - (double) c;
        if (justo || x < 1e-9) { const auto k = (juce::int64) std::llround (pos); if (k >= 0 && k < (juce::int64) s.size()) d[i] = s[(size_t) k]; continue; }
        const double seno = std::sin (juce::MathConstants<double>::pi * x);
        double v = 0.0;
        for (int k = -15; k <= 16; ++k)
        {
            const auto j = c + k;
            if (j < 0 || j >= (juce::int64) s.size()) continue;
            const double u = x - k, h = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * u / 17.0);
            v += s[(size_t) j] * ((k & 1) != 0 ? -seno : seno) / (juce::MathConstants<double>::pi * u) * h;
        }
        d[i] = (float) v;
    }
    return d;
}

void ruido (Senal& s, double db, int semilla)       // respecto al nivel de la senal
{
    double e = 0.0;
    for (float v : s) e += (double) v * v;
    const double g = std::sqrt (3.0 * e / (double) juce::jmax ((size_t) 1, s.size())) * std::pow (10.0, db / 20.0);
    juce::Random r (semilla);
    for (float& v : s) v += (float) (g * (r.nextDouble() * 2.0 - 1.0));
}

/** Otro micro: recorta graves y agudos, resuena, y con reflejos de sala. */
void otroMicro (Senal& s, double sr, int semilla, double sala, float nivel)
{
    double g = 0.0, a = 0.0, b1 = 0.0, b2 = 0.0;
    const double kg = dosPi * 250.0 / sr, ka = 1.0 - std::exp (-dosPi * 3500.0 / sr), w = 2.0 * std::sin (juce::MathConstants<double>::pi * 1200.0 / sr);
    for (float& v : s)
    {
        g += kg * (v - g);
        b1 += w * (v - b1 * 0.4 - b2); b2 += w * b1;
        a += ka * ((v - g) + 0.7 * b2 - a);
        v = (float) (a * nivel);
    }
    if (sala <= 0.0) return;
    juce::Random r (semilla);
    const Senal seco (s);
    for (int k = 0; k < 80; ++k)
    {
        const double t = 0.004 + 0.35 * r.nextDouble();
        const float f = (float) (sala * std::exp (-t * 9.0) * (r.nextBool() ? 1.0 : -1.0) * (0.4 + 0.6 * r.nextDouble()));
        for (size_t i = (size_t) (t * sr); i < s.size(); ++i) s[i] += f * seco[i - (size_t) (t * sr)];
    }
}

}
