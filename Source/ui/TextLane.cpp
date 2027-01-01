#include "TextLane.h"
#include "EditView.h"
#include "engine/SessionTimecode.h"

namespace txs
{
static constexpr int laneHeight = 40;

//==============================================================================
class TextLane::Header : public juce::Component
{
public:
    explicit Header (TextLane& l) : lane (l)
    {
        HelpCatalog::tag (*this, "text.track");
        HelpCatalog::tag (open, "text.panel");
        HelpCatalog::tag (look, "text.style");

        for (auto* b : { &open, &look })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        open.onClick = [this] { if (lane.onPanel) lane.onPanel(); };
        look.onClick = [this]
        {
            juce::PopupMenu m;
            addStyleItems (m, lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), [this] { if (lane.onStyleChange) lane.onStyleChange(); });
            m.addSeparator();
            m.addItem (T ("Ocultar la pista de textos"), [this] { lane.ctx.commands.invokeDirectly (Cmd::textTrack, true); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&look));
        };
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour colour (0xffffc94d);
        g.fillAll (juce::Colour (0xff20242a));
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.16f), 0.0f, 0.0f, colour.withAlpha (0.0f), (float) getWidth() * 0.85f, 0.0f, false));
        g.fillRect (getLocalBounds());
        g.setColour (colour);
        g.fillRect (0, 0, 8, getHeight() - 1);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (T ("Textos"), 16, 0, 60, getHeight(), juce::Justification::centredLeft);
        g.setColour (txui::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedRight (8).withSizeKeepingCentre (getWidth() - 8, 22).withX (0);
        look.setBounds (r.removeFromRight (62).reduced (2, 0));
        open.setBounds (r.removeFromRight (56).reduced (2, 0));
    }

private:
    TextLane& lane;
    juce::TextButton open { "Lista" }, look { "Aspecto" };
};

//==============================================================================
class TextLane::Strip : public juce::Component
{
public:
    explicit Strip (TextLane& l) : lane (l), view (l.owner) { HelpCatalog::tag (*this, "text.track"); }

    juce::Rectangle<float> boundsOf (const Texts::Item& i) const
    {
        const float a = view.timeToX (i.start()), b = view.timeToX (i.end());
        return { a, 3.0f, juce::jmax (3.0f, b - a), (float) getHeight() - 7.0f };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff171a1f));
        auto e = lane.ctx.edit();
        if (e == nullptr) return;

        for (auto& i : Texts::items (*e))
        {
            const auto r = boundsOf (i);
            if (r.getRight() < 0.0f || r.getX() > (float) getWidth()) continue;

            const auto colour = Texts::kindOf (*e, i.kind()).colour;
            const bool on = lane.chosen.contains (i.id());
            g.setColour (colour.withAlpha (on ? 0.42f : 0.2f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (on ? juce::Colours::white : colour);
            g.drawRoundedRectangle (r, 3.0f, on ? 1.6f : 1.0f);
            g.setColour (colour);
            g.fillRect (r.withWidth (3.0f));

            auto t = r.withLeft (juce::jmax (r.getX(), 0.0f)).reduced (7.0f, 1.0f);
            if (t.getWidth() < 14.0f) continue;
            g.setColour (txui::text);
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (i.text().replaceCharacter ('\n', ' '), t.getSmallestIntegerContainer(), juce::Justification::centredLeft, 2, 1.0f);
        }

        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (view.timeToX (e->getTransport().getPosition().inSeconds()) - 0.5f, 0.0f, 1.0f, (float) getHeight()));
        g.setColour (txui::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    enum class Mode { none, move, trimStart, trimEnd };
    struct Hit { Texts::Item item; Mode mode = Mode::none; };

    Hit at (juce::Point<float> p) const
    {
        if (auto e = lane.ctx.edit())
        {
            const auto all = Texts::items (*e);
            for (int i = all.size(); --i >= 0;)
                if (const auto r = boundsOf (all[i]); r.contains (p))
                {
                    const float edge = juce::jmin (7.0f, r.getWidth() / 4.0f);
                    return { all[i], p.x < r.getX() + edge ? Mode::trimStart : p.x > r.getRight() - edge ? Mode::trimEnd : Mode::move };
                }
        }
        return {};
    }

    void mouseMove (const juce::MouseEvent& m) override
    {
        const auto h = at (m.position);
        HelpCatalog::tag (*this, h.mode == Mode::none ? "text.track" : "text.item");
        setMouseCursor (h.mode == Mode::none ? juce::MouseCursor::NormalCursor : h.mode == Mode::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        auto e = lane.ctx.edit();
        lane.closeEditor (true);
        mode = Mode::none;
        dragged = false;
        moving.clear();
        if (e == nullptr) return;

        const double t = juce::jmax (0.0, view.xToTime (m.position.x));
        const auto h = at (m.position);
        view.clearTimeSelection();
        view.setVideoActive (false);
        view.getVideoLane().deselect();
        lane.ctx.selection().deselectAll();

        if (h.mode == Mode::none)
        {
            lane.chosen.clear();

            if (m.mods.isPopupMenu())
            {
                juce::PopupMenu menu;
                const double here = view.snap (*e, t, m.mods);
                menu.addItem (T ("Nuevo texto aquí"), [this, here] { lane.addAt (here); });
                menu.addItem (T ("Lista de textos, guion y transcripción…"), [this] { if (lane.onPanel) lane.onPanel(); });
                menu.addSeparator();
                menu.addItem (T ("Ocultar la pista de textos"), [this] { lane.ctx.commands.invokeDirectly (Cmd::textTrack, true); });
                return menu.showMenuAsync ({});
            }

            e->getTransport().setPosition (te::TimePosition::fromSeconds (view.snap (*e, t, m.mods)));
            return repaint();
        }

        if (! m.mods.isPopupMenu() && (m.mods.isShiftDown() || m.mods.isCommandDown()))
        {
            if (lane.chosen.contains (h.item.id())) lane.chosen.removeString (h.item.id());
            else lane.select (h.item, true);
            return repaint();
        }

        if (! lane.chosen.contains (h.item.id())) lane.select (h.item, false);
        repaint();

        if (m.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            lane.addItemMenu (menu, h.item, t);
            return menu.showMenuAsync ({});
        }

        item = h.item;
        mode = h.mode;
        grab = view.xToTime (m.position.x);
        start = item.start();
        end = item.end();
        for (auto& i : lane.selected()) moving.push_back ({ i, i.start(), i.length() });
    }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        auto e = lane.ctx.edit();
        if (e == nullptr || mode == Mode::none || ! item.isValid() || (! dragged && std::abs (m.getDistanceFromDragStartX()) < 3)) return;

        if (! dragged)
            e->getUndoManager().beginNewTransaction (mode == Mode::move ? T ("Mover texto") : T ("Recortar texto"));

        dragged = true;
        view.scrollForDrag (view.toLanes (*this, m.getPosition()), view.toLanes (*this, m.getMouseDownPosition()), true, false);
        const double dt = view.xToTime (m.position.x) - grab, frame = tc::frameToSeconds (1, SessionTc::rate (*e));

        if (mode == Mode::move)
        {
            double first = start;
            for (auto& x : moving) first = juce::jmin (first, x.start);
            const double delta = juce::jmax (view.snap (*e, start + dt, m.mods) - start, -first);
            for (auto& x : moving) if (x.item.isValid()) Texts::setRange (*e, x.item, x.start + delta, x.length);
        }
        else if (mode == Mode::trimStart)
        {
            const double a = juce::jlimit (0.0, end - frame, view.snap (*e, start + dt, m.mods));
            Texts::setRange (*e, item, a, end - a);
        }
        else Texts::setRange (*e, item, start, juce::jmax (frame, view.snap (*e, end + dt, m.mods) - start));

        repaint();
    }

    void mouseUp (const juce::MouseEvent& m) override
    {
        if (! dragged && mode != Mode::none && item.isValid() && ! m.mods.isAnyModifierKeyDown()) lane.select (item, false);
        clear();
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        auto e = lane.ctx.edit();
        if (e == nullptr) return;
        if (const auto h = at (m.position); h.mode != Mode::none) lane.editText (h.item);
        else lane.addAt (view.snap (*e, juce::jmax (0.0, view.xToTime (m.position.x)), m.mods));
    }

    void clear()
    {
        item = {};
        moving.clear();
        mode = Mode::none;
    }

private:
    TextLane& lane;
    EditView& view;
    Texts::Item item;
    Mode mode = Mode::none;
    bool dragged = false;
    double start = 0.0, end = 0.0, grab = 0.0;
    struct Moving { Texts::Item item; double start, length; };
    std::vector<Moving> moving;
};

//==============================================================================
TextLane::TextLane (EditView& o, AppContext& c) : owner (o), ctx (c)
{
    strip = std::make_unique<Strip> (*this);
    header = std::make_unique<Header> (*this);
    addAndMakeVisible (*strip);
    addAndMakeVisible (*header);
    setInterceptsMouseClicks (false, true);
}

TextLane::~TextLane() = default;

void TextLane::sessionChanged()
{
    closeEditor (false);
    chosen.clear();
    strip->clear();
    lastLook = {};
}

int TextLane::wantedHeight() const
{
    auto e = ctx.edit();
    return e != nullptr && Texts::isTrackShown (*e) ? laneHeight : 0;
}

void TextLane::resized()
{
    auto r = getLocalBounds();
    header->setBounds (r.removeFromLeft (EditView::headerWidth).withTrimmedRight (1));
    strip->setBounds (r);
}

void TextLane::refresh()
{
    auto e = ctx.edit();
    if (e == nullptr || getHeight() == 0) return;

    // Al elegir otra cosa, los textos dejan de estar elegidos: asi Suprimir solo borra lo ultimo que se ha tocado
    if (! chosen.isEmpty() && (ctx.selection().getNumObjectsSelected() > 0 || owner.getVideoLane().hasSelection())) chosen.clear();

    juce::String look;
    look << owner.xToTime (0.0f) << "|" << owner.timeToX (1.0) << "|" << chosen.joinIntoString (",");
    for (auto& i : Texts::items (*e)) look << "|" << i.id() << i.text() << i.start() << "," << i.length() << Texts::kindOf (*e, i.kind()).colour.toString();

    const float x = owner.timeToX (e->getTransport().getPosition().inSeconds());
    if (look != lastLook) strip->repaint();
    else if (std::abs (x - lastCursor) > 0.05f)
        for (float at : { x, lastCursor }) strip->repaint ((int) at - 2, 0, 5, strip->getHeight());

    lastLook = look;
    lastCursor = x;
}

juce::Array<Texts::Item> TextLane::selected() const
{
    juce::Array<Texts::Item> r;
    if (auto e = ctx.edit(); e != nullptr && ! chosen.isEmpty())
        for (auto& i : Texts::items (*e)) if (chosen.contains (i.id())) r.add (i);
    return r;
}

void TextLane::select (const Texts::Item& i, bool add)
{
    if (! add) chosen.clear();
    chosen.addIfNotAlreadyThere (i.id());
}

void TextLane::removeSelected()
{
    auto e = ctx.edit();
    const auto all = selected();
    if (e == nullptr || all.isEmpty()) return;
    e->getUndoManager().beginNewTransaction (T ("Quitar textos"));
    for (auto& i : all) Texts::remove (*e, i);
    chosen.clear();
}

//==============================================================================
Texts::Item TextLane::addAt (double t)
{
    auto e = ctx.edit();
    if (e == nullptr) return {};

    // Hasta el siguiente, si esta cerca
    double length = 2.0;
    for (auto& i : Texts::items (*e)) if (i.start() > t + 0.01) { length = juce::jlimit (0.4, 2.0, i.start() - t); break; }

    const auto kind = e->state.getProperty ("txTextLastKind").toString();
    e->getUndoManager().beginNewTransaction (T ("Nuevo texto"));
    auto i = Texts::add (*e, t, length, T ("Texto"), kind);
    Texts::showTrack (*e, true);
    select (i, false);
    owner.resized();
    refresh();
    if (strip->isShowing()) editText (i);
    return i;
}

void TextLane::editText (const Texts::Item& i)
{
    closeEditor (true);
    if (! i.isValid()) return;

    editing = i.id();
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (juce::FontOptions (13.0f));
    editor->setText (i.text(), juce::dontSendNotification);
    auto r = strip->boundsOf (i).getSmallestIntegerContainer();
    r = r.withX (juce::jlimit (0, juce::jmax (0, strip->getWidth() - 260), r.getX())).withWidth (juce::jmax (260, r.getWidth())).withHeight (strip->getHeight() - 8);
    strip->addAndMakeVisible (*editor);
    editor->setBounds (r.getIntersection (strip->getLocalBounds()));
    HelpCatalog::tag (*editor, "text.item");

    auto later = [this] (bool keep) { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TextLane> (this), keep] { if (sp != nullptr) sp->closeEditor (keep); }); };
    editor->onReturnKey = [later] { later (true); };
    editor->onEscapeKey = [later] { later (false); };
    editor->onFocusLost = [later] { later (true); };
    editor->selectAll();
    if (isShowing()) editor->grabKeyboardFocus();
}

void TextLane::closeEditor (bool keep)
{
    if (editor == nullptr) return;
    auto box = std::move (editor);
    const auto text = box->getText().trim();

    if (auto e = ctx.edit(); e != nullptr && keep)
        if (auto i = Texts::find (*e, editing); i.isValid() && text.isNotEmpty() && text != i.text())
        {
            e->getUndoManager().beginNewTransaction (T ("Cambiar texto"));
            Texts::setText (*e, i, text);
        }

    editing = {};
    strip->repaint();
}

void TextLane::addItemMenu (juce::PopupMenu& menu, const Texts::Item& i, double t)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    auto safe = juce::Component::SafePointer<TextLane> (this);

    auto act = [safe, e] (const juce::String& step, std::function<void (te::Edit&, juce::Array<Texts::Item>)> f)
    {
        return [safe, e, step, f]
        {
            if (safe == nullptr || safe->ctx.edit() != e) return;
            const auto all = safe->selected();
            if (all.isEmpty()) return;
            e->getUndoManager().beginNewTransaction (step);
            f (*e, all);
            safe->refresh();
        };
    };

    menu.addItem (T ("Escribir…"), [safe, i] { if (safe != nullptr && i.isValid()) safe->editText (i); });

    juce::PopupMenu which;
    for (auto& k : Texts::kinds (*e))
    {
        juce::PopupMenu::Item x (k.name);
        x.colour = k.colour;
        x.isTicked = k.id == i.kind();
        x.itemID = -1;
        x.action = act (T ("Tipo de texto"), [id = k.id] (te::Edit& ed, juce::Array<Texts::Item> all)
        {
            for (auto& a : all) Texts::setKind (ed, a, id);
            ed.state.setProperty ("txTextLastKind", id, nullptr);
        });
        which.addItem (x);
    }
    menu.addSubMenu (T ("Tipo y color"), which);
    menu.addSeparator();
    menu.addItem (T ("Dividir aquí"), t > i.start() && t < i.end(), false, act (T ("Dividir texto"), [i, t] (te::Edit& ed, juce::Array<Texts::Item>) { if (i.isValid()) Texts::split (ed, i, t); }));
    menu.addItem (T ("Unir con el siguiente"), act (T ("Unir textos"), [i] (te::Edit& ed, juce::Array<Texts::Item>) { if (i.isValid()) Texts::joinNext (ed, i); }));
    menu.addItem (T ("Empezar en el cursor"), act (T ("Mover texto"), [i] (te::Edit& ed, juce::Array<Texts::Item> all)
    {
        if (! i.isValid()) return;
        const double by = ed.getTransport().getPosition().inSeconds() - i.start();
        for (auto& a : all) Texts::setRange (ed, a, a.start() + by, a.length());
    }));
    menu.addSeparator();
    menu.addItem (T ("Quitar"), [safe] { if (safe != nullptr) safe->removeSelected(); });
}

void TextLane::addStyleItems (juce::PopupMenu& m, juce::PropertiesFile& p, std::function<void()> onChange)
{
    using Style = Texts::Style;
    const auto now = Style::load (p);
    auto set = [&p, onChange] (std::function<void (Style&)> f) { return [&p, onChange, f] { auto s = Style::load (p); f (s); s.save (p); if (onChange) onChange(); }; };

    m.addItem (T ("Textos sobre la imagen"), true, now.on, set ([] (Style& s) { s.on = ! s.on; }));
    juce::PopupMenu which;
    for (auto [w, name] : { std::pair (Style::Show::all, T ("Todo")), { Style::Show::narration, T ("Solo la locución") }, { Style::Show::totales, T ("Solo los Totales") } })
        which.addItem (name, true, now.show == w, set ([w = w] (Style& s) { s.show = w; }));
    m.addSubMenu (T ("Qué textos salen"), which);
    m.addSeparator();

    juce::PopupMenu cue;
    for (auto [c, name] : { std::pair (Style::Cue::none, T ("Ninguno")), { Style::Cue::streamer, T ("Barra que cruza la imagen") }, { Style::Cue::count, T ("Cuenta atrás") }, { Style::Cue::both, T ("Los dos") } })
        cue.addItem (name, true, now.cue == c, set ([c = c] (Style& s) { s.cue = c; }));
    cue.addSectionHeader (T ("Con cuánta antelación"));
    for (double x : { 1.0, 1.5, 2.0, 3.0, 4.0, 5.0 })
        cue.addItem (juce::String (x, x == 1.5 ? 1 : 0).replaceCharacter ('.', ',') + " s", true, std::abs (now.cueSeconds - x) < 0.01, set ([x] (Style& s) { s.cueSeconds = x; }));
    m.addSubMenu (T ("Aviso de entrada"), cue);

    juce::PopupMenu size;
    for (auto [n, name] : { std::pair (0, T ("Pequeño")), { 1, T ("Normal") }, { 2, T ("Grande") }, { 3, T ("Muy grande") } })
        size.addItem (name, true, now.size == n, set ([n = n] (Style& s) { s.size = n; }));
    m.addSubMenu (T ("Tamaño"), size);
    m.addItem (T ("Arriba en la imagen"), true, now.top, set ([] (Style& s) { s.top = ! s.top; }));
    m.addItem (T ("Fondo oscuro detrás"), true, now.box, set ([] (Style& s) { s.box = ! s.box; }));
    m.addItem (T ("Ver también el siguiente, atenuado"), true, now.next, set ([] (Style& s) { s.next = ! s.next; }));
}
} // namespace txs
