#pragma once

#include "AppContext.h"
#include "engine/Solo.h"

namespace txs
{

/**
    Boton S de una pista, igual en Edicion y en Mezcla (S2c):
      - clic: suma o quita la pista del solo;  Ctrl + clic: solo exclusivo;  Alt + clic: solo safe
      - clic derecho: las mismas opciones en un menu
    Encendido: en solo. Encendido tenue: suena porque la usa una pista en solo. Borde azul: solo safe.
*/
class SoloButton : public juce::TextButton
{
public:
    explicit SoloButton (te::AudioTrack& t) : juce::TextButton ("S"), track (&t)
    {
        setWantsKeyboardFocus (false);
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe8c547));
        HelpCatalog::tag (*this, "track.solo");
        onClick = [this]
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();

            if (mods.isAltDown())   Solo::setSafe (*track, ! Solo::isSafe (*track));
            else                    Solo::toggle (*track, mods.isCommandDown());

            update();
        };
    }

    void update()
    {
        const auto l = Solo::light (*track);
        const bool s = Solo::isSafe (*track);
        setToggleState (l == Solo::Light::solo, juce::dontSendNotification);

        if (l != light || s != safe)
        {
            light = l;
            safe = s;
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        if (! m.mods.isPopupMenu())
            return juce::TextButton::mouseDown (m);

        juce::PopupMenu menu;
        te::AudioTrack::Ptr t (track);
        menu.addItem (T ("Solo exclusivo (Ctrl + clic)"), [t] { Solo::toggle (*t, true); });
        menu.addItem (T ("Solo safe: sigue sonando con otras en solo (Alt + clic)"), true, Solo::isSafe (*t),
                      [t] { Solo::setSafe (*t, ! Solo::isSafe (*t)); });
        menu.addSeparator();
        menu.addItem (T ("Quitar todos los solos"), Solo::count (t->edit) > 0, false, [t] { Solo::clearAll (t->edit); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void mouseUp (const juce::MouseEvent& m) override
    {
        if (! m.mods.isPopupMenu())
            juce::TextButton::mouseUp (m);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        if (light == Solo::Light::linked)
        {
            g.setColour (juce::Colour (0xffe8c547).withAlpha (0.35f));
            g.fillRoundedRectangle (r, 3.0f);
        }

        if (safe)
        {
            g.setColour (juce::Colour (0xff6fb7ff));
            g.drawRoundedRectangle (r, 3.0f, 1.6f);
        }
    }

private:
    te::AudioTrack::Ptr track;
    Solo::Light light = Solo::Light::off;
    bool safe = false;
};

} // namespace txs
