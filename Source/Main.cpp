/*
    TxSound Studio — DAW gratuito de TxSound.
    Software libre bajo GPLv3 (motor Tracktion Engine, GPLv3).
*/

#include "engine/StudioEngine.h"
#include "ui/MainComponent.h"
#include "ui/FloatingWindow.h"

namespace txs
{

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (StudioEngine& studio, juce::ApplicationCommandManager& commands)
        : DocumentWindow (TXSTUDIO_PRODUCT_NAME, juce::Colour (0xff0d0f12), DocumentWindow::allButtons),
          props (studio.getEngine().getPropertyStorage().getPropertiesFile())
    {
        setUsingNativeTitleBar (true);
        auto main = std::make_unique<MainComponent> (studio, commands);
        main->onTitleChange = [this] (const juce::String& t) { setName (t); };
        content = main.get();
        setContentOwned (main.release(), true);
        setMenuBar (content);
        setResizable (true, false);
        setResizeLimits (1000, 640, 10000, 10000);
        // Monitor, posicion y tamano de la ultima vez (Edicion; Mezcla y Video tienen los suyos)
        FloatingWindow::restoreState (*this, props, "main", getBounds());
        restored = true;
        setVisible (true);
        content->grabKeyboardFocus();
    }

    ~MainWindow() override
    {
        FloatingWindow::saveState (*this, props, "main");
        props.saveIfNeeded();
        setMenuBar (nullptr);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

    void moved() override    { DocumentWindow::moved();   if (restored) FloatingWindow::saveState (*this, props, "main"); }
    void resized() override  { DocumentWindow::resized(); if (restored) FloatingWindow::saveState (*this, props, "main"); }

    MainComponent* content = nullptr;

private:
    juce::PropertiesFile& props;
    bool restored = false;
};

class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return TXSTUDIO_PRODUCT_NAME; }
    const juce::String getApplicationVersion() override    { return TXSTUDIO_VERSION; }
    bool moreThanOneInstanceAllowed() override             { return true; }   // el escaneo de plugins usa otro proceso

    void initialise (const juce::String& commandLine) override
    {
        // Proceso hijo de escaneo de plugins: escanea y termina
        if (te::PluginManager::startChildProcessPluginScan (commandLine))
            return;

        studio = std::make_unique<StudioEngine>();
        commands = std::make_unique<juce::ApplicationCommandManager>();
        window = std::make_unique<MainWindow> (*studio, *commands);

        // Abrir una sesion pasada por linea de comandos (doble clic en un .txstudio)
        auto arg = commandLine.trim().unquoted().trim();

        if (arg.endsWithIgnoreCase (StudioEngine::sessionExtension) && juce::File (arg).existsAsFile())
            studio->openSession (juce::File (arg));
    }

    void shutdown() override
    {
        if (window != nullptr && window->content != nullptr)
            window->content->prepareToQuit();

        window.reset();
        commands.reset();
        studio.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

private:
    std::unique_ptr<StudioEngine> studio;
    std::unique_ptr<juce::ApplicationCommandManager> commands;
    std::unique_ptr<MainWindow> window;
};

} // namespace txs

START_JUCE_APPLICATION (txs::Application)
