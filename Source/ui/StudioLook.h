#pragma once

#include "ui/TXLookAndFeel.h"

namespace txs
{

/** El aspecto comun, con una diferencia: un boton encendido usa su propio color si lo tiene (la R en rojo, la S en amarillo, la M en azul). */
struct StudioLook : public TXLookAndFeel
{
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        if (! b.getToggleState() || ! b.isColourSpecified (juce::TextButton::buttonOnColourId))
            return TXLookAndFeel::drawButtonBackground (g, b, c, over, down);

        const auto on = b.findColour (juce::TextButton::buttonOnColourId);
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto top = on.brighter (over ? 0.25f : 0.15f), bottom = on.darker (over ? 0.25f : 0.35f);

        if (down)
            std::swap (top, bottom);

        g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (on.brighter (0.3f));
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 6.0f, r.getRight() - 6.0f);
    }
};

} // namespace txs
