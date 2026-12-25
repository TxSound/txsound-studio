#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <optional>
#include "KWeighting.h"

namespace txs
{

/**
    Lo que leen los medidores cuando no es el pico: RMS, K-System, sonoridad (LUFS), VU y PPM (0.28).

    Una por medidor. La alimenta el hilo de audio y no reserva memoria. Solo calcula el tipo elegido en ese momento: el
    general o, si su canal tiene uno propio (0.59), ese.
      - rms: ventana de 300 ms. Un seno lee 3 dB menos que su pico.
      - kSystem: ventana de 600 ms, +3 dB (AES-17): un seno lee su pico, como pide el K-System.
      - vu: aguja de 300 ms con un 1 a 1,5 % de rebase (IEC 60268-17). Un seno lee su pico.
      - ppmEbu: PPM de tipo II (IEC 60268-10): 10 ms de tono leen 2 dB menos; cae 24 dB en 2,8 s.
      - ppmDin: PPM de tipo I: 5 ms de tono leen 2 dB menos; cae 20 dB en 1,7 s.
      - momentary y shortTerm: BS.1770, 400 ms y 3 s, los dos canales juntos. Un solo canal cuenta como si sonara por los dos.
*/
class MeterDetector
{
public:
    enum class Kind { peak, rms, kSystem, vu, ppmEbu, ppmDin, momentary, shortTerm };

    static void setKind (Kind k)                { kindInUse() = k; }
    static Kind kind()                          { return kindInUse(); }
    void setOwnKind (std::optional<Kind> k)     { own = k ? (int) *k : -1; }      // sin nada: el general
    static bool isLoudness (Kind k)             { return k == Kind::momentary || k == Kind::shortTerm; }

    /** Hilo de audio. r puede ser nullptr (mono). gain: ganancia que se aplicara despues. */
    void process (const float* l, const float* r, int num, double sampleRate, float gain = 1.0f);

    /** Lectura actual (dBFS o LUFS); -100: nada. En sonoridad, la misma en los dos canales. */
    float get (int channel) const
    {
        return juce::Time::getApproximateMillisecondCounter() - lastTime.load() > 500 ? -100.0f : reading[juce::jlimit (0, 1, channel)].load();
    }

private:
    static std::atomic<Kind>& kindInUse()       { static std::atomic<Kind> k { Kind::peak }; return k; }

    std::atomic<int> own { -1 };

    void start (Kind, double sampleRate);
    void finishSlot();

    Kind current = Kind::peak;
    double rate = 0.0;

    // Energia por trozos (10 ms en RMS y K; 100 ms en sonoridad)
    static constexpr int maxSlots = 60;
    std::array<std::array<double, maxSlots>, 2> slots {};
    double sum[2] {};
    int slotLength = 480, inSlot = 0, slot = 0, used = 1;

    KWeighting weighting[2];
    double env[2] {}, speed[2] {};
    double attack = 0.0, release = 0.0, w = 0.0, damping = 0.0;

    std::atomic<juce::uint32> lastTime { 0 };           // si deja de llegar audio, la lectura caduca
    std::atomic<float> reading[2] { -100.0f, -100.0f };
};

} // namespace txs
