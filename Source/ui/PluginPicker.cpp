#include "PluginPicker.h"

namespace txs
{

/** Sin tildes ni mayusculas, para que «ecualizador» y «Ecualización» se encuentren igual. */
static juce::String plain (const juce::String& s)
{
    return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúüñ"), "aeiouun");
}

PluginPicker::PluginPicker (juce::String t, std::vector<Item> i, std::function<void()> s, bool nothingScanned)
    : title (std::move (t)), items (std::move (i)), scan (std::move (s))
{
    search.setTextToShowWhenEmpty (T ("Buscar por nombre o fabricante"), txui::dim);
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
    setFilter ({});
    setSize (380, 460);
}

void PluginPicker::show (AppContext& ctx, juce::Component& target, juce::String title, std::vector<Item> items, std::function<void()> scan, bool nothingScanned)
{
    auto p = std::make_unique<PluginPicker> (std::move (title), std::move (items), std::move (scan), nothingScanned);
    p->setLookAndFeel (&ctx.lnf);
    juce::CallOutBox::launchAsynchronously (std::move (p), target.getScreenBounds(), nullptr);
}

void PluginPicker::visibilityChanged()
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PluginPicker> (this)] { if (safe != nullptr && safe->isShowing()) safe->search.grabKeyboardFocus(); });
}

void PluginPicker::setFilter (const juce::String& text)
{
    const auto words = juce::StringArray::fromTokens (plain (text), " ", {});
    rows.clear();
    juce::String group;

    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto where = plain (items[(size_t) i].name + " " + items[(size_t) i].group);
        bool ok = true;
        for (auto& w : words) ok = ok && where.contains (w);

        if (! ok)
            continue;

        if (items[(size_t) i].group != group)
            rows.push_back ({ -1, group = items[(size_t) i].group });

        rows.push_back ({ i, {} });
    }

    list.updateContent();
    list.deselectAllRows();
    list.getVerticalScrollBar().setCurrentRangeStart (0.0);

    if (text.trim().isNotEmpty() && rows.size() > 1)
        list.selectRow (1, true);           // Intro pone el primero

    list.repaint();
    repaint();
}

juce::StringArray PluginPicker::shown() const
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

    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (items[(size_t) row.item].name, 20, 0, w - 28, h, juce::Justification::centredLeft, true);
}

void PluginPicker::paint (juce::Graphics& g)
{
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
    g.drawText (title, getLocalBounds().removeFromTop (26).reduced (10, 0), juce::Justification::centredLeft, true);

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
    scanButton.setBounds (r.removeFromBottom (30).withTrimmedTop (4));
    list.setBounds (r.withTrimmedTop (6).withTrimmedBottom (2));
}

} // namespace txs
