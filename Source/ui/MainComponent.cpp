#include "engine/Reference.h"
#include "WindowPlace.h"
#include "MainComponent.h"
#include "engine/NewTracks.h"
#include "Notice.h"
#include "FormatCheck.h"
#include "TrackActions.h"
#include "ScriptPlanPanel.h"
#include "engine/AafSort.h"
#include "engine/PieceCopy.h"
#include "engine/SoundCard.h"
#include "PluginHosting.h"
#include "PluginWindow.h"
#include "VideoImport.h"
#include "AafImportPanel.h"
#include "SaveAs.h"
#include "IntakePanel.h"
#include "TemplateUi.h"
#include "ConnectPanel.h"
#include "engine/Normalize.h"
#include "engine/VideoFile.h"
#include "MeterStyle.h"
#include "UiScale.h"
#include "engine/TrackHelpers.h"
#include "engine/Markers.h"
#include "engine/PanLaw.h"
#include "engine/Routing.h"
#include "engine/TrackGroups.h"
#include "GroupsUi.h"
#include "engine/Folders.h"
#include "engine/ClipOps.h"
#include "engine/Clipboard.h"

namespace txs
{

static const char* guideShownKey = "txGuideShown";

MainComponent::MainComponent (StudioEngine& s, juce::ApplicationCommandManager& cm)
    : studio (s), commands (cm), videoDeck ([] (const juce::File& f, juce::String& error) { return VideoFile::open (f, error); })
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    addAndMakeVisible (transport);
    ctx.selectedTracks = [this] { return editView.getSelectedTracks(); };
    ctx.pickTrack = [this] (te::AudioTrack& t, juce::ModifierKeys m)
    {
        if (m.isShiftDown())        editView.selectTracksTo (t);
        else if (m.isCtrlDown())    editView.toggleTrackSelection (t);
        else                        editView.selectTrack (&t);
        editView.scrollToTrack (t);
    };
    ctx.chooseReference = [this] (int slot) { chooseReference (slot); };
    addChildComponent (editView);
    addChildComponent (mixerView);
    addAndMakeVisible (helpBar);
    addAndMakeVisible (startScreen);
    addChildComponent (guide);
    startScreen.onGuide = [this] { showGuide (true); };

    transport.onViewChange = [this] (bool mixer) { showMixer (mixer); };
    mixerView.onEditChannel = [this] (te::AudioTrack& t) { showChannel (&t); };
    channelEditor.onScanPluginsRequested = [this] { if (mixerView.onScanPluginsRequested) mixerView.onScanPluginsRequested(); };
    channelEditor.onTrackChange = [this] { updateChannelWindow(); };
    mixerView.onScanPluginsRequested = [this]
    {
        Dialogs::showSettings (ctx, Dialogs::SettingsTab::plugins, [this] { applyShortcutProfile(); });
    };

    startScreen.onCreate = [this] (const juce::String& name, const juce::String& templateId,
                                   const juce::String& rateId, const juce::String& startTc, const StudioEngine::Sound& sound)
    {
        const auto* rate = tc::findRate (rateId.toStdString());
        const auto start = tc::parse (startTc.trim().toStdString(), rate != nullptr ? *rate : tc::defaultRate());

        if (! start)
        {
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Nueva sesión"),
                T ("El inicio «") + startTc.trim() + T ("» no es un timecode válido. Escribe HH:MM:SS:FF, por ejemplo 00:00:00:00."));
            return;
        }

        auto r = studio.createSession (name, templateId, rateId, *start, sound);

        if (r.failed())
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Nueva sesión"), r.getErrorMessage());
    };

    startScreen.onOpen = [this] (const juce::File& f) { open (f); };
    startScreen.onFolder = [this] (const juce::File& f) { newFromFolder (f); };

    commands.registerAllCommandsForTarget (this);
    commands.setFirstCommandTarget (this);   // los atajos llegan tambien desde la ventana de Mezcla aparte
    MeterStyle::load (studio.getEngine().getPropertyStorage().getPropertiesFile());
    Normalize::loadMono (studio.getEngine().getPropertyStorage().getPropertiesFile());
    Shortcuts::loadOwn (studio.getEngine().getPropertyStorage().getPropertiesFile());
    applyShortcutProfile();
    addKeyListener (commands.getKeyMappings());
    setWantsKeyboardFocus (true);

    WindowPlace::install (&studio.getEngine().getPropertyStorage().getPropertiesFile());
    playKey = std::make_unique<PlayKey> ([this] (const juce::KeyPress& k)
    {
        const int order = studio.getEdit() != nullptr ? (int) commands.getKeyMappings()->findCommandForKeyPress (k) : 0;
        return order == Cmd::playStop || order == Cmd::record ? order : 0;
    },
    [this] (int order) { commands.invokeDirectly (order, true); });

    studio.addChangeListener (this);
    editView.onVideoDropped = [this] (const juce::File& f, std::optional<double> t) { importVideo (f, t); };
    editView.getVideoLane().onTimecodeChange = [this]
    {
        if (videoWindow != nullptr) videoWindow->getView().reloadTimecodeStyle();
        commands.commandStatusChanged();
    };
    editView.getTextLane().onStyleChange = [this] { textStyleChanged(); };
    editView.getTextLane().onPanel = [this] { showTexts (true); };
    editView.onAafDropped = [this] (const juce::File& f) { importAaf (f); };
    UiScale::changes().addChangeListener (this);
    Dialogs::onMarkersClosed = [this] { rememberWindows(); };
    setSize (1400, 860);

    if (studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue ("txMixerDetached", false))
        setMixerDetached (true);

    updateLayout();
    updateVideo();
    showGuide (studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (guideShownKey, false));
    startTimerHz (15);

    if (auto c = ConnectStation::current())
        c->closeWindows = [] { ConnectPanel::closeWindows(); };

    // Con la ventana ya a la vista: cargar los plugins tarda un momento
    juce::Timer::callAfterDelay (400, [sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (auto c = ConnectStation::current(); c != nullptr && sp != nullptr)
            c->openAtStart();
    });
}

MainComponent::~MainComponent()
{
    windowsSettled = false;
    Dialogs::onMarkersClosed = nullptr;
    stopTimer();
    playKey.reset();
    WindowPlace::install (nullptr);
    ConnectPanel::closeWindows();

    if (auto c = ConnectStation::current())
        c->closeWindows = nullptr;

    if (mixerWindow != nullptr)
        mixerWindow->saveState();

    mixerWindow.reset();
    if (channelWindow != nullptr) channelWindow->saveState();
    showKeyboard (false);
    showBrowser (false);
    showMedia (false);
    showTexts (false);
    textPanel.reset();
    channelEditor.onTrackChange = nullptr;
    channelWindow.reset();
    videoWindow.reset();
    commands.setFirstCommandTarget (nullptr);
    studio.removeChangeListener (this);
    UiScale::changes().removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void MainComponent::openNow (const juce::File& f)
{
    leaveSession ([this, f]
    {
        if (const auto r = studio.openSession (f); r.failed())
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Abrir sesión"), r.getErrorMessage());
    });
}

void MainComponent::leaveSession (std::function<void()> then)
{
    if (! studio.hasUnsaved()) return then();
    if (std::exchange (askingToLeave, true)) return;

    auto* w = new juce::AlertWindow (T ("Hay cambios sin guardar"), T ("¿Guardas los cambios de «") + studio.getSessionName()
                                         + T ("»?\n\nSi no los guardas, la sesión se queda como la última vez que la guardaste. Lo de ahora queda en Archivo > Copias automáticas."),
                                     juce::MessageBoxIconType::QuestionIcon);
    w->addButton (T ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("No guardar"), 2);
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), then] (int r)
    {
        if (safe == nullptr) return;
        safe->askingToLeave = false;
        if (r == 0) return;
        safe->studio.discardOnClose (r == 2);
        then();
        if (safe != nullptr) safe->studio.discardOnClose (false);
    }), true);
}

void MainComponent::open (const juce::File& chosen)
{
    auto f = chosen;

    // Una copia abierta desde su carpeta no encontraria los audios
    if (Autosave::isCopy (f))
    {
        f = Autosave::bringOut (chosen);

        if (f == juce::File())
        {
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Abrir una copia"),
                T ("No se ha podido escribir en la carpeta de la sesión. Comprueba que hay sitio en el disco."));
            return;
        }
    }

    if (const auto copy = Autosave::pending (f))
        askRecovery (f, *copy);
    else
        openNow (f);
}

/** «hoy a las 12:30» o «22/12/2026 a las 12:30». */
static juce::String when (juce::Time t)
{
    const auto today = juce::Time::getCurrentTime();
    const bool isToday = t.getDayOfYear() == today.getDayOfYear() && t.getYear() == today.getYear();
    return (isToday ? juce::String ("hoy") : t.formatted ("%d/%m/%Y")) + t.formatted (" a las %H:%M");
}

void MainComponent::askRecovery (const juce::File& f, const Autosave::Copy& copy)
{
    const bool readable = Autosave::isReadable (f);
    const auto name = f.getFileNameWithoutExtension();
    juce::String text;

    if (readable)
        text = T ("Studio se cerró sin guardar los últimos cambios de «") + name + T ("».\n\nCopia automática: ") + when (copy.time)
                 + T ("\nGuardada por última vez: ") + when (f.getLastModificationTime())
                 + T ("\n\nSi recuperas los cambios, la sesión guardada no se pierde: queda en su carpeta «Copias de seguridad».");
    else
        text = T ("El archivo de «") + name + T ("» está dañado o no está, pero hay una copia automática de ") + when (copy.time)
                 + T (".\n\n¿Quieres recuperar la sesión desde esa copia?");

    auto options = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle (T ("Recuperar sesión"))
                       .withMessage (text).withButton (T ("Recuperar los cambios"));

    if (readable)
        options = options.withButton (T ("Abrir la guardada"));

    juce::AlertWindow::showAsync (options.withButton (T ("Ahora no")),
                                  [safe = juce::Component::SafePointer<MainComponent> (this), f, readable] (int button)
    {
        if (safe == nullptr || button == 0)
            return;                                         // «Ahora no»: volvera a preguntarlo al abrirla

        if (button == 1)
        {
            if (const auto r = Autosave::recover (f); r.failed())
            {
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Recuperar sesión"), r.getErrorMessage());
                return;
            }
        }
        else if (readable)
        {
            Autosave::discardPending (f);                   // la copia sigue en Archivo > Copias automaticas
        }

        safe->openNow (f);
    });
}

void MainComponent::checkCard (std::function<void()> then)
{
    const auto name = SoundCard::missing (studio.getEngine());

    if (name.isEmpty())
    {
        if (then) then();
        return;
    }

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle (T ("La tarjeta de sonido no está disponible"))
                                      .withMessage (T ("No se puede abrir «") + name + T ("», la tarjeta elegida.\n\nPuede estar apagada, desconectada o en uso por otro programa "
                                                       "(Nuendo, Pro Tools…). Studio no ha puesto otra en su lugar: si sigues, podrás editar pero no sonará nada."))
                                      .withButton (T ("Reintentar")).withButton (T ("Elegir otra…")).withButton (T ("Seguir sin sonido")),
                                  [safe = juce::Component::SafePointer<MainComponent> (this), then] (int button)
    {
        if (safe == nullptr) return;

        if (button == 1)
        {
            SoundCard::retry (safe->studio.getEngine());
            return safe->checkCard (then);
        }

        if (then) then();
        if (button == 2) Dialogs::showSettings (safe->ctx, Dialogs::SettingsTab::audio, [safe] { if (safe != nullptr) safe->applyShortcutProfile(); });
    });
}

void MainComponent::offerLeftOpen()
{
    const auto f = studio.takeLeftOpen();

    if (f == juce::File() || studio.getEdit() != nullptr)
        return;

    if (const auto copy = Autosave::pending (f))
        return askRecovery (f, *copy);

    if (! f.existsAsFile())
        return;

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle (T ("Volver a la sesión"))
                                      .withMessage (T ("La última vez, Studio se cerró de forma inesperada con «") + f.getFileNameWithoutExtension()
                                                      + T ("» abierta. No hay ninguna copia automática más reciente que lo guardado.\n\n¿Quieres volver a abrirla?"))
                                      .withButton (T ("Abrir la sesión")).withButton (T ("Ahora no")),
                                  [safe = juce::Component::SafePointer<MainComponent> (this), f] (int button)
    {
        if (safe != nullptr && button == 1)
            safe->openNow (f);
    });
}

juce::PopupMenu MainComponent::copiesMenu()
{
    juce::PopupMenu m, every;
    const auto session = studio.getSessionFile();
    const auto list = session != juce::File() ? Autosave::copies (session) : std::vector<Autosave::Copy>();

    for (auto& c : list)
        m.addItem (T ("Abrir la de ") + when (c.time), [safe = juce::Component::SafePointer<MainComponent> (this), f = c.file]
        {
            if (safe == nullptr)
                return;

            if (auto e = safe->studio.getEdit(); e != nullptr && e->getTransport().isRecording())
                txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Abrir una copia"), T ("Antes hay que terminar de grabar."));
            else
                safe->open (f);
        });

    if (list.empty())
        m.addItem (session != juce::File() ? T ("Esta sesión todavía no tiene copias") : T ("Abre una sesión para ver sus copias"), false, false, nullptr);

    const auto now = Autosave::minutes (studio.getEngine());

    for (int minutes : { 1, 3, 5, 10, 15 })
        every.addItem (minutes == 1 ? T ("Cada minuto") : T ("Cada ") + juce::String (minutes) + " minutos", true, juce::approximatelyEqual (now, (double) minutes),
                       [this, minutes] { Autosave::setMinutes (studio.getEngine(), minutes); });

    every.addSeparator();
    every.addItem (T ("No hacer copias automáticas"), true, now <= 0.0, [this] { Autosave::setMinutes (studio.getEngine(), 0.0); });

    m.addSeparator();
    m.addItem (T ("Ver la carpeta de copias"), ! list.empty(), false, [f = Autosave::folderFor (session)] { f.revealToUser(); });
    m.addSubMenu (T ("Hacer una copia"), every);
    return m;
}

void MainComponent::askToQuit (std::function<void()> quit)
{
    if (askingToQuit)
        return;

    leaveSession ([this, quit]
    {
        if (studio.isDiscarding()) { studio.closeSession(); return quit(); }
        saveAndQuit (quit);
    });
}

void MainComponent::saveAndQuit (std::function<void()> quit)
{
    askingToQuit = true;            // al guardar puede salir un aviso, y se puede volver a pulsar la X
    const auto kept = studio.saveBeforeQuit();

    if (kept.saved)
    {
        askingToQuit = false;
        return quit();
    }

    const auto where = kept.copy.isDirectory() ? T ("Lo que has hecho está en una copia, y se te ofrecerá recuperarla al abrir la sesión:\n") + kept.copy.getFullPathName()
                     : kept.copy != juce::File() ? T ("Lo que has hecho está en otro sitio. Ábrela desde ahí:\n") + kept.copy.getFullPathName()
                     : T ("Tampoco se ha podido hacer una copia: si cierras, pierdes lo que no está guardado.");

    auto* w = new juce::AlertWindow (T ("La sesión no se ha podido guardar"), T ("Comprueba que hay sitio en el disco, que sigue conectado y que ningún otro programa tiene abierta la sesión.\n\n") + where,
                                     juce::MessageBoxIconType::WarningIcon);
    w->addButton (T ("Seguir en Studio"), 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
    w->addButton (T ("Cerrar igualmente"), 1);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), quit] (int result)
    {
        if (safe == nullptr) return;
        safe->askingToQuit = false;
        if (result == 1) quit();
    }), true);
}

void MainComponent::prepareToQuit()
{
    studio.closeSession();
}

void MainComponent::applyShortcutProfile()
{
    Shortcuts::applyProfile (commands, Dialogs::getShortcutProfile (studio.getEngine()));
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &UiScale::changes())
    {
        helpBar.repaint();
        return resized();
    }

    // Una vez por sesion abierta, con la ventana ya pintada
    if (auto* e = studio.getEdit(); e != keyChecked)
    {
        keyChecked = e;
        if (auto* r = studio.getRecorder())         // tambien para las controladoras
        {
            r->selected = [this] { return editView.chosenSpan(); };
            r->tell = [this] (const juce::String& s) { editView.showNotice (s); };
        }
        if (e != nullptr) juce::Timer::callAfterDelay (300, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->offerKeyFix(); });
    }

    windowsSettled = false;
    editView.editChanged();
    mixerView.editChanged();
    showChannel (nullptr);
    // Con la sesion nueva ya a la vista, las que habia
    juce::Timer::callAfterDelay (150, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->reopenWindows(); });
    startScreen.refresh();
    updateLayout();
    updateVideo();
    guide.sessionChanged();
    commands.commandStatusChanged();

   #if JUCE_LINUX
    // Solo para pruebas automaticas en Linux (sin dialogos de archivo)
    if (auto testFiles = juce::SystemStats::getEnvironmentVariable ("TXSTUDIO_TEST_IMPORT", {}); testFiles.isNotEmpty())
        if (auto e = studio.getEdit(); e != nullptr && te::getAudioTracks (*e).size() > 0
                                       && te::getAudioTracks (*e).getFirst()->getClips().isEmpty())
            editView.importFiles (juce::StringArray::fromTokens (testFiles, ";", {}), te::getAudioTracks (*e).getFirst(), 1.0, EditView::Import::dropped);
   #endif
}

void MainComponent::offerKeyFix()
{
    auto* e = studio.getEdit();
    static const juce::Identifier leaveId ("txKeyLeftAsIs");
    if (e == nullptr || (bool) e->state[leaveId]) return;           // ya se dijo que no en esta sesion
    const auto keys = Routing::keysHeard (*e);
    if (keys.isEmpty()) return;
    juce::StringArray names;
    juce::Array<te::EditItemID> ids;
    for (auto* k : keys) { names.add (T ("«") + k->getName() + T ("»")); ids.add (k->itemID); }

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle (T ("La llave suena en la mezcla"))
        .withMessage (names.joinIntoString (", ") + (names.size() == 1 ? T (" hace de llave de un plugin y, además, suena en la mezcla. ") : T (" hacen de llave de un plugin y, además, suenan en la mezcla. "))
                      + T ("Lo que recibe se oye dos veces: por su pista y por la llave.\n\n"
                           "Si la pones en «Solo llave», el plugin sigue funcionando igual, pero esas voces bajarán (unos 6 dB si el envío está a 0) y tendrás que repasar la mezcla. "
                           "Se puede deshacer."))
        .withButton (T ("Poner en «Solo llave»")).withButton (T ("Dejarlo como está")),
        [sp = juce::Component::SafePointer<MainComponent> (this), e, ids] (int button)
    {
        if (sp == nullptr || sp->studio.getEdit() != e) return;
        if (button != 1) { e->state.setProperty (leaveId, true, nullptr); e->markAsChanged(); return; }
        e->getUndoManager().beginNewTransaction (T ("Poner en «Solo llave»"));
        for (auto id : ids)
            if (auto* t = te::findAudioTrackForID (*e, id)) Routing::setOutput (*t, { Routing::Output::Type::keyOnly, {}, {} });
        sp->mixerView.editChanged();
        sp->editView.showNotice (T ("Hecho. Repasa el nivel de las voces: habrán bajado."));
    });
}

void MainComponent::updateLayout()
{
    const bool hasEdit = studio.getEdit() != nullptr;
    if (! hasEdit && ! startScreen.isVisible())
        helpBar.show ("start.new");         // que no se quede la ayuda de la ventana anterior

    startScreen.setVisible (! hasEdit);
    transport.setVisible (hasEdit);
    if (mixerDetached)
        mixerShown = false;

    editView.setVisible (hasEdit && ! mixerShown);
    mixerView.setVisible (hasEdit && (mixerShown || mixerDetached));
    transport.setMixerShown (mixerShown);
    updateMixerWindow();

    updateTitle();
    resized();

    if (hasEdit)
        grabKeyboardFocus();
}

void MainComponent::showMixer (bool m)
{
    if (mixerDetached)
    {
        // Mezcla en su ventana: la tecla de alternar lleva a una u otra ventana
        if (m && mixerWindow != nullptr && mixerWindow->isVisible())
            mixerWindow->toFront (true);
        else if (auto top = getTopLevelComponent())
            top->toFront (true);

        transport.setMixerShown (false);
        return;
    }

    mixerShown = m;
    updateLayout();
}

void MainComponent::setMixerDetached (bool d)
{
    if (d == mixerDetached)
        return;

    mixerDetached = d;
    studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txMixerDetached", d);

    if (d)
    {
        removeChildComponent (&mixerView);
        mixerWindow = std::make_unique<FloatingWindow> (T ("Mezcla — ") + TXSTUDIO_PRODUCT_NAME, "mixer",
                                                        studio.getEngine().getPropertyStorage().getPropertiesFile(),
                                                        commands, juce::Rectangle<int> (1200, 760));
        mixerWindow->setView (&mixerView);
        mixerWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)]
                                                                         { if (sp != nullptr) sp->setMixerDetached (false); }); };
        mixerShown = false;
    }
    else
    {
        if (mixerWindow != nullptr)
        {
            mixerWindow->saveState();
            mixerWindow->setView (nullptr);
            mixerWindow.reset();
        }

        addChildComponent (mixerView);
    }

    updateLayout();
    commands.commandStatusChanged();
}

//==============================================================================
void MainComponent::showGuide (bool show)
{
    guideShown = show;
    studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (guideShownKey, show);
    guide.setVisible (show);
    resized();
    guide.setActive (show);
    commands.commandStatusChanged();
}

juce::Component* MainComponent::menuBar() const
{
    auto window = findParentComponentOfClass<juce::DocumentWindow>();
    return window != nullptr ? window->getMenuBarComponent() : nullptr;
}

int MainComponent::menuOf (juce::CommandID id, juce::String* path)
{
    for (int i = 0; i < getMenuBarNames().size(); ++i)
    {
        const auto m = getMenuForIndex (i, {});

        for (juce::PopupMenu::MenuItemIterator item (m); item.next();)
            if (item.getItem().itemID == id)
            {
                if (path != nullptr) *path = getMenuBarNames()[i] + "  >  " + item.getItem().text;
                return i;
            }
    }

    return -1;
}

GuidePanel::Host MainComponent::guideHost()
{
    GuidePanel::Host h;
    h.showView = [this] (bool mixer) { if (mixer != mixerShown || mixerDetached) showMixer (mixer); };
    h.reveal = [this] (te::AudioTrack& t) { editView.revealTrack (t, false); };
    h.prepareStart = [this] (const juce::String& id) { startScreen.chooseTemplate (id); };
    h.close = [this] { showGuide (false); };
    h.menuBar = [this] { return menuBar(); };
    h.menuIndex = [this] (juce::CommandID id) { return menuOf (id); };
    h.menuPath = [this] (juce::CommandID id) { juce::String s; menuOf (id, &s); return s; };
    h.openMenu = [this] (juce::CommandID id)
    {
        const int index = menuOf (id);
        if (index < 0) return;

        auto bar = menuBar();
        auto title = bar != nullptr ? bar->getChildComponent (index) : nullptr;
        auto o = juce::PopupMenu::Options().withInitiallySelectedItem (id).withItemThatMustBeVisible (id);
        o = title != nullptr ? o.withTargetComponent (title) : o.withTargetScreenArea (getScreenBounds().withHeight (1).withWidth (1));
        getMenuForIndex (index, {}).showMenuAsync (o);
    };
    return h;
}

static const char* openWindowsKey = "txOpenWindows";
static const char* channelTrackKey = "txChannelTrack";      // «id ruta de la sesion»

void MainComponent::rememberWindows()
{
    if (! windowsSettled) return;
    juce::StringArray open;
    auto add = [&open] (bool is, const char* id) { if (is) open.add (id); };
    add (channelWindow != nullptr, "channel");
    add (textWindow != nullptr, "texts");
    add (mediaWindow != nullptr, "media");
    add (browserWindow != nullptr, "plugins");
    add (keyboardWindow != nullptr, "keyboard");
    add (Dialogs::isShowingMarkers(), "markers");

    auto& props = studio.getEngine().getPropertyStorage().getPropertiesFile();
    if (channelWindow != nullptr && channelEditor.getTrack() != nullptr)
        props.setValue (channelTrackKey, channelEditor.getTrack()->itemID.toString() + " " + studio.getSessionFile().getFullPathName());
    props.setValue (openWindowsKey, open.joinIntoString (" "));
}

void MainComponent::reopenWindows()
{
    auto* e = studio.getEdit();
    if (windowsSettled) return;
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)        // no se abren por encima de una pregunta
    {
        juce::Timer::callAfterDelay (500, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->reopenWindows(); });
        return;
    }

    const auto open = juce::StringArray::fromTokens (studio.getEngine().getPropertyStorage().getPropertiesFile().getValue (openWindowsKey), " ", {});
    bool any = false;
    auto back = [&] (const char* id, bool isOpen, auto&& show) { if (open.contains (id) && ! isOpen) { show(); any = true; } };

    if (e != nullptr)       // sin sesion no pintan nada; se quedan apuntadas para cuando la haya
    {
        back ("media", mediaWindow != nullptr, [this] { showMedia (true); });
        back ("plugins", browserWindow != nullptr, [this] { showBrowser (true); });
        back ("keyboard", keyboardWindow != nullptr, [this] { showKeyboard (true); });
        back ("texts", textWindow != nullptr, [this] { showTexts (true); });
        back ("markers", Dialogs::isShowingMarkers(), [this] { Dialogs::showMarkers (ctx); });
        back ("channel", channelWindow != nullptr, [&]
        {
            const auto saved = studio.getEngine().getPropertyStorage().getPropertiesFile().getValue (channelTrackKey);
            te::AudioTrack* t = nullptr;
            if (saved.fromFirstOccurrenceOf (" ", false, false) == studio.getSessionFile().getFullPathName())
                t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*e, te::EditItemID::fromString (saved.upToFirstOccurrenceOf (" ", false, false))));
            if (t == nullptr) t = te::getAudioTracks (*e).getFirst();
            if (t != nullptr) showChannel (t);
        });
        windowsSettled = true;
        if (any) if (auto* w = getTopLevelComponent(); w != nullptr && w->isOnDesktop()) { w->toFront (true); editView.grabKeyboardFocus(); }
    }
}

static const char* videoShownKey = "txVideoShown";

void MainComponent::showVideo (bool show)
{
    studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (videoShownKey, show);
    updateVideo();
    commands.commandStatusChanged();
}

void MainComponent::updateVideo()
{
    // Solo con una sesion abierta y si el usuario la quiere a la vista
    const bool show = studio.getEdit() != nullptr
                       && studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (videoShownKey, false);

    if (! show)
    {
        videoWindow.reset();
        videoDeck.close();
        videoPicture = {};
        sendVideo();
        return;
    }

    if (videoWindow != nullptr)
        return;

    videoWindow = std::make_unique<VideoWindow> (ctx, videoDeck);
    videoWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)]
                                                                     { if (sp != nullptr) sp->showVideo (false); }); };
    videoWindow->onMenu = [this] (juce::PopupMenu& m) { addVideoItems (m); };
    videoWindow->getView().onFrame = [this] (const juce::Image& image, const juce::String&) { videoPicture = image; sendVideo(); };
    videoWindow->setVisible (true);
}

static const char* videoToConnectKey = "txVideoToConnect";

bool MainComponent::sendsVideo() const
{
    return studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (videoToConnectKey, true);
}

const Connect::Api* MainComponent::videoTarget() const
{
    auto e = studio.getEdit();
    return e != nullptr && videoWindow != nullptr && sendsVideo() && ! (Video::clips (*e).isEmpty() && Texts::items (*e).isEmpty()) ? Connect::api (e) : nullptr;
}

bool MainComponent::isBetweenSessions() const
{
    auto c = ConnectStation::current();
    return studio.getEdit() == nullptr && videoGoesTo != nullptr && sendsVideo() && c != nullptr && c->isOpen();
}

void MainComponent::sendVideo()
{
    auto api = videoTarget();

    // Entre un proyecto y otro la conexion sigue: en negro. Si se dejara de enviar, Connect capturaria otra ventana
    if (api == nullptr && isBetweenSessions())
    {
        if (! std::exchange (videoInBlack, true))
            Connect::sendPicture (*videoGoesTo, {});

        return;
    }

    videoInBlack = false;

    if (videoGoesTo != nullptr && videoGoesTo != api)
        Connect::stopPicture (*videoGoesTo);

    videoGoesTo = api;

    if (api != nullptr)
        Connect::sendPicture (*api, videoPicture);
}

void MainComponent::timerCallback()
{
    PluginHosting::raiseDialogs();

    // Minimizada, la ventana no se refresca sola, pero al otro lado tienen que seguir viendo la imagen
    if (videoWindow != nullptr && videoWindow->isMinimised())
        videoWindow->getView().update();

    // Connect se puede insertar o quitar con la ventana ya abierta
    if (videoTarget() != videoGoesTo)
        sendVideo();
}

void MainComponent::importVideo (const juce::File& f, std::optional<double> dropped)
{
    auto done = [sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (sp == nullptr) return;
        if (auto e = sp->studio.getEdit()) Video::showTrack (*e, true);
        sp->showVideo (true);
    };

    if (f == juce::File())
        VideoImport::choose (ctx, done);
    else
        VideoImport::show (ctx, f, done, dropped);
}

void MainComponent::importAaf (const juce::File& f)
{
    auto video = [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showVideo (true); };

    if (f == juce::File())
        AafImport::choose (ctx, video);
    else
        AafImport::show (ctx, f, video);
}

void MainComponent::newFromFolder (const juce::File& f)
{
    IntakeUi::Hooks h;
    // Lo que falte de la plantilla se dice al final, con lo demas: encima de la importacion, son dos avisos a la vez
    auto missing = std::make_shared<juce::String>();
    h.createSession = [this, missing] (const IntakePanel::Options& o)
    {
        const tc::Rate* rate = &tc::defaultRate();
        std::int64_t start = 0;

        if (const auto own = UserTemplates::findSession (o.templateId))
        {
            const auto info = UserTemplates::infoOf (*own);
            if (auto* r = tc::findRate (info.rateId.toStdString())) rate = r;
            start = tc::parse (info.startTc.toStdString(), *rate).value_or (0);
        }

        return studio.createSession (o.name, o.templateId, rate->id, start, { o.format, PanLaw::forNewSessions }, missing.get());
    };
    h.onVideo = [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showVideo (true); };
    h.checkScript = [this] (const juce::String& file, const juce::String& profile, ScriptPlan::Plan p, std::function<void (std::optional<ScriptPlan::Plan>)> then) { ScriptPlanUi::show (ctx, file, profile, std::move (p), std::move (then)); };
    h.onDone = [sp = juce::Component::SafePointer<MainComponent> (this), missing] (const juce::String& done)
    {
        const auto s = missing->isEmpty() ? done : done + "\n\n" + *missing;
        if (sp == nullptr) return;
        sp->commands.invokeDirectly (Cmd::zoomToFit, true);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::InfoIcon, T ("Proyecto preparado"), s),
                                      [sp] (int)
                                      {
                                          if (sp == nullptr) return;
                                          if (auto* e = sp->studio.getEdit(); e != nullptr && ScriptPlanUi::stored (*e)) sp->showIdentify (true, true);
                                          FormatCheck::afterImport (sp->ctx, {});
                                      });
    };

    if (f != juce::File())             IntakeUi::show (ctx, f, h);
    else if (startScreen.isShowing())  IntakeUi::choose (ctx, startScreen.getFolderButton(), h);
    else                               IntakeUi::choose (ctx, *this, h);
}

void MainComponent::addVideoItems (juce::PopupMenu& m)
{
    auto e = studio.getEdit();
    const auto all = e != nullptr ? Video::clips (*e) : juce::Array<Video::Clip>();
    auto clip = videoWindow != nullptr ? videoWindow->getView().currentClip() : Video::Clip();

    if (! clip.isValid() && ! all.isEmpty())        // fuera de todos: el ultimo que empieza antes del cursor o, si no, el primero
    {
        clip = all.getFirst();
        for (auto& c : all) if (c.start() <= e->getTransport().getPosition().inSeconds() && c.end() > clip.end()) clip = c;
    }

    const bool has = clip.isValid();
    const auto origin = has ? Video::originStart (*e, clip.info()) : std::nullopt;

    // Se comprueba al elegir: con el menu abierto la sesion puede haber cambiado
    auto place = [this, e, clip] (const char* name, double start)
    {
        if (studio.getEdit() != e || e == nullptr || ! clip.isValid())
            return;

        e->getUndoManager().beginNewTransaction (T (name));
        Video::setStart (*e, clip, start);
    };

    if (has)
        m.addSectionHeader (clip.name());

    m.addItem (T ("Colocar el vídeo en el cursor"), has, false,
               [this, e, place] { if (studio.getEdit() == e && e != nullptr) place ("Colocar vídeo", Video::toFrame (*e, e->getTransport().getPosition().inSeconds())); });
    m.addItem (origin ? T ("Colocar en su TC de origen (") + clip.startTc() + ")" : T ("Colocar en su TC de origen (no lleva)"),
               origin.has_value(), false, [place, origin, clip] { place ("Colocar vídeo", *origin + clip.offset()); });
    m.addSeparator();
    m.addCommandItem (&commands, Cmd::videoToConnect);
    m.addSeparator();
    m.addItem (T ("Importar vídeo…"), e != nullptr, false, [this] { importVideo(); });
    m.addItem (T ("Convertir a un formato cómodo para editar"), has && ! clip.info().intra, false,
               [this, e, clip] { if (studio.getEdit() == e && clip.isValid()) VideoImport::convert (ctx, clip, {}); });
    m.addItem (T ("Quitar este vídeo de la sesión"), has, false, [this, e, clip]
    {
        if (e == nullptr || studio.getEdit() != e || ! clip.isValid())
            return;

        e->getUndoManager().beginNewTransaction (T ("Quitar vídeo"));
        Video::remove (*e, clip);
    });
}

void MainComponent::showChannel (te::AudioTrack* t)
{
    if (t == nullptr)
    {
        channelEditor.setTrack (nullptr);

        if (channelWindow != nullptr)
        {
            channelWindow->saveState();
            channelWindow->setView (nullptr);
            channelWindow.reset();
            commands.commandStatusChanged();
            rememberWindows();
        }

        return;
    }

    channelEditor.setTrack (t);

    if (channelWindow == nullptr)
    {
        channelWindow = std::make_unique<FloatingWindow> (T ("Canal"), "channel", studio.getEngine().getPropertyStorage().getPropertiesFile(), commands, juce::Rectangle<int> (1100, 720));
        channelWindow->setView (&channelEditor);
        channelWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showChannel (nullptr); }); };
    }

    updateChannelWindow();
    channelWindow->setVisible (true);
    channelWindow->toFront (true);
    commands.commandStatusChanged();
    rememberWindows();
}

void MainComponent::showKeyboard (bool show)
{
    if (! show)
    {
        if (keyboardWindow != nullptr)
        {
            keyboard->allOff();
            keyboardWindow->saveState();
            keyboardWindow->setView (nullptr);
            keyboardWindow.reset();
            keyboard.reset();
        }
    }
    else
    {
        if (keyboardWindow == nullptr)
        {
            keyboard = std::make_unique<KeyboardPanel> (ctx, [this] { return instrumentToPlay(); });
            keyboardWindow = std::make_unique<FloatingWindow> (T ("Teclado MIDI  —  ") + TXSTUDIO_PRODUCT_NAME, "keyboard", studio.getEngine().getPropertyStorage().getPropertiesFile(),
                                                               commands, juce::Rectangle<int> (860, 230));
            keyboardWindow->setView (keyboard.get());
            keyboardWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showKeyboard (false); }); };
        }

        keyboardWindow->setVisible (true);
        keyboardWindow->toFront (true);
        keyboard->focusKeys();
    }

    commands.commandStatusChanged();
    rememberWindows();
}

void MainComponent::showBrowser (bool show)
{
    if (! show)
    {
        if (browserWindow != nullptr)
        {
            browserWindow->saveState();
            browserWindow->setView (nullptr);
            browserWindow.reset();
            browser.reset();
        }
    }
    else
    {
        if (browserWindow == nullptr)
        {
            browser = std::make_unique<PluginBrowser> (ctx, [this] { return editView.getSelectedTrack(); }, [this] { if (mixerView.onScanPluginsRequested) mixerView.onScanPluginsRequested(); });
            browser->setLookAndFeel (&lnf);
            browserWindow = std::make_unique<FloatingWindow> (T ("Plugins  —  ") + TXSTUDIO_PRODUCT_NAME, "pluginBrowser", studio.getEngine().getPropertyStorage().getPropertiesFile(),
                                                              commands, juce::Rectangle<int> (800, 600));
            browserWindow->setView (browser.get());
            browserWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showBrowser (false); }); };
        }

        browserWindow->setVisible (true);
        browserWindow->toFront (true);
        browser->grabKeyboardFocus();
    }

    commands.commandStatusChanged();
    rememberWindows();
}

void MainComponent::showMedia (bool show)
{
    if (! show)
    {
        if (mediaWindow != nullptr)
        {
            mediaWindow->saveState();
            mediaWindow->setView (nullptr);
            mediaWindow.reset();
            media.reset();
        }
    }
    else
    {
        if (mediaWindow == nullptr)
        {
            auto& store = studio.getEngine().getPropertyStorage();
            if (mediaIndex == nullptr) mediaIndex = std::make_unique<MediaIndex> (store.getAppPrefsFolder().getChildFile ("medios.idx"));
            media = std::make_unique<MediaBrowser> (ctx, *mediaIndex, [this] (const MediaPiece& p) { return editView.placeMedia (p, editView.getSelectedTrack(), {}); });
            media->setLookAndFeel (&lnf);
            mediaWindow = std::make_unique<FloatingWindow> (T ("Medios  —  ") + TXSTUDIO_PRODUCT_NAME, "mediaBrowser", store.getPropertiesFile(), commands, juce::Rectangle<int> (880, 640));
            mediaWindow->setView (media.get());
            mediaWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showMedia (false); }); };
        }

        mediaWindow->setVisible (true);
        mediaWindow->toFront (true);
    }

    commands.commandStatusChanged();
    rememberWindows();
}

void MainComponent::textStyleChanged()
{
    if (videoWindow != nullptr) videoWindow->getView().reloadTextStyle();
}

void MainComponent::showIdentify (bool show, bool start)
{
    // La ventana se puede cerrar mientras escucha: el panel sigue
    if (! show)
    {
        if (identifyWindow != nullptr) { identifyWindow->saveState(); identifyWindow->setView (nullptr); identifyWindow.reset(); }
        commands.commandStatusChanged();
        return;
    }

    auto* e = studio.getEdit();
    if (e == nullptr) return;
    if (identifyPanel != nullptr && ! identifyPanel->isFor (studio.getSessionFile())) { showIdentify (false); identifyPanel.reset(); }

    if (identifyPanel == nullptr)
    {
        identifyPanel = std::make_unique<IdentifyPanel> (ctx, AafSort::profileOf (*e));
        identifyPanel->setLookAndFeel (&lnf);
    }

    if (identifyWindow == nullptr)
    {
        identifyWindow = std::make_unique<FloatingWindow> (T ("Qué es cada audio  —  ") + TXSTUDIO_PRODUCT_NAME, "identifyWindow", studio.getEngine().getPropertyStorage().getPropertiesFile(), commands, juce::Rectangle<int> (900, 560));
        identifyWindow->setView (identifyPanel.get());
        identifyWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showIdentify (false); }); };
    }

    identifyWindow->setVisible (true);
    identifyWindow->toFront (true);
    if (start && ! identifyPanel->isRunning()) identifyPanel->start();
    commands.commandStatusChanged();
}

void MainComponent::showTexts (bool show)
{
    if (! show)
    {
        if (textWindow != nullptr)
        {
            textWindow->saveState();
            textWindow->setView (nullptr);
            textWindow.reset();
        }
    }
    else
    {
        if (textPanel == nullptr)
        {
            textPanel = std::make_unique<TextPanel> (ctx);
            textPanel->setLookAndFeel (&lnf);
            textPanel->onAdd = [this]
            {
                if (auto e = studio.getEdit())
                    if (const auto i = editView.getTextLane().addAt (e->getTransport().getPosition().inSeconds()); i.isValid())
                    {
                        textPanel->refresh();
                        textPanel->selectItem (i.id());
                    }
            };
            textPanel->onSelect = [this] (const juce::String& id)
            {
                if (auto e = studio.getEdit()) if (const auto i = Texts::find (*e, id); i.isValid()) editView.getTextLane().select (i, false);
            };
            textPanel->onStyleChange = [this]
            {
                juce::PopupMenu m;
                TextLane::addStyleItems (m, studio.getEngine().getPropertyStorage().getPropertiesFile(), [this] { textStyleChanged(); });
                m.showMenuAsync ({});
            };
        }

        if (textWindow == nullptr)
        {
            textWindow = std::make_unique<FloatingWindow> (T ("Textos  —  ") + TXSTUDIO_PRODUCT_NAME, "textWindow", studio.getEngine().getPropertyStorage().getPropertiesFile(), commands, juce::Rectangle<int> (780, 600));
            textWindow->setView (textPanel.get());
            textWindow->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->showTexts (false); }); };
        }

        textPanel->refresh();
        textWindow->setVisible (true);
        textWindow->toFront (true);
    }

    commands.commandStatusChanged();
    rememberWindows();
}

te::AudioTrack* MainComponent::instrumentToPlay()
{
    auto e = studio.getEdit();

    if (e == nullptr)
        return nullptr;

    if (auto t = editView.getSelectedTrack(); t != nullptr && TrackHelpers::isInstrumentTrack (*t))
        return t;

    te::AudioTrack* first = nullptr;        // sin ninguna elegida: la que este armada, o la primera

    for (auto t : te::getAudioTracks (*e))
        if (TrackHelpers::isInstrumentTrack (*t))
        {
            if (TrackHelpers::isArmed (*t)) return t;
            if (first == nullptr) first = t;
        }

    return first;
}

void MainComponent::updateChannelWindow()
{
    if (channelWindow != nullptr)
        if (auto t = channelEditor.getTrack())
            channelWindow->setName (T ("Canal: ") + t->getName() + "  —  " + TXSTUDIO_PRODUCT_NAME);
}

void MainComponent::updateTitle()
{
    const bool hasEdit = studio.getEdit() != nullptr;

    if (onTitleChange)
        onTitleChange (hasEdit ? studio.getSessionName() + "  —  " + TXSTUDIO_PRODUCT_NAME : juce::String (TXSTUDIO_PRODUCT_NAME));

    updateMixerWindow();
}

void MainComponent::updateMixerWindow()
{
    if (mixerWindow == nullptr)
        return;

    const bool hasEdit = studio.getEdit() != nullptr;
    mixerWindow->setName (hasEdit ? T ("Mezcla — ") + studio.getSessionName() + "  —  " + TXSTUDIO_PRODUCT_NAME
                                  : T ("Mezcla — ") + TXSTUDIO_PRODUCT_NAME);

    if (mixerWindow->isVisible() != hasEdit)
        mixerWindow->setVisible (hasEdit);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (txui::bgBottom);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    helpBar.setBounds (r.removeFromBottom (HelpBar::preferredHeight()));
    const bool hasEdit = studio.getEdit() != nullptr;
    const auto bar = hasEdit ? r.removeFromTop (60) : r.withHeight (60);
    if (guideShown)
        guide.setBounds (r.removeFromRight (GuidePanel::width));
    startScreen.setBounds (r);
    transport.setBounds (bar);
    editView.setBounds (r);

    if (! mixerDetached)
        mixerView.setBounds (r);
}

void MainComponent::addTrack (bool stereo)
{
    if (auto e = studio.getEdit())
    {
        e->getUndoManager().beginNewTransaction ("Nueva pista");
        placeTrack (TrackHelpers::addAudioTrack (*e, stereo, {}));
    }
}

void MainComponent::placeTrack (te::AudioTrack* t)
{
    if (t == nullptr) return;
    NewTracks::placeBelow ({ t }, editView.getSelectedTrack());
    editView.rebuildIfNeeded();
    editView.selectTrack (t);
    editView.scrollToTrack (*t);
}

//==============================================================================
void MainComponent::chooseReference (int slot)
{
    auto chooser = std::make_shared<juce::FileChooser> (T ("Elige el audio de referencia"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.m4a");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [sp = juce::Component::SafePointer<MainComponent> (this), e = studio.getEdit(), slot, chooser] (const juce::FileChooser& fc)
                          {
                              if (sp != nullptr && e != nullptr && sp->studio.getEdit() == e && fc.getResult().existsAsFile())
                                  if (const auto problem = sp->addReference (slot, fc.getResult()); problem.isNotEmpty())
                                      txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Pista de referencia"), problem);
                          });
}

juce::String MainComponent::addReference (int slot, const juce::File& file)
{
    auto e = studio.getEdit();
    if (e == nullptr) return T ("Abre antes una sesión.");
    if (slot < 0) slot = Reference::firstFree (*e);
    if (slot < 0) return T ("Ya están las tres: A, B y C. Quita una antes.");

    MediaPiece piece;
    piece.file = file;
    piece.out = 1.0e6;          // entero
    e->getUndoManager().beginNewTransaction ("Pista de referencia");
    auto t = Reference::find (*e, slot);
    const bool fresh = t == nullptr;
    if (fresh) t = Reference::add (*e, slot);
    if (t == nullptr) return T ("No se puede crear la pista.");

    const auto problem = editView.placeMedia (piece, t, 0.0);
    if (problem.isNotEmpty() && fresh) e->deleteTrack (t);
    return problem;
}

void MainComponent::getAllCommands (juce::Array<juce::CommandID>& c)
{
    c.addArray ({ Cmd::newSession, Cmd::openSession, Cmd::saveSession, Cmd::closeSession, Cmd::exportMix,
                  Cmd::importAudio, Cmd::settings, Cmd::undo, Cmd::redo,
                  Cmd::playStop, Cmd::record, Cmd::returnToStart, Cmd::toggleLoop, Cmd::toggleClick,
                  Cmd::addMonoTrack, Cmd::addStereoTrack, Cmd::addInstrumentTrack, Cmd::deleteTrack,
                  Cmd::split, Cmd::deleteSelection, Cmd::normalize, Cmd::fadeIn, Cmd::fadeOut,
                  Cmd::toggleMixer, Cmd::mixerWindow, Cmd::zoomIn, Cmd::zoomOut, Cmd::zoomToFit,
                  Cmd::helpShortcuts, Cmd::about,
                  Cmd::gotoTimecode, Cmd::spotClip, Cmd::sessionTimecode,
                  Cmd::displayTimecode, Cmd::displayBars, Cmd::displayMinSec,
                  Cmd::addMarker, Cmd::addCycleMarker, Cmd::prevMarker, Cmd::nextMarker, Cmd::showMarkers, Cmd::loopToSelection,
                  Cmd::addFxTrack, Cmd::addGroupTrack,
                  Cmd::scrollPage, Cmd::scrollContinuous, Cmd::scrollNone, Cmd::cycleScroll,
                  Cmd::addFolderTrack, Cmd::toggleGrid, Cmd::nudgeLeft, Cmd::nudgeRight, Cmd::cursorLeft, Cmd::cursorRight,
                  Cmd::clipToCursor, Cmd::clipToStart, Cmd::clipToEnd, Cmd::togglePunch, Cmd::toggleGainLine, Cmd::clearSolos,
                  Cmd::toggleAutoLanes, Cmd::suspendAutomation, Cmd::automationFollowsClips,
                  Cmd::invertPolarity, Cmd::selectByTimecode,
                  Cmd::nextEdge, Cmd::prevEdge, Cmd::clipEndToCursor, Cmd::addTracks, Cmd::recoverLast,
                  Cmd::tracksTaller, Cmd::tracksShorter, Cmd::waveTaller, Cmd::waveShorter, Cmd::waveReset, Cmd::levelVoice, Cmd::declick, Cmd::demouth, Cmd::unrepair,
                  Cmd::monitorDim, Cmd::monitorMono, Cmd::monitorMute,
                  Cmd::videoWindow, Cmd::videoTimecode, Cmd::importVideo, Cmd::importAaf, Cmd::talkback, Cmd::videoToConnect, Cmd::videoTrack,
                  Cmd::copy, Cmd::cut, Cmd::paste, Cmd::trimStart, Cmd::trimEnd, Cmd::clipStart, Cmd::clipEnd,
                  Cmd::trackList, Cmd::hideTracks, Cmd::showAllTracks, Cmd::importToNewTracks, Cmd::closePluginWindows, Cmd::guide, Cmd::channelEditor,
                  Cmd::duplicate, Cmd::duplicateTimes, Cmd::saveSessionAs, Cmd::newFromFolder, Cmd::saveTemplate, Cmd::removePlugins, Cmd::midiKeyboard, Cmd::inputMonitor, Cmd::connect, Cmd::offlineProcess, Cmd::pluginBrowser, Cmd::mediaBrowser, Cmd::textTrack, Cmd::textWindow, Cmd::addReferenceTrack,
                  Cmd::togglePreRoll, Cmd::togglePostRoll, Cmd::identifyAudio, Cmd::mountVersions, Cmd::fetchTotales, Cmd::fitMusic, Cmd::splitVoice, Cmd::deliverAll, Cmd::waveRectified, Cmd::trackUp, Cmd::trackDown, Cmd::selectAll,
                  Cmd::duplicateTrack, Cmd::duplicateTrackEmpty, Cmd::convertTrack,
                  Cmd::detectSilence, Cmd::copyPiece, Cmd::pastePiece, Cmd::duplicatePiece,
                  Cmd::muteClips, Cmd::linkTracks, Cmd::toggleGroups, Cmd::toggleComments, Cmd::soloFollowsClip, Cmd::syncTakes });
}

void MainComponent::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    const bool hasEdit = studio.getEdit() != nullptr;
    auto set = [&info, hasEdit] (const juce::String& name, const char* category, bool needsEdit = true)
    {
        info.setInfo (name, name, T (category), 0);
        info.setActive (! needsEdit || hasEdit);
    };

    switch (id)
    {
        case Cmd::newSession:      set (T ("Nueva sesión…"), "Archivo", false); break;
        case Cmd::openSession:     set (T ("Abrir sesión…"), "Archivo", false); break;
        case Cmd::saveSession:     set (T ("Guardar sesión"), "Archivo"); break;
        case Cmd::saveSessionAs:   set (T ("Guardar sesión como…"), "Archivo"); break;
        case Cmd::saveTemplate:    set (T ("Guardar como plantilla…"), "Archivo"); break;
        case Cmd::newFromFolder:   set (T ("Proyecto desde carpeta o zip…"), "Archivo", false); break;
        case Cmd::duplicate:       set (T ("Duplicar"), "Edición"); break;
        case Cmd::duplicateTimes:  set (T ("Duplicar varias veces…"), "Edición"); break;
        case Cmd::textTrack:       set (T ("Pista de textos"), "Ventana");
            if (auto e = studio.getEdit()) info.setTicked (Texts::isTrackShown (*e));
            break;
        case Cmd::addReferenceTrack: set (T ("Nueva pista de referencia…"), "Pista"); info.setActive (hasEdit && Reference::firstFree (*studio.getEdit()) >= 0); break;
        case Cmd::textWindow:      set (T ("Textos, guion y transcripción"), "Ventana"); info.setTicked (textWindow != nullptr); break;
        case Cmd::mediaBrowser:    set (T ("Navegador de medios"), "Ventana"); info.setTicked (mediaWindow != nullptr); break;
        case Cmd::pluginBrowser:   set (T ("Navegador de plugins"), "Ventana"); info.setTicked (browserWindow != nullptr); break;
        case Cmd::midiKeyboard:    set (T ("Teclado MIDI en pantalla"), "Ventana"); info.setTicked (keyboardWindow != nullptr); break;
        case Cmd::inputMonitor:
            set (T ("Escuchar siempre la entrada de las pistas elegidas"), "Pista");
            info.setTicked (editView.isMonitoringInput());
            break;
        case Cmd::removePlugins:   set (T ("Quitar todos los plugins de las pistas elegidas"), "Pista"); break;
        case Cmd::closeSession:    set (T ("Cerrar sesión"), "Archivo"); break;
        case Cmd::importAudio:     set (T ("Importar audio en la pista elegida…"), "Archivo"); break;
        case Cmd::closePluginWindows: set (T ("Cerrar las ventanas de plugins"), "Ventana"); break;
        case Cmd::importToNewTracks: set (T ("Importar audio en pistas nuevas…"), "Archivo"); break;
        case Cmd::trackList:       set (T ("Lista de pistas (ver y ocultar)…"), "Pista"); break;
        case Cmd::detectSilence:   set (T ("Detectar silencio…"), "Edición"); break;
        case Cmd::syncTakes:       set (T ("Sincronizar tomas…"), "Edición"); break;
        case Cmd::copyPiece:       set (T ("Copiar la pieza del cursor (marcador de ciclo)"), "Edición"); break;
        case Cmd::pastePiece:      set (T ("Pegar la pieza en el cursor"), "Edición"); break;
        case Cmd::duplicatePiece:  set (T ("Duplicar la pieza del cursor más adelante"), "Edición"); break;
        case Cmd::muteClips:       set (T ("Mute de los clips elegidos"), "Edición"); break;
        case Cmd::linkTracks:      set (T ("Enlazar las pistas elegidas (grupo)…"), "Pista"); break;
        case Cmd::toggleGroups:    set (T ("Activar o desactivar los grupos enlazados"), "Pista");
            info.setTicked (hasEdit && TrackGroups::anyOn (*studio.getEdit()));
            break;
        case Cmd::toggleComments:  set (T ("Comentarios en Mezcla"), "Ventana"); info.setTicked (MixerView::areCommentsShown (ctx)); break;
        case Cmd::soloFollowsClip: set (T ("El solo sigue al clip"), "Edición"); info.setTicked (editView.isSoloFollowing()); break;
        case Cmd::duplicateTrack:  set (T ("Duplicar las pistas elegidas"), "Pista"); break;
        case Cmd::duplicateTrackEmpty: set (T ("Duplicar las pistas elegidas, sin clips"), "Pista"); break;
        case Cmd::convertTrack:    set (T ("Convertir de mono a estéreo, o al revés"), "Pista"); break;
        case Cmd::hideTracks:      set (T ("Ocultar las pistas elegidas"), "Pista"); break;
        case Cmd::showAllTracks:   set (T ("Mostrar todas las pistas"), "Pista");
            info.setActive (hasEdit && (Folders::numHidden (*studio.getEdit()) > 0 || Folders::numHidden (*studio.getEdit(), Folders::View::mix) > 0));
            break;
        case Cmd::importVideo:     set (T ("Importar vídeo…"), "Archivo"); break;
        case Cmd::importAaf:       set (T ("Importar AAF…"), "Archivo"); break;
        case Cmd::exportMix:       set (T ("Exportar…"), "Archivo"); break;
        case Cmd::settings:        set (T ("Ajustes (audio, plugins, atajos)…"), "Archivo", false); break;
        case Cmd::undo:
            set (T ("Deshacer"), "Edición");
            if (auto e = studio.getEdit()) info.setActive (e->getUndoManager().canUndo());
            break;
        case Cmd::redo:
            set (T ("Rehacer"), "Edición");
            if (auto e = studio.getEdit()) info.setActive (e->getUndoManager().canRedo());
            break;
        case Cmd::split:           set (T ("Dividir en el cursor"), "Edición"); break;
        case Cmd::copy:            set (T ("Copiar"), "Edición"); break;
        case Cmd::cut:             set (T ("Cortar"), "Edición"); break;
        case Cmd::paste:           set (T ("Pegar en el cursor"), "Edición"); info.setActive (hasEdit && ! Clipboard::isEmpty()); break;
        case Cmd::trimStart:       set (T ("Cortar desde el inicio del clip hasta el cursor"), "Edición"); break;
        case Cmd::trimEnd:         set (T ("Cortar desde el cursor hasta el final del clip"), "Edición"); break;
        case Cmd::clipStart:       set (T ("Cursor al inicio del clip"), "Edición"); break;
        case Cmd::clipEnd:         set (T ("Cursor al final del clip"), "Edición"); break;
        case Cmd::deleteSelection: set (T ("Eliminar clip o tramo"), "Edición"); break;
        case Cmd::invertPolarity:  set (T ("Invertir la polaridad"), "Edición"); break;
        case Cmd::nextEdge:        set (T ("Ir al siguiente inicio o final de clip"), "Edición"); break;
        case Cmd::prevEdge:        set (T ("Ir al anterior inicio o final de clip"), "Edición"); break;
        case Cmd::clipEndToCursor: set (T ("Mover clips al cursor (su final)"), "Edición"); break;
        case Cmd::addTracks:       set (T ("Nuevas pistas…"), "Pista"); break;
        case Cmd::recoverLast:     set (T ("Recuperar lo último que ha entrado (grabación retrospectiva)"), "Transporte"); break;
        case Cmd::tracksTaller:    set (T ("Pistas más altas"), "Ventana"); break;
        case Cmd::tracksShorter:   set (T ("Pistas más bajas"), "Ventana"); break;
        case Cmd::offlineProcess:  set (T ("Procesado offline directo…"), "Edición"); break;
        case Cmd::levelVoice:      set (T ("Nivelar voz…"), "Edición"); break;
        case Cmd::declick:         set (T ("De-click…"), "Edición"); break;
        case Cmd::demouth:         set (T ("De-mouth click…"), "Edición"); break;
        case Cmd::unrepair:        set (T ("Volver al audio sin reparar"), "Edición"); break;
        case Cmd::waveTaller:      set (T ("Onda más alta (solo la vista)"), "Ventana"); break;
        case Cmd::waveShorter:     set (T ("Onda más baja (solo la vista)"), "Ventana"); break;
        case Cmd::waveReset:       set (T ("Onda a su tamaño real"), "Ventana"); break;
        case Cmd::selectByTimecode: set (T ("Escribir la selección (TC de inicio y final)"), "Edición"); break;
        case Cmd::normalize:       set (T ("Normalizar clip…"), "Edición"); break;
        case Cmd::fadeIn:          set (T ("Fundido de entrada hasta el cursor"), "Edición"); break;
        case Cmd::fadeOut:         set (T ("Fundido de salida desde el cursor"), "Edición"); break;
        case Cmd::playStop:        set (T ("Reproducir / Parar"), "Transporte"); break;
        case Cmd::record:          set (T ("Grabar"), "Transporte"); break;
        case Cmd::returnToStart:   set (T ("Volver al inicio"), "Transporte"); break;
        case Cmd::toggleLoop:      set (T ("Ciclo"), "Transporte");
            if (auto e = studio.getEdit()) info.setTicked (e->getTransport().looping);
            break;
        case Cmd::toggleClick:     set (T ("Metrónomo"), "Transporte");
            if (auto e = studio.getEdit()) info.setTicked (e->clickTrackEnabled);
            break;
        case Cmd::addMonoTrack:    set (T ("Nueva pista mono"), "Pista"); break;
        case Cmd::addStereoTrack:  set (T ("Nueva pista estéreo"), "Pista"); break;
        case Cmd::addInstrumentTrack: set (T ("Nueva pista de instrumento"), "Pista"); break;
        case Cmd::deleteTrack:     set (T ("Eliminar las pistas seleccionadas"), "Pista"); break;
        case Cmd::toggleMixer:     set (T ("Alternar edición / mezcla"), "Ventana"); info.setTicked (mixerShown); break;
        case Cmd::mixerWindow:     set (T ("Mezcla en ventana aparte"), "Ventana"); info.setTicked (mixerDetached); break;
        case Cmd::channelEditor:   set (T ("Editor de canal"), "Ventana"); info.setTicked (channelWindow != nullptr); break;
        case Cmd::videoWindow:     set (T ("Ventana de vídeo"), "Ventana"); info.setTicked (videoWindow != nullptr); break;
        case Cmd::videoTimecode:   set (T ("Timecode sobre el vídeo"), "Ventana");
            info.setTicked (VideoTc::load (studio.getEngine().getPropertyStorage().getPropertiesFile()).on);
            break;
        case Cmd::videoTrack:      set (T ("Pista de vídeo"), "Ventana");
            if (auto e = studio.getEdit()) info.setTicked (Video::isTrackShown (*e));
            break;
        case Cmd::zoomIn:          set (T ("Acercar"), "Ventana"); break;
        case Cmd::zoomOut:         set (T ("Alejar"), "Ventana"); break;
        case Cmd::zoomToFit:       set (T ("Ver toda la sesión"), "Ventana"); break;
        case Cmd::guide:           set (T ("Asistente guiado"), "Ayuda", false); info.setTicked (guideShown); break;
        case Cmd::helpShortcuts:   set (T ("Atajos de teclado…"), "Ayuda", false); break;
        case Cmd::about:           set (T ("Acerca de…"), "Ayuda", false); break;
        case Cmd::gotoTimecode:    set (T ("Ir a un TC…"), "Transporte"); break;
        case Cmd::addMarker:       set (T ("Nuevo marcador en el cursor"), "Transporte"); break;
        case Cmd::addCycleMarker:  set (T ("Nuevo marcador de ciclo de la selección"), "Transporte"); break;
        case Cmd::prevMarker:      set (T ("Ir al marcador anterior"), "Transporte"); break;
        case Cmd::nextMarker:      set (T ("Ir al marcador siguiente"), "Transporte"); break;
        case Cmd::showMarkers:     set (T ("Marcadores…"), "Ventana"); break;
        case Cmd::loopToSelection: set (T ("Ciclo a la selección de clips"), "Transporte"); break;
        case Cmd::addFxTrack:      set (T ("Nueva pista de efectos (FX)"), "Pista"); break;
        case Cmd::addGroupTrack:   set (T ("Nueva pista de grupo (bus para stems)"), "Pista"); break;
        case Cmd::spotClip:        set (T ("Colocar clip en TC…"), "Edición"); break;
        case Cmd::sessionTimecode: set (T ("Timecode de la sesión (fps e inicio)…"), "Archivo"); break;
        case Cmd::displayTimecode: set (T ("Contador y regla en timecode"), "Ventana");
            if (auto e = studio.getEdit()) info.setTicked (SessionTc::display (*e) == SessionTc::Display::timecode);
            break;
        case Cmd::displayBars:     set (T ("Contador y regla en compases"), "Ventana");
            if (auto e = studio.getEdit()) info.setTicked (SessionTc::display (*e) == SessionTc::Display::bars);
            break;
        case Cmd::displayMinSec:   set (T ("Contador y regla en minutos y segundos"), "Ventana");
            if (auto e = studio.getEdit()) info.setTicked (SessionTc::display (*e) == SessionTc::Display::minSec);
            break;
        case Cmd::scrollPage:       set (T ("Desplazamiento: pasar página"), "Ventana", false);
            info.setTicked (editView.getScrollMode() == EditView::ScrollMode::page); break;
        case Cmd::scrollContinuous: set (T ("Desplazamiento: cursor estacionario (centrado)"), "Ventana", false);
            info.setTicked (editView.getScrollMode() == EditView::ScrollMode::continuous); break;
        case Cmd::scrollNone:       set (T ("Desplazamiento: ninguno"), "Ventana", false);
            info.setTicked (editView.getScrollMode() == EditView::ScrollMode::none); break;
        case Cmd::cycleScroll:      set (T ("Cambiar el modo de desplazamiento"), "Ventana", false); break;
        case Cmd::addFolderTrack:   set (T ("Nueva carpeta de pistas (con su bus)"), "Pista"); break;
        case Cmd::clearSolos:       set (T ("Quitar todos los solos"), "Pista"); break;
        case Cmd::toggleAutoLanes:  set (T ("Ver la automatización de la pista"), "Automatización");
            if (auto t = editView.getSelectedTrack()) info.setTicked (! Automation::lanes (*t).isEmpty());
            break;
        case Cmd::suspendAutomation: set (T ("Suspender toda la automatización"), "Automatización");
            if (auto e = studio.getEdit()) info.setTicked (Automation::isSuspended (*e));
            break;
        case Cmd::automationFollowsClips: set (T ("La automatización sigue a los clips al moverlos"), "Automatización");
            if (auto e = studio.getEdit()) info.setTicked (Automation::followsClips (*e));
            break;
        case Cmd::toggleGrid:       set (T ("Rejilla"), "Edición");
            if (auto e = studio.getEdit()) info.setTicked (Grid::isOn (*e));
            break;
        case Cmd::nudgeLeft:        set (T ("Desplazar clips a la izquierda"), "Edición"); break;
        case Cmd::nudgeRight:       set (T ("Desplazar clips a la derecha"), "Edición"); break;
        case Cmd::cursorLeft:       set (T ("Desplazar el cursor a la izquierda"), "Transporte"); break;
        case Cmd::cursorRight:      set (T ("Desplazar el cursor a la derecha"), "Transporte"); break;
        case Cmd::clipToCursor:     set (T ("Mover clips al cursor (su inicio)"), "Edición"); break;
        case Cmd::clipToStart:      set (T ("Mover clips al inicio de la sesión"), "Edición"); break;
        case Cmd::clipToEnd:        set (T ("Mover clips al final (tras el último clip)"), "Edición"); break;
        case Cmd::toggleGainLine:   set (T ("Línea de ganancia de clip"), "Edición"); info.setTicked (editView.isGainLineOn()); break;
        case Cmd::monitorDim:       set (T ("Escucha: atenuar 20 dB (Dim)"), "Escucha", false); info.setTicked (Monitor::get().dim); break;
        case Cmd::monitorMono:      set (T ("Escucha: mono"), "Escucha", false); info.setTicked (Monitor::get().mono); break;
        case Cmd::monitorMute:      set (T ("Escucha: silencio"), "Escucha", false); info.setTicked (Monitor::get().mute); break;
        case Cmd::connect:          set (T ("Conexión con Locución y Dirección (Connect)…"), "Escucha", false);
            if (auto c = ConnectStation::current()) info.setTicked (c->isOpen());
            break;
        case Cmd::talkback:         set (T ("Hablar con la locución (talkback de Connect)"), "Escucha", false);
            info.flags |= juce::ApplicationCommandInfo::wantsKeyUpDownCallbacks;
            if (auto t = Talkback::current()) info.setTicked (t->isOn());
            break;
        case Cmd::videoToConnect:   set (T ("Enviar el vídeo por TxSound Connect"), "Ventana"); info.setTicked (sendsVideo()); break;
        case Cmd::togglePunch:      set (T ("Pinchazo in/out"), "Transporte");
            if (auto e = studio.getEdit()) info.setTicked (Recorder::isPunchOn (*e));
            break;
        case Cmd::identifyAudio:    set (T ("Qué es cada audio, según el guion"), "Ventana"); info.setTicked (identifyWindow != nullptr); break;
        case Cmd::mountVersions:    set (T ("Montar las demás versiones copiando la primera"), "Edición"); break;
        case Cmd::fetchTotales:     set (T ("Traer Totales de otro trabajo…"), "Edición"); break;
        case Cmd::fitMusic:         set (T ("Ajustar música a una duración…"), "Edición"); break;
        case Cmd::deliverAll:       set (T ("Entrega completa…"), "Archivo"); break;
        case Cmd::trackUp:          set (T ("Pista de arriba"), "Pista"); break;
        case Cmd::trackDown:        set (T ("Pista de abajo"), "Pista"); break;
        case Cmd::selectAll:        set (T ("Seleccionar todo"), T ("Edición")); break;
        case Cmd::waveRectified:    set (T ("Onda rectificada (solo la vista)"), "Ventana"); if (auto* ed2 = studio.getEdit()) info.setTicked (EditView::isWaveRectified (*ed2)); break;
        case Cmd::splitVoice:       set (T ("Repartir locución grabada…"), "Edición"); break;
        case Cmd::togglePreRoll:    set (T ("Pre-roll: oír antes de grabar o del tramo elegido"), "Transporte");
            if (auto e = studio.getEdit()) info.setTicked (Recorder::isPreRollOn (*e));
            break;
        case Cmd::togglePostRoll:   set (T ("Post-roll: oír después del pinchazo o del tramo elegido"), "Transporte");
            if (auto e = studio.getEdit()) info.setTicked (Recorder::isPostRollOn (*e));
            break;
        default: break;
    }
}

bool MainComponent::perform (const InvocationInfo& info)
{
    auto e = studio.getEdit();

    switch (info.commandID)
    {
        case Cmd::newSession:
        case Cmd::openSession:
            leaveSession ([this] { studio.closeSession(); });
            return true;

        case Cmd::newFromFolder:
            leaveSession ([this]
            {
                // La sesion se cierra al crear la otra. Lo que se ha decidido aqui se hace ya: en medio hay un dialogo
                if (studio.isDiscarding())      studio.closeSession();
                else if (studio.hasUnsaved())   studio.saveSession();
                newFromFolder();
            });
            return true;

        case Cmd::monitorDim:
        case Cmd::monitorMono:
        case Cmd::monitorMute:
        {
            auto s = Monitor::get();
            auto& b = info.commandID == Cmd::monitorDim ? s.dim : info.commandID == Cmd::monitorMono ? s.mono : s.mute;
            b = ! b;
            Monitor::set (studio.getEngine(), s);
            commands.commandStatusChanged();
            return true;
        }

        case Cmd::connect:          ConnectPanel::show (ctx); return true;
        case Cmd::talkback:
        {
            // Con la tecla: al pulsarla y al soltarla. Desde el menu no hay soltar: lo enciende y lo apaga. Tambien sin sesion
            using Method = juce::ApplicationCommandTarget::InvocationInfo::InvocationMethod;
            auto t = Talkback::current();

            if (t == nullptr)
                return true;

            if (info.invocationMethod == Method::fromKeyPress)
            {
                if (! info.isKeyDown)
                    t->release (Talkback::key);
                else if (info.millisecsSinceKeyPressed == 0)        // la repeticion de la tecla no cuenta
                    TalkbackPanel::press (ctx, Talkback::key);
            }
            else if (t->isOn())
                t->stop();
            else
                TalkbackPanel::press (ctx, Talkback::mouse);

            commands.commandStatusChanged();
            return true;
        }

        case Cmd::saveSession:      studio.saveSession(); return true;
        case Cmd::closeSession:     leaveSession ([this] { studio.closeSession(); }); return true;
        case Cmd::importAudio:      editView.importAudio(); return true;
        case Cmd::closePluginWindows: PluginWindow::closeAll(); return true;
        case Cmd::importToNewTracks: editView.importAudio (true); return true;
        case Cmd::importVideo:      importVideo(); return true;
        case Cmd::importAaf:        importAaf(); return true;
        case Cmd::exportMix:
        {
            const auto b = editView.selectionBounds();
            Dialogs::showExport (ctx, b.start, b.end, editView.hasTimeSelection());
            return true;
        }
        case Cmd::settings:         Dialogs::showSettings (ctx, Dialogs::SettingsTab::audio, [this] { applyShortcutProfile(); }); return true;
        case Cmd::guide:            showGuide (! guideShown); return true;
        case Cmd::helpShortcuts:    Dialogs::showShortcuts (ctx, Dialogs::getShortcutProfile (studio.getEngine())); return true;
        case Cmd::about:            Dialogs::showAbout (ctx); return true;
        case Cmd::scrollPage:       editView.setScrollMode (EditView::ScrollMode::page); return true;
        case Cmd::scrollContinuous: editView.setScrollMode (EditView::ScrollMode::continuous); return true;
        case Cmd::scrollNone:       editView.setScrollMode (EditView::ScrollMode::none); return true;
        case Cmd::cycleScroll:      editView.cycleScrollMode(); commands.commandStatusChanged(); return true;
        default: break;
    }

    if (e == nullptr)
        return false;

    auto& tc = e->getTransport();

    switch (info.commandID)
    {
        case Cmd::undo:             tc.stop (false, false); e->getUndoManager().undo(); break;
        case Cmd::redo:             tc.stop (false, false); e->getUndoManager().redo(); break;

        case Cmd::playStop:
            if (auto* r = studio.getRecorder()) r->togglePlay();
            else if (tc.isPlaying()) tc.stop (false, false);
            else                     tc.play (false);
            break;

        case Cmd::record:
            // Entra (tambien al vuelo) o sale sin parar la reproduccion; al salir se guarda la sesion
            if (auto r = studio.getRecorder())
                if (auto msg = r->press(); msg.isNotEmpty())
                    txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Grabar"), msg);
            break;

        case Cmd::togglePunch:
            if (auto msg = Recorder::setPunch (*e, ! Recorder::isPunchOn (*e)); msg.isNotEmpty())
                txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Pinchazo in/out"), msg);
            break;

        case Cmd::identifyAudio:    showIdentify (identifyWindow == nullptr); break;
        case Cmd::fetchTotales:     FetchUi::choose (ctx); break;
        case Cmd::mountVersions:    VersionsUi::mount (ctx); break;
        case Cmd::togglePreRoll:    Recorder::setPreRollOn (*e, ! Recorder::isPreRollOn (*e)); break;
        case Cmd::togglePostRoll:   Recorder::setPostRollOn (*e, ! Recorder::isPostRollOn (*e)); break;

        case Cmd::returnToStart:    tc.setPosition (te::TimePosition()); break;

        case Cmd::toggleLoop:
            if (auto msg = Recorder::setLoop (*e, ! tc.looping); msg.isNotEmpty())
                txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ciclo"), msg);
            break;

        case Cmd::toggleClick:      e->clickTrackEnabled = ! e->clickTrackEnabled; break;
        case Cmd::addMonoTrack:     addTrack (false); break;
        case Cmd::addStereoTrack:   addTrack (true); break;
        case Cmd::addInstrumentTrack:
            if (auto e = studio.getEdit())
            {
                e->getUndoManager().beginNewTransaction ("Nueva pista de instrumento");

                placeTrack (TrackHelpers::addInstrumentTrack (*e));
            }
            break;
        case Cmd::addFxTrack:
        case Cmd::addGroupTrack:
            if (auto ed = studio.getEdit())
            {
                const bool fx = info.commandID == Cmd::addFxTrack;
                ed->getUndoManager().beginNewTransaction (fx ? "Nueva pista FX" : "Nueva pista de grupo");

                placeTrack (fx ? Routing::addFxTrack (*ed) : Routing::addGroupTrack (*ed));
            }
            break;
        case Cmd::addFolderTrack:
            e->getUndoManager().beginNewTransaction ("Nueva carpeta");
            placeTrack (Folders::add (*e));
            break;
        case Cmd::trackUp:          editView.stepTrack (-1); break;
        case Cmd::trackDown:        editView.stepTrack (1); break;
        case Cmd::selectAll:        editView.selectAllClips(); break;
        case Cmd::clearSolos:       Solo::clearAll (*e); break;
        case Cmd::toggleAutoLanes:  if (auto t = editView.getSelectedTrack()) Automation::toggleLanes (*t); break;
        case Cmd::suspendAutomation: Automation::setSuspended (*e, ! Automation::isSuspended (*e)); break;
        case Cmd::automationFollowsClips: Automation::setFollowsClips (*e, ! Automation::followsClips (*e)); break;
        case Cmd::toggleGrid:       Grid::setOn (*e, ! Grid::isOn (*e)); break;
        case Cmd::nudgeLeft:        editView.nudgeClips (-1); break;
        case Cmd::nudgeRight:       editView.nudgeClips (1); break;
        case Cmd::cursorLeft:       ClipOps::nudgeCursor (*e, Grid::nudgeUnit (*e), -1); break;
        case Cmd::cursorRight:      ClipOps::nudgeCursor (*e, Grid::nudgeUnit (*e), 1); break;
        case Cmd::clipToCursor:     editView.moveClipsTo (EditView::Place::cursor); break;
        case Cmd::clipEndToCursor:  editView.moveClipsTo (EditView::Place::endAtCursor); break;
        case Cmd::nextEdge:         editView.jumpToEdge (true); break;
        case Cmd::prevEdge:         editView.jumpToEdge (false); break;
        case Cmd::levelVoice:       editView.levelVoice(); break;
        case Cmd::offlineProcess:   editView.offlineProcess(); break;
        case Cmd::declick:          editView.repairClicks (ClipRepair::Kind::click); break;
        case Cmd::demouth:          editView.repairClicks (ClipRepair::Kind::mouth); break;
        case Cmd::unrepair:         editView.unrepair(); break;
        case Cmd::waveTaller:       editView.stepWaveZoom (1); break;
        case Cmd::waveShorter:      editView.stepWaveZoom (-1); break;
        case Cmd::waveReset:        editView.stepWaveZoom (0); break;
        case Cmd::tracksTaller:     editView.stepTrackHeights (true); break;
        case Cmd::tracksShorter:    editView.stepTrackHeights (false); break;
        case Cmd::addTracks:
            Dialogs::showNewTracks (ctx, [this] (te::AudioTrack* t) { editView.rebuildIfNeeded(); editView.selectTrack (t); editView.scrollToTrack (*t); });
            break;
        case Cmd::recoverLast:
            if (auto r = studio.getRecorder())
                if (auto msg = r->recoverLast(); msg.isNotEmpty())
                    txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Grabación retrospectiva"), msg);
            break;
        case Cmd::clipToStart:      editView.moveClipsTo (EditView::Place::start); break;
        case Cmd::clipToEnd:        editView.moveClipsTo (EditView::Place::end); break;
        case Cmd::toggleGainLine:   editView.toggleGainLine(); break;
        case Cmd::deleteTrack:      editView.deleteSelectedTrack(); break;
        case Cmd::trackList:        showMixer (false); editView.showTrackList(); break;
        case Cmd::detectSilence:        editView.detectSilence(); break;
        case Cmd::syncTakes:            editView.syncTakes(); break;
        case Cmd::fitMusic:             editView.fitMusic(); break;
        case Cmd::deliverAll:           Dialogs::showDelivery (ctx); break;
        case Cmd::waveRectified:        editView.toggleWaveRectified(); break;
        case Cmd::splitVoice:           editView.splitVoice(); break;
        case Cmd::copyPiece:            editView.copyPiece(); break;
        case Cmd::pastePiece:           editView.pastePiece(); break;
        case Cmd::duplicatePiece:       editView.duplicatePiece(); break;
        case Cmd::muteClips:            editView.muteSelection(); break;
        case Cmd::linkTracks:           GroupsUi::ask (ctx, editView.getSelectedTracks()); break;
        case Cmd::toggleGroups:         editView.toggleGroups(); break;
        case Cmd::toggleComments:       mixerView.showComments (! MixerView::areCommentsShown (ctx)); break;
        case Cmd::soloFollowsClip:      editView.setSoloFollowing (! editView.isSoloFollowing()); break;
        case Cmd::duplicateTrack:       TrackActions::duplicate (ctx, editView.getSelectedTracks(), true); break;
        case Cmd::duplicateTrackEmpty:  TrackActions::duplicate (ctx, editView.getSelectedTracks(), false); break;
        case Cmd::convertTrack:         if (auto* t = editView.getSelectedTrack()) TrackActions::convert (ctx, editView.getSelectedTracks(), ! TrackHelpers::isStereo (*t)); break;
        case Cmd::hideTracks:       editView.hideSelectedTracks(); break;
        case Cmd::showAllTracks:    editView.showAllTracks(); break;
        case Cmd::split:            editView.splitAtCursor(); break;
        case Cmd::deleteSelection:  editView.deleteSelection(); break;
        case Cmd::copy:             editView.copySelection(); break;
        case Cmd::cut:              editView.cutSelection(); break;
        case Cmd::paste:            editView.paste(); break;
        case Cmd::duplicate:        editView.duplicateSelection (1); break;
        case Cmd::duplicateTimes:   editView.askDuplicate(); break;
        case Cmd::removePlugins:    editView.removePlugins(); break;
        case Cmd::inputMonitor:     editView.toggleInputMonitor(); break;
        case Cmd::textTrack:        Texts::showTrack (*e, ! Texts::isTrackShown (*e)); break;
        case Cmd::addReferenceTrack: ctx.chooseReference (-1); break;
        case Cmd::textWindow:       showTexts (textWindow == nullptr); break;
        case Cmd::mediaBrowser:     showMedia (mediaWindow == nullptr); break;
        case Cmd::pluginBrowser:    showBrowser (browserWindow == nullptr); break;
        case Cmd::midiKeyboard:     showKeyboard (keyboardWindow == nullptr); break;
        case Cmd::saveTemplate:     TemplateUi::saveSession (ctx, {}); break;
        case Cmd::saveSessionAs:    SaveAs::ask (ctx, [this] { updateTitle(); }); break;
        case Cmd::trimStart:        editView.trimToCursor (true); break;
        case Cmd::trimEnd:          editView.trimToCursor (false); break;
        case Cmd::clipStart:        editView.goToClip (false); break;
        case Cmd::clipEnd:          editView.goToClip (true); break;
        case Cmd::invertPolarity:   editView.invertPolarity(); break;
        case Cmd::selectByTimecode: editView.editSelectionTc(); break;
        case Cmd::normalize:        editView.normaliseSelection(); break;
        case Cmd::fadeIn:           editView.fadeToCursor (true); break;
        case Cmd::fadeOut:          editView.fadeToCursor (false); break;
        case Cmd::toggleMixer:
            if (mixerDetached)
                showMixer (mixerWindow == nullptr || ! mixerWindow->isActiveWindow());
            else
                showMixer (! mixerShown);
            break;
        case Cmd::mixerWindow:      setMixerDetached (! mixerDetached); break;
        case Cmd::channelEditor:
        {
            auto chosen = editView.getSelectedTrack();
            if (chosen == nullptr) chosen = te::getAudioTracks (*studio.getEdit()).getFirst();
            showChannel (channelWindow != nullptr && (channelEditor.getTrack() == chosen || channelWindow->isActiveWindow()) ? nullptr : chosen);
            break;
        }
        case Cmd::videoWindow:      showVideo (videoWindow == nullptr); break;
        case Cmd::videoTimecode:
        {
            auto& props = studio.getEngine().getPropertyStorage().getPropertiesFile();
            auto style = VideoTc::load (props);
            style.on = ! style.on;
            VideoTc::save (props, style);

            if (videoWindow != nullptr)     videoWindow->getView().reloadTimecodeStyle();
            else if (style.on)              showVideo (true);       // para verlo hace falta la ventana
            break;
        }
        case Cmd::videoTrack:       Video::showTrack (*e, ! Video::isTrackShown (*e)); break;
        case Cmd::videoToConnect:
            studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (videoToConnectKey, ! sendsVideo());
            sendVideo();
            break;
        case Cmd::zoomIn:           editView.zoom (1.5); break;
        case Cmd::zoomOut:          editView.zoom (1.0 / 1.5); break;
        case Cmd::zoomToFit:        editView.zoomToFit(); break;
        case Cmd::gotoTimecode:     showMixer (false); transport.editCounter(); break;
        case Cmd::addMarker:        editView.addMarkerAtCursor(); break;
        case Cmd::addCycleMarker:   editView.addCycleMarker(); break;
        case Cmd::prevMarker:
            if (auto m = Markers::previous (*e, tc.getPosition().inSeconds())) tc.setPosition (m->getPosition().getStart());
            break;
        case Cmd::nextMarker:
            if (auto m = Markers::next (*e, tc.getPosition().inSeconds())) tc.setPosition (m->getPosition().getStart());
            break;
        case Cmd::showMarkers:      Dialogs::showMarkers (ctx); rememberWindows(); break;
        case Cmd::loopToSelection:  showMixer (false); editView.loopToSelection(); break;
        case Cmd::spotClip:         showMixer (false); editView.spotSelection(); break;
        case Cmd::sessionTimecode:  Dialogs::showSessionTimecode (ctx); break;
        case Cmd::displayTimecode:  SessionTc::setDisplay (*e, SessionTc::Display::timecode); break;
        case Cmd::displayBars:      SessionTc::setDisplay (*e, SessionTc::Display::bars); break;
        case Cmd::displayMinSec:    SessionTc::setDisplay (*e, SessionTc::Display::minSec); break;
        default:                    return false;
    }

    commands.commandStatusChanged();
    return true;
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "Archivo", T ("Edición"), "Pista", T ("Automatización"), "Transporte", "Ventana", "Ayuda" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    auto add = [&m, this] (juce::CommandID id) { m.addCommandItem (&commands, id); };

    switch (index)
    {
        case 0:
            add (Cmd::newSession); add (Cmd::newFromFolder); add (Cmd::openSession); add (Cmd::saveSession); add (Cmd::saveSessionAs); add (Cmd::saveTemplate); add (Cmd::closeSession);
            m.addSubMenu (T ("Copias automáticas"), copiesMenu());
            m.addSeparator();
            add (Cmd::importAudio); add (Cmd::importToNewTracks); add (Cmd::importVideo); add (Cmd::importAaf); add (Cmd::exportMix); add (Cmd::deliverAll);
            m.addSeparator();
            add (Cmd::sessionTimecode);
            m.addSeparator();
            add (Cmd::settings);
            break;
        case 1:
            add (Cmd::undo); add (Cmd::redo);
            m.addSeparator();
            add (Cmd::copy); add (Cmd::cut); add (Cmd::paste); add (Cmd::duplicate); add (Cmd::duplicateTimes); add (Cmd::deleteSelection); add (Cmd::selectAll);
            m.addSeparator();
            add (Cmd::copyPiece); add (Cmd::pastePiece); add (Cmd::duplicatePiece); add (Cmd::splitVoice); add (Cmd::mountVersions); add (Cmd::fetchTotales);
            m.addSeparator();
            add (Cmd::spotClip); add (Cmd::clipToCursor); add (Cmd::clipEndToCursor); add (Cmd::clipToStart); add (Cmd::clipToEnd);
            m.addSeparator();
            add (Cmd::clipStart); add (Cmd::clipEnd); add (Cmd::prevEdge); add (Cmd::nextEdge);
            m.addSeparator();
            add (Cmd::toggleGrid); add (Cmd::nudgeLeft); add (Cmd::nudgeRight); add (Cmd::toggleGainLine);
            m.addSeparator();
            add (Cmd::offlineProcess);
            m.addSeparator();
            add (Cmd::split); add (Cmd::trimStart); add (Cmd::trimEnd); add (Cmd::fadeIn); add (Cmd::fadeOut); add (Cmd::normalize); add (Cmd::levelVoice); add (Cmd::detectSilence);
            add (Cmd::syncTakes); add (Cmd::fitMusic);
            add (Cmd::declick); add (Cmd::demouth); add (Cmd::unrepair);
            m.addSeparator();
            add (Cmd::muteClips); add (Cmd::invertPolarity);
            m.addSeparator();
            add (Cmd::soloFollowsClip);
            m.addSeparator();
            add (Cmd::selectByTimecode);
            break;
        case 2:
            add (Cmd::addTracks);
            m.addSeparator();
            add (Cmd::addMonoTrack); add (Cmd::addStereoTrack); add (Cmd::addInstrumentTrack);
            add (Cmd::addFxTrack); add (Cmd::addGroupTrack); add (Cmd::addFolderTrack); add (Cmd::addReferenceTrack);
            m.addSeparator();
            add (Cmd::duplicateTrack); add (Cmd::duplicateTrackEmpty); add (Cmd::convertTrack);
            m.addSeparator();
            add (Cmd::linkTracks); add (Cmd::toggleGroups);
            m.addSeparator();
            add (Cmd::trackUp); add (Cmd::trackDown);
            add (Cmd::trackList); add (Cmd::hideTracks); add (Cmd::showAllTracks);
            m.addSeparator();
            add (Cmd::clearSolos);
            add (Cmd::inputMonitor);
            add (Cmd::removePlugins);
            m.addSeparator();
            add (Cmd::deleteTrack);
            break;
        case 3:
        {
            auto e = studio.getEdit();
            auto modes = [this, e] (te::AudioTrack* one, bool all)
            {
                juce::PopupMenu sub;

                for (auto mode : { Automation::Mode::off, Automation::Mode::read, Automation::Mode::touch, Automation::Mode::latch, Automation::Mode::write })
                    sub.addItem (Automation::modeName (mode), true, ! all && e != nullptr && one != nullptr && Automation::mode (*e, one) == mode,
                                 [this, e, all, mode, t = te::AudioTrack::Ptr (one)]
                    {
                        if (studio.getEdit() != e || e == nullptr)
                            return;

                        if (! all)
                            return Automation::setMode (*e, t.get(), mode);

                        Automation::setMode (*e, nullptr, mode);

                        for (auto track : te::getAudioTracks (*e))
                            Automation::setMode (*e, track, mode);
                    });

                return sub;
            };

            auto t = e != nullptr ? editView.getSelectedTrack() : nullptr;
            m.addSubMenu (t != nullptr ? T ("Modo de «") + t->getName() + T ("»") : T ("Modo de la pista"), modes (t, false), t != nullptr);
            m.addSubMenu (T ("Modo de todas las pistas y del master"), modes (nullptr, true), e != nullptr);
            m.addSeparator();
            add (Cmd::toggleAutoLanes);
            m.addSeparator();
            add (Cmd::automationFollowsClips); add (Cmd::suspendAutomation);
            break;
        }
        case 4:
            add (Cmd::playStop); add (Cmd::record); add (Cmd::recoverLast); add (Cmd::returnToStart); add (Cmd::gotoTimecode);
            m.addSeparator();
            add (Cmd::toggleLoop); add (Cmd::loopToSelection); add (Cmd::togglePunch); add (Cmd::togglePreRoll); add (Cmd::togglePostRoll); add (Cmd::toggleClick);
            m.addSeparator();
            add (Cmd::cursorLeft); add (Cmd::cursorRight);
            m.addSeparator();
            add (Cmd::addMarker); add (Cmd::addCycleMarker); add (Cmd::prevMarker); add (Cmd::nextMarker);
            m.addSeparator();
            add (Cmd::monitorDim); add (Cmd::monitorMono); add (Cmd::monitorMute);
            m.addSeparator();
            add (Cmd::connect);
            add (Cmd::talkback);
            m.addItem (T ("Ajustes del talkback…"), [this] { TalkbackPanel::show (ctx); });
            break;
        case 5:
            add (Cmd::toggleMixer); add (Cmd::mixerWindow); add (Cmd::toggleComments); add (Cmd::channelEditor); add (Cmd::pluginBrowser); add (Cmd::mediaBrowser); add (Cmd::midiKeyboard); add (Cmd::closePluginWindows);
            add (Cmd::videoTrack); add (Cmd::videoWindow); add (Cmd::videoTimecode); add (Cmd::textTrack); add (Cmd::textWindow); add (Cmd::identifyAudio); add (Cmd::videoToConnect);
            m.addSeparator();
            UiScale::addToMenu (m, ctx);
            m.addSeparator();
            add (Cmd::zoomIn); add (Cmd::zoomOut); add (Cmd::zoomToFit);
            add (Cmd::tracksTaller); add (Cmd::tracksShorter);
            add (Cmd::waveTaller); add (Cmd::waveShorter); add (Cmd::waveReset); add (Cmd::waveRectified);
            m.addSeparator();
            add (Cmd::displayTimecode); add (Cmd::displayBars); add (Cmd::displayMinSec);
            m.addSeparator();
            add (Cmd::scrollPage); add (Cmd::scrollContinuous); add (Cmd::scrollNone);
            m.addSeparator();
            add (Cmd::showMarkers);
            break;
        case 6:
            add (Cmd::guide);
            m.addSeparator();
            add (Cmd::helpShortcuts); add (Cmd::about);
            break;
        default: break;
    }

    Shortcuts::nameKeys (m, commands);
    return m;
}

} // namespace txs
