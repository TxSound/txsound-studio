#include "SyncPanel.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "UiScale.h"

namespace txs
{
using SyncFinder::Trust;
using SyncFinder::Why;
using SyncFinder::Polarity;

static SyncPanel* current = nullptr;

namespace
{
    struct Window : juce::DialogWindow
    {
        Window (juce::LookAndFeel& l) : DialogWindow (T ("Sincronizar tomas"), juce::Colour (0xff1b1e23), true)
        {
            setLookAndFeel (&l);
            setUsingNativeTitleBar (true);
        }
        ~Window() override                  { setLookAndFeel (nullptr); }
        void closeButtonPressed() override  { if (auto* p = SyncPanel::active()) p->close(); }
    };

    juce::String number (double v, int decimals)    { return juce::String (v, decimals).replaceCharacter ('.', ','); }
    juce::String withSign (double v, int decimals)  { return (v >= 0.0 ? "+" : T ("−")) + number (std::abs (v), decimals); }

    // Una deriva por debajo de esto no se nota: ni se avisa ni se corrige
    constexpr double leastDrift = 0.002;
    bool drifts (const SyncFinder::Result& r)       { return r.driftKnown && r.why != Why::jumps && std::abs (r.driftAtEnd()) >= leastDrift && std::abs (r.driftPpm) > 4.0 * r.driftError; }
}

SyncPanel* SyncPanel::active()      { return current; }

void SyncPanel::show (AppContext& c, const juce::Array<te::AudioClipBase*>& clips)
{
    if (current != nullptr) current->close();
    if (c.edit() == nullptr) return;

    int good = 0;
    juce::String why;
    for (auto* k : clips) if (const auto s = ClipSync::whyNot (*k); s.isEmpty()) ++good; else why << "\n" << k->getName() << ": " << s << ".";
    if (good < 2)
        return txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Sincronizar tomas"),
                            T ("Elige dos o más clips que tengan el mismo sonido: por ejemplo, el de la cámara y el de la grabadora.") + (why.isEmpty() ? juce::String() : "\n" + why));

    auto* w = new Window (c.lnf);
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (new SyncPanel (c, clips)), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    WindowPlace::keep (*w, "SyncPanel");
}

SyncPanel::SyncPanel (AppContext& c, const juce::Array<te::AudioClipBase*>& clips) : ctx (c), edit (c.edit()), preview (c.studio.getEngine())
{
    current = this;
    for (auto* k : clips)
    {
        if (const auto s = ClipSync::whyNot (*k); s.isNotEmpty()) { left << (left.isEmpty() ? "" : " ") << k->getName() << ": " << s << "."; continue; }
        rows.push_back ({ ClipSync::sourceOf (*k), {}, false, false, 0.0, 0.0 });
        if (rows.back().source.seconds() > rows[(size_t) master].source.seconds()) master = (int) rows.size() - 1;
    }

    title.setText (T ("Marca la toma que manda: es la que no se mueve. Las demás se colocan sobre ella por su sonido."), juce::dontSendNotification);
    whereLabel.setText (T ("Buscar"), juce::dontSendNotification);
    // Del mismo golpe de grabar: el mismo reloj, y milisegundos entre micro y micro
    bool same = true;
    if (auto* m = clipOf (master)) for (int i = 0; i < (int) rows.size(); ++i) if (i != master) { auto* k = clipOf (i); same = same && k != nullptr && ClipSync::sameRecording (*m, *k); }
    sameTake.setButtonText (T ("Micros de la misma toma (caja arriba y abajo, bombo dentro y fuera…): mismo reloj, pocos milisegundos"));
    sameTake.setToggleState (same, juce::dontSendNotification);
    sameTake.onClick = [this] { setSameTake (sameTake.getToggleState()); };
    fillWhere();
    where.onChange = [this] { analyse(); };
    pointLabel.setText (T ("Escuchar"), juce::dontSendNotification);
    point.addItem (T ("el principio"), 1);
    point.addItem (T ("la mitad"), 2);
    point.addItem (T ("el final"), 3);
    point.setSelectedId (2, juce::dontSendNotification);
    point.onChange = [this] { preview.stop(); };
    both.setButtonText (T ("Las dos a la vez"));
    sides.setButtonText (T ("Una en cada lado"));
    both.onClick = [this] { listen (false); };
    sides.onClick = [this] { listen (true); };
    company.setButtonText (T ("Mover también lo que va con cada toma: pistas enlazadas y su vídeo"));
    company.setToggleState (true, juce::dontSendNotification);
    fixDrift.setButtonText (T ("Corregir la deriva del reloj en una copia del archivo (el original no se toca)"));
    fixPolarity.setButtonText (T ("Dar la vuelta a las que tengan la polaridad invertida"));
    fixDrift.onClick = [this] { preview.stop(); place(); refresh(); };
    fixPolarity.onClick = [this]
    {
        if (isSameTake()) return setTurn (table.getSelectedRow(), fixPolarity.getToggleState());
        preview.stop();
        place();
        refresh();
    };
    accept.setButtonText (T ("Aplicar"));
    cancel.setButtonText (T ("Cancelar"));
    MainKey::accept (accept);
    accept.onClick = [this] { apply(); };
    MainKey::cancel (cancel);
    cancel.onClick = [this] { if (job != nullptr && job->work != Work::analyse) stopWork(); else close(); };

    auto& h = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible;
    h.addColumn (T ("Manda"), rules, 58, 40, 90, flags);
    h.addColumn (T ("Clip"), name, 214, 100, 600, flags);
    h.addColumn (T ("Se mueve"), tc, 108, 80, 160, flags);
    h.addColumn ("ms", ms, 104, 70, 160, flags);
    h.addColumn (T ("Muestras"), samples, 104, 70, 160, flags);
    h.addColumn (T ("Polaridad"), polarity, 84, 60, 120, flags);
    h.addColumn (T ("Seguridad"), trust, 84, 60, 120, flags);
    h.addColumn (T ("Deriva"), drift, 178, 80, 260, flags);
    h.addColumn (T ("Mover"), use, 58, 40, 90, flags);
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff252930));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::dim);
    h.setColour (juce::TableHeaderComponent::outlineColourId, txui::border);
    table.setModel (this);
    table.setRowHeight (28);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));

    detail.setJustificationType (juce::Justification::topLeft);
    detail.setFont (juce::FontOptions (13.0f));
    detail.setMinimumHorizontalScale (1.0f);
    status.setColour (juce::Label::textColourId, txui::dim);
    for (juce::Component* k : std::initializer_list<juce::Component*> { &title, &whereLabel, &where, &pointLabel, &point, &both, &sides, &sameTake, &company, &fixDrift, &fixPolarity, &table, &detail, &status, &accept, &cancel }) addAndMakeVisible (k);
    addChildComponent (bar);

    HelpCatalog::tag (*this, "edit.sync");
    setSize (1024, 346 + juce::jlimit (3, 10, (int) rows.size()) * 28);
    analyse();
}

SyncPanel::~SyncPanel()
{
    if (job != nullptr) job->cancel = true;
    pool.removeAllJobs (true, 20000);
    preview.stop();
    heard.deleteFile();
    if (current == this) current = nullptr;
}

te::AudioClipBase* SyncPanel::clipOf (int row) const
{
    return edit != nullptr && ctx.edit() == edit ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit, rows[(size_t) row].source.id)) : nullptr;
}

//==============================================================================
void SyncPanel::start (std::shared_ptr<Job> j, std::function<void (Job&)> f)
{
    if (job != nullptr) job->cancel = true;
    preview.stop();
    job = j;
    pool.addJob ([j, f = std::move (f)] { if (! j->cancel) f (*j); j->done = true; });
    startTimerHz (15);
    refresh();
}

void SyncPanel::stopWork()
{
    if (job != nullptr) job->cancel = true;
    job = nullptr;
    refresh();
}

void SyncPanel::fillWhere()
{
    where.clear (juce::dontSendNotification);
    if (isSameTake())
    {
        where.addItem (T ("A menos de 2 ms de donde está"), 11);
        where.addItem (T ("A menos de 5 ms"), 12);
        where.addItem (T ("A menos de 10 ms"), 13);
        where.addItem (T ("A menos de 20 ms"), 14);
        where.setSelectedId (12, juce::dontSendNotification);
        return;
    }
    where.addItem (T ("En todo el material"), 1);
    where.addItem (T ("A menos de 2 s de donde está"), 2);
    where.addItem (T ("A menos de 10 s"), 3);
    where.addItem (T ("A menos de 1 minuto"), 4);
    where.setSelectedId (1, juce::dontSendNotification);
}

void SyncPanel::setSameTake (bool b)
{
    sameTake.setToggleState (b, juce::dontSendNotification);
    for (auto& r : rows) r.turn = false;
    fixPolarity.setToggleState (false, juce::dontSendNotification);
    fixDrift.setToggleState (false, juce::dontSendNotification);
    fillWhere();
    analyse();
}

void SyncPanel::setTurn (int row, bool b)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || row == master) return refresh();
    preview.stop();
    rows[(size_t) row].turn = b;
    refresh();
}

bool SyncPanel::isTurned (int row) const
{
    auto *a = clipOf (master), *b = clipOf (row);
    return a != nullptr && b != nullptr && ClipGain::isInverted (*a) != ClipGain::isInverted (*b);
}

void SyncPanel::analyse()
{
    auto* m = clipOf (master);
    if (m == nullptr) return close();

    std::vector<ClipSync::Source> sources;
    std::vector<SyncFinder::Options> options;
    static constexpr double reach[] { 0.0, 1.0e9, 2.0, 10.0, 60.0 };
    const double around = reach[juce::jlimit (1, 4, where.getSelectedId())];
    const double zero = ClipGain::toEdit (*m, rows[(size_t) master].source.a);

    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto& r = rows[(size_t) i];
        r.done = r.use = false;
        r.result = {};
        sources.push_back (r.source);
        SyncFinder::Options o;
        if (auto* c = clipOf (i))
        {
            o.expected = ClipGain::toEdit (*c, r.source.a) - zero;
            o.from = *o.expected - around;
            o.to = *o.expected + around;
        }
        options.push_back (o);
    }

    auto j = std::make_shared<Job>();
    j->results.resize (rows.size());

    if (isSameTake())
    {
        j->sums.resize (rows.size());
        static constexpr double few[] { 0.002, 0.005, 0.010, 0.020 };
        const double margin = few[juce::jlimit (0, 3, where.getSelectedId() - 11)];
        return start (j, [sources, options, margin, master = master, &engine = ctx.studio.getEngine()] (Job& k)
        {
            const auto main = ClipSync::open (engine, sources[(size_t) master]);
            for (int i = 0; i < (int) sources.size() && ! k.cancel; ++i)
            {
                if (i == master) continue;
                k.current = i;
                const auto other = ClipSync::open (engine, sources[(size_t) i]);
                if (! main || ! other) { k.results[(size_t) i].why = Why::unreadable; continue; }
                const auto r = SameTake::find (*main, *other, options[(size_t) i].expected.value_or (0.0), margin, [&] (double p) { k.progress = ((double) i + p) / (double) sources.size(); return ! k.cancel; });
                k.results[(size_t) i] = r.found;
                k.sums[(size_t) i] = { r.plainDb, r.turnedDb };
            }
        });
    }

    start (j, [sources, options, master = master, &engine = ctx.studio.getEngine()] (Job& k)
    {
        auto main = ClipSync::open (engine, sources[(size_t) master]);
        double total = 0.0, before = 0.0;
        for (auto& s : sources) total += s.seconds();
        std::optional<SyncFinder::Master> finder;
        if (main) finder.emplace (*main);

        for (int i = 0; i < (int) sources.size() && ! k.cancel; ++i)
        {
            if (i == master) continue;
            k.current = i;
            const double mine = sources[(size_t) i].seconds() + (before == 0.0 ? sources[(size_t) master].seconds() : 0.0);
            auto other = ClipSync::open (engine, sources[(size_t) i]);
            auto& r = k.results[(size_t) i];
            if (! finder || ! other) r.why = Why::unreadable;
            else r = finder->find (*other, options[(size_t) i], [&] (double p) { k.progress = (before + p * mine) / juce::jmax (1.0, total); return ! k.cancel; });
            before += mine;
        }
    });
}

void SyncPanel::place()
{
    auto* m = clipOf (master);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto& r = rows[(size_t) i];
        r.start = r.by = 0.0;
        auto* c = clipOf (i);
        if (m == nullptr || c == nullptr || i == master || ! r.done || ! r.result.found()) continue;
        r.start = ClipSync::startFor (*m, rows[(size_t) master].source, *c, r.source, r.result, fixes (i));
        r.by = r.start - c->getPosition().getStart().inSeconds();
    }
}

bool SyncPanel::fixes (int row) const
{
    auto* c = clipOf (row);
    return fixDrift.getToggleState() && c != nullptr && rows[(size_t) row].result.found() && drifts (rows[(size_t) row].result) && ClipSync::whyNotFix (*c).isEmpty();
}

void SyncPanel::timerCallback()
{
    if (closed) return;
    if (ctx.edit() != edit) return close();

    if (job != nullptr)
    {
        shown = job->progress;
        if (job->done)
        {
            const auto j = std::exchange (job, nullptr);
            if (j->work == Work::analyse)
            {
                for (size_t i = 0; i < rows.size(); ++i)
                {
                    rows[i].result = j->results[i];
                    rows[i].done = (int) i != master;
                    if (i < j->sums.size()) std::tie (rows[i].plainDb, rows[i].turnedDb) = j->sums[i];
                    rows[i].use = rows[i].done && rows[i].result.trust >= Trust::medium && rows[i].result.why != Why::jumps;
                }
                place();
                for (int i = 0; i < (int) rows.size(); ++i) if (i != master && table.getSelectedRow() < 0) table.selectRow (i);
            }
            else if (j->outcome.failed())
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Sincronizar tomas"), j->outcome.getErrorMessage() + (j->work == Work::fix ? T ("\n\nNo se ha movido nada.") : juce::String()));
            else if (j->work == Work::fix)
                return finish (j->fixed);
            else
            {
                heard = j->file;
                MediaPiece p;
                p.file = j->file;
                if (std::unique_ptr<juce::AudioFormatReader> r (te::AudioFileUtils::createReaderFor (ctx.studio.getEngine(), p.file)); r != nullptr) p.out = (double) r->lengthInSamples / r->sampleRate;
                ctx.edit()->getTransport().stop (false, false);
                preview.setPiece (p);
                preview.play (0.0);
            }
        }
        refresh();
    }
    else if ((both.getButtonText() == T ("Parar") || sides.getButtonText() == T ("Parar")) && ! preview.isPlaying())
        refresh();
}

//==============================================================================
void SyncPanel::setMaster (int row)
{
    if (row == master || ! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    master = row;
    table.deselectAllRows();
    analyse();
}

void SyncPanel::setUse (int row, bool b)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || row == master || ! rows[(size_t) row].result.found()) return;
    rows[(size_t) row].use = b;
    refresh();
}

void SyncPanel::listen (bool s)
{
    if (preview.isPlaying()) { preview.stop(); return refresh(); }
    const int row = table.getSelectedRow();
    if (job != nullptr || ! juce::isPositiveAndBelow (row, (int) rows.size()) || row == master || ! rows[(size_t) row].result.found()) return;

    const auto& r = rows[(size_t) row];
    const auto& f = r.result;
    const double t = point.getSelectedId() == 1 ? f.from : point.getSelectedId() == 3 ? f.to : 0.5 * (f.from + f.to);
    auto j = std::make_shared<Job>();
    j->work = Work::preview;
    j->file = juce::File::createTempFile (s ? ".lados.wav" : ".juntas.wav");
    heard.deleteFile();
    const bool same = isSameTake();
    const bool turned = same ? isTurned (row) != s : fixPolarity.getToggleState() && f.polarity == Polarity::inverted;
    start (j, [a = rows[(size_t) master].source, b = r.source, f, t, s = s && ! same, fixed = fixes (row), turn = turned, &engine = ctx.studio.getEngine()] (Job& k)
    {
        k.outcome = ClipSync::writePreview (engine, a, b, f, t, s, fixed, turn, k.file);
    });
}

void SyncPanel::apply()
{
    if (job != nullptr || edit == nullptr || ctx.edit() != edit) return;
    preview.stop();
    struct Fix { int row; juce::File file; double ppm; bool folded; ClipFormat::Mono mono; };
    std::vector<Fix> list;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rows[(size_t) i].use && fixes (i))
            if (auto* c = clipOf (i)) list.push_back ({ i, ClipFormat::ownFile (*c), rows[(size_t) i].result.driftPpm, ClipFormat::isFolded (*c), ClipFormat::monoOf (*c) });

    if (list.empty()) return finish ({});

    auto j = std::make_shared<Job>();
    j->work = Work::fix;
    start (j, [list, folder = ClipFormat::audioFolderOf (*edit), &engine = ctx.studio.getEngine()] (Job& k)
    {
        for (size_t i = 0; i < list.size() && k.outcome.wasOk() && ! k.cancel; ++i)
        {
            k.current = list[i].row;
            juce::File made;
            k.outcome = ClipSync::writeFixed (engine, list[i].file, folder, list[i].ppm, made, [&] (double p) { k.progress = ((double) i + p) / (double) list.size(); return ! k.cancel; });
            if (k.outcome.wasOk() && list[i].folded) k.outcome = ClipFormat::prepareMono (engine, folder, made, list[i].mono);
            k.fixed[list[i].row] = made;
        }
    });
}

void SyncPanel::finish (const std::map<int, juce::File>& fixed)
{
    place();
    std::vector<ClipSync::Move> moves;
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& r = rows[(size_t) i];
        if (! r.use || i == master || clipOf (i) == nullptr) continue;
        ClipSync::Move m { r.source.id, r.start, 0.0, {}, isSameTake() ? r.turn : fixPolarity.getToggleState() && r.result.polarity == Polarity::inverted, company.getToggleState() };
        if (const auto f = fixed.find (i); f != fixed.end()) { m.fixed = f->second; m.ppm = r.result.driftPpm; }
        moves.push_back (m);
    }
    if (moves.empty() || clipOf (master) == nullptr) return refresh();

    juce::StringArray notes;
    edit->getUndoManager().beginNewTransaction (T ("Sincronizar tomas"));
    if (const auto r = ClipSync::apply (*edit, rows[(size_t) master].source.id, moves, notes); r.failed())
    {
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Sincronizar tomas"), r.getErrorMessage() + T ("\n\nNo se ha movido nada."));
        return refresh();
    }
    edit->getUndoManager().beginNewTransaction();
    if (! notes.isEmpty()) txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Sincronizar tomas"), T ("Hecho. Conviene saber:\n\n") + notes.joinIntoString ("\n\n"));
    close();
}

void SyncPanel::close()
{
    if (std::exchange (closed, true)) return;
    stopTimer();
    if (job != nullptr) job->cancel = true;
    preview.stop();
    if (current == this) current = nullptr;
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::Component> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

//==============================================================================
juce::String SyncPanel::explain (int i) const
{
    if (! juce::isPositiveAndBelow (i, (int) rows.size())) return {};
    if (i == master) return rows[(size_t) i].source.name + T (": manda. No se mueve.");
    const auto& row = rows[(size_t) i];
    const auto& r = row.result;
    if (! row.done) return {};
    auto s = row.source.name + ": ";
    auto clip = clipOf (i);
    if (clip == nullptr) return s + T ("ya no está en la sesión.");

    if (isSameTake() && r.found())
    {
        // La cuenta se hace con los archivos: si el clip ya va dado la vuelta, lo que se oye es lo otro
        const bool already = isTurned (i);
        const double plain = already ? row.turnedDb : row.plainDb, turned = already ? row.plainDb : row.turnedDb;
        s << T ("hay que moverla ") << withSign (row.by * 1000.0, 2) << T (" ms, lo mismo en toda la toma: comparten reloj y no hay deriva que corregir. ");
        if (r.trust != Trust::high) s << T ("No se ve muy claro: escúchala. ");
        s << T ("Ya colocada, al sumarlas: como está, ") << withSign (plain, 1) << T (" dB; invertida, ") << withSign (turned, 1) << T (" dB. ");
        s << (std::abs (plain - turned) < 0.5 ? T ("Casi igual: decide de oído.") : turned > plain ? T ("Parece que invertida suma más. Escucha las dos y decide tú.") : T ("Parece que como está suma más. Escucha las dos y decide tú."));
        return s;
    }

    switch (r.why)
    {
        case Why::unrelated:    return s + T ("no se parece lo suficiente a la que manda. No se mueve.") + (where.getSelectedId() > 1 ? T (" Prueba a buscar en todo el material.") : juce::String());
        case Why::silent:       return s + T ("una de las dos está en silencio. No se mueve.");
        case Why::tooShort:     return s + T ("es demasiado corta para saberlo. No se mueve.");
        case Why::unreadable:   return s + T ("no se puede leer su archivo.");
        case Why::cancelled:    return s + T ("sin analizar.");
        case Why::repeats:      s << T ("encaja igual en ") << (int) r.others.size() + 1 << T (" sitios, como la música que se repite. Escúchala antes de moverla, o busca solo cerca de donde está."); break;
        case Why::rough:        s << T ("se parecen, pero no a la muestra. Puede que no sean el mismo sonido, sino dos tomas distintas. Escúchala antes de moverla."); break;
        case Why::jumps:
        {
            s << T ("el desfase cambia de golpe: hay un corte o faltan cuadros. ");
            for (size_t k = 0; k < r.jumps.size() && k < 3; ++k)
                s << (k == 0 ? T ("Hacia ") : ", ") << SessionTc::formatAs (*edit, ClipGain::toEdit (*clip, row.source.a + r.jumps[k].at), SessionTc::display (*edit)) << " (" << withSign (r.jumps[k].seconds * 1000.0, 1) << " ms)";
            if (r.jumps.size() > 3) s << T (" y ") << (int) r.jumps.size() - 3 << T (" más");
            s << T (". Solo encajaría el trozo más largo. Divide el clip por ahí y sincroniza cada parte. La deriva no se corrige.");
            break;
        }
        case Why::ok:
            if (r.trust == Trust::high) s << T ("coincide en ") << r.agreeing << T (" de ") << r.points << T (" puntos.");
            else s << T ("coincide en ") << r.agreeing << T (" de ") << r.points << T (" puntos. Escúchala antes: puede haber mucho eco o ruido, o ser muy corta.");
            break;
    }

    if (drifts (r))
    {
        s << T (" Su reloj va distinto: sin corregir, al final se separa ") << number (std::abs (r.driftAtEnd()) * 1000.0, 1) << " ms.";
        if (const auto no = ClipSync::whyNotFix (*clip); no.isNotEmpty()) s << T (" No se puede corregir: ") << no << ".";
    }

    // Se pondria encima de otro clip de su pista que no se mueve
    if (auto* t = dynamic_cast<te::AudioTrack*> (clip->getTrack()); t != nullptr && row.use)
        for (auto* o : t->getClips())
        {
            const bool moves = std::any_of (rows.begin(), rows.end(), [&] (auto& x) { return x.source.id == o->itemID && x.use; });
            if (o != clip && ! moves && o->getPosition().getStart().inSeconds() < row.start + clip->getPosition().getLength().inSeconds() - 0.001 && o->getPosition().getEnd().inSeconds() > row.start + 0.001)
            { s << T (" Quedará encima de «") << o->getName() << T ("», en su pista."); break; }
        }
    return s;
}

void SyncPanel::refresh()
{
    const int row = table.getSelectedRow();
    const bool ready = job == nullptr;
    const bool canListen = juce::isPositiveAndBelow (row, (int) rows.size()) && row != master && rows[(size_t) row].done && rows[(size_t) row].result.found();
    int moving = 0;
    bool anyDrift = false, anyTurned = false;
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& r = rows[(size_t) i];
        if (i == master || ! r.done || ! r.result.found()) continue;
        moving += r.use ? 1 : 0;
        auto* c = clipOf (i);
        anyDrift = anyDrift || (drifts (r.result) && c != nullptr && ClipSync::whyNotFix (*c).isEmpty());
        anyTurned = anyTurned || r.result.polarity == Polarity::inverted;
    }

    const bool playing = preview.isPlaying();
    const bool same = isSameTake();
    both.setButtonText (playing ? T ("Parar") : same ? T ("Suma: como está") : T ("Las dos a la vez"));
    sides.setButtonText (playing ? T ("Parar") : same ? T ("Suma: invertida") : T ("Una en cada lado"));
    sameTake.setEnabled (ready || job->work == Work::analyse);
    for (auto* b : { &both, &sides }) b->setEnabled (playing || (ready && canListen));
    point.setEnabled (ready && canListen);
    where.setEnabled (ready || job->work == Work::analyse);
    fixDrift.setEnabled (ready && anyDrift && ! same);
    fixDrift.setButtonText (same ? T ("Corregir la deriva: no hace falta, los micros de una misma toma comparten reloj")
                                 : ready && ! anyDrift ? T ("Corregir la deriva del reloj: ninguna tiene una que se note") : T ("Corregir la deriva del reloj en una copia del archivo (el original no se toca)"));

    // Nunca apagado sin decir por que
    if (same)
    {
        const bool chosen = juce::isPositiveAndBelow (row, (int) rows.size()) && row != master;
        fixPolarity.setEnabled (chosen);
        fixPolarity.setToggleState (chosen && rows[(size_t) row].turn, juce::dontSendNotification);
        fixPolarity.setButtonText (chosen ? T ("Invertir la polaridad de «") + rows[(size_t) row].source.name + T ("» (escucha antes la suma de las dos maneras)")
                                          : T ("Invertir la polaridad: elige antes en la tabla una toma que no sea la que manda"));
    }
    else
    {
        fixPolarity.setEnabled (ready && anyTurned);
        fixPolarity.setButtonText (! ready ? T ("Dar la vuelta a las que tengan la polaridad invertida: espera a que acabe de comparar")
                                           : anyTurned ? T ("Dar la vuelta a las que tengan la polaridad invertida")
                                                       : T ("Dar la vuelta a las que tengan la polaridad invertida: ninguna la tiene (para hacerlo a mano, el menú del clip)"));
    }
    company.setEnabled (ready);
    accept.setEnabled (ready && moving > 0);
    accept.setButtonText (moving > 1 ? T ("Mover ") + juce::String (moving) + T (" clips") : T ("Mover el clip"));
    bar.setVisible (! ready && job->work != Work::preview);
    detail.setText (explain (row), juce::dontSendNotification);

    juce::String s;
    if (! ready)
    {
        const int i = job->current;
        s = job->work == Work::analyse ? T ("Comparando") : job->work == Work::fix ? T ("Escribiendo la copia") : T ("Preparando la escucha");
        if (juce::isPositiveAndBelow (i, (int) rows.size())) s << ": " << rows[(size_t) i].source.name;
        s << T ("…");
    }
    else s = left.isEmpty() ? juce::String() : T ("No se usan: ") + left;
    status.setText (s, juce::dontSendNotification);
    table.updateContent();
    table.repaint();
}

void SyncPanel::cellClicked (int row, int column, const juce::MouseEvent&)
{
    if (column == rules) juce::MessageManager::callAsync ([p = juce::Component::SafePointer<SyncPanel> (this), row] { if (p != nullptr) p->setMaster (row); });
    if (column == use && job == nullptr && juce::isPositiveAndBelow (row, (int) rows.size())) setUse (row, ! rows[(size_t) row].use);
}

void SyncPanel::paintRowBackground (juce::Graphics& g, int row, int, int, bool selected)
{
    if (selected)            g.fillAll (txui::accent.withAlpha (0.16f));
    else if (row % 2 == 1)   g.fillAll (juce::Colours::white.withAlpha (0.02f));
}

void SyncPanel::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& r = rows[(size_t) row];
    const auto& f = r.result;
    const bool isMaster = row == master, found = r.done && f.found();

    if (column == rules)
    {
        const auto c = juce::Rectangle<float> (0, 0, (float) w, (float) h).withSizeKeepingCentre (14.0f, 14.0f);
        g.setColour (isMaster ? txui::accent : txui::dim);
        g.drawEllipse (c, 1.5f);
        if (isMaster) g.fillEllipse (c.reduced (4.0f));
        return;
    }

    if (column == use)
    {
        if (! found) return;
        const auto c = juce::Rectangle<float> (0, 0, (float) w, (float) h).withSizeKeepingCentre (15.0f, 15.0f);
        g.setColour (r.use ? txui::accent : txui::dim);
        g.drawRoundedRectangle (c, 3.0f, 1.5f);
        if (r.use) { juce::Path p; p.startNewSubPath (c.getX() + 3.5f, c.getCentreY()); p.lineTo (c.getX() + 6.5f, c.getBottom() - 4.0f); p.lineTo (c.getRight() - 3.5f, c.getY() + 4.0f); g.strokePath (p, juce::PathStrokeType (2.0f)); }
        return;
    }

    if (edit == nullptr) return;
    juce::String s;
    auto colour = found || isMaster || column == name ? txui::text : txui::dim;
    const double rate = SessionFormat::of (*edit).rate;

    switch (column)
    {
        case name:      s = r.source.name; break;
        case tc:
            if (isMaster) { s = T ("no se mueve"); colour = txui::dim; }
            else if (found) s = (r.by < 0.0 ? T ("−") : juce::String ("+")) + juce::String (tc::toString (tc::nearestFrame (std::abs (r.by), SessionTc::rate (*edit)), SessionTc::rate (*edit)));
            else if (r.done) s = T ("no encaja");
            break;
        case ms:        if (found) s = withSign (r.by * 1000.0, 3); break;
        case samples:   if (found) s = withSign (r.by * rate, 2); break;
        case polarity:
            if (found && isSameTake()) { s = r.turn ? T ("se invierte") : T ("como está"); if (r.turn) colour = txui::warm; break; }
            if (found) s = f.polarity == Polarity::same ? T ("igual") : f.polarity == Polarity::inverted ? T ("invertida") : T ("dudosa");
            if (found && f.polarity != Polarity::same) colour = txui::warm;
            break;
        case trust:
            if (found) { s = f.trust == Trust::high ? T ("alta") : f.trust == Trust::medium ? T ("media") : T ("baja"); colour = f.trust == Trust::high ? juce::Colour (0xff5fd08a) : txui::warm; }
            break;
        case drift:
            if (! found) break;
            if (isSameTake())               { s = T ("mismo reloj"); colour = txui::dim; }
            else if (f.why == Why::jumps)   { s = T ("a saltos"); colour = txui::warm; }
            else if (! f.driftKnown)        { s = T ("muy corta para medirla"); colour = txui::dim; }
            else if (! drifts (f))          { s = T ("no"); colour = txui::dim; }
            else                            s = withSign (f.driftPpm, 1) + " ppm, " + number (std::abs (f.driftAtEnd()) * 1000.0, 1) + " ms";
            break;
        default: break;
    }

    g.setColour (colour);
    g.setFont (juce::FontOptions (13.5f));
    g.drawText (s, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
}

juce::String SyncPanel::getCellTooltip (int row, int column)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return {};
    if (column == name) return rows[(size_t) row].source.name + "\n" + rows[(size_t) row].source.file.getFileName();
    if (column == drift) return T ("Lo que se separan los relojes, en partes por millón, y cuánto suma al final de la toma.");
    return column == rules ? T ("La que no se mueve") : juce::String();
}

void SyncPanel::paint (juce::Graphics& g)      { g.fillAll (juce::Colour (0xff1b1e23)); }

void SyncPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    title.setBounds (r.removeFromTop (24));
    r.removeFromTop (4);
    auto bottom = r.removeFromBottom (32);
    accept.setBounds (bottom.removeFromRight (150).reduced (2));
    cancel.setBounds (bottom.removeFromRight (110).reduced (2));
    bar.setBounds (bottom.removeFromRight (190).reduced (6, 7));
    status.setBounds (bottom);
    r.removeFromBottom (6);
    fixPolarity.setBounds (r.removeFromBottom (24));
    fixDrift.setBounds (r.removeFromBottom (24));
    company.setBounds (r.removeFromBottom (24));
    sameTake.setBounds (r.removeFromBottom (24));
    r.removeFromBottom (6);
    auto row = r.removeFromBottom (30);
    whereLabel.setBounds (row.removeFromLeft (60));
    where.setBounds (row.removeFromLeft (230).reduced (0, 2));
    sides.setBounds (row.removeFromRight (150).reduced (2));
    both.setBounds (row.removeFromRight (150).reduced (2));
    point.setBounds (row.removeFromRight (130).reduced (2));
    pointLabel.setBounds (row.removeFromRight (74));
    r.removeFromBottom (4);
    detail.setBounds (r.removeFromBottom (58));
    r.removeFromBottom (4);
    table.setBounds (r);
}
} // namespace txs
