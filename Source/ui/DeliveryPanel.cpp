#include "DeliveryPanel.h"
#include "MainKey.h"
#include "TemplateUi.h"
#include "UiScale.h"
#include "engine/Guide.h"
#include "engine/Identify.h"
#include "engine/Listen.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/SessionName.h"
#include "engine/Versions.h"

namespace txs
{
using Delivery::Kind;
static const char* const templateKey = "txDeliveryTemplate";
static const juce::Identifier folderId ("txDeliveryFolder");

DeliveryPanel::DeliveryPanel (AppContext& c) : ctx (c)
{
    ++open;
    for (auto [l, text] : { std::pair (&templateLabel, "Plantilla"), { &promoLabel, "Nombre de la promo" }, { &folderLabel, "Carpeta" }, { &listLabel, "Lo que va a salir" },
                            { &namesLabel, "Nombre de entrega" }, { &linkLabel, "Enlace" } })
    {
        l->setText (T (text), juce::dontSendNotification);
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }
    auto& e = *ctx.edit();
    destination = juce::File::isAbsolutePath (e.state[folderId].toString()) ? juce::File (e.state[folderId].toString()) : sessionFile().getSiblingFile ("Entregas");

    choice.onChange = [this] { setTemplate (choice.getSelectedId() - 1); };
    save.onClick = [this] { saveTemplate(); };
    change.onClick = [this] { chooseFolder(); };
    go.onClick = [this] { deliver(); };
    reveal.onClick = [this] { (last.zip.existsAsFile() ? last.zip : last.folder).revealToUser(); };
    write.onClick = [this] { mail().launchInDefaultBrowser(); };
    replace.onClick = [this] { refresh(); };
    onlyLongest.onClick = [this] { current.versionsOnlyInLongest = onlyLongest.getToggleState(); refresh(); };
    promo.setText (SessionName::promo (e, sessionFile()), false);
    promo.onTextChange = [this] { if (closed || ctx.edit() == nullptr) return; SessionName::setPromo (*ctx.edit(), promo.getText()); ctx.edit()->markAsChanged(); refresh(); };
    link.setTextToShowWhenEmpty (T ("Pega aquí el enlace cuando lo hayas subido"), txui::dim);
    folder.setMinimumHorizontalScale (0.7f);

    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    report.setMultiLine (true);
    report.setReadOnly (true);
    summary.setJustificationType (juce::Justification::centredLeft);
    namesView.setViewedComponent (&names, false);
    namesView.setScrollBarsShown (true, false);
    reveal.setEnabled (false);
    write.setEnabled (false);

    for (auto* x : std::initializer_list<juce::Component*> { &choice, &save, &promo, &folder, &change, &replace, &onlyLongest, &list, &namesView, &report, &summary, &link, &go, &reveal, &write })
        addAndMakeVisible (x);
    HelpCatalog::tag (*this, "delivery");
    HelpCatalog::tag (namesView, "delivery.names");
    HelpCatalog::tag (promo, "delivery.promo");
    HelpCatalog::tag (onlyLongest, "delivery.versions");
    for (auto* x : std::initializer_list<juce::Component*> { &link, &write }) HelpCatalog::tag (*x, "delivery.mail");

    fillTemplates (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getValue (templateKey));
    setSize (1000, juce::jlimit (500, 700, UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow()).getHeight() - 60));      // en una pantalla baja, la lista mas corta y «Entregar» a la vista
}

DeliveryPanel::~DeliveryPanel()         { --open; list.setModel (nullptr); }

void DeliveryPanel::fillTemplates (const juce::String& label)
{
    all = Delivery::templates();
    choice.clear (juce::dontSendNotification);
    int chosen = 0;
    for (size_t i = 0; i < all.size(); ++i)
    {
        choice.addItem (all[i].label(), (int) i + 1);
        if (all[i].label() == label) chosen = (int) i;
    }
    setTemplate (chosen);
}

void DeliveryPanel::setTemplate (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) all.size())) return;
    current = all[(size_t) i];
    choice.setSelectedId (i + 1, juce::dontSendNotification);
    onlyLongest.setToggleState (current.versionsOnlyInLongest, juce::dontSendNotification);
    fillNames();
    refresh();
}

void DeliveryPanel::fillNames()
{
    names.removeAllChildren();
    names.lines.clear();
    if (closed || ctx.edit() == nullptr) return;
    for (auto* k : te::getAudioTracks (*ctx.edit()))
    {
        const auto out = Routing::currentOutput (*k).type;
        if (Reference::is (*k) || Listen::is (*k) || out == Routing::Output::Type::keyOnly || ! (Routing::isSourceTrack (*k) || Routing::isGroup (*k))) continue;
        if (Routing::isSourceTrack (*k) ? ! current.tracks || k->getClips().isEmpty() : ! current.stems || ! Exporter::stems (*ctx.edit()).contains (k)) continue;
        auto l = std::make_unique<Names::Line>();
        const auto track = k->getName();
        l->track.setText (track, juce::dontSendNotification);
        l->track.setColour (juce::Label::textColourId, txui::text);
        l->name.setText (current.nameOf (track), false);
        l->name.onTextChange = [this, track, ed = &l->name]
        {
            for (auto i = current.names.begin(); i != current.names.end();) i = i->first.equalsIgnoreCase (track) ? current.names.erase (i) : std::next (i);
            if (ed->getText().trim().isNotEmpty()) current.names[track] = ed->getText().trim();
            refresh();
        };
        names.addAndMakeVisible (l->track);
        names.addAndMakeVisible (l->name);
        names.lines.push_back (std::move (l));
    }
    resized();
}

void DeliveryPanel::Names::resized()
{
    auto r = getLocalBounds();
    for (auto& l : lines)
    {
        auto row = r.removeFromTop (rowHeight).reduced (0, 2);
        l->track.setBounds (row.removeFromLeft (row.getWidth() / 2));
        l->name.setBounds (row.withTrimmedRight (4));
    }
}

void DeliveryPanel::refresh()
{
    auto* e = closed ? nullptr : ctx.edit();
    if (e == nullptr) return;
    plan = Delivery::plan (*e, current, destination, replace.getToggleState(), sessionFile());
    folder.setText (plan.folder != juce::File() ? plan.folder.getFullPathName() : destination.getFullPathName(), juce::dontSendNotification);

    // Por carpetas, en el orden en que salen
    shown.clear();
    juce::StringArray folders;
    for (auto& r : plan.rows) folders.addIfNotAlreadyThere (r.file.getParentDirectory().getFullPathName());
    for (auto& f : folders)
    {
        const auto path = juce::File (f) == plan.folder ? plan.folder.getFileName() : juce::File (f).getRelativePathFrom (plan.folder);
        shown.push_back ({ path, -1 });
        for (size_t i = 0; i < plan.rows.size(); ++i) if (plan.rows[i].file.getParentDirectory().getFullPathName() == f) shown.push_back ({ {}, (int) i });
    }
    list.updateContent();
    list.repaint();

    const int n = (int) plan.rows.size(), notes = plan.notes();
    summary.setText (plan.error.isNotEmpty() ? T ("No se puede entregar") : juce::String (n) + T (n == 1 ? " archivo" : " archivos") + (current.zipName.isNotEmpty() ? T (" y un zip") : juce::String())
                        + (notes == 0 ? T (". Todo en orden.") : ". " + juce::String (notes) + T (notes == 1 ? " aviso" : " avisos") + T (", en naranja.")), juce::dontSendNotification);
    summary.setColour (juce::Label::textColourId, plan.error.isNotEmpty() ? txui::hot : notes > 0 ? txui::warm : txui::ok);
    const auto listening = Identify::isPending() ? T ("Studio todavía no ha repartido los audios que está escuchando en «Qué es cada audio». Si no los has revisado tú, cierra esta ventana y espera a que acabe.\n") : juce::String();
    if (! busy) report.setText (plan.error.isNotEmpty() ? plan.error : listening + plan.warnings.joinIntoString ("\n"), false);
    go.setEnabled (plan.error.isEmpty() && n > 0);
    MainKey::accept (go, ! replace.getToggleState());
}

void DeliveryPanel::setFolder (const juce::File& f)
{
    destination = f;
    if (auto* e = closed ? nullptr : ctx.edit()) { e->state.setProperty (folderId, f.getFullPathName(), nullptr); e->markAsChanged(); }
    refresh();
}

void DeliveryPanel::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (T ("Carpeta donde se crea la entrega"), destination);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) setFolder (fc.getResult()); });
}

void DeliveryPanel::saveTemplate()
{
    TemplateUi::askName (ctx, T ("Plantilla de entrega"), T ("Guarda las carpetas, los nombres, los formatos, el nivel y el correo."), current.profile.isEmpty() ? juce::String() : current.name,
                         [] (const juce::String& p, const juce::String& n) { for (auto& t : Delivery::templates()) if (t.profile.equalsIgnoreCase (p) && t.name.equalsIgnoreCase (n)) return true; return false; },
                         [sp = juce::Component::SafePointer<DeliveryPanel> (this)] (const juce::String& p, const juce::String& n) { return sp == nullptr ? juce::Result::fail (T ("La ventana ya no está abierta.")) : Delivery::save (sp->current, p, n); },
                         [sp = juce::Component::SafePointer<DeliveryPanel> (this)] { if (sp != nullptr) sp->fillTemplates (sp->current.label()); });
}

void DeliveryPanel::remember()
{
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (templateKey, current.label());
}

void DeliveryPanel::deliver()
{
    auto* e = closed ? nullptr : ctx.edit();
    if (e == nullptr || busy) return;
    refresh();                          // lo que se ve es lo de ahora
    if (plan.error.isNotEmpty()) return;
    remember();
    e->getTransport().stop (false, false);
    const juce::ScopedValueSetter<bool> working (busy, true);
    juce::Component::SafePointer<DeliveryPanel> self (this);
    const auto chosen = current;
    const auto what = plan;
    const auto result = Delivery::run (*e, chosen, what, sessionFile());
    if (self == nullptr || closed) return;
    last = result;

    juce::String s;
    if (last.cancelled)                 s = T ("Cancelado. Los archivos que ya estaban terminados siguen en su carpeta; no hay zip.\n");
    else if (last.error.isNotEmpty())   s = T ("✘ ") + last.error + "\n";
    else
    {
        s = T ("✔ Entrega terminada: ") + juce::String ((int) last.files.size()) + T (" archivos.") + (last.zip != juce::File() ? T (" El zip se ha comprobado: ") + last.zip.getFileName() + "." : juce::String()) + "\n";
        Guide::exported (*e);
    }
    // Lo que hay que mirar, primero
    for (auto& w : last.stemSums) s << (last.stemsDiffer ? T ("! ") : T ("✔ ")) << w << "\n";
    for (auto& w : last.warnings) s << T ("! ") << w << "\n";
    for (auto& f : last.files)
    {
        s << f.file.getRelativePathFrom (last.folder) << "   " << juce::String (f.seconds, 3).replaceCharacter ('.', ',') << " s";
        if (f.silent) s << T ("   EN SILENCIO");
        else if (f.measured) s << (f.lufs > -70.0f ? "   " + juce::String (f.lufs, 1) + " LUFS" : juce::String()) << "   " << juce::String (f.truePeak, 1) << " dBTP";
        if (f.clipped) s << T ("   PASA DE 0: baja el nivel");
        if (f.limitedByPeak) s << T ("   (no llega a la sonoridad: faltan ") << juce::String (f.missingDb, 1) << " dB)";
        s << "\n";
    }
    report.setText (s, false);
    report.setCaretPosition (0);
    reveal.setEnabled (last.folder.isDirectory());
    write.setEnabled (last.ok);
}

juce::URL DeliveryPanel::mail() const
{
    auto* e = closed ? nullptr : ctx.edit();
    return e == nullptr ? juce::URL() : Delivery::mail (current, *e, sessionFile(), last, link.getText());
}

void DeliveryPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return;
    g.fillAll (juce::Colour (0xff15181c));
    const auto& s = shown[(size_t) row];
    auto r = juce::Rectangle<int> (8, 0, w - 16, h);
    if (s.row < 0)
    {
        g.setColour (txui::accent);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (s.title, r, juce::Justification::centredLeft, true);
        return;
    }
    const auto& x = plan.rows[(size_t) s.row];
    r.removeFromLeft (14);
    g.setFont (juce::FontOptions (12.0f));
    g.setColour (txui::dim);
    g.drawText (juce::String (x.seconds, 2).replaceCharacter ('.', ',') + " s", r.removeFromRight (66), juce::Justification::centredRight);
    if (x.note.isNotEmpty())
    {
        g.setColour (txui::warm);
        g.drawText (x.note, r.removeFromRight (r.getWidth() / 2), juce::Justification::centredRight, true);
    }
    g.setColour (x.note.isNotEmpty() ? txui::warm : txui::text);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (x.file.getFileName(), r, juce::Justification::centredLeft, true);
}

juce::String DeliveryPanel::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, getNumRows()) || shown[(size_t) row].row < 0) return {};
    const auto& x = plan.rows[(size_t) shown[(size_t) row].row];
    return x.file.getFileName() + (x.channel.isNotEmpty() ? T ("\nPista: ") + x.channel : juce::String()) + "\n" + Exporter::describe (x.format) + (x.note.isNotEmpty() ? "\n" + x.note : juce::String());
}

void DeliveryPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    constexpr int labelW = 150;
    auto row = [&r] { auto l = r.removeFromTop (28); r.removeFromTop (6); return l; };
    auto l = row(); templateLabel.setBounds (l.removeFromLeft (labelW)); save.setBounds (l.removeFromRight (140)); l.removeFromRight (6); choice.setBounds (l);
    l = row(); promoLabel.setBounds (l.removeFromLeft (labelW)); promo.setBounds (l);
    l = row(); folderLabel.setBounds (l.removeFromLeft (labelW)); change.setBounds (l.removeFromRight (140)); l.removeFromRight (6); folder.setBounds (l);
    l = row(); l.removeFromLeft (labelW); replace.setBounds (l.removeFromLeft (250)); onlyLongest.setBounds (l);

    auto b = r.removeFromBottom (32);
    go.setBounds (b.removeFromRight (170));
    b.removeFromRight (8);
    reveal.setBounds (b.removeFromRight (170));
    summary.setBounds (b);
    r.removeFromBottom (6);
    b = r.removeFromBottom (28);
    linkLabel.setBounds (b.removeFromLeft (70));
    write.setBounds (b.removeFromRight (170));
    b.removeFromRight (8);
    link.setBounds (b);
    r.removeFromBottom (8);
    report.setBounds (r.removeFromBottom (juce::jmax (80, r.getHeight() * 30 / 100)));
    r.removeFromBottom (8);

    auto right = r.removeFromRight (juce::jmax (240, r.getWidth() * 32 / 100));
    r.removeFromRight (12);
    listLabel.setBounds (r.removeFromTop (22));
    list.setBounds (r);
    namesLabel.setBounds (right.removeFromTop (22));
    namesView.setBounds (right);
    names.setSize (juce::jmax (100, right.getWidth() - 12), Names::rowHeight * (int) names.lines.size());
    names.resized();                    // con las mismas lineas el tamano no cambia, y las nuevas se quedarian sin sitio
}
} // namespace txs
