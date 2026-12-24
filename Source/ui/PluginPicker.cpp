#include "PluginPicker.h"
#include "engine/PluginTypes.h"

namespace txs
{

/** Sin tildes ni mayusculas, para que «ecualizador» y «Ecualización» se encuentren igual. */
static juce::String plain (const juce::String& s)
{
    return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúüñ"), "aeiouun");
}

PluginPicker::PluginPicker (juce::String t, std::vector<Item> i, std::function<void()> s, bool nothingScanned, juce::PropertiesFile* p)
    : title (std::move (t)), items (std::move (i)), scan (std::move (s)), settings (p)
{
    forInstrument = std::any_of (items.begin(), items.end(), [] (auto& x) { return x.kind == Kind::instrument; });

    const auto addButton = [this] (juce::OwnedArray<juce::TextButton>& row, const juce::String& text, const char* help, std::function<void()> click)
    {
        auto b = row.add (new juce::TextButton (text));
        b->setWantsKeyboardFocus (false);       // se sigue escribiendo en el buscador
        b->onClick = std::move (click);
        HelpCatalog::tag (*b, help);
        addAndMakeVisible (b);
    };

    const auto addKind = [&] (const juce::String& text, std::optional<Kind> k)
    {
        kinds.push_back (k);
        addButton (kindButtons, text, "mix.pluginKind", [this, k] { setKind (k); });
    };

    addKind (T ("Todos"), {});
    if (forInstrument)      addKind (T ("Instrumentos"), Kind::instrument);
    addKind ("TxSound", Kind::txsound);
    addKind (forInstrument ? T ("Otros VST3") : juce::String ("VST3"), Kind::vst3);
    if (! forInstrument)    addKind (T ("Básicos"), Kind::basic);

    addButton (orderButtons, T ("Fabricante"), "mix.pluginOrder", [this] { setOrder (Order::maker); });
    addButton (orderButtons, T ("Tipo de efecto"), "mix.pluginOrder", [this] { setOrder (Order::type); });
    addButton (orderButtons, T ("Nombre"), "mix.pluginOrder", [this] { setOrder (Order::name); });

    if (settings != nullptr)
    {
        order = (Order) juce::jlimit (0, 2, settings->getIntValue ("txPluginOrder", 0));
        const int k = settings->getIntValue ("txPluginKind", -1);
        if (! forInstrument && k >= 0 && k <= (int) Kind::vst3) kind = (Kind) k;
    }

    if (forInstrument) kind = Kind::instrument;

    search.setTextToShowWhenEmpty (T ("Buscar por nombre, fabricante o tipo"), txui::dim);
    search.setFont (juce::FontOptions (15.0f));
    search.setIndents (8, 6);
    search.addListener (this);
    addAndMakeVisible (search);

    list.setModel (this);
    list.setRowHeight (23);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    list.setWantsKeyboardFocus (false);
    addAndMakeVisible (list);

    scanButton.setButtonText (nothingScanned ? T ("Aún no hay plugins VST3: buscarlos en el equipo…") : T ("Buscar plugins nuevos en el equipo…"));
    scanButton.setWantsKeyboardFocus (false);
    scanButton.onClick = [this] { close (scan); };
    addAndMakeVisible (scanButton);

    HelpCatalog::tag (*this, "mix.plugins");
    rebuild();
    setSize (440, 520);
}

void PluginPicker::show (AppContext& ctx, juce::Component& target, juce::String title, std::vector<Item> items, std::function<void()> scan, bool nothingScanned)
{
    auto p = std::make_unique<PluginPicker> (std::move (title), std::move (items), std::move (scan), nothingScanned,
                                             &ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());
    p->setLookAndFeel (&ctx.lnf);
    p->setBrowse ([&ctx] { ctx.commands.invokeDirectly (Cmd::pluginBrowser, true); });
    juce::CallOutBox::launchAsynchronously (std::move (p), target.getScreenBounds(), nullptr);
}

void PluginPicker::setBrowse (std::function<void()> f)
{
    browseButton.setButtonText (T ("Ver con imágenes…"));
    browseButton.setWantsKeyboardFocus (false);
    browseButton.onClick = [this, f] { close (f); };
    HelpCatalog::tag (browseButton, "plugins.browser");
    addAndMakeVisible (browseButton);
    resized();
}

void PluginPicker::visibilityChanged()
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PluginPicker> (this)] { if (safe != nullptr && safe->isShowing()) safe->search.grabKeyboardFocus(); });
}

void PluginPicker::setFilter (const juce::String& text)
{
    search.setText (text, false);
    rebuild();
}

void PluginPicker::setKind (std::optional<Kind> k)
{
    kind = k;
    if (settings != nullptr && ! forInstrument) settings->setValue ("txPluginKind", k ? (int) *k : -1);
    rebuild();
}

void PluginPicker::setOrder (Order o)
{
    order = o;
    if (settings != nullptr) settings->setValue ("txPluginOrder", (int) o);
    rebuild();
}

juce::String PluginPicker::groupOf (const Item& i) const
{
    if (order == Order::name)   return {};
    if (order == Order::type)   return i.type;
    return i.kind == Kind::txsound ? juce::String ("TxSound") : i.kind == Kind::basic ? T ("Básicos de Studio") : i.maker;
}

void PluginPicker::rebuild()
{
    const auto words = juce::StringArray::fromTokens (plain (search.getText()), " ", {});
    const auto types = PluginTypes::all();
    rows.clear();
    std::vector<int> found;

    for (int i = 0; i < (int) items.size(); ++i)
    {
        auto& it = items[(size_t) i];
        if (kind && it.kind != *kind) continue;
        const auto where = plain (it.name + " " + it.maker + " " + it.type + (it.kind == Kind::basic ? " basicos de studio" : ""));
        bool ok = true;
        for (auto& w : words) ok = ok && where.contains (w);
        if (ok) found.push_back (i);
    }

    // Por fabricante: TxSound, los basicos (o los instrumentos, en su pista) y los demas por orden alfabetico
    const auto place = [&] (const Item& i)
    {
        if (order == Order::name) return 0;
        if (order == Order::type) return types.indexOf (i.type);
        return i.kind == Kind::instrument ? 0 : i.kind == Kind::txsound ? 1 : i.kind == Kind::basic ? 2 : 3;
    };

    std::stable_sort (found.begin(), found.end(), [&] (int x, int y)
    {
        auto& a = items[(size_t) x];
        auto& b = items[(size_t) y];
        if (const int d = place (a) - place (b); d != 0)                                            return d < 0;
        if (order == Order::maker)
        {
            if (a.kind == Kind::basic && b.kind == Kind::basic)                                     return false;     // en su orden
            if (const int d = groupOf (a).compareIgnoreCase (groupOf (b)); d != 0)                  return d < 0;
        }
        return a.name.compareIgnoreCase (b.name) < 0;
    });

    juce::String group;

    for (auto i : found)
    {
        if (const auto g = groupOf (items[(size_t) i]); g != group)
            rows.push_back ({ -1, group = g });

        rows.push_back ({ i, {} });
    }

    for (int i = 0; i < kindButtons.size(); ++i)    kindButtons[i]->setToggleState (kinds[(size_t) i] == kind, juce::dontSendNotification);
    for (int i = 0; i < orderButtons.size(); ++i)   orderButtons[i]->setToggleState (i == (int) order, juce::dontSendNotification);

    list.updateContent();
    list.deselectAllRows();
    list.getVerticalScrollBar().setCurrentRangeStart (0.0);

    if (! words.isEmpty() && ! rows.empty())
        list.selectRow (rows[0].item >= 0 ? 0 : 1, true);           // Intro pone el primero

    list.repaint();
    repaint();
}

juce::StringArray PluginPicker::groups() const
{
    juce::StringArray s;
    for (auto& r : rows) if (r.item < 0) s.add (r.title);
    return s;
}

juce::StringArray PluginPicker::shown
() const
{
    juce::StringArray s;
    for (auto& r : rows) if (r.item >= 0) s.add (items[(size_t) r.item].name);
    return s;
}

void PluginPicker::move (int by)
{
    int r = list.getSelectedRow();
    const int step = by > 0 ? 1 : -1;

    for (int n = std::abs (by); n > 0; --n)
    {
        int next = r + step;
        while (juce::isPositiveAndBelow (next, (int) rows.size()) && rows[(size_t) next].item < 0) next += step;
        if (! juce::isPositiveAndBelow (next, (int) rows.size())) break;
        r = next;
    }

    if (r >= 0) list.selectRow (r);
}

bool PluginPicker::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::downKey)     { move (1); return true; }
    if (k == juce::KeyPress::upKey)       { move (-1); return true; }
    if (k == juce::KeyPress::pageDownKey) { move (12); return true; }
    if (k == juce::KeyPress::pageUpKey)   { move (-12); return true; }
    return false;
}

void PluginPicker::chooseSelected()
{
    if (const int r = list.getSelectedRow(); juce::isPositiveAndBelow (r, (int) rows.size()) && rows[(size_t) r].item >= 0)
        close (items[(size_t) rows[(size_t) r].item].choose);
}

/** Primero se cierra el globo: con uno abierto, Tracktion no abre ventanas de plugins. */
void PluginPicker::close (std::function<void()> then)
{
    if (auto box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();

    if (then)
        juce::Timer::callAfterDelay (60, then);
}

void PluginPicker::listBoxItemClicked (int r, const juce::MouseEvent&)
{
    list.selectRow (r);
    chooseSelected();
}

juce::String PluginPicker::getTooltipForRow (int r)
{
    return juce::isPositiveAndBelow (r, (int) rows.size()) && rows[(size_t) r].item >= 0 ? items[(size_t) rows[(size_t) r].item].tip : juce::String();
}

void PluginPicker::paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (r, (int) rows.size()))
        return;

    const auto& row = rows[(size_t) r];

    if (row.item < 0)
    {
        g.setColour (juce::Colour (0xff20242a));
        g.fillRect (0, 0, w, h);
        g.setColour (row.title == "TxSound" ? txui::accent : txui::dim);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (row.title, 10, 0, w - 20, h, juce::Justification::centredLeft, true);
        return;
    }

    if (selected || list.isRowSelected (r))
    {
        g.setColour (txui::accent.withAlpha (0.25f));
        g.fillRect (0, 0, w, h);
    }

    // A la derecha, lo que no dice el titulo: el tipo o el fabricante
    const auto& it = items[(size_t) row.item];
    const auto side = order == Order::maker ? it.type : it.kind == Kind::basic ? T ("Básico de Studio") : it.maker;
    g.setFont (juce::FontOptions (12.0f));
    g.setColour (txui::dim);
    g.drawText (side, w - 158, 0, 150, h, juce::Justification::centredRight, true);
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (it.name, 20, 0, w - 184, h, juce::Justification::centredLeft, true);
}

void PluginPicker::paint (juce::Graphics& g)
{
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
    g.drawText (title, getLocalBounds().removeFromTop (26).reduced (10, 0), juce::Justification::centredLeft, true);

    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (T ("Ordenar:"), orderRow.withWidth (60).withTrimmedLeft (4), juce::Justification::centredLeft, false);

    if (rows.empty())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (T ("Ninguno coincide"), list.getBounds().removeFromTop (60), juce::Justification::centred, false);
    }
}

void PluginPicker::resized()
{
    auto r = getLocalBounds().reduced (6);
    r.removeFromTop (22);
    search.setBounds (r.removeFromTop (30));

    const auto lay = [] (juce::OwnedArray<juce::TextButton>& b, juce::Rectangle<int> row)
    {
        const int w = row.getWidth() / juce::jmax (1, b.size());
        for (int i = 0; i < b.size(); ++i) b[i]->setBounds (i == b.size() - 1 ? row : row.removeFromLeft (w).withTrimmedRight (3));
    };

    lay (kindButtons, r.removeFromTop (32).withTrimmedTop (5));
    orderRow = r.removeFromTop (29).withTrimmedTop (4);
    lay (orderButtons, orderRow.withTrimmedLeft (62));
    auto bottom = r.removeFromBottom (30).withTrimmedTop (4);
    if (browseButton.isVisible()) browseButton.setBounds (bottom.removeFromRight (150).withTrimmedLeft (4));
    scanButton.setBounds (bottom);
    list.setBounds (r.withTrimmedTop (6).withTrimmedBottom (2));
}

} // namespace txs
