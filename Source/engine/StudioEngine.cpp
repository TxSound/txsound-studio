#include "Listen.h"
#include "Reference.h"
#include "StudioEngine.h"
#include "ListenOnly.h"
#include "SoundCard.h"
#include "EngineTexts.h"
#include "InputMonitor.h"
#include "SessionGuard.h"
#include "AafSort.h"
#include "MeterTapPlugin.h"
#include "PanLaw.h"
#include "TrackGain.h"
#include "OfflineChain.h"
#include "PluginShelf.h"
#include "Templates.h"
#include "UserTemplates.h"
#include "TrackHelpers.h"
#include "Routing.h"
#include "Folders.h"
#include "SessionTimecode.h"
#include "Controllers.h"
#include "ClipGain.h"
#include "VideoFile.h"
#include "ui/PluginWindow.h"
#include "Basics.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
    const char* sessionsRootKey = "txSessionsRoot";
    const char* openSessionKey = "txOpenSession";       // se quita al cerrar la sesion: si sigue ahi al arrancar, Studio se cerro mal
    juce::File& sessionsRootOverride()  { static juce::File f; return f; }
}


namespace
{
    //==========================================================================
    /** Comportamiento de interfaz que necesita el motor: ventanas de plugin,
        avisos y tareas largas con barra de progreso. */
    class StudioUIBehaviour : public te::UIBehaviour
    {
    public:
        explicit StudioUIBehaviour (StudioEngine& s) : studio (s) {}

        // La sesion abierta es la que manejan las controladoras (transporte, rec...)
        te::Edit* getCurrentlyFocusedEdit() override                         { return studio.getEdit(); }
        te::Edit* getLastFocusedEdit() override                              { return studio.getEdit(); }
        te::SelectionManager* getCurrentlyFocusedSelectionManager() override { return studio.getEdit() != nullptr ? &studio.getSelectionManager() : nullptr; }

        std::unique_ptr<juce::Component> createPluginWindow (te::PluginWindowState& pws) override
        {
            if (auto ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
                return PluginWindow::create (ws->plugin);

            return {};
        }

        void recreatePluginWindowContentAsync (te::Plugin& p) override
        {
            if (auto w = dynamic_cast<PluginWindow*> (p.windowState->pluginWindow.get()))
                return w->recreateEditorAsync();

            UIBehaviour::recreatePluginWindowContentAsync (p);
        }

        void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
        {
            struct ProgressThread : public juce::ThreadWithProgressWindow
            {
                explicit ProgressThread (te::ThreadPoolJobWithProgress& j)
                    : ThreadWithProgressWindow (j.getJobName(), true, false), job (j) {}

                void run() override
                {
                    while (! threadShouldExit())
                    {
                        if (job.runJob() == juce::ThreadPoolJob::jobHasFinished)
                            break;

                        setProgress (job.getCurrentTaskProgress());
                    }

                    // Cancelado entre dos bloques: una vuelta mas, ya avisado, para que cierre y borre lo que llevaba. Si no, quedaba un
                    // archivo a medias que parecia el resultado
                    if (threadShouldExit())
                    {
                        job.signalJobShouldExit();
                        job.runJob();
                    }
                }

                te::ThreadPoolJobWithProgress& job;
            };

            ProgressThread t (job);
            t.runThread();
        }

        void showWarningAlert (const juce::String& title, const juce::String& message) override
        {
            // El mismo aviso no se apila (Tracktion lo repite por cada pista o puerto)
            if (showing->contains (message))
                return;

            showing->add (message);
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                              .withTitle (title).withMessage (message).withButton ("OK"),
                                          [shown = showing, message] (int) { shown->removeString (message); });
        }

        void showWarningMessage (const juce::String& message) override
        {
            if (message == "Couldn't open the MIDI port" || message == "Couldn't open device")
                return showWarningAlert (T ("Puerto MIDI no disponible"),
                                         T ("Otro programa (por ejemplo, Nuendo o Pro Tools) está usando el puerto MIDI de la controladora o de un teclado, "
                                            "o no está conectado. Studio funciona igual, sin él.\n\n"
                                            "Para usarlo aquí, cierra el otro programa y vuelve a abrir la sesión."));

            showWarningAlert (TXSTUDIO_PRODUCT_NAME, message);
        }

        void showInfoMessage (const juce::String& message) override
        {
            // Con respuesta, aunque no haga nada: sin ella JUCE se queda aqui esperando a que se cierre
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::InfoIcon, TXSTUDIO_PRODUCT_NAME, message), [] (int) {});
        }

    private:
        StudioEngine& studio;
        std::shared_ptr<juce::StringArray> showing = std::make_shared<juce::StringArray>();
    };

    //==========================================================================
    class StudioEngineBehaviour : public te::EngineBehaviour
    {
    public:
        // El escaneo de plugins se hace en un proceso aparte: un VST3 defectuoso no tumba la app
        bool canScanPluginsOutOfProcess() override                       { return true; }

        // Los desactivados no se cargan, tampoco en las sesiones que los llevan
        bool shouldLoadPlugin (te::ExternalPlugin& p) override           { return te::EngineBehaviour::shouldLoadPlugin (p) && ! PluginShelf::isDisabled (p.engine, p.desc); }

        // Las tarjetas las abre StudioEngine, despues de anadir las agregadas a los tipos del sistema
        bool autoInitialiseDeviceManager() override                      { return false; }

        // Como en Pro Tools/Nuendo por defecto: el audio grabado no se estira al cambiar el tempo
        bool areAudioClipsRemappedWhenTempoChanges() override            { return false; }
        bool areAutoTempoClipsRemappedWhenTempoChanges() override        { return false; }
        bool arePluginsRemappedWhenTempoChanges() override               { return false; }     // y su automatizacion tampoco

        bool shouldProcessAuxSendWhenTrackIsMuted (te::AuxSendPlugin& s) override    { return Routing::sendsWhileSilent (s); }

        // Curvas exactas: por defecto Tracktion las trocea cada 10 ms (y rehace todos los trozos con cada cambio)
        bool interpolateAutomation() override                            { return false; }
        bool areClipSlotsEnabled() override                              { return false; }

        // El de Tracktion para el master y la escucha es 4, y ahi cuentan los internos: no dejaba llenar los cinco huecos
        te::EditLimits getEditLimits() override                          { te::EditLimits l; l.maxNumMasterPlugins = 16; return l; }

        // En Sustituir, lo que habia en la pista no se oye mientras se graba encima
        bool muteTrackContentsWhilstRecording() override                 { return Recorder::shouldMuteWhileRecording(); }

        // Controladoras: ninguna de Tracktion; Mackie Control (StudioMackie) y HUI los anade Controllers::initialise
        ControlSurfaces getDesiredControlSurfaces() override
        {
            ControlSurfaces c;
            c.mackieMCU = c.mackieC4 = c.iconProG2 = c.tranzport = c.alphaTrack = c.remoteSL = c.remoteSLCompact = c.automap = false;
            return c;
        }
    };

    const char* recentKey = "txRecentSessions";
    const char* aggregateKey = "txAggregateCards";
}

//==============================================================================
StudioEngine::StudioEngine (const juce::String& settingsName)
{
    EngineTexts::install();
    Controllers::openOnlyChosenPorts();
    engine = std::make_unique<te::Engine> (settingsName,
                                           std::make_unique<StudioUIBehaviour> (*this),
                                           std::make_unique<StudioEngineBehaviour>());

    ConnectStation::install (*engine);

    {
        auto& dm = engine->getDeviceManager();
        dm.deviceManager.getAvailableDeviceTypes();             // primero los del sistema: con uno puesto a mano, JUCE ya no los crea
        auto type = std::make_unique<AggregateDeviceType>();
        aggregateType = type.get();
        type->setConfig (AggregateConfig::fromString (engine->getPropertyStorage().getPropertiesFile().getValue (aggregateKey)));
        type->scanForDevices();
        dm.deviceManager.addAudioDeviceType (std::move (type));
        dm.initialise (te::DeviceManager::defaultNumChannelsToOpen, te::DeviceManager::defaultNumChannelsToOpen);
        SoundCard::afterStart (*engine);
    }

    Recorder::setRetrospectiveMinutes (*engine, Recorder::retrospectiveMinutes (*engine));
    engine->getPluginManager().createBuiltInType<MeterTapPlugin>();
    engine->getPluginManager().createBuiltInType<MonitorControlPlugin>();
    engine->getPluginManager().createBuiltInType<ConnectSendPlugin>();
    engine->getPluginManager().createBuiltInType<ReferencePlugin>();
    engine->getPluginManager().createBuiltInType<ListenPlugin>();
    Monitor::install();
    ListenOnly::install();
    Monitor::load (*engine);
    engine->getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine->getPluginManager().createBuiltInType<AutoMutePlugin>();
    engine->getPluginManager().createBuiltInType<TrackGainPlugin>();
    Basics::install (engine->getPluginManager());
    Solo::install();
    Routing::installIdRemapping();
    PanLaw::install();
    InputMonitor::install();
    selectionManager = std::make_unique<te::SelectionManager> (*engine);

    talkback = std::make_unique<Talkback> (*engine);
    talkback->getEdit = [this] { return edit.get(); };
    connect = std::make_unique<ConnectStation> (*engine);
    connect->getEdit = [this] { return edit.get(); };
    connect->onInputsChanged = [this]
    {
        if (edit != nullptr)
        {
            nameRecordings();
            SoundCard::recordWith (*engine, SessionFormat::of (*edit).bits);
            TrackHelpers::restoreInputs (*edit);
        }
    };

    TrackHelpers::applyDefaultInputLayout (*engine);
    Controllers::initialise (*engine);
    startTimerHz (30);

    auto saved = engine->getPropertyStorage().getPropertiesFile().getValue (sessionsRootKey);

    if (saved.isNotEmpty())
        sessionsRootOverride() = juce::File (saved);

    if (const auto open = engine->getPropertyStorage().getPropertiesFile().getValue (openSessionKey); juce::File::isAbsolutePath (open))
        leftOpen = juce::File (open);
}

/** Sin tarjeta abierta (no hay, o la tiene otro programa) nadie recoge los cambios de posicion, y el cursor volvia
    a su sitio al soltar el raton. Se mantiene la ultima posicion pedida: se puede editar igual, aunque no suene. */
void StudioEngine::timerCallback()
{
    if (edit == nullptr || engine->getDeviceManager().deviceManager.getCurrentAudioDevice() != nullptr)
        return;

    if (auto epc = edit->getTransport().getCurrentPlaybackContext())
        if (const auto pending = epc->getPendingPositionChange())
            edit->getTransport().setPosition (*pending);        // renueva el plazo en que Tracktion no la toca
}

StudioEngine::~StudioEngine()
{
    stopTimer();
    closeSession();
    talkback.reset();
    connect.reset();
    selectionManager.reset();
    engine.reset();
}

AggregateDevice* StudioEngine::getAggregateDevice() const
{
    return dynamic_cast<AggregateDevice*> (engine->getDeviceManager().deviceManager.getCurrentAudioDevice());
}

juce::String StudioEngine::useAggregate (const AggregateConfig& config)
{
    auto& dm = engine->getDeviceManager().deviceManager;
    const auto lastType = dm.getCurrentAudioDeviceType();
    const auto lastSetup = dm.getAudioDeviceSetup();

    dm.closeAudioDevice();                                      // suelta las tarjetas antes de volver a cogerlas
    aggregateType->setConfig (config);
    aggregateType->scanForDevices();
    engine->getPropertyStorage().getPropertiesFile().setValue (aggregateKey, config.toString());

    auto setup = lastSetup;
    setup.outputDeviceName = setup.inputDeviceName = AggregateDevice::deviceName;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
    dm.setCurrentAudioDeviceType (AggregateDeviceType::typeName, true);
    auto error = dm.setAudioDeviceSetup (setup, true);

    if (getAggregateDevice() != nullptr && getAggregateDevice()->isOpen())
        return {};

    if (error.isEmpty()) error = "No se han podido abrir las tarjetas";

    if (lastType != AggregateDeviceType::typeName)              // se vuelve a la que habia
    {
        dm.setCurrentAudioDeviceType (lastType, true);
        dm.setAudioDeviceSetup (lastSetup, true);
    }

    return error;
}

juce::File StudioEngine::getSessionsFolder()
{
    auto f = sessionsRootOverride();

    if (f == juce::File() || ! f.isDirectory())
        f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                .getChildFile ("TxSound Studio").getChildFile ("Sesiones");

    f.createDirectory();
    return f;
}

void StudioEngine::setSessionsFolder (const juce::File& f)
{
    sessionsRootOverride() = f;
    engine->getPropertyStorage().getPropertiesFile().setValue (sessionsRootKey, f.getFullPathName());
}

static juce::String contentOf (te::Edit&);

juce::Result StudioEngine::createSession (const juce::String& rawName, const juce::String& templateId,
                                         const juce::String& rateId, std::int64_t startFrame, const Sound& sound, juce::String* warning)
{
    auto name = juce::File::createLegalFileName (rawName.trim());

    if (name.isEmpty())
        return juce::Result::fail (T ("Escribe un nombre para la sesión."));

    auto folder = getSessionsFolder().getChildFile (name);

    if (folder.exists())
        return juce::Result::fail (T ("Ya existe una sesión llamada «") + name + T ("»."));

    // Una plantilla propia es una sesion sin clips: se copia y se abre
    const auto own = UserTemplates::findSession (templateId);

    if (templateId.startsWith ("perfil:") && (! own || ! Autosave::isReadable (own->file)))
        return juce::Result::fail (T ("Esa plantilla ya no está, o su archivo está dañado."));

    // El nombre va dos veces (carpeta y archivo), y dentro aun van las copias y los audios, con los suyos
    if (folder.getFullPathName().length() + name.length() > 190)
        return juce::Result::fail (T ("El nombre es demasiado largo para Windows en esa carpeta: acórtalo unos ") + juce::String ((folder.getFullPathName().length() + name.length() - 190 + 1) / 2 + 1) + T (" signos."));

    if (! folder.createDirectory() || ! folder.getChildFile ("Audio").createDirectory())
        return juce::Result::fail (T ("No se ha podido crear la carpeta de la sesión."));

    closeSession();

    auto file = folder.getChildFile (name + sessionExtension);
    const bool copied = own && own->file.copyFileTo (file);
    auto newEdit = ! own ? te::createEmptyEdit (*engine, file) : copied ? te::loadEditFromFile (*engine, file) : nullptr;

    if (newEdit == nullptr)
        return juce::Result::fail (T ("No se ha podido crear la sesión."));

    const auto said = own ? juce::String() : Templates::apply (*newEdit, templateId);
    if (warning != nullptr) *warning = said;
    const auto* rate = tc::findRate (rateId.toStdString());
    SessionTc::setup (*newEdit, rate != nullptr ? *rate : tc::defaultRate(), startFrame);
    if (sound.firstBar > 0) { SessionTc::setDisplay (*newEdit, SessionTc::Display::bars); SessionTc::setFirstBar (*newEdit, sound.firstBar); }
    SessionFormat::set (*newEdit, sound.format);
    PanLaw::set (*newEdit, sound.pan);
    newEdit->getUndoManager().clearUndoHistory();
    attachEdit (std::move (newEdit));
    saveSession();
    if (! edit->hasChangedSinceSaved()) freshContent = contentOf (*edit);
    addToRecent (file);

    if (said.isNotEmpty() && warning == nullptr)
        engine->getUIBehaviour().showInfoMessage (said);

    return juce::Result::ok();
}

juce::Result StudioEngine::openSession (const juce::File& file)
{
    if (! file.existsAsFile())
        return juce::Result::fail (T ("No se encuentra el archivo de sesión."));

    // Un archivo vacio o cortado se abriria como una sesion nueva, y al cerrar se guardaria encima
    if (! Autosave::isReadable (file))
        return juce::Result::fail (T ("El archivo de la sesión está dañado y no se puede leer. No se ha modificado."));

    closeSession();

    auto loaded = te::loadEditFromFile (*engine, file);

    if (loaded == nullptr)
        return juce::Result::fail (T ("No se ha podido abrir la sesión."));

    attachEdit (std::move (loaded));
    addToRecent (file);
    return juce::Result::ok();
}

void StudioEngine::nameRecordings()
{
    for (int i = 0; i < engine->getDeviceManager().getNumWaveInDevices(); ++i)
        if (auto wi = engine->getDeviceManager().getWaveInDevice (i))
            wi->setFilenameMask (juce::String ("%projectdir%") + juce::File::getSeparatorString() + "Audio"
                                  + juce::File::getSeparatorString() + "%track%_%take%");
}

void StudioEngine::attachEdit (std::unique_ptr<te::Edit> newEdit)
{
    edit = std::move (newEdit);
    freshContent.clear();
    edit->playInStopEnabled = true;
    absoluteClips = std::make_unique<SessionTc::AbsoluteClips> (*edit);   // audio anclado al TC, no a compases

    // Las grabaciones van a la carpeta Audio de la sesion, como en Pro Tools
    auto audioDir = edit->editFileRetriever().getParentDirectory().getChildFile ("Audio");
    audioDir.createDirectory();

    nameRecordings();

    ClipGain::makeUnique (*edit);
    Folders::repair (*edit);
    Recorder::recoverZone (*edit);
    offline = std::make_unique<OfflineChain::Service> (*edit);
    Video::upgrade (*edit, [] (const juce::File& f) -> std::optional<Video::Info>
    {
        juce::String error;
        const auto source = VideoFile::open (f, error);
        return source != nullptr ? std::optional<Video::Info> (source->info()) : std::nullopt;
    });
    MeterTapPlugin::ensureOnMaster (*edit);
    monitor = std::make_unique<Monitor> (*edit);

    if (monitor->wereSkipped())
        engine->getUIBehaviour().showWarningAlert (T ("Plugins de escucha desactivados"),
                                                   T ("La última vez, Studio se cerró mientras cargaba los plugins de la escucha. Para que puedas trabajar, "
                                                      "esta vez no se han cargado.\n\nVuelve a ponerlos en el mezclador, en la tira Escucha."));

    // La tarjeta, a la frecuencia de la sesion. Las que no la guardan, a la que tenia puesta el usuario
    if (! SessionFormat::isStored (*edit))
        SoundCard::restoreRate (*engine);
    else if (const auto f = SessionFormat::of (*edit); ! SoundCard::useRate (*engine, f.rate))
        engine->getUIBehaviour().showWarningAlert (T ("Frecuencia de la sesión"), T ("La sesión va a ") + SessionFormat::rateText (f.rate)
            + T (" y la tarjeta de sonido no se ha podido poner a esa frecuencia. Suena bien, pero se grabará a la que tiene la tarjeta."));

    edit->getTransport().ensureContextAllocated();
    SoundCard::recordWith (*engine, SessionFormat::of (*edit).bits);
    TrackHelpers::restoreInputs (*edit);
    connect->sessionOpened (*edit);
    midiIn = std::make_unique<MidiIn::Watcher> (*edit);
    Routing::restoreOutputs (*edit);
    soloWatcher = std::make_unique<Solo::Watcher> (*edit);
    Solo::refresh (*edit);
    recorder = std::make_unique<Recorder> (*edit);
    recorder->onRecorded = [this] { triggerAsyncUpdate(); };
    automation = std::make_unique<Automation> (*edit);
    engine->getExternalControllerManager().setCurrentEdit (edit.get(), selectionManager.get());
    autosave = std::make_unique<Autosave> (*edit);
    autosave->onError = [this] (const juce::String& folder)
    {
        engine->getUIBehaviour().showWarningAlert (T ("Copia automática"),
                                                   T ("No se ha podido hacer la copia automática de la sesión en:\n") + folder
                                                     + T ("\n\nComprueba que hay sitio en el disco y que se puede escribir en esa carpeta. Mientras tanto, guarda a menudo."));
    };

    auto& props = engine->getPropertyStorage().getPropertiesFile();
    props.setValue (openSessionKey, getSessionFile().getFullPathName());
    props.saveIfNeeded();       // ya: si Studio se cierra de golpe, tiene que estar en el disco

    sendChangeMessage();
}

void StudioEngine::saveSession()
{
    if (edit == nullptr)
        return;

    // Lo que se ha movido a mano tras repartir un AAF: la proxima vez ira alli
    if (const auto name = AafSort::profileOf (*edit); name.isNotEmpty())
        if (auto p = WorkProfile::load (name); AafSort::learnFrom (*edit, p) > 0)
            p.saveLearned();

    freshContent.clear();
    te::EditFileOperations (*edit).save (true, true, false);

    // No por lo que devuelve save(): tambien es true si ha fallado y se ha elegido seguir
    if (autosave != nullptr && ! edit->hasChangedSinceSaved())
        autosave->saved();

    if (monitor != nullptr)
        monitor->save();
}

void StudioEngine::finishPending()
{
    talkback->stop();
    edit->getTransport().stop (false, true);
    if (OfflineChain::beforeSave) OfflineChain::beforeSave();
    if (offline != nullptr) offline->check();
    cancelPendingUpdate();
    automation->finishAll();
}

juce::Array<juce::File>& StudioEngine::rescueFolders()
{
    static juce::Array<juce::File> f { juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TxSound Studio").getChildFile ("Sesiones rescatadas"),
                                       juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("TxSound Studio rescatadas") };
    return f;
}

StudioEngine::Kept StudioEngine::saveBeforeQuit()
{
    if (edit == nullptr)
        return {};

    finishPending();
    saveSession();

    if (! edit->hasChangedSinceSaved())
        return {};

    autosave->copyNow();
    return { false, autosave->isSafe() ? Autosave::folderFor (getSessionFile()) : autosave->rescue (rescueFolders()) };
}

/** Lo que hay en una sesion, sin lo que el motor apunta solo al abrirla: el cursor, la hora y las entradas que nadie usa. */
static juce::String contentOf (te::Edit& e)
{
    auto s = e.state.createCopy();
    s.removeChild (s.getChildWithName (te::IDs::TRANSPORT), nullptr);
    s.removeProperty (te::IDs::lastSignificantChange, nullptr);
    if (auto in = s.getChildWithName (te::IDs::INPUTDEVICES); in.isValid())
    {
        for (int i = in.getNumChildren(); --i >= 0;)
            if (in.getChild (i).getNumChildren() == 0 && in.getChild (i).getNumProperties() <= 2) in.removeChild (i, nullptr);      // solo el identificador y el nombre
        if (in.getNumChildren() == 0) s.removeChild (in, nullptr);
    }
    // El motor tambien cambia de sitio sus pistas internas (tempo, tonalidades): las de audio y las carpetas, en su orden; lo demas, por su nombre
    juce::StringArray rest;
    juce::String tracks;
    for (auto c : s) if (c.hasType (te::IDs::TRACK) || c.hasType (te::IDs::FOLDERTRACK)) tracks << c.toXmlString(); else rest.add (c.toXmlString());
    rest.sort (false);
    s.removeAllChildren (nullptr);
    return s.toXmlString() + tracks + rest.joinIntoString ("\n");
}

bool StudioEngine::hasUnsaved() const
{
    if (edit == nullptr) return false;
    edit->getUndoManager().dispatchPendingMessages();       // el ultimo cambio se apunta un momento despues
    if (edit->getTransport().isRecording()) return true;
    if (! edit->hasChangedSinceSaved()) return false;

    // Una sesion recien creada se marca como cambiada ella sola: sin nada distinto, no se pregunta. Con plugins de fuera no se sabe: se pregunta
    if (freshContent.isEmpty()) return true;
    for (auto* p : te::getAllPlugins (*edit, true)) if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr) return true;
    return contentOf (*edit) != freshContent;
}

void StudioEngine::closeSession()
{
    const bool discard = std::exchange (discardNext, false);

    if (discard && edit != nullptr)
    {
        finishPending();
        if (autosave != nullptr) autosave->copyNow();
        if (monitor != nullptr) monitor->save();            // la escucha es del equipo, no de la sesion
    }

    closeSession (! discard);
}

void StudioEngine::closeSession (bool save)
{
    if (edit == nullptr)
        return;

    finishPending();
    if (save) saveSession();
    else      Autosave::discardPending (getSessionFile());

    // No se ha podido guardar y se cierra igual: lo hecho queda en una copia, y al abrirla otra vez se ofrece recuperarlo
    if (save && autosave != nullptr && edit->hasChangedSinceSaved())
    {
        autosave->copyNow();

        // Tampoco cabe la copia (disco lleno, desconectado...): se deja entera en otro sitio
        if (! autosave->isSafe())
        {
            const auto file = autosave->rescue (rescueFolders());
            engine->getUIBehaviour().showWarningAlert (T ("Guardar sesión"), file != juce::File()
                ? T ("No se ha podido guardar «") + getSessionName() + T ("» en su carpeta. Lo que has hecho está en:\n") + file.getFullPathName() + T ("\n\nÁbrela desde ahí. No muevas el audio de la carpeta de antes: lo sigue usando.")
                : T ("No se ha podido guardar «") + getSessionName() + T ("» en ningún sitio: los últimos cambios se han perdido."));
        }
    }

    autosave.reset();
    auto& props = engine->getPropertyStorage().getPropertiesFile();
    props.removeValue (openSessionKey);
    props.saveIfNeeded();
    automation.reset();
    midiIn.reset();
    recorder.reset();
    soloWatcher.reset();
    selectionManager->deselectAll();
    engine->getExternalControllerManager().setCurrentEdit (nullptr, nullptr);
    absoluteClips.reset();

    // La interfaz suelta sus pistas (Track::Ptr) ANTES de destruir la sesion: una pista que sobrevive
    // a su Edit falla al destruirse (fallo al cerrar Studio con una sesion abierta)
    auto old = std::move (edit);
    sendSynchronousChangeMessage();
    SessionGuard::releaseAll();
    offline.reset();
    monitor.reset();
    old.reset();
    engine->getAudioFileManager().releaseAllFiles();        // si no, la carpeta de una sesion ya cerrada no se podia mover ni borrar hasta salir de Studio
}

juce::Result StudioEngine::canSaveAs (const juce::String& rawName, const juce::File& folder) const
{
    const auto name = juce::File::createLegalFileName (rawName.trim());

    if (edit == nullptr || name.isEmpty())
        return juce::Result::fail (T ("Escribe un nombre para la sesión."));

    if (folder != getSessionFile().getParentDirectory() && folder.exists())
        return juce::Result::fail (T ("Ya existe la carpeta «") + folder.getFileName() + T ("»."));

    if (folder.getChildFile (name + sessionExtension).exists())
        return juce::Result::fail (T ("Ya existe una sesión llamada «") + name + T ("»."));

    return juce::Result::ok();
}

juce::Result StudioEngine::copySessionFiles (const juce::File& from, const juce::File& to, const std::function<bool (double)>& progress)
{
    struct Item { juce::File file; juce::int64 size; };
    std::vector<Item> items;
    juce::int64 total = 0, done = 0;
    const auto copies = Autosave::folderFor (from.getChildFile ("x"));

    for (const auto& f : from.findChildFiles (juce::File::findFiles, true))
        if (! f.hasFileExtension (sessionExtension) && ! f.isAChildOf (copies) && ! f.isAChildOf (to))
        {
            items.push_back ({ f, f.getSize() });
            total += f.getSize();
        }

    if (! to.createDirectory())
        return juce::Result::fail (T ("No se ha podido crear la carpeta de la sesión."));

    if (const auto room = to.getBytesFreeOnVolume(); room > 0 && room < total + 50 * 1024 * 1024)
    {
        to.deleteRecursively();
        return juce::Result::fail (T ("No hay sitio en ese disco: hacen falta ") + juce::File::descriptionOfSizeInBytes (total) + ".");
    }

    juce::HeapBlock<char> block (1 << 20);

    for (auto& i : items)
    {
        const auto dest = to.getChildFile (i.file.getRelativePathFrom (from));
        dest.getParentDirectory().createDirectory();
        juce::FileInputStream in (i.file);
        bool ok = in.openedOk();

        {
            juce::FileOutputStream out (dest);
            ok = ok && out.openedOk();

            while (ok && ! in.isExhausted())
            {
                const int n = in.read (block, 1 << 20);
                ok = n >= 0 && out.write (block, (size_t) juce::jmax (0, n));
                done += n;

                if (progress && ! progress (total > 0 ? (double) done / (double) total : 1.0))
                {
                    ok = false;
                    break;
                }
            }

            out.flush();
            ok = ok && out.getStatus().wasOk();
        }

        if (! ok)
        {
            to.deleteRecursively();
            return juce::Result::fail (T ("No se ha podido copiar ") + i.file.getFileName() + ".");
        }

        dest.setLastModificationTime (i.file.getLastModificationTime());
    }

    return juce::Result::ok();
}

/** Las rutas completas que apuntan dentro de la carpeta de antes pasan a ser relativas a la sesion, y las relativas que salen
    de ella (audio que no se copio), completas: desde otra carpeta apuntarian a otro sitio. */
static void makeRelative (juce::ValueTree v, const juce::File& folder)
{
    for (int i = 0; i < v.getNumProperties(); ++i)
    {
        const auto id = v.getPropertyName (i);

        if (const auto& p = v[id]; p.isString() && juce::File::isAbsolutePath (p.toString()))
            if (const juce::File f (p.toString()); f.isAChildOf (folder))
                v.setProperty (id, f.getRelativePathFrom (folder).replaceCharacter ('\\', '/'), nullptr);

        if (const auto text = v[id].isString() ? v[id].toString() : juce::String(); text.startsWith ("../") || text.startsWith ("..\\"))
            if (const auto f = folder.getChildFile (text); f.exists())
                v.setProperty (id, f.getFullPathName(), nullptr);
    }

    for (auto child : v)
        makeRelative (child, folder);
}

juce::Result StudioEngine::saveSessionAs (const juce::String& rawName, const juce::File& folder)
{
    if (edit == nullptr)
        return juce::Result::fail (T ("No hay ninguna sesión abierta."));

    const auto before = getSessionFile();
    const auto name = juce::File::createLegalFileName (rawName.trim());
    const auto dest = folder.getChildFile (name + sessionExtension);

    if (name.isEmpty() || dest.exists())
        return juce::Result::fail (name.isEmpty() ? T ("Escribe un nombre para la sesión.") : T ("Ya existe una sesión llamada «") + name + T ("»."));

    edit->getTransport().stop (false, false);
    cancelPendingUpdate();

    if (folder == before.getParentDirectory())
    {
        // La misma sesion abierta, con otro archivo: ni se recargan los plugins ni se pierde el deshacer
        edit->editFileRetriever = [dest] { return dest; };
        saveSession();

        if (! dest.existsAsFile())
        {
            edit->editFileRetriever = [before] { return before; };
            return juce::Result::fail (T ("No se ha podido guardar en ") + folder.getFullPathName());
        }

        Autosave::discardPending (before);
        auto& props = engine->getPropertyStorage().getPropertiesFile();
        props.setValue (openSessionKey, dest.getFullPathName());
        props.saveIfNeeded();
        addToRecent (dest);
        return juce::Result::ok();
    }

    edit->flushState();
    auto state = edit->state.createCopy();
    makeRelative (state, before.getParentDirectory());

    if (const auto xml = state.createXml(); xml == nullptr || ! folder.createDirectory() || ! xml->writeTo (dest))
        return juce::Result::fail (T ("No se ha podido guardar en ") + folder.getFullPathName());

    closeSession (false);           // los cambios sin guardar van solo a la nueva
    return openSession (dest);
}

juce::File StudioEngine::getSessionFile() const
{
    return edit != nullptr ? edit->editFileRetriever() : juce::File();
}

juce::String StudioEngine::getSessionName() const
{
    return getSessionFile().getFileNameWithoutExtension();
}

juce::StringArray StudioEngine::getRecentSessions() const
{
    juce::StringArray list;
    list.addTokens (engine->getPropertyStorage().getPropertiesFile().getValue (recentKey), "|", {});
    list.removeEmptyStrings();

    juce::StringArray existing;

    for (auto& s : list)
        if (juce::File (s).existsAsFile())
            existing.add (s);

    return existing;
}

void StudioEngine::addToRecent (const juce::File& f)
{
    auto list = getRecentSessions();
    list.removeString (f.getFullPathName());
    list.insert (0, f.getFullPathName());

    while (list.size() > 10)
        list.remove (list.size() - 1);

    engine->getPropertyStorage().getPropertiesFile().setValue (recentKey, list.joinIntoString ("|"));
}

} // namespace txs
