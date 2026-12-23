#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "StudioMackie.h"

namespace te = tracktion;

/**
    Controladoras DAW (S8): Mackie Control (MCU, el de Tracktion, con extensor XT opcional para
    los canales 9-16) y HUI (HuiSurface). Alcance: faders, panoramicos, solo, mute, rec, seleccion,
    bancos de 8 canales y transporte. Sin EUCON.

    Se elige protocolo y puertos MIDI en Ajustes > Controladoras; se guarda en los ajustes del equipo.
*/
namespace txs::Controllers
{
enum class Protocol { none, mcu, hui };

struct Settings
{
    Protocol protocol = Protocol::none;
    juce::String input, output;              // canales 1-8
    juce::String extInput, extOutput;        // solo MCU: extensor XT (canales 9-16); vacio = sin extensor
};

/** Nombre del MCU de Tracktion y de su primer extensor. */
juce::String mcuName();
juce::String xtName();

Settings load (te::Engine&);
void save (te::Engine&, const Settings&);

/** Prepara el gestor de Tracktion (pistas visibles, HUI) y aplica lo guardado. Una vez, al arrancar. */
void initialise (te::Engine&);

/** Aplica y guarda: activa el protocolo elegido con sus puertos y desactiva los demas. */
void apply (te::Engine&, const Settings&);

/** Puertos MIDI del equipo. */
/** Antes de crear el motor: solo se abren los puertos MIDI de la controladora elegida; el resto queda libre
    para otros programas (en Windows un puerto lo puede tener solo uno). */
void openOnlyChosenPorts();

/** Es uno de los puertos de la controladora elegida. */
bool isControllerPort (te::Engine&, const juce::String& port);

juce::StringArray midiInputs (te::Engine&);
juce::StringArray midiOutputs (te::Engine&);

/** Controladora activa (para pruebas y para la interfaz). */
te::ExternalController* find (te::Engine&, const juce::String& name);

juce::String protocolName (Protocol);

// Registro del MIDI de la controladora (diagnostico): todo lo que entra y sale por sus puertos, con hora,
// en Documentos\TxSound Studio\Registros\controladora-midi.txt. Los medidores no se anotan.
bool midiLogAvailable();                     // false si Tracktion no lleva el enganche (ver ParcheTracktionMidi.cmake)
bool isMidiLogEnabled (te::Engine&);
void setMidiLogEnabled (te::Engine&, bool);
juce::File midiLogFile();

/** Mackie Control: pide a la superficie (y al extensor) que se presente. Una Mackie real contesta y
    Studio le reenvia todo el estado (pantallas, faders, luces). Se hace al aplicar los ajustes. */
void sendMackieQuery (te::Engine&, const Settings&);

// Escala de fader Mackie calibrada por puntos (asistente de Ajustes > Controladoras). Vacia = de fabrica.
void setFaderCurve (te::Engine&, const std::vector<StudioMackie::CurvePoint>&);
bool hasFaderCurve();

/** Vuelve a presentar Studio a la controladora activa: la reinicia y le envia todo el estado. */
void reconnect (te::Engine&);
} // namespace txs::Controllers
