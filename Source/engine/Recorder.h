#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Modos de grabacion como en Nuendo (S2c), para la sesion abierta:

    - Sustituir: lo grabado borra lo que habia debajo (y mientras se graba no se oye).
    - Mezclar: lo grabado se superpone a lo que habia; suenan los dos clips.
    - Pinchazo in/out: con la zona del ciclo como in y out, y pre-roll. Tras el out se deja de grabar y la
      reproduccion sigue. No se puede a la vez que el ciclo.
    - Pinchazo al vuelo: Grabar con la reproduccion en marcha entra; otra vez, sale sin parar.
    - Ciclo: cada vuelta es una toma, apiladas en el mismo clip (Takes).
*/
class Recorder : private te::TransportControl::Listener,
                 private juce::Timer
{
public:
    explicit Recorder (te::Edit&);
    ~Recorder() override;

    enum class Mode { replace, mix };
    static Mode mode (const te::Edit&);
    static void setMode (te::Edit&, Mode);

    static bool isPunchOn (const te::Edit&);
    static double preRoll (const te::Edit&);                // segundos (0 = sin pre-roll)
    static void setPreRoll (te::Edit&, double seconds);

    /** Activa o quita el pinchazo in/out (quita el ciclo). Mensaje si no hay zona marcada; vacio si va bien. */
    static juce::String setPunch (te::Edit&, bool);

    /** Ciclo (quita el pinchazo in/out). Mensaje si no hay zona. */
    static juce::String setLoop (te::Edit&, bool);

    /** El boton Grabar: empieza, entra al vuelo o sale. Devuelve un mensaje para el usuario si no se puede. */
    juce::String press();

    /** Lo mismo para las controladoras: usa el grabador de esa sesion y ensena el mensaje. false si no tiene. */
    static bool pressFor (te::Edit*);

    /** Grabando: desde que instante de la linea de tiempo se dibuja lo que se esta grabando en esta vuelta. */
    double drawnFrom() const;

    /** Grabacion retrospectiva: convierte en clip lo ultimo que ha entrado por las pistas armadas, aunque no se
        estuviera grabando. Reproduciendo (o recien parado) cae donde sono; si no, en el cursor. Nunca tapa ni
        recorta lo que ya hay. Devuelve un mensaje si no se puede. */
    juce::String recoverLast();

    /** Cuanto se guarda de lo que entra, en minutos (1 a 10). Del equipo. Al cambiarlo, la memoria empieza de cero. */
    static constexpr int maxRetrospectiveMinutes = 10;
    static int retrospectiveMinutes (te::Engine&);
    static void setRetrospectiveMinutes (te::Engine&, int);

    /** Memoria que ocupa con las entradas activas (MB). */
    static int retrospectiveMegabytes (te::Engine&, int minutes);

    /** Onda de lo que se esta grabando en una pista. «at»: segundo de esa onda que corresponde al cursor. */
    struct Live
    {
        te::RecordingThumbnailManager::Thumbnail::Ptr wave;
        double at = 0.0;
    };

    static std::optional<Live> live (te::AudioTrack&);

    /** Para StudioEngineBehaviour: silenciar la pista mientras se graba (solo en Sustituir). */
    static bool shouldMuteWhileRecording();

    /** Clips que conviven superpuestos (grabados en Mezclar): sin fundido cruzado automatico. */
    static bool isLayered (const te::Clip&);

    /** Tras crear los clips de una grabacion. */
    std::function<void()> onRecorded;

private:
    void recordingAboutToStart (te::InputDeviceInstance&, te::EditItemID) override;
    void recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>&) override;
    void recordingStopped (te::SyncPoint, bool) override;
    void timerCallback() override;
    void stackTakes (te::WaveAudioClip&);
    static void beforeRecorded (te::Edit&, const juce::File&, const juce::AudioBuffer<float>&, int overlap, double sampleRate);

    struct Before { juce::File recorded; juce::AudioBuffer<float> audio; int overlap = 0; double sampleRate = 0.0; };
    std::vector<Before> before;     // lo que sono antes de lo que se acaba de grabar, hasta que se crea su clip
    te::Edit& edit;
    bool recorded = false;          // hay clips nuevos desde el ultimo aviso
    double entry = 0.0;             // donde se ha empezado a grabar, contando las vueltas del ciclo
};

} // namespace txs
