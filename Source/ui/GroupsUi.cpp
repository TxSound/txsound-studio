#include "GroupsUi.h"

namespace txs::GroupsUi
{
using namespace TrackGroups;

juce::Colour colourOf (int id)
{
    static const juce::uint32 c[] { 0xffe8c547, 0xff6fb7ff, 0xff7ddc8a, 0xffff9e6b, 0xffc79bff, 0xff5fd7d0, 0xffff8fb8 };
    return juce::Colour (c[(size_t) (juce::jmax (1, id) - 1) % std::size (c)]);
}

namespace
{
    struct Links : juce::Component
    {
        explicit Links (int now)
        {
            title.setText (T ("Qué se enlaza"), juce::dontSendNotification);
            addAndMakeVisible (title);
            for (auto& c : choices())
            {
                auto* b = boxes.add (new juce::ToggleButton (T (c.name)));
                b->setToggleState ((now & c.link) != 0, juce::dontSendNotification);
                b->setTooltip (T (c.help));
                addAndMakeVisible (b);
            }
            hint.setText (T ("Con Alt pulsado, el cambio es solo para esa pista."), juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, txui::dim);
            hint.setFont (juce::FontOptions (12.0f));
            addAndMakeVisible (hint);
            setSize (400, 24 + 3 * 28 + 24);
        }

        int get() const
        {
            int r = 0;
            for (int i = 0; i < boxes.size(); ++i) if (boxes[i]->getToggleState()) r |= choices()[(size_t) i].link;
            return r;
        }

        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (24));
            hint.setBounds (r.removeFromBottom (24));
            for (int i = 0; i < boxes.size(); ++i)
                boxes[i]->setBounds ((i % 2) * r.getWidth() / 2, r.getY() + (i / 2) * 28, r.getWidth() / 2, 28);
        }

        juce::Label title, hint;
        juce::OwnedArray<juce::ToggleButton> boxes;
    };

    std::vector<te::AudioTrack::Ptr> held (const Tracks& t)
    {
        std::vector<te::AudioTrack::Ptr> r;
        for (auto* x : t) r.push_back (x);
        return r;
    }

    /** «Kick», «Snare» y «OH»: el nombre se escribe. «OH L» y «OH R»: «OH». */
    juce::String suggested (const Tracks& t)
    {
        auto s = t.isEmpty() ? juce::String() : t[0]->getName();
        for (auto* x : t) while (s.isNotEmpty() && ! x->getName().startsWithIgnoreCase (s)) s = s.dropLastCharacters (1);
        s = s.trimCharactersAtEnd (" _-.(");
        return s.length() >= 2 ? s : T ("Grupo");
    }
}

void ask (AppContext& ctx, const Tracks& tracks, int existing)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;

    Group g;
    g.name = suggested (tracks);
    if (existing > 0)
    {
        const auto all = list (*e);
        auto it = std::find_if (all.begin(), all.end(), [&] (auto& x) { return x.id == existing; });
        if (it == all.end()) return;
        g = *it;
    }
    else if (tracks.size() < 2)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::InfoIcon, T ("Enlazar pistas"),
            T ("Elige antes dos o más pistas: Ctrl + clic en sus cabeceras, o Mayús + clic para un tramo.")), nullptr);
        return;
    }

    auto* w = new juce::AlertWindow (existing > 0 ? T ("Grupo ") + g.letter() : T ("Enlazar ") + juce::String (tracks.size()) + T (" pistas"), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", g.name, T ("Nombre"));
    auto links = std::make_shared<Links> (g.links);
    w->addCustomComponent (links.get());
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, w, links, g, e, set = held (tracks)] (int r) mutable
    {
        if (r != 1 || ctx.edit() != e || links->get() == 0) return;

        g.name = w->getTextEditorContents ("name").trim();
        if (g.name.isEmpty()) g.name = T ("Grupo");
        g.links = links->get();
        e->getUndoManager().beginNewTransaction (g.id > 0 ? T ("Cambiar el grupo") : T ("Enlazar pistas"));

        if (g.id > 0) return update (*e, g);
        Tracks t;
        for (auto& x : set) t.add (x.get());
        create (*e, t, g.name, g.links);
    }), true);
}

juce::String toggleAll (te::Edit& e)
{
    if (list (e).empty()) return T ("No hay grupos enlazados: elige varias pistas y Pista > Grupos enlazados > Enlazar las pistas elegidas");
    const bool on = ! anyOn (e);
    setAllOn (e, on);
    return on ? T ("Grupos enlazados: activados") : T ("Grupos enlazados: desactivados");
}

void addToMenu (juce::PopupMenu& menu, AppContext& ctx, te::AudioTrack& clicked, const Tracks& tracks)
{
    auto& e = clicked.edit;
    juce::PopupMenu m;
    const auto set = held (tracks);
    const te::AudioTrack::Ptr one (&clicked);
    auto begin = [&e] (const char* s) { e.getUndoManager().beginNewTransaction (T (s)); };

    m.addItem (T ("Enlazar las ") + juce::String (tracks.size()) + T (" pistas elegidas…"), tracks.size() > 1, false, [&ctx, set] { Tracks t; for (auto& x : set) t.add (x.get()); ask (ctx, t); });

    const auto all = list (e);
    if (! all.empty()) m.addSeparator();

    for (auto& g : all)
    {
        juce::PopupMenu s;
        const auto in = members (e, g.id);
        s.addItem (T ("Activo"), true, g.on, [&e, one, g] { setOn (e, g.id, ! g.on); });
        s.addItem (T ("Nombre y qué se enlaza…"), [&ctx, id = g.id] { ask (ctx, {}, id); });
        s.addSeparator();

        juce::Array<te::AudioTrack*> out;
        for (auto* t : tracks) if (! in.contains (t)) out.add (t);
        if (! out.isEmpty())
            s.addItem (out.size() == 1 ? T ("Añadir «") + out[0]->getName() + T ("»") : T ("Añadir las ") + juce::String (out.size()) + T (" pistas"),
                       [begin, id = g.id, add = held (out)] { begin ("Añadir al grupo"); for (auto& t : add) TrackGroups::add (*t, id); });
        if (in.contains (&clicked))
            s.addItem (T ("Sacar «") + clicked.getName() + T ("»"), [begin, id = g.id, one] { begin ("Sacar del grupo"); takeOut (*one, id); });
        s.addItem (T ("Quitar el grupo"), [begin, &e, one, id = g.id] { begin ("Quitar el grupo"); remove (e, id); });

        juce::PopupMenu::Item item (g.letter() + "  ·  " + g.name + "   (" + juce::String (in.size()) + ")");
        item.subMenu = std::make_unique<juce::PopupMenu> (std::move (s));
        item.isTicked = in.contains (&clicked);
        item.colour = g.on ? colourOf (g.id) : txui::dim;
        m.addItem (std::move (item));
    }

    if (! all.empty())
    {
        m.addSeparator();
        m.addItem (anyOn (e) ? T ("Desactivar todos los grupos") : T ("Activar todos los grupos"), [&e, one] { toggleAll (e); });
    }

    menu.addSubMenu (T ("Grupos enlazados"), m);
}

//==============================================================================
Chip::Chip (AppContext& c, te::AudioTrack& t) : ctx (c), track (&t)
{
    HelpCatalog::tag (*this, "track.groups");
    update();
}

bool Chip::update()
{
    groups = of (*track);
    juce::String now, tip;
    for (auto& g : groups)
    {
        now << g.id << (g.on ? "+" : "-") << g.name << ";";
        tip << (tip.isEmpty() ? "" : "\n") << g.letter() << " · " << g.name << (g.on ? juce::String() : T (" (desactivado)"));
    }
    if (now == look) return false;
    look = now;
    setTooltip (tip);
    repaint();
    if (isVisible() == ! groups.empty()) return false;
    setVisible (! groups.empty());
    return true;
}

void Chip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
    const int n = juce::jmin (2, (int) groups.size());
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));

    for (int i = 0; i < n; ++i)
    {
        auto& x = groups[(size_t) i];
        const auto c = x.on ? colourOf (x.id) : txui::dim;
        const auto b = r.withWidth (r.getWidth() / (float) n).translated ((float) i * r.getWidth() / (float) n, 0.0f).reduced (0.5f, 0.0f);
        g.setColour (c.withAlpha (x.on ? 0.25f : 0.08f));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (c);
        g.drawRoundedRectangle (b, 3.0f, 1.0f);
        g.drawText (i == 1 && groups.size() > 2 ? "+" : x.letter(), b, juce::Justification::centred, false);
    }
}

void Chip::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu m;
    addToMenu (m, ctx, *track, ctx.selectedTracks != nullptr && ctx.selectedTracks().contains (track.get()) ? ctx.selectedTracks() : Tracks { track.get() });

    // Aqui es lo unico que se quiere: sin el submenu de fuera
    juce::PopupMenu::MenuItemIterator it (m);
    if (it.next() && it.getItem().subMenu != nullptr)
        it.getItem().subMenu->showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}
} // namespace txs::GroupsUi
