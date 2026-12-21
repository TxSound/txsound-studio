#pragma once

#include "AppContext.h"
#include "engine/Monitor.h"

namespace txs
{

/** Atenuar, Mono y Mute de la escucha: los mismos botones en el transporte y en el mezclador. */
class MonitorButtons : public juce::Component,
                       private juce::Timer
{
public:
    explicit MonitorButtons (AppContext& c) : ctx (c)
    {
        int i = 0;

        for (auto* b : { &dim, &mono, &mute })
        {
            addAndMakeVisible (b);
            b->setWantsKeyboardFocus (false);
            b->onClick = [this, cmd = (juce::CommandID) (Cmd::monitorDim + i)] { ctx.commands.invokeDirectly (cmd, false); refresh(); };
            HelpCatalog::tag (*b, i == 0 ? "monitor.dim" : i == 1 ? "monitor.mono" : "monitor.mute");
            ++i;
        }

        dim.setColour (juce::TextButton::buttonOnColourId, txui::warm);
        mono.setColour (juce::TextButton::buttonOnColourId, txui::warm);
        mute.setColour (juce::TextButton::buttonOnColourId, txui::hot);
        startTimerHz (8);
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int w = r.getWidth() / 3;
        dim.setBounds (r.removeFromLeft (w).withTrimmedRight (2));
        mono.setBounds (r.removeFromLeft (w).withTrimmedRight (2));
        mute.setBounds (r);
    }

private:
    void timerCallback() override   { refresh(); }

    void refresh()
    {
        const auto s = Monitor::get();
        dim.setToggleState (s.dim, juce::dontSendNotification);
        mono.setToggleState (s.mono, juce::dontSendNotification);
        mute.setToggleState (s.mute, juce::dontSendNotification);
    }

    AppContext& ctx;
    juce::TextButton dim { "Dim" }, mono { "Mono" }, mute { "Mute" };
};

} // namespace txs
