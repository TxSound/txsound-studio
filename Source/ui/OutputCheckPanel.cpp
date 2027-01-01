#include "OutputCheckPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "engine/TrackHelpers.h"

namespace txs
{

OutputCheckPanel::OutputCheckPanel (AppContext& c) : ctx (c)
{
    intro.setText (T ("Mide lo que Studio manda a cada salida de la tarjeta y lo compara con la mezcla. Pon la sesión a sonar justo donde "
                      "se oye lo raro y pulsa «Comprobar». Tarda diez segundos y no cambia nada."), juce::dontSendNotification);
    intro.setFont (juce::FontOptions (13.0f));
    intro.setColour (juce::Label::textColourId, txui::dim);
    intro.setJustificationType (juce::Justification::topLeft);
    intro.setMinimumHorizontalScale (1.0f);
    result.setMultiLine (true);
    result.setReadOnly (true);
    result.setCaretVisible (false);
    result.setFont (juce::FontOptions (13.0f));
    go.setButtonText (T ("Comprobar"));
    MainKey::accept (go);
    go.onClick = [this] { start(); };
    open.setButtonText (T ("Abrir carpeta de registros"));
    open.onClick = [] { OutputCheck::folder().createDirectory(); OutputCheck::folder().revealToUser(); };
    for (auto* x : std::initializer_list<juce::Component*> { &intro, &result, &go, &open }) addAndMakeVisible (x);
    addChildComponent (bar);
    HelpCatalog::tag (*this, "settings.outputCheck");
    setSize (560, 440);
}

void OutputCheckPanel::paint (juce::Graphics& g)        { g.fillAll (juce::Colour (0xff1c2026)); }

void OutputCheckPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    intro.setBounds (r.removeFromTop (54));
    auto line = r.removeFromBottom (28);
    go.setBounds (line.removeFromLeft (130));
    line.removeFromLeft (8);
    open.setBounds (line.removeFromLeft (210));
    line.removeFromLeft (8);
    bar.setBounds (line);
    r.removeFromBottom (8);
    result.setBounds (r);
}

void OutputCheckPanel::start()
{
    auto* e = ctx.edit();
    if (e == nullptr) return result.setText (T ("No hay ninguna sesión abierta."));
    session = e;
    check = std::make_unique<OutputCheck> (*e);
    amount = 0.0;
    bar.setVisible (true);
    go.setEnabled (false);
    result.setText (T ("Escuchando…"));
    startTimer (100);
}

void OutputCheckPanel::timerCallback()
{
    if (check == nullptr) return stopTimer();
    if (ctx.edit() != session)
    {
        check.reset();
        bar.setVisible (false);
        go.setEnabled (true);
        return result.setText (T ("Se ha cerrado la sesión."));
    }

    amount = check->progress();
    const bool late = amount <= 0.0 && ++idle > 30;          // tres segundos sin que la tarjeta pida nada
    if (! check->isDone() && ! late) return;
    idle = 0;
    stopTimer();
    const auto r = check->finish();
    check.reset();
    const auto f = OutputCheck::save (r);
    result.setText (r.verdict.joinIntoString ("\n\n") + "\n\n" + r.text.fromFirstOccurrenceOf ("Salida: pico", true, false)
                     + (f != juce::File() ? T ("\nGuardado en ") + f.getFullPathName() : T ("\nNo se ha podido guardar el registro.")));
    result.moveCaretToTop (false);
    bar.setVisible (false);
    go.setEnabled (true);
}

void OutputCheckPanel::show (AppContext& c, juce::Component* near)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (new OutputCheckPanel (c)), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Comprobar salidas");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.componentToCentreAround = near;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    if (auto* w = o.create())
    {
        w->setLookAndFeel (&c.lnf);
        w->setVisible (true);
        w->enterModalState (true, nullptr, true);
        WindowPlace::keep (*w, "OutputCheck");
    }
}
} // namespace txs
