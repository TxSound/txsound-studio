#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Que teclado mueve cada pista de instrumento (0.44).

    La eleccion se guarda en la pista por el nombre del puerto: si el teclado no esta conectado, se queda esperandolo. Una
    pista suena con su teclado mientras esta armada (R), y armada tambien se graba. Una pista nueva sale armada y con todos
    los teclados: basta con elegirle un instrumento y tocar.

    Los puertos MIDI solo se abren si alguna pista de la sesion los pide (en Windows un puerto lo puede tener un solo
    programa). El de la controladora no se ofrece nunca.
*/
namespace txs::MidiIn
{
/** Valor de «todos los teclados». */
inline const char* const all = "*";

/** Teclados del equipo, sin los puertos de la controladora. */
juce::StringArray ports (te::Engine&);

/** Lo elegido en la pista: "" nada, all, o el nombre de un puerto. */
juce::String chosen (const te::AudioTrack&);
juce::String describe (const juce::String& choice);

/** El paso de deshacer lo abre quien llama. */
void choose (te::AudioTrack&, const juce::String& choice);

/** Pista de instrumento recien creada: todos los teclados y armada, y las demas de instrumento dejan de estarlo (si no, sonarian
    todas a la vez). Grabando no se arma. */
void setUp (te::AudioTrack&);

/** El dispositivo que la mueve ahora mismo; nullptr si no tiene, o si no esta conectado. */
te::MidiInputDevice* device (te::AudioTrack&);

/** Toca una nota (u otro mensaje) como si llegara de su teclado: suena y se graba igual. false si no tiene por donde. */
bool play (te::AudioTrack&, const juce::MidiMessage&);

/** Lo primero que falta para que suene. */
enum class Missing { nothing, instrument, input, keyboard, arm };
Missing missing (te::AudioTrack&);

/** Abre los puertos que hacen falta, cierra los demas y conecta cada pista con el suyo. */
void sync (te::Edit&, juce::UndoManager* = nullptr);

/** Alguna pista de la sesion abierta usa ese puerto. */
bool isWanted (const juce::String& port);

/** Mientras hay una sesion abierta: vuelve a conectar al enchufar o desenchufar un teclado. Al destruirse suelta los puertos. */
class Watcher : private juce::ChangeListener
{
public:
    explicit Watcher (te::Edit&);
    ~Watcher() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override     { sync (edit); }
    te::Edit& edit;
};
} // namespace txs::MidiIn
