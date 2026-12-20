#include "StudioEngine.h"
#include "MeterTapPlugin.h"
#include "Templates.h"
#include "TrackHelpers.h"
#include "Routing.h"
#include "SessionTimecode.h"
#include "Controllers.h"
#include "ui/PluginWindow.h"

namespace txs
{

namespace
{
    const char* sessionsRootKey = "txSessionsRoot";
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
                }

                te::ThreadPoolJobWithProgress& job;
            };

            ProgressThread t (job);
            t.runThread();
        }

        void showWarningAlert (const juce::String& title, const juce::String& message) override
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
        }

        void showWarningMessage (const juce::String& message) override
        {
            showWarningAlert (TXSTUDIO_PRODUCT_NAME, message);
        }

        void showInfoMessage (const juce::String& message) override
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, TXSTUDIO_PRODUCT_NAME, message);
        }

    private:
        StudioEngine& studio;
    };

    //==========================================================================
    class StudioEngineBehaviour : public te::EngineBehaviour
    {
    public:
        // El escaneo de plugins se hace en un proceso aparte: un VST3 defectuoso no tumba la app
        bool canScanPluginsOutOfProcess() override                       { return true; }

        // Como en Pro Tools/Nuendo por defecto: el audio grabado no se estira al cambiar el tempo
        bool areAudioClipsRemappedWhenTempoChanges() override            { return false; }
        bool areAutoTempoClipsRemappedWhenTempoChanges() override        { return false; }
        bool areClipSlotsEnabled() override                              { return false; }

        // Controladoras: ninguna de Tracktion; Mackie Control (StudioMackie) y HUI los anade Controllers::initialise
        ControlSurfaces getDesiredControlSurfaces() override
        {
            ControlSurfaces c;
            c.mackieMCU = c.mackieC4 = c.iconProG2 = c.tranzport = c.alphaTrack = c.remoteSL = c.remoteSLCompact = c.automap = false;
            return c;
        }
    };

    const char* recentKey = "txRecentSessions";
}

//==============================================================================
StudioEngine::StudioEngine()
{
    engine = std::make_unique<te::Engine> ("TxSound Studio",
                                           std::make_unique<StudioUIBehaviour> (*this),
                                           std::make_unique<StudioEngineBehaviour>());

    engine->getPluginManager().createBuiltInType<MeterTapPlugin>();
    selectionManager = std::make_unique<te::SelectionManager> (*engine);

    TrackHelpers::applyDefaultInputLayout (*engine);
    Controllers::initialise (*engine);

    auto saved = engine->getPropertyStorage().getPropertiesFile().getValue (sessionsRootKey);

    if (saved.isNotEmpty())
        sessionsRootOverride() = juce::File (saved);
}

StudioEngine::~StudioEngine()
{
    closeSession();
    selectionManager.reset();
    engine.reset();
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

juce::Result StudioEngine::createSession (const juce::String& rawName, const juce::String& templateId,
                                         const juce::String& rateId, std::int64_t startFrame)
{
    auto name = juce::File::createLegalFileName (rawName.trim());

    if (name.isEmpty())
        return juce::Result::fail ("Escribe un nombre para la sesion.");

    auto folder = getSessionsFolder().getChildFile (name);

    if (folder.exists())
        return juce::Result::fail ("Ya existe una sesion llamada \"" + name + "\".");

    if (! folder.createDirectory() || ! folder.getChildFile ("Audio").createDirectory())
        return juce::Result::fail ("No se ha podido crear la carpeta de la sesion.");

    closeSession();

    auto file = folder.getChildFile (name + sessionExtension);
    auto newEdit = te::createEmptyEdit (*engine, file);

    if (newEdit == nullptr)
        return juce::Result::fail ("No se ha podido crear la sesion.");

    Templates::apply (*newEdit, templateId);
    const auto* rate = tc::findRate (rateId.toStdString());
    SessionTc::setup (*newEdit, rate != nullptr ? *rate : tc::defaultRate(), startFrame);
    newEdit->getUndoManager().clearUndoHistory();
    attachEdit (std::move (newEdit));
    saveSession();
    addToRecent (file);
    return juce::Result::ok();
}

juce::Result StudioEngine::openSession (const juce::File& file)
{
    if (! file.existsAsFile())
        return juce::Result::fail ("No se encuentra el archivo de sesion.");

    closeSession();

    auto loaded = te::loadEditFromFile (*engine, file);

    if (loaded == nullptr)
        return juce::Result::fail ("No se ha podido abrir la sesion.");

    attachEdit (std::move (loaded));
    addToRecent (file);
    return juce::Result::ok();
}

void StudioEngine::attachEdit (std::unique_ptr<te::Edit> newEdit)
{
    edit = std::move (newEdit);
    edit->playInStopEnabled = true;
    absoluteClips = std::make_unique<SessionTc::AbsoluteClips> (*edit);   // audio anclado al TC, no a compases

    // Las grabaciones van a la carpeta Audio de la sesion, como en Pro Tools
    auto audioDir = edit->editFileRetriever().getParentDirectory().getChildFile ("Audio");
    audioDir.createDirectory();

    for (int i = 0; i < engine->getDeviceManager().getNumWaveInDevices(); ++i)
        if (auto wi = engine->getDeviceManager().getWaveInDevice (i))
            wi->setFilenameMask (juce::String ("%projectdir%") + juce::File::getSeparatorString() + "Audio"
                                  + juce::File::getSeparatorString() + "%track%_%take%");

    MeterTapPlugin::ensureOnMaster (*edit);
    edit->getTransport().ensureContextAllocated();
    TrackHelpers::restoreInputs (*edit);
    Routing::restoreOutputs (*edit);
    engine->getExternalControllerManager().setCurrentEdit (edit.get(), selectionManager.get());

    sendChangeMessage();
}

void StudioEngine::saveSession()
{
    if (edit != nullptr)
        te::EditFileOperations (*edit).save (true, true, false);
}

void StudioEngine::closeSession()
{
    if (edit == nullptr)
        return;

    edit->getTransport().stop (false, true);
    saveSession();
    selectionManager->deselectAll();
    engine->getExternalControllerManager().setCurrentEdit (nullptr, nullptr);
    absoluteClips.reset();

    // La interfaz suelta sus pistas (Track::Ptr) ANTES de destruir la sesion: una pista que sobrevive
    // a su Edit falla al destruirse (fallo al cerrar Studio con una sesion abierta)
    auto old = std::move (edit);
    sendSynchronousChangeMessage();
    old.reset();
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
