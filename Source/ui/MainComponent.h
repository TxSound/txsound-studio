#pragma once

#include "AppContext.h"
#include "StudioLook.h"
#include "TransportBar.h"
#include "EditView.h"
#include "MixerView.h"
#include "InstrumentPanel.h"
#include "ChannelEditor.h"
#include "HelpBar.h"
#include "Dialogs.h"
#include "FloatingWindow.h"
#include "IdentifyPanel.h"
#include "VersionsPanel.h"
#include "FetchPanel.h"
#include "PlayKey.h"
#include "PluginBrowser.h"
#include "MediaBrowser.h"
#include "TextPanel.h"
#include "VideoWindow.h"
#include "GuidePanel.h"

namespace txs
{

/**
    Ventana principal: menu, transporte, ventana de edicion / mezclador (como Pro Tools,
    se alterna entre las dos con Ctrl+= o F3 segun el perfil) y barra de ayuda. La Mezcla tambien
    puede ir en su propia ventana (Ver > Mezcla en ventana aparte), en cualquier monitor.
    Sin sesion abierta muestra la pantalla de inicio.
*/
class MainComponent : public juce::Component,
                      public juce::ApplicationCommandTarget,
                      public juce::MenuBarModel,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent (StudioEngine&, juce::ApplicationCommandManager&);
    ~MainComponent() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    /** Abre una sesion. Si tiene cambios de una copia automatica que no llegaron a guardarse, pregunta antes. */
    void open (const juce::File&);

    /** Al arrancar: si la ultima vez Studio se cerro mal, ofrece volver a la sesion que estaba abierta. */
    void offerLeftOpen();

    /** Si la tarjeta elegida no se ha podido abrir: avisa y ofrece reintentar. «then», al acabar o si no hace falta. */
    void checkCard (std::function<void()> then);

    /** Que es cada audio, cotejado con el guion. start: empieza ya a escuchar. */
    void showIdentify (bool show, bool start = false);
    IdentifyPanel* getIdentifyPanel() const         { return identifyPanel.get(); }

    /** Al salir: guarda la sesion. */
    void prepareToQuit();

    /** Guarda y llama a quit. Si no se puede guardar, no se cierra sin mas: lo dice, y se elige. */
    void askToQuit (std::function<void()> quit);

    /** Antes de dejar la sesion: si hay algo sin guardar, pregunta (Guardar / No guardar / Cancelar) y sigue con «then», que es quien la
        cierra. Con «No guardar», al cerrarse no se guarda. Con «Cancelar» no se llama. */
    void leaveSession (std::function<void()> then);

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override     { return nullptr; }
    /** Una referencia nueva con ese archivo, al principio de la sesion. Devuelve el problema, si lo hay. */
    juce::String addReference (int slot, const juce::File&);
    void chooseReference (int slot);
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void addAutomationModes (juce::PopupMenu&, bool every);
    void menuItemSelected (int, int) override {}

    std::function<void (const juce::String&)> onTitleChange;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void showMixer (bool);
    void showGuide (bool);          // Asistente guiado; se recuerda si estaba abierto
    GuidePanel::Host guideHost();
    int menuOf (juce::CommandID, juce::String* path = nullptr);     // en que menu esta; -1: en ninguno
    juce::Component* menuBar() const;
    void setMixerDetached (bool);   // Mezcla en su propia ventana (otro monitor)
    void showChannel (te::AudioTrack*);         // editor de canal (nullptr: cerrarlo)
    /** Que ventanas hay abiertas (Canal, Textos, Medios...): se recuerda en el equipo, y al abrir Studio o una sesion vuelven. */
    void rememberWindows();
    void reopenWindows();
    bool windowsSettled = false;                // mientras Studio las abre o las cierra por su cuenta, no se apunta nada
    void updateChannelWindow();
    void updateMixerWindow();
    void showKeyboard (bool);
    te::AudioTrack* instrumentToPlay();         // la que toca el teclado en pantalla
    void updateTitle();                         // el nombre de la sesion, en las ventanas
    void showVideo (bool);          // se recuerda si estaba abierta
    void importVideo (const juce::File& = {}, std::optional<double> dropped = {});
    void importAaf (const juce::File& = {});
public:
    void newFromFolder (const juce::File& = {});    // carpeta o zip; sin nada, se elige
private:
    void updateVideo();             // la ventana, segun la sesion abierta
    void addVideoItems (juce::PopupMenu&);
    const Connect::Api* videoTarget() const;    // a donde va la imagen ahora; nulo: a ningun sitio
    bool isBetweenSessions() const;             // sin sesion, con la conexion abierta y el video enviandose
    bool sendsVideo() const;        // la imagen de la ventana de video, tambien por TxSound Connect
    void sendVideo();               // la ultima; si no toca enviar, deja de hacerlo
    void addTrack (bool stereo);
    void placeTrack (te::AudioTrack*);          // recien creada: debajo de la elegida, y pasa a ser la elegida
    void saveAndQuit (std::function<void()> quit);
    void applyShortcutProfile();
    void updateLayout();
    void openNow (const juce::File&);
    void askRecovery (const juce::File&, const Autosave::Copy&);
    juce::PopupMenu copiesMenu();

    StudioEngine& studio;
    juce::ApplicationCommandManager& commands;
    HelpCatalog help;
    StudioLook lnf;
    AppContext ctx { studio, commands, help, lnf };

    TransportBar transport { ctx };
    EditView editView { ctx };
    MixerView mixerView { ctx };
    HelpBar helpBar { ctx };
    StartScreen startScreen { ctx };
    GuidePanel guide { ctx, *this, guideHost() };
    bool guideShown = false;
    bool askingToQuit = false, askingToLeave = false;
    juce::TooltipWindow tooltips { this, 600 };

    bool mixerShown = false;
    bool mixerDetached = false;
    void offerKeyFix();
    te::Edit* keyChecked = nullptr;
    std::unique_ptr<PlayKey> playKey;
    std::unique_ptr<IdentifyPanel> identifyPanel;
    std::unique_ptr<FloatingWindow> identifyWindow;
    std::unique_ptr<FloatingWindow> mixerWindow;   // despues de mixerView: se destruye antes
    ChannelEditor channelEditor { ctx };
    std::unique_ptr<FloatingWindow> channelWindow;
    std::unique_ptr<PluginBrowser> browser;
    std::unique_ptr<FloatingWindow> browserWindow;  // despues de browser
    void showBrowser (bool);
    std::unique_ptr<MediaIndex> mediaIndex;         // se crea la primera vez que se abre
    std::unique_ptr<MediaBrowser> media;
    std::unique_ptr<FloatingWindow> mediaWindow;
    void showMedia (bool);
    std::unique_ptr<TextPanel> textPanel;           // sigue vivo con la ventana cerrada: puede estar transcribiendo
    std::unique_ptr<FloatingWindow> textWindow;
    void showTexts (bool);
    void textStyleChanged();
    std::unique_ptr<KeyboardPanel> keyboard;
    std::unique_ptr<FloatingWindow> keyboardWindow; // despues de keyboard
    Video::Deck videoDeck;
    juce::Image videoPicture;                       // la ultima, por si Connect se inserta despues
    const Connect::Api* videoGoesTo = nullptr;
    bool videoInBlack = false;
    std::unique_ptr<VideoWindow> videoWindow;      // despues de videoDeck
};

} // namespace txs
