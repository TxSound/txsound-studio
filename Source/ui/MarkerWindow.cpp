#include "MarkerWindow.h"
#include "Notice.h"
#include "Dialogs.h"
#include "TrackColours.h"


namespace txs
{
/** En que se ven y se escriben los tiempos de los marcadores (0.67): lo que diga el contador o lo elegido en su ventana. */
static const char* formatKey = "txMarkerTime";      // 0: como el contador; si no, SessionTc::Display + 1

static int chosenFormat (AppContext& ctx)     { return juce::jlimit (0, 3, ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getIntValue (formatKey, 0)); }

static SessionTc::Display displayFor (AppContext& ctx, const te::Edit& e)
{
    const int c = chosenFormat (ctx);
    return c == 0 ? SessionTc::display (e) : (SessionTc::Display) (c - 1);
}

static juce::String unitName (SessionTc::Display d)
{
    return d == SessionTc::Display::bars ? T ("compás | tiempo | fracción") : d == SessionTc::Display::minSec ? T ("min:seg") : juce::String ("TC");
}

void editMarker (AppContext& ctx, te::MarkerClip& mk, std::function<void()> onDone)
{
    const auto how = displayFor (ctx, mk.edit);
    const bool cycle = Markers::isCycle (mk);
    auto* w = new juce::AlertWindow (cycle ? T ("Marcador de ciclo") : T ("Marcador"), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", mk.getName(), T ("Nombre"));
    w->addTextEditor ("start", SessionTc::formatAs (mk.edit, Markers::timeOf (mk), how), (cycle ? T ("Inicio") : T ("Posición")) + " (" + unitName (how) + ")");

    if (cycle)
        w->addTextEditor ("end", SessionTc::formatAs (mk.edit, Markers::endOf (mk), how), T ("Final (") + unitName (how) + ")");

    struct Note : juce::Component
    {
        Note()
        {
            title.setText (T ("Anotación"), juce::dontSendNotification);
            text.setMultiLine (true);
            text.setReturnKeyStartsNewLine (true);
            addAndMakeVisible (title);
            addAndMakeVisible (text);
            setSize (360, 108);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (22));
            text.setBounds (r);
        }

        juce::Label title;
        juce::TextEditor text;
    };

    auto note = std::make_shared<Note>();
    note->text.setText (Markers::note (mk), juce::dontSendNotification);
    w->addCustomComponent (note.get());
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    // Solo se cambia lo que se ha tocado: lo escrito va redondeado y el marcador puede estar entre dos cuadros
    const auto oldStart = w->getTextEditorContents ("start"), oldEnd = w->getTextEditorContents ("end");

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, note, cycle, how, oldStart, oldEnd, onDone, m = Markers::Ptr (&mk)] (int r)
    {
        if (r != 1) return;

        juce::String error;
        double a = Markers::timeOf (*m), b = Markers::endOf (*m);
        const auto newStart = w->getTextEditorContents ("start"), newEnd = w->getTextEditorContents ("end");
        const bool startChanged = newStart != oldStart, endChanged = cycle && newEnd != oldEnd;

        if (startChanged)
        {
            if (auto t = SessionTc::parseAs (m->edit, newStart, error, how)) { b += endChanged ? 0.0 : *t - a; a = *t; }
        }

        if (endChanged && error.isEmpty())
            if (auto t = SessionTc::parseAs (m->edit, newEnd, error, how)) b = *t;

        if (error.isEmpty() && cycle && b <= a)
            error = T ("El final tiene que ir después del inicio.");

        if (error.isNotEmpty())
        {
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Marcador"), error);
            return;
        }

        m->edit.getUndoManager().beginNewTransaction (T ("Editar marcador"));
        Markers::rename (*m, w->getTextEditorContents ("name"));
        Markers::setNote (*m, note->text.getText());

        if (startChanged || endChanged)
        {
            if (cycle)  Markers::setRange (*m, a, b);
            else        Markers::move (*m, a);
        }

        if (onDone) onDone();
    }), true);
}

//==============================================================================
MarkerList::MarkerList (AppContext& c) : ctx (c)
{
    filter.addItem (T ("Todos"), 1);
    filter.addItem (T ("Marcadores"), 2);
    filter.addItem (T ("Marcadores de ciclo"), 3);
    filter.setSelectedId (1, juce::dontSendNotification);
    filter.onChange = [this] { signature = "-"; timerCallback(); };
    addAndMakeVisible (filter);

    format.addItem (T ("Como el contador"), 1);
    format.addItem (T ("Timecode"), 2);
    format.addItem (T ("Compases"), 3);
    format.addItem (T ("Minutos y segundos"), 4);
    format.setSelectedId (chosenFormat (ctx) + 1, juce::dontSendNotification);
    format.onChange = [this]
    {
        ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (formatKey, format.getSelectedId() - 1);
        timerCallback();
    };
    HelpCatalog::tag (format, "markers.time");
    formatLabel.setJustificationType (juce::Justification::centredRight);
    formatLabel.setColour (juce::Label::textColourId, txui::dim);
    addAndMakeVisible (format);
    addAndMakeVisible (formatLabel);

    auto& h = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable;
    h.addColumn (T ("Nº"), number, 40, 30, 60, flags);
    h.addColumn ("Color", colour, 52, 44, 80, flags);
    h.addColumn ("Inicio", start, 126, 116, 180, flags);
    h.addColumn ("Final", end, 126, 116, 180, flags);
    h.addColumn ("Nombre", name, 170, 80, 500, flags);
    h.addColumn (T ("Anotación"), note, 218, 80, 1200, flags);
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff252930));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::dim);
    h.setColour (juce::TableHeaderComponent::outlineColourId, txui::border);
    h.setColour (juce::TableHeaderComponent::highlightColourId, juce::Colour (0xff30353e));
    h.setStretchToFitActive (true);
    table.setModel (this);
    table.setMultipleSelectionEnabled (true);
    table.setRowHeight (26);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    HelpCatalog::tag (*this, "markers.list");
    addAndMakeVisible (table);

    for (auto* b : { &addButton, &addCycleButton, &gotoButton, &editButton, &deleteButton, &exportButton })
        addAndMakeVisible (b);

    addButton.onClick = [this] { ctx.commands.invokeDirectly (Cmd::addMarker, true); };
    addCycleButton.onClick = [this] { ctx.commands.invokeDirectly (Cmd::addCycleMarker, true); };
    gotoButton.onClick = [this] { if (auto m = selected()) Markers::goTo (*m); };
    editButton.onClick = [this] { if (auto m = selected()) editMarker (ctx, *m); };
    exportButton.onClick = [this] { if (auto m = selected()) Dialogs::showExportCycle (ctx, *m); };
    deleteButton.onClick = [this]
    {
        juce::Array<Markers::Ptr> doomed;
        for (auto m : allSelected()) doomed.add (m);
        if (doomed.isEmpty()) return;

        doomed.getFirst()->edit.getUndoManager().beginNewTransaction (T ("Eliminar marcador"));
        for (auto& m : doomed) Markers::remove (*m);
        table.deselectAllRows();
    };

    updateButtons();
    setSize (780, 420);
    startTimerHz (5);
}

void MarkerList::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (28);
    filter.setBounds (top.removeFromLeft (200));
    format.setBounds (top.removeFromRight (190));
    formatLabel.setBounds (top.removeFromRight (90));
    r.removeFromTop (8);
    auto b = r.removeFromBottom (32);
    const int w = (b.getWidth() - 5 * 6) / 6;
    for (auto* btn : { &addButton, &addCycleButton, &gotoButton, &editButton, &deleteButton, &exportButton })
    {
        btn->setBounds (b.removeFromLeft (w));
        b.removeFromLeft (6);
    }
    r.removeFromBottom (8);
    table.setBounds (r);
}

void MarkerList::updateButtons()
{
    auto m = selected();
    for (auto* b : { &gotoButton, &editButton })
        b->setEnabled (m != nullptr);
    deleteButton.setEnabled (table.getNumSelectedRows() > 0);
    exportButton.setEnabled (m != nullptr && Markers::isCycle (*m));
}

void MarkerList::paintRowBackground (juce::Graphics& g, int row, int, int, bool sel)
{
    if (sel)                    g.fillAll (txui::accent.withAlpha (0.2f));
    else if (row % 2 == 1)      g.fillAll (juce::Colours::white.withAlpha (0.02f));
}

void MarkerList::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    auto m = at (row);
    if (m == nullptr) return;

    const bool cycle = Markers::isCycle (*m), tc = column == start || column == end;
    juce::String s;

    if (column == colour)
    {
        g.setColour (TrackColours::of (*m));
        g.fillRoundedRectangle (juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (8.0f, 6.0f), 3.0f);
        return;
    }

    if (column == number)               s = juce::String (row + 1);
    else if (column == start)           s = SessionTc::formatAs (m->edit, Markers::timeOf (*m), displayFor (ctx, m->edit));
    else if (column == end && cycle)    s = SessionTc::formatAs (m->edit, Markers::endOf (*m), displayFor (ctx, m->edit));
    else if (column == name)            s = m->getName();
    else if (column == note)            s = Markers::note (*m).replaceCharacters ("\r\n", "  ");

    g.setColour (tc ? (cycle ? txui::accent : txui::warm) : column == name ? txui::text : txui::dim);
    g.setFont (tc ? juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain) : juce::FontOptions (14.0f));
    g.drawText (s, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
}

juce::String MarkerList::getCellTooltip (int row, int column)
{
    auto m = at (row);
    return m != nullptr && (column == name || column == note) ? Markers::note (*m) : juce::String();
}

juce::Array<te::MarkerClip*> MarkerList::allSelected() const
{
    juce::Array<te::MarkerClip*> r;
    const auto rows = table.getSelectedRows();
    for (int i = 0; i < rows.size(); ++i)
        if (auto m = at (rows[i])) r.add (m);
    return r;
}

/** Clic en el color, o clic derecho en la fila: paleta. Con varias filas elegidas, para todas. */
void MarkerList::cellClicked (int, int column, const juce::MouseEvent& e)
{
    if (column != colour && ! e.mods.isPopupMenu())
        return;

    if (e.mods.isShiftDown() || e.mods.isCommandDown() || allSelected().isEmpty())
        return;

    auto colours = TrackColours::markerMenu (allSelected(), [safe = juce::Component::SafePointer<MarkerList> (this)]
                                             { if (safe != nullptr) safe->table.repaint(); }, &table);
    juce::PopupMenu m;
    if (column == colour)   m = colours;
    else                    m.addSubMenu ("Color", colours);
    m.showMenuAsync ({});
}

void MarkerList::cellDoubleClicked (int row, int column, const juce::MouseEvent&)
{
    if (column == colour) return;

    if (auto m = at (row))
        Markers::goTo (*m);
}

void MarkerList::timerCallback()
{
    juce::Array<te::MarkerClip*> now;
    juce::String sig;
    const int f = filter.getSelectedId();

    if (auto e = ctx.edit())
        for (auto m : Markers::getAll (*e))
            if (f == 1 || Markers::isCycle (*m) == (f == 3))
            {
                now.add (m);
                sig << m->itemID.toString() << m->getName() << Markers::timeOf (*m) << "-" << Markers::endOf (*m) << Markers::note (*m) << Markers::colour (*m).toString() << SessionTc::formatAs (*e, Markers::timeOf (*m), displayFor (ctx, *e)) << ";";
            }

    if (sig == signature)
        return;

    juce::Array<Markers::Ptr> keep;
    for (auto m : allSelected()) keep.add (m);
    signature = sig;
    markers.clear();
    for (auto m : now) markers.add (m);
    table.updateContent();

    juce::SparseSet<int> rows;
    for (auto& k : keep)
        if (const int row = now.indexOf (k.get()); row >= 0)
            rows.addRange ({ row, row + 1 });
    table.setSelectedRows (rows, juce::dontSendNotification);

    updateButtons();
    table.repaint();
}
} // namespace txs
