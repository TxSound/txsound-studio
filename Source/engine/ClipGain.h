#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Linea de ganancia de un clip (S2c), como la ganancia de clip de Pro Tools o la curva de volumen del evento de
    Nuendo: tramos [inicio, final) con su ganancia en dB; lo que no esta en ningun tramo queda a 0 dB. Entre tramos
    hay una rampa para que no haga clic: de 10 ms, o la que pida el tramo (la mayor de los dos).

    Los tiempos son del archivo de audio (no de la linea de tiempo): mover, recortar o dividir el clip no la cambia.
    Es un plugin interno del clip, asi que suena igual al reproducir y al exportar.
*/
class ClipGainPlugin : public te::Plugin
{
public:
    explicit ClipGainPlugin (te::PluginCreationInfo);
    ~ClipGainPlugin() override;

    static const char* xmlTypeName;
    static juce::ValueTree create();

    struct Range { double start = 0.0, end = 0.0; float db = 0.0f; double ramp = 0.010; };     // ramp: lo que dura el paso a los tramos de al lado
    struct Point { double time = 0.0; float db = 0.0f; };

    std::vector<Range> getRanges() const;
    void setRanges (std::vector<Range>);

    bool isInverted() const                             { return inverted; }
    void setInverted (bool);

    /** Algo mas que suena dentro del clip, antes de su ganancia, solo mientras se edita (OfflineChain). No se guarda. */
    struct Insert
    {
        virtual ~Insert() = default;
        virtual void prepare (const te::PluginInitialisationInfo&) = 0;     // hilo de la interfaz o el del motor al preparar
        virtual double latency() const = 0;
        virtual void process (const te::PluginRenderContext&, double sourceTime, double perSample) = 0;
    };

    void setInsert (std::shared_ptr<Insert>);           // nullptr: ninguno
    std::shared_ptr<Insert> getInsert() const           { return insert; }
    double getLatencySeconds() override                 { return insert != nullptr ? insert->latency() : 0.0; }

    juce::String getName() const override               { return "TxSound Ganancia de clip"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return n; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

private:
    struct Watcher : juce::ValueTree::Listener
    {
        explicit Watcher (ClipGainPlugin& p) : owner (p) {}
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override   { owner.changed (v, id); }
        void valueTreeParentChanged (juce::ValueTree&) override                                   { owner.refreshOrigin(); }
        ClipGainPlugin& owner;
    };

    void changed (juce::ValueTree&, const juce::Identifier&);
    void refresh();
    void refreshOrigin();

    Watcher watcher { *this };
    juce::ValueTree clipState;
    std::atomic<double> origin { 0.0 };         // instante de la linea de tiempo en que empieza el archivo
    std::atomic<double> speed { 1.0 };
    std::atomic<bool> inverted { false };       // polaridad del clip
    std::shared_ptr<Insert> insert;             // se cambia en el hilo de la interfaz, con insertLock
    juce::SpinLock insertLock;
    te::PluginInitialisationInfo prepared { {}, 0.0, 0 };
    juce::SpinLock lock;
    std::vector<Point> points;                  // protegido por lock
    float lastGain = 0.0f;
    bool hasLastGain = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClipGainPlugin)
};

/** Operaciones con la linea de ganancia (las usa la interfaz). */
namespace ClipGain
{
    using Range = ClipGainPlugin::Range;
    using Point = ClipGainPlugin::Point;

    constexpr float minDb = -60.0f, maxDb = 18.0f;
    constexpr double ramp = 0.010;

    ClipGainPlugin* find (const te::Clip&);
    ClipGainPlugin* ensure (te::Clip&);         // lo crea si no lo tiene
    std::vector<Range> ranges (const te::Clip&);
    bool hasAny (const te::Clip&);

    /** Fija la ganancia de un tramo (segundos del archivo). 0 dB lo quita. Crea el plugin si hace falta. */
    void setRange (te::Clip&, double start, double end, float db);
    void setRanges (te::Clip&, const std::vector<Range>&);
    void clear (te::Clip&);

    /** Polaridad del clip (invertida o no). Suena igual al reproducir y al exportar. */
    bool isInverted (const te::Clip&);
    void setInverted (te::Clip&, bool);

    /** Al dividir o copiar un clip, Tracktion copia su plugin con el mismo identificador: a los repetidos se les
        da uno nuevo. Hay que llamarla despues de dividir, duplicar o pegar, y al abrir una sesion. */
    void makeUnique (te::Edit&);
    juce::ValueTree create (const std::vector<Range>&, bool inverted = false);

    float at (const std::vector<Range>&, double sourceTime);        // sin rampas

    // Puro (sin motor): se prueba aparte
    std::vector<Range> withRange (std::vector<Range>, Range);
    std::vector<Point> toPoints (const std::vector<Range>&);

    /** Lleva un punto de la linea (indice de toPoints) a otro instante y otro nivel. El nivel es el de todo su tramo; el
        instante, el del paso entre los dos tramos. Sin salirse de los tramos vecinos. */
    std::vector<Range> movePoint (const std::vector<Range>&, int point, double time, float db);

    /** Tramo al que pertenece un punto (indice en la lista), o -1 si es de los que estan a 0 dB. */
    int rangeOfPoint (const std::vector<Range>&, int point);
    float interpolate (const std::vector<Point>&, double time);

    // Linea de tiempo <-> archivo
    double toSource (const te::Clip&, double editTime);
    double toEdit (const te::Clip&, double sourceTime);
}

} // namespace txs
