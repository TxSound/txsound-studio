#pragma once

#include "ClipFormat.h"
#include "ClipGain.h"
#include "Normalize.h"
#include "VoiceLevel.h"
#include "ClickRepair.h"
#include <map>
#include <mutex>

/**
    Procesado offline directo (0.51): cada clip lleva guardada su cadena de procesos y plugins, y suena un archivo hecho con ella.

    La cadena es lo unico que se guarda y se deshace. El archivo sale de ella: su nombre lleva la huella de la cadena y del tramo,
    asi que si no coincide (se ha tocado la cadena, se ha deshecho, se ha estirado el clip o falta el archivo) se vuelve a hacer
    solo, en segundo plano. El original no se toca nunca. Sin nada que rehacer no gasta: es un clip de audio como los demas.
*/
namespace txs::OfflineChain
{
//==============================================================================
/** Los pasos que trae Studio. Los plugins son del tipo «plugin». */
struct Param
{
    const char* id;
    const char* name;
    float min, max, def, step;
    const char* unit;
    const char* choices;            // «A|B|C»: el valor es el indice
};

struct Info { const char* type; const char* name; const char* help; std::vector<Param> params; };

const std::vector<Info>& types();
const Info* infoOf (const juce::String& type);

struct Step
{
    juce::String uid, type;
    bool on = true;
    std::map<juce::String, float> values;       // de los pasos de Studio
    juce::String name, plugin;                  // del plugin: como se llama y su estado (XML)

    float get (const char* id) const;
    bool isPlugin() const                       { return type == "plugin"; }
    juce::String title() const;
    juce::String summary() const;               // «-23 LUFS»
};

using Steps = std::vector<Step>;

Step make (const juce::String& type, std::map<juce::String, float> values = {});
Step makePlugin (te::Plugin&);
juce::String stateOf (te::Plugin&);             // hilo de la interfaz
te::Plugin::Ptr createPlugin (te::Edit&, const Step&);      // suelto, fuera de la sesion. nullptr: no esta

juce::var toVar (const Steps&);                 // para los favoritos
Steps fromVar (const juce::var&);

//==============================================================================
struct Chain
{
    Steps steps;
    double before = 0.5, after = 0.5;           // margenes, segundos: se procesa tambien ese trozo, por si se estira el clip
};

/** Lleva cadena y sigue mandando: nadie ha cambiado su audio por otro (reparar, fijar...) despues. */
bool isActive (const te::Clip&);
Chain get (const te::Clip&);                    // vacia si no tiene
juce::File sourceOf (const te::Clip&);          // el audio sin procesar

/** Guarda la cadena en el clip. La transaccion la abre quien llama. Vacia: el clip vuelve a su audio. */
juce::Result set (te::Clip&, const Chain&);

/** Anade pasos al final. Si lo ultimo era normalizar y lo nuevo es solo normalizar, lo cambia. */
Steps append (Steps, const Steps& more);

/** El audio procesado pasa a ser el del clip y la cadena desaparece. Necesita el archivo hecho. La transaccion, quien llama. */
juce::Result fix (te::Clip&);

//==============================================================================
/** Lo que sale de medir al hacer el archivo: para oirlo igual en directo. */
struct Analysis
{
    std::map<juce::String, float> gains;                        // por paso, dB
    std::map<juce::String, std::vector<ClipGain::Range>> lines; // por paso, segundos del archivo
};

/** Trozo del archivo que suena en el clip (segundos). */
struct Range { double start = 0.0, end = 0.0; };
Range rangeOf (const te::Clip&);

/** Procesa un trozo ya leido. from: el segundo del archivo en que empieza. plugins: los de los pasos de ese tipo, preparados.
    Cualquier hilo. */
struct Live { te::Plugin::Ptr plugin; double sampleRate = 0.0; int block = 0; };
juce::Result process (juce::AudioBuffer<float>&, double sampleRate, double from, Range measured, const Steps&,
                      std::map<juce::String, Live>& plugins, Analysis&, const std::function<bool()>& stop = {}, const std::function<void (double)>& progress = {});

/** Lo llama Studio antes de guardar y de cerrar: la ventana deja los clips como tienen que quedar. */
inline std::function<void()> beforeSave;

//==============================================================================
/** Hace los archivos. Uno por sesion abierta. */
class Service : private juce::Timer
{
public:
    explicit Service (te::Edit&);
    ~Service() override;

    /** El archivo con esos pasos para ese clip, o ninguno si todavia no esta: queda pedido. */
    juce::File request (const te::Clip&, const Steps&, double before, double after, bool withAnalysis = false);
    bool hasAnalysis (const te::Clip&, const Chain&) const;
    Analysis analysisOf (const te::Clip&, const Chain&) const;

    bool isPending (const te::Clip&) const;         // su archivo se esta haciendo
    juce::String errorOf (const te::Clip&) const;
    void retry();                                   // vuelve a intentar los que han fallado
    int numPending() const;
    double progress() const                         { return done; }

    /** Mientras un clip se escucha en directo no se le cambia el archivo. */
    void hold (const te::Clip*);

    void check();                                   // lo mismo que hace solo cada poco
    void changed()                                  { startTimer (20); }

    static Service* active();

    static inline double maxMinutes = 30.0;

private:
    struct Job;
    struct Wanted { juce::File file; juce::String key; };

    void timerCallback() override;
    Wanted wanted (const te::Clip&, const Steps&, double before, double after) const;
    void begin (const te::Clip&, const Steps&, double before, double after, const Wanted&);
    void clean();

    te::Edit& edit;
    te::EditItemID held;
    std::map<juce::String, std::shared_ptr<Job>> jobs;          // por archivo
    std::map<juce::String, juce::String> errors;
    std::map<juce::String, Analysis> analyses;
    std::map<juce::String, juce::uint32> asked;                 // lo pedido desde fuera, y cuando
    juce::Array<juce::File> made;                               // los de esta sesion de trabajo: los que sobran se borran
    juce::ThreadPool pool { 1 };
    std::atomic<double> done { 0.0 };
};

//==============================================================================
/** La cadena en directo, dentro del clip, solo mientras se edita: se engancha a la ganancia del clip y no se guarda. */
struct LiveChain : ClipGainPlugin::Insert
{
    struct Stage
    {
        juce::String uid;
        te::Plugin::Ptr plugin;                         // o, si no, ganancia y linea:
        std::atomic<float> gain { 1.0f };
        std::vector<ClipGain::Point> line;              // protegida por lock
        juce::SpinLock lock;
        void setLine (std::vector<ClipGain::Point> p)   { const juce::SpinLock::ScopedLockType l (lock); line.swap (p); }
        std::atomic<bool> on { true };
        float last = 0.0f;                               // hilo de audio
    };

    ~LiveChain() override;
    void prepare (const te::PluginInitialisationInfo&) override;
    double latency() const override;
    void process (const te::PluginRenderContext&, double sourceTime, double perSample) override;
    Stage* find (const juce::String& uid) const;

    std::vector<std::unique_ptr<Stage>> stages;         // no cambia una vez puesta
    std::atomic<bool> bypass { false };

private:
    bool ready = false;
    juce::AudioBuffer<float> dry;                       // lo que entra, retrasado como los plugins: para comparar sin que se mueva
    int late = 0, at = 0;
};
} // namespace txs::OfflineChain
