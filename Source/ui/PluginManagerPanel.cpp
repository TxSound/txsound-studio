#include "PluginManagerPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "engine/PluginTypes.h"

namespace txs
{

PluginManagerPanel::PluginManagerPanel (AppContext& c) : ctx (c), engine (c.studio.getEngine()), scan (engine)
{
    PluginScan::adoptOldFailures (engine);

    search.setTextToShowWhenEmpty (T ("Buscar por nombre o fabricante"), txui::dim);
    search.onTextChange = [this] { rebuild(); };
    which.addItem (T ("Todos"), 1);
    which.addItem (T ("Activos"), 2);
    which.addItem (T ("Desactivados"), 3);
    which.setSelectedId (1, juce::dontSendNotification);
    which.onChange = [this] { rebuild(); };

    auto& h = table.getHeader();
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff1c2026));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::text);
    h.setColour (juce::TableHeaderComponent::outlineColourId, juce::Colour (0xff30353d));
    const int fixed = juce::TableHeaderComponent::defaultFlags;
    h.addColumn (T ("Usar"), active, 48, 48, 48, fixed & ~juce::TableHeaderComponent::resizable);
    h.addColumn (T ("Nombre"), name, 220, 100, 500, fixed);
    h.addColumn (T ("Fabricante"), maker, 140, 80, 300, fixed);
    h.addColumn (T ("Tipo"), type, 110, 70, 200, fixed);
    h.addColumn (T ("Estado"), state, 180, 100, 400, fixed);
    h.setSortColumnId (name, true);
    h.setStretchToFitActive (true);
    table.setModel (this);
    table.setRowHeight (24);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));

    MainKey::accept (find);
    find.onClick = [this] { begin (false); };
    again.onClick = [this] { begin (true); };
    folders.onClick = [this] { chooseFolders(); };
    skip.onClick = [this] { scan.skip(); };
    cancel.onClick = [this] { scan.cancel(); };
    scan.onProgress = [this] { progress(); };
    scan.onFinished = [this] (auto& r) { finished (r); };
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setFont (juce::FontOptions (13.0f));
    status.setMinimumHorizontalScale (0.8f);

    for (auto* x : std::initializer_list<juce::Component*> { &search, &which, &table, &find, &again, &folders, &status }) addAndMakeVisible (x);
    for (auto* x : std::initializer_list<juce::Component*> { &skip, &cancel, &bar }) addChildComponent (x);
    for (auto* x : std::initializer_list<juce::Component*> { &find, &again, &skip, &cancel, &folders, &status, &bar }) HelpCatalog::tag (*x, "plugins.scan");
    HelpCatalog::tag (*this, "settings.plugins");

    engine.getPluginManager().knownPluginList.addChangeListener (this);
    rebuild();
}

PluginManagerPanel::~PluginManagerPanel()
{
    engine.getPluginManager().knownPluginList.removeChangeListener (this);
}

void PluginManagerPanel::rebuild()
{
    const auto text = search.getText().trim();
    const int w = which.getSelectedId() - 1;
    rows.clear();
    juce::StringArray listed;
    int off = 0, all = 0;

    auto add = [&] (Row r)
    {
        ++all;
        off += r.on ? 0 : 1;
        if ((w == 1 && ! r.on) || (w == 2 && r.on)) return;
        if (text.isNotEmpty() && ! r.name.containsIgnoreCase (text) && ! r.maker.containsIgnoreCase (text)) return;
        rows.push_back (std::move (r));
    };

    const auto shelf = PluginShelf::disabled (engine);
    auto entry = [&shelf] (const juce::String& id) { return std::find_if (shelf.begin(), shelf.end(), [&id] (auto& e) { return e.id == id; }); };

    for (auto& d : engine.getPluginManager().knownPluginList.getTypes())
    {
        const auto id = d.createIdentifierString();
        auto e = entry (id);
        if (e == shelf.end()) e = entry (d.fileOrIdentifier);
        if (e != shelf.end()) listed.add (e->id);
        add ({ id, d.name, d.manufacturerName, d.isInstrument ? T ("Instrumento") : PluginTypes::of (d), e != shelf.end() ? PluginShelf::text (e->why) : T ("Activo"),
               d.fileOrIdentifier, e == shelf.end(), false });
    }

    for (auto& e : shelf)       // los que no se han llegado a leer, y los que ya no estan
        if (! listed.contains (e.id))
            add ({ e.id, e.name, e.maker, {}, PluginShelf::text (e.why), e.file, false, e.why != PluginShelf::Why::user });

    std::stable_sort (rows.begin(), rows.end(), [this] (const Row& a, const Row& b)
    {
        auto key = [this] (const Row& r) { return sortColumn == maker ? r.maker : sortColumn == type ? r.type : sortColumn == state ? r.state : sortColumn == active ? juce::String (r.on ? 0 : 1) : r.name; };
        int c = key (a).compareNatural (key (b));
        if (c == 0) return a.name.compareNatural (b.name) < 0;
        return forwards ? c < 0 : c > 0;
    });

    table.updateContent();
    table.repaint();

    if (! scan.isRunning())
        status.setText (all == 0 ? T ("Todavía no se ha buscado ningún plugin. Pulsa «Buscar plugins nuevos».")
                                 : juce::String (all) + T (" plugins, ") + juce::String (off) + T (" desactivados."), juce::dontSendNotification);
}

void PluginManagerPanel::setFilter (const juce::String& s, int w)
{
    search.setText (s, false);
    which.setSelectedId (w + 1, juce::dontSendNotification);
    rebuild();
}

void PluginManagerPanel::setEnabled (int row, bool on)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || scan.isRunning()) return;
    const auto r = rows[(size_t) row];
    if (r.on == on) return;

    if (! on)
    {
        for (auto& d : engine.getPluginManager().knownPluginList.getTypes())
            if (d.createIdentifierString() == r.id) { PluginShelf::disable (engine, d); break; }
        return rebuild();
    }

    PluginShelf::enable (engine, r.id);
    PluginShelf::enable (engine, r.file);

    // Uno que fallo se vuelve a mirar en el momento: si falla otra vez, vuelve a quedar desactivado
    if (r.failed && juce::File::isAbsolutePath (r.file) && juce::File (r.file).exists()) begin (true, { r.file });
    rebuild();
}

void PluginManagerPanel::begin (bool everything, juce::StringArray files)
{
    if (scan.isRunning()) return;
    scan.start (everything, std::move (files));
    progress();
}

void PluginManagerPanel::progress()
{
    const bool on = scan.isRunning();
    for (auto* c : std::initializer_list<juce::Component*> { &skip, &cancel, &bar }) c->setVisible (on);
    for (auto* c : std::initializer_list<juce::Component*> { &find, &again, &folders }) c->setVisible (! on);
    done = scan.progress();
    if (! on) return;

    const int s = scan.secondsOnThis();
    status.setText (T ("Mirando ") + scan.current() + T ("…") + (s >= 5 ? "  " + juce::String (s) + " s" : juce::String()), juce::dontSendNotification);
}

juce::String PluginManagerPanel::describe (const PluginScan::Result& r)
{
    juce::String s;
    if (r.cancelled) s << T ("Búsqueda cancelada.\n\n");
    s << (r.found.isEmpty() ? T ("No hay plugins nuevos.") : juce::String (r.found.size()) + (r.found.size() == 1 ? T (" plugin nuevo: ") : T (" plugins nuevos: "))
             + r.found.joinIntoString (", ", 0, 12) + (r.found.size() > 12 ? T ("…") : T (".")));

    if (! r.failed.empty())
    {
        s << (r.failed.size() == 1 ? T ("\n\nUno no ha pasado la búsqueda y queda desactivado:") : T ("\n\nEstos no han pasado la búsqueda y quedan desactivados:"));
        for (auto& f : r.failed) s << T ("\n•  ") << f.name << ": " << PluginShelf::text (f.why).toLowerCase() << ".";
        s << T ("\n\nStudio no los carga ni los muestra. Si actualizas uno, márcalo aquí para volver a probarlo.");
    }

    return s;
}

void PluginManagerPanel::finished (const PluginScan::Result& r)
{
    progress();
    rebuild();
    if (! r.failed.empty() || ! r.found.isEmpty() || ! r.cancelled)
        txs::notice (r.failed.empty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon, "Plugins", describe (r));
}

void PluginManagerPanel::chooseFolders()
{
    struct Content : juce::Component
    {
        explicit Content (te::Engine& e) : engine (e)
        {
            list.setPath (PluginScan::folders (e));
            addAndMakeVisible (list);
            HelpCatalog::tag (list, "plugins.scan");
            setSize (520, 300);
        }
        ~Content() override         { PluginScan::setFolders (engine, list.getPath()); }
        void resized() override     { list.setBounds (getLocalBounds().reduced (10)); }
        te::Engine& engine;
        juce::FileSearchPathListComponent list;
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (new Content (engine)), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Carpetas donde buscar plugins VST3");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "PluginManagerPanel"); }
}

//==============================================================================
void PluginManagerPanel::paint (juce::Graphics& g)      { g.fillAll (juce::Colour (0xff1b1e23)); }

void PluginManagerPanel::paintRowBackground (juce::Graphics& g, int, int, int, bool selected)
{
    if (selected) g.fillAll (txui::accent.withAlpha (0.18f));
}

void PluginManagerPanel::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& r = rows[(size_t) row];

    if (column == active)
    {
        const auto box = juce::Rectangle<float> ((float) w * 0.5f - 7.0f, (float) h * 0.5f - 7.0f, 14.0f, 14.0f);
        g.setColour (r.on ? txui::accent : txui::dim);
        g.drawRoundedRectangle (box, 3.0f, 1.2f);
        if (r.on) g.fillRoundedRectangle (box.reduced (3.0f), 1.5f);
        return;
    }

    g.setFont (juce::FontOptions (column == name ? 14.0f : 13.0f));
    g.setColour (column == state && r.failed ? txui::hot : column == name && r.on ? txui::text : txui::dim);
    g.drawText (column == name ? r.name : column == maker ? r.maker : column == type ? r.type : r.state, 6, 0, w - 10, h, juce::Justification::centredLeft, true);
}

void PluginManagerPanel::cellClicked (int row, int column, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto r = rows[(size_t) row];

    if (column == active && ! e.mods.isPopupMenu())
        return setEnabled (row, ! r.on);

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        auto byId = [this, id = r.id] (bool on) { for (size_t i = 0; i < rows.size(); ++i) if (rows[i].id == id) return setEnabled ((int) i, on); };
        m.addItem (r.on ? T ("Desactivar") : r.failed ? T ("Volver a probarlo") : T ("Activar"), ! scan.isRunning(), false, [byId, on = ! r.on] { byId (on); });
        m.addItem (T ("Mostrar en la carpeta"), juce::File::isAbsolutePath (r.file), false, [f = r.file] { juce::File (f).revealToUser(); });
        m.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }
}

void PluginManagerPanel::cellDoubleClicked (int row, int column, const juce::MouseEvent&)
{
    if (column != active && juce::isPositiveAndBelow (row, (int) rows.size())) setEnabled (row, ! rows[(size_t) row].on);
}

void PluginManagerPanel::sortOrderChanged (int column, bool f)
{
    sortColumn = column;
    forwards = f;
    rebuild();
}

juce::String PluginManagerPanel::getCellTooltip (int row, int)
{
    return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row].file : juce::String();
}

void PluginManagerPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (28);
    which.setBounds (top.removeFromRight (150));
    top.removeFromRight (8);
    search.setBounds (top);
    r.removeFromTop (8);

    auto bottom = r.removeFromBottom (30);
    auto b = bottom;
    find.setBounds (b.removeFromLeft (180));
    b.removeFromLeft (8);
    again.setBounds (b.removeFromLeft (180));
    folders.setBounds (b.removeFromRight (110));
    cancel.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    skip.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (12);
    bar.setBounds (bottom.reduced (0, 4));

    status.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (2);
    table.setBounds (r);
}

} // namespace txs
