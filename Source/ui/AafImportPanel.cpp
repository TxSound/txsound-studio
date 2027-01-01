#include "AafImportPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "FormatCheck.h"
#include "Notice.h"
#include "engine/AafSort.h"
#include "engine/PairUp.h"
#include "engine/Routing.h"
#include "engine/TrackHelpers.h"
#include "engine/VideoFile.h"

namespace txs
{

namespace
{
    void tell (juce::MessageBoxIconType icon, const juce::String& text)
    {
        txs::notice (icon, T ("Importar AAF"), text);
    }

    const char* const sortingKey = "txAafProfile";          // «-»: pista a pista

    juce::String plural (int n, const char* one, const char* many)      { return juce::String (n) + " " + T (n == 1 ? one : many); }

    /** Leer el AAF y buscar su audio: con un disco de red puede tardar. */
    struct Reader : public juce::ThreadWithProgressWindow
    {
        Reader (AppContext& c, const juce::File& f, std::function<void()> v)
            : ThreadWithProgressWindow (T ("Leyendo el AAF"), true, false), ctx (c), file (f), onVideo (std::move (v))
        {
            setProgress (-1.0);
            setStatusMessage (T ("Buscando su audio…"));
        }

        void run() override                                             { result = Aaf::read (file, {}, *doc); }
        void threadComplete (bool) override;

        AppContext& ctx;
        const juce::File file;
        std::function<void()> onVideo;
        std::shared_ptr<Aaf::Document> doc = std::make_shared<Aaf::Document>();
        juce::Result result { juce::Result::ok() };
    };

    /** Prepara el audio con barra de progreso y Cancelar; al acabar, lo pone en la sesion. */
    struct Job : public juce::ThreadWithProgressWindow
    {
        Job (AppContext& c, std::shared_ptr<Aaf::Document> d, AafImportPanel::Options o, std::function<void()> v)
            : ThreadWithProgressWindow (T ("Importar AAF"), true, true, 10000, T ("Cancelar")),
              ctx (c), doc (std::move (d)), options (o), onVideo (std::move (v)), session (c.studio.getSessionFile())
        {
            if (options.profile.isNotEmpty())
                AafSort::joinPairs (*doc);
        }

        void run() override
        {
            result = Aaf::prepare (ctx.studio.getEngine(), *doc, session.getParentDirectory(), options.copy, prepared,
                                   [this] (double p, const juce::String& what)
                                   {
                                       setProgress (options.profile.isNotEmpty() ? p * 0.8 : p);
                                       if (what.isNotEmpty()) setStatusMessage (what);
                                       return ! threadShouldExit();
                                   });

            if (result.wasOk() && options.profile.isNotEmpty())
            {
                setStatusMessage (T ("Escuchando los clips para saber qué son…"));
                kinds = AafSort::listen (prepared, [this] (double p) { setProgress (0.8 + 0.1 * p); return ! threadShouldExit(); });
                if (! threadShouldExit())
                {
                    setStatusMessage (T ("Buscando parejas L y R…"));
                    joined = PairUp::join (ctx.studio.getEngine(), *doc, prepared, kinds, [this] (double p) { setProgress (0.9 + 0.1 * p); return ! threadShouldExit(); });
                }
            }
        }

        void threadComplete (bool cancelled) override
        {
            const std::unique_ptr<Job> self (this);
            auto* e = ctx.edit();

            if (cancelled || e == nullptr || ctx.studio.getSessionFile() != session)
            {
                if (result.wasOk()) prepared.folder.deleteRecursively();        // acabo justo al cancelar
                if (onDone && e != nullptr && ctx.studio.getSessionFile() == session) { AafImport::Outcome o; o.cancelled = true; onDone (o); }
                return;
            }

            if (result.failed())
            {
                if (! onDone) return tell (juce::MessageBoxIconType::WarningIcon, result.getErrorMessage());
                AafImport::Outcome o;
                o.error = result.getErrorMessage();
                return onDone (o);
            }

            juce::String text, summary;
            const auto before = FormatCheck::clipsNow (*e);
            const juce::ScopeGuard check { [&] { if (! onDone) FormatCheck::afterImport (ctx, before); } };     // en un zip, al final y de una vez

            if (options.profile.isNotEmpty())
            {
                juce::String problem;
                const auto sorted = AafSort::sort (*e, *doc, prepared, kinds, WorkProfile::load (options.profile, &problem), options.where);
                Aaf::apply (*e, sorted->document, sorted->prepared, sorted->where);
                summary = AafSort::describe (*sorted);
                if (! joined.empty())
                {
                    summary << T (" · ") << plural ((int) joined.size(), "pareja L y R unida", "parejas L y R unidas");
                    prepared.warnings.insert (0, plural ((int) joined.size(), "pareja de clips mono unida en uno estéreo", "parejas de clips mono unidas en uno estéreo") + T (". Si alguna no lo era, sepárala en «Qué es cada audio»."));
                }
                text = (sorted->where.profile.isNotEmpty() ? T ("Reparto automático (perfil ") + sorted->where.profile + "): " : T ("Reparto en las pistas de la plantilla: ")) + summary + "\n\n" + Aaf::report (sorted->document, &sorted->prepared);
                if (problem.isNotEmpty()) prepared.warnings.insert (0, problem);
            }
            else
            {
                Aaf::apply (*e, *doc, prepared, options.where);
                text = Aaf::report (*doc, &prepared);
            }

            const auto report = prepared.folder.getChildFile (T ("Informe del AAF.txt"));
            report.replaceWithText (text, false, false, "\r\n");

            if (options.where.video && doc->video && doc->video->file.existsAsFile() && onVideo)
                onVideo();

            if (onDone) return onDone ({ true, false, {}, summary, prepared.warnings, report });

            if (! prepared.warnings.isEmpty())
            {
                juce::StringArray first (prepared.warnings);
                const int more = first.size() - 8;
                if (more > 0) { first.removeRange (8, more); first.add (T ("…y ") + juce::String (more) + T (" avisos más.")); }
                const auto rest = T ("\n\nLos clips sin audio están en su sitio. La lista completa está en ") + report.getRelativePathFrom (session.getParentDirectory()) + ".";
                tell (juce::MessageBoxIconType::InfoIcon, T ("Importado, con avisos:\n\n") + first.joinIntoString ("\n") + rest);
            }
        }

        AppContext& ctx;
        const std::shared_ptr<Aaf::Document> doc;
        const AafImportPanel::Options options;
        std::function<void()> onVideo;
        std::function<void (const AafImport::Outcome&)> onDone;
        const juce::File session;
        Aaf::Prepared prepared;
        AafSort::Kinds kinds;
        std::vector<PairUp::Joined> joined;
        juce::Result result { juce::Result::ok() };
    };

    void Reader::threadComplete (bool)
    {
        const std::unique_ptr<Reader> self (this);

        if (ctx.edit() == nullptr) return;
        if (result.failed()) return tell (juce::MessageBoxIconType::WarningIcon, result.getErrorMessage());
        if (doc->numClips() == 0 && ! doc->video) return tell (juce::MessageBoxIconType::InfoIcon, file.getFileName() + T (" no tiene clips de audio."));

        auto* panel = new AafImportPanel (ctx, doc);
        panel->onImport = [&c = ctx, d = doc, v = onVideo] (AafImportPanel::Options o)
        {
            if (c.edit() != nullptr) (new Job (c, d, o, v))->launchThread();        // se borra solo al terminar
        };

        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
        o.dialogTitle = T ("Importar AAF");
        o.dialogBackgroundColour = juce::Colour (0xff1c2026);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "AafImportPanel"); }
    }
}

void AafImport::start (AppContext& ctx, std::shared_ptr<Aaf::Document> d, AafImportPanel::Options o, std::function<void (const Outcome&)> onDone)
{
    if (ctx.edit() == nullptr) return;
    auto* job = new Job (ctx, std::move (d), std::move (o), std::function<void()>());       // se borra solo al terminar
    job->onDone = std::move (onDone);
    job->launchThread();
}

//==============================================================================
juce::String AafImportPanel::describe (const Aaf::Document& d)
{
    const int seconds = (int) std::ceil (d.end());
    juce::String t;
    t << plural ((int) d.tracks.size(), "pista", "pistas") << T (" · ") << plural (d.numClips(), "clip", "clips")
      << T (" · ") << seconds / 60 << ":" << juce::String (seconds % 60).paddedLeft ('0', 2)
      << T (" · ") << juce::String (d.fps, std::abs (d.fps - std::round (d.fps)) < 0.001 ? 0 : 3).replaceCharacter ('.', ',') << " fps"
      << T (" · TC ") << d.startTc;
    if (d.product.isNotEmpty()) t << T (" · ") << d.product;
    return t;
}

AafImportPanel::AafImportPanel (AppContext& c, std::shared_ptr<Aaf::Document> d) : ctx (c), doc (std::move (d))
{
    auto style = [this] (juce::Label& l, juce::Colour colour, float size, bool bold = false)
    {
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, colour);
        l.setJustificationType (juce::Justification::topLeft);
        l.setBorderSize ({ 1, 0, 1, 0 });
        addAndMakeVisible (l);
    };
    style (name, txui::text, 15.0f, true);
    style (details, txui::dim, 13.0f);
    style (missing, txui::text, 13.0f);
    style (positionLabel, txui::text, 14.0f);
    style (startLabel, txui::text, 14.0f);
    style (startNote, txui::dim, 13.0f);
    style (warning, juce::Colour (0xffe0a040), 13.0f);
    name.setText (doc->name, juce::dontSendNotification);
    details.setText (describe (*doc), juce::dontSendNotification);
    positionLabel.setText (T ("Colocar"), juce::dontSendNotification);
    startLabel.setText (T ("TC de inicio"), juce::dontSendNotification);

    list.setMultiLine (true, false);
    list.setReadOnly (true);
    list.setCaretVisible (false);
    list.setFont (juce::FontOptions (13.0f));
    list.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14171c));
    list.setColour (juce::TextEditor::textColourId, txui::text);

    search.setButtonText (T ("Buscar en una carpeta…"));
    search.onClick = [this] { chooseFolder(); };
    copy.setButtonText (T ("Copiar el audio a la carpeta de la sesión"));
    copy.setToggleState (true, juce::dontSendNotification);
    markers.setButtonText (doc->markers.empty() ? T ("Marcadores (no trae)") : T ("Marcadores (") + juce::String ((int) doc->markers.size()) + ")");
    markers.setToggleState (! doc->markers.empty(), juce::dontSendNotification);
    markers.setEnabled (! doc->markers.empty());

    // --- Donde
    bool empty = true;
    if (auto* e = ctx.edit())
    {
        for (auto t : te::getAudioTracks (*e)) empty = empty && t->getClips().isEmpty();

        const auto& r = SessionTc::rate (*e);
        juce::String w;
        if (! doc->rateSupported)
            w = T ("Studio no trabaja a ") + juce::String (doc->fps, 2).replaceCharacter ('.', ',') + T (" fps: el sonido va en su sitio, pero el TC se verá a ") + juce::String::fromUTF8 (doc->rate.name) + ".";
        else if (juce::String (r.id) != doc->rate.id)
            w = T ("La secuencia va a ") + juce::String::fromUTF8 (doc->rate.name) + T (" y la sesión a ") + juce::String::fromUTF8 (r.name)
                  + (empty ? T (". La primera opción cambia la sesión.") : T (": irán a la vez, pero sus timecodes no coincidirán."));
        rateNote = w;
    }

    const double origin = ctx.edit() != nullptr ? doc->timelineStart (*ctx.edit()) : 0.0;
    if (empty) position.addItem (T ("Al principio, y que la sesión empiece en el TC de abajo"), 4);
    position.addItem (T ("En el TC de abajo"), 1);
    position.addItem (T ("Al principio de la sesión"), 2);
    position.addItem (T ("En el cursor"), 3);
    // En su TC, si queda a mano; a horas del principio no se veria
    position.setSelectedId (empty ? 4 : origin >= 0.0 && origin <= 3600.0 ? 1 : 2, juce::dontSendNotification);
    position.onChange = [this] { updateStart(); };

    start.setJustification (juce::Justification::centredLeft);
    start.setInputRestrictions (11, "0123456789:;., ");
    start.setFont (juce::FontOptions (15.0f));
    start.setSelectAllWhenFocused (true);
    start.setText (doc->startTc, false);
    start.onTextChange = [this] { updateStart(); };
    fromAaf.setButtonText (T ("El del AAF"));
    fromAaf.onClick = [this] { start.setText (doc->startTc, true); };

    import.setButtonText (T ("Importar"));
    MainKey::accept (import);
    import.onClick = [this]
    {
        const auto o = getOptions();
        auto done = onImport;
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (1);
        if (done) done (o);
    };
    cancel.setButtonText (T ("Cancelar"));
    cancel.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };

    for (auto* x : std::initializer_list<juce::Component*> { &list, &search, &copy, &video, &markers, &position, &start, &fromAaf, &import, &cancel })
        addAndMakeVisible (x);

    // --- Reparto: solo, con un perfil, o pista a pista
    {
        const auto names = WorkProfile::names();
        for (int i = 0; i < names.size(); ++i) sorting.addItem (T ("Automático: cada clip a su pista  ·  perfil ") + names[i], 100 + i);
        sorting.addSeparator();
        sorting.addItem (T ("A mano: cada pista del AAF, a donde yo diga"), 1);
        const auto last = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getValue (sortingKey);
        sorting.setSelectedId (last == "-" ? 1 : 100 + juce::jmax (0, names.indexOf (last, true)), juce::dontSendNotification);
        sorting.onChange = [this, names]
        {
            const int id = sorting.getSelectedId();
            ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (sortingKey, id >= 100 ? names[id - 100] : juce::String ("-"));
            refresh();
        };
        style (sortLabel, txui::text, 14.0f);
        sortLabel.setText (T ("Reparto"), juce::dontSendNotification);
        style (sortNote, txui::dim, 13.0f);
        sortNote.setText (T ("Studio pone cada clip en su pista (locución, totales, efectos, música…) por su nombre y por cómo suena, y junta en una los que no se pisan. "
                             "Si la sesión ya tiene esa pista y hay sitio, va ahí. No borra nada, y un solo Deshacer lo quita todo.\n\n"
                             "Lo que esté mal, muévelo a mano: al guardar la sesión lo aprende para los siguientes AAF."), juce::dontSendNotification);
        HelpCatalog::tag (sorting, "aaf.sort");
        addAndMakeVisible (sorting);
    }

    HelpCatalog::tag (*this, "aaf.import");
    buildRows();
    refresh();
    updateStart();
    setSize (680, 610);
}

void AafImportPanel::buildRows()
{
    juce::StringArray names;

    if (auto* e = ctx.edit())
        for (auto t : te::getAudioTracks (*e))
            if (Routing::isSourceTrack (*t) && ! TrackHelpers::isInstrumentTrack (*t))
            {
                existing.push_back (t->itemID);
                names.add (t->getName() + (TrackHelpers::isStereo (*t) ? T ("  (estéreo)") : "  (mono)"));
            }

    for (size_t i = 0; i < doc->tracks.size(); ++i)
    {
        const auto& k = doc->tracks[i];
        if (k.clips.empty()) continue;

        Row r;
        r.track = i;
        r.name = std::make_unique<juce::Label> (juce::String(), k.name + ": " + plural ((int) k.clips.size(), "clip", "clips") + (k.muted ? " (mute)" : ""));
        r.name->setFont (juce::FontOptions (13.0f));
        r.name->setColour (juce::Label::textColourId, txui::text);
        r.to = std::make_unique<juce::ComboBox>();
        r.to->addItem (T ("Pista nueva"), 1);
        r.to->addItem (T ("No importar"), 2);
        r.to->addSeparator();
        for (int n = 0; n < names.size(); ++n) r.to->addItem (T ("→ ") + names[n], 10 + n);
        r.to->setSelectedId (1, juce::dontSendNotification);
        r.to->onChange = [this] { rowChanged(); };
        HelpCatalog::tag (*r.to, "aaf.destination");
        rowHolder.addAndMakeVisible (*r.name);
        rowHolder.addAndMakeVisible (*r.to);
        rows.push_back (std::move (r));
    }

    rowView.setViewedComponent (&rowHolder, false);
    rowView.setScrollBarsShown (true, false);
    addAndMakeVisible (rowView);

    byName.setButtonText (T ("Emparejar por nombre"));
    HelpCatalog::tag (byName, "aaf.destination");
    byName.onClick = [this, names]
    {
        auto* e = ctx.edit();
        if (e == nullptr) return;

        for (auto& r : rows)
            for (size_t n = 0; n < existing.size(); ++n)
                if (auto* t = te::findTrackForID (*e, existing[n]); t != nullptr && t->getName().trim().equalsIgnoreCase (doc->tracks[r.track].name.trim()))
                    r.to->setSelectedId (10 + (int) n, juce::dontSendNotification);

        rowChanged();
    };
    byName.setEnabled (! existing.empty());
    addAndMakeVisible (byName);

    rowNote.setFont (juce::FontOptions (12.5f));
    rowNote.setColour (juce::Label::textColourId, txui::dim);
    rowNote.setBorderSize ({ 1, 0, 1, 0 });
    rowNote.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (rowNote);
    rowChanged();
}

void AafImportPanel::rowChanged()
{
    int into = 0;
    for (auto& r : rows) into += r.to->getSelectedId() >= 10 ? 1 : 0;

    rowNote.setText (into == 0 ? T ("Puedes llevar cada pista a una nueva o a una que ya exista.")
                               : T ("En las que ya existen se sustituye solo el trozo que ocupa el AAF. Lo de antes y lo de después se queda."), juce::dontSendNotification);
}

void AafImportPanel::layoutRows()
{
    constexpr int h = 28;
    const int w = rowView.getWidth() - rowView.getScrollBarThickness() - 2;
    rowHolder.setSize (w, juce::jmax (1, (int) rows.size() * h));

    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto line = juce::Rectangle<int> (0, (int) i * h, w, h).reduced (4, 2);
        rows[i].to->setBounds (line.removeFromRight (260));
        rows[i].name->setBounds (line.withTrimmedRight (8));
    }
}

void AafImportPanel::updateStart()
{
    auto* e = ctx.edit();
    const int where = position.getSelectedId();
    const bool typed = where == 1 || where == 4;
    juce::String note, problem;
    startTime.reset();

    start.setEnabled (typed);
    start.setAlpha (typed ? 1.0f : 0.4f);

    if (e != nullptr && where == 1)
    {
        startTime = SessionTc::parse (*e, start.getText(), problem);
        if (startTime) note = SessionTc::format (*e, *startTime);
    }
    else if (e != nullptr && where == 4)
    {
        if (const auto f = tc::parse (start.getText().trim().toStdString(), doc->rate)) { startTime = 0.0; note = tc::toString (*f, doc->rate); }
        else problem = T ("Escribe el TC de inicio: HH:MM:SS:FF, o solo minutos y segundos (1:30).");
    }
    else if (e != nullptr)
    {
        startTime = where == 3 ? e->getTransport().getPosition().inSeconds() : 0.0;
        note = SessionTc::format (*e, *startTime);
    }

    fromAaf.setVisible (typed && start.getText() != doc->startTc);
    startNote.setText (problem.isEmpty() ? T ("Empezará en ") + note + T ("  ·  en el AAF, ") + doc->startTc : juce::String(), juce::dontSendNotification);
    warning.setText (problem.isNotEmpty() ? problem : rateNote, juce::dontSendNotification);
    import.setEnabled (problem.isEmpty());
}

void AafImportPanel::refresh()
{
    const int lost = doc->numMissing();
    juce::String t;

    if (lost > 0)
    {
        t << T ("Audio sin encontrar:\n");
        for (auto& s : doc->sources)
            if (s.missing()) t << "  " << (s.original.isNotEmpty() ? Aaf::pathOf (s.original) : s.name) << "\n";
    }

    list.setText (t.trimEnd(), false);
    list.setVisible (lost > 0);
    const bool automatic = sorting.getSelectedId() >= 100;
    sortNote.setVisible (automatic);
    rowView.setVisible (! automatic);
    rowNote.setVisible (! automatic);
    byName.setVisible (! automatic);
    resized();
    missing.setText (lost > 0 ? T ("Faltan ") + juce::String (lost) + T (" de ") + plural ((int) doc->sources.size(), "archivo de audio", "archivos de audio") + "."
                              : T ("Está todo su audio."), juce::dontSendNotification);
    missing.setColour (juce::Label::textColourId, lost > 0 ? juce::Colour (0xffe0a040) : txui::dim);

    const bool found = doc->video && doc->video->file.existsAsFile();
    search.setVisible (lost > 0 || (doc->video && ! found && ! doc->video->embedded));
    video.setButtonText (! doc->video ? T ("Vídeo (no trae)") : found ? T ("Vídeo: ") + doc->video->file.getFileName()
                                      : doc->video->embedded ? T ("Vídeo (va dentro del AAF: expórtalo aparte)") : T ("Vídeo (no se encuentra: ") + doc->video->name + ")");
    video.setEnabled (found);
    video.setToggleState (found, juce::dontSendNotification);
}

void AafImportPanel::searchIn (const juce::File& folder)
{
    juce::MouseCursor::showWaitCursor();
    Aaf::locate (*doc, folder);
    juce::MouseCursor::hideWaitCursor();
    refresh();
}

void AafImportPanel::chooseFolder()
{
    auto chooser = std::make_shared<juce::FileChooser> (T ("Carpeta donde está el audio"), doc->file.getParentDirectory());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [sp = juce::Component::SafePointer<AafImportPanel> (this), chooser] (const juce::FileChooser& fc)
                          {
                              if (sp != nullptr && fc.getResult().isDirectory()) sp->searchIn (fc.getResult());
                          });
}

AafImportPanel::Options AafImportPanel::getOptions() const
{
    Options o;
    o.where.destinations.resize (doc->tracks.size());

    for (auto& r : rows)
        if (const int id = r.to->getSelectedId(); id == 2)
            o.where.destinations[r.track].skip = true;
        else if (id >= 10)
            o.where.destinations[r.track].track = existing[(size_t) (id - 10)];

    if (const int id = sorting.getSelectedId(); id >= 100)
    {
        o.profile = WorkProfile::names()[id - 100];
        o.where.destinations.clear();
    }

    o.copy = copy.getToggleState();
    o.where.video = video.getToggleState();
    o.where.markers = markers.getToggleState();
    o.where.sessionAtStart = position.getSelectedId() == 4;

    if (o.where.sessionAtStart) o.where.startTc = start.getText().trim();
    else                        o.where.start = startTime.value_or (0.0);

    return o;
}

void AafImportPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    name.setBounds (r.removeFromTop (22));
    details.setBounds (r.removeFromTop (22));
    r.removeFromTop (6);

    auto buttons = r.removeFromBottom (30);
    import.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (8);
    cancel.setBounds (buttons.removeFromRight (110));
    r.removeFromBottom (6);
    warning.setBounds (r.removeFromBottom (38));
    r.removeFromBottom (2);
    auto row = r.removeFromBottom (28);
    startLabel.setBounds (row.removeFromLeft (92).withTrimmedTop (5));
    start.setBounds (row.removeFromLeft (120));
    fromAaf.setBounds (row.removeFromRight (100));
    startNote.setBounds (row.withTrimmedLeft (12).withTrimmedRight (10).withTrimmedTop (6));
    r.removeFromBottom (8);
    row = r.removeFromBottom (28);
    positionLabel.setBounds (row.removeFromLeft (92).withTrimmedTop (5));
    position.setBounds (row.removeFromLeft (400));
    r.removeFromBottom (8);
    markers.setBounds (r.removeFromBottom (26));
    video.setBounds (r.removeFromBottom (26));
    copy.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (6);
    row = r.removeFromBottom (28);
    search.setBounds (row.removeFromRight (190));
    missing.setBounds (row.withTrimmedTop (5));
    r.removeFromBottom (6);
    if (list.isVisible())
    {
        list.setBounds (r.removeFromBottom (juce::jmin (84, r.getHeight() / 3)));
        r.removeFromBottom (6);
    }

    row = r.removeFromTop (28);
    sortLabel.setBounds (row.removeFromLeft (92).withTrimmedTop (5));
    sorting.setBounds (row);
    r.removeFromTop (8);
    sortNote.setBounds (r);

    row = r.removeFromBottom (26);
    byName.setBounds (row.removeFromRight (190));
    rowNote.setBounds (row.withTrimmedRight (10).withTrimmedTop (3));
    r.removeFromBottom (6);
    rowView.setBounds (r);
    layoutRows();
}

//==============================================================================
void AafImport::show (AppContext& ctx, const juce::File& f, std::function<void()> onVideo)
{
    if (ctx.edit() != nullptr)
        (new Reader (ctx, f, std::move (onVideo)))->launchThread();
}

void AafImport::choose (AppContext& ctx, std::function<void()> onVideo)
{
    if (ctx.edit() == nullptr) return;
    auto chooser = std::make_shared<juce::FileChooser> (T ("Importar AAF"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.aaf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [&ctx, chooser, onVideo] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) show (ctx, fc.getResult(), onVideo); });
}

} // namespace txs
