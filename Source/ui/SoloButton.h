#pragma once

#include "AppContext.h"
#include "engine/Solo.h"

namespace txs
{

/**
    Boton S de una pista, igual en Edicion y en Mezcla. Como en Pro Tools:
      - clic: solo esa pista (otra vez: ninguna);  Mayus + clic: la suma o la quita
      - Ctrl + clic (o Alt + clic): solo safe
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
    }

    std::function<juce::Array<te::AudioTrack*>()> peers;      // las pistas a las que afecta (varias elegidas)

    using juce::TextButton::clicked;
    void clicked (const juce::ModifierKeys& mods) override
    {
        if (const auto all = peers && ! mods.isAltDown() ? peers() : juce::Array<te::AudioTrack*>(); all.size() > 1)
        {
            // Varias pistas elegidas: todas como esta
            const bool safeOn = ! Solo::isSafe (*track), soloOn = Solo::light (*track) != Solo::Light::solo;

            if (! mods.isCommandDown() && ! mods.isShiftDown())
                Solo::clearAll (track->edit);

            for (auto t : all)
            {
                if (mods.isCommandDown())                                          Solo::setSafe (*t, safeOn);
                else if ((Solo::light (*t) == Solo::Light::solo) != soloOn)        Solo::toggle (*t, false);
            }
        }
        else if (mods.isAltDown() || mods.isCommandDown())   Solo::setSafe (*track, ! Solo::isSafe (*track));
        else                                            Solo::toggle (*track, ! mods.isShiftDown());

        update();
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
        menu.addItem (T ("Solo esta pista (clic)"), [t] { Solo::toggle (*t, true); });
        menu.addItem (T ("Sumarla o quitarla del solo (Mayús + clic)"), [t] { Solo::toggle (*t, false); });
        menu.addItem (T ("Solo safe: sigue sonando con otras en solo (Ctrl + clic)"), true, Solo::isSafe (*t),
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
