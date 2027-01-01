#include "TrackMatchPanel.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "TrackColours.h"
#include "UiScale.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"

namespace txs
{

void TrackMatchPanel::show (AppContext& c, std::vector<TrackMatch::Row> r, double time, Done d)
{
    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = T ("Importar por el nombre");
    o.dialogBackgroundColour = juce::Colour (0xff1b1e23);
    o.content.setOwned (UiScale::fitted (std::make_unique<TrackMatchPanel> (c, std::move (r), time, std::move (d)),
                                         UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) WindowPlace::keep (*w, "TrackMatch");
}

TrackMatchPanel::TrackMatchPanel (AppContext& c, std::vector<TrackMatch::Row> r, double time, Done d) : ctx (c), rows (std::move (r)), done (std::move (d))
{
    auto& e = *ctx.edit();
    for (auto* t : te::getAudioTracks (e))
        if (Routing::kind (*t) == Routing::Kind::audio && ! Reference::is (*t)) tracks.add (t);

    title.setText (T ("Todos empezarán en ") + SessionTc::formatAs (e, time, SessionTc::display (e)) + T (". Revisa a qué pista va cada uno."), juce::dontSendNotification);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (title);
    addAndMakeVisible (status);

    auto& h = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible;
    h.addColumn (T ("Archivo"), file, 330, 100, 900, flags);
    h.addColumn (T ("Formato"), kind, 80, 60, 120, flags);
    h.addColumn (T ("Pista"), track, 270, 120, 600, flags);
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff252930));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::dim);
    h.setColour (juce::TableHeaderComponent::outlineColourId, txui::border);
    table.setModel (this);
    table.setRowHeight (30);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    HelpCatalog::tag (*this, "import.byName");
    addAndMakeVisible (table);

    MainKey::accept (accept);
    accept.onClick = [this]
    {
        auto out = rows;
        auto f = done;
        close();
        if (f) juce::MessageManager::callAsync ([f, out] { f (out); });
    };
    cancel.onClick = [this] { close(); };
    addAndMakeVisible (accept);
    addAndMakeVisible (cancel);

    check();
    setSize (710, 120 + juce::jlimit (4, 14, (int) rows.size()) * 30 + 30);
}

void TrackMatchPanel::close()
{
    if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0);
}

void TrackMatchPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    title.setBounds (r.removeFromTop (26));
    r.removeFromTop (4);
    auto b = r.removeFromBottom (32);
    accept.setBounds (b.removeFromRight (120));
    b.removeFromRight (8);
    cancel.setBounds (b.removeFromRight (100));
    status.setBounds (b.withTrimmedRight (10));
    r.removeFromBottom (8);
    table.setBounds (r);
}

void TrackMatchPanel::check()
{
    // Dos archivos en la misma pista quedarian uno encima del otro
    std::map<juce::uint64, int> uses;
    int own = 0, made = 0, skipped = 0;
    bool twice = false;
    for (auto& r : rows)
        if (r.skip)                         ++skipped;
        else if (! r.track.isValid())       ++made;
        else                                { ++own; twice = ++uses[r.track.getRawID()] > 1 || twice; }

    status.setText (twice ? T ("Hay dos archivos en la misma pista: cambia uno")
                          : juce::String (own) + T (" a su pista, ") + juce::String (made) + T (made == 1 ? " a una nueva" : " a pistas nuevas")
                              + (skipped > 0 ? ", " + juce::String (skipped) + T (" sin importar") : juce::String()), juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, twice ? txui::warm : txui::dim);
    accept.setEnabled (! twice && own + made > 0);
}

void TrackMatchPanel::choose (int row, int id)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    auto& r = rows[(size_t) row];
    r.skip = id == skip;
    r.track = id >= firstTrack && juce::isPositiveAndBelow (id - firstTrack, tracks.size()) ? tracks[id - firstTrack]->itemID : te::EditItemID();

    if (id == split && r.files.size() == 2)
    {
        TrackMatch::Row right;
        right.files = { r.files[1] };
        r.files.pop_back();
        rows.insert (rows.begin() + row + 1, right);
    }

    table.updateContent();
    table.repaint();
    check();
}

void TrackMatchPanel::paintRowBackground (juce::Graphics& g, int row, int, int, bool)
{
    if (row % 2 == 1) g.fillAll (juce::Colours::white.withAlpha (0.02f));
}

void TrackMatchPanel::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || column == track) return;
    auto& r = rows[(size_t) row];
    g.setColour (r.skip ? txui::dim.withAlpha (0.5f) : column == file ? txui::text : txui::dim);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (column == kind ? (r.files.size() == 2 ? juce::String ("L + R") : r.isStereo() ? T ("Estéreo") : juce::String ("Mono"))
                               : r.files[0].file.getFileName() + (r.files.size() == 2 ? "  +  " + r.files[1].file.getFileName() : juce::String()),
                6, 0, w - 8, h, juce::Justification::centredLeft, true);
}

juce::String TrackMatchPanel::getCellTooltip (int row, int column)
{
    juce::String s;
    if (column == file && juce::isPositiveAndBelow (row, (int) rows.size()))
        for (auto& f : rows[(size_t) row].files) s << (s.isEmpty() ? "" : "\n") << f.file.getFileName();
    return s;
}

juce::Component* TrackMatchPanel::refreshComponentForCell (int row, int column, bool, juce::Component* old)
{
    if (column != track || ! juce::isPositiveAndBelow (row, (int) rows.size())) { delete old; return nullptr; }

    auto* box = dynamic_cast<juce::ComboBox*> (old);
    if (box == nullptr) { delete old; box = new juce::ComboBox(); }
    auto& r = rows[(size_t) row];
    const bool pair = r.files.size() == 2;

    box->onChange = nullptr;
    box->clear (juce::dontSendNotification);
    box->addItem (T ("Pista nueva: ") + r.name(), fresh);
    box->addItem (T ("No importar"), skip);
    if (pair) box->addItem (T ("L y R por separado"), split);
    box->addSeparator();
    for (int i = 0; i < tracks.size(); ++i)
        if (! pair || TrackHelpers::isStereo (*tracks[i]))
            box->addItem (tracks[i]->getName() + (TrackHelpers::isStereo (*tracks[i]) ? T ("  (estéreo)") : juce::String()), firstTrack + i);

    int now = r.skip ? skip : fresh;
    for (int i = 0; i < tracks.size(); ++i) if (r.track.isValid() && tracks[i]->itemID == r.track) now = firstTrack + i;
    box->setSelectedId (now, juce::dontSendNotification);
    box->onChange = [this, box, row]
    {
        // Al terminar el evento: cambiar las filas puede llevarse este desplegable
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TrackMatchPanel> (this), row, id = box->getSelectedId()] { if (safe != nullptr) safe->choose (row, id); });
    };
    return box;
}

} // namespace txs
