#include "TrackList.h"
#include "EditView.h"
#include "TrackColours.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"

namespace txs
{

TrackList::TrackList (EditView& v, AppContext& c) : view (&v), ctx (c), edit (c.edit())
{
    list.setModel (this);
    list.setRowHeight (rowH);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    addAndMakeVisible (list);

    for (auto* b : { &all, &only, &hide })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    all.onClick  = [this] { if (view != nullptr) view->showAllTracks(); refresh(); };
    only.onClick = [this] { if (view != nullptr) view->showOnlySelectedTracks(); refresh(); };
    hide.onClick = [this] { if (view != nullptr) view->hideSelectedTracks(); refresh(); };
    HelpCatalog::tag (*this, "track.list");

    refresh();
    setSize (380, 44 + juce::jlimit (4, 18, tracks.size()) * rowH + 8);
    startTimerHz (5);
}

void TrackList::show (EditView& v, AppContext& c, juce::Component& target)
{
    auto l = std::make_unique<TrackList> (v, c);
    l->setLookAndFeel (&c.lnf);
    juce::CallOutBox::launchAsynchronously (std::move (l), target.getScreenBounds(), nullptr);
}

void TrackList::resized()
{
    auto r = getLocalBounds().reduced (4);
    auto top = r.removeFromTop (32);
    const int w = top.getWidth() / 3;
    all.setBounds (top.removeFromLeft (w).reduced (2, 3));
    only.setBounds (top.removeFromLeft (w).reduced (2, 3));
    hide.setBounds (top.reduced (2, 3));
    list.setBounds (r.withTrimmedTop (4));
}

void TrackList::refresh()
{
    tracks.clear();
    juce::String now;

    if (edit != nullptr && ctx.edit() == edit)
        for (auto t : te::getAudioTracks (*edit))
        {
            tracks.add (t);
            now << t->itemID.toString() << t->getName() << (Folders::isHidden (*t, Folders::View::edit) ? "h" : "") << (Folders::isHidden (*t, Folders::View::mix) ? "m" : "") << (Folders::isVisible (*t) ? "v" : "") << Folders::depth (*t)
                << TrackColours::of (*t).toString() << (view != nullptr && view->isTrackSelected (*t) ? "s" : "") << ";";
        }

    if (now == look)
        return;

    look = now;
    list.updateContent();
    list.repaint();
}

void TrackList::timerCallback()
{
    // Otra sesion: esta lista ya no vale
    if (ctx.edit() != edit || view == nullptr)
    {
        stopTimer();
        tracks.clear();
        list.updateContent();

        if (auto box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();

        return;
    }

    refresh();
}

void TrackList::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, tracks.size()))
        return;

    auto& t = *tracks[row];
    const bool noEdit = Folders::isHidden (t, Folders::View::edit), noMix = Folders::isHidden (t, Folders::View::mix);
    const bool hidden = noEdit && noMix, seen = Folders::isVisible (t) || Folders::isVisible (t, Folders::View::mix);

    if (view != nullptr && view->isTrackSelected (t))
    {
        g.setColour (txui::accent.withAlpha (0.16f));
        g.fillRect (0, 0, w, h - 1);
    }

    const juce::Rectangle<float> box (9.0f, (float) h * 0.5f - 7.0f, 14.0f, 14.0f);
    g.setColour (hidden ? txui::border : txui::accent.withAlpha (seen ? 1.0f : 0.45f));
    g.drawRoundedRectangle (box, 3.0f, 1.3f);

    if (noEdit != noMix)            // solo en una de las dos
    {
        g.fillRect (box.withSizeKeepingCentre (7.0f, 2.0f));
    }
    else if (! hidden)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 3.2f, box.getCentreY());
        tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.6f);
        tick.lineTo (box.getRight() - 2.8f, box.getY() + 3.6f);
        g.strokePath (tick, juce::PathStrokeType (1.8f));
    }

    int x = tickW + Folders::depth (t) * 14;
    g.setColour (TrackColours::of (t).withAlpha (seen ? 1.0f : 0.4f));
    g.fillRoundedRectangle ((float) x, 5.0f, 4.0f, (float) h - 10.0f, 2.0f);
    x += 11;

    const auto kind = Folders::isFolder (t) ? T ("Carpeta") : Routing::isFx (t) ? juce::String ("FX") : Routing::isGroup (t) ? juce::String ("Grupo")
                    : TrackHelpers::isInstrumentTrack (t) ? juce::String ("Instrumento") : TrackHelpers::isStereo (t) ? T ("Estéreo") : juce::String ("Mono");
    g.setColour (seen ? txui::text : txui::dim.withAlpha (0.7f));
    g.setFont (juce::FontOptions (13.0f, Folders::isFolder (t) ? juce::Font::bold : juce::Font::plain));
    g.drawText (t.getName(), x, 0, w - x - 86 - viewsW, h, juce::Justification::centredLeft, true);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (kind, w - 84 - viewsW, 0, 74, h, juce::Justification::centredRight, true);

    // «E» y «M»: solo en Edicion o solo en Mezcla
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    for (int i = 0; i < 2; ++i)
    {
        const bool on = ! (i == 0 ? noEdit : noMix);
        const auto b = juce::Rectangle<int> (w - viewsW + i * viewsW / 2, 0, viewsW / 2, h).reduced (3, 4).toFloat();
        g.setColour (on ? txui::accent.withAlpha (0.25f) : juce::Colours::transparentBlack);
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (on ? txui::accent : txui::border);
        g.drawRoundedRectangle (b, 3.0f, 1.0f);
        g.setColour (on ? txui::text : txui::dim.withAlpha (0.6f));
        g.drawText (i == 0 ? "E" : "M", b, juce::Justification::centred);
    }
}

void TrackList::listBoxItemClicked (int row, const juce::MouseEvent& m)
{
    if (view == nullptr || ! juce::isPositiveAndBelow (row, tracks.size()))
        return;

    auto t = tracks[row];

    if (m.x < tickW)
        view->setTrackHidden (*t, ! Folders::isHidden (*t, Folders::View::edit) && ! Folders::isHidden (*t, Folders::View::mix));
    else if (const int x = m.x - (m.eventComponent->getWidth() - viewsW); x >= 0)
    {
        const auto v = x < viewsW / 2 ? Folders::View::edit : Folders::View::mix;
        Folders::setHidden (*t, v, ! Folders::isHidden (*t, v));
        view->visibilityChanged();
    }
    else if (m.mods.isCommandDown())
        view->revealTrack (*t, true);
    else
        view->revealTrack (*t, false);

    refresh();
    list.repaint();
}

juce::String TrackList::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, tracks.size()))
        return {};

    auto& t = *tracks[row];
    return Folders::isHidden (t) ? T ("Oculta: sigue sonando. Pulsa la casilla para verla")
         : ! Folders::isVisible (t) ? T ("No se ve: está en una carpeta plegada u oculta")
         : T ("Pulsa la casilla para ocultarla; el nombre, para ir a ella. E y M: verla solo en Edición o solo en Mezcla");
}

} // namespace txs
