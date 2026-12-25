#pragma once

#include "ConnectLink.h"

namespace txs
{

/**
    La conexion con Locucion, Direccion y Direccion 2, de Studio y no del proyecto: se abre una vez y sigue viva al cerrar
    una sesion y abrir otra, con el mismo enlace.

    Studio carga por su cuenta los plugins de TxSound Connect, fuera de la sesion:

    - Envio: recibe el master de la sesion abierta, antes de la escucha (sin correccion de sala, nivel ni dim). Sin sesion, silencio.
    - Locucion: su voz es una entrada mas, «Locución (Connect)». La pista que la tenga puesta la graba como un micro.
      En directo suena en los monitores sin pasar por la mezcla: ella se oiria a si misma con retraso.
    - Retorno, uno por Direccion: en los monitores. Ni se graban ni se exportan.

    Las mezclas N-1 las hace Connect, en su propio hilo: a cada uno le envia el programa, las voces de los demas y el talkback, y nunca
    la suya. No pasan por la sesion, asi que siguen al cambiar de proyecto. Studio decide cuando y a que nivel oye la Locucion a las
    Direcciones (0.57): cerrado al grabar, para que nadie le hable encima de la toma.

    Una sesion de antes, con los plugins de Connect insertados, sigue como estaba: lo que haga la sesion no lo hace Studio.
    Todo en el hilo de la interfaz, menos el audio.
*/
class ConnectStation : public juce::ChangeBroadcaster,          // al abrir, cerrar o cambiar los ajustes
                       private juce::AudioIODeviceCallback,
                       private juce::Timer
{
public:
    explicit ConnectStation (te::Engine&);
    ~ConnectStation() override;

    static ConnectStation* current();
    static void install (te::Engine&);                  // engancha el motor. Antes de abrir la tarjeta
    std::function<te::Edit*()> getEdit;
    std::function<void()> onInputsChanged;              // el motor ha rehecho la lista de entradas

    //==============================================================================
    bool isAvailable() const;                           // TxSound Connect esta instalado
    bool isOpen() const                                 { return sender.plugin != nullptr; }
    juce::String open();                                // devuelve por que no se ha podido, o vacio
    void close();
    void openAtStart();                                 // si asi se ha elegido, y la ultima vez no se cerro Studio al hacerlo

    /** Las ventanas de los plugins son de la interfaz: se cierran antes de quitarlos. */
    std::function<void()> closeWindows;
    juce::AudioPluginInstance* getSender() const        { return sender.plugin.get(); }
    juce::AudioPluginInstance* getVoice() const         { return voice.plugin.get(); }

    //==============================================================================
    enum Who { talent = 0, direction, direction2, numWho };

    enum class Direction { automatic, open, closed };   // automatic: abierta en parada y reproduciendo, cerrada al grabar

    struct Settings
    {
        bool openAtStart = false;
        bool chooseTrack = true;                        // en cada sesion, poner su voz en la pista de locucion
        float db[numWho] { 0.0f, 0.0f, 0.0f };          // en los monitores
        bool mute[numWho] { false, false, false };
        Direction toTalent = Direction::automatic;      // la voz de las Direcciones, hacia la Locucion
        float toTalentDb = 0.0f;
    };

    static constexpr float minDb = -40.0f, maxDb = 12.0f;
    const Settings& getSettings() const                 { return settings; }
    void setSettings (const Settings&);
    float getAndResetPeakDb (Who w)                     { return juce::Decibels::gainToDecibels (peaks[w].exchange (0.0f), -100.0f); }
    /** La Locucion oye ahora a las Direcciones. */
    bool isDirectionOpen() const;
    bool canSetDirection() const;                       // hace falta Connect 0.9.0. Si no, las oye siempre
    void recordingStarts();                             // lo llama el grabador justo antes de empezar

    bool isRateWrong() const;                           // su voz solo llega a 48 kHz

    //==============================================================================
    // La voz de la Locucion en la sesion
    static bool isVoice (const te::InputDevice&);
    static bool hasVoice (te::AudioTrack&);
    te::WaveInputDevice* getVoiceInput() const;
    te::AudioTrack* getVoiceTrack (te::Edit&) const;
    void setVoiceTrack (te::Edit&, te::AudioTrack*);    // nullptr: en ninguna, y no se vuelve a elegir sola
    static te::AudioTrack* guessVoiceTrack (te::Edit&); // por el nombre
    static bool soundsLikeVoiceTrack (const juce::String& name);
    void sessionOpened (te::Edit&);

    /** Plugins de Connect insertados en la sesion, como se hacia antes de la 0.46. */
    static juce::Array<te::Plugin*> pluginsIn (te::Edit&);
    static void removePluginsFrom (te::Edit&);

    /** Solo para pruebas: crea los plugins en vez de cargarlos. */
    static std::function<std::unique_ptr<juce::AudioPluginInstance> (const juce::String& name)> makeForTests;

    /** El master, desde la escucha. Hilo de audio. */
    static void sendProgramme (const juce::AudioBuffer<float>&, int start, int num, double editSeconds, bool playing);

private:
    static constexpr int maxBlock = 4096, maxChannels = 4;

    /** Un plugin fuera de la sesion. El cerrojo solo se espera en el hilo de la interfaz. */
    struct Box
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::SpinLock lock;
        juce::AudioBuffer<float> buffer { maxChannels, maxBlock };      // no cambia nunca de tamano: lo usa el hilo de audio
        int channels = 2;
        juce::MidiBuffer midi;

        bool process (int num);                         // sobre buffer; false: no hay plugin o esta ocupado
        void prepare (double rate);
    };

    struct Head;

    std::unique_ptr<juce::AudioPluginInstance> create (const juce::String& name, juce::String& path, juce::String& error);
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override                  {}
    void timerCallback() override;
    void updateGains();
    bool isRecording() const;
    void sendDirection (bool recording);
    const float* takeVoice (int num);                   // hilo de audio: el siguiente trozo de su voz (o silencio)
    void keepState (const char* key, Box&);
    void restoreState (const char* key, Box&);
    void showInput();

    te::Engine& engine;
    juce::AudioDeviceManager& devices;
    Settings settings;
    Box sender, voice, returns[2];
    std::unique_ptr<Head> head;
    std::atomic<double> rate { 0.0 };
    std::atomic<bool> senderInEdit { false }, voiceInEdit { false }, returnInEdit { false };
    std::atomic<float> gains[numWho] { 0.0f, 0.0f, 0.0f }, peaks[numWho] { 0.0f, 0.0f, 0.0f };
    std::atomic<int> outLeft { 0 }, outRight { 1 };
    float lastGain[numWho] { 0.0f, 0.0f, 0.0f };        // del hilo de audio
    std::vector<float> direct;                          // su voz, del motor a los monitores en el mismo bloque
    int directCount = 0;
    juce::uint32 lastSearch = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectStation)
};

/** Toma del master para el Envio, al principio de la escucha. Interno: no se ve como insert. */
class ConnectSendPlugin : public te::Plugin
{
public:
    explicit ConnectSendPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
    ~ConnectSendPlugin() override                       { notifyListenersOfDeletion(); }

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "TxSound Connect (toma)"; }

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool canBeDisabled() override                       { return false; }
    bool canBeMoved() override                          { return false; }
    bool shouldMeasureCpuUsage() const noexcept final   { return false; }
    int getNumOutputChannelsGivenInputs (int n) override { return n; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectSendPlugin)
};

} // namespace txs
