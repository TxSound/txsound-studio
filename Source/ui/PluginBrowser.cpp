#include "PluginBrowser.h"
#include "PluginShots.h"
#include "engine/PluginShelf.h"
#include "engine/PluginTypes.h"

namespace txs
{

static juce::String plainText (const juce::String& s)
{
    return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúüñ"), "aeiouun");
}

//==============================================================================
class PluginBrowser::Grid : public juce::Component
{
public:
    explicit Grid (PluginBrowser& o) : owner (o)            { HelpCatalog::tag (*this, "plugins.browser"); }

    static constexpr int cardHeight = 158, minWidth = 178;

    int columns() const                                     { return juce::jmax (1, getWidth() / minWidth); }

    void layout (int width)
    {
        const int n = juce::jmax (1, width / minWidth);
        const int rows = ((int) owner.visibleOnes.size() + n - 1) / n;
        setSize (width, juce::jmax (rows * cardHeight, 90));
        repaint();
    }

    juce::Rectangle<int> boundsOf (int i) const
    {
        const int n = columns(), w = getWidth() / n;
        return { (i % n) * w, (i / n) * cardHeight, w, cardHeight };
    }

    int indexAt (juce::Point<int> p) const
    {
        const int n = columns(), c = p.x / juce::jmax (1, getWidth() / n), i = (p.y / cardHeight) * n + c;
        return p.x >= 0 && p.y >= 0 && c < n && juce::isPositiveAndBelow (i, (int) owner.visibleOnes.size()) ? i : -1;
    }

    void paint (juce::Graphics& g) override
    {
        if (owner.visibleOnes.empty())
        {
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (T ("Ninguno coincide"), getLocalBounds().removeFromTop (90), juce::Justification::centred);
            return;
        }

        const auto clip = g.getClipBounds();

        for (int i = 0; i < (int) owner.visibleOnes.size(); ++i)
            if (const auto b = boundsOf (i); b.intersects (clip))
                drawCard (g, i, b.reduced (5));
    }

    void drawCard (juce::Graphics& g, int i, juce::Rectangle<int> r)
    {
        const auto& e = owner.entries[(size_t) owner.visibleOnes[(size_t) i]];
        const bool on = i == owner.current;
        g.setColour (juce::Colour (on ? 0xff26323c : 0xff1c2026));
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (on ? txui::accent : txui::border);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 5.0f, on ? 1.6f : 1.0f);

        auto text = r.removeFromBottom (38).reduced (8, 2);
        const auto area = r.reduced (6).withTrimmedBottom (-2);
        g.setColour (juce::Colour (0xff101317));
        g.fillRect (area);

        auto found = owner.pictures.find (e.id);
        if (found == owner.pictures.end())
            found = owner.pictures.emplace (e.id, PluginShots::get (owner.ctx.studio.getEngine(), e.id)).first;

        if (found->second.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImageWithin (found->second, area.getX(), area.getY(), area.getWidth(), area.getHeight(), juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
        }
        else
        {
            g.setColour (txui::dim.withAlpha (0.45f));
            g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
            g.drawText (e.name.substring (0, 1).toUpperCase(), area.withTrimmedBottom (20), juce::Justification::centred);
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (T ("Ábrelo y saldrá su imagen"), area.withTrimmedTop (area.getHeight() - 24), juce::Justification::centred);
        }

        g.setColour (txui::text);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (e.name, text.removeFromTop (18), juce::Justification::centredLeft, true);
        g.setColour (e.kind == PluginPicker::Kind::vst3 ? txui::dim : txui::accent);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText ((e.kind == PluginPicker::Kind::basic ? T ("Básico de Studio") : e.maker) + T ("  ·  ") + e.type, text, juce::Justification::centredLeft, true);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        const int i = indexAt (m.getPosition());
        owner.select (i);
        if (i >= 0 && m.mods.isPopupMenu()) owner.menuFor (i);
    }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        if (const int i = indexAt (m.getPosition()); i >= 0 && ! m.mods.isPopupMenu()) owner.choose (i);
    }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        const int i = indexAt (m.getMouseDownPosition());

        if (i < 0 || m.mods.isPopupMenu() || m.getDistanceFromDragStart() < 8 || owner.isDragAndDropActive())
            return;

        const auto card = boundsOf (i).reduced (5);
        auto image = createComponentSnapshot (card, true, 0.6f);
        image.multiplyAllAlphas (0.75f);
        owner.startDragging (PluginCatalog::dragOf (owner.entries[(size_t) owner.visibleOnes[(size_t) i]]), this, juce::ScaledImage (image), true);
    }

private:
    PluginBrowser& owner;
};

//==============================================================================
PluginBrowser::PluginBrowser (AppContext& c, std::function<te::AudioTrack*()> s, std::function<void()> scan)
    : ctx (c), selected (std::move (s)), grid (std::make_unique<Grid> (*this))
{
    HelpCatalog::tag (*this, "plugins.browser");

    for (auto [text, g] : { std::pair (T ("Todos"), Group::all), { T ("Efectos"), Group::effects }, { T ("Instrumentos"), Group::instruments },
                            { juce::String ("TxSound"), Group::txsound }, { T ("Básicos"), Group::basics } })
    {
        auto b = groups.add (new juce::TextButton (text));
        b->setWantsKeyboardFocus (false);
        b->onClick = [this, g = g] { setGroup (g); };
        HelpCatalog::tag (*b, "mix.pluginKind");
        addAndMakeVisible (b);
    }

    for (auto* box : { &makers, &types })
    {
        HelpCatalog::tag (*box, "plugins.filter");
        box->setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
    }

    makers.onChange = [this] { maker = makers.getSelectedId() > 1 ? makers.getText() : juce::String(); rebuild(); };
    types.onChange = [this] { type = types.getSelectedId() > 1 ? types.getText() : juce::String(); rebuild(); };

    HelpCatalog::tag (search, "plugins.browser");
    search.setTextToShowWhenEmpty (T ("Buscar por nombre, fabricante o tipo"), txui::dim);
    search.setFont (juce::FontOptions (15.0f));
    search.setIndents (8, 5);
    search.onTextChange = [this] { rebuild(); };
    search.onReturnKey = [this] { choose (juce::jmax (0, current)); };
    addAndMakeVisible (search);

    scanButton.setButtonText (T ("Buscar plugins nuevos…"));
    scanButton.setWantsKeyboardFocus (false);
    scanButton.onClick = std::move (scan);
    HelpCatalog::tag (scanButton, "plugins.scan");
    addAndMakeVisible (scanButton);

    message.setFont (juce::FontOptions (12.5f));
    addAndMakeVisible (message);

    view.setViewedComponent (grid.get(), false);
    view.setScrollBarsShown (true, false);
    view.setWantsKeyboardFocus (false);
    addAndMakeVisible (view);

    setWantsKeyboardFocus (true);
    PluginShots::changes().addChangeListener (this);
    ctx.studio.getEngine().getPluginManager().knownPluginList.addChangeListener (this);
    refresh();
    setSize (780, 560);
    startTimer (400);
}

PluginBrowser::~PluginBrowser()
{
    ctx.studio.getEngine().getPluginManager().knownPluginList.removeChangeListener (this);
    PluginShots::changes().removeChangeListener (this);
}

void PluginBrowser::changeListenerCallback (juce::ChangeBroadcaster* b)
{
    if (b == &PluginShots::changes())
    {
        pictures.clear();
        grid->repaint();
    }
    else
        refresh();
}

/** Pista de destino, y los plugins que se activan o desactivan con la ventana abierta. */
void PluginBrowser::timerCallback()
{
    juce::String signature = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getValue ("txPluginsOff");

    if (signature != listSignature)
        refresh();

    if (messageUntil != 0 && juce::Time::getMillisecondCounter() < messageUntil)
        return;

    auto* t = ctx.edit() != nullptr && selected ? selected() : nullptr;
    const auto text = ctx.edit() == nullptr ? T ("Abre una sesión para poner plugins.")
                    : t != nullptr ? T ("Doble clic: en «") + t->getName() + T ("». O arrástralo a una pista.") : T ("Arrástralo a una pista, o elige una y haz doble clic.");

    if (messageUntil != 0 || text != lastTarget)
    {
        messageUntil = 0;
        lastTarget = text;
        message.setColour (juce::Label::textColourId, txui::dim);
        message.setText (text, juce::dontSendNotification);
    }
}

void PluginBrowser::say (const juce::String& s, bool warning)
{
    messageUntil = juce::Time::getMillisecondCounter() + 5000;
    message.setColour (juce::Label::textColourId, warning ? juce::Colour (0xffe0a030) : txui::text);
    message.setText (s, juce::dontSendNotification);
}

void PluginBrowser::refresh()
{
    auto& engine = ctx.studio.getEngine();
    listSignature = engine.getPropertyStorage().getPropertiesFile().getValue ("txPluginsOff");
    entries = PluginCatalog::all (engine);
    std::stable_sort (entries.begin(), entries.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });

    juce::StringArray m, t;
    for (auto& e : entries) { m.addIfNotAlreadyThere (e.maker); t.addIfNotAlreadyThere (e.type); }
    m.sort (true);

    const auto fill = [] (juce::ComboBox& box, const juce::String& everything, const juce::StringArray& values, juce::String& now)
    {
        box.clear (juce::dontSendNotification);
        box.addItem (everything, 1);
        for (int i = 0; i < values.size(); ++i) box.addItem (values[i], i + 2);
        if (! values.contains (now)) now.clear();
        box.setSelectedId (now.isEmpty() ? 1 : values.indexOf (now) + 2, juce::dontSendNotification);
    };

    juce::StringArray ordered;                      // los tipos, en su orden de siempre
    for (auto& x : PluginTypes::all()) if (t.contains (x)) ordered.add (x);
    for (auto& x : t) ordered.addIfNotAlreadyThere (x);
    fill (makers, T ("Todos los fabricantes"), m, maker);
    fill (types, T ("Todos los tipos"), ordered, type);
    rebuild();
}

void PluginBrowser::rebuild()
{
    const auto before = juce::isPositiveAndBelow (current, (int) visibleOnes.size()) && juce::isPositiveAndBelow (visibleOnes[(size_t) current], (int) entries.size())
                          ? entries[(size_t) visibleOnes[(size_t) current]].id : juce::String();
    const auto words = juce::StringArray::fromTokens (plainText (search.getText()), " ", {});
    visibleOnes.clear();
    current = -1;

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        using K = PluginPicker::Kind;

        if ((group == Group::effects && e.instrument) || (group == Group::instruments && ! e.instrument) || (group == Group::txsound && e.kind != K::txsound)
             || (group == Group::basics && e.kind != K::basic) || (maker.isNotEmpty() && e.maker != maker) || (type.isNotEmpty() && e.type != type))
            continue;

        const auto where = plainText (e.name + " " + e.maker + " " + e.type);
        bool ok = true;
        for (auto& w : words) ok = ok && where.contains (w);
        if (! ok) continue;
        if (e.id == before) current = (int) visibleOnes.size();
        visibleOnes.push_back (i);
    }

    if (current < 0 && ! words.isEmpty() && ! visibleOnes.empty())
        current = 0;                                // Intro pone el primero

    for (int i = 0; i < groups.size(); ++i)
        groups[i]->setToggleState (i == (int) group, juce::dontSendNotification);

    grid->layout (juce::jmax (100, view.getWidth() - view.getScrollBarThickness()));
}

void PluginBrowser::setGroup (Group g)              { group = g; rebuild(); }

void PluginBrowser::setFilter (const juce::String& text, const juce::String& m, const juce::String& t)
{
    search.setText (text, false);
    maker = m;
    type = t;
    refresh();
}

juce::StringArray PluginBrowser::shown() const
{
    juce::StringArray s;
    for (auto i : visibleOnes) s.add (entries[(size_t) i].name);
    return s;
}

int PluginBrowser::numPictures() const
{
    int n = 0;
    for (auto i : visibleOnes) n += PluginShots::has (ctx.studio.getEngine(), entries[(size_t) i].id) ? 1 : 0;
    return n;
}

void PluginBrowser::select (int i)
{
    current = juce::isPositiveAndBelow (i, (int) visibleOnes.size()) ? i : -1;

    if (current >= 0)
    {
        const auto b = grid->boundsOf (current);
        const int y = view.getViewPositionY();
        if (b.getY() < y)                                       view.setViewPosition (0, b.getY());
        else if (b.getBottom() > y + view.getViewHeight())      view.setViewPosition (0, b.getBottom() - view.getViewHeight());
    }

    grid->repaint();
}

void PluginBrowser::choose (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) visibleOnes.size()))
        return;

    select (i);
    const auto e = entries[(size_t) visibleOnes[(size_t) i]];

    if (const auto problem = PluginCatalog::put (ctx, e, selected ? selected() : nullptr); problem.isNotEmpty())
        say (problem, true);
}

void PluginBrowser::menuFor (int i)
{
    const auto e = entries[(size_t) visibleOnes[(size_t) i]];
    auto safe = juce::Component::SafePointer<PluginBrowser> (this);
    juce::PopupMenu m;
    m.addSectionHeader (e.name);
    m.addItem (T ("Ponerlo en la pista elegida"), ctx.edit() != nullptr, false, [safe, i] { if (safe != nullptr) safe->choose (i); });
    m.addItem (T ("Ponerlo en el master"), ctx.edit() != nullptr && ! e.instrument, false, [safe, e]
    {
        if (safe == nullptr) return;
        if (const auto problem = PluginCatalog::put (safe->ctx, e, nullptr, true); problem.isNotEmpty()) safe->say (problem, true);
    });
    m.addSeparator();
    m.addItem (T ("Sacar otra imagen la próxima vez que se abra"), PluginShots::has (ctx.studio.getEngine(), e.id), false, [safe, e]
    {
        if (safe != nullptr) PluginShots::forget (safe->ctx.studio.getEngine(), e.id);
    });

    if (e.vst)
        m.addItem (T ("No usar este plugin"), [safe, e]
        {
            if (safe == nullptr) return;
            PluginShelf::disable (safe->ctx.studio.getEngine(), *e.vst);
            safe->refresh();
            safe->say (T ("«") + e.name + T ("» desactivado. Se vuelve a activar en Ajustes > Plugins."));
        });

    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

bool PluginBrowser::keyPressed (const juce::KeyPress& k)
{
    const int n = grid->columns(), last = (int) visibleOnes.size() - 1;
    const auto go = [&] (int by) { select (juce::jlimit (0, juce::jmax (0, last), current < 0 ? 0 : current + by)); return true; };

    if (k == juce::KeyPress::rightKey)      return go (1);
    if (k == juce::KeyPress::leftKey)       return go (-1);
    if (k == juce::KeyPress::downKey)       return go (n);
    if (k == juce::KeyPress::upKey)         return go (-n);
    if (k == juce::KeyPress::returnKey)     { choose (current); return true; }
    return false;
}

void PluginBrowser::paint (juce::Graphics& g)       { g.fillAll (juce::Colour (0xff15181c)); }

void PluginBrowser::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (30);
    makers.setBounds (top.removeFromRight (180).withTrimmedLeft (6));
    types.setBounds (top.removeFromRight (160).withTrimmedLeft (6));
    search.setBounds (top);
    auto row = r.removeFromTop (34).withTrimmedTop (6);
    for (auto* b : groups) b->setBounds (row.removeFromLeft (juce::jmin (112, r.getWidth() / groups.size())).withTrimmedRight (4));
    auto bottom = r.removeFromBottom (32).withTrimmedTop (6);
    scanButton.setBounds (bottom.removeFromRight (180));
    message.setBounds (bottom);
    view.setBounds (r.withTrimmedTop (6));
    grid->layout (juce::jmax (100, view.getWidth() - view.getScrollBarThickness()));
}

} // namespace txs
