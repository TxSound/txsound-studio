#pragma once

#include "AppContext.h"

namespace txs
{

/** Cabecera de la pista de marcadores, siempre a la vista encima de las demas: anadir, ir al anterior o al siguiente y la
    lista. Debajo, la de los marcadores de ciclo; y en la fila de la regla, el boton de la lista de pistas. */
class MarkerHeader : public juce::Component
{
public:
    MarkerHeader (AppContext& c, int markerHeight, int cycleHeight) : ctx (c), markerH (markerHeight), cycleH (cycleHeight)
    {
        struct { juce::TextButton* b; juce::CommandID cmd; const char* help; } all[]
        {
            { &add, Cmd::addMarker, "marker.track" }, { &previous, Cmd::prevMarker, "marker.track" }, { &next, Cmd::nextMarker, "marker.track" },
            { &list, Cmd::showMarkers, "marker.track" }, { &addCycle, Cmd::addCycleMarker, "marker.track" }, { &tracks, Cmd::trackList, "track.list" }
        };

        for (auto& i : all)
        {
            i.b->setWantsKeyboardFocus (false);
            i.b->onClick = [this, cmd = i.cmd] { ctx.commands.invokeDirectly (cmd, true); };
            HelpCatalog::tag (*i.b, i.help);
            addAndMakeVisible (i.b);
        }

        add.setTooltip (T ("Nuevo marcador en el cursor"));
        previous.setTooltip (T ("Ir al marcador anterior"));
        next.setTooltip (T ("Ir al marcador siguiente"));
        list.setTooltip (T ("Lista de marcadores"));
        addCycle.setTooltip (T ("Nuevo marcador de ciclo de la selección"));
        HelpCatalog::tag (*this, "marker.track");
    }

    juce::TextButton& tracksButton()                { return tracks; }

    void setHiddenTracks (int n)
    {
        const auto text = n == 0 ? juce::String ("Pistas") : n == 1 ? juce::String ("Pistas (1 oculta)") : "Pistas (" + juce::String (n) + " ocultas)";

        if (tracks.getButtonText() != text)
        {
            tracks.setButtonText (text);
            resized();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const int both = markerH + cycleH;
        g.fillAll (juce::Colour (0xff15181c));
        g.setColour (juce::Colour (0xff20242a));
        g.fillRect (0, 0, getWidth(), both);
        g.setColour (markerColour);
        g.fillRect (0, 0, 8, markerH);
        g.setColour (cycleColour);
        g.fillRect (0, markerH, 8, cycleH);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText ("Marcadores", 14, 0, 80, markerH, juce::Justification::centredLeft);
        g.drawText (T ("De ciclo"), 14, markerH, 80, cycleH, juce::Justification::centredLeft);
        g.setColour (txui::border);
        g.drawHorizontalLine (both, 0.0f, (float) getWidth());
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (markerH).withTrimmedLeft (92).reduced (0, 1);
        add.setBounds (top.removeFromLeft (24).reduced (1, 0));
        previous.setBounds (top.removeFromLeft (22).reduced (1, 0));
        next.setBounds (top.removeFromLeft (22).reduced (1, 0));
        list.setBounds (top.removeFromLeft (44).reduced (1, 0));
        addCycle.setBounds (r.removeFromTop (cycleH).withTrimmedLeft (92).reduced (0, 1).removeFromLeft (24).reduced (1, 0));
        tracks.setBounds (r.reduced (8, 5).removeFromLeft (tracks.getButtonText().length() > 8 ? 130 : 74));
    }

    // Los de siempre de TrackColours
    const juce::Colour markerColour { 0xffff9f43 }, cycleColour { 0xff3cc8e8 };

private:
    AppContext& ctx;
    const int markerH, cycleH;
    juce::TextButton add { "+" }, previous { T ("◂") }, next { T ("▸") }, list { "Lista" }, addCycle { "+" }, tracks { "Pistas" };
};

} // namespace txs
