#include "HelpBar.h"
#include "UiScale.h"
#include "engine/Recorder.h"

namespace txs
{

HelpBar::HelpBar (AppContext& c) : ctx (c)
{
    startTimerHz (8);
}

HelpBar::~HelpBar() = default;

int HelpBar::preferredHeight()
{
    return juce::roundToInt ((float) UiScale::helpSize() * 1.28f) * 3 + 12;
}

void HelpBar::mouseDown (const juce::MouseEvent& m)
{
    if (! m.mods.isPopupMenu())
        return;

    juce::PopupMenu menu;
    UiScale::addSizeMenu (menu, ctx);
    UiScale::addHelpMenu (menu, ctx);
    menu.showMenuAsync ({});
}

void HelpBar::show (const juce::String& id)
{
    currentId = id;
    entry = ctx.help.get (id);

    const int minutes = Recorder::retrospectiveMinutes (ctx.studio.getEngine());
    entry.text = entry.text.replace ("{retro}", juce::String (minutes) + (minutes == 1 ? " minuto" : " minutos"));
    repaint();
}

void HelpBar::timerCallback()
{
    auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    auto id = HelpCatalog::findTag (under);

    if (id.isEmpty() || id == currentId)
        return;

    show (id);
}

juce::TextLayout HelpBar::fit (const HelpCatalog::Entry& entry, float size, int width, int height, float& used)
{
    // Debajo de la explicacion, no en la otra punta: se leen seguidas. La letra solo baja si no cabe
    auto build = [&entry, width] (float s)
    {
        juce::AttributedString text;
        text.setLineSpacing (0.0f);
        text.append (entry.title + "   ", juce::FontOptions (s + 0.5f, juce::Font::bold), txui::text);
        text.append (entry.text, juce::FontOptions (s), txui::text.withAlpha (0.82f));

        if (entry.proTools.isNotEmpty() || entry.nuendo.isNotEmpty())
        {
            text.append ("\n", juce::FontOptions (s));
            text.append ("Pro Tools: ", juce::FontOptions (s, juce::Font::bold), txui::accent);
            text.append (entry.proTools, juce::FontOptions (s), txui::text);
            text.append ("       Nuendo / Cubase: ", juce::FontOptions (s, juce::Font::bold), txui::warm);
            text.append (entry.nuendo, juce::FontOptions (s), txui::text);
        }

        text.setJustification (juce::Justification::centredLeft);
        juce::TextLayout layout;
        layout.createLayout (text, (float) width);
        return layout;
    };

    used = size;
    auto layout = build (used);

    while (used - 1.0f >= 11.0f && layout.getHeight() > (float) height + 1.0f)
        layout = build (used -= 1.0f);

    return layout;
}

void HelpBar::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17191d));
    g.setColour (txui::border);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    const float size = (float) UiScale::helpSize();
    auto r = getLocalBounds().reduced (12, 5);
    auto icon = r.removeFromLeft (juce::roundToInt (size * 1.7f)).withSizeKeepingCentre (juce::roundToInt (size * 1.5f), juce::roundToInt (size * 1.5f)).toFloat();
    g.setColour (txui::accent);
    g.drawEllipse (icon, 1.5f);
    g.setFont (juce::FontOptions (size, juce::Font::bold));
    g.drawText ("i", icon, juce::Justification::centred);
    r.removeFromLeft (12);

    if (! entry.isValid())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (size));
        g.drawFittedText (T ("Pasa el ratón por encima de cualquier elemento para ver qué es y cómo se llama en Pro Tools y en Nuendo."),
                          r, juce::Justification::centredLeft, 2, 1.0f);
        return;
    }

    float used = size;
    const auto layout = fit (entry, size, r.getWidth(), r.getHeight(), used);
    layout.draw (g, r.toFloat().withSizeKeepingCentre ((float) r.getWidth(), juce::jmin ((float) r.getHeight(), layout.getHeight())));
}

} // namespace txs
