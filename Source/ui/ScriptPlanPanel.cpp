#include "ScriptPlanPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "engine/Texts.h"
#include "engine/WorkProfile.h"

namespace txs
{
using ScriptPlan::Use;

static juce::Colour colourOf (Use u)    { return juce::Colour (u == Use::totales ? 0xffe8a33d : u == Use::narration ? 0xffd9534f : 0xff7c8591); }

ScriptPlanPanel::ScriptPlanPanel (AppContext& c, const juce::String& source, ScriptPlan::Plan p, VersionName::Rules k) : ctx (c), now (std::move (p)), rules (std::move (k))
{
    auto label = [this] (juce::Label& l, const juce::String& text, juce::Colour colour)
    {
        l.setText (text, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, colour);
        l.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (l);
    };
    label (info, source + T (": esto es lo que he entendido. Elige las líneas que estén mal (Mayús o Ctrl, varias) y pulsa su tipo. La próxima vez, un guion igual saldrá bien solo."), txui::dim);
    info.setJustificationType (juce::Justification::topLeft);
    label (titleLabel, T ("Título"), txui::text);
    label (durationsLabel, T ("Duraciones (s)"), txui::text);
    label (versionsLabel, T ("Versiones de cada una"), txui::text);
    label (warnings, {}, juce::Colour (0xffe0a040));
    warnings.setJustificationType (juce::Justification::topLeft);

    label (namesLabel, T ("Nombre de cada versión: es el que llevan los marcadores y los archivos. Corrige el que esté mal y la próxima vez saldrá bien."), txui::dim);
    label (clear, T ("Todas las líneas están claras. Para repasarlas: «Ver todas las líneas»."), txui::dim);
    clear.setJustificationType (juce::Justification::centred);
    namesView.setViewedComponent (&namesHolder, false);
    namesView.setScrollBarsShown (true, false);
    addAndMakeVisible (namesView);
    every.setClickingTogglesState (true);
    every.onClick = [this] { showAll (every.getToggleState()); };

    title.setText (now.title, false);
    durations.setInputRestrictions (60, "0123456789, ");
    juce::StringArray d;
    for (int x : now.durations) d.add (juce::String (x));
    durations.setText (d.joinIntoString (", "), false);
    for (int i = 1; i <= 12; ++i) versions.addItem (juce::String (i), i);
    versions.setSelectedId (now.versions, juce::dontSendNotification);
    versions.onChange = [this] { now.versions = versions.getSelectedId(); rebuildNames(); };
    addAndMakeVisible (title);
    addAndMakeVisible (durations);
    addAndMakeVisible (versions);

    list.setModel (this);
    list.setRowHeight (26);
    list.setMultipleSelectionEnabled (true);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    addAndMakeVisible (list);

    totales.onClick = [this] { setUse (Use::totales); };
    narration.onClick = [this] { setUse (Use::narration); };
    silent.onClick = [this] { setUse (Use::silent); };
    seconds.onClick = [this]
    {
        juce::PopupMenu m;
        for (int x : plan().durations) m.addItem (juce::String (x) + "\"", [this, x] { setSeconds (x); });
        m.addItem (T ("Común a todas las duraciones"), [this] { setSeconds (0); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (seconds).withDeletionCheck (*this));
    };
    version.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 1; i <= versions.getSelectedId(); ++i) m.addItem (T ("Versión ") + juce::String (i), [this, i] { setVersion (i); });
        m.addItem (T ("Común a todas las versiones"), [this] { setVersion (0); });
        if (const int n = versions.getSelectedId() + 1; n <= 12) { m.addSeparator(); m.addItem (T ("Añadir la versión ") + juce::String (n), [this, n] { setVersion (n); }); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (version).withDeletionCheck (*this));
    };
    MainKey::accept (apply);
    apply.onClick = [this] { close (plan()); };
    skip.onClick = [this] { close ({}); };

    for (auto* b : { &totales, &narration, &silent, &seconds, &version, &every, &apply, &skip })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    for (juce::Component* k : { (juce::Component*) this, (juce::Component*) &title, (juce::Component*) &durations, (juce::Component*) &versions, (juce::Component*) &list, (juce::Component*) &totales, (juce::Component*) &narration,
                                (juce::Component*) &silent, (juce::Component*) &seconds, (juce::Component*) &version, (juce::Component*) &apply, (juce::Component*) &skip, (juce::Component*) &every })
        HelpCatalog::tag (*k, "script.plan");
    showAll (false);
    rebuildNames();
    setSize (900, 680);
}

ScriptPlanPanel::~ScriptPlanPanel()     { if (auto f = std::exchange (onClose, nullptr)) f ({}); }

void ScriptPlanPanel::close (std::optional<ScriptPlan::Plan> p)
{
    const auto f = std::exchange (onClose, nullptr);
    if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (p ? 1 : 0);
    if (f) f (std::move (p));
}

ScriptPlan::Plan ScriptPlanPanel::plan() const
{
    auto p = now;
    p.title = title.getText().trim();
    std::set<int> d;
    for (auto& x : juce::StringArray::fromTokens (durations.getText(), ", ", {})) if (const int n = x.getIntValue(); n > 0 && n <= 3600) d.insert (n);
    p.durations.assign (d.rbegin(), d.rend());
    p.versions = versions.getSelectedId();
    p.names.clear();
    for (int i = 0; i < names.size(); ++i) if (const auto n = VersionName::tidy (names[i]->name.getText()); n.isNotEmpty()) p.names[i + 1] = n;
    return p;
}

void ScriptPlanPanel::change (const std::function<void (ScriptPlan::Line&)>& f)
{
    const auto rows = list.getSelectedRows();
    for (int i = 0; i < rows.size(); ++i) if (juce::isPositiveAndBelow (rows[i], getNumRows())) f (now.lines[(size_t) shown[(size_t) rows[i]]]);
    ScriptPlan::check (now);
    refresh();
    rebuildNames();
}

void ScriptPlanPanel::showAll (bool b)
{
    all = b;
    every.setToggleState (b, juce::dontSendNotification);
    list.deselectAllRows();
    shown.clear();
    for (int i = 0; i < (int) now.lines.size(); ++i) if (all || ! now.lines[(size_t) i].sure) shown.push_back (i);
    every.setButtonText (all ? T ("Solo las dudosas") : T ("Ver todas las líneas (") + juce::String ((int) now.lines.size()) + ")");
    refresh();
}

void ScriptPlanPanel::rebuildNames()
{
    // Lo escrito a mano se queda; lo demas sale de su frase
    const int n = juce::jmax (1, now.versions);
    while (names.size() > n) names.removeLast();
    while (names.size() < n)
    {
        auto* r = names.add (new NameRow());
        const int v = names.size();
        r->number.setText ("V" + juce::String (v), juce::dontSendNotification);
        r->number.setColour (juce::Label::textColourId, txui::text);
        r->phrase.setColour (juce::Label::textColourId, txui::dim);
        r->phrase.setMinimumHorizontalScale (0.85f);
        r->name.setInputRestrictions (60);
        if (const auto i = now.names.find (v); i != now.names.end()) r->name.setText (i->second, false);
        r->name.onTextChange = [r] { r->typed = true; };
        for (juce::Component* c : { (juce::Component*) &r->phrase, (juce::Component*) &r->name }) HelpCatalog::tag (*c, "script.names");
        namesHolder.addAndMakeVisible (r);
    }
    for (int i = 0; i < n; ++i)
    {
        const auto phrase = now.phraseOf (i + 1);
        auto& r = *names[i];
        const bool changed = r.phrase.getText() != (phrase.isEmpty() ? T ("(sin frase propia en el guion)") : phrase);
        const bool first = r.phrase.getText().isEmpty();
        r.phrase.setText (phrase.isEmpty() ? T ("(sin frase propia en el guion)") : phrase, juce::dontSendNotification);
        r.phrase.setTooltip (phrase);
        if (! r.typed && (r.name.isEmpty() || (changed && ! first))) r.name.setText (VersionName::of (phrase, rules), false);
    }
    resized();
}

void ScriptPlanPanel::setName (int v, const juce::String& s)
{
    if (juce::isPositiveAndBelow (v - 1, names.size())) { names[v - 1]->name.setText (s, false); names[v - 1]->typed = true; }
}

void ScriptPlanPanel::setUse (Use u)            { change ([u] (auto& l) { l.use = u; l.sure = true; }); }
void ScriptPlanPanel::setSeconds (int s)        { change ([s] (auto& l) { l.seconds = s; }); }
void ScriptPlanPanel::setVersion (int v)        { if (v > versions.getSelectedId() && v <= 12) { versions.setSelectedId (v, juce::dontSendNotification); now.versions = v; } change ([v] (auto& l) { l.version = v; }); }

void ScriptPlanPanel::refresh()
{
    juce::StringArray w (now.warnings);
    if (now.format.isNotEmpty()) w.insert (0, T ("Reconocido como «") + now.format + T ("»: se han aplicado tus correcciones de otras veces."));
    warnings.setText (w.joinIntoString ("\n"), juce::dontSendNotification);
    list.updateContent();
    list.repaint();
    clear.setVisible (shown.empty());
    selectedRowsChanged (0);
}

void ScriptPlanPanel::selectedRowsChanged (int)
{
    const bool any = list.getNumSelectedRows() > 0;
    for (auto* b : { &totales, &narration, &silent, &seconds, &version }) b->setEnabled (any);
}

bool ScriptPlanPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isAnyModifierKeyDown() || list.getNumSelectedRows() == 0) return false;
    const auto c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode());
    if (c == 'T') { setUse (Use::totales); return true; }
    if (c == 'L') { setUse (Use::narration); return true; }
    if (c == 'N') { setUse (Use::silent); return true; }
    return false;
}

void ScriptPlanPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return;
    const auto& l = now.lines[(size_t) shown[(size_t) row]];
    if (selected) g.fillAll (txui::accent.withAlpha (0.25f));
    auto r = juce::Rectangle<int> (6, 0, w - 12, h);
    g.setFont (juce::FontOptions (13.0f));
    auto tag = r.removeFromLeft (92).reduced (0, 4);
    g.setColour (colourOf (l.use).withAlpha (l.sure ? 0.9f : 0.45f));
    g.fillRoundedRectangle (tag.toFloat(), 3.0f);
    g.setColour (juce::Colours::black);
    g.drawText (ScriptPlan::nameOf (l.use) + (l.sure ? "" : " ?"), tag, juce::Justification::centred);
    g.setColour (txui::dim);
    g.drawText (l.seconds > 0 ? juce::String (l.seconds) + "\"" : juce::String ("Todas"), r.removeFromLeft (50), juce::Justification::centred);
    g.drawText (l.version > 0 ? "V" + juce::String (l.version) : juce::String ("Todas"), r.removeFromLeft (50), juce::Justification::centred);
    g.setColour (l.use == Use::silent ? txui::dim : txui::text);
    g.drawText (l.text, r, juce::Justification::centredLeft, true);
}

void ScriptPlanPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    info.setBounds (r.removeFromTop (40));
    auto row = r.removeFromTop (28);
    titleLabel.setBounds (row.removeFromLeft (52));
    versions.setBounds (row.removeFromRight (64));
    versionsLabel.setBounds (row.removeFromRight (160).withTrimmedLeft (10));
    durations.setBounds (row.removeFromRight (110));
    durationsLabel.setBounds (row.removeFromRight (124).withTrimmedLeft (10));
    title.setBounds (row);
    r.removeFromTop (6);
    namesLabel.setBounds (r.removeFromTop (20));
    namesView.setBounds (r.removeFromTop (juce::jlimit (1, 6, names.size()) * 28));
    namesHolder.setSize (namesView.getMaximumVisibleWidth(), names.size() * 28);
    for (int i = 0; i < names.size(); ++i) names[i]->setBounds (0, i * 28, namesHolder.getWidth(), 28);
    r.removeFromTop (6);
    auto b = r.removeFromBottom (32);
    apply.setBounds (b.removeFromRight (160));
    b.removeFromRight (8);
    skip.setBounds (b.removeFromRight (150));
    r.removeFromBottom (6);
    warnings.setBounds (r.removeFromBottom (juce::jlimit (20, 80, 20 * juce::jmax (1, juce::StringArray::fromLines (warnings.getText()).size()))));
    r.removeFromBottom (4);
    b = r.removeFromBottom (30);
    every.setBounds (b.removeFromRight (180));
    for (auto* x : { &totales, &narration, &silent, &seconds, &version }) { x->setBounds (b.removeFromLeft (122)); b.removeFromLeft (6); }
    r.removeFromBottom (6);
    list.setBounds (r);
    clear.setBounds (r);
}

//==============================================================================
juce::Result ScriptPlanUi::read (const juce::File& f, const juce::String& profile, ScriptPlan::Plan& p)
{
    std::vector<ScriptText::Cell> cells;
    if (const auto r = ScriptText::readCells (f, cells); r.failed()) return r;
    p = ScriptPlan::read (cells, ScriptPlan::loadFormats (WorkProfile::load (profile).folder));
    nameVersions (p, profile);
    return p.isEmpty() ? juce::Result::fail (T ("No se ha encontrado ninguna línea de guion.")) : juce::Result::ok();
}

void ScriptPlanUi::nameVersions (ScriptPlan::Plan& p, const juce::String& profile)
{
    const auto rules = VersionName::load (WorkProfile::load (profile).folder);
    for (int v = 1; v <= p.versions; ++v)
        if (const auto i = p.names.find (v); i == p.names.end())
            if (const auto n = VersionName::of (p.phraseOf (v), rules); n.isNotEmpty()) p.names[v] = n;
}

bool ScriptPlanUi::learn (const juce::String& profile, const ScriptPlan::Plan& before, const ScriptPlan::Plan& after)
{
    const auto folder = WorkProfile::load (profile).folder;
    auto formats = ScriptPlan::loadFormats (folder);

    // Los nombres corregidos
    auto rules = VersionName::load (folder);
    bool named = false;
    for (auto& [v, n] : after.names) named = VersionName::learn (rules, after.phraseOf (v), n) || named;
    if (named) named = VersionName::save (folder, rules).wasOk();
    return ScriptPlan::learn (formats, before, after) && ScriptPlan::saveFormats (folder, formats).wasOk() ? true : named;
}

void ScriptPlanUi::show (AppContext& ctx, const juce::String& source, const juce::String& profile, ScriptPlan::Plan p, std::function<void (std::optional<ScriptPlan::Plan>)> then)
{
    auto* panel = new ScriptPlanPanel (ctx, source, p, VersionName::load (WorkProfile::load (profile).folder));
    panel->onClose = [p, profile, then] (std::optional<ScriptPlan::Plan> r)
    {
        if (r) learn (profile, p, *r);
        then (std::move (r));
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Guion");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "ScriptPlanPanel"); }
}

static const juce::Identifier planId ("TXSCRIPTPLAN"), lineId ("LINE");

void ScriptPlanUi::store (te::Edit& e, const ScriptPlan::Plan& p)
{
    juce::ValueTree v (planId);
    v.setProperty ("title", p.title, nullptr);
    v.setProperty ("versions", p.versions, nullptr);
    juce::StringArray d;
    for (int x : p.durations) d.add (juce::String (x));
    v.setProperty ("durations", d.joinIntoString (","), nullptr);
    for (auto& [n, name] : p.names) v.setProperty ("name" + juce::String (n), name, nullptr);
    for (auto& l : p.lines)
        v.appendChild ({ lineId, { { "text", l.text }, { "use", (int) l.use }, { "seconds", l.seconds }, { "version", l.version }, { "tc", l.timecode }, { "key", l.key } } }, nullptr);
    e.state.removeChild (e.state.getChildWithName (planId), nullptr);
    e.state.appendChild (v, nullptr);
    Texts::setScript (e, p.spokenText());
    e.markAsChanged();
}

std::optional<ScriptPlan::Plan> ScriptPlanUi::stored (const te::Edit& e)
{
    const auto v = e.state.getChildWithName (planId);
    if (! v.isValid()) return {};
    ScriptPlan::Plan p;
    p.title = v["title"];
    p.versions = juce::jlimit (1, 12, (int) v["versions"]);
    for (auto& x : juce::StringArray::fromTokens (v["durations"].toString(), ",", {})) p.durations.push_back (x.getIntValue());
    for (int n = 1; n <= p.versions; ++n) if (const auto s = v["name" + juce::String (n)].toString(); s.isNotEmpty()) p.names[n] = s;
    for (auto k : v) p.lines.push_back ({ k["text"], (Use) juce::jlimit (0, 2, (int) k["use"]), k["seconds"], k["version"], k["tc"], k["key"], true });
    return p;
}

} // namespace txs
