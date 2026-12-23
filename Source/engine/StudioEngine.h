#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "SessionTimecode.h"
#include "Recorder.h"
#include "Solo.h"
#include "Automation.h"
#include "Monitor.h"
#include "Autosave.h"
#include "AggregateDevice.h"
#include "Talkback.h"

namespace te = tracktion;

namespace txs
{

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

    /** Crea una sesion nueva a partir de una plantilla (ver Templates.h). */
    /** rateId: tc::Rate::id (fps); startFrame: TC de inicio en cuadros (0 = 00:00:00:00). */
    juce::Result createSession (const juce::String& name, const juce::String& templateId,
                                const juce::String& rateId = "25", std::int64_t startFrame = 0);

    /** Abre una sesion existente. */
    juce::Result openSession (const juce::File& sessionFile);

    /** La sesion que estaba abierta si Studio se cerro mal la ultima vez (archivo nulo si se cerro bien). Solo la da una vez. */
    juce::File takeLeftOpen()                       { return std::exchange (leftOpen, juce::File()); }

    /** Guarda la sesion actual (no hace nada si no hay sesion). */
    void saveSession();

    /** Cierra la sesion actual guardandola antes. */
    void closeSession();

    juce::File getSessionFile() const;
    juce::String getSessionName() const;

    /** Sesiones abiertas recientemente (mas reciente primero). */
    juce::StringArray getRecentSessions() const;

private:
    void attachEdit (std::unique_ptr<te::Edit>);
    void addToRecent (const juce::File&);
    void handleAsyncUpdate() override               { saveSession(); }              // tras una grabacion
    void timerCallback() override;

    std::unique_ptr<te::Engine> engine;
    AggregateDeviceType* aggregateType = nullptr;              // es del gestor de tarjetas del motor
    std::unique_ptr<te::SelectionManager> selectionManager;
    std::unique_ptr<te::Edit> edit;
    std::unique_ptr<SessionTc::AbsoluteClips> absoluteClips;   // despues de edit: se destruye antes
    std::unique_ptr<Solo::Watcher> soloWatcher;
    std::unique_ptr<Recorder> recorder;
    std::unique_ptr<Automation> automation;
    std::unique_ptr<Monitor> monitor;
    std::unique_ptr<Autosave> autosave;
    std::unique_ptr<Talkback> talkback;
    juce::File leftOpen;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioEngine)
};

} // namespace txs
