#pragma once

#include "AppContext.h"
#include "engine/Talkback.h"

namespace txs
{

/** «Hablar» en el transporte: solo se ve con la conexion de TxSound Connect abierta (o sus plugins en la sesion). Al lado, sus ajustes. */
class TalkButton : public juce::Component,
                   private juce::ChangeListener
{
public:
    explicit TalkButton (AppContext&);
    ~TalkButton() override;

    static constexpr int width = 116;

    /** Con la sesion y las conexiones de ahora. Devuelve si debe verse. */
    bool refresh();

    void resized() override;

private:
    /** Pulsar habla ya, sin esperar a soltar. */
    struct Hold : public juce::TextButton
    {
        std::function<void (bool down)> onHold;
        void mouseDown (const juce::MouseEvent& m) override;
        void mouseUp (const juce::MouseEvent& m) override;
        void paintButton (juce::Graphics&, bool over, bool down) override;
        float level = 0.0f;                             // 0-1, por debajo del texto
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { refresh(); }

    AppContext& ctx;
    Hold talk;
    juce::TextButton options;
    juce::uint32 lastSearch = 0;
    Connect::State state = Connect::State::absent;
};

/** Ajustes del talkback: micro, ganancia con su medidor, modo, cuanto baja lo demas, y boton de la controladora. */
class TalkbackPanel : public juce::Component,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit TalkbackPanel (AppContext&);
    ~TalkbackPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static void show (AppContext&, const juce::String& why = {});     // why: por que no se puede hablar

    /** Pulsa el talkback y, si no se puede, abre los ajustes con el motivo. */
    static void press (AppContext&, Talkback::Source);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override   { load(); }
    void timerCallback() override;
    void load();
    void store();
    juce::String keyText() const;

    AppContext& ctx;
    juce::Label inputLabel, gainLabel, modeLabel, dimLabel, buttonLabel, keyLabel, keyValue, status;
    juce::ComboBox input, mode;
    juce::Slider gain, dim;
    juce::TextButton learn, clear;
    juce::ToggleButton automatic, automaticDim;
    juce::Rectangle<int> meter;
    float level = -100.0f;
    bool loading = false;
};

} // namespace txs
