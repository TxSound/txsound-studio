#include "TextPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackHelpers.h"

namespace txs
{
struct TextPanel::KindChip : public juce::Component
{
    KindChip (TextPanel& p, Texts::Kind k) : panel (p), kind (std::move (k)) { HelpCatalog::tag (*this, "text.kinds"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    int wanted() const { return 34 + (int) juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (13.0f)), kind.name); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (kind.colour.withAlpha (0.22f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (kind.colour);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.fillEllipse (r.removeFromLeft (20.0f).withSizeKeepingCentre (9.0f, 9.0f));
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (kind.name, r.withTrimmedLeft (2.0f), juce::Justification::centredLeft, true);
    }

    void mouseUp (const juce::MouseEvent&) override { panel.kindMenu (kind, *this); }

    TextPanel& panel;
    Texts::Kind kind;
};

//==============================================================================
namespace
{
/** El guion: se abre, se pega o se corrige, y se coloca o se deja para la transcripcion. */
struct ScriptBox : public juce::Component
{
    ScriptBox (AppContext& c, TextPanel& p) : ctx (c), panel (&p)
    {
        for (auto* b : { &open, &place, &close }) addAndMakeVisible (b);
        for (auto* x : { &info, &kindLabel }) { x->setColour (juce::Label::textColourId, txui::dim); addAndMakeVisible (x); }
        HelpCatalog::tag (open, "text.script");
        HelpCatalog::tag (place, "text.script");
        HelpCatalog::tag (box, "text.script");
        HelpCatalog::tag (kind, "text.kinds");
        info.setText (T ("Abre un PDF, un Word o un texto, o pega aquí el guion. Se guarda con la sesión. Para colocar solo una parte, selecciónala."), juce::dontSendNotification);
        info.setJustificationType (juce::Justification::topLeft);
        kindLabel.setText ("Tipo", juce::dontSendNotification);
        box.setMultiLine (true, true);
        box.setReturnKeyStartsNewLine (true);
        box.setFont (juce::FontOptions (15.0f));
        addAndMakeVisible (box);
        addAndMakeVisible (kind);
        setSize (680, 520);

        if (auto e = ctx.edit())
        {
            box.setText (Texts::script (*e).joinIntoString ("\n"), juce::dontSendNotification);
            int n = 0;
            for (auto& k : Texts::kinds (*e)) { ids.add (k.id); kind.addItem (k.name, ++n); }
            kind.setSelectedId (juce::jmin (2, n), juce::dontSendNotification);
        }

        open.onClick = [this]
        {
            chooser = std::make_shared<juce::FileChooser> (T ("Abrir el guion"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), ScriptText::wildcard);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp = juce::Component::SafePointer<ScriptBox> (this)] (const juce::FileChooser& f)
            {
                if (sp == nullptr || f.getResult() == juce::File()) return;
                juce::StringArray lines;
                if (auto r = ScriptText::read (f.getResult(), lines); r.failed())
                    txs::notice (juce::MessageBoxIconType::WarningIcon, f.getResult().getFileName(), r.getErrorMessage());
                else
                {
                    sp->box.setText (lines.joinIntoString ("\n"), juce::dontSendNotification);
                    sp->keep();
                }
            });
        };

        MainKey::accept (place);
        place.onClick = [this]
        {
            keep();
            auto e = ctx.edit();
            if (e == nullptr) return;
            const auto part = box.getHighlightedText();
            const int n = TextPanel::placeScript (*e, juce::StringArray::fromLines (part.trim().isNotEmpty() ? part : box.getText()), ids[kind.getSelectedItemIndex()], e->getTransport().getPosition().inSeconds());
            info.setText (n == 0 ? T ("No hay nada que colocar.") : juce::String (n) + (n == 1 ? T (" texto colocado.") : T (" textos colocados.")), juce::dontSendNotification);
            if (panel != nullptr) panel->refresh();
        };

        close.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
    }

    ~ScriptBox() override { keep(); }

    void keep()
    {
        if (auto e = ctx.edit(); e != nullptr && e == session) { auto l = juce::StringArray::fromLines (box.getText()); l.removeEmptyStrings(); Texts::setScript (*e, l); }
        if (panel != nullptr) panel->refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (40);
        open.setBounds (top.removeFromLeft (120).withHeight (28));
        info.setBounds (top.withTrimmedLeft (8));
        auto b = r.removeFromBottom (38).withTrimmedTop (8);
        close.setBounds (b.removeFromRight (100));
        b.removeFromRight (8);
        place.setBounds (b.removeFromRight (240));
        kindLabel.setBounds (b.removeFromLeft (44));
        kind.setBounds (b.removeFromLeft (160));
        r.removeFromTop (6);
        box.setBounds (r);
    }

    AppContext& ctx;
    juce::Component::SafePointer<TextPanel> panel;
    te::Edit* session = ctx.edit();
    juce::TextButton open { T ("Abrir…") }, place { T ("Colocar desde el cursor") }, close { "Cerrar" };
    juce::Label info, kindLabel;
    juce::TextEditor box;
    juce::ComboBox kind;
    juce::StringArray ids;
    std::shared_ptr<juce::FileChooser> chooser;
};

/** Que pistas se escuchan y con que tipo entra cada una. */
struct TranscribeBox : public juce::Component
{
    struct Row : public juce::Component
    {
        Row (te::AudioTrack& t, const juce::Array<Texts::Kind>& kinds, int chosen) : id (t.itemID), title (t.getName())
        {
            name.setText (title, juce::dontSendNotification);
            kind.addItem (T ("No escuchar"), 1);
            int n = 2;
            for (auto& k : kinds) kind.addItem (k.name, n++);
            kind.setSelectedId (chosen + 2, juce::dontSendNotification);
            HelpCatalog::tag (kind, "text.transcribe");
            addAndMakeVisible (name);
            addAndMakeVisible (kind);
        }
        void resized() override { auto r = getLocalBounds().reduced (4, 2); kind.setBounds (r.removeFromRight (190)); name.setBounds (r); }
        te::EditItemID id;
        juce::String title;
        juce::Label name;
        juce::ComboBox kind;
    };

    TranscribeBox (AppContext& c, TextPanel& p) : ctx (c), panel (&p), props (c.studio.getEngine().getPropertyStorage().getPropertiesFile())
    {
        auto& e = *ctx.edit();
        kinds = Texts::kinds (e);
        juce::Array<te::AudioTrack*> tracks;
        for (auto* t : TrackHelpers::getAudioTracks (e))
            for (auto* clip : t->getClips())
                if (dynamic_cast<te::AudioClipBase*> (clip) != nullptr) { tracks.add (t); break; }

        for (auto* t : tracks)
        {
            // La ultima vez con una pista que se llamaba igual; si no, la que se llama como un tipo; si no hay otra, el primero
            int chosen = -1;
            const auto before = props.getValue (keyFor (t->getName()));
            for (int i = 0; i < kinds.size(); ++i)
                if (before == kinds[i].name || (before.isEmpty() && ScriptText::simple (t->getName()).contains (ScriptText::simple (kinds[i].name)))) { chosen = i; break; }
            if (chosen < 0 && tracks.size() == 1) chosen = 0;
            holder.addAndMakeVisible (rows.add (new Row (*t, kinds, chosen)));
        }

        view.setViewedComponent (&holder, false);
        addAndMakeVisible (view);
        for (auto* b : { &start, &close }) addAndMakeVisible (b);
        for (auto* b : { &script, &replace }) { addAndMakeVisible (b); HelpCatalog::tag (*b, "text.transcribe"); }
        HelpCatalog::tag (language, "text.transcribe");
        HelpCatalog::tag (start, "text.transcribe");
        addAndMakeVisible (language);
        addAndMakeVisible (info);
        info.setColour (juce::Label::textColourId, txui::dim);
        info.setJustificationType (juce::Justification::topLeft);
        info.setText (rows.isEmpty() ? T ("No hay pistas con audio en esta sesión.")
                                     : T ("Cada pista se escucha por separado, en este equipo y sin internet, y sus frases entran con el tipo que elijas."), juce::dontSendNotification);

        for (auto [n, name] : { std::pair (1, T ("Español")), { 2, T ("Inglés") }, { 3, T ("Catalán") }, { 4, T ("Gallego") }, { 5, T ("Euskera") }, { 6, T ("Francés") }, { 7, T ("Portugués") }, { 8, T ("Italiano") }, { 9, T ("Alemán") }, { 10, T ("Detectarlo") } })
            language.addItem (name, n);
        language.setSelectedId (juce::jlimit (1, 10, props.getIntValue ("txTranscribeLanguage", 1)), juce::dontSendNotification);

        const bool has = ! Texts::script (e).isEmpty();
        script.setEnabled (has);
        script.setToggleState (has, juce::dontSendNotification);
        script.setButtonText (has ? T ("El texto lo pone el guion; la transcripción, los tiempos") : T ("Usar el guion (no hay ninguno cargado)"));
        replace.setToggleState (true, juce::dontSendNotification);
        start.setEnabled (! rows.isEmpty());

        MainKey::accept (start);
        start.onClick = [this]
        {
            static const char* codes[] { "es", "en", "ca", "gl", "eu", "fr", "pt", "it", "de", "auto" };
            juce::Array<Transcriber::Source> s;
            for (auto* r : rows)
            {
                const int k = r->kind.getSelectedId() - 2;
                props.setValue (keyFor (r->title), k >= 0 ? kinds[k].name : juce::String ("-"));
                if (k >= 0) s.add ({ r->id, r->title, kinds[k].id });
            }
            props.setValue ("txTranscribeLanguage", language.getSelectedId());

            if (s.isEmpty()) return info.setText (T ("Elige al menos una pista."), juce::dontSendNotification);
            auto to = panel;
            const juce::String code (codes[language.getSelectedId() - 1]);
            const bool a = script.getToggleState(), b = replace.getToggleState();
            if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0);
            if (to != nullptr) to->transcribe (s, code, a, b);
        };
        close.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
        setSize (560, juce::jlimit (300, 560, 220 + rows.size() * 32));
    }

    static juce::String keyFor (const juce::String& track) { return "txTranscribe." + ScriptText::simple (track); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        info.setBounds (r.removeFromTop (40));
        auto b = r.removeFromBottom (32);
        close.setBounds (b.removeFromRight (100));
        b.removeFromRight (8);
        start.setBounds (b.removeFromRight (140));
        language.setBounds (b.removeFromLeft (150));
        r.removeFromBottom (6);
        replace.setBounds (r.removeFromBottom (26));
        script.setBounds (r.removeFromBottom (26));
        view.setBounds (r);
        holder.setSize (r.getWidth() - 12, rows.size() * 32);
        for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, i * 32, holder.getWidth(), 32);
    }

    AppContext& ctx;
    juce::Component::SafePointer<TextPanel> panel;
    juce::PropertiesFile& props;
    juce::Array<Texts::Kind> kinds;
    juce::OwnedArray<Row> rows;
    juce::Component holder;
    juce::Viewport view;
    juce::ComboBox language;
    juce::ToggleButton script, replace { T ("Quitar antes los textos de ese tipo que haya en el mismo sitio") };
    juce::TextButton start { "Transcribir" }, close { "Cancelar" };
    juce::Label info;
};

void openBox (AppContext& ctx, juce::Component* content, const juce::String& title, bool resizable)
{
    juce::DialogWindow::LaunchOptions o;
    content->setLookAndFeel (&ctx.lnf);
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (content), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = title;
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.useNativeTitleBar = true;
    o.resizable = resizable;
    if (auto* w = o.launchAsync()) WindowPlace::keep (*w, "Text" + title);
}
} // namespace

//==============================================================================
TextPanel::TextPanel (AppContext& c) : ctx (c), props (c.studio.getEngine().getPropertyStorage().getPropertiesFile())
{
    struct B { juce::TextButton* b; juce::String text; const char* help; };
    for (auto& x : std::initializer_list<B> { { &addButton, T ("Texto en el cursor"), "text.add" }, { &scriptButton, T ("Guion…"), "text.script" }, { &transcribeButton, T ("Transcribir…"), "text.transcribe" },
                                              { &styleButton, T ("Aspecto"), "text.style" }, { &newKind, "+ Tipo", "text.kinds" }, { &splitButton, T ("Dividir en el cursor"), "text.edit" },
                                              { &joinButton, T ("Unir con el siguiente"), "text.edit" }, { &removeButton, "Quitar", "text.edit" } })
    {
        x.b->setButtonText (x.text);
        x.b->setWantsKeyboardFocus (false);
        HelpCatalog::tag (*x.b, x.help);
        addAndMakeVisible (x.b);
    }

    addButton.onClick = [this] { if (onAdd) onAdd(); refresh(); };
    scriptButton.onClick = [this] { openScript(); };
    transcribeButton.onClick = [this] { if (transcriber.isRunning()) transcriber.cancel(); else askTranscribe(); };
    styleButton.onClick = [this] { if (onStyleChange) onStyleChange(); };
    newKind.onClick = [this] { askKind ({ {}, {}, juce::Colour (0xff8fd14f) }, true); };
    splitButton.onClick = [this] { edit (T ("Dividir texto"), [] (te::Edit& e, Texts::Item i) { Texts::split (e, i, e.getTransport().getPosition().inSeconds()); }); };
    joinButton.onClick = [this] { edit (T ("Unir textos"), [] (te::Edit& e, Texts::Item i) { Texts::joinNext (e, i); }); };
    removeButton.onClick = [this] { deleteKeyPressed (0); };

    list.setModel (this);
    list.setRowHeight (30);
    list.setMultipleSelectionEnabled (true);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    HelpCatalog::tag (list, "text.list");
    addAndMakeVisible (list);

    for (auto* t : { &text, &from, &to })
    {
        HelpCatalog::tag (*t, "text.edit");
        addAndMakeVisible (t);
    }
    text.setMultiLine (true, true);
    text.setReturnKeyStartsNewLine (false);
    text.setFont (juce::FontOptions (16.0f));
    text.onReturnKey = text.onFocusLost = [this] { commitText(); };
    text.onEscapeKey = [this] { showCurrent(); };
    from.onReturnKey = from.onFocusLost = to.onReturnKey = to.onFocusLost = [this] { commitTimes(); };
    fromLabel.setText ("Entra", juce::dontSendNotification);
    toLabel.setText ("Sale", juce::dontSendNotification);
    empty.setText (T ("Aún no hay textos.\n\nEscríbelos con «Texto en el cursor», colócalos desde el guion o transcribe las pistas de voz."), juce::dontSendNotification);
    empty.setJustificationType (juce::Justification::centred);
    empty.setInterceptsMouseClicks (false, false);

    for (auto* l : { &fromLabel, &toLabel, &status, &empty })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    HelpCatalog::tag (kindBox, "text.kinds");
    kindBox.onChange = [this]
    {
        if (showing) return;
        const int n = kindBox.getSelectedItemIndex();
        edit (T ("Tipo de texto"), [n] (te::Edit& e, Texts::Item i)
        {
            if (const auto k = Texts::kinds (e); juce::isPositiveAndBelow (n, k.size()))
            {
                Texts::setKind (e, i, k[n].id);
                e.state.setProperty ("txTextLastKind", k[n].id, nullptr);
            }
        });
    };
    addAndMakeVisible (kindBox);
    addChildComponent (progress);
    transcriber.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> d) { finished (r, std::move (d)); };
    setSize (760, 560);
    refresh();
    startTimerHz (5);
}

TextPanel::~TextPanel()
{
    transcriber.onFinish = nullptr;
    list.setModel (nullptr);
}

void TextPanel::paint (juce::Graphics& g)       { g.fillAll (juce::Colour (0xff1c2026)); }

void TextPanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (28);
    addButton.setBounds (top.removeFromLeft (140));
    for (auto* b : { &scriptButton, &transcribeButton, &styleButton }) { top.removeFromLeft (6); b->setBounds (top.removeFromLeft (108)); }
    r.removeFromTop (8);

    auto k = r.removeFromTop (26);
    for (auto* c : chips) { c->setBounds (k.removeFromLeft (juce::jmin (c->wanted(), 160))); k.removeFromLeft (5); }
    newKind.setBounds (k.removeFromLeft (60));
    r.removeFromTop (8);

    auto foot = r.removeFromBottom (22);
    progress.setBounds (foot.removeFromRight (180));
    status.setBounds (foot);
    r.removeFromBottom (6);

    auto below = r.removeFromBottom (118);
    auto row = below.removeFromTop (28);
    fromLabel.setBounds (row.removeFromLeft (46));
    from.setBounds (row.removeFromLeft (108).reduced (0, 1));
    row.removeFromLeft (8);
    toLabel.setBounds (row.removeFromLeft (42));
    to.setBounds (row.removeFromLeft (108).reduced (0, 1));
    row.removeFromLeft (8);
    kindBox.setBounds (row.removeFromLeft (150).reduced (0, 1));
    below.removeFromTop (6);
    auto side = below.removeFromRight (170);
    side.removeFromLeft (8);
    for (auto* b : { &splitButton, &joinButton, &removeButton }) { b->setBounds (side.removeFromTop (25)); side.removeFromTop (3); }
    text.setBounds (below);
    r.removeFromBottom (8);
    list.setBounds (r);
    empty.setBounds (r);
}

//==============================================================================
void TextPanel::refresh()
{
    auto e = ctx.edit();
    juce::String look, kindLook;

    if (e != nullptr)
    {
        for (auto& k : Texts::kinds (*e)) kindLook << k.id << k.name << k.colour.toString() << "|";
        look << kindLook << (int) SessionTc::startFrame (*e) << "|";
        items = Texts::items (*e);
        for (auto& i : items) look << i.id() << i.text() << i.kind() << i.start() << "," << i.length() << "|";
    }
    else items.clear();

    if (std::exchange (kindsLook, kindLook) != kindLook) rebuildKinds();

    if (std::exchange (lastLook, look) != look)
    {
        // La fila elegida sigue siendo el mismo texto aunque cambie de sitio
        list.updateContent();
        int row = -1;
        for (int i = 0; i < items.size(); ++i) if (items[i].id() == currentId) row = i;
        if (list.getNumSelectedRows() < 2)
        {
            if (row >= 0) list.selectRow (row, true); else { list.deselectAllRows(); currentId = {}; }
        }
        list.repaint();
        empty.setVisible (items.isEmpty());
        showCurrent();
    }

    const bool busy = transcriber.isRunning();
    transcribeButton.setButtonText (busy ? T ("Cancelar") : T ("Transcribir…"));
    progress.setVisible (busy);
    progressValue = transcriber.getProgress();
    if (busy) status.setText (transcriber.getStage(), juce::dontSendNotification);
    for (auto* b : { &addButton, &scriptButton, &transcribeButton, &newKind }) b->setEnabled (e != nullptr);
}

void TextPanel::timerCallback()                 { if (isShowing() || transcriber.isRunning()) refresh(); }

Texts::Item TextPanel::current() const
{
    auto e = ctx.edit();
    return e != nullptr && currentId.isNotEmpty() ? Texts::find (*e, currentId) : Texts::Item();
}

void TextPanel::selectItem (const juce::String& id)
{
    for (int i = 0; i < items.size(); ++i) if (items[i].id() == id) list.selectRow (i);
}

void TextPanel::showCurrent()
{
    const juce::ScopedValueSetter<bool> s (showing, true);
    const auto i = current();
    auto e = ctx.edit();
    const bool on = e != nullptr && i.isValid();

    if (! text.hasKeyboardFocus (true)) text.setText (on ? i.text() : juce::String(), juce::dontSendNotification);
    from.setText (on ? SessionTc::format (*e, i.start()) : juce::String(), juce::dontSendNotification);
    to.setText (on ? SessionTc::format (*e, i.end()) : juce::String(), juce::dontSendNotification);
    if (on)
    {
        const auto k = Texts::kinds (*e);
        for (int n = 0; n < k.size(); ++n) if (k[n].id == i.kind()) kindBox.setSelectedItemIndex (n, juce::dontSendNotification);
    }
    for (juce::Component* c : { (juce::Component*) &text, (juce::Component*) &from, (juce::Component*) &to, (juce::Component*) &kindBox, (juce::Component*) &splitButton, (juce::Component*) &joinButton, (juce::Component*) &removeButton })
        c->setEnabled (on);
}

void TextPanel::edit (const juce::String& step, std::function<void (te::Edit&, Texts::Item)> f)
{
    auto e = ctx.edit();
    const auto i = current();
    if (e == nullptr || ! i.isValid()) return;
    e->getUndoManager().beginNewTransaction (step);
    f (*e, i);
    refresh();
}

void TextPanel::commitText()
{
    const auto now = text.getText().trim();
    if (const auto i = current(); i.isValid() && now.isNotEmpty() && now != i.text())
        edit (T ("Cambiar texto"), [now] (te::Edit& e, Texts::Item x) { Texts::setText (e, x, now); });
}

void TextPanel::commitTimes()
{
    auto e = ctx.edit();
    const auto i = current();
    if (showing || e == nullptr || ! i.isValid()) return;
    if (from.getText() == SessionTc::format (*e, i.start()) && to.getText() == SessionTc::format (*e, i.end())) return;

    juce::String error;
    const auto a = SessionTc::parse (*e, from.getText(), error), b = SessionTc::parse (*e, to.getText(), error);
    const bool moved = from.getText() != SessionTc::format (*e, i.start()) && to.getText() == SessionTc::format (*e, i.end());

    if (! a || ! b || (! moved && *b <= *a))
        status.setText (error.isNotEmpty() ? error : T ("La salida tiene que ir después de la entrada."), juce::dontSendNotification);
    else    // al cambiar solo la entrada, se mueve entero
        edit (T ("Mover texto"), [a, b, moved] (te::Edit& ed, Texts::Item x) { Texts::setRange (ed, x, *a, moved ? x.length() : *b - *a); });

    showCurrent();
}

void TextPanel::selectedRowsChanged (int row)
{
    commitText();
    currentId = juce::isPositiveAndBelow (row, items.size()) ? items[row].id() : juce::String();
    text.setText ({}, juce::dontSendNotification);
    showCurrent();
    if (const auto i = current(); i.isValid())
    {
        const juce::ScopedValueSetter<bool> s (showing, true);
        text.setText (i.text(), juce::dontSendNotification);
        if (onSelect) onSelect (currentId);
    }
}

void TextPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (auto e = ctx.edit(); e != nullptr && juce::isPositiveAndBelow (row, items.size()))
        e->getTransport().setPosition (te::TimePosition::fromSeconds (items[row].start()));
}

void TextPanel::deleteKeyPressed (int)
{
    auto e = ctx.edit();
    const auto rows = list.getSelectedRows();
    if (e == nullptr || rows.isEmpty()) return;
    e->getUndoManager().beginNewTransaction (T ("Quitar textos"));
    const auto all = items;
    for (int n = 0; n < rows.size(); ++n) if (juce::isPositiveAndBelow (rows[n], all.size())) Texts::remove (*e, all[rows[n]]);
    list.deselectAllRows();
    refresh();
}

void TextPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, items.size()) || ! items[row].isValid()) return;
    const auto& i = items.getReference (row);
    const auto k = Texts::kindOf (*e, i.kind());

    g.fillAll (selected ? txui::accent.withAlpha (0.3f) : row % 2 != 0 ? juce::Colours::white.withAlpha (0.025f) : juce::Colours::transparentBlack);
    g.setColour (k.colour);
    g.fillRect (0, 2, 5, h - 4);
    auto r = juce::Rectangle<int> (12, 0, w - 16, h);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::plain));
    g.setColour (txui::dim);
    g.drawText (SessionTc::format (*e, i.start()), r.removeFromLeft (92), juce::Justification::centredLeft, false);
    g.drawText (juce::String (i.length(), 1).replaceCharacter ('.', ',') + " s", r.removeFromLeft (52), juce::Justification::centredLeft, false);
    g.setFont (juce::FontOptions (12.5f));
    g.setColour (k.colour);
    g.drawText (k.name, r.removeFromLeft (90), juce::Justification::centredLeft, true);
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (i.text().replaceCharacter ('\n', ' '), r, juce::Justification::centredLeft, true);
}

//==============================================================================
void TextPanel::rebuildKinds()
{
    chips.clear();
    const juce::ScopedValueSetter<bool> s (showing, true);
    kindBox.clear (juce::dontSendNotification);
    if (auto e = ctx.edit())
    {
        int n = 0;
        for (auto& k : Texts::kinds (*e))
        {
            addAndMakeVisible (chips.add (new KindChip (*this, k)));
            kindBox.addItem (k.name, ++n);
        }
    }
    resized();
}

void TextPanel::kindMenu (const Texts::Kind& k, juce::Component& on)
{
    auto safe = juce::Component::SafePointer<TextPanel> (this);
    juce::PopupMenu m;
    m.addSectionHeader (k.name);
    m.addItem (T ("Nombre y color…"), [safe, k] { if (safe != nullptr) safe->askKind (k, false); });
    m.addItem (T ("Quitar este tipo"), chips.size() > 1, false, [safe, k]
    {
        if (safe == nullptr || safe->ctx.edit() == nullptr) return;
        safe->ctx.edit()->getUndoManager().beginNewTransaction (T ("Quitar tipo de texto"));
        Texts::removeKind (*safe->ctx.edit(), k.id);
        safe->refresh();
    });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&on));
}

void TextPanel::askKind (const Texts::Kind& k, bool isNew)
{
    struct Picker : public juce::Component
    {
        Picker (juce::Colour c) : now (c) { setSize (330, 62); HelpCatalog::tag (*this, "text.kinds"); }
        static juce::Colour colour (int i)
        {
            static const juce::uint32 all[] { 0xffffc94d, 0xffff9f43, 0xffff6b5e, 0xffff7fb5, 0xffc792ff, 0xff8f9bff, 0xff5ec8ff, 0xff3cd6c4, 0xff5fd38a, 0xffa8dc5a, 0xffffffff, 0xffb8c0cc, 0xffd9a679, 0xffffe99a, 0xff9be8ff, 0xffffb3a7 };
            return juce::Colour (all[i]);
        }
        juce::Rectangle<float> cell (int i) const { return juce::Rectangle<float> ((float) (i % 8) * 41.0f, (float) (i / 8) * 31.0f, 38.0f, 28.0f); }
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < 16; ++i)
            {
                g.setColour (colour (i));
                g.fillRoundedRectangle (cell (i).reduced (3.0f), 4.0f);
                if (colour (i) == now) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (cell (i).reduced (0.8f), 5.0f, 1.8f); }
            }
        }
        void mouseDown (const juce::MouseEvent& m) override { for (int i = 0; i < 16; ++i) if (cell (i).contains (m.position)) { now = colour (i); repaint(); } }
        juce::Colour now;
    };

    auto picker = std::make_shared<Picker> (k.colour);
    auto* w = new juce::AlertWindow (isNew ? T ("Tipo de texto nuevo") : T ("Tipo de texto"), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", k.name, "Nombre");
    w->addCustomComponent (picker.get());
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TextPanel> (this), w, k, isNew, picker, e = ctx.edit()] (int r)
    {
        if (r != 1 || safe == nullptr || e == nullptr || safe->ctx.edit() != e) return;
        const auto name = w->getTextEditorContents ("name");
        e->getUndoManager().beginNewTransaction (T ("Tipo de texto"));
        if (isNew) Texts::addKind (*e, name, picker->now);
        else       Texts::setKind (*e, { k.id, name, picker->now });
        safe->refresh();
    }), true);
}

//==============================================================================
void TextPanel::openScript()
{
    if (ctx.edit() != nullptr) openBox (ctx, new ScriptBox (ctx, *this), "Guion", true);
}

juce::Result TextPanel::loadScript (const juce::File& f)
{
    auto e = ctx.edit();
    if (e == nullptr) return juce::Result::fail (T ("Abre antes una sesión."));
    juce::StringArray lines;
    const auto r = ScriptText::read (f, lines);
    if (r.wasOk()) Texts::setScript (*e, lines);
    refresh();
    return r;
}

int TextPanel::placeScript (te::Edit& e, const juce::StringArray& lines, const juce::String& kind, double at)
{
    const auto all = ScriptText::spoken (lines);
    if (all.empty()) return 0;
    e.getUndoManager().beginNewTransaction (T ("Colocar el guion"));

    for (size_t i = 0; i < all.size(); ++i)
    {
        juce::String error;
        if (all[i].timecode.isNotEmpty())
            if (const auto t = SessionTc::parse (e, all[i].timecode, error)) at = *t;

        double length = Texts::readingTime (all[i].text);
        if (i + 1 < all.size() && all[i + 1].timecode.isNotEmpty())         // que no pise a la que tiene su sitio
            if (const auto t = SessionTc::parse (e, all[i + 1].timecode, error); t && *t > at) length = juce::jmin (length, *t - at);

        Texts::add (e, at, length, all[i].text, kind);
        at += length;
    }

    Texts::showTrack (e, true);
    return (int) all.size();
}

void TextPanel::askTranscribe()
{
    if (ctx.edit() == nullptr) return;

    if (! Transcriber::Tools::find (ctx.studio.getEngine()).isValid())
    {
        auto* w = new juce::AlertWindow (T ("Falta la transcripción"), T ("Es un complemento aparte, porque ocupa mucho. Instala «Transcripción para TxSound Studio» una vez y vuelve a pulsar: después funciona siempre sin internet."), juce::MessageBoxIconType::InfoIcon);
        w->addButton (T ("Entendido"), 0, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Está en otra carpeta…"), 1);
        w->setLookAndFeel (&ctx.lnf);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TextPanel> (this)] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            safe->chooser = std::make_shared<juce::FileChooser> (T ("Carpeta de la transcripción"));
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe] (const juce::FileChooser& f)
            {
                if (safe == nullptr || f.getResult() == juce::File()) return;
                safe->props.setValue ("txTranscriptionFolder", f.getResult().getFullPathName());
                if (Transcriber::Tools::find (safe->ctx.studio.getEngine()).isValid()) safe->askTranscribe();
                else safe->status.setText (T ("En esa carpeta no está la transcripción."), juce::dontSendNotification);
            });
        }), true);
        return;
    }

    openBox (ctx, new TranscribeBox (ctx, *this), T ("Transcribir"), false);
}

void TextPanel::transcribe (const juce::Array<Transcriber::Source>& sources, const juce::String& language, bool useScript, bool replace)
{
    auto e = ctx.edit();
    if (e == nullptr) return;
    withScript = useScript;
    replacing = replace;

    if (auto r = transcriber.start (*e, Transcriber::Tools::find (ctx.studio.getEngine()), sources, language); r.failed())
        status.setText (r.getErrorMessage(), juce::dontSendNotification);
    else
        target = e;
    refresh();
}

void TextPanel::finished (juce::Result r, std::vector<Transcriber::Done> all)
{
    auto e = ctx.edit();
    const bool same = e != nullptr && std::exchange (target, nullptr) == e;

    if (r.failed() || ! same)
        status.setText (same ? r.getErrorMessage() : T ("Transcripción cancelada."), juce::dontSendNotification);
    else
    {
        e->getUndoManager().beginNewTransaction (T ("Transcribir"));
        const int n = Transcriber::place (*e, all, withScript ? Texts::script (*e) : juce::StringArray(), replacing);
        if (n > 0) Texts::showTrack (*e, true);
        status.setText (n == 0 ? T ("No se ha oído ninguna voz.") : juce::String (n) + (n == 1 ? T (" frase colocada. Se deshace de una vez.") : T (" frases colocadas. Se deshacen de una vez.")), juce::dontSendNotification);
    }

    refresh();

    // Cancelar no es un fallo. Con respuesta: sin ella, JUCE se queda esperando aqui dentro a que se cierre el aviso
    if (r.failed() && same && ! transcriber.wasCancelled())
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon, T ("Transcribir"), r.getErrorMessage()), [] (int) {});
}
} // namespace txs
