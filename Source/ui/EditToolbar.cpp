#include "EditToolbar.h"
#include "EditView.h"
#include "engine/Grid.h"
#include "engine/Recorder.h"

namespace txs
{

static const double rolls[] = { 1.0, 2.0, 3.0, 5.0, 10.0 };

EditToolbar::EditToolbar (AppContext& c, GainTool& g) : ctx (c), gain (g)
{
    for (auto* b : { &grid, &punch, &recover, &gainLine, &wave, &soloFollow, &preRollButton, &postRollButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    for (auto* b : { &gridUnit, &nudgeUnit, &recordMode, &preRoll, &postRoll, &gainLevel })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    for (auto* l : { &nudgeLabel, &recordLabel })
    {
        l->setFont (juce::FontOptions (12.0f));
        l->setColour (juce::Label::textColourId, txui::dim);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (l);
    }

    nudgeLabel.setText ("Desplazar", juce::dontSendNotification);
    recordLabel.setText ("Grabar", juce::dontSendNotification);

    for (int i = 0; i < 4; ++i)
    {
        gridUnit.addItem (Grid::unitName ((Grid::Unit) i), i + 1);
        nudgeUnit.addItem (Grid::unitName ((Grid::Unit) i), i + 1);
    }

    recordMode.addItem ("Sustituir", 1);
    recordMode.addItem ("Mezclar", 2);
    gainLevel.addItem ("Palabras", 1);
    gainLevel.addItem (T ("Sílabas"), 2);

    for (int i = 0; i < (int) std::size (rolls); ++i)
        for (auto* b : { &preRoll, &postRoll })
            b->addItem (juce::String ((int) rolls[i]) + " s", i + 1);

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
    // Elegir un valor lo pone; el boton lo quita y lo vuelve a poner con ese valor
    auto chosen = [] (juce::ComboBox& b) { return rolls[juce::jlimit (0, (int) std::size (rolls) - 1, b.getSelectedId() - 1)]; };
    preRoll.onChange = [this, chosen]  { if (auto e = ctx.edit()) Recorder::setPreRoll (*e, chosen (preRoll)); refresh(); };
    postRoll.onChange = [this, chosen] { if (auto e = ctx.edit()) Recorder::setPostRoll (*e, chosen (postRoll)); refresh(); };
    preRollButton.onClick = [this]  { ctx.commands.invokeDirectly (Cmd::togglePreRoll, true); refresh(); };
    postRollButton.onClick = [this] { ctx.commands.invokeDirectly (Cmd::togglePostRoll, true); refresh(); };
    punch.onClick = [this] { ctx.commands.invokeDirectly (Cmd::togglePunch, true); };
    recover.onClick = [this] { ctx.commands.invokeDirectly (Cmd::recoverLast, true); };
    gainLine.onClick = [this] { ctx.commands.invokeDirectly (Cmd::toggleGainLine, true); };
    wave.onClick = [this] { showWaveMenu(); };
    soloFollow.onClick = [this] { ctx.commands.invokeDirectly (Cmd::soloFollowsClip, false); refresh(); };
    soloFollow.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe8c547));
    soloFollow.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    HelpCatalog::tag (soloFollow, "edit.soloFollows");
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
    for (juce::Component* c : { (juce::Component*) &preRoll, (juce::Component*) &preRollButton }) HelpCatalog::tag (*c, "edit.preRoll");
    for (juce::Component* c : { (juce::Component*) &postRoll, (juce::Component*) &postRollButton }) HelpCatalog::tag (*c, "edit.postRoll");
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

    for (auto& s : separators)
        g.drawVerticalLine (s.getX(), (float) s.getY(), (float) s.getBottom());
}

void EditToolbar::resized()
{
    const bool two = rowsFor (getWidth()) > 1;
    auto all = getLocalBounds();
    auto r = (two ? all.removeFromTop (all.getHeight() / 2) : all).reduced (6, 3);
    separators.clear();
    float squeeze = 1.0f;       // si aun asi no cabe, todo un poco mas estrecho
    auto put = [&r, &squeeze] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (juce::roundToInt ((float) w * squeeze)).reduced (1, 0)); };
    auto gap = [&]
    {
        const int half = juce::roundToInt (7.0f * squeeze);
        r.removeFromLeft (half);
        separators.push_back (r.withWidth (1).reduced (0, 2));
        r.removeFromLeft (half);
    };

    // Con la interfaz ampliada en una pantalla pequena no cabe todo: sobran los rotulos, no los botones
    const bool roomy = getWidth() >= 1390, tight = getWidth() < 1270;
    const int less = ! two && getWidth() < 1160 ? 14 : 0;
    const int wanted = 66 + 96 + 96 + 96 + 116 + 62 + 66 + 84 + 124 + 92 + 84 + 88 + 5 * 14 - 4 * less + (roomy ? 118 : 0) + (tight ? 0 : 144);
    squeeze = juce::jmin (1.0f, (float) r.getWidth() / (float) (two ? 632 : wanted));
    for (juce::Component* c : { (juce::Component*) &nudgeLabel, (juce::Component*) &recordLabel })
        c->setVisible (roomy);
    for (juce::Component* c : { (juce::Component*) &preRoll, (juce::Component*) &postRoll })
        c->setVisible (! tight);

    put (grid, 66);
    put (gridUnit, 96 - less);
    gap();
    if (roomy) put (nudgeLabel, 68);
    put (nudgeUnit, 96 - less);
    gap();
    if (roomy) put (recordLabel, 50);
    put (recordMode, 96 - less);
    put (punch, 116);
    put (preRollButton, 62);
    if (! tight) put (preRoll, 72);
    put (postRollButton, 66);
    if (! tight) put (postRoll, 72);
    if (two)
    {
        r = all.reduced (6, 3);
        squeeze = juce::jmin (1.0f, (float) r.getWidth() / 516.0f);
    }
    put (recover, 84);
    gap();
    put (gainLine, 124 - less);
    put (gainLevel, 92);
    gap();
    put (wave, 84);
    gap();
    put (soloFollow, 88);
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

    menu.addSeparator();
    menu.addItem (T ("Onda rectificada"), true, EditView::isWaveRectified (*e), [this] { if (onRectify) onRectify(); });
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

    auto nearest = [] (double s)
    {
        int best = 0;
        for (int i = 0; i < (int) std::size (rolls); ++i)
            if (std::abs (rolls[i] - s) < std::abs (rolls[best] - s))
                best = i;
        return best + 1;
    };

    select (preRoll, nearest (Recorder::preRoll (*e)));
    select (postRoll, nearest (Recorder::postRoll (*e)));
    preRollButton.setToggleState (Recorder::isPreRollOn (*e), juce::dontSendNotification);
    postRollButton.setToggleState (Recorder::isPostRollOn (*e), juce::dontSendNotification);
    gainLine.setToggleState (gain.on, juce::dontSendNotification);
    select (gainLevel, gain.syllables ? 2 : 1);
    gainLevel.setEnabled (gain.on);
    wave.setButtonText (T ("Onda ") + EditView::waveZoomText (EditView::waveZoom (*e)));
    soloFollow.setToggleState (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue ("txSoloFollows", false), juce::dontSendNotification);
    wave.setToggleState (EditView::waveZoom (*e) != 1.0f, juce::dontSendNotification);
}

} // namespace txs
