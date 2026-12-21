#include "Dialogs.h"
#include "engine/NewTracks.h"
#include "BinaryData.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "engine/LoudnessExport.h"
#include "ui/Logo.h"
#include "engine/Markers.h"
#include "engine/Controllers.h"
#include "engine/StudioMackie.h"
#include "engine/FaderCalibrator.h"

namespace txs
{

//==============================================================================
//  Pantalla de inicio
//==============================================================================
StartScreen::StartScreen (AppContext& c) : ctx (c)
{
    logo = tx::logoImage (tx::LogoColor::blanco, 160);   // logo comun de la suite (txsound-common)

    newTitle.setText (T ("Nueva sesión"), juce::dontSendNotification);
    recentTitle.setText (T ("Sesiones recientes"), juce::dontSendNotification);

    for (auto* l : { &newTitle, &recentTitle })
    {
        l->setFont (juce::FontOptions (20.0f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, txui::accent);
        addAndMakeVisible (l);
    }

    nameLabel.setText ("Nombre", juce::dontSendNotification);
    templateLabel.setText ("Plantilla", juce::dontSendNotification);

    locationLabel.setText (T ("Guardar en"), juce::dontSendNotification);

    for (auto* l : { &nameLabel, &templateLabel, &locationLabel })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    nameEditor.setText (T ("Sesión ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M"));
    nameEditor.setFont (juce::FontOptions (15.0f));
    addAndMakeVisible (nameEditor);

    locationPath.setText (StudioEngine::getSessionsFolder().getFullPathName(), juce::dontSendNotification);
    locationPath.setColour (juce::Label::textColourId, txui::text);
    locationPath.setFont (juce::FontOptions (13.0f));
    locationPath.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (locationPath);

    locationButton.onClick = [this]
    {
        locationChooser = std::make_shared<juce::FileChooser> (T ("Carpeta donde se guardan las sesiones"),
                                                               StudioEngine::getSessionsFolder());
        locationChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [this] (const juce::FileChooser& fc)
                                      {
                                          if (fc.getResult().isDirectory())
                                          {
                                              ctx.studio.setSessionsFolder (fc.getResult());
                                              locationPath.setText (StudioEngine::getSessionsFolder().getFullPathName(),
                                                                    juce::dontSendNotification);
                                          }
                                      });
    };
    addAndMakeVisible (locationButton);

    int id = 1;

    for (auto& t : Templates::getAll())
        templateBox.addItem (t.name, id++);

    templateBox.setSelectedId (2, juce::dontSendNotification);   // Voz
    templateBox.onChange = [this] { updateTemplateInfo(); };
    addAndMakeVisible (templateBox);

    // Timecode de la sesion: fps e inicio (se pueden cambiar despues en Archivo > Timecode de la sesion)
    rateLabel.setText (T ("Frecuencia (fps)"), juce::dontSendNotification);
    startLabel.setText (T ("Inicio (TC)"), juce::dontSendNotification);
    for (auto* l : { &rateLabel, &startLabel })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    {
        int rid = 1;
        for (auto& r : tc::rates())
        {
            rateBox.addItem (T (r.name), rid);
            if (&r == &tc::defaultRate()) rateBox.setSelectedId (rid, juce::dontSendNotification);
            ++rid;
        }
    }
    addAndMakeVisible (rateBox);
    HelpCatalog::tag (rateBox, "session.rate");

    startEditor.setText ("00:00:00:00");
    startEditor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain));
    startEditor.setJustification (juce::Justification::centred);
    addAndMakeVisible (startEditor);
    HelpCatalog::tag (startEditor, "session.start");

    templateInfo.setJustificationType (juce::Justification::topLeft);
    templateInfo.setColour (juce::Label::textColourId, txui::text);
    templateInfo.setFont (juce::FontOptions (14.0f));
    addAndMakeVisible (templateInfo);
    updateTemplateInfo();

    createButton.onClick = [this]
    {
        auto idx = templateBox.getSelectedId() - 1;

        const auto ridx = rateBox.getSelectedId() - 1;
        const auto& rate = juce::isPositiveAndBelow (ridx, (int) tc::rates().size()) ? tc::rates()[(size_t) ridx] : tc::defaultRate();

        if (onCreate && juce::isPositiveAndBelow (idx, (int) Templates::getAll().size()))
            onCreate (nameEditor.getText(), Templates::getAll()[(size_t) idx].id, rate.id, startEditor.getText());
    };
    addAndMakeVisible (createButton);

    openButton.onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser> (T ("Abrir sesión"), StudioEngine::getSessionsFolder(),
                                                            juce::String ("*") + StudioEngine::sessionExtension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, chooser] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile() && onOpen)
                                      onOpen (fc.getResult());
                              });
    };
    addAndMakeVisible (openButton);

    openRecentButton.onClick = [this]
    {
        auto row = recentList.getSelectedRow();

        if (juce::isPositiveAndBelow (row, recent.size()) && onOpen)
            onOpen (juce::File (recent[row]));
    };
    addAndMakeVisible (openRecentButton);

    recentList.setModel (this);
    recentList.setRowHeight (38);
    recentList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    addAndMakeVisible (recentList);

    refresh();
}

void StartScreen::updateTemplateInfo()
{
    auto idx = templateBox.getSelectedId() - 1;

    if (! juce::isPositiveAndBelow (idx, (int) Templates::getAll().size()))
        return;

    auto& t = Templates::getAll()[(size_t) idx];
    juce::String s = t.description + "\n\n";

    if (! t.tracks.empty())
    {
        s << "Pistas: ";
        juce::StringArray names;

        for (auto& tr : t.tracks)
            names.add (tr.name + (tr.stereo ? T (" (estéreo)") : " (mono)"));

        s << names.joinIntoString (", ") << "\n";
    }

    s << T ("Exportación: ") << T (t.loudnessNorm.toRawUTF8());
    templateInfo.setText (s, juce::dontSendNotification);
}

void StartScreen::refresh()
{
    recent = ctx.studio.getRecentSessions();
    recentList.updateContent();
    recentList.repaint();
    openRecentButton.setEnabled (! recent.isEmpty());

    if (! recent.isEmpty())
        recentList.selectRow (0);
}

int StartScreen::getNumRows()     { return recent.size(); }

void StartScreen::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, recent.size()))
        return;

    juce::File f (recent[row]);

    if (selected)
    {
        g.setColour (txui::accent.withAlpha (0.2f));
        g.fillRect (0, 0, w, h);
    }

    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (f.getFileNameWithoutExtension(), 10, 2, w - 20, 18, juce::Justification::centredLeft);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (f.getLastModificationTime().formatted ("%d/%m/%Y %H:%M") + "   " + f.getParentDirectory().getFullPathName(),
                10, 19, w - 20, 16, juce::Justification::centredLeft);
}

void StartScreen::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, recent.size()) && onOpen)
        onOpen (juce::File (recent[row]));
}

void StartScreen::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (txui::bgTop, 0, 0, txui::bgBottom, 0, (float) getHeight(), false));
    g.fillAll();

    auto r = getLocalBounds().reduced (40, 30);
    auto head = r.removeFromTop (90);

    if (logo.isValid())
        g.drawImageWithin (logo, head.getX(), head.getY(), 80, 80, juce::RectanglePlacement::centred);

    g.setColour (txui::text);
    g.setFont (juce::FontOptions (32.0f, juce::Font::bold));
    g.drawText (TXSTUDIO_PRODUCT_NAME, head.withTrimmedLeft (100).removeFromTop (50), juce::Justification::bottomLeft);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (T ("Tu primer estudio. Los mismos conceptos que Pro Tools y Nuendo.   v") + TXSTUDIO_VERSION,
                head.withTrimmedLeft (100).withTrimmedTop (52), juce::Justification::topLeft);

    for (auto panel : { leftPanel(), rightPanel() })
        txui::drawPanel (g, panel, 10.0f);
}

juce::Rectangle<int> StartScreen::leftPanel() const
{
    auto r = getLocalBounds().reduced (40, 30);
    r.removeFromTop (110);
    return r.removeFromLeft (r.getWidth() / 2 - 10);
}

juce::Rectangle<int> StartScreen::rightPanel() const
{
    auto r = getLocalBounds().reduced (40, 30);
    r.removeFromTop (110);
    return r.removeFromRight (r.getWidth() / 2 - 10);
}

void StartScreen::resized()
{
    auto l = leftPanel().reduced (24, 20);
    newTitle.setBounds (l.removeFromTop (30));
    l.removeFromTop (10);
    nameLabel.setBounds (l.removeFromTop (20));
    nameEditor.setBounds (l.removeFromTop (30));
    l.removeFromTop (12);
    templateLabel.setBounds (l.removeFromTop (20));
    templateBox.setBounds (l.removeFromTop (30));
    l.removeFromTop (12);
    {
        auto labels = l.removeFromTop (20), fields = l.removeFromTop (30);
        const int w = (labels.getWidth() - 12) / 2;
        rateLabel.setBounds (labels.removeFromLeft (w));
        rateBox.setBounds (fields.removeFromLeft (w));
        labels.removeFromLeft (12);
        fields.removeFromLeft (12);
        startLabel.setBounds (labels);
        startEditor.setBounds (fields);
    }
    l.removeFromTop (12);
    locationLabel.setBounds (l.removeFromTop (20));
    {
        auto row = l.removeFromTop (30);
        locationButton.setBounds (row.removeFromRight (100));
        row.removeFromRight (8);
        locationPath.setBounds (row);
    }
    l.removeFromTop (12);
    createButton.setBounds (l.removeFromBottom (40).removeFromRight (180));
    templateInfo.setBounds (l);

    auto r = rightPanel().reduced (24, 20);
    recentTitle.setBounds (r.removeFromTop (30));
    r.removeFromTop (10);
    auto buttons = r.removeFromBottom (40);
    openRecentButton.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (10);
    openButton.setBounds (buttons.removeFromRight (180));
    r.removeFromBottom (10);
    recentList.setBounds (r);
}

//==============================================================================
//  Ajustes
//==============================================================================
namespace
{
    const char* profileKey = "txShortcutProfile";

    /** Entradas mono / pares estereo (equivale al "I/O Setup" de Pro Tools o "Conexiones de audio" de Nuendo). */
    class InputLayoutPanel : public juce::Component,
                             private juce::ChangeListener
    {
    public:
        explicit InputLayoutPanel (AppContext& c) : ctx (c)
        {
            title.setText (T ("Entradas: mono o pares estéreo"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, txui::accent);
            addAndMakeVisible (title);
            help.setText (T ("Las pistas mono graban de una entrada mono y las estéreo de un par estéreo. "
                             "En Pro Tools: Setup > I/O. En Nuendo: Estudio > Conexiones de audio."),
                          juce::dontSendNotification);
            help.setColour (juce::Label::textColourId, txui::dim);
            help.setFont (juce::FontOptions (12.0f));
            addAndMakeVisible (help);
            ctx.studio.getEngine().getDeviceManager().deviceManager.addChangeListener (this);
            rebuild();
        }

        ~InputLayoutPanel() override
        {
            ctx.studio.getEngine().getDeviceManager().deviceManager.removeChangeListener (this);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (22));
            help.setBounds (r.removeFromTop (34));

            for (int i = 0; i < toggles.size(); ++i)
                toggles[i]->setBounds (r.getX() + (i % 4) * 150, r.getY() + (i / 4) * 26, 145, 24);
        }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }

        void rebuild()
        {
            toggles.clear();
            auto& dm = ctx.studio.getEngine().getDeviceManager();

            if (auto device = dm.deviceManager.getCurrentAudioDevice())
            {
                const int numIns = device->getInputChannelNames().size();

                for (int ch = 0; ch + 1 < numIns; ch += 2)
                {
                    auto t = toggles.add (new juce::ToggleButton (T ("Entradas ") + juce::String (ch + 1) + "-" + juce::String (ch + 2)
                                                                  + T (" estéreo")));
                    t->setToggleState (dm.isDeviceInChannelStereo (ch), juce::dontSendNotification);
                    t->onClick = [this, ch, t]
                    {
                        ctx.studio.getEngine().getDeviceManager().setDeviceInChannelStereo (ch, t->getToggleState());

                        if (auto e = ctx.edit())
                            TrackHelpers::restoreInputs (*e);
                    };
                    addAndMakeVisible (t);
                }
            }

            resized();
        }

        AppContext& ctx;
        juce::Label title, help;
        juce::OwnedArray<juce::ToggleButton> toggles;
    };

    class AudioTab : public juce::Component
    {
    public:
        explicit AudioTab (AppContext& c)
            : selector (c.studio.getEngine().getDeviceManager().deviceManager, 0, 64, 0, 64, false, false, true, false),
              inputs (c)
        {
            addAndMakeVisible (selector);
            addAndMakeVisible (inputs);
            addAndMakeVisible (bufferTip);
            HelpCatalog::tag (selector, "settings.buffer");
            bufferTip.setText (T ("Grabando: búfer bajo (64-128 muestras). Mezclando con muchos plugins: búfer alto (512-1024)."),
                               juce::dontSendNotification);
            bufferTip.setColour (juce::Label::textColourId, txui::dim);
            bufferTip.setFont (juce::FontOptions (12.0f));
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            inputs.setBounds (r.removeFromBottom (140));
            bufferTip.setBounds (r.removeFromBottom (22));
            selector.setBounds (r);
        }

        juce::AudioDeviceSelectorComponent selector;
        InputLayoutPanel inputs;
        juce::Label bufferTip;
    };

    /** Asistente de calibracion de la escala de fader (Mackie): el fader 1 de la controladora arriba del todo y
        en cada marca de su escala; las que no tenga se saltan (la logica, en FaderCalibrator). */
    class FaderCalibration : public juce::Component,
                             private juce::Timer
    {
    public:
        FaderCalibration (te::Engine& e, std::function<void()> done) : engine (e), onDone (std::move (done))
        {
            for (auto* l : { &step, &instruction, &reading, &warning })
            {
                l->setColour (juce::Label::textColourId, l == &warning ? juce::Colour (0xffe0a040) : txui::text);
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (l);
            }

            instruction.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            reading.setColour (juce::Label::textColourId, txui::dim);

            back.setButtonText (T ("Atrás"));
            skip.setButtonText (T ("Saltar"));
            skip.setTooltip (T ("La controladora no tiene esta marca o el fader no llega a ella."));
            cancel.setButtonText (T ("Cancelar"));
            back.onClick = [this] { calibrator.back(); warning.setText ({}, juce::dontSendNotification); update(); };
            skip.onClick = [this] { handle (calibrator.skip()); };
            next.onClick = [this] { handle (calibrator.capture (StudioMackie::getLastRawFader1())); };
            cancel.onClick = [this] { close(); };

            for (auto* b : { &back, &skip, &next, &cancel })
                addAndMakeVisible (b);

            StudioMackie::setCalibrating (true);
            update();
            startTimerHz (10);
            setSize (560, 250);
        }

        ~FaderCalibration() override
        {
            StudioMackie::setCalibrating (false);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            step.setBounds (r.removeFromTop (20));
            instruction.setBounds (r.removeFromTop (66));
            reading.setBounds (r.removeFromTop (22));
            warning.setBounds (r.removeFromTop (40));
            auto row = r.removeFromBottom (30);
            cancel.setBounds (row.removeFromLeft (110));
            next.setBounds (row.removeFromRight (120));
            row.removeFromRight (8);
            skip.setBounds (row.removeFromRight (100));
            row.removeFromRight (8);
            back.setBounds (row.removeFromRight (100));
        }

    private:
        static juce::String markText (float db)
        {
            if (db <= StudioMackie::bottomDb)
                return T ("abajo del todo (-∞)");

            return (db > 0 ? "+" : "") + juce::String ((int) db) + " dB";
        }

        void update()
        {
            const bool last = calibrator.isLastStep();
            const auto button = last ? T ("Guardar") : T ("Siguiente");
            step.setText (T ("Paso ") + juce::String (calibrator.stepIndex() + 1) + T (" de ") + juce::String (calibrator.numSteps()),
                          juce::dontSendNotification);
            instruction.setText (calibrator.isTopStep()
                                   ? T ("Sube el fader 1 de la controladora arriba del todo y pulsa «Siguiente».")
                                   : T ("Pon el fader 1 en ") + markText (calibrator.currentMark()) + T (" de su escala y pulsa «") + button
                                       + T ("». Si no tiene esa marca o no llega a ella, pulsa «Saltar»."),
                                 juce::dontSendNotification);
            next.setButtonText (button);
            back.setEnabled (calibrator.stepIndex() > 0);
            skip.setEnabled (! calibrator.isTopStep());
            timerCallback();
        }

        void timerCallback() override
        {
            const float q = StudioMackie::getLastRawFader1();
            reading.setText (q < 0 ? T ("Posición del fader 1: (muévelo; Studio debe estar en primer plano)")
                                   : T ("Posición del fader 1: ") + juce::String (juce::roundToInt (q * 16383.0f))
                                       + " (" + juce::String (q * 100.0f, 1) + " %)",
                             juce::dontSendNotification);
        }

        void handle (FaderCalibrator::Result r)
        {
            using R = FaderCalibrator::Result;
            auto warn = [this] (const juce::String& s) { warning.setText (s, juce::dontSendNotification); };

            switch (r)
            {
                case R::noPosition:
                    warn (T ("Aún no ha llegado ninguna posición del fader 1. Muévelo con Studio en primer plano."));
                    return;

                case R::notLower:
                    warn (T ("Esta posición no está más abajo que la anterior. Baja el fader a ") + markText (calibrator.currentMark())
                            + T (" y vuelve a pulsar, o salta esta marca."));
                    return;

                case R::tooFew:
                    warn (T ("Hacen falta al menos dos marcas (por ejemplo, 0 y -10 dB). Pulsa «Atrás» y captura alguna más."));
                    return;

                case R::finished:
                {
                    auto curve = calibrator.curve();

                    if (curve.empty())
                    {
                        warn (T ("Las posiciones no forman una escala válida. Pulsa «Atrás» y repite las marcas."));
                        return;
                    }

                    Controllers::setFaderCurve (engine, curve);
                    close();
                    return;
                }

                case R::ok:
                    break;
            }

            warn ({});
            update();
        }

        void close()
        {
            stopTimer();
            StudioMackie::setCalibrating (false);

            if (onDone)
                onDone();

            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        }

        te::Engine& engine;
        std::function<void()> onDone;
        FaderCalibrator calibrator;
        juce::Label step, instruction, reading, warning;
        juce::TextButton back, skip, next, cancel;
    };

    /** Controladoras DAW: protocolo (Mackie Control o HUI) y puertos MIDI. Se aplica al cambiar y se recuerda. */
    class ControllersTab : public juce::Component,
                           private juce::Timer
    {
    public:
        explicit ControllersTab (AppContext& c) : ctx (c)
        {
            title.setText (T ("Controladora DAW"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, txui::accent);
            addAndMakeVisible (title);

            for (auto* l : { &protocolLabel, &inLabel, &outLabel, &extInLabel, &extOutLabel })
            {
                l->setColour (juce::Label::textColourId, txui::text);
                addAndMakeVisible (l);
            }

            protocolLabel.setText (T ("Protocolo"), juce::dontSendNotification);
            inLabel.setText (T ("Entrada MIDI (canales 1-8)"), juce::dontSendNotification);
            outLabel.setText (T ("Salida MIDI (canales 1-8)"), juce::dontSendNotification);
            extInLabel.setText (T ("Extensor XT: entrada (9-16)"), juce::dontSendNotification);
            extOutLabel.setText (T ("Extensor XT: salida (9-16)"), juce::dontSendNotification);

            protocol.addItem (T ("Ninguna"), 1);
            protocol.addItem ("Mackie Control (MCU)", 2);
            protocol.addItem ("HUI", 3);

            for (auto* b : { &protocol, &in, &out, &extIn, &extOut })
            {
                b->onChange = [this] { if (! loading) applyChoice(); };
                addAndMakeVisible (b);
            }

            rescan.setButtonText (T ("Buscar puertos de nuevo"));
            rescan.onClick = [this]
            {
                ctx.studio.getEngine().getDeviceManager().rescanMidiDeviceList();
                load();
            };
            addAndMakeVisible (rescan);

            reconnectButton.setButtonText (T ("Reconectar"));
            reconnectButton.setTooltip (T ("Vuelve a presentar Studio a la controladora y le envía todo el estado (pantallas, faders, luces)."));
            reconnectButton.onClick = [this] { Controllers::reconnect (ctx.studio.getEngine()); };
            addAndMakeVisible (reconnectButton);

            zeroLabel.setText (T ("Escala del fader (Mackie)"), juce::dontSendNotification);
            zeroLabel.setColour (juce::Label::textColourId, txui::text);
            addAndMakeVisible (zeroLabel);
            zeroValue.setColour (juce::Label::textColourId, txui::dim);
            addAndMakeVisible (zeroValue);
            calibrate.setButtonText (T ("Calibrar escala..."));
            calibrate.setTooltip (T ("Asistente: el fader 1 de la controladora arriba del todo y en cada marca de su escala. Las que no tenga se saltan."));
            calibrate.onClick = [this]
            {
                juce::DialogWindow::LaunchOptions o;
                o.dialogTitle = T ("Calibrar la escala del fader");
                o.content.setOwned (new FaderCalibration (ctx.studio.getEngine(), [this] { timerCallback(); }));
                o.dialogBackgroundColour = juce::Colour (0xff1a1d21);
                o.escapeKeyTriggersCloseButton = true;
                o.useNativeTitleBar = true;
                o.resizable = false;
                o.launchAsync();
            };
            addAndMakeVisible (calibrate);
            resetZero.setButtonText (T ("De fábrica"));
            resetZero.onClick = [this] { Controllers::setFaderCurve (ctx.studio.getEngine(), {}); timerCallback(); };
            addAndMakeVisible (resetZero);

            logToggle.setButtonText (T ("Registrar el MIDI de la controladora (diagnóstico)"));
            logToggle.setColour (juce::ToggleButton::textColourId, txui::text);
            logToggle.setToggleState (Controllers::isMidiLogEnabled (ctx.studio.getEngine()), juce::dontSendNotification);
            logToggle.setEnabled (Controllers::midiLogAvailable());
            logToggle.onClick = [this] { Controllers::setMidiLogEnabled (ctx.studio.getEngine(), logToggle.getToggleState()); };
            addAndMakeVisible (logToggle);

            openLog.setButtonText (T ("Abrir registro"));
            openLog.onClick = [] { auto f = Controllers::midiLogFile(); if (f.existsAsFile()) f.startAsProcess(); else f.getParentDirectory().startAsProcess(); };
            addAndMakeVisible (openLog);

            helpButton.setButtonText (T ("Ayuda..."));
            helpButton.onClick = [this]
            {
                auto* w = new juce::AlertWindow (T ("Conectar una controladora"), controllerHelp(), juce::MessageBoxIconType::NoIcon);
                w->addButton (T ("Cerrar"), 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
                w->setLookAndFeel (&ctx.lnf);
                w->enterModalState (true, nullptr, true);
            };
            addAndMakeVisible (helpButton);

            for (auto* l : { &status, &help })
            {
                l->setColour (juce::Label::textColourId, txui::dim);
                l->setFont (juce::FontOptions (12.0f));
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (l);
            }

            help.setText (T ("Faders, panorámicos (V-Pots), solo, mute, rec y select de cada canal, bancos de 8 canales "
                             "y transporte (play, stop, grabar, rebobinar, avanzar, ciclo). La escala de fábrica es la de una "
                             "Mackie Control estándar; si la de tu controladora no coincide, calíbrala."),
                          juce::dontSendNotification);

            load();
            startTimerHz (2);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            title.setBounds (r.removeFromTop (24));
            r.removeFromTop (6);

            auto row = [&r] (juce::Label& l, juce::Component& c)
            {
                auto line = r.removeFromTop (28);
                l.setBounds (line.removeFromLeft (220));
                c.setBounds (line.removeFromLeft (360).reduced (0, 2));
                r.removeFromTop (4);
            };

            row (protocolLabel, protocol);
            row (inLabel, in);
            row (outLabel, out);
            row (extInLabel, extIn);
            row (extOutLabel, extOut);
            {
                auto line = r.removeFromTop (28);
                rescan.setBounds (line.removeFromLeft (220).reduced (0, 2));
                line.removeFromLeft (8);
                reconnectButton.setBounds (line.removeFromLeft (140).reduced (0, 2));
            }
            r.removeFromTop (4);
            {
                auto line = r.removeFromTop (28);
                zeroLabel.setBounds (line.removeFromLeft (220));
                zeroValue.setBounds (line.removeFromLeft (130));
                calibrate.setBounds (line.removeFromLeft (180).reduced (0, 2));
                line.removeFromLeft (8);
                resetZero.setBounds (line.removeFromLeft (110).reduced (0, 2));
            }
            r.removeFromTop (4);
            {
                auto line = r.removeFromTop (28);
                logToggle.setBounds (line.removeFromLeft (360));
                line.removeFromLeft (8);
                openLog.setBounds (line.removeFromLeft (140).reduced (0, 2));
                line.removeFromLeft (8);
                helpButton.setBounds (line.removeFromLeft (110).reduced (0, 2));
            }
            r.removeFromTop (8);
            status.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            help.setBounds (r.removeFromTop (120));
        }

    private:
        static juce::String controllerHelp()
        {
            return T ("Superficie con Mackie Control o HUI: ponla en ese modo, conéctala y elige aquí el mismo protocolo y sus puertos "
                      "MIDI. Si tiene más de 8 faders, el segundo grupo de puertos va en «Extensor XT».\n\n"
                      "Escala del fader (Mackie): el asistente pide primero el fader arriba del todo y después cada marca de su "
                      "escala. Las marcas que no tenga, o a las que el fader no llegue, se saltan: Studio toma como tope el máximo "
                      "real del fader.\n\n"
                      "Superficies Avid / Euphonix con EuControl: Studio no usa EUCON. EuControl puede emular Mackie Control "
                      "(menú del icono, «MIDI Setup...»), pero cambiar esa configuración puede interferir con EUCON y dejar a "
                      "Pro Tools, Nuendo u otros programas sin reconocer la superficie. No lo recomendamos en un equipo que "
                      "trabaje con EUCON; si lo pruebas, apunta antes la configuración para poder deshacerla.");
        }

        void fill (juce::ComboBox& box, const juce::StringArray& names, const juce::String& current, bool optional)
        {
            box.clear (juce::dontSendNotification);
            box.addItem (optional ? T ("(sin extensor)") : T ("(ninguno)"), 1);

            for (int i = 0; i < names.size(); ++i)
                box.addItem (names[i], i + 2);

            if (current.isNotEmpty() && ! names.contains (current))
                box.addItem (current + T (" (no conectado)"), names.size() + 2);

            const int idx = names.indexOf (current);
            box.setSelectedId (current.isEmpty() ? 1 : idx >= 0 ? idx + 2 : names.size() + 2, juce::dontSendNotification);
        }

        static juce::String chosen (const juce::ComboBox& box)
        {
            if (box.getSelectedId() <= 1)
                return {};

            return box.getText().upToLastOccurrenceOf (T (" (no conectado)"), false, false);
        }

        void load()
        {
            loading = true;
            auto& engine = ctx.studio.getEngine();
            auto s = Controllers::load (engine);
            protocol.setSelectedId (s.protocol == Controllers::Protocol::mcu ? 2 : s.protocol == Controllers::Protocol::hui ? 3 : 1,
                                    juce::dontSendNotification);
            const auto ins = Controllers::midiInputs (engine), outs = Controllers::midiOutputs (engine);
            fill (in, ins, s.input, false);
            fill (out, outs, s.output, false);
            fill (extIn, ins, s.extInput, true);
            fill (extOut, outs, s.extOutput, true);
            loading = false;
            updateVisibility();
            timerCallback();
        }

        void updateVisibility()
        {
            const bool any = protocol.getSelectedId() > 1, mcu = protocol.getSelectedId() == 2;

            for (auto* c : std::initializer_list<juce::Component*> { &in, &out, &inLabel, &outLabel })
                c->setEnabled (any);

            for (auto* c : std::initializer_list<juce::Component*> { &extIn, &extOut, &extInLabel, &extOutLabel, &zeroLabel, &zeroValue, &calibrate, &resetZero })
                c->setVisible (mcu);
        }

        void applyChoice()
        {
            Controllers::Settings s;
            const int p = protocol.getSelectedId();
            s.protocol = p == 2 ? Controllers::Protocol::mcu : p == 3 ? Controllers::Protocol::hui : Controllers::Protocol::none;
            s.input = chosen (in);
            s.output = chosen (out);
            s.extInput = chosen (extIn);
            s.extOutput = chosen (extOut);
            Controllers::apply (ctx.studio.getEngine(), s);
            updateVisibility();
            timerCallback();
        }

        void timerCallback() override
        {
            auto& engine = ctx.studio.getEngine();
            auto s = Controllers::load (engine);
            juce::String text;

            if (s.protocol == Controllers::Protocol::none)
                text = T ("Sin controladora.");
            else if (s.input.isEmpty())
                text = T ("Elige la entrada MIDI de la controladora.");
            else if (! Controllers::midiInputs (engine).contains (s.input))
                text = T ("El puerto «") + s.input + T ("» no está conectado. Enciende la controladora y pulsa «Buscar puertos de nuevo».");
            else if (s.output.isEmpty())
                text = T ("Activa: ") + Controllers::protocolName (s.protocol) + T (". Sin salida MIDI los faders motorizados y las luces no se mueven.");
            else
                text = T ("Activa: ") + Controllers::protocolName (s.protocol) + T (" por «") + s.input + T ("».");

            status.setText (text, juce::dontSendNotification);
            zeroValue.setText (Controllers::hasFaderCurve() ? T ("Calibrada") : T ("De fábrica"), juce::dontSendNotification);
        }

        AppContext& ctx;
        bool loading = false;
        juce::Label title, protocolLabel, inLabel, outLabel, extInLabel, extOutLabel, status, help;
        juce::ComboBox protocol, in, out, extIn, extOut;
        juce::TextButton rescan, reconnectButton, openLog, calibrate, resetZero, helpButton;
        juce::Label zeroLabel, zeroValue;
        juce::ToggleButton logToggle;
    };

    class ShortcutsTab : public juce::Component
    {
    public:
        ShortcutsTab (AppContext& c, std::function<void()> changed) : ctx (c), onChanged (std::move (changed))
        {
            label.setText (T ("Perfil de atajos de teclado"), juce::dontSendNotification);
            addAndMakeVisible (label);

            auto ids = Shortcuts::getProfileIds();

            for (int i = 0; i < ids.size(); ++i)
                profile.addItem (T ("Estilo ") + Shortcuts::getProfileName (ids[i]), i + 1);

            profile.setSelectedItemIndex (juce::jmax (0, ids.indexOf (Dialogs::getShortcutProfile (ctx.studio.getEngine()))),
                                          juce::dontSendNotification);
            profile.onChange = [this, ids]
            {
                Dialogs::setShortcutProfile (ctx.studio.getEngine(), ids[profile.getSelectedItemIndex()]);

                if (onChanged)
                    onChanged();

                refresh();
            };
            addAndMakeVisible (profile);

            table.setMultiLine (true);
            table.setReadOnly (true);
            table.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
            addAndMakeVisible (table);
            refresh();
        }

        void refresh()
        {
            table.setText (Shortcuts::describeProfile (ctx.commands, Dialogs::getShortcutProfile (ctx.studio.getEngine())));
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto top = r.removeFromTop (30);
            label.setBounds (top.removeFromLeft (220));
            profile.setBounds (top.removeFromLeft (260));
            r.removeFromTop (10);
            table.setBounds (r);
        }

        AppContext& ctx;
        std::function<void()> onChanged;
        juce::Label label;
        juce::ComboBox profile;
        juce::TextEditor table;
    };

    class SettingsComponent : public juce::Component
    {
    public:
        SettingsComponent (AppContext& c, Dialogs::SettingsTab tab, std::function<void()> shortcutsChanged)
        {
            auto& pm = c.studio.getEngine().getPluginManager();
            auto prefs = c.studio.getEngine().getPropertyStorage().getAppPrefsFolder();
            auto bg = juce::Colour (0xff1b1e23);

            tabs.addTab ("Audio", bg, new AudioTab (c), true);
            tabs.addTab ("Plugins", bg, new juce::PluginListComponent (pm.pluginFormatManager, pm.knownPluginList,
                                                                       prefs.getChildFile ("PluginsQueFallan.txt"),
                                                                       &c.studio.getEngine().getPropertyStorage().getPropertiesFile(),
                                                                       true), true);
            tabs.addTab ("Atajos", bg, new ShortcutsTab (c, std::move (shortcutsChanged)), true);
            tabs.addTab ("Controladoras", bg, new ControllersTab (c), true);
            tabs.setCurrentTabIndex ((int) tab);
            addAndMakeVisible (tabs);
            setSize (760, 640);
        }

        void resized() override { tabs.setBounds (getLocalBounds()); }

        juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    };

    //==========================================================================
    //  Exportar
    //==========================================================================
    class ExportComponent : public juce::Component
    {
    public:
        explicit ExportComponent (AppContext& c) : ctx (c)
        {
            auto e = ctx.edit();
            jassert (e != nullptr);

            auto folder = e->editFileRetriever().getParentDirectory().getChildFile ("Exportaciones");
            destination = folder.getChildFile (ctx.studio.getSessionName() + ".wav");

            addLabel (destLabel, "Archivo");
            destValue.setText (destination.getFullPathName(), juce::dontSendNotification);
            destValue.setColour (juce::Label::textColourId, txui::text);
            addAndMakeVisible (destValue);
            chooseButton.onClick = [this] { chooseDestination(); };
            addAndMakeVisible (chooseButton);

            addLabel (formatLabel, "Formato");
            format.addItem ("WAV 24 bits", 24);
            format.addItem (T ("WAV 16 bits (con dither)"), 16);
            format.setSelectedId (24, juce::dontSendNotification);
            HelpCatalog::tag (format, "export.dither");
            addAndMakeVisible (format);

            addLabel (rateLabel, "Frecuencia");
            rate.addItem ("44,1 kHz", 44100);
            rate.addItem ("48 kHz", 48000);
            rate.setSelectedId (48000, juce::dontSendNotification);
            addAndMakeVisible (rate);

            normalise.setButtonText (T ("Normalizar a sonoridad"));
            normalise.setToggleState (true, juce::dontSendNotification);
            normalise.onClick = [this] { updateEnablement(); };
            HelpCatalog::tag (normalise, "export.loudness");
            addAndMakeVisible (normalise);

            addLabel (presetLabel, "Norma");
            preset.addItem (T ("Emisión TV, EBU R128 (-23 LUFS / -1 dBTP)"), 1);
            preset.addItem (T ("Podcast / locución (-16 LUFS / -1 dBTP)"), 2);
            preset.addItem (T ("Música en plataformas (-14 LUFS / -1 dBTP)"), 3);
            preset.addItem ("Personalizada", 4);
            preset.onChange = [this] { applyPreset(); };
            addAndMakeVisible (preset);

            addLabel (targetLabel, "Objetivo (LUFS)");
            addLabel (tpLabel, "Techo (dBTP)");
            HelpCatalog::tag (tp, "export.truepeak");

            for (auto* ed : { &target, &tp })
            {
                ed->setInputRestrictions (6, "-0123456789.,");
                ed->onTextChange = [this] { preset.setSelectedId (4, juce::dontSendNotification); };
                addAndMakeVisible (ed);
            }

            target.setText (juce::String (Templates::getLoudnessTarget (*e), 1), juce::dontSendNotification);
            tp.setText (juce::String (Templates::getTruePeakCeiling (*e), 1), juce::dontSendNotification);
            const float tgt = Templates::getLoudnessTarget (*e);
            preset.setSelectedId (tgt <= -22.5f ? 1 : tgt <= -15.5f ? 2 : tgt <= -13.5f ? 3 : 4, juce::dontSendNotification);

            exportButton.onClick = [this] { runExport(); };
            addAndMakeVisible (exportButton);
            revealButton.onClick = [this] { destination.revealToUser(); };
            revealButton.setEnabled (false);
            addAndMakeVisible (revealButton);

            report.setMultiLine (true);
            report.setReadOnly (true);
            report.setFont (juce::FontOptions (14.0f));
            report.setText (T ("Se exporta la mezcla completa del master, desde el inicio hasta el final del último clip."));
            addAndMakeVisible (report);

            HelpCatalog::tag (*this, "export.mix");
            updateEnablement();
            setSize (620, 470);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            auto row = [&r] { auto l = r.removeFromTop (30); r.removeFromTop (6); return l; };

            auto l = row();
            destLabel.setBounds (l.removeFromLeft (130));
            chooseButton.setBounds (l.removeFromRight (100));
            destValue.setBounds (l);
            l = row(); formatLabel.setBounds (l.removeFromLeft (130)); format.setBounds (l.removeFromLeft (240));
            l = row(); rateLabel.setBounds (l.removeFromLeft (130)); rate.setBounds (l.removeFromLeft (240));
            r.removeFromTop (6);
            normalise.setBounds (row());
            l = row(); presetLabel.setBounds (l.removeFromLeft (130)); preset.setBounds (l);
            l = row(); targetLabel.setBounds (l.removeFromLeft (130)); target.setBounds (l.removeFromLeft (80));
            l.removeFromLeft (30); tpLabel.setBounds (l.removeFromLeft (110)); tp.setBounds (l.removeFromLeft (80));

            auto buttons = r.removeFromBottom (36);
            exportButton.setBounds (buttons.removeFromRight (140));
            buttons.removeFromRight (10);
            revealButton.setBounds (buttons.removeFromRight (160));
            r.removeFromBottom (10);
            report.setBounds (r);
        }

    private:
        void addLabel (juce::Label& l, const juce::String& text)
        {
            l.setText (text, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, txui::dim);
            addAndMakeVisible (l);
        }

        void updateEnablement()
        {
            const bool on = normalise.getToggleState();

            for (auto* c : std::initializer_list<juce::Component*> { &preset, &target, &tp })
                c->setEnabled (on);
        }

        void applyPreset()
        {
            switch (preset.getSelectedId())
            {
                case 1: target.setText ("-23.0", false); break;
                case 2: target.setText ("-16.0", false); break;
                case 3: target.setText ("-14.0", false); break;
                default: return;
            }

            tp.setText ("-1.0", false);
        }

        void chooseDestination()
        {
            auto chooser = std::make_shared<juce::FileChooser> (T ("Exportar mezcla"), destination, "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, chooser] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();

                                      if (f != juce::File())
                                      {
                                          destination = f.withFileExtension ("wav");
                                          destValue.setText (destination.getFullPathName(), juce::dontSendNotification);
                                      }
                                  });
        }

        void runExport()
        {
            auto e = ctx.edit();

            if (e == nullptr)
                return;

            LoudnessExport::Settings s;
            s.destination = destination;
            s.bitDepth = format.getSelectedId();
            s.sampleRate = (double) rate.getSelectedId();
            s.normaliseLoudness = normalise.getToggleState();
            s.targetLufs = target.getText().replace (",", ".").getFloatValue();
            s.truePeakCeiling = tp.getText().replace (",", ".").getFloatValue();

            if (s.normaliseLoudness)
                Templates::setLoudnessTarget (*e, s.targetLufs, s.truePeakCeiling, preset.getText());

            auto res = LoudnessExport::exportMix (*e, s);

            if (! res.ok)
            {
                report.setText (T ("No se ha podido exportar: ") + res.error);
                return;
            }

            juce::String t;
            t << T ("Exportado: ") << destination.getFileName() << "  (" << Fmt::minSec (res.lengthSeconds) << ")\n\n"
              << T ("Mezcla original:   ") << juce::String (res.sourceLufs, 1) << " LUFS   /   "
              << juce::String (res.sourceTruePeak, 1) << " dBTP\n";

            if (s.normaliseLoudness)
            {
                t << T ("Ganancia aplicada: ") << Fmt::db (res.appliedGainDb) << " dB";

                if (res.limitedByTruePeak)
                    t << T ("  (limitada por el techo de pico real: la mezcla tiene demasiados picos para llegar al objetivo; "
                            "usa un limitador en el master)");

                t << "\n";
            }

            t << T ("Archivo final:     ") << juce::String (res.finalLufs, 1) << " LUFS   /   "
              << juce::String (res.finalTruePeak, 1) << " dBTP\n\n";

            if (s.normaliseLoudness)
            {
                const bool okLoud = std::abs (res.finalLufs - s.targetLufs) <= 1.0f;
                const bool okPeak = res.finalTruePeak <= s.truePeakCeiling + 0.05f;
                t << (okLoud ? T ("✔ Sonoridad dentro de la tolerancia (±1 LU)") : T ("✘ Sonoridad fuera de la tolerancia (±1 LU)")) << "\n"
                  << (okPeak ? T ("✔ Pico real por debajo del techo") : T ("✘ El pico real supera el techo")) << "\n";
            }

            report.setText (t);
            revealButton.setEnabled (true);
        }

        AppContext& ctx;
        juce::File destination;
        juce::Label destLabel, destValue, formatLabel, rateLabel, presetLabel, targetLabel, tpLabel;
        juce::TextButton chooseButton { T ("Cambiar…") }, exportButton { "Exportar" },
                         revealButton { T ("Mostrar en carpeta") };
        juce::ComboBox format, rate, preset;
        juce::ToggleButton normalise;
        juce::TextEditor target, tp, report;
    };

    //==========================================================================
    // Lista de marcadores (como Memory Locations de Pro Tools). Ventana no modal: se puede seguir
    // editando con ella abierta. Lee la sesion en cada refresco, asi que sobrevive a cerrarla.
    class MarkerList : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        explicit MarkerList (AppContext& c) : ctx (c)
        {
            list.setModel (this);
            list.setRowHeight (26);
            list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
            addAndMakeVisible (list);

            for (auto* b : { &addButton, &gotoButton, &renameButton, &moveButton, &deleteButton })
                addAndMakeVisible (b);

            addButton.onClick = [this]
            {
                if (auto e = ctx.edit())
                {
                    e->getUndoManager().beginNewTransaction (T ("Nuevo marcador"));
                    Markers::add (*e, e->getTransport().getPosition().inSeconds());
                }
            };
            gotoButton.onClick = [this] { if (auto m = selected()) m->edit.getTransport().setPosition (m->getPosition().getStart()); };
            renameButton.onClick = [this] { if (auto m = selected()) ask (*m, false); };
            moveButton.onClick = [this] { if (auto m = selected()) ask (*m, true); };
            deleteButton.onClick = [this]
            {
                if (auto m = selected())
                {
                    m->edit.getUndoManager().beginNewTransaction (T ("Eliminar marcador"));
                    Markers::remove (*m);
                }
            };

            setSize (460, 380);
            startTimerHz (5);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto b = r.removeFromBottom (32);
            const int w = (b.getWidth() - 4 * 6) / 5;
            for (auto* btn : { &addButton, &gotoButton, &renameButton, &moveButton, &deleteButton })
            {
                btn->setBounds (b.removeFromLeft (w));
                b.removeFromLeft (6);
            }
            r.removeFromBottom (8);
            list.setBounds (r);
        }

    private:
        int getNumRows() override { return markers.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
        {
            auto e = ctx.edit();
            if (e == nullptr || ! juce::isPositiveAndBelow (row, markers.size())) return;
            auto m = markers[row];

            if (sel) g.fillAll (txui::accent.withAlpha (0.2f));
            g.setColour (txui::warm);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));
            g.drawText (SessionTc::format (*e, Markers::timeOf (*m)), 8, 0, 130, h, juce::Justification::centredLeft);
            g.setColour (txui::text);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (m->getName(), 146, 0, w - 150, h, juce::Justification::centredLeft, true);
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            if (juce::isPositiveAndBelow (row, markers.size()))
                markers[row]->edit.getTransport().setPosition (markers[row]->getPosition().getStart());
        }

        void timerCallback() override
        {
            juce::Array<te::MarkerClip*> now;
            juce::String sig;
            if (auto e = ctx.edit())
                for (auto m : Markers::getAll (*e))
                {
                    now.add (m);
                    sig << m->itemID.toString() << m->getName() << Markers::timeOf (*m) << ";";
                }

            if (sig != signature)
            {
                signature = sig;
                markers.clear();
                for (auto m : now) markers.add (m);
                list.updateContent();
                list.repaint();
            }
        }

        te::MarkerClip* selected() const
        {
            const auto row = list.getSelectedRow();
            return juce::isPositiveAndBelow (row, markers.size()) ? markers[row].get() : nullptr;
        }

        void ask (te::MarkerClip& mk, bool tc)
        {
            auto* w = new juce::AlertWindow (tc ? T ("Mover marcador a un TC") : T ("Renombrar marcador"), mk.getName(),
                                             juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("v", tc ? SessionTc::format (mk.edit, Markers::timeOf (mk)) : mk.getName(), tc ? "TC" : T ("Nombre"));
            w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->setLookAndFeel (&ctx.lnf);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, tc, m = Markers::Ptr (&mk)] (int r)
            {
                if (r != 1) return;
                const auto v = w->getTextEditorContents ("v");
                juce::String error;

                if (! tc)
                {
                    m->edit.getUndoManager().beginNewTransaction (T ("Renombrar marcador"));
                    Markers::rename (*m, v);
                }
                else if (auto t = SessionTc::parse (m->edit, v, error))
                {
                    m->edit.getUndoManager().beginNewTransaction (T ("Mover marcador"));
                    Markers::move (*m, *t);
                }
                else
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Mover marcador"), error);
            }), true);
        }

        AppContext& ctx;
        juce::ListBox list;
        juce::ReferenceCountedArray<te::MarkerClip> markers;
        juce::String signature = "-";
        juce::TextButton addButton { T ("Nuevo") }, gotoButton { T ("Ir") }, renameButton { T ("Renombrar") },
                         moveButton { T ("Mover a TC") }, deleteButton { T ("Eliminar") };
    };

    struct ToolWindow : juce::DocumentWindow, private juce::DeletedAtShutdown
    {
        ToolWindow (const juce::String& title, juce::Component* content, juce::LookAndFeel& lnf)
            : DocumentWindow (title, juce::Colour (0xff1b1e23), closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, true);
            setResizable (true, false);
            setLookAndFeel (&lnf);
            setAlwaysOnTop (true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        ~ToolWindow() override { setLookAndFeel (nullptr); }
        void closeButtonPressed() override { setVisible (false); }
    };

    /** Una fila por tipo de pista: cuantas y con que nombre. */
    class NewTracksComponent : public juce::Component
    {
    public:
        NewTracksComponent (AppContext& c, std::function<void (te::AudioTrack*)> f) : ctx (c), onCreated (std::move (f))
        {
            for (auto [l, text] : { std::pair (&typeTitle, "Tipo"), { &countTitle, "Pistas" }, { &nameTitle, "Nombre (opcional)" } })
            {
                l->setText (text, juce::dontSendNotification);
                l->setColour (juce::Label::textColourId, txui::dim);
                addAndMakeVisible (l);
            }

            for (int i = 0; i < NewTracks::numTypes; ++i)
            {
                auto& r = *rows.emplace_back (std::make_unique<Row>());
                r.type.setText (NewTracks::typeName ((NewTracks::Type) i), juce::dontSendNotification);
                r.count.setSliderStyle (juce::Slider::IncDecButtons);
                r.count.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 24);
                r.count.setRange (0.0, 64.0, 1.0);
                r.count.onValueChange = [this] { update(); };
                addAndMakeVisible (r.type);
                addAndMakeVisible (r.count);
                addAndMakeVisible (r.name);
            }

            ok.onClick = [this] { create(); };
            cancel.onClick = [this] { close(); };
            addAndMakeVisible (ok);
            addAndMakeVisible (cancel);
            setSize (520, 44 + 34 * NewTracks::numTypes + 52);
            update();
        }

        void paint (juce::Graphics& g) override     { g.fillAll (juce::Colour (0xff1b1e23)); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 10);
            auto place = [] (juce::Rectangle<int> line, juce::Component& a, juce::Component& b, juce::Component& c)
            {
                a.setBounds (line.removeFromLeft (120));
                b.setBounds (line.removeFromLeft (110).reduced (0, 3));
                line.removeFromLeft (12);
                c.setBounds (line.reduced (0, 3));
            };
            place (r.removeFromTop (28), typeTitle, countTitle, nameTitle);
            for (auto& row : rows) place (r.removeFromTop (34), row->type, row->count, row->name);
            auto buttons = r.removeFromBottom (32);
            cancel.setBounds (buttons.removeFromRight (110).reduced (2));
            ok.setBounds (buttons.removeFromRight (150).reduced (2));
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k != juce::KeyPress::returnKey || ! ok.isEnabled()) return false;
            create();
            return true;
        }

    private:
        struct Row { juce::Label type; juce::Slider count; juce::TextEditor name; };

        int total() const
        {
            int n = 0;
            for (auto& r : rows) n += (int) r->count.getValue();
            return n;
        }

        void update()
        {
            const int n = total();
            ok.setButtonText (n == 0 ? juce::String ("Crear") : n == 1 ? juce::String ("Crear 1 pista") : "Crear " + juce::String (n) + " pistas");
            ok.setEnabled (n > 0);
        }

        void create()
        {
            auto e = ctx.edit();

            if (e == nullptr)
                return close();

            std::vector<NewTracks::Request> list;
            for (int i = 0; i < NewTracks::numTypes; ++i)
                list.push_back ({ (NewTracks::Type) i, (int) rows[(size_t) i]->count.getValue(), rows[(size_t) i]->name.getText() });

            e->getUndoManager().beginNewTransaction ("Nuevas pistas");
            const int wanted = total();
            const auto made = NewTracks::create (*e, list);

            if (onCreated && ! made.isEmpty())
                onCreated (made.getFirst());

            if (made.size() < wanted)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nuevas pistas",
                    T ("Se han creado ") + juce::String (made.size()) + " de " + juce::String (wanted) + T (": se ha llegado al máximo de pistas de efectos."));

            close();
        }

        void close()
        {
            if (auto w = findParentComponentOfClass<juce::DialogWindow>())
                w->exitModalState (0);
        }

        AppContext& ctx;
        std::function<void (te::AudioTrack*)> onCreated;
        juce::Label typeTitle, countTitle, nameTitle;
        std::vector<std::unique_ptr<Row>> rows;
        juce::TextButton ok, cancel { "Cancelar" };
    };

    void launch (juce::Component* content, const juce::String& title, juce::LookAndFeel& lnf)
    {
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = title;
        o.content.setOwned (content);
        o.dialogBackgroundColour = juce::Colour (0xff1b1e23);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;

        if (auto w = o.launchAsync())
            w->setLookAndFeel (&lnf);
    }
}

namespace Dialogs
{
    juce::String getShortcutProfile (te::Engine& e)
    {
        return e.getPropertyStorage().getPropertiesFile().getValue (profileKey, "protools");
    }

    void setShortcutProfile (te::Engine& e, const juce::String& id)
    {
        e.getPropertyStorage().getPropertiesFile().setValue (profileKey, id);
    }

    void showSettings (AppContext& ctx, SettingsTab tab, std::function<void()> onProfileChanged)
    {
        launch (new SettingsComponent (ctx, tab, std::move (onProfileChanged)), T ("Ajustes"), ctx.lnf);
    }

    void showExport (AppContext& ctx)
    {
        if (ctx.edit() == nullptr)
            return;

        ctx.edit()->getTransport().stop (false, false);
        launch (new ExportComponent (ctx), T ("Exportar mezcla"), ctx.lnf);
    }

    void showShortcuts (AppContext& ctx, const juce::String& profileId)
    {
        auto ed = new juce::TextEditor();
        ed->setMultiLine (true);
        ed->setReadOnly (true);
        ed->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
        ed->setText (Shortcuts::describeProfile (ctx.commands, profileId));
        ed->setSize (560, 520);
        launch (ed, T ("Atajos de teclado"), ctx.lnf);
    }

    void showNewTracks (AppContext& ctx, std::function<void (te::AudioTrack*)> onCreated)
    {
        if (ctx.edit() != nullptr)
            launch (new NewTracksComponent (ctx, std::move (onCreated)), "Nuevas pistas", ctx.lnf);
    }

    void showMarkers (AppContext& ctx)
    {
        static juce::Component::SafePointer<ToolWindow> window;   // una sola; se borra al salir (DeletedAtShutdown)

        if (window == nullptr)
            window = new ToolWindow (T ("Marcadores"), new MarkerList (ctx), ctx.lnf);

        window->setVisible (true);
        window->toFront (true);
    }

    void showSessionTimecode (AppContext& ctx)
    {
        auto e = ctx.edit();
        if (e == nullptr) return;

        auto* w = new juce::AlertWindow (T ("Timecode de la sesión"),
            T ("La línea de tiempo empieza en el TC de inicio. Actual: ") + T (SessionTc::rate (*e).name)
            + T (", inicio ") + SessionTc::startText (*e) + ".",
            juce::MessageBoxIconType::NoIcon);

        juce::StringArray names;
        int current = 0;
        for (size_t i = 0; i < tc::rates().size(); ++i)
        {
            names.add (T (tc::rates()[i].name));
            if (&tc::rates()[i] == &SessionTc::rate (*e)) current = (int) i;
        }

        w->addComboBox ("fps", names, T ("Frecuencia (fps)"));
        w->getComboBoxComponent ("fps")->setSelectedItemIndex (current, juce::dontSendNotification);
        w->addTextEditor ("start", SessionTc::startText (*e), T ("Inicio (TC)"));
        w->addComboBox ("keep", { T ("Mantener cada clip en su TC"), T ("Mantener los clips en su sitio (cambia su TC)") },
                        T ("Si cambia el inicio"));
        w->addButton (T ("Aplicar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->setLookAndFeel (&ctx.lnf);

        w->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, w] (int result)
        {
            auto ed = ctx.edit();
            if (result != 1 || ed == nullptr) return;

            const auto idx = w->getComboBoxComponent ("fps")->getSelectedItemIndex();
            const auto& rate = juce::isPositiveAndBelow (idx, (int) tc::rates().size()) ? tc::rates()[(size_t) idx] : tc::defaultRate();
            const auto text = w->getTextEditorContents ("start").trim();
            const auto start = tc::parse (text.toStdString(), rate);

            if (! start)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Timecode de la sesión"),
                    T ("«") + text + T ("» no es un timecode válido a ") + T (rate.name) + T (". No se ha cambiado nada."));
                return;
            }

            const bool keep = w->getComboBoxComponent ("keep")->getSelectedItemIndex() == 0;
            const auto r = SessionTc::change (*ed, rate, *start, keep);

            if (r.failed())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Timecode de la sesión"),
                                                        r.getErrorMessage());
        }), true);
    }

    void showAbout (AppContext& ctx)
    {
        juce::String s;
        s << TXSTUDIO_PRODUCT_NAME << "  " << TXSTUDIO_VERSION << "\n"
          << T ("DAW gratuito de TxSound.\n\n")
          << T ("Motor: Tracktion Engine (GPLv3) sobre JUCE.\n")
          << T ("Software libre bajo GPLv3: su código fuente está disponible.\n")
          << T ("Los plugins TxSound se distribuyen por separado.\n\n")
          << "VST es una marca de Steinberg Media Technologies GmbH.";
        juce::ignoreUnused (ctx);
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, T ("Acerca de"), s);
    }
}

} // namespace txs
