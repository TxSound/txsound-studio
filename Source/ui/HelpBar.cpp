#include "HelpBar.h"

namespace txs
{

HelpBar::HelpBar (AppContext& c) : ctx (c)
{
    startTimerHz (8);
}

void HelpBar::timerCallback()
{
    auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    auto id = HelpCatalog::findTag (under);

    if (id.isEmpty() || id == currentId)
        return;

    currentId = id;
    entry = ctx.help.get (id);
    repaint();
}

void HelpBar::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17191d));
    g.setColour (txui::border);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    auto r = getLocalBounds().reduced (12, 4);
    auto icon = r.removeFromLeft (22).withSizeKeepingCentre (20, 20).toFloat();
    g.setColour (txui::accent);
    g.drawEllipse (icon, 1.5f);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("i", icon, juce::Justification::centred);
    r.removeFromLeft (10);

    if (! entry.isValid())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (T ("Pasa el ratón por encima de cualquier elemento para ver qué es y cómo se llama en Pro Tools y en Nuendo."),
                    r, juce::Justification::centredLeft, true);
        return;
    }

    auto equivalents = r.removeFromRight (juce::jmin (520, r.getWidth() / 2));

    juce::AttributedString text;
    text.append (entry.title + "   ", juce::FontOptions (13.5f, juce::Font::bold), txui::text);
    text.append (entry.text, juce::FontOptions (13.0f), txui::dim);
    text.setJustification (juce::Justification::centredLeft);
    text.draw (g, r.toFloat());

    juce::AttributedString eq;
    eq.append ("Pro Tools: ", juce::FontOptions (12.0f, juce::Font::bold), txui::accent);
    eq.append (entry.proTools + "\n", juce::FontOptions (12.0f), txui::text);
    eq.append ("Nuendo / Cubase: ", juce::FontOptions (12.0f, juce::Font::bold), txui::warm);
    eq.append (entry.nuendo, juce::FontOptions (12.0f), txui::text);
    eq.setJustification (juce::Justification::centredLeft);
    eq.draw (g, equivalents.reduced (10, 0).toFloat());
}

} // namespace txs
