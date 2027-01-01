#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Ruta de escucha (como el Control Room de Nuendo, en sencillo).

    Va DESPUES del master, solo al reproducir: inserts propios (la correccion de sala: SoundID, un ecualizador...),
    nivel, atenuar, mono y silencio. Las exportaciones, los stems y las congelaciones no pasan por aqui, y las medidas
    del master tampoco: se toman antes.

    Suena por el par del master o por uno propio. Con par propio, el master sale limpio por el suyo (sin inserts, nivel ni
    claqueta) y los dos a la vez: se elige con un selector de monitores externo.

    Es del estudio, no de la sesion: los plugins y el nivel se guardan en los ajustes del equipo y valen para todas las
    sesiones. Una instancia por sesion abierta.
*/
class Monitor : private juce::ValueTree::Listener,
                private juce::AsyncUpdater,
                private juce::AudioProcessorListener,
                private juce::Timer
{
public:
    explicit Monitor (te::Edit&);
    ~Monitor() override;

    /** Engancha la escucha al final de la reproduccion. Una vez, al arrancar. */
    static void install();

    /** La de esa sesion (nullptr si no tiene). */
    static Monitor* of (te::Edit&);

    te::PluginList& getPlugins()                { return plugins; }

    /** Pone, quita o cambia lo que trae a la escucha las pistas de referencia que haya (Reference.h). */
    void updateReferences();

    /** Retraso que anaden los inserts activos, en segundos. */
    double getLatency();

    /** Guarda los plugins con sus ajustes en el equipo, si han cambiado. No para el audio. Ademas se guarda solo: poco despues de mover
        un mando o cargar un preset, al cerrar la ventana del plugin, y cada pocos segundos con ella abierta (hay plugins que cambian de
        preset sin avisar). Asi un cierre brusco no se lleva lo ultimo. */
    void save();

    //==============================================================================
    /** Controles: valen para todas las sesiones y se recuerdan. */
    struct Controls
    {
        float levelDb = 0.0f;
        bool dim = false, mono = false, mute = false;
    };

    static constexpr float minDb = -60.0f, maxDb = 6.0f, dimDb = -20.0f;

    static Controls get();
    static void set (te::Engine&, Controls);
    static void load (te::Engine&);

    /** Lo que baja la escucha mientras se habla por el talkback. Aparte del Dim del usuario; 0: nada. */
    static void setTalkDim (float db);
    static float getTalkDim();

    /** Lo que multiplica ahora la escucha: nivel, Dim, talkback y silencio. Para lo que suena en los monitores sin pasar por ella. */
    static float getGain();

    /** Salida propia. nullptr: la del master, porque no se ha elegido otra o porque la elegida no esta. */
    static te::WaveOutputDevice* getOutput (te::Engine&);
    static void setOutput (te::Engine&, te::WaveOutputDevice*);
    static bool isOutputMissing (te::Engine&);

    /** Pico (dBFS) de lo que sale hacia los monitores, desde la ultima lectura. */
    static float getAndResetPeak (int channel);
    static float getReading (int channel);          // segun la unidad de los medidores

    /** Si la ultima vez Studio se cerro cargando estos plugins, no se vuelven a cargar. */
    bool wereSkipped() const                    { return skipped; }

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&) override           { listChanged (parent); }
    void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int) override    { listChanged (parent); }
    void valueTreeChildOrderChanged (juce::ValueTree& parent, int, int) override            { listChanged (parent); }
    void listChanged (const juce::ValueTree&);
    void handleAsyncUpdate() override;

    // Lo que avisa de que un plugin ha cambiado. Puede llegar desde el hilo de audio: solo apunta
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override        { changes = true; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override       { changes = true; }
    void timerCallback() override;
    void watchInstances (bool stop = false);
    void markDirty();

    struct Watched { te::Plugin::Ptr plugin; juce::AudioPluginInstance* instance = nullptr; };
    std::vector<Watched> watched;
    std::atomic<bool> changes { false };
    bool capturing = false, dirty = false, touched = false, windowOpen = false;     // touched: sin tocar nada vale lo guardado; recien abierto, un plugin puede dar aun sus valores de fabrica
    juce::uint32 lastChange = 0, firstChange = 0, lastLook = 0;
    juce::String written;                               // lo ultimo que se ha guardado

    te::Edit& edit;
    juce::ValueTree state;
    te::PluginList plugins;
    bool skipped = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Monitor)
};

/** Final de la escucha: nivel, atenuar, mono, silencio y medida. Interno: no se ve como insert. */
class MonitorControlPlugin : public te::Plugin
{
public:
    explicit MonitorControlPlugin (te::PluginCreationInfo);
    ~MonitorControlPlugin() override;

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "TxSound Escucha"; }

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return n; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override;

private:
    juce::SmoothedValue<float> gain, mono;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonitorControlPlugin)
};

} // namespace txs
