#include "FetchPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "ScriptPlanPanel.h"
#include "engine/Identify.h"

namespace txs
{
FetchPanel::FetchPanel (AppContext& c, const juce::File& from, const juce::Array<juce::File>& f, const juce::StringArray& l)
    : ctx (c), session (c.studio.getSessionFile()), folder (from), files (f), lines (l), search (c.studio.getEngine())
{
    list.setModel (this);
    list.setRowHeight (26);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setJustificationType (juce::Justification::topLeft);
    status.setText (T ("El guion pide ") + juce::String (lines.size()) + T (lines.size() == 1 ? " Total. " : " Totales. ")
                     + T ("Marca los stems donde pueden estar: mejor el de Totales o voces solas que la mezcla. Studio los escucha y trae cada frase a su sitio."), juce::dontSendNotification);

    // De entrada, los que por su nombre son de Totales
    const auto profile = WorkProfile::load ("General");
    for (int i = 0; i < files.size(); ++i) if (Identify::roleInName (files[i].getFileName(), profile) == Identify::Role::totales) chosen.insert (i);

    MainKey::accept (go);
    go.onClick = [this] { if (search.isRunning()) search.cancel(); else start(); };
    close.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
    search.onFinish = [this] (juce::Result r, std::vector<Fetch::Found> found)
    {
        stopTimer();
        go.setButtonText ("Buscar y traer");
        auto* e = ctx.edit();
        if (e == nullptr || ctx.studio.getSessionFile() != session) return;
        if (r.failed()) return status.setText (r.getErrorMessage(), juce::dontSendNotification);
        if (found.empty()) return status.setText (T ("Ninguna de las frases del guion está en los audios marcados."), juce::dontSendNotification);
        const auto p = Fetch::place (*e, found, lines);
        auto s = juce::String ((int) found.size()) + T (" de ") + juce::String (lines.size()) + T (found.size() == 1 ? " frase encontrada; " : " frases encontradas; ") + juce::String (p.placed) + (p.placed == 1 ? " clip puesto en Totales." : " clips puestos en Totales.");
        if (! p.missing.isEmpty())  s << T (" No aparece: «") << p.missing.joinIntoString (T ("», «")) << T ("».");
        if (! p.problems.isEmpty()) s << " " << p.problems.joinIntoString (". ");
        status.setText (s, juce::dontSendNotification);
    };
    for (juce::Component* k : { (juce::Component*) &list, (juce::Component*) &status, (juce::Component*) &go, (juce::Component*) &close }) addAndMakeVisible (k);
    HelpCatalog::tag (*this, "fetch");
    HelpCatalog::tag (list, "fetch");
    setSize (620, 460);
}

FetchPanel::~FetchPanel()       { search.onFinish = nullptr; }

void FetchPanel::setChosen (int row, bool on)
{
    if (on) chosen.insert (row); else chosen.erase (row);
    list.repaint();
}

void FetchPanel::start()
{
    std::vector<juce::File> some;
    for (int i : chosen) some.push_back (files[i]);
    if (const auto r = search.start (Transcriber::Tools::find (ctx.studio.getEngine()), some, lines); r.failed())
        return status.setText (r.getErrorMessage(), juce::dontSendNotification);
    go.setButtonText ("Cancelar");
    startTimerHz (5);
}

void FetchPanel::timerCallback()
{
    status.setText (search.getStage() + "  " + juce::String (juce::roundToInt (search.getProgress() * 100.0)) + " %", juce::dontSendNotification);
}

void FetchPanel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, files.size()) && ! search.isRunning()) setChosen (row, chosen.count (row) == 0);
}

void FetchPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, files.size())) return;
    const bool on = chosen.count (row) > 0;
    auto box = juce::Rectangle<int> (8, 0, 16, h).withSizeKeepingCentre (14, 14).toFloat();
    g.setColour (on ? txui::accent : txui::dim);
    if (on) g.fillRoundedRectangle (box, 3.0f); else g.drawRoundedRectangle (box, 3.0f, 1.2f);
    g.setColour (on ? txui::text : txui::dim);
    g.setFont (juce::FontOptions (13.5f));
    g.drawText (files[row].getRelativePathFrom (folder), 34, 0, w - 42, h, juce::Justification::centredLeft, true);
}

void FetchPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    status.setBounds (r.removeFromTop (58));
    auto b = r.removeFromBottom (32);
    close.setBounds (b.removeFromRight (100));
    b.removeFromRight (8);
    go.setBounds (b.removeFromRight (150));
    r.removeFromBottom (8);
    list.setBounds (r);
}

void FetchUi::choose (AppContext& ctx)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    const auto title = T ("Traer Totales de otro trabajo");
    const auto plan = ScriptPlanUi::stored (*e);
    const auto lines = plan ? plan->textOf (ScriptPlan::Use::totales) : juce::StringArray();
    if (lines.isEmpty())
        return txs::notice (juce::MessageBoxIconType::InfoIcon, title, plan ? T ("El guion de esta sesión no pide ningún Total.") : T ("Esta sesión no tiene guion. Cárgalo en Ventana > Qué es cada audio > Guion…"));

    auto chooser = std::make_shared<juce::FileChooser> (T ("La carpeta de la otra sesión, o la de sus stems"), ctx.studio.getSessionFile().getParentDirectory().getParentDirectory());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [&ctx, chooser, lines, title] (const juce::FileChooser& fc)
    {
        const auto folder = fc.getResult();
        if (folder == juce::File() || ctx.edit() == nullptr) return;
        const auto files = Fetch::audiosIn (folder);
        if (files.isEmpty()) return txs::notice (juce::MessageBoxIconType::InfoIcon, title, T ("En esa carpeta no hay audios."));
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (new FetchPanel (ctx, folder, files, lines)), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
        o.dialogTitle = title;
        o.dialogBackgroundColour = juce::Colour (0xff1c2026);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "FetchPanel"); }
    });
}
} // namespace txs
