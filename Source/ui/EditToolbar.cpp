#include "EditToolbar.h"
#include "EditView.h"
#include "engine/Grid.h"
#include "engine/Recorder.h"

namespace txs
{

static const double preRolls[] = { 0.0, 1.0, 2.0, 3.0, 5.0, 10.0 };

EditToolbar::EditToolbar (AppContext& c, GainTool& g) : ctx (c), gain (g)
{
    for (auto* b : { &grid, &punch, &recover, &gainLine, &wave })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    for (auto* b : { &gridUnit, &nudgeUnit, &recordMode, &preRoll, &gainLevel })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    for (auto* l : { &nudgeLabel, &recordLabel, &preRollLabel })
    {
        l->setFont (juce::FontOptions (12.0f));
        l->setColour (juce::Label::textColourId, txui::dim);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (l);
    }

    nudgeLabel.setText ("Desplazar", juce::dontSendNotification);
    recordLabel.setText ("Grabar", juce::dontSendNotification);
    preRollLabel.setText ("Pre-roll", juce::dontSendNotification);

    for (int i = 0; i < 4; ++i)
    {
        gridUnit.addItem (Grid::unitName ((Grid::Unit) i), i + 1);
        nudgeUnit.addItem (Grid::unitName ((Grid::Unit) i), i + 1);
    }

    recordMode.addItem ("Sustituir", 1);
    recordMode.addItem ("Mezclar", 2);
    gainLevel.addItem ("Palabras", 1);
    gainLevel.addItem (T ("Sílabas"), 2);

    for (int i = 0; i < (int) std::size (preRolls); ++i)
        preRoll.addItem (preRolls[i] == 0.0 ? juce::String ("Sin") : juce::String ((int) preRolls[i]) + " s", i + 1);

    grid.onClick = [this] { if (auto e = ctx.edit()) Grid::setOn (*e, ! Grid::isOn (*e)); refresh(); };
    gridUnit.onChange = [this]
    {
        if (auto e = ctx.edit())
        {
            Grid::setUnit (*e, (Grid::Unit) (gridUnit.getSelectedId() - 1));
            Grid::setOn (*e, true);
        }
        refresh();
    };
    nudgeUnit.onChange = [this] { if (auto e = ctx.edit()) Grid::setNudgeUnit (*e, (Grid::Unit) (nudgeUnit.getSelectedId() - 1)); };
    recordMode.onChange = [this]
    {
        if (auto e = ctx.edit())
            Recorder::setMode (*e, recordMode.getSelectedId() == 2 ? Recorder::Mode::mix : Recorder::Mode::replace);
    };
    preRoll.onChange = [this]
    {
        if (auto e = ctx.edit())
            Recorder::setPreRoll (*e, preRolls[juce::jlimit (0, (int) std::size (preRolls) - 1, preRoll.getSelectedId() - 1)]);
    };
    punch.onClick = [this] { ctx.commands.invokeDirectly (Cmd::togglePunch, true); };
    recover.onClick = [this] { ctx.commands.invokeDirectly (Cmd::recoverLast, true); };
    gainLine.onClick = [this] { ctx.commands.invokeDirectly (Cmd::toggleGainLine, true); };
    wave.onClick = [this] { showWaveMenu(); };
    HelpCatalog::tag (wave, "edit.waveZoom");
    gainLevel.onChange = [this]
    {
        gain.syllables = gainLevel.getSelectedId() == 2;
        if (onGainChange) onGainChange();
    };

    HelpCatalog::tag (grid, "edit.grid");
    HelpCatalog::tag (gridUnit, "edit.grid");
    HelpCatalog::tag (nudgeUnit, "edit.nudge");
    HelpCatalog::tag (recordMode, "edit.recordMode");
    HelpCatalog::tag (punch, "edit.punch");
    HelpCatalog::tag (preRoll, "edit.punch");
    HelpCatalog::tag (recover, "edit.recover");
    HelpCatalog::tag (gainLine, "edit.gainLine");
    HelpCatalog::tag (gainLevel, "edit.gainLine");
    startTimerHz (5);
}

void EditToolbar::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1f25));
    g.setColour (txui::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    for (auto x : separators)
        g.drawVerticalLine (x, 5.0f, (float) getHeight() - 5.0f);
}

void EditToolbar::resized()
{
    auto r = getLocalBounds().reduced (6, 3);
    separators.clear();
    auto put = [&r] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w).reduced (1, 0)); };
    auto gap = [&]
    {
        r.removeFromLeft (7);
        separators.push_back (r.getX());
        r.removeFromLeft (7);
    };

    // Con la interfaz ampliada en una pantalla pequena no cabe todo: sobran los rotulos, no los botones
    const bool roomy = getWidth() >= 1060;
    for (juce::Component* c : { (juce::Component*) &nudgeLabel, (juce::Component*) &recordLabel, (juce::Component*) &preRollLabel })
        c->setVisible (roomy);

    put (grid, 66);
    put (gridUnit, 96);
    gap();
    if (roomy) put (nudgeLabel, 68);
    put (nudgeUnit, 96);
    gap();
    if (roomy) put (recordLabel, 50);
    put (recordMode, 96);
    put (punch, 116);
    if (roomy) put (preRollLabel, 56);
    put (preRoll, 64);
    put (recover, 84);
    gap();
    put (gainLine, 124);
    put (gainLevel, 92);
    gap();
    put (wave, 84);
}

void EditToolbar::showWaveMenu()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    juce::PopupMenu menu;
    menu.addSectionHeader (T ("Alto de la onda (solo la vista)"));

    for (float z : EditView::waveZooms)
        menu.addItem (EditView::waveZoomText (z) + (z == 1.0f ? T ("  (tamaño real)") : juce::String()), true, EditView::waveZoom (*e) == z, [this, z]
        {
            if (auto now = ctx.edit())
                EditView::setWaveZoom (*now, z);
            refresh();
        });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&wave));
}

void EditToolbar::timerCallback()
{
    auto e = ctx.edit();
    setEnabled (e != nullptr);

    if (e == nullptr)
        return;

    auto select = [] (juce::ComboBox& b, int id)
    {
        if (! b.isPopupActive())
            b.setSelectedId (id, juce::dontSendNotification);
    };

    grid.setToggleState (Grid::isOn (*e), juce::dontSendNotification);
    select (gridUnit, (int) Grid::unit (*e) + 1);
    select (nudgeUnit, (int) Grid::nudgeUnit (*e) + 1);
    select (recordMode, Recorder::mode (*e) == Recorder::Mode::mix ? 2 : 1);
    punch.setToggleState (Recorder::isPunchOn (*e), juce::dontSendNotification);

    int best = 0;
    for (int i = 0; i < (int) std::size (preRolls); ++i)
        if (std::abs (preRolls[i] - Recorder::preRoll (*e)) < std::abs (preRolls[best] - Recorder::preRoll (*e)))
            best = i;

    select (preRoll, best + 1);
    gainLine.setToggleState (gain.on, juce::dontSendNotification);
    select (gainLevel, gain.syllables ? 2 : 1);
    gainLevel.setEnabled (gain.on);
    wave.setButtonText (T ("Onda ") + EditView::waveZoomText (EditView::waveZoom (*e)));
    wave.setToggleState (EditView::waveZoom (*e) != 1.0f, juce::dontSendNotification);
}

} // namespace txs
