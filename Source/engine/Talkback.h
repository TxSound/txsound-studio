#pragma once

#include "ConnectLink.h"

namespace txs
{

/**
    Talkback: el micro del estudio, hacia Locucion y las Direcciones de TxSound Connect.

    Lee la entrada directamente de la tarjeta, fuera de la sesion: no suena por los monitores, no se graba y no se exporta,
    y funciona en parada, reproduciendo y grabando. Mientras se habla baja lo que oyen ellos (lo hace Connect) y los
    monitores del estudio, para que el micro no lo recoja.

    Todo en el hilo de la interfaz, menos la entrada de audio.
*/
class Talkback : public juce::ChangeBroadcaster,        // al encenderse o apagarse, y al cambiar los ajustes
                 private juce::AudioIODeviceCallback,
                 private juce::Timer
{
public:
    explicit Talkback (te::Engine&);
    ~Talkback() override;

    static Talkback* current();                         // el del programa (nullptr: aun no, o ya no)

    /** De donde sale el plugin y quien escucha. Lo pone StudioEngine. */
    std::function<te::Edit*()> getEdit;

    //==============================================================================
    struct Settings
    {
        juce::String input;             // nombre de la entrada de la tarjeta; vacio: sin elegir
        float gainDb = 0.0f;
        bool latched = false;           // enclavado: pulsar enciende y pulsar otra vez apaga. Si no, solo mientras se pulsa
        float dimDb = -12.0f;           // lo que baja lo demas. 0: nada
        bool automatic = false;         // abierto solo en parada y reproduciendo; cerrado mientras se graba
        bool automaticDim = false;      // bajar lo demas tambien entonces. Si no, solo al pulsar
    };

    static constexpr float minDim = -40.0f, minGain = -12.0f, maxGain = 40.0f;

    const Settings& getSettings() const                 { return settings; }
    void setSettings (Settings);

    juce::StringArray getInputs() const;                // las de la tarjeta abierta
    bool isInputReady() const                           { return channel >= 0; }
    float getAndResetPeakDb()                           { return juce::Decibels::gainToDecibels (peak.exchange (0.0f), -100.0f); }

    //==============================================================================
    enum Source { key = 1, mouse = 2, surface = 4 };

    /** Pulsar y soltar. Devuelve por que no se puede hablar, o vacio. */
    juce::String press (Source);
    void release (Source);
    void stop();
    bool isOn() const                                   { return on; }
    bool isOpenByItself() const                         { return on && held == 0; }     // por el automatico, no porque se pulse
    void recordingStarts();                             // lo llama el grabador justo antes de empezar
    juce::String whyNot() const;                        // vacio: se puede hablar

    //==============================================================================
    /** Boton de la controladora: una nota de Mackie Control o una zona y un puerto de HUI. */
    struct Button
    {
        enum Kind { none, mackie, hui } kind = none;
        int a = 0, b = 0;

        bool operator== (const Button& o) const         { return kind == o.kind && a == o.a && b == o.b; }
        juce::String toString() const;                  // para guardarlo
        static Button fromString (const juce::String&);
        juce::String name() const;                      // para leerlo
    };

    Button getButton() const                            { return button; }
    void setButton (Button);
    void learnButton()                                  { learning = true; sendChangeMessage(); }
    void cancelLearning()                               { learning = false; sendChangeMessage(); }
    bool isLearning() const                             { return learning; }

    /** Lo llaman las controladoras con cada boton. true: era el del talkback (no hace nada mas). */
    static bool surfaceButton (Button, bool down);

    /** Estado de la luz de ese boton. -1: no es el del talkback. */
    static int lightFor (Button::Kind, int& a, int& b);

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override                  { rate = 0.0; }
    void timerCallback() override;
    void findChannel();
    void turn (bool, float dim);
    void apply();                                       // lo que toca segun lo que se pulsa y el automatico
    bool isRecording() const;

    te::Engine& engine;
    juce::AudioDeviceManager& devices;
    Settings settings;
    Button button;
    int held = 0;                                       // quien lo tiene pulsado (Source)
    bool on = false, learning = false;
    float dimNow = 0.0f;
    const Connect::Api* talkingTo = nullptr;

    std::atomic<const Connect::Api*> sink { nullptr };  // con quien se habla ahora
    std::atomic<int> channel { -1 };                    // entre las entradas abiertas
    std::atomic<float> gain { 1.0f }, peak { 0.0f };
    std::atomic<double> rate { 0.0 };
    std::vector<float> mono;                            // del hilo de audio
    float lastGain = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Talkback)
};

} // namespace txs
