#pragma once

#include "ClipOps.h"

namespace txs
{

/** Mute automatizable de una pista (interno, oculto en los inserts): va detras de los inserts y delante de los
    envios y del fader, asi que calla la pista entera. El boton M normal sigue aparte y manda siempre. */
class AutoMutePlugin : public te::Plugin
{
public:
    explicit AutoMutePlugin (te::PluginCreationInfo);
    ~AutoMutePlugin() override;

    static const char* xmlTypeName;

    juce::String getName() const override               { return "TxSound Mute"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return n; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    bool isOn() const                                   { return param->getCurrentValue() > 0.5f; }

    te::AutomatableParameter::Ptr param;

private:
    juce::CachedValue<float> value;
    float gain = -1.0f, step = 0.01f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMutePlugin)
};

/**
    Automatizacion (S2d): volumen, panorama, mute, envios y parametros de plugins.

    Modos de cada pista, como en Pro Tools y Nuendo:
      - off:    la curva se conserva, pero no mueve nada
      - read:   los controles siguen la curva (por defecto). Si se toca uno, se oye el cambio y al soltar vuelve
      - touch:  se escribe mientras se toca el control; al soltar vuelve a lo que habia en 200 ms
      - latch:  se escribe desde que se toca hasta parar
      - write:  se escribe desde que empieza la reproduccion hasta parar; al parar la pista pasa a touch
    Solo se escribe reproduciendo. Cada pasada es un paso de deshacer.

    Tracktion lee las curvas; escribirlas es cosa de esta clase (el grabador de Tracktion no respeta lo que hay
    detras al soltar). Todo ocurre en el hilo de mensajes. Uno por sesion abierta.
*/
class Automation : private juce::Timer
{
public:
    explicit Automation (te::Edit&);
    ~Automation() override;

    /** El de una sesion (nullptr si no tiene). */
    static Automation* of (const te::Edit&);

    enum class Mode { off, read, touch, latch, write };
    struct Point { double time = 0.0; float value = 0.0f; };

    /** Lo que se esta escribiendo ahora mismo en un parametro (para dibujarlo antes de que termine). */
    struct Pass
    {
        te::AutomatableParameter::Ptr param;
        te::Plugin::Ptr plugin;             // para que no desaparezca a media pasada
        bool writing = false;               // false: solo se escucha (modo read o parado)
        bool untilStop = false;
        bool discrete = false;
        bool hadGesture = false;
        int touching = 0;
        double start = 0.0, releasedAt = 0.0;
        juce::uint32 lastEvent = 0;         // reloj, ms
        float original = 0.0f;              // valor antes de la pasada (el de la curva, si la habia)
        float fader = 0.0f;                 // valor propio del control, el que queda si la curva se borra
        std::vector<Point> points;
    };

    const Pass* writingPass (const te::AutomatableParameter&) const;       // nullptr si no se esta escribiendo
    bool isWriting() const;

    /** La pista elegida en pantalla: a ella van los botones de modo de una controladora. */
    te::EditItemID screenTrack;

    /** Cierra y guarda lo que se este escribiendo (al parar, al cerrar la sesion). */
    void finishAll();

    // --- Modos (pista nullptr = el master)
    static Mode mode (const te::Edit&, const te::AudioTrack*);
    static void setMode (te::Edit&, te::AudioTrack*, Mode);
    static juce::String modeName (Mode);

    /** Suspende la lectura de toda la automatizacion de la sesion (para comparar). */
    static bool isSuspended (const te::Edit&);
    static void setSuspended (te::Edit&, bool);

    // --- Que se puede automatizar
    enum class Kind { volume, pan, mute, send, plugin };
    struct Item
    {
        te::AutomatableParameter::Ptr param;
        Kind kind = Kind::plugin;
        juce::String name;                  // "Volumen", "Envio a Reverb", "Umbral"
        juce::String group;                 // nombre del plugin (kind::plugin)
    };

    /** Todo lo de una pista (nullptr = master). El mute solo aparece si la pista ya tiene el suyo (ver ensureMute). */
    static std::vector<Item> items (te::Edit&, te::AudioTrack*);
    static juce::String key (const te::AutomatableParameter&);      // para guardarlo en la sesion
    static juce::String valueText (const Item&, float value);
    static bool isDiscrete (const te::AutomatableParameter&);
    static bool hasAny (te::Edit&, te::AudioTrack*);
    static void clear (te::Edit&, te::AudioTrack*);                 // borra las curvas; los controles se quedan donde estan

    // --- Carriles visibles de cada pista (sus claves, de arriba abajo)
    static juce::StringArray lanes (const te::AudioTrack&);
    static void setLanes (te::AudioTrack&, const juce::StringArray&);
    static void toggleLanes (te::AudioTrack&);      // ocultarlos y volver a verlos; de entrada, lo automatizado o el volumen

    // --- Mute
    static AutoMutePlugin* findMute (te::AudioTrack&);
    static AutoMutePlugin* ensureMute (te::AudioTrack&);
    static bool isAutoMuted (te::AudioTrack&);
    /** Boton M: si la pista esta escribiendo automatizacion, escribe el mute; si no, el mute normal. */
    static void pressMute (te::AudioTrack&);

    // --- Curvas
    /** Cambia la curva solo entre start y end: fuera queda igual. Tras end vuelve a lo que habia en glide segundos.
        fallback: valor que hay fuera si la curva estaba vacia. */
    static void replaceRegion (te::AutomatableParameter&, double start, double end, std::vector<Point>, double glide, float fallback);

    /** Quita los puntos que sobran: el resultado no se aparta de lo escrito mas de tolerance. */
    static std::vector<Point> simplify (const std::vector<Point>&, float tolerance);

    /** Quita los puntos de un tramo; lo de fuera queda igual. */
    static void deleteRegion (te::AutomatableParameter&, double start, double end);

    /** La curva de la pista se activa o desactiva segun su modo (tras crear curvas nuevas). */
    static void refreshBypass (te::Edit&, te::AudioTrack*);

    static constexpr double glideSeconds = 0.2;

    // --- La automatizacion sigue a los clips
    static bool followsClips (const te::Edit&);
    static void setFollowsClips (te::Edit&, bool);

    /** Un trozo de la automatizacion de una pista, para pegarlo en otro sitio. Los tiempos, desde el principio del trozo. */
    struct Copied { Kind kind = Kind::plugin; juce::String key; std::vector<Point> points; };
    static std::vector<Copied> copy (te::AudioTrack&, double start, double end);

    /** same: es la pista de la que sale. En otra, solo volumen, panorama y mute (los plugins son otros). */
    static void paste (te::AudioTrack&, const std::vector<Copied>&, double at, double length, bool same);

    /** Guarda donde estan los clips; apply() lleva su automatizacion a donde esten entonces. */
    class ClipMove
    {
    public:
        ClipMove() = default;
        explicit ClipMove (const ClipOps::Clips&);
        void apply();

    private:
        struct Entry { te::Clip::Ptr clip; te::AudioTrack::Ptr track; double start, end; };
        std::vector<Entry> entries;
    };

private:
    void event (te::AutomatableParameter&, te::TxsParameterEvent, float oldValue);
    void timerCallback() override;
    double now() const;
    bool isPlaying() const;
    Pass* find (const te::AutomatableParameter&);
    Pass& begin (te::AutomatableParameter&, bool writing, double time, float original);
    void startWriteTracks (double time);
    void finish (std::vector<std::unique_ptr<Pass>>, double end, double glide);
    void finishIf (const std::function<bool (const Pass&)>&, double end, double glide);
    void checkJump (double time);

    te::Edit& edit;
    std::vector<std::unique_ptr<Pass>> passes;
    bool wasPlaying = false, busy = false;
    double lastTime = 0.0;
    juce::uint32 lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Automation)
};

} // namespace txs
