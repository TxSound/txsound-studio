#include "ChannelEditor.h"
#include "BasicEditor.h"
#include "KeyMenu.h"
#include "MixerView.h"
#include "TrackColours.h"
#include "engine/TrackHelpers.h"

namespace txs
{

namespace
{
constexpr int stripW = 176, headH = 40, tabH = 34;

/** Pestana de un insert: clic, verlo; clic derecho, su menu; el piloto lo apaga y lo enciende. */
struct InsertTab : public juce::Button
{
    InsertTab (te::Plugin& p, int i) : juce::Button (p.getName()), plugin (&p), index (i)
    {
        setWantsKeyboardFocus (false);
        HelpCatalog::tag (*this, "channel.tab");
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        g.setColour (getToggleState() ? txui::accent.withAlpha (0.30f) : juce::Colour (0xff262b32).brighter (over ? 0.12f : 0.0f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (getToggleState() ? txui::accent : txui::border);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (plugin->isEnabled() ? juce::Colour (0xff52c48a) : juce::Colour (0xff4a4f57));
        g.fillEllipse (led().toFloat());
        g.setColour (plugin->isEnabled() ? txui::text : txui::dim);
        g.setFont (juce::FontOptions (13.0f, getToggleState() ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + index)) + "  " + plugin->getName(), getLocalBounds().withTrimmedLeft (24).withTrimmedRight (6), juce::Justification::centredLeft, true);
    }

    juce::Rectangle<int> led() const    { return juce::Rectangle<int> (10, 10).withCentre ({ 14, getHeight() / 2 }); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())                           { if (onMenu) onMenu(); return; }
        if (led().expanded (6, 12).contains (e.getPosition()) && led().expanded (6, 12).contains (e.getMouseDownPosition()))
        {
            setState (juce::Button::buttonNormal);
            plugin->setEnabled (! plugin->isEnabled());
            repaint();
            return;
        }
        juce::Button::mouseUp (e);
    }

    te::Plugin::Ptr plugin;
    const int index;
    std::function<void()> onMenu;
};
}

//==============================================================================
/** Sin inserts, o con «+»: los basicos, con lo que hace cada uno. */
struct ChannelEditor::Starter : public juce::Component
{
    struct Card : public juce::Button
    {
        Card (const juce::String& n, const juce::String& t) : juce::Button (n), text (t)    { setWantsKeyboardFocus (false); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            txui::drawPanel (g, getLocalBounds().reduced (1), 8.0f);
            if (over || down) { g.setColour (txui::accent.withAlpha (down ? 0.25f : 0.12f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f); }
            auto r = getLocalBounds().reduced (14, 10);
            g.setColour (txui::text);
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText (getName(), r.removeFromTop (22), juce::Justification::centredLeft, true);
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (13.0f));
            g.drawFittedText (text, r, juce::Justification::topLeft, juce::jmax (1, r.getHeight() / 16), 1.0f);
        }

        juce::String text;
    };

    explicit Starter (ChannelEditor& o)
    {
        for (auto info : Basics::all())
        {
            const auto help = juce::String::fromUTF8 (info->help);
            auto c = cards.add (new Card (juce::String::fromUTF8 (info->name), help.upToFirstOccurrenceOf (". ", false, false).trimCharactersAtEnd (".") + "."));
            c->onClick = [&o, type = info->type] { o.addBasic (type); };
            HelpCatalog::tag (*c, "channel.add");
            addAndMakeVisible (c);
        }

        auto c = cards.add (new Card (T ("Otro plugin…"), T ("Los TxSound y los VST3 de otros fabricantes, con buscador.")));
        c->onClick = [&o, c] { o.openPicker (*c); };
        HelpCatalog::tag (*c, "mix.plugins");
        addAndMakeVisible (c);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (T ("Añadir un proceso a esta pista"), getLocalBounds().reduced (16, 8).removeFromTop (30), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 8).withTrimmedTop (36);
        constexpr int across = 3;
        const int rows = (cards.size() + across - 1) / across, h = juce::jmin (120, r.getHeight() / juce::jmax (1, rows));
        for (int i = 0; i < cards.size(); ++i)
            cards[i]->setBounds (juce::Rectangle<int> (r.getX() + r.getWidth() * (i % across) / across, r.getY() + h * (i / across), r.getWidth() / across, h).reduced (4));
    }

    juce::OwnedArray<Card> cards;
};

/** Un plugin de fuera se edita en su ventana. */
struct ChannelEditor::External : public juce::Component
{
    explicit External (te::Plugin& p) : plugin (&p)
    {
        open.setButtonText (T ("Abrir su ventana"));
        open.setWantsKeyboardFocus (false);
        open.onClick = [this] { plugin->showWindowExplicitly(); };
        HelpCatalog::tag (open, "channel.tab");
        addAndMakeVisible (open);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().withSizeKeepingCentre (getWidth(), 120).removeFromTop (60);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (plugin->getName(), r.removeFromTop (30), juce::Justification::centred, true);
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (plugin->getVendor(), r, juce::Justification::centred, true);
    }

    void resized() override     { open.setBounds (getLocalBounds().withSizeKeepingCentre (200, 34).translated (0, 40)); }

    te::Plugin::Ptr plugin;
    juce::TextButton open;
};

//==============================================================================
ChannelEditor::ChannelEditor (AppContext& c) : ctx (c)
{
    HelpCatalog::tag (*this, "channel.editor");
    HelpCatalog::tag (tracks, "channel.track");
    HelpCatalog::tag (previous, "channel.track");
    HelpCatalog::tag (next, "channel.track");
    HelpCatalog::tag (add, "channel.add");
    HelpCatalog::tag (key, "mix.key");
    previous.setButtonText (T ("◀"));
    next.setButtonText (T ("▶"));
    add.setButtonText ("+");

    for (auto* b : { &previous, &next, &add, &key })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    tracks.setWantsKeyboardFocus (false);
    addAndMakeVisible (tracks);
    tracks.onChange = [this]
    {
        if (auto e = ctx.edit())
            if (const int i = tracks.getSelectedId() - 1; juce::isPositiveAndBelow (i, trackIds.size()))
                setTrack (te::findAudioTrackForID (*e, trackIds[i]));
    };
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    add.onClick = [this] { showPlugin (nullptr); };
    key.onClick = [this] { if (plugin != nullptr) keyMenu (*plugin).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&key)); };
    setSize (1080, 700);
    startTimerHz (8);
}

ChannelEditor::~ChannelEditor()     { setTrack (nullptr); }

void ChannelEditor::setTrack (te::AudioTrack* t)
{
    if (t == track.get() && t != nullptr)
        return;

    body.reset();
    strip.reset();
    tabs.clear();
    tabsNow.clear();
    plugin = nullptr;
    track = t;

    if (t != nullptr)
    {
        strip = MixerView::createStrip (ctx, *t, [this] { if (onScanPluginsRequested) onScanPluginsRequested(); },
                                        [this] (te::Plugin& p) { showPlugin (&p); return dynamic_cast<BasicPlugin*> (&p) != nullptr; });
        addAndMakeVisible (*strip);
        const auto inserts = TrackHelpers::getInserts (t->pluginList);
        showPlugin (inserts.isEmpty() ? nullptr : inserts.getFirst());
        timerCallback();
    }

    resized();
    repaint();
    if (onTrackChange) onTrackChange();
}

void ChannelEditor::showPlugin (te::Plugin* p)
{
    if (track == nullptr)
        return;

    if (p != nullptr && p == plugin.get() && body != nullptr)
        return;

    body.reset();
    plugin = p;

    if (auto basic = dynamic_cast<BasicPlugin*> (p))    body = createBasicEditor (*basic);
    else if (p != nullptr)                              body = std::make_unique<External> (*p);
    else                                                body = std::make_unique<Starter> (*this);

    addAndMakeVisible (*body);
    tabsNow.clear();
    timerCallback();
    resized();
}

void ChannelEditor::addBasic (const char* type)
{
    if (track == nullptr)
        return;

    track->edit.getUndoManager().beginNewTransaction (T ("Insertar plugin"));

    if (auto p = Basics::create (track->edit, type))
    {
        TrackHelpers::insertPluginAt (track->pluginList, p, juce::jmax (0, TrackHelpers::freeSlot (track->pluginList)), false);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ChannelEditor> (this), p]        // el boton pulsado se va con esto
        {
            if (safe != nullptr && safe->track != nullptr && p->getOwnerTrack() == safe->track.get()) safe->showPlugin (p.get());
        });
    }
}

void ChannelEditor::openPicker (juce::Component& from)
{
    if (track != nullptr)
        MixerView::showPluginMenu (ctx, from, track->pluginList, juce::jmax (0, TrackHelpers::freeSlot (track->pluginList)), false,
                                   [this] { if (onScanPluginsRequested) onScanPluginsRequested(); }, nullptr, {},
                                   [safe = juce::Component::SafePointer<ChannelEditor> (this)] (te::Plugin& p)
                                   {
                                       if (safe != nullptr) safe->showPlugin (&p);
                                       return safe != nullptr && dynamic_cast<BasicPlugin*> (&p) != nullptr;
                                   });
}

void ChannelEditor::insertMenu (te::Plugin& pl)
{
    juce::PopupMenu m;
    te::Plugin::Ptr p (&pl);
    m.addSectionHeader (p->getName());
    m.addItem (p->isEnabled() ? T ("Bypass (desactivar)") : T ("Activar"), [p] { p->setEnabled (! p->isEnabled()); });
    m.addItem (T ("Abrir en su ventana"), [p] { p->showWindowExplicitly(); });
    if (Sidechain::canReceive (*p))
        m.addSubMenu (T ("Llave (sidechain)"), keyMenu (*p));
    m.addSeparator();
    m.addItem (T ("Quitar"), [p]
    {
        TrackHelpers::keepSettings (*p);
        p->edit.getUndoManager().beginNewTransaction (T ("Quitar plugin"));
        TrackHelpers::removeInsert (*p);
    });
    m.showMenuAsync ({});
}

void ChannelEditor::step (int direction)
{
    const int i = trackIds.indexOf (track != nullptr ? track->itemID : te::EditItemID());

    if (auto e = ctx.edit(); e != nullptr && juce::isPositiveAndBelow (i + direction, trackIds.size()))
        setTrack (te::findAudioTrackForID (*e, trackIds[i + direction]));
}

void ChannelEditor::fillTracks()
{
    auto e = ctx.edit();

    if (e == nullptr || tracks.isPopupActive())
        return;

    juce::String now;
    for (auto t : te::getAudioTracks (*e)) now << t->itemID.toString() << t->getName() << (t == track.get() ? "*" : "") << "|";

    if (now == tracksNow)
        return;

    tracksNow = now;
    tracks.clear (juce::dontSendNotification);
    trackIds.clear();

    for (auto t : te::getAudioTracks (*e))
    {
        trackIds.add (t->itemID);
        tracks.addItem (t->getName(), trackIds.size());
    }

    const int i = trackIds.indexOf (track->itemID);
    tracks.setSelectedId (i + 1, juce::dontSendNotification);
    previous.setEnabled (i > 0);
    next.setEnabled (i + 1 < trackIds.size());
    if (onTrackChange) onTrackChange();
    repaint();
}

void ChannelEditor::timerCallback()
{
    if (track == nullptr)
        return;

    if (te::findAudioTrackForID (track->edit, track->itemID) == nullptr)        // eliminada: a la primera que haya
    {
        setTrack (te::getAudioTracks (track->edit).getFirst());
        return;
    }

    fillTracks();
    const auto inserts = TrackHelpers::getInserts (track->pluginList);

    if (plugin != nullptr && ! inserts.contains (plugin.get()))
    {
        showPlugin (inserts.isEmpty() ? nullptr : inserts.getLast());
        return;
    }

    juce::String now (plugin != nullptr ? plugin->itemID.toString() : "+");
    for (auto p : inserts) now << "|" << TrackHelpers::slotOf (*p) << p->itemID.toString() << (p->isEnabled() ? "" : "-");

    if (now != tabsNow)
    {
        tabsNow = now;
        tabs.clear();

        for (int i = 0; i < inserts.size(); ++i)
        {
            auto t = new InsertTab (*inserts[i], TrackHelpers::slotOf (*inserts[i]));
            tabs.add (t);
            t->setToggleState (inserts[i] == plugin.get(), juce::dontSendNotification);
            // Al cambiar de insert se rehacen las pestanas: fuera de su propio clic
            t->onClick = [safe = juce::Component::SafePointer<ChannelEditor> (this), p = te::Plugin::Ptr (inserts[i])]
            { juce::MessageManager::callAsync ([safe, p] { if (safe != nullptr && safe->track != nullptr && p->getOwnerTrack() == safe->track.get()) safe->showPlugin (p.get()); }); };
            t->onMenu = [this, p = te::Plugin::Ptr (inserts[i])] { insertMenu (*p); };
            addAndMakeVisible (t);
        }

        add.setEnabled (inserts.size() < TrackHelpers::maxInserts);
        add.setToggleState (plugin == nullptr, juce::dontSendNotification);
        resized();
    }

    const bool keyed = plugin != nullptr && Sidechain::canReceive (*plugin);

    if (keyed != key.isVisible())
    {
        key.setVisible (keyed);
        resized();
    }

    if (keyed)
    {
        auto s = Sidechain::source (*plugin);
        key.setButtonText (T ("Llave (sidechain): ") + (s != nullptr ? s->getName() : juce::String ("ninguna")));
    }
}

void ChannelEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff101215));

    if (track != nullptr)
    {
        g.setColour (TrackColours::of (*track));
        g.fillRect (stripW + 4, 0, getWidth() - stripW - 4, 4);
    }
}

void ChannelEditor::resized()
{
    auto r = getLocalBounds();
    auto left = r.removeFromLeft (stripW).reduced (2);
    if (strip != nullptr) strip->setBounds (left);

    r.removeFromLeft (4);
    r.removeFromTop (4);
    auto head = r.removeFromTop (headH).reduced (6, 6);
    previous.setBounds (head.removeFromLeft (32));
    head.removeFromLeft (4);
    tracks.setBounds (head.removeFromLeft (240));
    head.removeFromLeft (4);
    next.setBounds (head.removeFromLeft (32));
    if (key.isVisible()) key.setBounds (head.removeFromRight (270));

    auto row = r.removeFromTop (tabH).reduced (6, 2);
    add.setBounds (row.removeFromRight (36));
    const int w = juce::jmin (190, row.getWidth() / juce::jmax (1, tabs.size()));
    for (auto t : tabs) t->setBounds (row.removeFromLeft (w).withTrimmedRight (4));

    if (body != nullptr) body->setBounds (r.withTrimmedTop (2));
}

} // namespace txs
