#pragma once

#include "AudioKind.h"
#include "ClipOps.h"
#include "ScriptPlan.h"
#include "Transcriber.h"
#include "WorkProfile.h"

/**
    Que es cada audio (0.62), cotejando lo que se oye con el guion:
      - voz en el idioma de la sesion: Totales o Locucion, segun a que lineas se parece lo que dice;
      - voz en otro idioma: por su sitio, Totales de la version original (VO) o locucion de referencia;
      - musica y efectos: por su nombre, por como suenan, por los vecinos de su pista y por el otro AAF (0.69). Son pruebas que
        suman: ninguna manda sola. La voz que dice las lineas de Locucion en un AAF es la de referencia, en cualquier idioma.

    Escuchar es largo y va por detras; decidir es puro y se prueba aparte. Nada se borra ni se queda fuera: lo dudoso se queda
    marcado, y cambiarlo mueve el clip.
*/
namespace txs::Identify
{
enum class Role { totales, narration, original, reference, music, effects };
enum class Trust { low, medium, high };

juce::String nameOf (Role);
juce::String nameOf (Trust);

struct Heard
{
    te::EditItemID clip;
    juce::String name, file;
    double start = 0.0, end = 0.0;
    Role before = Role::effects;            // donde esta, por el reparto de siempre
    bool voice = false, listened = false;
    juce::String language;                  // como los llama whisper: es, en...
    std::vector<ScriptText::Word> words;
    double pitch = 0.0;                     // Hz; 0: no se sabe

    // De donde viene (0.69). Vacio si no es del reparto de un AAF
    bool fromAaf = false, movedByHand = false;
    juce::String source, lane;              // su archivo en el AAF y su pista
    int piece = -1;                         // de que AAF
    AudioKind kind = AudioKind::unknown;
    std::optional<Role> learned, byName, byTrack;
    double fileSeconds = 0.0;               // lo que dura su archivo entero; 0: no se sabe
    double cleanDb = 0.0;                   // lo fuerte de la voz frente a sus pausas
    te::EditItemID track;                   // la pista en la que estaba al empezar a escuchar
    double roughness = -1.0;                // lo ruidoso y entrecortado: entre dos que suenan a musica a la vez, el que mas tiene son los efectos (0.72). -1: no se sabe
};

struct Decision
{
    Role role = Role::effects;
    Trust trust = Trust::low;
    juce::String why;
    bool mute = false;
    int partner = -1;                       // VO: el Total doblado que va a la vez
    float gainDb = 0.0f;                    // lo que se le suma
};

/** Lo que dice un nombre, si dice algo. */
std::optional<Role> roleInName (const juce::String&, const WorkProfile&);

/** language: el de la sesion (vacio: el del guion). */
std::vector<Decision> decide (const std::vector<Heard>&, const ScriptPlan::Plan&, const juce::String& language = {});

//==============================================================================
/** Si una senal ya va dentro de otra (los Totales VO, por debajo de su doblaje). */
struct Blend { enum class State { no, doubt, yes } state = State::doubt; double level = -100.0, clarity = 0.0; };
Blend blendOf (const std::vector<float>& mix, const std::vector<float>& inside, double sampleRate, const std::function<bool()>& shouldStop = {});

/** Mono a 16 kHz, desde ese segundo del archivo. */
std::vector<float> readMono (const juce::File&, double start, double length);
double pitchOf (const std::vector<float>&, double sampleRate);
double cleanlinessOf (const std::vector<float>&, double sampleRate);     // dB entre la voz y sus pausas

//==============================================================================
/** Lo que se ha decidido de cada clip, tal como queda en la sesion. */
struct Entry { te::EditItemID clip; Heard heard; Decision decision; bool keep = false; };       // keep: se ha tocado mientras escuchaba y se queda donde esta

Role roleOfTrack (const juce::String& track, const WorkProfile&);
juce::String trackFor (Role, const WorkProfile&);

/** Lo que se ha movido, o se ha copiado a otra version, mientras escuchaba: se queda como esta (marca «keep»). Cuantos son. */
int keepTouched (te::Edit&, std::vector<Entry>&, const WorkProfile&);

/** Si alguna sesion se esta escuchando ahora, o ha acabado y le falta repartir. */
bool isPending();
void setPending (const void* who, bool);

/** Lleva los clips a sus pistas. El paso de deshacer lo abre quien llama. Lo que falle se queda donde estaba y se dice. */
juce::StringArray apply (te::Edit&, std::vector<Entry>&, const WorkProfile&);

/** Cambia de opinion en uno: lo mueve, con su mute y su nivel. */
juce::Result change (te::Edit&, Entry&, Role, const WorkProfile&);

/** Para el resumen. */
juce::String report (te::Edit&, const std::vector<Entry>&);

//==============================================================================
/** Escucha los clips y decide. Todo por detras menos aplicarlo, que es cosa de quien llama. */
class Listener : private juce::Thread, private juce::AsyncUpdater
{
public:
    Listener();
    ~Listener() override;

    /** only: esos clips; vacio, todos los de audio. */
    juce::Result start (te::Edit&, const Transcriber::Tools&, const ScriptPlan::Plan&, const WorkProfile&, const juce::String& language = {}, const std::set<juce::uint64>& only = {});
    void cancel();
    bool isRunning() const                  { return running; }
    double getProgress() const;
    juce::String getStage() const;

    std::function<void (juce::Result, std::vector<Entry>)> onFinish;       // hilo de la interfaz

private:
    struct Item { Heard heard; juce::File file; double offset = 0.0, length = 0.0; float gain = 1.0f; bool named = false, transcribe = false; };

    void run() override;
    void handleAsyncUpdate() override;
    void transcribed (juce::Result, std::vector<Transcriber::Done>);
    void finish (juce::Result);

    te::Edit::WeakRef edit;
    Transcriber transcriber;
    Transcriber::Tools tools;
    ScriptPlan::Plan plan;
    juce::String language;
    float underDub = -12.0f;
    std::vector<Item> items;
    std::vector<Decision> decisions;
    enum class Step { kinds, words, blends } step = Step::kinds;
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> running { false }, cancelled { false };
};
} // namespace txs::Identify
