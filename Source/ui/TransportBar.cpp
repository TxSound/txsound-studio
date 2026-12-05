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

    startTimerHz (25);
}

void TransportBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &counter)
        showBars = ! showBars;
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
    clickButton.setBounds (r.removeFromLeft (100).reduced (2, 8));
    r.removeFromLeft (16);

    auto counterArea = r.removeFromLeft (230);
    counter.setBounds (counterArea.removeFromTop (34));
    counterSub.setBounds (counterArea);

    r.removeFromLeft (12);
    tempoLabel.setBounds (r.removeFromLeft (54));
    tempoValue.setBounds (r.removeFromLeft (70).reduced (0, 10));
    sigLabel.setBounds (r.removeFromLeft (60));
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

    auto& tc = e->getTransport();
    const auto pos = tc.getPosition();

    const auto bars = Fmt::barsBeats (*e, pos);
    const auto secs = Fmt::minSec (pos.inSeconds());
    counter.setText (showBars ? bars : secs, juce::dontSendNotification);
    counterSub.setText (showBars ? secs : bars, juce::dontSendNotification);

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
