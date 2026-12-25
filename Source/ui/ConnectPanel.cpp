#include "engine/Reference.h"
#include "ConnectPanel.h"
#include "WindowOwner.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"

namespace txs
{

namespace
{
const juce::Colour open (0xff4caf6a);

/** Una ventana que no bloquea Studio y se borra al cerrarla. */
struct Window : public juce::DocumentWindow
{
    Window (const juce::String& title, juce::Component* content, bool canResize, juce::Component* owner)
        : DocumentWindow (title, juce::Colour (0xff1a1d21), DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (content, true);
        setResizable (canResize, false);
        centreAroundComponent (owner, getWidth(), getHeight());
        setVisible (true);

        if (owner != nullptr)
            WindowOwner::set (*this, owner->getTopLevelComponent());
    }

    void closeButtonPressed() override
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<Window> (this)] { delete sp.getComponent(); });
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k != juce::KeyPress::escapeKey)
            return DocumentWindow::keyPressed (k);

        closeButtonPressed();
        return true;
    }
};

juce::Component::SafePointer<Window> panelWindow, senderWindow, voiceWindow, adviceWindow;

void showEditor (juce::Component::SafePointer<Window>& w, juce::AudioPluginInstance* plugin, const juce::String& title, juce::Component* owner)
{
    if (w != nullptr)
        return w->toFront (true);

    if (plugin != nullptr && plugin->hasEditor())
        if (auto* editor = plugin->createEditorIfNeeded())
            w = new Window (title, editor, editor->isResizable(), owner);
}
} // namespace

//==============================================================================
ConnectButton::ConnectButton (AppContext& c) : TextButton ("Connect"), ctx (c)
{
    setWantsKeyboardFocus (false);
    setColour (juce::TextButton::buttonOnColourId, open);
    onClick = [this] { ConnectPanel::show (ctx); };
    HelpCatalog::tag (*this, "connect");
    startTimerHz (2);
}

bool ConnectButton::refresh()
{
    auto c = ConnectStation::current();

    if (c == nullptr)
        return false;

    const bool on = c->isOpen();

    // Mirar en el disco si esta instalado, de vez en cuando
    if (const auto now = juce::Time::getMillisecondCounter(); on || lastLook == 0 || now - lastLook > 5000)
    {
        lastLook = now;
        available = c->isAvailable();
    }

    const int n = on ? juce::countNumberOfBits ((juce::uint32) Connect::listeners (ctx.edit())) : 0;
    setToggleState (on, juce::dontSendNotification);
    setButtonText (n > 0 ? "Connect  " + juce::String (n) : juce::String ("Connect"));
    setTooltip (! on ? T ("Abrir la conexión con Locución y Dirección")
                     : n == 0 ? T ("Conexión abierta. No hay nadie todavía.")
                              : T ("Conectados: ") + Connect::listenersText (Connect::listeners (ctx.edit())));
    return available;
}

//==============================================================================
void ConnectPanel::show (AppContext& ctx)
{
    if (panelWindow != nullptr)
        return panelWindow->toFront (true);

    auto owner = juce::TopLevelWindow::getActiveTopLevelWindow();
    panelWindow = new Window ("TxSound Connect", new ConnectPanel (ctx), false, owner);
}

namespace
{
/** «Studio ya lo hace»: no bloquea, y abre el panel si se quiere. */
struct Advice : public juce::Component
{
    explicit Advice (AppContext& c)
    {
        text.setText (T ("Has puesto un plugin de Connect en la sesión. Funciona, pero no hace falta: Studio tiene su propia conexión, "
                         "que no se corta al cambiar de proyecto. Lo que haga este plugin no lo hará Studio."), juce::dontSendNotification);
        text.setColour (juce::Label::textColourId, txui::text);
        text.setJustificationType (juce::Justification::topLeft);
        text.setMinimumHorizontalScale (1.0f);
        panel.setButtonText (T ("Abrir el panel de Connect"));
        keep.setButtonText (T ("Dejarlo así"));
        panel.onClick = [this, &c] { ConnectPanel::show (c); shut(); };
        keep.onClick = [this] { shut(); };
        for (juce::Component* x : std::initializer_list<juce::Component*> { &text, &panel, &keep }) addAndMakeVisible (x);
        setSize (460, 150);
    }

    void shut()
    {
        if (auto w = findParentComponentOfClass<juce::DocumentWindow>())
            w->closeButtonPressed();
    }

    void paint (juce::Graphics& g) override     { g.fillAll (juce::Colour (0xff1a1d21)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto b = r.removeFromBottom (30);
        panel.setBounds (b.removeFromRight (210));
        b.removeFromRight (10);
        keep.setBounds (b.removeFromRight (120));
        text.setBounds (r);
    }

    juce::Label text;
    juce::TextButton panel, keep;
};
} // namespace

void ConnectPanel::advise (AppContext& ctx)
{
    if (adviceWindow != nullptr)
        return adviceWindow->toFront (false);

    adviceWindow = new Window ("TxSound Connect", new Advice (ctx), false, juce::TopLevelWindow::getActiveTopLevelWindow());
}

void ConnectPanel::closeWindows()
{
    for (auto w : { &senderWindow, &voiceWindow, &adviceWindow, &panelWindow })
        w->deleteAndZero();
}

ConnectPanel::ConnectPanel (AppContext& c) : ctx (c)
{
    HelpCatalog::tag (*this, "connect");

    for (auto* b : { &connect, &links, &voice, &removeOld })
        addAndMakeVisible (b);

    connect.setColour (juce::TextButton::buttonOnColourId, open);
    connect.onClick = [this] { toggle(); };
    links.setButtonText (T ("Enlaces, guion, cámaras y vídeo…"));
    links.onClick = [this]
    {
        if (auto s = ConnectStation::current())
            showEditor (senderWindow, s->getSender(), "TxSound Connect Envio", this);
    };
    voice.setButtonText (T ("Micro de la Locución y copias…"));
    voice.onClick = [this]
    {
        if (auto s = ConnectStation::current())
            showEditor (voiceWindow, s->getVoice(), T ("TxSound Connect Locución"), this);
    };
    removeOld.setButtonText (T ("Quitarlos de la sesión"));
    removeOld.onClick = [this]
    {
        if (auto e = ctx.edit())
        {
            ConnectStation::removePluginsFrom (*e);

            if (auto s = ConnectStation::current())
                s->sessionOpened (*e);

            load();
        }
    };

    auto label = [this] (juce::Label& l, const juce::String& text, juce::Colour colour)
    {
        l.setText (text, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, colour);
        l.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (l);
    };
    label (status, {}, txui::text);
    label (trackLabel, T ("Su voz entra en"), txui::text);
    label (levelLabel, T ("En tus monitores"), txui::dim);
    label (warning, {}, txui::warm);
    status.setJustificationType (juce::Justification::centredLeft);
    warning.setJustificationType (juce::Justification::topLeft);

    track.onChange = [this]
    {
        auto e = ctx.edit();
        auto s = ConnectStation::current();

        if (loading || e == nullptr || s == nullptr)
            return;

        const int i = track.getSelectedId() - 2;
        s->setVoiceTrack (*e, juce::isPositiveAndBelow (i, (int) trackIds.size()) ? te::findAudioTrackForID (*e, trackIds[(size_t) i]) : nullptr);
    };
    addAndMakeVisible (track);
    HelpCatalog::tag (track, "connect.track");

    chooseTrack.setButtonText (T ("En cada sesión, elegir sola la pista de la locución (por su nombre)"));
    atStart.setButtonText (T ("Abrir la conexión al arrancar Studio"));

    for (auto* b : { &chooseTrack, &atStart })
    {
        b->onClick = [this]
        {
            if (auto s = ConnectStation::current())
            {
                auto v = s->getSettings();
                v.chooseTrack = chooseTrack.getToggleState();
                v.openAtStart = atStart.getToggleState();
                s->setSettings (v);
            }
        };
        addAndMakeVisible (b);
    }

    HelpCatalog::tag (chooseTrack, "connect.track");
    const juce::String names[] { T ("Locución"), T ("Dirección"), T ("Dirección 2") };

    for (int i = 0; i < ConnectStation::numWho; ++i)
    {
        auto& r = rows[i];
        label (r.name, names[i], txui::text);
        r.level.setSliderStyle (juce::Slider::LinearHorizontal);
        r.level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 24);
        r.level.setRange (ConnectStation::minDb, ConnectStation::maxDb, 0.5);
        r.level.setDoubleClickReturnValue (true, 0.0);
        r.level.textFromValueFunction = [] (double v) { return Fmt::db ((float) v) + " dB"; };
        r.level.onValueChange = [this] { storeLevels(); };
        r.mute.setButtonText ("M");
        r.mute.setClickingTogglesState (true);
        r.mute.setColour (juce::TextButton::buttonOnColourId, txui::warm);
        r.mute.onClick = [this] { storeLevels(); };
        addAndMakeVisible (r.level);
        addAndMakeVisible (r.mute);
        HelpCatalog::tag (r.level, "connect.level");
        HelpCatalog::tag (r.mute, "connect.level");
    }

    // La Locucion oye a las Direcciones
    label (hearsLabel, T ("Locución oye a Dirección"), txui::text);
    label (hearsNow, {}, txui::dim);
    hears.addItem (T ("Sí, menos al grabar"), 1);
    hears.addItem (T ("Siempre"), 2);
    hears.addItem (T ("No"), 3);
    hears.onChange = [this] { storeLevels(); };
    hearsLevel.setSliderStyle (juce::Slider::LinearHorizontal);
    hearsLevel.setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 24);
    hearsLevel.setRange (ConnectStation::minDb, ConnectStation::maxDb, 0.5);
    hearsLevel.setDoubleClickReturnValue (true, 0.0);
    hearsLevel.textFromValueFunction = [] (double v) { return Fmt::db ((float) v) + " dB"; };
    hearsLevel.onValueChange = [this] { storeLevels(); };

    for (juce::Component* x : std::initializer_list<juce::Component*> { &hears, &hearsLevel })
    {
        addAndMakeVisible (x);
        HelpCatalog::tag (*x, "connect.hears");
    }

    load();
    startTimerHz (20);
    setSize (600, 560);
}

void ConnectPanel::toggle()
{
    auto s = ConnectStation::current();

    if (s == nullptr)
        return;

    problem = {};

    if (! s->isOpen())
    {
        connect.setButtonText (T ("Conectando…"));
        connect.setEnabled (false);

        // Que se pinte antes de cargar los plugins, que tarda un momento
        juce::Timer::callAfterDelay (60, [sp = juce::Component::SafePointer<ConnectPanel> (this)]
        {
            if (auto st = ConnectStation::current())
            {
                const auto why = st->open();

                if (sp != nullptr)
                {
                    sp->problem = why;
                    sp->connect.setEnabled (true);
                    sp->load();
                }
            }
        });
        return;
    }

    auto close = [sp = juce::Component::SafePointer<ConnectPanel> (this)]
    {
        if (auto st = ConnectStation::current())
            st->close();

        if (sp != nullptr)
            sp->load();
    };

    const int who = Connect::listeners (ctx.edit());

    if (who == 0)
        return close();

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                    .withTitle (T ("Cerrar la conexión"))
                                    .withMessage (T ("Se cortará a: ") + Connect::listenersText (who) + ".")
                                    .withButton (T ("Cerrar la conexión")).withButton ("Cancelar").withAssociatedComponent (this),
                                  [close] (int r) { if (r == 1) close(); });
}

void ConnectPanel::storeLevels()
{
    auto s = ConnectStation::current();

    if (loading || s == nullptr)
        return;

    auto v = s->getSettings();

    for (int i = 0; i < ConnectStation::numWho; ++i)
    {
        v.db[i] = (float) rows[i].level.getValue();
        v.mute[i] = rows[i].mute.getToggleState();
    }

    v.toTalent = (ConnectStation::Direction) juce::jmax (0, hears.getSelectedId() - 1);
    v.toTalentDb = (float) hearsLevel.getValue();

    s->setSettings (v);
}

juce::String ConnectPanel::statusText() const
{
    auto s = ConnectStation::current();

    if (s == nullptr || ! s->isOpen())
        return T ("Cerrada. Se abre una vez y sigue al cambiar de proyecto.");

    const int who = Connect::listeners (ctx.edit());
    return who == 0 ? T ("Abierta. No hay nadie conectado todavía.") : T ("Conectados: ") + Connect::listenersText (who) + ".";
}

/** Solo si ha cambiado algo: con el menu abierto no se puede rehacer. */
void ConnectPanel::fillTracks()
{
    auto e = ctx.edit();
    auto s = ConnectStation::current();
    juce::String now;
    std::vector<te::EditItemID> ids;
    juce::StringArray names;
    int chosen = 1;

    if (e != nullptr && s != nullptr)
        for (auto t : te::getAudioTracks (*e))
            if (! TrackHelpers::isInstrumentTrack (*t) && Routing::isSourceTrack (*t) && ! Reference::is (*t))
            {
                ids.push_back (t->itemID);
                names.add (t->getName());

                if (ConnectStation::hasVoice (*t))
                    chosen = (int) ids.size() + 1;
            }

    now << (e != nullptr ? e->getProjectItemID().toString() : juce::String ("-")) << names.joinIntoString ("|") << chosen;

    if (now == shownTracks)
        return;

    shownTracks = now;
    trackIds = ids;
    const juce::ScopedValueSetter<bool> guard (loading, true);
    track.clear (juce::dontSendNotification);
    track.addItem (T ("Ninguna pista"), 1);

    for (int i = 0; i < names.size(); ++i)
        track.addItem (names[i], i + 2);

    track.setTextWhenNothingSelected (T ("Abre una sesión"));
    track.setSelectedId (e != nullptr ? chosen : 0, juce::dontSendNotification);
}

void ConnectPanel::load()
{
    auto s = ConnectStation::current();

    if (s == nullptr)
        return;

    const bool on = s->isOpen();
    auto e = ctx.edit();

    {
        const juce::ScopedValueSetter<bool> guard (loading, true);
        const auto& v = s->getSettings();

        if (connect.isEnabled())
        {
            connect.setButtonText (on ? "Desconectar" : "Conectar");
            connect.setToggleState (on, juce::dontSendNotification);
        }

        chooseTrack.setToggleState (v.chooseTrack, juce::dontSendNotification);
        atStart.setToggleState (v.openAtStart, juce::dontSendNotification);

        for (int i = 0; i < ConnectStation::numWho; ++i)
        {
            if (! rows[i].level.isMouseButtonDown())
                rows[i].level.setValue (v.db[i], juce::dontSendNotification);

            rows[i].mute.setToggleState (v.mute[i], juce::dontSendNotification);
        }

        if (! hears.isPopupActive())
            hears.setSelectedId ((int) v.toTalent + 1, juce::dontSendNotification);

        if (! hearsLevel.isMouseButtonDown())
            hearsLevel.setValue (v.toTalentDb, juce::dontSendNotification);
    }

    const bool can = ! on || s->canSetDirection();
    hears.setEnabled (can);
    hearsLevel.setEnabled (can && hears.getSelectedId() != 3);
    hearsNow.setText (! can ? T ("Siempre abierta: para cambiarlo, actualiza a TxSound Connect 0.9.0.")
                      : ! on ? juce::String() : s->isDirectionOpen() ? T ("Ahora: abierta") : T ("Ahora: cerrada"), juce::dontSendNotification);
    fillTracks();
    links.setEnabled (on);
    voice.setEnabled (on);
    track.setEnabled (on && e != nullptr && ! e->getTransport().isRecording());
    status.setText (statusText(), juce::dontSendNotification);

    const bool old = e != nullptr && ! ConnectStation::pluginsIn (*e).isEmpty();
    removeOld.setVisible (old);
    warning.setText (problem.isNotEmpty() ? problem
                     : old ? T ("Esta sesión lleva dentro plugins de Connect. Lo que hacen ellos no lo hace Studio, y se cortará al cerrarla. "
                                "Quítalos para usar la conexión de Studio.")
                     : on && s->isRateWrong() ? T ("La tarjeta no está a 48 kHz: la voz de la Locución solo llega a 48 kHz. Cámbialo en Ajustes > Audio.")
                                              : juce::String(),
                     juce::dontSendNotification);
}

void ConnectPanel::timerCallback()
{
    if (auto s = ConnectStation::current())
        for (int i = 0; i < ConnectStation::numWho; ++i)
        {
            auto& r = rows[i];
            const float db = juce::jmax (s->getAndResetPeakDb ((ConnectStation::Who) i), r.db - 1.5f);

            if (std::abs (std::exchange (r.db, db) - db) > 0.05f)
                repaint (r.meter);
        }

    if (++ticks % 10 == 0)
        load();
}

void ConnectPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1a1d21));

    for (auto& r : rows)
    {
        g.setColour (txui::border);
        g.fillRect (r.meter);
        const float x = juce::jmap (juce::jlimit (-60.0f, 0.0f, r.db), -60.0f, 0.0f, 0.0f, 1.0f);
        g.setColour (r.db > -3.0f ? txui::hot : r.db > -12.0f ? txui::warm : txui::accent);
        g.fillRect (r.meter.toFloat().withWidth ((float) r.meter.getWidth() * x));
    }
}

void ConnectPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    auto top = r.removeFromTop (36);
    connect.setBounds (top.removeFromLeft (140));
    top.removeFromLeft (12);
    status.setBounds (top);
    r.removeFromTop (12);

    auto buttons = r.removeFromTop (30);
    links.setBounds (buttons.removeFromLeft ((buttons.getWidth() - 12) / 2));
    buttons.removeFromLeft (12);
    voice.setBounds (buttons);
    r.removeFromTop (16);

    auto line = r.removeFromTop (28);
    trackLabel.setBounds (line.removeFromLeft (140));
    track.setBounds (line);
    r.removeFromTop (4);
    chooseTrack.setBounds (r.removeFromTop (26).withTrimmedLeft (140));
    r.removeFromTop (12);

    line = r.removeFromTop (28);
    hearsLabel.setBounds (line.removeFromLeft (190));
    hears.setBounds (line.removeFromLeft (170));
    line.removeFromLeft (10);
    hearsLevel.setBounds (line);
    hearsNow.setBounds (r.removeFromTop (24).withTrimmedLeft (190));
    r.removeFromTop (12);
    levelLabel.setBounds (r.removeFromTop (22));

    for (auto& w : rows)
    {
        auto a = r.removeFromTop (28);
        r.removeFromTop (4);
        w.name.setBounds (a.removeFromLeft (140));
        w.mute.setBounds (a.removeFromRight (34));
        a.removeFromRight (10);
        w.meter = a.removeFromRight (90).withSizeKeepingCentre (90, 8);
        a.removeFromRight (10);
        w.level.setBounds (a);
    }

    r.removeFromTop (10);
    atStart.setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    removeOld.setBounds (r.removeFromBottom (30).removeFromRight (200));
    r.removeFromBottom (4);
    warning.setBounds (r);
}

} // namespace txs
