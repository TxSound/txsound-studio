#pragma once

#include "PanLaw.h"
#include "SessionFormat.h"
#include <tracktion_engine/tracktion_engine.h>
#include "SessionTimecode.h"
#include "Recorder.h"
#include "MidiIn.h"
#include "Solo.h"
#include "Automation.h"
#include "Monitor.h"
#include "Autosave.h"
#include "AggregateDevice.h"
#include "Talkback.h"
#include "ConnectStation.h"

namespace te = tracktion;

namespace txs
{
namespace OfflineChain { class Service; }

/**
    Nucleo de TxSound Studio: el motor (Tracktion Engine), la sesion abierta y la seleccion.

    Una sesion es una carpeta con el archivo de sesion (.txstudio) y sus audios,
    igual que una sesion de Pro Tools o un proyecto de Nuendo:

        Documentos/TxSound Studio/Sesiones/<nombre>/<nombre>.txstudio
        Documentos/TxSound Studio/Sesiones/<nombre>/Audio/...

    Avisa con sendChangeMessage() cada vez que se abre, crea o cierra una sesion.
*/
class StudioEngine : public juce::ChangeBroadcaster,
                     private juce::AsyncUpdater,
                     private juce::Timer
{
public:
    explicit StudioEngine (const juce::String& settingsName = "TxSound Studio");      // las pruebas usan otros ajustes
    ~StudioEngine() override;

    te::Engine& getEngine()                         { return *engine; }
    te::Edit* getEdit() const                       { return edit.get(); }
    te::SelectionManager& getSelectionManager()     { return *selectionManager; }
    Recorder* getRecorder() const                   { return recorder.get(); }      // nullptr sin sesion

    /** Tarjetas agregadas: lo elegido (se recuerda) y ponerlas en uso. Devuelve el error, o vacio si suena. */
    AggregateDeviceType* getAggregateType() const   { return aggregateType; }
    AggregateDevice* getAggregateDevice() const;    // nullptr si se usa otra tarjeta
    juce::String useAggregate (const AggregateConfig&);

    static constexpr const char* sessionExtension = ".txstudio";

    /** Carpeta raiz de las sesiones del usuario. */
    static juce::File getSessionsFolder();

    /** Cambia la carpeta donde se crean las sesiones nuevas (se recuerda entre arranques). */
    void setSessionsFolder (const juce::File&);

    /** Audio de una sesion nueva (0.65). */
    struct Sound { SessionFormat::Format format; te::PanLaw pan = te::PanLawLinear; int firstBar = 0; };     // firstBar: contador en compases y numero del primero; 0, en timecode

    /** Crea una sesion nueva a partir de una plantilla (ver Templates.h). */
    /** rateId: tc::Rate::id (fps); startFrame: TC de inicio en cuadros (0 = 00:00:00:00). */
    juce::Result createSession (const juce::String& name, const juce::String& templateId,
                                const juce::String& rateId = "25", std::int64_t startFrame = 0, const Sound& = {}, juce::String* warning = nullptr);     // warning: el aviso de la plantilla, para decirlo despues; sin el, se ensena

    /** Abre una sesion existente. */
    juce::Result openSession (const juce::File& sessionFile);

    /** La sesion que estaba abierta si Studio se cerro mal la ultima vez (archivo nulo si se cerro bien). Solo la da una vez. */
    juce::File takeLeftOpen()                       { return std::exchange (leftOpen, juce::File()); }

    /** Guarda la sesion actual (no hace nada si no hay sesion). */
    void saveSession();

    /** Cierra la sesion actual guardandola antes. */
    void closeSession();

    /** Hay algo sin guardar, o se esta grabando. */
    bool hasUnsaved() const;

    /** La proxima vez que se cierre la sesion, sin guardar: el archivo se queda como estaba y lo hecho, en la ultima copia automatica. */
    void discardOnClose (bool discard)              { discardNext = discard; }
    bool isDiscarding() const                       { return discardNext; }

    /** Antes de salir de Studio. Si no se ha podido guardar, donde ha quedado lo hecho: la carpeta de copias, el archivo
        rescatado en otro sitio, o nada. La sesion sigue abierta. */
    struct Kept { bool saved = true; juce::File copy; };
    Kept saveBeforeQuit();

    /** Donde se rescata una sesion si no se puede escribir en su carpeta, por orden (las pruebas ponen las suyas). */
    static juce::Array<juce::File>& rescueFolders();

    /** Guardar como: se sigue trabajando en la nueva, y la de antes se queda como estaba la ultima vez que se guardo.
        En la misma carpeta comparte el audio. En otra, antes hay que llevar alli los archivos con copySessionFiles. */
    juce::Result saveSessionAs (const juce::String& name, const juce::File& folder);

    /** El nombre vale y no hay ya una sesion asi en esa carpeta. */
    juce::Result canSaveAs (const juce::String& name, const juce::File& folder) const;

    /** Copia lo que hay en la carpeta de una sesion (audio, video...) menos las sesiones y sus copias automaticas. progress recibe
        de 0 a 1 y devuelve false para cancelar: entonces no queda nada en la carpeta nueva. Cualquier hilo. */
    static juce::Result copySessionFiles (const juce::File& from, const juce::File& to, const std::function<bool (double)>& progress);

    juce::File getSessionFile() const;
    juce::String getSessionName() const;

    /** Sesiones abiertas recientemente (mas reciente primero). */
    juce::StringArray getRecentSessions() const;

private:
    void attachEdit (std::unique_ptr<te::Edit>);
    void nameRecordings();                                      // donde graba cada entrada
    void addToRecent (const juce::File&);
    void closeSession (bool save);
    bool discardNext = false;
    void finishPending();
    void handleAsyncUpdate() override               { saveSession(); }              // tras una grabacion
    void timerCallback() override;

    std::unique_ptr<te::Engine> engine;
    AggregateDeviceType* aggregateType = nullptr;              // es del gestor de tarjetas del motor
    std::unique_ptr<te::SelectionManager> selectionManager;
    std::unique_ptr<te::Edit> edit;
    juce::String freshContent;                              // como estaba una sesion al crearla, hasta que se guarda
    std::unique_ptr<SessionTc::AbsoluteClips> absoluteClips;   // despues de edit: se destruye antes
    std::unique_ptr<Solo::Watcher> soloWatcher;
    std::unique_ptr<MidiIn::Watcher> midiIn;
    std::unique_ptr<Recorder> recorder;
    std::unique_ptr<Automation> automation;
    std::unique_ptr<OfflineChain::Service> offline;
    std::unique_ptr<Monitor> monitor;
    std::unique_ptr<Autosave> autosave;
    std::unique_ptr<Talkback> talkback;
    std::unique_ptr<ConnectStation> connect;                   // no es de la sesion: vive tanto como Studio
    juce::File leftOpen;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioEngine)
};

} // namespace txs
