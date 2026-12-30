/*
    TxSound Studio — DAW gratuito de TxSound.
    Software libre bajo GPLv3 (motor Tracktion Engine, GPLv3).
*/

#include "engine/QuietErrors.h"
#include "engine/StudioEngine.h"
#include "ui/Notice.h"
#include "ui/MainComponent.h"
#include "ui/FloatingWindow.h"
#include "ui/PluginWindow.h"
#include "ui/PluginHosting.h"
#include "ui/UiScale.h"

namespace txs
{

class MainWindow : public juce::DocumentWindow,
                   private juce::ChangeListener
{
public:
    MainWindow (StudioEngine& studio, juce::ApplicationCommandManager& commands)
        : DocumentWindow (TXSTUDIO_PRODUCT_NAME, juce::Colour (0xff0d0f12), DocumentWindow::allButtons),
          props (studio.getEngine().getPropertyStorage().getPropertiesFile())
    {
        UiScale::load (props);          // antes de crear nada: la ventana y los menus nacen ya con su tamano
        setUsingNativeTitleBar (true);
        auto main = std::make_unique<MainComponent> (studio, commands);
        main->onTitleChange = [this] (const juce::String& t) { setName (t); };
        content = main.get();
        setContentOwned (main.release(), true);
        setMenuBar (content);
        setResizable (true, false);
        setMinimum();
        UiScale::changes().addChangeListener (this);
        // Monitor, posicion y tamano de la ultima vez (Edicion; Mezcla y Video tienen los suyos)
        FloatingWindow::restoreState (*this, props, "main", getBounds());
        restored = true;
        PluginWindow::setMainWindow (this);
        setVisible (true);
        content->grabKeyboardFocus();
    }

    ~MainWindow() override
    {
        PluginWindow::closeAll();                    // dependen de esta: Windows las destruiria con ella
        PluginWindow::setMainWindow (nullptr);
        UiScale::changes().removeChangeListener (this);
        FloatingWindow::saveState (*this, props, "main");
        props.saveIfNeeded();
        setMenuBar (nullptr);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

    void activeWindowStatusChanged() override
    {
        DocumentWindow::activeWindowStatusChanged();
        if (isActiveWindow()) PluginWindow::bringAllToFront();
    }

    void moved() override    { DocumentWindow::moved();   if (restored) FloatingWindow::saveState (*this, props, "main"); }
    void resized() override  { DocumentWindow::resized(); if (restored) FloatingWindow::saveState (*this, props, "main"); }

    MainComponent* content = nullptr;

private:
    /** 1000 x 640, o menos si con la escala elegida no cabe en la pantalla (un proyector). */
    void setMinimum()
    {
        const auto screen = UiScale::screenFor (this);
        setResizeLimits (juce::jmin (1000, screen.getWidth()), juce::jmin (640, screen.getHeight() - 40), 10000, 10000);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override    { setMinimum(); }

    juce::PropertiesFile& props;
    bool restored = false;
};

class Application : public juce::JUCEApplication
{
public:
    /** Lo primero de todo: tambien en el proceso que busca plugins. */
    Application()                                          { QuietErrors::apply (getCommandLineParameters().contains ("PluginScan")); }

    const juce::String getApplicationName() override       { return TXSTUDIO_PRODUCT_NAME; }
    const juce::String getApplicationVersion() override    { return TXSTUDIO_VERSION; }

    /** Una sola ventana de Studio: dos a la vez se pelearian por la tarjeta y podrian pisar la misma sesion.
        El escaneo de plugins si es otro proceso (Tracktion lo lanza con «PluginScan»). */
    bool moreThanOneInstanceAllowed() override             { return getCommandLineParameters().contains ("PluginScan"); }

    /** Se ha hecho doble clic en una sesion (o en el programa) con Studio ya abierto. */
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (window == nullptr)
            return;

        window->setMinimised (false);
        window->toFront (true);
        open (commandLine);
    }

    /** false si no se ha pedido ninguna sesion. */
    bool open (const juce::String& commandLine)
    {
        const juce::File file (juce::File::isAbsolutePath (commandLine.trim().unquoted()) ? commandLine.trim().unquoted() : juce::String());

        if (! file.hasFileExtension (StudioEngine::sessionExtension) || ! file.existsAsFile())
            return false;

        if (auto e = studio->getEdit())
        {
            if (te::EditFileOperations (*e).getEditFile() == file)
                return true;                                // ya es la que esta abierta

            if (e->getTransport().isRecording() || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
            {
                txs::notice (juce::MessageBoxIconType::InfoIcon, tx::T ("Abrir sesión"),
                    tx::T ("No se ha abierto «") + file.getFileNameWithoutExtension()
                      + tx::T ("»: antes hay que terminar de grabar o cerrar la ventana que está abierta."));
                return true;
            }
        }

        window->content->open (file);
        return true;
    }

    void initialise (const juce::String& commandLine) override
    {
        // Proceso hijo de escaneo de plugins: escanea y termina
        if (te::PluginManager::startChildProcessPluginScan (commandLine))
            return;

        studio = std::make_unique<StudioEngine>();
        commands = std::make_unique<juce::ApplicationCommandManager>();
        window = std::make_unique<MainWindow> (*studio, *commands);

        // Primero la tarjeta; despues, la sesion pasada por linea de comandos (doble clic en un .txstudio) o la que se quedo abierta
        window->content->checkCard ([this, commandLine]
        {
            if (window != nullptr && ! open (commandLine))
                window->content->offerLeftOpen();
        });
    }

    void shutdown() override
    {
        if (window != nullptr && window->content != nullptr)
            window->content->prepareToQuit();

        window.reset();
        commands.reset();
        studio.reset();

        // Todo guardado y cerrado: sin descargar las DLL de los plugins (ver PluginHosting)
        PluginHosting::finishProcess (getApplicationReturnValue());
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr && window->content != nullptr)
            window->content->askToQuit ([] { quit(); });
        else
            quit();
    }

private:
    std::unique_ptr<StudioEngine> studio;
    std::unique_ptr<juce::ApplicationCommandManager> commands;
    std::unique_ptr<MainWindow> window;
};

} // namespace txs

START_JUCE_APPLICATION (txs::Application)
