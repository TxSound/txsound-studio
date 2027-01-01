#pragma once

#include "ClipFormat.h"
#include "SyncFinder.h"
#include "Video.h"

/**
    Sincronizar tomas (0.68): lleva a los clips lo que calcula SyncFinder. Mueve los que se piden para que caigan sobre el que manda,
    con lo que va con ellos (pistas enlazadas y video de la toma), y corrige la deriva del reloj en una copia del archivo.
*/
namespace txs::ClipSync
{
/** Lo que hace falta de un clip para analizarlo fuera del hilo de la interfaz. */
struct Source
{
    te::EditItemID id;
    juce::String name;
    juce::File file;
    double a = 0.0, b = 0.0;            // el trozo que se oye, en segundos del archivo

    double seconds() const              { return b - a; }
};

/** Por que no se puede usar ese clip, o vacio. */
juce::String whyNot (te::AudioClipBase&);
Source sourceOf (te::AudioClipBase&);

/** Ese trozo en mono. Un estereo va sumado, salvo que al sumarlo se anule: entonces, el izquierdo. Vacio: no se puede leer. */
std::optional<SyncFinder::Audio> open (te::Engine&, const Source&);

/** Donde tiene que empezar el clip para quedar en sincronia. Con deriva sin corregir, clavado donde empiezan a coincidir. */
double startFor (te::AudioClipBase& master, const Source& masterSource, te::AudioClipBase& clip, const Source&, const SyncFinder::Result&, bool driftFixed);

/** Por que no se le puede corregir la deriva, o vacio. */
juce::String whyNotFix (te::AudioClipBase&);

/** Copia del archivo mas larga o mas corta en esas partes por millon, sin tocar el original. Cualquier hilo. progress: false, cancelar. */
juce::Result writeFixed (te::Engine&, const juce::File& source, const juce::File& folder, double ppm, juce::File& result, const std::function<bool (double)>& progress);

/** Lo que va con ese clip: los de las pistas enlazadas que estan en su mismo sitio, y el video del que salio su audio. */
struct Company { ClipOps::Clips clips; juce::Array<Video::Clip> videos; };
Company companyOf (te::AudioClipBase&);

/** Los dos vienen de la misma grabacion: archivos igual de largos, a la misma frecuencia y puestos a la vez (y con la misma hora, si la llevan). */
bool sameRecording (te::AudioClipBase&, te::AudioClipBase&);

struct Move
{
    te::EditItemID clip;
    double start = 0.0;                 // donde tiene que empezar
    double ppm = 0.0;                   // 0: sin corregir la deriva
    juce::File fixed;                   // la copia corregida
    bool invert = false;
    bool withCompany = false;
};

/** Lo hace todo dentro de la transaccion abierta. Si algo no se puede cambiar, no cambia nada. notes: lo que conviene saber. */
juce::Result apply (te::Edit&, te::EditItemID master, const std::vector<Move>&, juce::StringArray& notes);

/** Doce segundos para escuchar como quedan, alrededor de t (segundos de la segunda toma): las dos juntas o una en cada lado, al mismo nivel. */
juce::Result writePreview (te::Engine&, const Source& master, const Source& other, const SyncFinder::Result&, double t, bool sides, bool driftFixed, bool invert, const juce::File& result);
} // namespace txs::ClipSync
