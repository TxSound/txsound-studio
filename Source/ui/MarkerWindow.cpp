#include "MarkerWindow.h"
#include "Dialogs.h"


namespace txs
{
void editMarker (AppContext& ctx, te::MarkerClip& mk, std::function<void()> onDone)
{
    const bool cycle = Markers::isCycle (mk);
    auto* w = new juce::AlertWindow (cycle ? T ("Marcador de ciclo") : T ("Marcador"), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", mk.getName(), T ("Nombre"));
    w->addTextEditor ("start", SessionTc::format (mk.edit, Markers::timeOf (mk)), cycle ? T ("Inicio (TC)") : juce::String ("TC"));

    if (cycle)
        w->addTextEditor ("end", SessionTc::format (mk.edit, Markers::endOf (mk)), T ("Final (TC)"));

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

    // Solo se cambia lo que se ha tocado: el TC escrito es de cuadros enteros y el marcador puede estar entre dos
    const auto oldStart = w->getTextEditorContents ("start"), oldEnd = w->getTextEditorContents ("end");

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, note, cycle, oldStart, oldEnd, onDone, m = Markers::Ptr (&mk)] (int r)
    {
        if (r != 1) return;

        juce::String error;
        double a = Markers::timeOf (*m), b = Markers::endOf (*m);
        const auto newStart = w->getTextEditorContents ("start"), newEnd = w->getTextEditorContents ("end");
        const bool startChanged = newStart != oldStart, endChanged = cycle && newEnd != oldEnd;

        if (startChanged)
        {
            if (auto t = SessionTc::parse (m->edit, newStart, error)) { b += endChanged ? 0.0 : *t - a; a = *t; }
        }

        if (endChanged && error.isEmpty())
            if (auto t = SessionTc::parse (m->edit, newEnd, error)) b = *t;

        if (error.isEmpty() && cycle && b <= a)
            error = T ("El final tiene que ir después del inicio.");

        if (error.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Marcador"), error);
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

    auto& h = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable;
    h.addColumn (T ("Nº"), number, 40, 30, 60, flags);
    h.addColumn ("Inicio", start, 126, 116, 180, flags);
    h.addColumn ("Final", end, 126, 116, 180, flags);
    h.addColumn ("Nombre", name, 170, 80, 500, flags);
    h.addColumn (T ("Anotación"), note, 270, 80, 1200, flags);
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff252930));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::dim);
    h.setColour (juce::TableHeaderComponent::outlineColourId, txui::border);
    h.setColour (juce::TableHeaderComponent::highlightColourId, juce::Colour (0xff30353e));
    h.setStretchToFitActive (true);
    table.setModel (this);
    table.setRowHeight (26);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    HelpCatalog::tag (table, "markers.list");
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
        if (auto m = selected())
        {
            m->edit.getUndoManager().beginNewTransaction (T ("Eliminar marcador"));
            Markers::remove (*m);
        }
    };

    updateButtons();
    setSize (780, 420);
    startTimerHz (5);
}

void MarkerList::resized()
{
    auto r = getLocalBounds().reduced (10);
    filter.setBounds (r.removeFromTop (28).removeFromLeft (200));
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
    for (auto* b : { &gotoButton, &editButton, &deleteButton })
        b->setEnabled (m != nullptr);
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

    if (column == number)               s = juce::String (row + 1);
    else if (column == start)           s = SessionTc::format (m->edit, Markers::timeOf (*m));
    else if (column == end && cycle)    s = SessionTc::format (m->edit, Markers::endOf (*m));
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

void MarkerList::cellDoubleClicked (int row, int, const juce::MouseEvent&)
{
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
                sig << m->itemID.toString() << m->getName() << Markers::timeOf (*m) << "-" << Markers::endOf (*m) << Markers::note (*m) << ";";
            }

    if (sig == signature)
        return;

    const auto keep = Markers::Ptr (selected());
    signature = sig;
    markers.clear();
    for (auto m : now) markers.add (m);
    table.updateContent();

    if (const int row = keep != nullptr ? now.indexOf (keep.get()) : -1; row >= 0)
        table.selectRow (row, true);
    else
        table.deselectAllRows();

    updateButtons();
    table.repaint();
}
} // namespace txs
