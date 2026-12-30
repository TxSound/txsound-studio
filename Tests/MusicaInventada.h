#pragma once
// Musicas inventadas de las que se sabe donde esta cada compas, para probar MusicFit (0.71).
#include "engine/MusicFit.h"
#include <cmath>

namespace
{
namespace MusicFit = txs::MusicFit;

struct Musica
{
    MusicFit::Audio audio;
    juce::String nombre;
    double inicio = 0.0, pulso = 0.5, cambio = -1.0;       // donde cae el primer uno; cuando cambia de tonalidad
    int metre = 4;
    bool sinPulso = false;
};

struct Pinta { double bpm; int metre; int compases; bool cambia; bool bateria; bool arpegio; bool cantada; bool sinPulso; double entrada; };

Musica inventar (const Pinta& f, int semilla)
{
    Musica m;
    juce::Random azar (semilla * 7919 + 13);
    const double sr = 44100.0, pulso = 60.0 / f.bpm, compas = pulso * f.metre;
    m.pulso = pulso;
    m.metre = f.metre;
    m.inicio = f.entrada;
    m.sinPulso = f.sinPulso;
    const double fin = f.entrada + f.compases * compas;
    m.audio.rate = sr;
    m.audio.samples.setSize (2, (int) ((fin + 3.2) * sr));
    m.audio.samples.clear();
    auto& b = m.audio.samples;
    const int total = b.getNumSamples();

    auto nota = [&] (double t, double dur, double midi, float vol, int brillo, double ataque, double caida, float pan)
    {
        const double hz = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
        const int a = (int) (t * sr), n = (int) ((dur + 4.0 * caida) * sr);
        for (int i = 0; i < n && a + i < total; ++i)
        {
            if (a + i < 0) continue;
            const double s = i / sr, env = std::min (1.0, s / ataque) * (s < dur ? 1.0 : std::exp (-(s - dur) / caida));
            double v = 0.0;
            for (int h = 1; h <= brillo && hz * h < 12000.0; ++h) v += std::sin (juce::MathConstants<double>::twoPi * hz * h * (t + s)) / (h * 1.4);
            b.addSample (0, a + i, (float) (v * env) * vol * (1.0f - pan));
            b.addSample (1, a + i, (float) (v * env) * vol * (1.0f + pan));
        }
    };
    auto golpe = [&] (double t, int cual, float vol)
    {
        const int a = (int) (t * sr), n = (int) ((cual == 0 ? 0.22 : cual == 1 ? 0.16 : 0.05) * sr);
        float antes = 0.0f;
        for (int i = 0; i < n && a + i < total; ++i)
        {
            if (a + i < 0) continue;
            const double s = i / sr;
            const float r = azar.nextFloat() * 2.0f - 1.0f;
            float v = 0.0f;
            if (cual == 0) v = (float) (std::sin (juce::MathConstants<double>::twoPi * (50.0 * s + 7.0 * (1.0 - std::exp (-s * 30.0)))) * std::exp (-s * 16.0));
            else if (cual == 1) v = (float) (0.7 * r * std::exp (-s * 26.0) + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 190.0 * s) * std::exp (-s * 30.0));
            else { v = (float) ((r - antes) * std::exp (-s * 90.0)); antes = r; }
            b.addSample (0, a + i, v * vol);
            b.addSample (1, a + i, v * vol);
        }
    };

    // Entrada, estrofa, estribillo, estrofa, estribillo y final. Cada parte con sus acordes
    const int grados[4][4] { { 0, 5, 3, 4 }, { 0, 3, 4, 0 }, { 5, 3, 0, 4 }, { 0, 4, 5, 3 } };
    const int escala[] { 0, 2, 4, 5, 7, 9, 11 };
    const int tono = azar.nextInt (12), una = azar.nextInt (2), dos = 2 + azar.nextInt (2);
    const int cambioEn = f.cambia ? (f.compases * 5 / 8) / 4 * 4 : 1 << 20;
    if (f.cambia) m.cambio = f.entrada + cambioEn * compas;
    int melodia[8];
    for (auto& x : melodia) x = azar.nextInt (5);

    for (int c = 0; c < f.compases; ++c)
    {
        const int parte = c / 4;
        const bool intro = c < 2, estribillo = parte % 2 == 1, ultimo = c == f.compases - 1;
        const int raiz = 48 + tono + (c >= cambioEn ? 3 : 0);
        const int g = ultimo ? 0 : grados[estribillo ? dos : una][c % 4];
        const double t = f.entrada + c * compas;
        auto grado = [&] (int k) { return raiz + escala[k % 7] + 12 * (k / 7); };
        const float fuerza = estribillo ? 1.0f : 0.72f;
        const double dur = ultimo ? 0.6 : compas * 0.97, caida = ultimo ? 0.55 : 0.05;

        if (f.sinPulso)
        {
            for (int k : { 0, 2, 4 }) nota (t + azar.nextFloat() * 0.8, compas * 1.4, grado (g + k), 0.05f, 4, 1.2, 0.8, 0.0f);
            continue;
        }
        for (int k : { 0, 2, 4 }) nota (t, dur, grado (g + k) + 12, 0.035f * fuerza, 6, 0.01, caida, (float) (k - 2) * 0.2f);
        nota (t, ultimo ? 0.6 : pulso * 0.9, grado (g) - 12, 0.14f, 3, 0.005, ultimo ? 0.5 : 0.06, 0.0f);
        if (ultimo) { if (f.bateria) golpe (t, 0, 0.5f); continue; }

        for (int p = 0; p < f.metre; ++p)
        {
            const double q = t + p * pulso;
            if (p > 0) nota (q, pulso * 0.8, grado (g + (p == 2 ? 4 : 0)) - 12, 0.11f, 3, 0.005, 0.05, 0.0f);
            if (f.bateria && ! intro)
            {
                const bool uno = p == 0, contra = f.metre == 4 ? p % 2 == 1 : p > 0;
                if (uno || (f.metre == 4 && p == 2)) golpe (q, 0, uno ? 0.5f : 0.4f);
                if (contra) golpe (q, 1, f.metre == 4 ? 0.3f : 0.16f);
                for (int e = 0; e < 2; ++e) golpe (q + e * pulso * 0.5, 2, e == 0 ? 0.08f : 0.05f);
            }
            if (f.arpegio) for (int e = 0; e < 2; ++e) nota (q + e * pulso * 0.5, pulso * 0.3, grado (g + 2 * ((p * 2 + e) % 4)) + 12, 0.05f * fuerza, 5, 0.004, 0.12, 0.3f);
            if (! intro && (estribillo || f.cantada)) nota (q, pulso * 0.85, grado (g + melodia[(p + (c % 2) * 4) % 8]) + 24, f.cantada ? 0.09f : 0.045f, f.cantada ? 12 : 4, 0.03, 0.06, -0.2f);
        }
    }
    b.applyGain (juce::Decibels::decibelsToGain (-3.0f) / std::max (0.01f, b.getMagnitude (0, total)));
    m.nombre << juce::roundToInt (f.bpm) << " bpm, " << f.metre << "/4, " << juce::String (total / sr, 1) << " s" << (f.cambia ? ", cambia de tono" : "") << (f.bateria ? "" : ", sin bateria") << (f.cantada ? ", con melodia de voz" : "") << (f.sinPulso ? ", sin pulso" : "");
    return m;
}

/** Cuanto se va el compas al saltar, en segundos. */
double desvio (const Musica& m, const MusicFit::Join& j)
{
    const double compas = m.pulso * m.metre, d = std::fmod (j.in - j.out, compas);
    return std::min (std::abs (d), std::abs (compas - std::abs (d)));
}
}
