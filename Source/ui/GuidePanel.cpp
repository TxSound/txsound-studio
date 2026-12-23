#include "GuidePanel.h"
#include "UiScale.h"
#include "Dialogs.h"
#include "engine/Templates.h"

namespace txs
{

//==============================================================================
Spotlight::Spotlight()
{
    setInterceptsMouseClicks (false, false);
    setWantsKeyboardFocus (false);
    setAccessible (false);
}

void Spotlight::point (juce::Component* c, juce::Rectangle<int> area)
{
    if (c == on.getComponent() && area == part && c != nullptr) return;

    on = c;
    part = area;
    since = juce::Time::getMillisecondCounterHiRes();

    if (c == nullptr)
    {
        stopTimer();
        setVisible (false);
        if (auto p = getParentComponent()) p->removeChildComponent (this);
        return;
    }

    startTimerHz (20);
    place();
}

void Spotlight::place()
{
    auto c = on.getComponent();
    auto top = c != nullptr ? c->getTopLevelComponent() : nullptr;

    if (top == nullptr || top == c || ! c->isShowing())
    {
        setVisible (false);
        return;
    }

    if (getParentComponent() != top)
        top->addChildComponent (this);

    // Solo lo que se ve de el: puede estar a medias dentro de una zona con desplazamiento
    auto r = top->getLocalArea (c, part.isEmpty() ? c->getLocalBounds() : part);
    for (auto p = c->getParentComponent(); p != nullptr && p != top; p = p->getParentComponent())
        r = r.getIntersection (top->getLocalArea (p, p->getLocalBounds()));

    if (r.getWidth() < 4 || r.getHeight() < 4)
    {
        setVisible (false);
        return;
    }

    setBounds (r.expanded (7).getIntersection (top->getLocalBounds()));
    setVisible (true);
    if (top->getChildComponent (top->getNumChildComponents() - 1) != this) toFront (false);
}

void Spotlight::timerCallback()
{
    place();
    if (juce::Time::getMillisecondCounterHiRes() - since < 6200.0) repaint();       // late al principio y luego se queda quieto
}

void Spotlight::paint (juce::Graphics& g)
{
    const double t = (juce::Time::getMillisecondCounterHiRes() - since) * 0.001;
    const float beat = t < 6.0 ? 0.5f + 0.5f * (float) std::cos (t * 6.2832) : 0.0f;
    const auto r = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (txui::warm.withAlpha (0.10f * beat));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (txui::warm.withAlpha (0.25f + 0.25f * beat));
    g.drawRoundedRectangle (r, 7.0f, 5.0f);
    g.setColour (txui::warm);
    g.drawRoundedRectangle (r, 7.0f, 2.0f);
}

//==============================================================================
/** Lo que se desplaza: textos y tarjetas, uno debajo de otro. */
class GuidePanel::Body : public juce::Component
{
public:
    struct Item : juce::Component { virtual int heightFor (int w) = 0; int gap = 8; };

    struct Text : Item
    {
        Text (const juce::String& s, float size, juce::Colour c, bool bold = false)
        {
            setInterceptsMouseClicks (false, false);
            text.append (s, juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain), c);
            text.setLineSpacing (2.0f);
        }
        int heightFor (int w) override          { layout.createLayout (text, (float) w); return (int) std::ceil (layout.getHeight()) + 2; }
        void paint (juce::Graphics& g) override { layout.draw (g, getLocalBounds().toFloat()); }
        juce::AttributedString text;
        juce::TextLayout layout;
    };

    struct Card : Item
    {
        Card (const juce::String& t, const juce::String& n, float size, std::function<void()> f) : click (std::move (f)), title (t, size + 1.0f, txui::text, true), note (n, size - 1.0f, txui::dim), hasNote (n.isNotEmpty())
        {
            addAndMakeVisible (title);
            if (hasNote) addAndMakeVisible (note);
            setRepaintsOnMouseActivity (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTitle (t);
            HelpCatalog::tag (*this, "guide.panel");
        }
        int heightFor (int w) override          { return 22 + title.heightFor (w - 28) + (hasNote ? note.heightFor (w - 28) + 3 : 0); }
        void resized() override
        {
            const int w = getWidth() - 28, h = title.heightFor (w);
            title.setBounds (14, 11, w, h);
            if (hasNote) note.setBounds (14, 14 + h, w, note.heightFor (w));
        }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool over = isMouseOver (true);
            g.setGradientFill (juce::ColourGradient (txui::panelTop.brighter (over ? 0.12f : 0.0f), 0, 0, txui::panelBottom.brighter (over ? 0.06f : 0.0f), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (over ? txui::accent : txui::border);
            g.drawRoundedRectangle (r, 7.0f, 1.0f);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            // La pagina se rehace al elegir: fuera de este aviso del raton
            if (e.mouseWasClicked()) juce::MessageManager::callAsync ([f = click, safe = SafePointer<Card> (this)] { if (safe != nullptr) f(); });
        }
        std::function<void()> click;
        Text title, note;
        bool hasNote;
    };

    template <typename T, typename... A> T& add (int gap, A&&... a)
    {
        auto i = new T (std::forward<A> (a)...);
        i->gap = gap;
        items.add (i);
        addAndMakeVisible (i);
        return *i;
    }

    void fit (int w)
    {
        int y = 4;
        for (auto i : items)
        {
            const int h = i->heightFor (w);
            i->setBounds (0, y, w, h);
            y += h + i->gap;
        }
        setSize (w, y);
    }

    juce::OwnedArray<Item> items;
};

//==============================================================================
GuidePanel::GuidePanel (AppContext& c, juce::Component& m, Host h) : ctx (c), main (m), host (std::move (h))
{
    HelpCatalog::tag (*this, "guide.panel");
    title.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, txui::text);
    title.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (title);

    for (auto* b : { &close, &showButton, &backButton, &nextButton, &listButton })
    {
        b->setWantsKeyboardFocus (false);
        addChildComponent (b);
    }

    close.setVisible (true);
    close.onClick = [this] { if (host.close) host.close(); };
    showButton.onClick = [this]
    {
        show();
        if (auto s = step(); s != nullptr && host.openMenu)
            if (const auto id = commandFor (s->command)) host.openMenu (id);
    };
    backButton.onClick = [this] { back(); };
    nextButton.onClick = [this] { next(); };
    listButton.onClick = [this] { allSteps(); };
    nextButton.setColour (juce::TextButton::buttonOnColourId, txui::accent.withAlpha (0.75f));

    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);
    rebuild();
}

GuidePanel::~GuidePanel()                           { light.point (nullptr); }

juce::CommandID GuidePanel::commandFor (const juce::String& name)
{
    static const std::map<juce::String, juce::CommandID> all {
        { "settings", Cmd::settings }, { "split", Cmd::split }, { "levelVoice", Cmd::levelVoice }, { "importAudio", Cmd::importAudio },
        { "importToNewTracks", Cmd::importToNewTracks }, { "importAaf", Cmd::importAaf }, { "importVideo", Cmd::importVideo },
        { "exportMix", Cmd::exportMix }, { "monitorMono", Cmd::monitorMono }, { "sessionTimecode", Cmd::sessionTimecode },
        { "videoTimecode", Cmd::videoTimecode }, { "addMarker", Cmd::addMarker }, { "displayMinSec", Cmd::displayMinSec },
        { "nudgeLeft", Cmd::nudgeLeft }, { "toggleClick", Cmd::toggleClick }, { "toggleLoop", Cmd::toggleLoop }, { "toggleAutoLanes", Cmd::toggleAutoLanes } };
    const auto i = all.find (name);
    return i != all.end() ? i->second : 0;
}

juce::Component* GuidePanel::findTagged (juce::Component& root, const juce::String& helpId, const juce::String& trackId)
{
    for (auto c : root.getChildren())
    {
        if (! c->isVisible() || c->getWidth() <= 0 || c->getHeight() <= 0) continue;

        // Con pista, solo dentro de lo que es de ella
        const auto owner = c->getProperties()["txTrack"].toString();
        if (trackId.isNotEmpty() && owner.isNotEmpty() && owner != trackId) continue;
        const bool inside = trackId.isEmpty() || owner == trackId;

        if (inside && HelpCatalog::isTagged (*c, helpId)) return c;
        if (auto found = findTagged (*c, helpId, inside ? juce::String() : trackId)) return found;
    }

    return nullptr;
}

//==============================================================================
void GuidePanel::setActive (bool on)
{
    active = on;
    if (on) { startTimerHz (4); if (step() != nullptr) show(); }
    else    { stopTimer(); light.point (nullptr); }
}

void GuidePanel::sessionChanged()
{
    auto e = ctx.edit();
    const auto* s = step();
    const bool waiting = s != nullptr && s->done == "sesion";       // el paso era crearla o abrirla
    light.point (nullptr);

    if (e == nullptr)
    {
        if (! waiting) { progress = {}; steps.clear(); finished = false; }
    }
    else if (waiting)
    {
        // Creada desde el Asistente: con la sonoridad del destino que se ha contestado
        if (s->id == "crear" && ! Guide::load (*e).isValid())
            if (const auto l = progress.loudness(); l.isArray())
                Templates::setLoudnessTarget (*e, (float) (double) l[0], (float) (double) l[1], l[2].toString());

        go (progress.step + 1);
        return;
    }
    else
    {
        progress = Guide::load (*e);
        steps = progress.steps();
        finished = false;
        if (step() != nullptr) return enter();
    }

    rebuild();
}

void GuidePanel::keep()
{
    if (auto e = ctx.edit(); e != nullptr && progress.isAnswered()) Guide::save (*e, progress);
}

void GuidePanel::choose (const juce::String& id)
{
    progress = {};
    progress.route = id;
    steps.clear();
    finished = false;
    rebuild();
}

void GuidePanel::answer (const juce::String& question, const juce::String& option)
{
    progress.answers.set (question, option);

    if (! progress.isAnswered()) return rebuild();

    steps = progress.steps();
    progress.step = 0;
    enter();
}

void GuidePanel::go (int n)
{
    progress.step = juce::jlimit (0, juce::jmax (0, (int) steps.size() - 1), n);
    enter();
}

void GuidePanel::enter()
{
    auto s = step();
    if (s == nullptr) return rebuild();

    before = Guide::look (ctx.edit());
    done = wasDone = Guide::isDone (ctx.edit(), *s, before).value_or (false);

    if (ctx.edit() == nullptr && s->done == "sesion" && host.prepareStart)
        host.prepareStart (progress.templateId());

    keep();
    rebuild();
    if (active) show();
}

void GuidePanel::back()
{
    if (finished || (! steps.empty() && progress.step > 0))
    {
        const int n = finished ? (int) steps.size() - 1 : progress.step - 1;
        finished = false;
        return go (n);
    }

    // De los pasos a la ultima pregunta; de cada pregunta a la anterior, y de la primera a las rutas
    steps.clear();
    light.point (nullptr);

    if (auto r = Guide::find (progress.route))
        for (int i = (int) r->questions.size(); --i >= 0;)
            if (const auto id = r->questions[(size_t) i].id; progress.answers.containsKey (id))
            {
                progress.answers.remove (juce::StringRef (id));
                return rebuild();
            }

    progress = {};
    rebuild();
}

void GuidePanel::next()
{
    if (finished)
    {
        if (auto e = ctx.edit()) Guide::forget (*e);
        progress = {};
        steps.clear();
        finished = false;
        return rebuild();
    }

    if (progress.step + 1 < (int) steps.size()) return go (progress.step + 1);

    finished = true;
    light.point (nullptr);
    rebuild();
}

void GuidePanel::allSteps()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&ctx.lnf);
    for (int i = 0; i < (int) steps.size(); ++i)
        m.addItem (juce::String (i + 1) + ".  " + steps[(size_t) i].title, true, i == progress.step,
                   [safe = SafePointer<GuidePanel> (this), i] { if (safe != nullptr) { safe->finished = false; safe->go (i); } });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (listButton));
}

//==============================================================================
juce::Component* GuidePanel::findTarget() const
{
    auto s = step();
    if (s == nullptr || s->target.isEmpty()) return nullptr;

    juce::String trackId;
    if (auto e = ctx.edit(); e != nullptr && s->track.isNotEmpty())
        if (auto t = Guide::track (*e, s->track)) trackId = t->itemID.toString();

    // En la ventana principal y, si no, en las demas (la Mezcla puede ir aparte)
    std::vector<juce::Component*> roots { &main };
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
        if (auto c = juce::Desktop::getInstance().getComponent (i); c->isVisible() && ! c->isParentOf (&main) && c != &main) roots.push_back (c);

    for (const auto& id : trackId.isEmpty() ? juce::StringArray { juce::String() } : juce::StringArray { trackId, juce::String() })
        for (auto r : roots)
            if (auto c = findTagged (*r, s->target, id)) return c;

    return nullptr;
}

void GuidePanel::show()
{
    auto s = step();
    if (s == nullptr || finished) return light.point (nullptr);

    if (auto e = ctx.edit())
    {
        if (s->view.isNotEmpty() && host.showView) host.showView (s->view == "mezcla");
        if (auto t = Guide::track (*e, s->track); t != nullptr && host.reveal) host.reveal (*t);
    }

    if (auto c = findTarget())
    {
        // Que se vea entero, si esta en una zona con desplazamiento
        if (auto v = c->findParentComponentOfClass<juce::Viewport>(); v != nullptr && v != &viewport && v->getViewedComponent() != nullptr)
        {
            const auto r = v->getViewedComponent()->getLocalArea (c, c->getLocalBounds());
            auto p = v->getViewPosition();
            if (r.getX() < p.x || r.getRight() > p.x + v->getViewWidth())   p.x = r.getX() - 20;
            if (r.getY() < p.y || r.getBottom() > p.y + v->getViewHeight()) p.y = r.getY() - 20;
            v->setViewPosition (p);
        }

        return light.point (c);
    }

    // Una orden sin boton propio: el nombre de su menu
    const auto id = commandFor (s->command);
    auto bar = id != 0 && host.menuBar ? host.menuBar() : nullptr;
    const int index = bar != nullptr && host.menuIndex ? host.menuIndex (id) : -1;
    light.point (bar != nullptr ? bar->getChildComponent (index) : nullptr);
}

void GuidePanel::timerCallback()
{
    auto s = step();
    if (s == nullptr || finished) return;

    // Los controles se rehacen al cambiar la sesion: se vuelve a buscar el que toca
    if (light.target() == nullptr && s->target.isNotEmpty())
        if (auto c = findTarget()) light.point (c);

    if (const bool now = Guide::isDone (ctx.edit(), *s, before).value_or (false); now != done)
    {
        done = now;
        const auto at = viewport.getViewPosition();
        rebuild();
        viewport.setViewPosition (at);
    }
}

//==============================================================================
void GuidePanel::rebuild()
{
    const float size = juce::jlimit (13.0f, 22.0f, (float) UiScale::helpSize());
    auto page = std::make_unique<Body>();
    auto s = finished ? nullptr : step();
    auto route = Guide::find (progress.route);
    title.setText (route != nullptr ? route->name : T ("¿Qué quieres hacer?"), juce::dontSendNotification);

    if (route == nullptr)
    {
        page->add<Body::Text> (12, T ("Elige y te llevo paso a paso: te digo qué botón pulsar y por qué. Puedes cerrarme y volver cuando quieras."), size, txui::text.withAlpha (0.85f));
        for (auto& r : Guide::routes())
            page->add<Body::Card> (8, r.name, r.summary, size, [this, id = r.id] { choose (id); });
    }
    else if (finished)
    {
        page->add<Body::Text> (8, T ("Trabajo terminado"), size + 4.0f, txui::ok, true);
        page->add<Body::Text> (12, T ("Has hecho todo el recorrido. La próxima vez, prueba a hacerlo sin mí y vuelve solo si te atascas."), size, txui::text);
    }
    else if (auto q = progress.nextQuestion())
    {
        page->add<Body::Text> (12, q->text, size + 3.0f, txui::text, true);
        for (auto& o : q->options)
            page->add<Body::Card> (8, o.text, o.note, size, [this, a = q->id, b = o.id] { answer (a, b); });
    }
    else if (s != nullptr)
    {
        page->add<Body::Text> (8, s->title, size + 4.0f, txui::text, true);
        if (done) page->add<Body::Text> (8, wasDone ? T ("✓  Ya está hecho") : T ("✓  Hecho"), size, txui::ok, true);
        page->add<Body::Text> (14, done && wasDone && s->alreadyDone.isNotEmpty() ? s->alreadyDone : s->text, size, txui::text);
        page->add<Body::Text> (2, T ("Por qué"), size - 1.0f, txui::accent, true);
        page->add<Body::Text> (14, s->why, size, txui::text.withAlpha (0.82f));

        const auto id = commandFor (s->command);
        const auto help = ctx.help.get (s->target);

        if (id != 0 && host.menuPath)
        {
            juce::String where = host.menuPath (id);
            if (const auto keys = Shortcuts::keysOf (Dialogs::getShortcutProfile (ctx.studio.getEngine()), id); ! keys.isEmpty())
                where << "\n" << T ("Tecla: ") << Shortcuts::keyText (keys[0]);
            page->add<Body::Text> (2, T ("Dónde está"), size - 1.0f, txui::accent, true);
            page->add<Body::Text> (14, where, size, txui::text.withAlpha (0.82f));
        }

        if (help.proTools.isNotEmpty() || help.nuendo.isNotEmpty())
        {
            page->add<Body::Text> (2, T ("En otros programas"), size - 1.0f, txui::accent, true);
            page->add<Body::Text> (8, "Pro Tools: " + help.proTools + "\nNuendo / Cubase: " + help.nuendo, size - 1.0f, txui::dim);
        }
    }

    const bool stepping = s != nullptr;
    showButton.setVisible (stepping && (s->target.isNotEmpty() || s->command.isNotEmpty()));
    showButton.setButtonText (stepping && s->command.isNotEmpty() ? T ("Enséñame dónde está en el menú") : T ("Enséñamelo"));
    listButton.setVisible (stepping);
    backButton.setVisible (route != nullptr);
    nextButton.setVisible (stepping || finished);
    nextButton.setButtonText (finished ? T ("Hacer otra cosa") : progress.step + 1 >= (int) steps.size() ? T ("Terminar") : T ("Siguiente"));
    nextButton.setToggleState (done || finished, juce::dontSendNotification);

    viewport.setViewedComponent (nullptr, false);
    body = std::move (page);
    viewport.setViewedComponent (body.get(), false);
    resized();
    repaint();
}

void GuidePanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (28));
    head.removeFromRight (6);
    title.setBounds (head);
    r.removeFromTop (step() != nullptr && ! finished ? 34 : 8);
    listButton.setBounds (getWidth() - 14 - 72, 41, 72, 24);

    if (backButton.isVisible() || nextButton.isVisible())
    {
        auto row = r.removeFromBottom (34);
        backButton.setBounds (row.removeFromLeft (nextButton.isVisible() ? 100 : row.getWidth()));
        row.removeFromLeft (8);
        nextButton.setBounds (row);
        r.removeFromBottom (8);
    }

    if (showButton.isVisible())
    {
        showButton.setBounds (r.removeFromBottom (34));
        r.removeFromBottom (8);
    }

    viewport.setBounds (r);
    if (body != nullptr)
    {
        body->fit (r.getWidth());
        if (body->getHeight() > r.getHeight()) body->fit (r.getWidth() - 14);
    }
}

void GuidePanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (txui::bgTop, 0, 0, txui::bgBottom, 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (txui::border);
    g.drawVerticalLine (0, 0.0f, (float) getHeight());

    if (step() == nullptr || finished) return;

    const auto r = juce::Rectangle<float> (14.0f, 58.0f, (float) getWidth() - 28.0f - 80.0f, 4.0f);
    g.setColour (txui::border);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (txui::accent);
    g.fillRoundedRectangle (r.withWidth (juce::jmax (4.0f, r.getWidth() * (float) (progress.step + (done ? 1 : 0)) / (float) steps.size())), 2.0f);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (T ("Paso ") + juce::String (progress.step + 1) + T (" de ") + juce::String ((int) steps.size()), 14, 38, 180, 18, juce::Justification::centredLeft);
}

} // namespace txs
