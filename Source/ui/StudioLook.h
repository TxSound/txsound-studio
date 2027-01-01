#pragma once

#include "ui/TXLookAndFeel.h"

namespace txs
{

/** El aspecto comun, con una diferencia: un boton encendido usa su propio color si lo tiene (la R en rojo, la S en amarillo, la M en azul). */
struct StudioLook : public TXLookAndFeel
{
    /** En las preguntas de tres botones, el primero es el principal: Intro lo pulsa (JUCE solo lo hace con uno o dos). */
    juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message, const juce::String& b1, const juce::String& b2, const juce::String& b3,
                                          juce::MessageBoxIconType icon, int num, juce::Component* parent) override
    {
        auto* w = TXLookAndFeel::createAlertWindow (title, message, b1, b2, b3, icon, num, parent);
        if (num == 3)
            for (auto* c : w->getChildren())
                if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == b1) { b->addShortcut (juce::KeyPress (juce::KeyPress::returnKey)); break; }
        return w;
    }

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
