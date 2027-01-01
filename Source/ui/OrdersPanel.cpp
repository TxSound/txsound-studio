#include "OrdersPanel.h"
#include "MusicPanel.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "engine/Exporter.h"
#include "engine/ClipFormat.h"
#include "engine/OfflineChain.h"
#include "engine/PieceCopy.h"
#include "engine/Versions.h"

namespace txs
{
static OrdersPanel* current = nullptr;

namespace
{
constexpr juce::uint32 good = 0xff5fbf77, warn = 0xffe0a040, bad = 0xffe0605a, link = 0xff6fa8dc;

struct Window : juce::DialogWindow
{
    explicit Window (juce::LookAndFeel& l) : DialogWindow (T ("Órdenes (prototipo)"), juce::Colour (0xff1b1e23), true)
    {
        setLookAndFeel (&l);
        setUsingNativeTitleBar (true);
    }
    ~Window() override                  { setLookAndFeel (nullptr); }
    void closeButtonPressed() override
    {
        // Mientras escucha la mezcla hay una barra con su propio Cancelar: no se cierra por debajo
        if (Exporter::isRunning()) return;
        delete this;
    }
};
}

//==============================================================================
/** Lineas de texto, una debajo de otra. Las que llevan a un sitio son botones. */
class OrdersPanel::Rows : public juce::Component
{
public:
    struct Row : juce::Button
    {
        explicit Row (Line l) : juce::Button (l.text), line (std::move (l))
        {
            const bool live = line.onClick != nullptr;
            setInterceptsMouseClicks (live, false);
            setWantsKeyboardFocus (live);
            if (live) { setMouseCursor (juce::MouseCursor::PointingHandCursor); onClick = [this] { auto f = line.onClick; f(); }; }
            setDescription (line.detail);
        }
        juce::TextLayout layout (float width) const
        {
            juce::AttributedString s;
            s.setWordWrap (juce::AttributedString::byWord);
            s.append (line.text, juce::FontOptions (14.0f), line.onClick != nullptr && line.colour == 0 ? juce::Colour (link) : txui::text);
            if (line.detail.isNotEmpty()) s.append ("\n" + line.detail, juce::FontOptions (12.5f), txui::dim);
            juce::TextLayout t;
            t.createLayout (s, width);
            return t;
        }
        int heightFor (int width) const     { return (int) std::ceil (layout ((float) width - 22.0f).getHeight()) + 10; }
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            if (over || hasKeyboardFocus (false)) g.fillAll (juce::Colours::white.withAlpha (0.06f));
            if (line.colour != 0) { g.setColour (juce::Colour (line.colour)); g.fillRoundedRectangle (4.0f, 6.0f, 4.0f, (float) getHeight() - 12.0f, 2.0f); }
            layout ((float) getWidth() - 22.0f).draw (g, getLocalBounds().toFloat().withTrimmedLeft (14.0f).withTrimmedRight (8.0f).withTrimmedTop (5.0f));
        }
        Line line;
    };

    void set (std::vector<Line> all)
    {
        // La que se ha pulsado puede ser una de estas: se borran al salir de aqui
        auto old = std::make_shared<std::vector<std::unique_ptr<Row>>> (std::move (rows));
        for (auto& r : *old) removeChildComponent (r.get());
        juce::MessageManager::callAsync ([old] {});
        rows.clear();
        for (auto& l : all) { rows.push_back (std::make_unique<Row> (std::move (l))); addAndMakeVisible (*rows.back()); }
        layOut (getWidth());
    }
    void layOut (int width)
    {
        int y = 0;
        for (auto& r : rows) { const int h = r->heightFor (width); r->setBounds (0, y, width, h); y += h; }
        setSize (width, juce::jmax (1, y));
    }
    std::vector<std::unique_ptr<Row>> rows;
};

//==============================================================================
OrdersPanel* OrdersPanel::active()      { return current; }

void OrdersPanel::show (AppContext& c, GoTo go, const juce::String& phrase)
{
    if (c.edit() == nullptr) return;
    if (current == nullptr)
    {
        auto* w = new Window (c.lnf);
        auto p = std::make_unique<OrdersPanel> (c, std::move (go));
        w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p.release()), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
        w->centreWithSize (w->getWidth(), w->getHeight());
        w->setVisible (true);
        WindowPlace::keep (*w, "OrdersPanel");
    }
    else if (auto* w = current->findParentComponentOfClass<juce::DialogWindow>()) w->toFront (true);

    current->box.grabKeyboardFocus();
    if (phrase.isNotEmpty()) current->ask (phrase);
}

OrdersPanel::OrdersPanel (AppContext& c, GoTo go) : ctx (c), goTo (std::move (go)), session (c.studio.getSessionFile()), edit (c.edit()), lines (std::make_unique<Rows>()), phrases (std::make_unique<Rows>())
{
    current = this;
    title.setText (T ("Escribe qué quieres hacer. Si cambia algo, antes te enseña qué va a tocar."), juce::dontSendNotification);
    known.setText (T ("Lo que entiende (pulsa una para escribirla)"), juce::dontSendNotification);
    for (auto* l : { &title, &known }) { l->setColour (juce::Label::textColourId, txui::dim); l->setMinimumHorizontalScale (0.8f); addAndMakeVisible (l); }

    box.setTextToShowWhenEmpty (T ("limpia los clics de las voces"), txui::dim);
    box.setFont (juce::FontOptions (16.0f));
    box.setInputRestrictions (200);
    box.setTitle (T ("Orden"));
    box.onReturnKey = [this] { ask (box.getText()); };
    box.onEscapeKey = [this] { if (isWaitingForYes()) confirm (false); };
    addAndMakeVisible (box);

    send.setButtonText (T ("Preparar"));
    send.onClick = [this] { ask (box.getText()); };
    yes.setButtonText (T ("Sí, hazlo"));
    yes.onClick = [this] { confirm (true); };
    no.setButtonText (T ("No"));
    no.onClick = [this] { confirm (false); };
    forgotten.setButtonText (T ("Ver las que no ha entendido"));
    forgotten.setTooltip (T ("Se guardan en un archivo de texto de este equipo. No se envían a ningún sitio."));
    forgotten.onClick = [this]
    {
        const auto f = Orders::notUnderstoodFile();
        if (f.existsAsFile()) f.revealToUser(); else say (T ("De momento no hay ninguna."));
    };
    addAndMakeVisible (send);
    addAndMakeVisible (forgotten);
    addChildComponent (yes);
    addChildComponent (no);
    addChildComponent (bar);
    HelpCatalog::tag (*this, "orders.box");

    left.setViewedComponent (lines.get(), false);
    right.setViewedComponent (phrases.get(), false);
    for (auto* v : { &left, &right }) { v->setScrollBarsShown (true, false); addAndMakeVisible (v); }

    std::vector<Line> all;
    for (auto& e : Orders::examples())
        all.push_back ({ T ("«") + e.phrase + T ("»"), e.does, 0, [this, p = e.phrase] { box.setText (p); box.grabKeyboardFocus(); } });
    phrases->set (std::move (all));
    say (T ("Prueba con «comprueba todo»: revisa la sesión y no cambia nada."));
    setSize (860, 520);
    startTimerHz (10);
}

OrdersPanel::~OrdersPanel()
{
    current = nullptr;
    left.setViewedComponent (nullptr, false);
    right.setViewedComponent (nullptr, false);
}

void OrdersPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1e23));
    g.setColour (juce::Colour (0xff15181c));
    g.fillRect (left.getBounds().expanded (2));
    g.fillRect (right.getBounds().expanded (2));
}

void OrdersPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    title.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);
    auto top = r.removeFromTop (32);
    send.setBounds (top.removeFromRight (100));
    top.removeFromRight (8);
    box.setBounds (top);
    r.removeFromTop (10);

    auto foot = r.removeFromBottom (30);
    r.removeFromBottom (10);
    auto side = r.removeFromRight (290);
    forgotten.setBounds (foot.removeFromRight (290));
    foot.removeFromRight (12);
    r.removeFromRight (12);
    yes.setBounds (foot.removeFromLeft (120));
    foot.removeFromLeft (8);
    no.setBounds (foot.removeFromLeft (80));
    bar.setBounds (getLocalBounds().reduced (14).removeFromBottom (30).withWidth (r.getWidth()).reduced (0, 5));

    known.setBounds (side.removeFromTop (22));
    right.setBounds (side.reduced (2));
    left.setBounds (r.reduced (2));
    lines->layOut (left.getWidth() - left.getScrollBarThickness());
    phrases->layOut (right.getWidth() - right.getScrollBarThickness());
}

void OrdersPanel::showLines (std::vector<Line> all)
{
    lines->set (std::move (all));
    left.setViewPosition (0, 0);
}

void OrdersPanel::say (const juce::String& text, const juce::String& detail, juce::uint32 colour)      { showLines ({ { text, detail, colour, {} } }); }

juce::StringArray OrdersPanel::getLines() const
{
    juce::StringArray r;
    for (auto& x : lines->rows) r.add (x->line.text + (x->line.detail.isEmpty() ? "" : "\n" + x->line.detail));
    return r;
}

bool OrdersPanel::pressLine (const juce::String& s)
{
    for (auto& x : lines->rows)
        if (x->line.onClick != nullptr && x->line.text.startsWith (s)) { auto f = x->line.onClick; f(); return true; }
    return false;
}

bool OrdersPanel::isBusy() const        { return checking || (proposal != nullptr && (! explained || proposal->isApplying())); }

void OrdersPanel::drop()
{
    proposal.reset();
    explained = false;
    yes.setVisible (false);
    no.setVisible (false);
    bar.setVisible (false);
    send.setEnabled (true);
}

bool OrdersPanel::isBlocked()
{
    if (Exporter::isRunning())                      { say (T ("Se está exportando. Espera a que acabe."), {}, warn); return true; }
    if (edit->getTransport().isRecording())         { say (T ("Se está grabando. Para la grabación antes."), {}, warn); return true; }
    return false;
}

//==============================================================================
void OrdersPanel::ask (const juce::String& phrase)
{
    if (checking || (proposal != nullptr && proposal->isApplying()) || phrase.trim().isEmpty() || ctx.edit() != edit) return;
    drop();
    if (box.getText() != phrase) box.setText (phrase, false);

    juce::StringArray tracks;
    for (auto* t : te::getAudioTracks (*edit)) tracks.add (t->getName());
    const auto r = Orders::read (phrase, tracks);
    if (r.order) return run (*r.order);
    if (r.missing.isNotEmpty()) return say (r.missing, {}, warn);

    Orders::remember (phrase);
    std::vector<Line> all { { r.similar.empty() ? T ("No lo he entendido, y no he tocado nada.") : T ("No estoy seguro de haberlo entendido, y no he tocado nada. ¿Es alguna de estas?"),
                              r.similar.empty() ? T ("Mira a la derecha las frases que conozco.") : juce::String(), warn, {} } };
    for (auto& s : r.similar) all.push_back ({ T ("«") + s.phrase + T ("»"), s.does, 0, [this, p = s.phrase] { ask (p); } });
    showLines (std::move (all));
}

void OrdersPanel::run (const Orders::Order& o)
{
    using What = Orders::What;
    if (o.what == What::check) return check();

    if (o.what == What::find)
    {
        const auto found = Orders::find (*edit, o.text);
        if (found.empty()) return say (T ("No hay ninguna pista ni marcador que se llame así."), T ("Se busca por el nombre que se ve en Edición."), warn);
        auto go = [this] (const Orders::Place& p) { if (goTo) goTo (p.marker ? te::EditItemID() : p.item, {}, p.marker ? p.time : -1.0); };
        std::vector<Line> all;
        if (found.size() == 1) { go (found[0]); all.push_back ({ T ("Ahí está: ") + (found[0].marker ? T ("marcador «") : T ("pista «")) + found[0].name + T ("»."), T ("A mano: la lista de pistas y la ventana de marcadores están en el menú Ventana."), good, {} }); }
        else
        {
            all.push_back ({ T ("Hay varias. ¿Cuál?"), {}, 0, {} });
            for (size_t i = 0; i < found.size() && i < 12; ++i)
                all.push_back ({ (found[i].marker ? T ("Marcador «") : T ("Pista «")) + found[i].name + T ("»"), found[i].marker ? SessionTc::format (*edit, found[i].time) : juce::String(), 0, [go, p = found[i]] { go (p); } });
        }
        return showLines (std::move (all));
    }
    if (isBlocked()) return;

    if (o.what == What::deliver)
    {
        say (T ("Se abre Entrega completa."), T ("Ahí ves cada archivo antes de exportar: no sale nada hasta que pulses Exportar. Antes, «comprueba todo» te dice si falta algo. A mano: Archivo > Entrega completa…"), good);
        ctx.commands.invokeDirectly (Cmd::deliverAll, true);
        return;
    }
    if (o.what == What::versions)
    {
        // Lo que cambia, antes de nada
        const auto pieces = Versions::pieces (*edit);
        juce::StringArray free, taken;
        for (auto& p : pieces)
            if (p.version > 1)
                if (auto* m = te::findClipForID (*edit, p.marker)) (PieceCopy::isUsed (*edit, p.start, p.end) ? taken : free).add (T ("«") + m->getName() + T ("»"));
        if (free.isEmpty()) return say (pieces.empty() ? T ("No hay versiones reservadas en la sesión.") : T ("No queda ningún sitio libre: las demás versiones ya tienen algo."),
                                        T ("Los sitios los crea el guion, o se marcan a mano. Donde ya hay algo no se copia nunca."), warn);
        yes.setVisible (true);
        no.setVisible (true);
        return showLines ({ { T ("Montar las demás versiones"), {}, link, {} },
                            { T ("Qué va a tocar: copia la primera versión de su duración en ") + free.joinIntoString (", ") + ".", taken.isEmpty() ? juce::String() : T ("Se quedan como están, porque ya tienen algo: ") + taken.joinIntoString (", ") + ".", 0, {} },
                            { T ("Por qué"), T ("Las versiones de una pieza suelen compartir todo menos el cierre. Si hay una pista con los cierres, cada copia lleva el suyo."), 0, {} },
                            { T ("Cómo se hace a mano"), T ("Edición > Montar las demás versiones copiando la primera."), 0, {} } });
    }

    juce::Array<te::Clip*> selected;
    for (auto* s : ctx.selection().getSelectedObjects()) if (auto* c = dynamic_cast<te::Clip*> (s)) selected.add (c);
    const auto clips = Orders::clipsFor (*edit, o, selected);

    if (o.what == What::fitMusic)
    {
        auto open = [this, seconds = o.seconds] (te::EditItemID id)
        {
            auto* c = te::findClipForID (*edit, id);
            if (c == nullptr) return;
            ctx.selection().selectOnly (c);
            say (T ("Se abre Ajustar música, a ") + juce::String (seconds, seconds == std::floor (seconds) ? 0 : 1).replaceCharacter ('.', ',') + " s.",
                 T ("Busca dónde saltar de un compás a otro sin que se note. Escucha cada unión antes de ponerla: nada cambia hasta entonces. A mano: elige el clip y Edición > Ajustar música a una duración…"), good);
            if (OfflineChain::beforeSave) OfflineChain::beforeSave();
            MusicPanel::choose (ctx, dynamic_cast<te::AudioClipBase*> (c), seconds);
        };
        juce::Array<te::AudioClipBase*> music = clips;
        if (o.who == Orders::Who::music && ! selected.isEmpty())
        {
            // Si hay una musica elegida, es esa
            juce::Array<te::AudioClipBase*> both;
            for (auto* c : clips) if (selected.contains (c)) both.add (c);
            if (! both.isEmpty()) music = both;
        }
        if (music.isEmpty()) return say (T ("No encuentro ninguna música en la sesión."), T ("Elige el clip y escribe «ajusta lo elegido a 20 segundos»."), warn);
        if (music.size() == 1) return open (music[0]->itemID);
        std::vector<Line> all { { T ("Hay varias músicas. ¿Cuál?"), {}, 0, {} } };
        for (int i = 0; i < music.size() && i < 12; ++i)
            all.push_back ({ T ("«") + music[i]->getName() + T ("»"), SessionTc::format (*edit, music[i]->getPosition().getStart().inSeconds()), 0, [open, id = music[i]->itemID] { open (id); } });
        return showLines (std::move (all));
    }

    if (clips.isEmpty())
        return say (o.who == Orders::Who::unsaid ? T ("¿En qué clips? Elígelos en Edición, o dilo: «de las voces», «de la música».")
                                                 : o.who == Orders::Who::selected ? T ("No hay ningún clip de audio elegido.") : T ("No encuentro clips de eso en la sesión."),
                    T ("Las pistas se reconocen por su nombre: locución, música, efectos, totales."), warn);

    if (o.what == What::silences)
    {
        ctx.selection().deselectAll();
        for (auto* c : clips) ctx.selection().addToSelection (c);
        say (T ("Se abre Detectar silencio con ") + juce::String (clips.size()) + (clips.size() == 1 ? " clip." : " clips."),
             T ("Los silencios se ven sombreados en los clips. Nada cambia hasta que pulses Separar o Borrar. A mano: elige los clips y Edición > Detectar silencio…"), good);
        ctx.commands.invokeDirectly (Cmd::detectSilence, true);
        return;
    }

    if (OfflineChain::beforeSave) OfflineChain::beforeSave();       // lo que se este oyendo en directo, a su archivo
    proposal = std::make_unique<Orders::Proposal> (*edit, o, clips, ClipFormat::audioFolderOf (*edit));
    proposal->start();
    progress = 0.0;
    bar.setVisible (true);
    send.setEnabled (false);
    say (T ("Escuchando para saber qué tocar…"));
}

void OrdersPanel::close()
{
    stopTimer();
    drop();
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::DialogWindow> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

void OrdersPanel::timerCallback()
{
    // Otra sesion, o ninguna: lo preparado ya no vale
    if (ctx.edit() != edit || ctx.studio.getSessionFile() != session) return close();
    if (proposal == nullptr) return;
    progress = proposal->progress();
    if (explained || ! proposal->ready()) return;

    explained = true;
    bar.setVisible (false);
    send.setEnabled (true);
    proposal->explain();
    if (proposal->problem.isNotEmpty())
    {
        const auto text = proposal->problem;
        drop();
        return say (text, {}, good);
    }
    yes.setVisible (true);
    no.setVisible (true);
    showLines ({ { proposal->title, {}, link, {} },
                 { T ("Qué va a tocar"), proposal->touches, 0, {} },
                 { T ("Con qué ajustes"), proposal->settings, 0, {} },
                 { T ("Por qué"), proposal->why, 0, {} },
                 { T ("Cómo se hace a mano"), proposal->byHand, 0, {} } });
}

void OrdersPanel::confirm (bool sure)
{
    if (! isWaitingForYes() || ctx.edit() != edit) return;
    if (! sure) { drop(); return say (T ("De acuerdo. No se ha tocado nada.")); }
    if (isBlocked()) return;

    auto undoLine = [this] { return Line { T ("Deshacer"), T ("O Ctrl + Z: es un solo paso."), 0, [this] { ctx.commands.invokeDirectly (Cmd::undo, true); say (T ("Deshecho.")); } }; };
    if (proposal == nullptr)            // montar versiones
    {
        drop();
        ctx.commands.invokeDirectly (Cmd::mountVersions, true);
        return say (T ("Montando. Al acabar te dice qué ha copiado."), T ("Se deshace entero con Ctrl + Z."), good);
    }
    yes.setVisible (false);
    no.setVisible (false);
    bar.setVisible (true);
    send.setEnabled (false);
    proposal->apply ([this, undoLine] (bool ok, juce::String said)
    {
        // Se llama desde dentro de la propuesta: se quita al volver
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<OrdersPanel> (this), undoLine, ok, said]
        {
            if (safe == nullptr) return;
            safe->drop();
            std::vector<Line> all { { said, {}, ok ? good : bad, {} } };
            if (ok) all.push_back (undoLine());
            safe->showLines (std::move (all));
        });
    });
}

void OrdersPanel::check()
{
    if (isBlocked()) return;
    checking = true;
    send.setEnabled (false);
    say (T ("Comprobando… Escucha la mezcla entera, más deprisa que en tiempo real."));

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<OrdersPanel> (this)]
    {
        if (safe == nullptr) return;
        if (safe->ctx.edit() != safe->edit) { safe->checking = false; return; }
        const auto report = SessionCheck::run (*safe->edit);
        if (safe == nullptr) return;
        safe->checking = false;
        safe->send.setEnabled (true);
        if (report.cancelled)              return safe->say (T ("Comprobación cancelada."));
        if (report.error.isNotEmpty())     return safe->say (report.error, {}, bad);

        const int wrong = report.count (SessionCheck::Grade::wrong), look = report.count (SessionCheck::Grade::look);
        std::vector<Line> all;
        if (wrong + look == 0) all.push_back ({ T ("No he visto nada raro."), T ("Aun así, escúchala entera antes de entregar: esto no oye si algo suena mal."), good, {} });
        else all.push_back ({ juce::String (wrong) + (wrong == 1 ? T (" cosa que arreglar y ") : T (" cosas que arreglar y ")) + juce::String (look) + T (" para mirar."), T ("Pulsa cada una para ir a su sitio. No se ha cambiado nada."), wrong > 0 ? bad : warn, {} });
        for (auto& n : report.notices)
        {
            const auto colour = n.grade == SessionCheck::Grade::wrong ? bad : n.grade == SessionCheck::Grade::look ? warn : good;
            std::function<void()> go;
            if (n.start >= 0.0 || n.track.isValid()) go = [p = safe, n] { if (p != nullptr && p->goTo) p->goTo (n.track, n.clip, n.start); };
            all.push_back ({ n.text, (n.start >= 0.0 ? SessionTc::format (*safe->edit, n.start) + ". " : juce::String()) + n.why, colour, std::move (go) });
        }
        safe->showLines (std::move (all));
    });
}
} // namespace txs
