#include "TransportBar.h"

namespace txs
{

TransportBar::TransportBar (AppContext& c) : ctx (c)
{
    for (auto* b : { &rtzButton, &playButton, &stopButton, &recordButton, &loopButton, &clickButton,
                     &editViewButton, &mixViewButton })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }

    rtzButton.onClick    = [this] { invoke (Cmd::returnToStart); };
    playButton.onClick   = [this] { invoke (Cmd::playStop); };
    stopButton.onClick   = [this] { if (auto e = ctx.edit()) e->getTransport().stop (false, false); };
    recordButton.onClick = [this] { invoke (Cmd::record); };
    loopButton.onClick   = [this] { invoke (Cmd::toggleLoop); };
    clickButton.onClick  = [this] { invoke (Cmd::toggleClick); };

    editViewButton.setClickingTogglesState (false);
    mixViewButton.setClickingTogglesState (false);
    editViewButton.onClick = [this] { if (onViewChange) onViewChange (false); };
    mixViewButton.onClick  = [this] { if (onViewChange) onViewChange (true); };
    setMixerShown (false);

    HelpCatalog::tag (rtzButton, "transport.rtz");
    HelpCatalog::tag (playButton, "transport.play");
    HelpCatalog::tag (stopButton, "transport.play");
    HelpCatalog::tag (recordButton, "transport.record");
    HelpCatalog::tag (loopButton, "transport.loop");
    HelpCatalog::tag (clickButton, "transport.click");
    HelpCatalog::tag (editViewButton, "view.edit");
    HelpCatalog::tag (mixViewButton, "view.mix");
    HelpCatalog::tag (counter, "transport.counter");
    HelpCatalog::tag (tempoValue, "transport.tempo");

    recordButton.setColour (juce::TextButton::textColourOffId, txui::hot);

    for (auto* l : { &counter, &counterSub, &tempoLabel, &tempoValue, &sigLabel })
        addAndMakeVisible (l);

    counter.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    counter.setJustificationType (juce::Justification::centred);
    counter.setColour (juce::Label::textColourId, txui::accent);
    counter.setInterceptsMouseClicks (true, false);
    counter.addMouseListener (this, false);

    // Clic: escribir un TC y llevar el cursor alli (como el contador principal de Pro Tools). Solo vale con Intro
    counter.setEditable (true, true, true);
    counter.setMouseCursor (juce::MouseCursor::IBeamCursor);
    counter.setTooltip (T ("Clic para escribir a dónde ir"));
    counter.onEditorShow = [this]
    {
        if (auto ed = counter.getCurrentTextEditor())
            if (auto e = ctx.edit())
            {
                const double t = e->getTransport().getPosition().inSeconds();
                ed->setText (SessionTc::display (*e) == SessionTc::Display::minSec ? Fmt::minSec (t) : SessionTc::format (*e, t), false);
                ed->selectAll();
                ed->setJustification (juce::Justification::centred);
            }
    };
    counter.onTextChange = [this]
    {
        auto e = ctx.edit();
        if (e == nullptr) return;

        juce::String error;
        if (auto t = SessionTc::display (*e) == SessionTc::Display::minSec ? SessionTc::parseMinSec (counter.getText(), error)
                                                                          : SessionTc::parse (*e, counter.getText(), error))
            e->getTransport().setPosition (te::TimePosition::fromSeconds (*t));
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Ir a un TC"), error);
    };

    counterSub.setInterceptsMouseClicks (true, false);
    counterSub.addMouseListener (this, false);
    counterSub.setJustificationType (juce::Justification::centred);
    counterSub.setColour (juce::Label::textColourId, txui::dim);
    counterSub.setFont (juce::FontOptions (12.0f));

    tempoLabel.setText ("Tempo", juce::dontSendNotification);
    tempoLabel.setColour (juce::Label::textColourId, txui::dim);
    tempoLabel.setJustificationType (juce::Justification::centredRight);
    tempoValue.setEditable (false, true, false);
    tempoValue.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    tempoValue.setColour (juce::Label::textColourId, txui::text);
    tempoValue.onTextChange = [this]
    {
        if (auto e = ctx.edit())
            if (auto t = e->tempoSequence.getTempo (0))
                t->setBpm (juce::jlimit (30.0, 300.0, tempoValue.getText().getDoubleValue()));
    };
    sigLabel.setColour (juce::Label::textColourId, txui::dim);

    addChildComponent (talkButton);
    addChildComponent (connectButton);

    // Escucha: nivel y botones a mano (los inserts, en el mezclador)
    addAndMakeVisible (monitorLabel);
    monitorLabel.setText (T ("Escucha"), juce::dontSendNotification);
    monitorLabel.setColour (juce::Label::textColourId, txui::dim);
    monitorLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (monitorButtons);
    addAndMakeVisible (monitorLevel);
    monitorLevel.setSliderStyle (juce::Slider::LinearBar);
    monitorLevel.setRange (Monitor::minDb, Monitor::maxDb, 0.1);
    monitorLevel.setSkewFactorFromMidPoint (-15.0);
    monitorLevel.setDoubleClickReturnValue (true, 0.0);
    monitorLevel.setWantsKeyboardFocus (false);
    monitorLevel.setColour (juce::Slider::trackColourId, txui::warm.withAlpha (0.45f));
    monitorLevel.textFromValueFunction = [] (double v) { return (v <= Monitor::minDb ? T ("-∞") : Fmt::db ((float) v)) + " dB"; };
    HelpCatalog::tag (monitorLevel, "monitor.level");
    monitorLevel.onValueChange = [this]
    {
        auto s = Monitor::get();
        s.levelDb = (float) monitorLevel.getValue();
        Monitor::set (ctx.studio.getEngine(), s);
    };

    startTimerHz (25);
}

void TransportBar::mouseDown (const juce::MouseEvent& m)
{
    if (m.eventComponent != &counter && m.eventComponent != &counterSub)
        return;

    if (m.mods.isPopupMenu())
        return showCounterMenu();

    // Clic en la linea pequena: pasa al formato siguiente (TC -> compases -> min:seg)
    if (m.eventComponent == &counterSub)
        if (auto e = ctx.edit())
        {
            const auto d = SessionTc::display (*e);
            SessionTc::setDisplay (*e, d == SessionTc::Display::timecode ? SessionTc::Display::bars
                                     : d == SessionTc::Display::bars ? SessionTc::Display::minSec
                                     : SessionTc::Display::timecode);
        }
}

void TransportBar::editCounter()
{
    counter.showEditor();
}

void TransportBar::showCounterMenu()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    const auto d = SessionTc::display (*e);
    juce::PopupMenu m;
    m.addItem (T ("Ir a un TC…  (clic en el contador)"), [this] { editCounter(); });
    m.addSeparator();
    m.addItem (T ("Timecode (") + T (SessionTc::rate (*e).name) + ")", true, d == SessionTc::Display::timecode,
               [this] { if (auto ed = ctx.edit()) SessionTc::setDisplay (*ed, SessionTc::Display::timecode); });
    m.addItem (T ("Compases y tiempos"), true, d == SessionTc::Display::bars,
               [this] { if (auto ed = ctx.edit()) SessionTc::setDisplay (*ed, SessionTc::Display::bars); });
    m.addItem (T ("Minutos y segundos"), true, d == SessionTc::Display::minSec,
               [this] { if (auto ed = ctx.edit()) SessionTc::setDisplay (*ed, SessionTc::Display::minSec); });
    m.addSeparator();
    m.addItem (T ("Timecode de la sesión…"), [this] { invoke (Cmd::sessionTimecode); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (counter));
}

void TransportBar::invoke (juce::CommandID id)
{
    ctx.commands.invokeDirectly (id, true);
}

void TransportBar::setMixerShown (bool mixer)
{
    editViewButton.setToggleState (! mixer, juce::dontSendNotification);
    mixViewButton.setToggleState (mixer, juce::dontSendNotification);
}

void TransportBar::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (txui::panelTop, 0, 0, txui::panelBottom, 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (txui::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    auto counterArea = counter.getBounds().getUnion (counterSub.getBounds()).toFloat().expanded (4.0f, 2.0f);
    txui::drawWell (g, counterArea);
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (8, 6);

    auto views = r.removeFromRight (190);
    editViewButton.setBounds (views.removeFromLeft (92).reduced (2, 8));
    mixViewButton.setBounds (views.removeFromLeft (92).reduced (2, 8));

    for (auto* b : { &rtzButton, &playButton, &stopButton, &recordButton })
        b->setBounds (r.removeFromLeft (46).reduced (2, 8));

    r.removeFromLeft (8);
    loopButton.setBounds (r.removeFromLeft (70).reduced (2, 8));
    r.removeFromLeft (16);

    auto counterArea = r.removeFromLeft (230);
    counter.setBounds (counterArea.removeFromTop (34));
    counterSub.setBounds (counterArea);

    // «Hablar» no puede quedarse sin sitio: en una ventana estrecha cede el tempo, que vuelve al ensancharla
    const int needed = 940 + (talkButton.isVisible() ? TalkButton::width + 8 : 0) + (connectButton.isVisible() ? ConnectButton::width + 8 : 0);
    r.removeFromLeft (12);
    tempoLabel.setVisible (getWidth() >= needed + 60);
    tempoValue.setVisible (getWidth() >= needed);
    sigLabel.setVisible (tempoValue.isVisible());

    if (tempoLabel.isVisible())
        tempoLabel.setBounds (r.removeFromLeft (54));

    if (tempoValue.isVisible())
    {
        tempoValue.setBounds (r.removeFromLeft (70).reduced (0, 10));
        sigLabel.setBounds (r.removeFromLeft (44));
    }

    // Mas estrecha todavia, el metronomo: esta en el menu y tiene su tecla
    clickButton.setVisible (r.getWidth() >= 100 + (talkButton.isVisible() ? TalkButton::width + 8 : 0) + (connectButton.isVisible() ? ConnectButton::width + 8 : 0));
    if (clickButton.isVisible())
        clickButton.setBounds (r.removeFromLeft (100).reduced (2, 8));

    if (connectButton.isVisible())
    {
        r.removeFromLeft (8);
        connectButton.setBounds (r.removeFromLeft (ConnectButton::width).reduced (0, 8));
    }

    if (talkButton.isVisible())
    {
        r.removeFromLeft (8);
        talkButton.setBounds (r.removeFromLeft (TalkButton::width).reduced (0, 8));
    }

    // En una ventana estrecha, los de la escucha se quedan solo en el mezclador
    const bool room = r.getWidth() >= 260;
    monitorLabel.setVisible (room && r.getWidth() >= 320);
    monitorLevel.setVisible (room);
    monitorButtons.setVisible (room);

    if (room)
    {
        r.removeFromRight (16);
        monitorButtons.setBounds (r.removeFromRight (150).reduced (2, 8));
        monitorLevel.setBounds (r.removeFromRight (90).reduced (2, 8));
        monitorLabel.setBounds (r.removeFromRight (64));
    }
}

void TransportBar::timerCallback()
{
    auto e = ctx.edit();
    setEnabled (e != nullptr);

    if (e == nullptr)
    {
        counter.setText ({}, juce::dontSendNotification);
        counterSub.setText ({}, juce::dontSendNotification);
        return;
    }

    if (! monitorLevel.isMouseButtonDown())
        monitorLevel.setValue (Monitor::get().levelDb, juce::dontSendNotification);

    if (const bool talk = talkButton.refresh(), link = connectButton.refresh(); talk != talkButton.isVisible() || link != connectButton.isVisible())
    {
        talkButton.setVisible (talk);
        connectButton.setVisible (link);
        resized();
    }

    auto& tc = e->getTransport();
    const auto pos = tc.getPosition();

    const auto bars = Fmt::barsBeats (*e, pos);
    const auto secs = Fmt::minSec (pos.inSeconds());
    const auto tcText = SessionTc::format (*e, pos.inSeconds());
    const auto fps = T (SessionTc::rate (*e).name);
    juce::String main, sub;

    switch (SessionTc::display (*e))
    {
        case SessionTc::Display::timecode: main = tcText; sub = fps + "   " + secs; break;
        case SessionTc::Display::bars:     main = bars;   sub = "TC " + tcText;   break;
        case SessionTc::Display::minSec:   main = secs;   sub = "TC " + tcText;   break;
    }

    if (! counter.isBeingEdited())
        counter.setText (main, juce::dontSendNotification);
    counterSub.setText (sub, juce::dontSendNotification);

    playButton.setToggleState (tc.isPlaying(), juce::dontSendNotification);
    recordButton.setToggleState (tc.isRecording(), juce::dontSendNotification);
    loopButton.setToggleState (tc.looping.get(), juce::dontSendNotification);
    clickButton.setToggleState (e->clickTrackEnabled.get(), juce::dontSendNotification);

    if (! tempoValue.isBeingEdited())
        if (auto t = e->tempoSequence.getTempo (0))
            tempoValue.setText (juce::String (t->getBpm(), 1), juce::dontSendNotification);

    if (auto ts = e->tempoSequence.getTimeSig (0))
        sigLabel.setText (juce::String (ts->numerator.get()) + "/" + juce::String (ts->denominator.get()),
                          juce::dontSendNotification);
}

} // namespace txs
