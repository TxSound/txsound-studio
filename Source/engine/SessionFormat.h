#pragma once

#include "ClipOps.h"

/**
    Formato de audio de la sesion (0.61): su frecuencia de muestreo y sus bits de grabacion, y convertir a el lo que se
    importa con otros. Un archivo a otra frecuencia suena bien sin convertirlo (Tracktion lo adapta al reproducir y al
    exportar); la copia convertida es para quien quiera toda la carpeta Audio igual, o llevarla a otro programa.
    El original no se toca nunca.
*/
namespace txs::SessionFormat
{
struct Format { double rate = 48000.0; int bits = 24; };       // bits: 16, 24, 32 (coma flotante) o 0 (da igual)

/** El de la sesion. Las que no lo guardan (anteriores a la 0.65): la frecuencia de la tarjeta, o 48 kHz sin ella, y cualquier cosa en bits. */
Format of (const te::Edit&);
bool isStored (const te::Edit&);
void set (te::Edit&, Format);

/** «48 kHz, 24 bits». */
juce::String describe (Format);
juce::String rateText (double rate);

/** El de un archivo. En los comprimidos (MP3, OGG, M4A) los bits son 0: no cuentan. Vacio si no se puede leer. */
std::optional<Format> of (te::Engine&, const juce::File&, double* seconds = nullptr);
bool matches (Format file, Format session);

/** El que mejor le va a ese material: la frecuencia con mas minutos (los comprimidos solo cuentan si no hay otra cosa) y 24 bits, o
    32 si algo viene en coma flotante. different: los que no van a esa frecuencia. Vacio si no se puede leer ninguno. */
struct Proposal { Format format; int read = 0, different = 0; };
/** Abre los archivos: con muchos, fuera del hilo de la interfaz. «stop» lo corta y se queda con lo leido. */
std::optional<Proposal> propose (te::Engine&, const juce::Array<juce::File>&, const std::function<bool()>& stop = {});

/** Copia del archivo en «folder» con ese formato, igual de larga y al mismo tono. Si ya se hizo antes, la aprovecha. Un
    archivo en coma flotante que pasa de 0 dBFS se queda en coma flotante, para no recortarlo. Cualquier hilo.
    «progress»: de 0 a 1; false para cancelar. */
juce::Result convert (te::Engine&, const juce::File& source, const juce::File& folder, Format, juce::File& result,
                      const std::function<bool (double)>& progress);

/** Los archivos de esos clips que no van como la sesion (los que suman a mono, por su original). */
juce::Array<juce::File> different (te::Edit&, const ClipOps::Clips&);

/** Cambia en esos clips cada archivo por su copia. Dentro de la transaccion de deshacer abierta. */
juce::Result replace (te::Edit&, const ClipOps::Clips&, const std::map<juce::String, juce::File>& copies);
} // namespace txs::SessionFormat
