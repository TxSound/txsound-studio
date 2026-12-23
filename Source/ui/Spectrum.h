#pragma once

#include "engine/Basics.h"
#include "engine/SessionGuard.h"
#include "ui/TXLookAndFeel.h"

namespace txs
{

inline float spectrumX (double f, juce::Rectangle<float> r)     { return r.getX() + r.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
inline double spectrumF (float x, juce::Rectangle<float> r)     { return 20.0 * std::pow (1000.0, (double) ((x - r.getX()) / r.getWidth())); }

/** El espectro de una senal, para dibujarlo: de -90 a 0 dBFS, con 4,5 dB por octava para que una mezcla se vea plana. */
class SpectrumTrace
{
public:
    static constexpr int order = 12, fftSize = 1 << order;

    SpectrumTrace()                             { level.fill (-100.0f); }

    void tick (const BasicPlugin::Scope&);      // con lo ultimo que ha sonado; si no llega nada nuevo, cae
    float at (double from, double to, double rate) const;       // dB, ya con la pendiente
    juce::Path path (juce::Rectangle<float>, double rate) const;
    static float yOf (float db, juce::Rectangle<float> r)       { return juce::jmap (juce::jlimit (-90.0f, 0.0f, db), -90.0f, 0.0f, r.getBottom(), r.getY()); }

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, 2 * fftSize> block {};
    std::array<float, fftSize / 2> level;
    int last = -1, still = 0;
};

/** Donde se tapan dos sonidos: las zonas en las que los dos suenan con un nivel parecido. */
class ClashFinder
{
public:
    static constexpr int zones = 50;            // cinco por octava, de 20 Hz a 20 kHz

    void tick (const SpectrumTrace& a, const SpectrumTrace& b, double rate);
    void clear()                                { amount.fill (0.0f); }
    float worst() const;                        // Hz, entre 100 Hz y 10 kHz (0: no se tapan)
    void draw (juce::Graphics&, juce::Rectangle<float>, const SpectrumTrace& a, const SpectrumTrace& b, double rate) const;
    static float score (float a, float b);      // 0..1, con los niveles de SpectrumTrace::at

private:
    static double edge (int zone)               { return 20.0 * std::pow (2.0, zone / 5.0); }
    std::array<float, zones> amount {};
};

/** Escucha lo que sale de una pista (despues de su fader), para compararlo con otra. No cambia nada en ella. */
class TrackListener
{
public:
    explicit TrackListener (te::Edit& e) : edit (e) {}
    ~TrackListener()                            { listen (nullptr); }

    void listen (te::AudioTrack*);
    te::AudioTrack* track();                    // nullptr si ya no esta
    BasicPlugin::Scope scope;

private:
    te::Edit& edit;
    te::EditItemID id;
    te::Plugin::Ptr meter;
    te::LevelMeasurer::Client client;
    SessionGuard guard { [this] { listen (nullptr); } };
};

} // namespace txs
