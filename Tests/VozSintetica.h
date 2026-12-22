#pragma once
// Una voz inventada para las pruebas, con respiraciones donde se sabe que estan.
#include <juce_audio_formats/juce_audio_formats.h>

/** «Voz» sintetica: armonicos de 130 Hz con forma de vocal, en palabras; respiraciones y eses de ruido, y fondo de sala. */
struct Voz
{
    struct Trozo { double a, b; float db; int que; };       // 0 palabra, 1 respiracion, 2 ese pegada a la palabra
    std::vector<Trozo> trozos;
    juce::Random azar { 7 };
    double paso[4] {}, alto[2] {};

    float operator() (double t)
    {
        double s = 0.0;
        const double ruido = azar.nextDouble() * 2.0 - 1.0;
        // Ruido de respiracion: banda de 500 a 4000 Hz. Ruido de «s»: por encima de 6 kHz
        paso[0] += 0.41 * (ruido - paso[0]); paso[1] += 0.41 * (paso[0] - paso[1]); paso[2] += 0.063 * (paso[1] - paso[2]);
        const double banda = (paso[1] - paso[2]) * 2.2;
        alto[0] += 0.6 * (ruido - alto[0]); alto[1] += 0.6 * (alto[0] - alto[1]);
        const double silbido = ruido - alto[1];

        for (auto& x : trozos)
        {
            if (t < x.a || t >= x.b) continue;
            const double borde = juce::jlimit (0.0, 1.0, juce::jmin (t - x.a, x.b - t) / (x.que == 1 ? 0.06 : 0.02));
            double v = 0.0;
            if (x.que == 0)
                for (int k = 1; k < 24; ++k)
                {
                    const double f = 130.0 * k * (1.0 + 0.02 * std::sin (t * 9.0));
                    v += std::sin (juce::MathConstants<double>::twoPi * 130.0 * k * t + k) * (std::exp (-std::pow ((f - 600.0) / 350.0, 2.0)) + 0.5 * std::exp (-std::pow ((f - 1700.0) / 400.0, 2.0)) + 0.05) * 0.35;
                }
            else
                v = x.que == 1 ? banda : silbido;
            s += v * borde * juce::Decibels::decibelsToGain (x.db);
        }
        return (float) (s + ruido * 0.00006);
    }
};

/** 8 s: una frase fuerte que acaba en «s» larga, respiracion (2,90 a 3,30), una frase floja, respiracion (5,60 a 5,95) y otra fuerte. */
inline juce::File escribirVoz (const juce::File& f, double sr)
{
    Voz voz;
    voz.trozos = { { 0.60, 1.00, -14, 0 }, { 1.10, 1.50, -16, 0 }, { 1.60, 2.00, -13, 0 }, { 2.00, 2.22, -34, 2 },
                   { 2.90, 3.30, -36, 1 },
                   { 3.40, 3.80, -26, 0 }, { 3.90, 4.30, -33, 0 }, { 4.40, 4.90, -25, 0 },
                   { 5.60, 5.95, -40, 1 },
                   { 6.05, 6.50, -15, 0 }, { 6.60, 7.10, -14, 0 } };
    juce::WavAudioFormat wav;
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), sr, 1, 24, {}, 0));
    juce::AudioBuffer<float> b (1, (int) (sr * 8.0));
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, voz (i / sr));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}
