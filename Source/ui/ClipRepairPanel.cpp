#include "ClipRepairPanel.h"
#include "UiScale.h"

namespace txs
{

static ClipRepairPanel* current = nullptr;

struct ClipRepairPanel::Job
{
    std::atomic<bool> cancel { false }, done { false };
    bool searching = false;
    bool removed = false;                                       // tambien «solo lo que se quita»
    std::vector<std::optional<std::vector<Mark>>> marks;
    std::vector<juce::File> repaired, taken;
    juce::Array<juce::File> made;
    juce::String error;
};

namespace
{
    struct Window : juce::DialogWindow
    {
        Window (const juce::String& name, juce::LookAndFeel& l) : DialogWindow (name, juce::Colour (0xff1b1e23), true)
        {
            setLookAndFeel (&l);
            setUsingNativeTitleBar (true);
            setAlwaysOnTop (true);
        }

        ~Window() override                          { setLookAndFeel (nullptr); }

        void closeButtonPressed() override
        {
            if (auto p = ClipRepairPanel::active())
                p->finish (false);
        }
    };

    /** Un archivo recien usado puede seguir abierto un momento. */
    void deleteLater (juce::Array<juce::File> files, int tries)
    {
        juce::Timer::callAfterDelay (1500, [files, tries]
        {
            juce::Array<juce::File> left;
            for (auto& f : files) if (! f.deleteFile()) left.add (f);
            if (! left.isEmpty() && tries > 1) deleteLater (left, tries - 1);
        });
    }
}

ClipRepairPanel* ClipRepairPanel::active()          { return current; }

void ClipRepairPanel::show (AppContext& c, ClipRepair::Kind kind, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> onChange)
{
    if (current != nullptr)
        current->finish (false);

    if (clips.isEmpty() || c.edit() == nullptr)
        return;

    auto w = new Window (ClipRepair::nameOf (kind), c.lnf);
    auto p = new ClipRepairPanel (c, kind, clips, from, to, std::move (onChange));
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
}

ClipRepairPanel::ClipRepairPanel (AppContext& c, ClipRepair::Kind kind, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> f)
    : ctx (c), onChange (std::move (f)), edit (c.edit())
{
    current = this;
    settings = ClipRepair::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), kind);
    folder = ClipFormat::audioFolderOf (*edit);

    for (auto clip : clips)
    {
        const auto pos = clip->getPosition();
        const double a = juce::jmax (from, pos.getStart().inSeconds()), b = juce::jmin (to, pos.getEnd().inSeconds());

        if (b - a < 0.05)
            continue;

        const Range r { ClipGain::toSource (*clip, a), ClipGain::toSource (*clip, b) };
        const auto file = ClipFormat::ownFile (*clip);
        size_t i = 0;
        while (i < sources.size() && sources[i].file != file) ++i;
        if (i == sources.size()) sources.push_back ({ file });
        sources[i].ranges.push_back (r);
        targets.push_back ({ clip, i, r });
    }

    auto label = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        addAndMakeVisible (l);
    };
    label (sensitivityLabel, "Sensibilidad");
    label (lengthLabel, T ("Duración máxima"));
    label (listenLabel, "Escuchar");
    label (status, "Buscando clics...");
    label (hint, T ("En el clip salen en rojo: clic en uno para dejarlo o volver a repararlo; Alt + arrastrar para marcar otro (acerca antes el zoom)."));
    hint.setColour (juce::Label::textColourId, txui::dim);
    hint.setFont (juce::FontOptions (12.0f));
    for (auto* l : { &status, &hint }) l->setJustificationType (juce::Justification::topLeft);

    auto slider = [this] (juce::Slider& s, double a, double b, double step, const char* unit)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 24);
        s.setRange (a, b, step);
        s.setTextValueSuffix (unit);
        s.onValueChange = [this] { changed(); };
        addAndMakeVisible (s);
    };
    slider (sensitivity, 0.0, 100.0, 1.0, " %");
    slider (length, 0.2, kind == ClipRepair::Kind::click ? 5.0 : 20.0, 0.1, " ms");
    listen.addItem ("Reparado", 1);
    listen.addItem (T ("Como estaba"), 2);
    listen.addItem ("Solo lo que se quita", 3);
    listen.setSelectedId (1, juce::dontSendNotification);
    listen.onChange = [this] { setListen ((Listen) (listen.getSelectedId() - 1)); };
    previous.setButtonText ("< Anterior");
    next.setButtonText ("Siguiente >");
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    apply.setButtonText ("Aplicar");
    cancel.setButtonText ("Cancelar");
    apply.onClick = [this] { finish (true); };
    cancel.onClick = [this] { finish (false); };

    for (juce::Component* k : { (juce::Component*) &listen, (juce::Component*) &previous, (juce::Component*) &next, (juce::Component*) &apply, (juce::Component*) &cancel })
        addAndMakeVisible (k);

    HelpCatalog::tag (*this, kind == ClipRepair::Kind::click ? "edit.declick" : "edit.demouth");
    HelpCatalog::tag (listen, "edit.repairListen");
    refresh();
    setSize (500, 300);
    search();
    startTimerHz (20);
}

ClipRepairPanel::~ClipRepairPanel()
{
    if (job != nullptr)
        job->cancel = true;

    pool.removeAllJobs (true, 10000);

    if (current == this)
        current = nullptr;
}

//==============================================================================
const ClipRepairPanel::Target* ClipRepairPanel::find (const te::Clip& c) const
{
    for (auto& t : targets)
        if (t.clip.get() == &c)
            return &t;

    return nullptr;
}

bool ClipRepairPanel::owns (const te::Clip& c) const    { return ! finished && find (c) != nullptr; }
bool ClipRepairPanel::isReady() const                   { return ! finished && job == nullptr && searchTicks == 0 && renderTicks == 0; }

std::vector<ClipRepair::Mark> ClipRepairPanel::marksOf (const te::Clip& c) const
{
    std::vector<Mark> r;

    if (auto t = find (c))
        for (auto& m : sources[t->source].marks)
            if (m.end > t->range.start && m.start < t->range.end)
                r.push_back (m);

    return r;
}

int ClipRepairPanel::count (bool onlyOn) const
{
    int n = 0;
    for (auto& s : sources) for (auto& m : s.marks) n += m.on || ! onlyOn ? 1 : 0;
    return n;
}

bool ClipRepairPanel::toggle (const te::Clip& c, double where, double tolerance)
{
    auto t = find (c);

    if (t == nullptr)
        return false;

    Mark* nearest = nullptr;
    double best = tolerance;

    for (auto& m : sources[t->source].marks)
        if (const double d = juce::jmax (0.0, m.start - where, where - m.end); d <= best && (nearest == nullptr || d < best))
        {
            best = d;
            nearest = &m;
        }

    if (nearest == nullptr)
        return false;

    nearest->on = ! nearest->on;
    renderTicks = 6;
    report();
    return true;
}

void ClipRepairPanel::add (const te::Clip& c, double a, double b)
{
    auto t = find (c);

    if (t == nullptr)
        return;

    a = juce::jmax (a, t->range.start);
    b = juce::jmin (b, t->range.end);

    if (b <= a)
        return;

    if (b - a > ClipRepair::longest (settings.kind))
    {
        problem = T ("Es demasiado largo para rehacerlo: marca como mucho ") + juce::String (juce::roundToInt (ClipRepair::longest (settings.kind) * 1000.0)) + " ms.";
        return report();
    }

    auto& v = sources[t->source].marks;
    v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& m) { return m.end > a && m.start < b; }), v.end());        // la marca nueva manda
    v.push_back ({ a, b, -1, 0.0f, true, true });
    ClipRepair::tidy (v);
    problem.clear();
    renderTicks = 2;
    report();
}

void ClipRepairPanel::setSettings (const ClickRepair::Settings& s)
{
    const auto kind = settings.kind;
    settings = s;
    settings.kind = kind;
    refresh();
    searchTicks = 1;
}

void ClipRepairPanel::refresh()
{
    const juce::ScopedValueSetter<bool> svs (loading, true);
    sensitivity.setValue (settings.sensitivity, juce::dontSendNotification);
    length.setValue (settings.maxMs, juce::dontSendNotification);
}

void ClipRepairPanel::changed()
{
    if (loading)
        return;

    settings.sensitivity = (float) sensitivity.getValue();
    settings.maxMs = (float) length.getValue();
    searchTicks = 6;            // al arrastrar un control, se busca cuando se queda quieto
}

//==============================================================================
void ClipRepairPanel::search()
{
    if (job != nullptr)
        job->cancel = true;

    searchTicks = renderTicks = 0;
    job = std::make_shared<Job>();
    job->searching = true;
    std::vector<std::pair<juce::File, std::vector<Range>>> what;
    for (auto& s : sources) what.push_back ({ s.file, s.ranges });

    pool.addJob ([j = job, what, s = settings, &engine = ctx.studio.getEngine()]
    {
        for (auto& [file, ranges] : what)
        {
            std::optional<std::vector<Mark>> all (std::vector<Mark> {});

            for (auto& r : ranges)
            {
                auto found = ClipRepair::scan (engine, file, r.start, r.end, s, [&j] { return j->cancel.load(); });
                if (! found) { all.reset(); break; }
                all->insert (all->end(), found->begin(), found->end());
            }

            if (all) ClipRepair::tidy (*all);
            j->marks.push_back (std::move (all));
        }

        j->done = true;
    });
    report();
}

void ClipRepairPanel::searched()
{
    for (size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (i >= job->marks.size() || ! job->marks[i])
        {
            problem = T ("No se puede leer ") + s.file.getFileName();
            s.marks.clear();
            continue;
        }

        // Lo que se ha tocado a mano sigue como estaba
        auto fresh = std::move (*job->marks[i]);
        for (auto& old : s.marks)
        {
            if (old.byHand)
            {
                fresh.erase (std::remove_if (fresh.begin(), fresh.end(), [&] (auto& m) { return m.end > old.start && m.start < old.end; }), fresh.end());
                fresh.push_back (old);
            }
            else if (! old.on)
            {
                for (auto& m : fresh)
                    if (m.end > old.start && m.start < old.end) m.on = false;
            }
        }
        ClipRepair::tidy (fresh);
        s.marks = std::move (fresh);
    }

    job = nullptr;
    at = -1;
    render();
}

void ClipRepairPanel::render()
{
    if (job != nullptr)
        job->cancel = true;

    renderTicks = 0;
    job = std::make_shared<Job>();
    job->removed = listening == Listen::removed;
    std::vector<std::pair<juce::File, std::vector<Mark>>> what;
    for (auto& s : sources) what.push_back ({ s.file, s.marks });

    pool.addJob ([j = job, what, kind = settings.kind, dir = folder, &engine = ctx.studio.getEngine()]
    {
        for (auto& [file, marks] : what)
        {
            juce::File a, b;

            if (std::any_of (marks.begin(), marks.end(), [] (auto& m) { return m.on; }) && ! j->cancel)
            {
                auto stop = [&j] { return j->cancel.load(); };
                auto r = ClipRepair::write (engine, file, dir, marks, kind, false, a, stop);
                if (r.wasOk() && j->removed) r = ClipRepair::write (engine, file, dir, marks, kind, true, b, stop);
                for (auto* f : { &a, &b }) if (f->existsAsFile()) j->made.add (*f);
                if (r.failed() && ! j->cancel) j->error = r.getErrorMessage();
            }

            j->repaired.push_back (a);
            j->taken.push_back (b);
        }

        // Ya no lo quiere nadie: no puede quedar suelto
        if (j->cancel)
            for (auto& f : j->made) f.deleteFile();

        j->done = true;
    });
    report();
}

void ClipRepairPanel::rendered()
{
    auto old = made;
    swapBack();
    made = job->made;

    for (size_t i = 0; i < sources.size(); ++i)
    {
        sources[i].repaired = job->repaired[i];
        sources[i].removed = job->taken[i];
    }

    if (job->error.isNotEmpty()) problem = job->error;
    job = nullptr;
    listenTo (listening);
    discard (old);
    report();
}

//==============================================================================
void ClipRepairPanel::setListen (Listen l)
{
    listening = l;
    listen.setSelectedId ((int) l + 1, juce::dontSendNotification);

    if (job != nullptr || searchTicks > 0 || renderTicks > 0)
        return;             // se pone solo al acabar

    if (l == Listen::removed && std::any_of (sources.begin(), sources.end(), [] (auto& s) { return s.repaired != juce::File() && s.removed == juce::File(); }))
        return render();

    listenTo (l);
}

void ClipRepairPanel::listenTo (Listen l)
{
    swapBack();

    // Se cuenta desde aqui y no desde que se abre: Tracktion puede estar acabando de colocar un clip recien puesto
    if (l != Listen::original && ! std::exchange (heard, true))
        unitsAtStart = edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands();

    if (l != Listen::original)
        for (auto& t : targets)
        {
            const auto& s = sources[t.source];
            const auto& f = l == Listen::removed ? s.removed : s.repaired;

            if (f.existsAsFile())
                if (auto r = ClipFormat::replaceFile (*t.clip, s.file, f, nullptr, &swaps, &made); r.failed())
                    problem = r.getErrorMessage();
        }

    if (onChange)
        onChange();
}

void ClipRepairPanel::swapBack()
{
    ClipFormat::swapBack (*edit, swaps);
    swaps.clear();
}

/** Fuera los archivos de la escucha. Si mientras tanto se ha hecho algo mas en la sesion, se quedan: el historial de
    deshacer podria pedirlos. */
void ClipRepairPanel::discard (const juce::Array<juce::File>& files)
{
    if (files.isEmpty() || (heard && edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands() != unitsAtStart))
        return;

    for (auto& f : files)
        ctx.studio.getEngine().getAudioFileManager().releaseFile (te::AudioFile (ctx.studio.getEngine(), f));

    deleteLater (files, 6);
}

void ClipRepairPanel::step (int direction)
{
    std::vector<std::pair<double, Mark>> all;

    for (auto& t : targets)
        for (auto& m : marksOf (*t.clip))
            all.push_back ({ ClipGain::toEdit (*t.clip, m.start), m });

    if (all.empty())
        return;

    std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    at = at < 0 ? (direction > 0 ? 0 : (int) all.size() - 1) : juce::jlimit (0, (int) all.size() - 1, at + direction);
    const auto& [time, m] = all[(size_t) at];
    edit->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, time - 0.3)));
    problem = juce::String (at + 1) + " de " + juce::String ((int) all.size()) + ": " + juce::String ((m.end - m.start) * 1000.0, 1).replaceCharacter ('.', ',') + " ms"
            + (m.byHand ? ", marcado a mano" : ", sobresale " + juce::String (juce::roundToInt (m.excessDb)) + " dB") + (m.on ? "." : T (", no se repara."));
    report();
}

void ClipRepairPanel::report()
{
    const int all = count (false), on = count (true);
    const bool busy = job != nullptr;
    juce::String s;

    if (busy && job->searching)     s = T ("Buscando clics…");
    else if (all == 0)              s = T ("No se ha encontrado ninguno. Sube la sensibilidad, o márcalo a mano.");
    else                            s = juce::String (all) + (all == 1 ? " clic" : " clics") + (on != all ? ", " + juce::String (on) + T (" se reparan") : juce::String())
                                      + (busy ? T (". Preparando la escucha…") : juce::String ("."));

    status.setText (s + (problem.isNotEmpty() ? "\n" + problem : juce::String()), juce::dontSendNotification);
    apply.setEnabled (on > 0 && ! applyWhenReady);
    previous.setEnabled (all > 0);
    next.setEnabled (all > 0);

    if (onChange)
        onChange();
}

void ClipRepairPanel::timerCallback()
{
    if (finished)
        return;

    // Sesion cerrada: no hay nada que devolver
    if (ctx.edit() != edit)
    {
        finished = true;
        return close();
    }

    if (job != nullptr && job->done)
    {
        if (job->searching) searched();
        else                rendered();
    }

    if (searchTicks > 0 && --searchTicks == 0)          search();
    else if (renderTicks > 0 && --renderTicks == 0)     { if (job == nullptr || ! job->searching) render(); }

    if (applyWhenReady && isReady())
        leave (true);
}

//==============================================================================
void ClipRepairPanel::finish (bool keep)
{
    if (finished)
        return;

    // Aplicar con algo a medias: se espera a que este
    if (keep && ctx.edit() == edit && ! isReady())
    {
        applyWhenReady = true;
        return report();
    }

    leave (keep);
}

void ClipRepairPanel::leave (bool keep)
{
    finished = true;

    if (job != nullptr)
        job->cancel = true;

    if (ctx.edit() == edit)
    {
        swapBack();
        juce::Array<juce::File> unused (made);

        if (keep)
        {
            const bool untouched = ! heard || edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands() == unitsAtStart;
            juce::Array<juce::File> used;
            edit->getUndoManager().beginNewTransaction (ClipRepair::nameOf (settings.kind));

            for (auto& t : targets)
            {
                const auto& s = sources[t.source];

                if (! s.repaired.existsAsFile())
                    continue;

                if (auto r = ClipRepair::apply (*t.clip, s.file, s.repaired); r.failed())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, ClipRepair::nameOf (settings.kind), r.getErrorMessage());

                used.addIfNotAlreadyThere (s.repaired);
                used.addIfNotAlreadyThere (t.clip->getOriginalFile());      // la suma a mono, si la lleva
            }

            edit->getUndoManager().beginNewTransaction();
            ClipRepair::save (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), settings);
            unused.removeValuesIn (used);
            if (untouched) unitsAtStart = edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands();
        }

        discard (unused);
    }

    if (onChange)
        onChange();

    close();
}

void ClipRepairPanel::close()
{
    stopTimer();

    if (current == this)
        current = nullptr;

    // Se cierra despues: puede venir de un boton de la propia ventana
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::Component> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

void ClipRepairPanel::paint (juce::Graphics& g)     { g.fillAll (juce::Colour (0xff1b1e23)); }

void ClipRepairPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    auto line = [&r] (juce::Component& l, juce::Component& c)
    {
        auto row = r.removeFromTop (28);
        l.setBounds (row.removeFromLeft (140));
        c.setBounds (row.reduced (0, 1));
        r.removeFromTop (4);
    };
    line (sensitivityLabel, sensitivity);
    line (lengthLabel, length);
    line (listenLabel, listen);
    auto buttons = r.removeFromBottom (32);
    cancel.setBounds (buttons.removeFromRight (105).reduced (2));
    apply.setBounds (buttons.removeFromRight (105).reduced (2));
    previous.setBounds (buttons.removeFromLeft (105).reduced (2));
    next.setBounds (buttons.removeFromLeft (105).reduced (2));
    r.removeFromBottom (6);
    hint.setBounds (r.removeFromBottom (36));
    status.setBounds (r);
}

} // namespace txs
