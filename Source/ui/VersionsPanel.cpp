#include "VersionsPanel.h"
#include "UiScale.h"
#include "Notice.h"
#include "ScriptPlanPanel.h"
#include "engine/Versions.h"

namespace txs
{
static juce::String mountTitle()    { return T ("Montar las demás versiones"); }

MountPanel::MountPanel (AppContext& c) : ctx (c), session (c.studio.getSessionFile())
{
    status.setColour (juce::Label::textColourId, txui::text);
    status.setText (T ("Escuchando los cierres para saber de qué versión es cada uno…"), juce::dontSendNotification);
    cancel.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
    listener.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> done)
    {
        stopTimer();
        if (listener.wasCancelled() || ctx.edit() == nullptr || ctx.studio.getSessionFile() != session) return;
        PieceCopy::Heard heard;
        if (const auto plan = ScriptPlanUi::stored (*ctx.edit())) heard.phrases = plan->phrases();
        if (r.wasOk())
            for (auto& d : done)
            {
                auto& text = heard.said[d.source.clip.getRawID()];
                for (auto& w : d.words) text << (text.isEmpty() ? "" : " ") << w.text;
            }
        finish (heard);
    };
    addAndMakeVisible (status);
    addAndMakeVisible (bar);
    addAndMakeVisible (cancel);
    HelpCatalog::tag (*this, "pieces.mount");
    setSize (460, 118);
}

MountPanel::~MountPanel()       { listener.onFinish = nullptr; }

bool MountPanel::start()
{
    auto* e = ctx.edit();
    if (e == nullptr) return false;
    const auto tools = Transcriber::Tools::find (ctx.studio.getEngine());
    const auto clips = PieceCopy::toHear (*e);
    const auto plan = ScriptPlanUi::stored (*e);
    if (! tools.isValid() || clips.empty() || ! plan) return false;

    juce::Array<Transcriber::Source> sources;
    for (auto id : clips) sources.add ({ {}, T ("los cierres"), {}, id });
    const auto lines = plan->textOf (ScriptPlan::Use::narration);
    if (listener.start (*e, tools, sources, ScriptPlan::languageOf (lines.joinIntoString (" ")), lines.joinIntoString (" ").substring (0, 400)).failed()) return false;
    startTimerHz (5);
    return true;
}

void MountPanel::timerCallback()        { progress = listener.getProgress(); }

void MountPanel::finish (const PieceCopy::Heard& heard)
{
    const auto text = PieceCopy::mountWithReport (*ctx.edit(), heard);
    if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (1);
    txs::notice (juce::MessageBoxIconType::InfoIcon, mountTitle(), text);
}

void MountPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    status.setBounds (r.removeFromTop (26));
    r.removeFromTop (4);
    bar.setBounds (r.removeFromTop (20));
    cancel.setBounds (r.removeFromBottom (28).removeFromRight (100));
}

void VersionsUi::mount (AppContext& ctx)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    auto panel = std::make_unique<MountPanel> (ctx);
    if (! panel->start()) return txs::notice (juce::MessageBoxIconType::InfoIcon, mountTitle(), PieceCopy::mountWithReport (*e, {}));

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel.release()), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = mountTitle();
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) w->setLookAndFeel (&ctx.lnf);
}
} // namespace txs
