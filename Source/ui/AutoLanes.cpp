#include "AutoLanes.h"
#include "EditView.h"

namespace txs
{

using Mode = Automation::Mode;
using Kind = Automation::Kind;

static te::TimePosition pos (double s)      { return te::TimePosition::fromSeconds (juce::jmax (0.0, s)); }

//==============================================================================
namespace AutoUi
{
juce::Colour colourOf (Mode m)
{
    switch (m)
    {
        case Mode::off:     return juce::Colour (0xff6b737e);
        case Mode::read:    return juce::Colour (0xff4caf6a);
        case Mode::touch:
        case Mode::latch:   return juce::Colour (0xffe8c547);
        case Mode::write:   return txui::hot;
    }

    return txui::dim;
}

juce::Colour colourOf (const Automation::Item& i)
{
    switch (i.kind)
    {
        case Kind::volume:  return juce::Colour (0xff6fb7ff);
        case Kind::pan:     return juce::Colour (0xffffb14a);
        case Kind::mute:    return juce::Colour (0xffe0708a);
        case Kind::send:    return juce::Colour (0xffb48ae6);
        case Kind::plugin:  return juce::Colour (0xff5fd0b4);
    }

    return txui::accent;
}

void addModes (juce::PopupMenu& m, te::Edit& e, te::AudioTrack* t)
{
    const std::pair<Mode, const char*> modes[] = {
        { Mode::off,   "Apagada: no se lee ni se escribe" },
        { Mode::read,  "Lectura: los controles siguen la curva" },
        { Mode::touch, "Toque: escribe mientras tocas el control" },
        { Mode::latch, "Enganche: escribe desde que tocas hasta parar" },
        { Mode::write, "Escritura: escribe todo mientras se reproduce" } };

    for (auto& [mode, text] : modes)
        m.addColouredItem (1000 + (int) mode, T (text), colourOf (mode).brighter (0.3f), true, Automation::mode (e, t) == mode);
}

juce::PopupMenu chooser (te::AudioTrack& t, const juce::String& current, std::function<void (juce::String)> chosen)
{
    juce::PopupMenu m;
    te::AudioTrack::Ptr track (&t);
    const auto items = Automation::items (t.edit, &t);
    bool hasMute = false, sends = false;

    auto add = [&] (juce::PopupMenu& menu, const Automation::Item& i)
    {
        const auto key = Automation::key (*i.param);
        menu.addItem (i.name + (i.param->hasAutomationPoints() ? T ("  •") : juce::String()), true, key == current, [chosen, key] { chosen (key); });
    };

    for (auto& i : items)
    {
        if (i.kind == Kind::plugin)
            continue;

        if (i.kind == Kind::send && ! std::exchange (sends, true))
            m.addSeparator();

        hasMute = hasMute || i.kind == Kind::mute;
        add (m, i);

        if (i.kind == Kind::pan && std::none_of (items.begin(), items.end(), [] (auto& o) { return o.kind == Kind::mute; }))
            m.addItem ("Mute", [track, chosen]
            {
                if (auto p = Automation::ensureMute (*track))
                    chosen (Automation::key (*p->param));
            });
    }

    // Un menu por plugin (y, si tiene muchos parametros, de 30 en 30)
    for (size_t i = 0; i < items.size();)
    {
        if (items[i].kind != Kind::plugin)
        {
            ++i;
            continue;
        }

        const auto owner = items[i].param->getOwnerID();
        size_t end = i;

        while (end < items.size() && items[end].param->getOwnerID() == owner)
            ++end;

        juce::PopupMenu sub;

        for (size_t from = i; from < end; from += 30)
        {
            juce::PopupMenu block;
            const size_t to = juce::jmin (end, from + 30);

            for (size_t n = from; n < to; ++n)
                add (end - i > 30 ? block : sub, items[n]);

            if (end - i > 30)
                sub.addSubMenu (items[from].name + T (" … ") + items[to - 1].name, block);
        }

        if (std::exchange (sends, false) || i == 0 || items[i - 1].kind != Kind::plugin)
            m.addSeparator();

        m.addSubMenu (items[i].group, sub);
        i = end;
    }

    return m;
}
} // namespace AutoUi

//==============================================================================
//  Boton del modo
//==============================================================================
AutoModeButton::AutoModeButton (std::function<te::Edit*()> edit, te::AudioTrack* t)
    : juce::Button ("auto"), getEdit (std::move (edit)), track (t)
{
    setWantsKeyboardFocus (false);
    HelpCatalog::tag (*this, "auto.mode");
}

void AutoModeButton::update()
{
    auto e = getEdit();

    if (e == nullptr)
        return;

    const auto m = Automation::mode (*e, track.get());
    bool w = false;

    if (auto a = Automation::of (*e); a != nullptr && m >= Mode::touch && a->isWriting())
        for (auto& i : Automation::items (*e, track.get()))
            w = w || a->writingPass (*i.param) != nullptr;

    if (m != shown || w != writing)
    {
        shown = m;
        writing = w;
        repaint();
    }
}

void AutoModeButton::clicked()
{
    auto e = getEdit();

    if (e == nullptr)
        return;

    juce::PopupMenu m;
    m.addSectionHeader (T ("Automatización de ") + (track != nullptr ? track->getName() : juce::String ("Master")));
    AutoUi::addModes (m, *e, track.get());
    m.addSeparator();

    if (track != nullptr)
        m.addItem (1, T ("Ver sus carriles"), true, ! Automation::lanes (*track).isEmpty());

    m.addItem (2, T ("Borrar toda su automatización"), Automation::hasAny (*e, track.get()));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                     [safe = juce::Component::SafePointer<AutoModeButton> (this)] (int r)
    {
        auto ed = safe != nullptr ? safe->getEdit() : nullptr;

        if (ed == nullptr || r == 0)
            return;

        auto t = safe->track.get();

        if (r >= 1000)
            Automation::setMode (*ed, t, (Mode) (r - 1000));
        else if (r == 1)
            Automation::toggleLanes (*t);
        else if (r == 2)
        {
            ed->getUndoManager().beginNewTransaction (T ("Borrar automatización"));
            Automation::clear (*ed, t);
        }

        safe->update();
    });
}

void AutoModeButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto c = AutoUi::colourOf (shown);
    const bool full = shown >= Mode::touch && (writing || shown == Mode::write);
    g.setColour (full ? c : c.withAlpha (over || down ? 0.34f : 0.2f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (c.withAlpha (0.8f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (full ? (shown == Mode::write ? juce::Colours::white : juce::Colours::black) : shown == Mode::off ? txui::dim : txui::text);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawFittedText (Automation::modeName (shown), getLocalBounds().reduced (3, 1), juce::Justification::centred, 1, 0.7f);
}

//==============================================================================
//  Cabecera de carril
//==============================================================================
AutoLaneHeader::AutoLaneHeader (te::AudioTrack& t, int i) : track (&t), index (i)
{
    key = Automation::lanes (t)[i];

    for (auto& x : Automation::items (t.edit, &t))
        if (Automation::key (*x.param) == key)
            item = x;

    HelpCatalog::tag (*this, "auto.lane");
    name.setButtonText (item.param == nullptr ? T ("(ya no está)") : item.group.isEmpty() ? item.name : item.name + "  ·  " + item.group);
    name.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    name.setColour (juce::TextButton::textColourOffId, item.param != nullptr ? AutoUi::colourOf (item) : txui::dim);

    // Cambian los carriles, y con ellos esta cabecera: despues del clic
    auto later = [t = track] (std::function<void (juce::StringArray&)> f)
    {
        juce::MessageManager::callAsync ([t, f]
        {
            auto l = Automation::lanes (*t);
            f (l);
            Automation::setLanes (*t, l);
        });
    };

    name.onClick = [this, later]
    {
        AutoUi::chooser (*track, key, [later, n = index] (juce::String k) { later ([k, n] (juce::StringArray& l) { l.set (n, k); }); })
            .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name));
    };
    add.onClick = [this, later]
    {
        AutoUi::chooser (*track, {}, [later, n = index] (juce::String k) { later ([k, n] (juce::StringArray& l) { l.insert (n + 1, k); }); })
            .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add));
    };
    close.onClick = [later, n = index] { later ([n] (juce::StringArray& l) { l.remove (n); }); };
    add.setTooltip (T ("Añadir otro carril"));
    close.setTooltip (T ("Cerrar el carril (la curva no se borra)"));

    for (auto b : { &name, &add, &close })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    value.setFont (juce::FontOptions (12.0f));
    value.setColour (juce::Label::textColourId, txui::text);
    value.setJustificationType (juce::Justification::centredRight);
    value.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (value);
    update();
}

void AutoLaneHeader::update()
{
    if (item.param != nullptr)
        value.setText (Automation::valueText (item, item.param->getCurrentBaseValue()), juce::dontSendNotification);
}

void AutoLaneHeader::resized()
{
    auto r = getLocalBounds().reduced (2, 4);
    auto top = r.removeFromTop (22);
    close.setBounds (top.removeFromRight (24).reduced (1));
    add.setBounds (top.removeFromRight (28).reduced (1));
    name.setBounds (top);
    value.setBounds (r.removeFromTop (20));
}

void AutoLaneHeader::paint (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillRect (getLocalBounds());
    g.setColour (txui::border.withAlpha (0.7f));
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
}

//==============================================================================
//  Dibujar y editar
//==============================================================================
juce::Rectangle<float> AutoLaneEditor::area (int n) const
{
    auto& l = view.getAutoLanes()[(size_t) n];
    return { 0.0f, (float) (l.top - view.getScrollY()), 1.0e6f, (float) EditView::autoHeight };
}

te::AutomatableParameter* AutoLaneEditor::param (int n) const
{
    auto& all = view.getAutoLanes();
    return juce::isPositiveAndBelow (n, (int) all.size()) ? all[(size_t) n].item.param.get() : nullptr;
}

float AutoLaneEditor::yOf (int n, float v) const
{
    auto r = area (n).reduced (0.0f, 6.0f);
    return r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, param (n)->valueRange.convertTo0to1 (v));
}

float AutoLaneEditor::valueAt (int n, float y, bool magnet) const
{
    auto p = param (n);

    // Cerca de 0 dB, del centro... se queda en el valor de fabrica
    if (auto d = p->getDefaultValue(); magnet && d && std::abs (y - yOf (n, *d)) < 3.5f)
        return *d;

    auto r = area (n).reduced (0.0f, 6.0f);
    return p->snapToState (p->valueRange.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight())));
}

float AutoLaneEditor::lineAt (int n, double t) const
{
    auto p = param (n);
    return p->hasAutomationPoints() ? p->getCurve().getValueAt (pos (t)) : p->getCurrentBaseValue();
}

double AutoLaneEditor::timeAt (const juce::MouseEvent& m) const
{
    return juce::jmax (0.0, view.snap (param (lane)->getEdit(), view.xToTime ((float) m.x), m.mods));
}

bool AutoLaneEditor::inRange (int n, float x) const
{
    return marked.end > marked.start && view.getAutoLanes()[(size_t) n].key == marked.key
            && x >= view.timeToX (marked.start) && x <= view.timeToX (marked.end);
}

AutoLaneEditor::Hit AutoLaneEditor::hit (juce::Point<float> p) const
{
    Hit h;
    auto& all = view.getAutoLanes();

    for (int i = 0; i < (int) all.size(); ++i)
        if (area (i).contains (juce::jmax (0.0f, p.x), p.y))
            h.lane = i;

    auto q = param (h.lane);

    if (q == nullptr)
        return h;

    auto& c = q->getCurve();
    const bool mute = all[(size_t) h.lane].item.kind == Kind::mute;
    float best = 7.0f;

    for (int i = c.indexBefore (pos (view.xToTime (p.x - 9.0f))), n = c.getNumPoints(); i < n; ++i)
    {
        if (i < 0)
            continue;

        const float x = view.timeToX (c.getPointTime (i).inSeconds());

        if (x > p.x + 8.0f)
            break;

        if (mute)
        {
            if (i + 1 < n && std::abs (x - p.x) < 6.0f && c.getPointTime (i) == c.getPointTime (i + 1) && c.getPointValue (i) != c.getPointValue (i + 1))
                h.edge = i;
        }
        else if (const float d = p.getDistanceFrom ({ x, yOf (h.lane, c.getPointValue (i)) }); d < best)
        {
            best = d;
            h.point = i;
        }
    }

    h.onLine = ! mute && std::abs (p.y - yOf (h.lane, lineAt (h.lane, view.xToTime (p.x)))) < 5.0f;
    return h;
}

//==============================================================================
void AutoLaneEditor::paint (juce::Graphics& g, int width, int height)
{
    auto& all = view.getAutoLanes();

    for (int n = 0; n < (int) all.size(); ++n)
    {
        auto r = area (n).withWidth ((float) width);

        if (r.getBottom() < 0.0f || r.getY() > (float) height)
            continue;

        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillRect (r);
        g.setColour (txui::border.withAlpha (0.7f));
        g.drawHorizontalLine ((int) r.getY(), 0.0f, r.getRight());

        auto p = param (n);

        if (p == nullptr)
            continue;

        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (r.toNearestInt());
        auto& e = p->getEdit();
        auto& info = all[(size_t) n];
        auto& c = p->getCurve();
        const bool off = Automation::mode (e, info.track.get()) == Mode::off || Automation::isSuspended (e);
        const auto colour = off ? txui::dim : AutoUi::colourOf (info.item);
        const bool mute = info.item.kind == Kind::mute;

        // Valor de fabrica (0 dB, centro)
        if (auto d = p->getDefaultValue(); d && ! mute)
        {
            const float y = yOf (n, *d);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (0.0f, y, r.getWidth(), 1.0f);
        }

        if (inRange (n, view.timeToX (marked.start)))
        {
            g.setColour (txui::accent.withAlpha (0.16f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (view.timeToX (marked.start), r.getY(), view.timeToX (marked.end), r.getBottom()));
        }

        // La curva: solo lo que se ve
        juce::Path line;
        const int num = c.getNumPoints();
        const int first = juce::jmax (0, c.indexBefore (pos (view.xToTime (0.0f))));

        if (num == 0)
        {
            const float y = yOf (n, p->getCurrentBaseValue());
            const float dashes[] { 5.0f, 4.0f };
            g.setColour (colour.withAlpha (0.55f));
            g.drawDashedLine ({ 0.0f, y, r.getWidth(), y }, dashes, 2, 1.2f);
        }
        else
        {
            const float left = juce::jmin (-2.0f, view.timeToX (c.getPointTime (first).inSeconds()));
            line.startNewSubPath (left, yOf (n, c.getPointValue (first)));

            for (int i = first; i < num; ++i)
            {
                const float x = view.timeToX (c.getPointTime (i).inSeconds());
                line.lineTo (x, yOf (n, c.getPointValue (i)));

                if (x > r.getWidth() + 2.0f)
                    break;
            }

            if (line.getCurrentPosition().x < r.getWidth())
                line.lineTo (r.getWidth() + 2.0f, line.getCurrentPosition().y);

            if (mute)
            {
                // Los tramos callados, rellenos
                g.setColour (colour.withAlpha (0.3f));

                for (int i = first; i < num; ++i)
                    if (c.getPointValue (i) > 0.5f)
                    {
                        const float a = i == 0 ? -2.0f : view.timeToX (c.getPointTime (i).inSeconds());
                        const float b = i + 1 < num ? view.timeToX (c.getPointTime (i + 1).inSeconds()) : r.getWidth() + 2.0f;
                        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, r.getY() + 6.0f, b, r.getBottom() - 6.0f));
                    }
            }
            else
            {
                auto fill = line;
                fill.lineTo (fill.getCurrentPosition().x, r.getBottom());
                fill.lineTo (left, r.getBottom());
                fill.closeSubPath();
                g.setColour (colour.withAlpha (0.10f));
                g.fillPath (fill);
            }

            g.setColour (colour);
            g.strokePath (line, juce::PathStrokeType (1.6f));

            if (! mute)
                for (int i = first; i < num; ++i)
                {
                    const float x = view.timeToX (c.getPointTime (i).inSeconds());

                    if (x > r.getWidth() + 5.0f)
                        break;

                    const bool hot = (over.lane == n && over.point == i) || (drag == Drag::point && lane == n && index == i);
                    const float s = hot ? 4.5f : 3.0f;
                    g.setColour (hot ? juce::Colours::white : colour);
                    g.fillEllipse (x - s, yOf (n, c.getPointValue (i)) - s, s * 2.0f, s * 2.0f);
                }
        }

        // Lo que se esta escribiendo ahora mismo
        if (auto a = Automation::of (e))
            if (auto pass = a->writingPass (*p); pass != nullptr && ! pass->points.empty())
            {
                juce::Path live;
                live.startNewSubPath (view.timeToX (pass->points.front().time), yOf (n, pass->points.front().value));

                for (auto& q : pass->points)
                    live.lineTo (view.timeToX (q.time), yOf (n, q.value));

                const float now = view.timeToX (e.getTransport().getPosition().inSeconds());
                live.lineTo (juce::jmax (now, live.getCurrentPosition().x), live.getCurrentPosition().y);
                g.setColour (txui::hot);
                g.strokePath (live, juce::PathStrokeType (2.2f));
            }

        if (drag == Drag::mutePaint && lane == n)
        {
            g.setColour (colour.withAlpha (startValue > 0.5f ? 0.12f : 0.4f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (view.timeToX (juce::jmin (from, to)), r.getY() + 6.0f,
                                                                    view.timeToX (juce::jmax (from, to)), r.getBottom() - 6.0f));
        }

        // Valor del punto que se senala o se arrastra
        const int shown = drag == Drag::point && lane == n ? index : drag == Drag::none && over.lane == n ? over.point : -1;

        if (juce::isPositiveAndBelow (shown, num))
        {
            const auto text = Automation::valueText (info.item, c.getPointValue (shown));
            const float x = view.timeToX (c.getPointTime (shown).inSeconds()), y = yOf (n, c.getPointValue (shown));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            auto box = juce::Rectangle<float> (x + 8.0f, juce::jlimit (r.getY() + 2.0f, r.getBottom() - 18.0f, y - 18.0f), 74.0f, 16.0f);
            if (box.getRight() > r.getWidth()) box.setX (x - 82.0f);
            g.setColour (juce::Colours::black.withAlpha (0.75f));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (juce::Colours::white);
            g.drawText (text, box, juce::Justification::centred);
        }
    }
}

//==============================================================================
bool AutoLaneEditor::mouseMove (const juce::MouseEvent& m, juce::MouseCursor& cursor)
{
    over = hit (m.position);

    if (over.lane < 0)
        return false;

    auto p = param (over.lane);
    const bool mute = p != nullptr && view.getAutoLanes()[(size_t) over.lane].item.kind == Kind::mute;

    cursor = p == nullptr ? juce::MouseCursor::NormalCursor
           : m.mods.isAltDown() ? juce::MouseCursor::IBeamCursor
           : over.edge >= 0 ? juce::MouseCursor::LeftRightResizeCursor
           : over.point >= 0 ? juce::MouseCursor::PointingHandCursor
           : inRange (over.lane, m.position.x) || over.onLine ? juce::MouseCursor::UpDownResizeCursor
           : mute ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::CrosshairCursor;
    return true;
}

void AutoLaneEditor::begin()
{
    if (! std::exchange (moved, true))
        param (lane)->getEdit().getUndoManager().beginNewTransaction (T ("Editar automatización"));
}

void AutoLaneEditor::changed (int n)
{
    auto& l = view.getAutoLanes()[(size_t) n];
    l.item.param->updateStream();
    Automation::refreshBypass (l.track->edit, l.track.get());
}

bool AutoLaneEditor::mouseDown (const juce::MouseEvent& m)
{
    const auto h = hit (m.position);
    drag = Drag::none;

    if (h.lane < 0)
    {
        marked = {};
        return false;
    }

    lane = h.lane;
    index = -1;
    moved = false;
    startY = m.position.y;
    auto p = param (lane);
    auto& info = view.getAutoLanes()[(size_t) lane];
    view.selectTrack (info.track.get());

    if (p == nullptr)
        return true;

    if (auto a = Automation::of (p->getEdit()); a != nullptr && a->writingPass (*p) != nullptr)
        return true;        // se esta escribiendo: no se toca

    if (m.mods.isPopupMenu())
    {
        showMenu (lane, h.point);
        return true;
    }

    from = to = timeAt (m);

    if (m.mods.isAltDown())
    {
        if (h.point >= 0)
        {
            begin();
            p->getCurve().removePoint (h.point);
            changed (lane);
            return true;
        }

        marked = {};
        drag = Drag::mark;
        return true;
    }

    if (inRange (lane, m.position.x))
    {
        drag = Drag::range;
        return true;
    }

    marked = {};

    if (info.item.kind == Kind::mute)
    {
        index = h.edge;
        drag = h.edge >= 0 ? Drag::muteEdge : Drag::mutePaint;
        startValue = lineAt (lane, view.xToTime (m.position.x));
        return true;
    }

    if (h.point >= 0)
    {
        index = h.point;
        drag = Drag::point;
        return true;
    }

    // En la linea: si se arrastra se mueve entera; si solo es un clic, un punto (al soltar)
    if (h.onLine && p->hasAutomationPoints())
    {
        auto& c = p->getCurve();
        const int before = c.indexBefore (pos (view.xToTime (m.position.x)));
        index = before;
        startValue = before >= 0 ? c.getPointValue (before) : 0.0f;
        otherValue = before + 1 < c.getNumPoints() ? c.getPointValue (before + 1) : 0.0f;
        drag = Drag::line;
        return true;
    }

    begin();
    index = p->getCurve().addPoint (pos (from), valueAt (lane, m.position.y, ! m.mods.isCommandDown()), 0.0f);
    changed (lane);
    drag = Drag::point;
    return true;
}

bool AutoLaneEditor::mouseDrag (const juce::MouseEvent& m)
{
    auto p = param (lane);

    if (drag == Drag::none || p == nullptr)
        return drag != Drag::none;

    if (! moved && m.getDistanceFromDragStart() < 3)
        return true;

    auto& c = p->getCurve();
    const double t = timeAt (m);
    const float shift = p->valueRange.convertTo0to1 (valueAt (lane, m.position.y, false)) - p->valueRange.convertTo0to1 (valueAt (lane, startY, false));
    auto shifted = [&] (float v) { return p->valueRange.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, p->valueRange.convertTo0to1 (v) + shift)); };

    switch (drag)
    {
        case Drag::point:
            begin();
            index = c.movePoint (index, pos (t), valueAt (lane, m.position.y, ! m.mods.isCommandDown()), false);
            break;

        case Drag::line:
            begin();
            if (index >= 0)                         c.setPointValue (index, shifted (startValue));
            if (index + 1 < c.getNumPoints())       c.setPointValue (index + 1, shifted (otherValue));
            break;

        case Drag::mark:
            to = t;
            marked = { view.getAutoLanes()[(size_t) lane].key, juce::jmin (from, to), juce::jmax (from, to) };
            return true;

        case Drag::range:
            if (! moved)
            {
                // Dos puntos en cada borde: el de fuera se queda y el de dentro se mueve con el tramo
                begin();
                const float a = lineAt (lane, marked.start), b = lineAt (lane, marked.end);
                c.addPoint (pos (marked.start), a, 0.0f);
                index = c.addPoint (pos (marked.start), a, 0.0f);
                const int last = c.addPoint (pos (marked.end), b, 0.0f);
                c.addPoint (pos (marked.end), b, 0.0f);
                values.clear();
                for (int i = index; i <= last; ++i) values.push_back (c.getPointValue (i));
            }

            for (size_t i = 0; i < values.size(); ++i)
                c.setPointValue (index + (int) i, shifted (values[i]));
            break;

        case Drag::muteEdge:
        {
            begin();
            const double lo = index > 0 ? c.getPointTime (index - 1).inSeconds() : 0.0;
            const double hi = index + 2 < c.getNumPoints() ? c.getPointTime (index + 2).inSeconds() : 1.0e9;
            const auto at = pos (juce::jlimit (lo, hi, t));
            const float v1 = c.getPointValue (index), v2 = c.getPointValue (index + 1);

            if (at > c.getPointTime (index))
            {
                c.movePoint (index + 1, at, v2, false);
                c.movePoint (index, at, v1, false);
            }
            else
            {
                c.movePoint (index, at, v1, false);
                c.movePoint (index + 1, at, v2, false);
            }
            break;
        }

        case Drag::mutePaint:
            to = t;
            return true;

        case Drag::none:
            break;
    }

    changed (lane);
    return true;
}

bool AutoLaneEditor::mouseUp (const juce::MouseEvent& m)
{
    const auto was = std::exchange (drag, Drag::none);
    auto p = param (lane);

    if (was == Drag::none || p == nullptr)
        return was != Drag::none;

    if (was == Drag::line && ! moved)
    {
        begin();
        p->getCurve().addPoint (pos (from), lineAt (lane, from), 0.0f);
        changed (lane);
    }
    else if (was == Drag::mutePaint && std::abs (to - from) > 0.005)
    {
        begin();
        const float v = startValue > 0.5f ? 0.0f : 1.0f;
        const double a = juce::jmin (from, to), b = juce::jmax (from, to);
        Automation::replaceRegion (*p, a, b, { { a, v }, { b, v } }, 0.0, 0.0f);
        changed (lane);
    }

    over = hit (m.position);
    return true;
}

bool AutoLaneEditor::mouseDoubleClick (const juce::MouseEvent& m)
{
    const auto h = hit (m.position);
    drag = Drag::none;

    if (h.lane >= 0 && h.point >= 0)
    {
        lane = h.lane;
        moved = false;
        begin();
        param (lane)->getCurve().removePoint (h.point);
        changed (lane);
        over = {};
    }

    return h.lane >= 0;
}

bool AutoLaneEditor::deleteRange()
{
    auto& all = view.getAutoLanes();

    for (int i = 0; i < (int) all.size(); ++i)
        if (marked.end > marked.start && all[(size_t) i].key == marked.key && all[(size_t) i].item.param != nullptr)
        {
            lane = i;
            moved = false;
            begin();
            Automation::deleteRegion (*all[(size_t) i].item.param, marked.start, marked.end);
            changed (i);
            marked = {};
            return true;
        }

    return false;
}

void AutoLaneEditor::clear()
{
    drag = Drag::none;
    lane = index = -1;
    over = {};
    marked = {};
}

//==============================================================================
void AutoLaneEditor::showMenu (int n, int point)
{
    auto& info = view.getAutoLanes()[(size_t) n];
    te::AutomatableParameter::Ptr p (info.item.param);
    te::AudioTrack::Ptr t (info.track);
    auto item = info.item;
    juce::PopupMenu m;
    m.addSectionHeader (item.name);

    if (point >= 0)
    {
        const double time = p->getCurve().getPointTime (point).inSeconds();
        m.addItem (T ("Escribir su valor…  (") + Automation::valueText (item, p->getCurve().getPointValue (point)) + ")",
                   [this, p, item, time] { askValue (p, item, time); });
        m.addItem (T ("Quitar el punto"), [p, point, t]
        {
            p->getEdit().getUndoManager().beginNewTransaction (T ("Editar automatización"));
            if (point < p->getCurve().getNumPoints()) p->getCurve().removePoint (point);
            p->updateStream();
        });
        m.addSeparator();
    }

    m.addItem (T ("Quitar los puntos del tramo marcado (Supr)"), marked.end > marked.start && marked.key == info.key, false,
               [safe = juce::Component::SafePointer<EditView> (&view)] { if (safe != nullptr) safe->deleteSelection(); });
    m.addItem (T ("Quitar toda la curva"), p->hasAutomationPoints(), false, [p]
    {
        p->getEdit().getUndoManager().beginNewTransaction (T ("Borrar automatización"));
        Automation::deleteRegion (*p, 0.0, 1.0e9);
    });
    m.addSeparator();
    m.addItem (T ("Cerrar el carril (la curva no se borra)"), [t, key = info.key]
    {
        auto l = Automation::lanes (*t);
        l.removeString (key);
        Automation::setLanes (*t, l);
    });
    m.showMenuAsync ({});
}

void AutoLaneEditor::askValue (te::AutomatableParameter::Ptr p, Automation::Item item, double time)
{
    const bool db = item.kind == Kind::volume || item.kind == Kind::send;
    auto* w = new juce::AlertWindow (item.name, db ? T ("Nivel en dB:") : item.kind == Kind::pan ? T ("De -100 (izquierda) a 100 (derecha):") : T ("Valor:"),
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("v", {});
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, p, item, db, time] (int r)
    {
        const auto text = w->getTextEditorContents ("v").trim().replaceCharacter (',', '.');

        if (r == 0 || text.isEmpty())
            return;

        const float v = db ? te::decibelsToVolumeFaderPosition (text.getFloatValue())
                      : item.kind == Kind::pan ? juce::jlimit (-1.0f, 1.0f, text.getFloatValue() / 100.0f) : p->stringToValue (text);
        auto& c = p->getCurve();

        for (int i = 0; i < c.getNumPoints(); ++i)
            if (std::abs (c.getPointTime (i).inSeconds() - time) < 1.0e-6)
            {
                p->getEdit().getUndoManager().beginNewTransaction (T ("Editar automatización"));
                c.setPointValue (i, p->getValueRange().clipValue (v));
                p->updateStream();
                break;
            }
    }), true);
}

} // namespace txs
