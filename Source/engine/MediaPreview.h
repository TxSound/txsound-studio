#pragma once

#include "MediaIndex.h"
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Escucha de un archivo de fuera de la sesion, por los monitores y con su nivel. No pasa por el master ni por las exportaciones,
    y funciona sin ninguna sesion abierta.
*/
class MediaPreview : private juce::AudioIODeviceCallback
{
public:
    explicit MediaPreview (te::Engine&);
    ~MediaPreview() override;

    void setPiece (const MediaPiece&);              // si ya sonaba ese archivo, sigue donde iba
    void play (double from = -1.0);                 // -1: desde el principio del trozo
    void stop();
    bool isPlaying() const                          { return playing; }
    double getPosition() const                      { return position; }        // segundos dentro del archivo
    void setLoop (bool b)                           { loop = b; }
    void setLevel (float db)                        { level = juce::Decibels::decibelsToGain (db, -60.0f); }

    /** La ganancia de los fundidos en un punto: la misma curva que lleva el clip al ponerlo en la pista. */
    static float fadeAt (const MediaPiece&, double seconds);

    void renderForTests (juce::AudioBuffer<float>& b, double rate)  { audioRate = rate; float* o[] { b.getWritePointer (0), b.getWritePointer (1) }; render (o, 2, b.getNumSamples()); }

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override                              {}
    void render (float* const* out, int numOut, int n);
    void findOutputs();
    void fillHead();
    bool fetch (juce::int64 first, int num);

    te::Engine& engine;
    juce::AudioDeviceManager& devices;
    juce::TimeSliceThread disk { "TxSound escucha de medios" };
    juce::AudioFormatManager formats;

    juce::SpinLock lock;                            // reader y piece
    std::unique_ptr<juce::BufferingAudioReader> reader;
    MediaPiece piece;
    juce::AudioBuffer<float> block { 2, 8192 };
    std::unique_ptr<juce::AudioFormatReader> direct;    // solo en el hilo de la ventana
    juce::AudioBuffer<float> head;                      // el arranque del trozo, siempre en memoria: al repetir no se pierde el ataque
    juce::int64 headStart = -1;
    int held = 0;
    std::atomic<bool> playing { false }, loop { false };
    std::atomic<float> level { 1.0f };
    std::atomic<double> position { 0.0 };
    std::atomic<int> outLeft { 0 }, outRight { 1 };
    double audioRate = 48000.0;
    float gain = 0.0f;
};

} // namespace txs
