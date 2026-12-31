#include "ScriptPlanPanel.h"
#include "WindowPlace.h"
#include "engine/Texts.h"
#include "engine/WorkProfile.h"

namespace txs
{
using ScriptPlan::Use;

static juce::Colour colourOf (Use u)    { return juce::Colour (u == Use::totales ? 0xffe8a33d : u == Use::narration ? 0xffd9534f : 0xff7c8591); }

ScriptPlanPanel::ScriptPlanPanel (AppContext& c, const juce::String& source, ScriptPlan::Plan p) : ctx (c), now (std::move (p))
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

    title.setText (now.title, false);
    durations.setInputRestrictions (60, "0123456789, ");
    juce::StringArray d;
    for (int x : now.durations) d.add (juce::String (x));
    durations.setText (d.joinIntoString (", "), false);
    for (int i = 1; i <= 12; ++i) versions.addItem (juce::String (i), i);
    versions.setSelectedId (now.versions, juce::dontSendNotification);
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
        m.addItem (T ("De todas"), [this] { setSeconds (0); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (seconds).withDeletionCheck (*this));
    };
    version.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 1; i <= versions.getSelectedId(); ++i) m.addItem (T ("Versión ") + juce::String (i), [this, i] { setVersion (i); });
        m.addItem (T ("De todas"), [this] { setVersion (0); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (version).withDeletionCheck (*this));
    };
    apply.onClick = [this] { close (plan()); };
    skip.onClick = [this] { close ({}); };

    for (auto* b : { &totales, &narration, &silent, &seconds, &version, &apply, &skip })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    for (juce::Component* k : { (juce::Component*) this, (juce::Component*) &title, (juce::Component*) &durations, (juce::Component*) &versions, (juce::Component*) &list, (juce::Component*) &totales, (juce::Component*) &narration,
                                (juce::Component*) &silent, (juce::Component*) &seconds, (juce::Component*) &version, (juce::Component*) &apply, (juce::Component*) &skip })
        HelpCatalog::tag (*k, "script.plan");
    refresh();
    setSize (860, 620);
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
    return p;
}

void ScriptPlanPanel::change (const std::function<void (ScriptPlan::Line&)>& f)
{
    const auto rows = list.getSelectedRows();
    for (int i = 0; i < rows.size(); ++i) if (juce::isPositiveAndBelow (rows[i], getNumRows())) f (now.lines[(size_t) rows[i]]);
    ScriptPlan::check (now);
    refresh();
}

void ScriptPlanPanel::setUse (Use u)            { change ([u] (auto& l) { l.use = u; l.sure = true; }); }
void ScriptPlanPanel::setSeconds (int s)        { change ([s] (auto& l) { l.seconds = s; }); }
void ScriptPlanPanel::setVersion (int v)        { change ([v] (auto& l) { l.version = v; }); }

void ScriptPlanPanel::refresh()
{
    juce::StringArray w (now.warnings);
    if (now.format.isNotEmpty()) w.insert (0, T ("Reconocido como «") + now.format + T ("»: se han aplicado tus correcciones de otras veces."));
    warnings.setText (w.joinIntoString ("\n"), juce::dontSendNotification);
    list.updateContent();
    list.repaint();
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
    const auto& l = now.lines[(size_t) row];
    if (selected) g.fillAll (txui::accent.withAlpha (0.25f));
    auto r = juce::Rectangle<int> (6, 0, w - 12, h);
    g.setFont (juce::FontOptions (13.0f));
    auto tag = r.removeFromLeft (92).reduced (0, 4);
    g.setColour (colourOf (l.use).withAlpha (l.sure ? 0.9f : 0.45f));
    g.fillRoundedRectangle (tag.toFloat(), 3.0f);
    g.setColour (juce::Colours::black);
    g.drawText (ScriptPlan::nameOf (l.use) + (l.sure ? "" : " ?"), tag, juce::Justification::centred);
    g.setColour (txui::dim);
    g.drawText (l.seconds > 0 ? juce::String (l.seconds) + "\"" : juce::String ("-"), r.removeFromLeft (46), juce::Justification::centred);
    g.drawText (l.version > 0 ? "V" + juce::String (l.version) : juce::String ("-"), r.removeFromLeft (40), juce::Justification::centred);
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
    auto b = r.removeFromBottom (32);
    apply.setBounds (b.removeFromRight (160));
    b.removeFromRight (8);
    skip.setBounds (b.removeFromRight (150));
    r.removeFromBottom (6);
    warnings.setBounds (r.removeFromBottom (juce::jlimit (20, 80, 20 * juce::jmax (1, juce::StringArray::fromLines (warnings.getText()).size()))));
    r.removeFromBottom (4);
    b = r.removeFromBottom (30);
    for (auto* x : { &totales, &narration, &silent, &seconds, &version }) { x->setBounds (b.removeFromLeft (128)); b.removeFromLeft (6); }
    r.removeFromBottom (6);
    list.setBounds (r);
}

//==============================================================================
juce::Result ScriptPlanUi::read (const juce::File& f, const juce::String& profile, ScriptPlan::Plan& p)
{
    std::vector<ScriptText::Cell> cells;
    if (const auto r = ScriptText::readCells (f, cells); r.failed()) return r;
    p = ScriptPlan::read (cells, ScriptPlan::loadFormats (WorkProfile::load (profile).folder));
    return p.isEmpty() ? juce::Result::fail (T ("No se ha encontrado ninguna línea de guion.")) : juce::Result::ok();
}

bool ScriptPlanUi::learn (const juce::String& profile, const ScriptPlan::Plan& before, const ScriptPlan::Plan& after)
{
    const auto folder = WorkProfile::load (profile).folder;
    auto formats = ScriptPlan::loadFormats (folder);
    return ScriptPlan::learn (formats, before, after) && ScriptPlan::saveFormats (folder, formats).wasOk();
}

void ScriptPlanUi::show (AppContext& ctx, const juce::String& source, const juce::String& profile, ScriptPlan::Plan p, std::function<void (std::optional<ScriptPlan::Plan>)> then)
{
    auto* panel = new ScriptPlanPanel (ctx, source, p);
    panel->onClose = [p, profile, then] (std::optional<ScriptPlan::Plan> r)
    {
        if (r) learn (profile, p, *r);
        then (std::move (r));
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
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
    for (auto k : v) p.lines.push_back ({ k["text"], (Use) juce::jlimit (0, 2, (int) k["use"]), k["seconds"], k["version"], k["tc"], k["key"], true });
    return p;
}

} // namespace txs
